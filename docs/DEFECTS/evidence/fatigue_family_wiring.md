# 疲劳族侧接线取证报告

> 角色：取证组员（worker）。本文件**只做取证**，不做设计裁定，不含实现代码。
> 基准 commit：`d8e15cbfad92d348ddf1875240bd9e33eb777b08`（`git rev-parse HEAD`，2026-10-21 取；本次会话结束时 HEAD 仍为此值）。
> 全部行号均以该 commit 的**工作区快照**为准；他人后续提交会造成行号漂移（见 §0.3）。
> 相关裁定：`docs/DEFECTS/D-10-dense-rulings.md` 裁定 134 / 裁定 135 / 裁定 136。

---

## 0. 取证范围与基线

### 0.1 仓库位置与环境

| 项 | 实测值 |
|---|---|
| 仓库根（Windows 侧） | `E:\MiniMax\XF` |
| 仓库根（WSL 侧） | `/mnt/e/MiniMax/XF`（同一棵树） |
| 基线 commit | `d8e15cbfad92d348ddf1875240bd9e33eb777b08` |
| Python | 仅 WSL Ubuntu-26.04 有 `python3`；Windows 侧无 `python` / `py` |
| 编译器 / cmake | Windows 侧无（主开发环境为 WSL） |

> ⚠ 派工单里写的 `/mnt/e/MiniMax/XF` 是 WSL 视角路径。Windows 侧工具（`read` / `grep` / `glob`）须用 `E:\MiniMax\XF`。

### 0.2 只读门禁实测（WSL `python3`，2026-10-21 本次会话内）

全部为**只读**命令（`--check` / `--report`），未写盘、未改任何仓库文件。

| 门禁 | 结果 | 实测输出要点 |
|---|---|---|
| `tools/gen_stub.py --check` | **PASS** | 公共头 66 个 / 入口 439 个；真实实现 242 个 / 桩 235 个；**桩同步问题 0 处**；公共头契约缺口 0 处 |
| `tools/abi.py --check` | **FAIL** | 首行「abi: 公共头契约漂移。变更须走「提升 minor + 接口评审」。」；**新增 34 条 / 删除 0 条**；基线 `docs/ABI/XF_0.2.0-abi.txt` = **2582 行** |
| `tools/lint.py` | PASS | 扫描 217 文件，发现 0 处 |
| `tools/plancheck.py` | PASS | 扫描 192 文件，发现 0 处 |
| `tools/matrix_geom.py --check` | PASS | 扫描 67 个公共头（48 个含失败矩阵块 / 19 个无块）；判定 369 个码行 / 315 个出参单元格；**0 处违规** |
| `tools/failmatrix.py` | PASS | （含 2 条「登记预留」提示与 2 条「登记已失效」提示） |
| `tools/depscan.py` | PASS | 扫描 142 文件，**0 处违规**；软阈告警 1 处（`include/XF/Solver` 文件数 16 > 软阈 12） |
| `tools/deadopts.py` | PASS | 公共结构体 158 个 / 字段 1248 个；`src/` 真实实现文件 40 个 / 函数 619 个；**违规 0 处 / 已登记 18 处（DO01）**；提示 842 条 |

> ✅ 实测确认派工单的前提：**`abi --check` 当前判红**，原因是工作区里**未冻结**的 `include/XF/Post/Result.h`（`XfCycleSpectrum` 草稿）造成的 **34 条纯新增**；其余门禁当前**全绿**。
> ⚠ `tools/deadopts.py` **当前没有任何 Fatigue 登记行**（实测 grep `Fatigue` ⇒ 无匹配）—— 这是一条**尚未触发**的登记义务，见 §5 批 A 的验收项。

### 0.3 ⚠ 行号漂移声明（本次会话内实测发生）

派工单预告的「同波期间他人提交 ⇒ 行号漂移」**在本会话内真实发生了**，但漂移发生在**工作区未提交改动**上，HEAD 未动：

- 会话开始时 `git status --short` 的已改文件：`include/XF/Post/Result.h`、`include/XF/Solver/Coupled.h`、`txt/XF/00_…`、`txt/XF/03_…`、`txt/XF/09_…`、`txt/XF/13_…`，未跟踪 `src/Solver/Coupled/Coupled.cpp`、`tests/Unit/Post/`、`tests/Unit/Solver/TestCoupled.cpp`。
- 会话结束时（同一 commit `d8e15cb`）**新增**了已改文件：`tools/gen_stub.py`、`src/CMakeLists.txt`、`src/Mesh/Mesh/Stub.cpp`、`src/Solver/Coupled/Stub.cpp`、`docs/DEFECTS/D-10-dense-rulings.md`、`tests/CMakeLists.txt`、`tools/failmatrix.py`。
- **收尾复核（会话末重测）**：本报告引用的**关键行号**在会话末工作区**逐条重验，仍全部成立** ——
  `src/CMakeLists.txt:236`（`Solver/Fatigue/Stub.cpp`）· `:250`（`target_link_libraries(xf_solver …)`）· `:258`（`target_include_directories(xf_solver PRIVATE …)`）·
  `docs/DEFECTS/D-10-dense-rulings.md:3316`（裁定 134）· `:3331`（裁定 135）· `:3344`（裁定 136）。
  ⇒ **§4.3 的 CMakeLists 行号与 §1/§6 的正本/裁定行号在会话末仍然准确**；漂移只发生在 `tools/gen_stub.py`（下述两套标注）与**尚未提交的工作区改动**上。

⇒ **本报告对 `tools/gen_stub.py` 的行号分两套标注**：
- **[工作区]** = 本次会话结束时的 `tools/gen_stub.py`（含未提交改动）；
- **[HEAD]** = `d8e15cb` 里的版本（`git show d8e15cb:tools/gen_stub.py`）。
两套在**关键行为**上完全一致（§4 逐条核对），差别只在**桩文件盒式头的措辞**（§4.3）—— 而那处差别**恰好是本波的关键风险**，故必须分开标。

---

## 1. 公共面契约（`include/XF/Solver/Fatigue.h` 逐入口）

### 1.1 盒式头 rev 与「变更」记录

`include/XF/Solver/Fatigue.h:36-46` 的「变更」块共三条 ⇒ **当前 rev = rev3**：

| rev | 日期 | 内容 | ABI 影响 |
|---|---|---|---|
| rev1 | 2026-10-11 | 初版（接口先行批次 B7：求解编排契约） | — |
| rev2 | 2026-10-20 | 新建**失败矩阵块**（`00 篇 §1.3`；G14-B6 批次）—— **纯注释**：接口/结构体/枚举/宏一字未改 | 无 |
| rev3 | 2026-10-20 | **失败矩阵块的表内几何对齐**（D-10 裁定 169 ①「表内自洽」；纯注释、纯空白 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ **ABI 快照零变化**） | 无 |

盒式头其余字段（`Fatigue.h:27-34`）：
- 依赖：`core/status`、`core/handle`、`core/mem`、`mesh/data`、`field/data`（⇒ **不依赖任何 L9 头**）
- 导出：`XfFatigueKind`、`XfMultiaxialMethod`、`XfMeanStressKind`、`XfFatigueConfig`、`XfFatigueResult`、`XfFatigueCurve`、`XfFatigue_Defaults`、`XfFatigue_RegisterCurve`、`XfFatigue_AskCurve`、`XfFatigue_Life`、`XfFatigue_CriticalPlane`、`XfFatigue_Damage`
- 不变量：寿命结果为正有限；Miner 累积损伤单调不减且 ≤ 1 时判失效；临界平面搜索的角度步长固定（保证确定性）
- 线程：疲劳上下文 ctx-confined；材料曲线为只读视图

### 1.2 逐入口清单（6 个）

**失败矩阵块**（`Fatigue.h:227-256`）逐字给出码列；共同纪律见 `:240-255`：本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**；`XF_NOT_IMPLEMENTED` = 曲线未注册（MILD）或**该能力尚未落地**。

#### ① `XfFatigue_Defaults`

- 签名（`Fatigue.h:138`）：`XfStatus XfFatigue_Defaults(XfFatigueConfig* cfg);`
- 返回 `XfStatus`；失败码 `XF_BAD_PARAM`（`cfg == NULL`，`:132`）
- **写故障槽？否** —— 本入口**没有 `ctx` 形参** ⇒ 物理上无法写 `XfFaultCtx`
- 出参：`cfg`（失败保持原值）
- 承诺的默认（`:133`）：名义 S-N（`XF_FAT_SN`）+ **临界平面**（`XF_MPFA_CRITICAL_PLANE`）+ **不修正平均应力**（`XF_MEAN_NONE`）+ **36 个角度步**
- 盒式头另注（`:106`）：`angleSteps` 默认 36

#### ② `XfFatigue_RegisterCurve`

- 签名（`Fatigue.h:154`）：`XfStatus XfFatigue_RegisterCurve(const char* name, const XfFatigueCurve* curve);`
- 失败码：`XF_BAD_PARAM`（参数非法 / 数据点非升序 / **同名重复注册**）、`XF_NOT_IMPLEMENTED`
- **写故障槽？否**（无 `ctx`）
- **属性：进程级、一次性、无注销入口、不随分析释放** —— 头注 `:149-151` 明写「**规范路径是 `Solver/FatigueCurve.h` 的 `XfFatigueCurve_Register`**…本入口**保留仅供 ABI 兼容** ⇒ **新代码不得**用它登记将要参与分析的曲线」

#### ③ `XfFatigue_AskCurve`

- 签名（`Fatigue.h:169`）：`XfStatus XfFatigue_AskCurve(const char* name, const XfFatigueCurve** curve);`
- 失败码：`XF_BAD_PARAM`（`name == NULL`）、`XF_NOT_IMPLEMENTED`（未注册，MILD，且**不写** `curve`）
- **写故障槽？否**（无 `ctx`）
- 头注 `:164-166`：**保留仅供 ABI 兼容**（进程级注册表的只读视图）⇒ 同名曲线跨分析共用 ⇒ 新代码请走分析级入口

#### ④ `XfFatigue_Life`（主入口）

- 签名（`Fatigue.h:184-185`）：
  ```c
  XfStatus XfFatigue_Life(void* ctx, const XfFatigueConfig* cfg,
                          const char* curveName, XfFatigueResult* result);
  ```
- 失败码（矩阵 `Fatigue.h:235`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED`（曲线未注册，MILD）/ **`XF_MATH_NO_CONVERGE`**（评估不收敛）
- **写故障槽？可** —— 有 `void* ctx` ⇒ 可经 `XfSolver_ReportVerdict` 写判定与结构化故障
- 出参：`result`（失败保持原值）
- 硬约束：输入必须是**循环历程**（经雨流计数），不是单次峰值（`:179`）
- ⚠ `@warning`（`:180-181`）：「结果元数据**必须**带网格尺寸」—— **但 `XfFatigueResult` 无该字段**（见 §1.4）

#### ⑤ `XfFatigue_CriticalPlane`

- 签名（`Fatigue.h:204-207`）：
  ```c
  XfStatus XfFatigue_CriticalPlane(void* ctx, const XfFatigueConfig* cfg,
                                   int64_t elemId, const double* stress,
                                   int32_t steps, double normal[3],
                                   double param[2]);
  ```
- 失败码（矩阵 `Fatigue.h:236`）：`XF_BAD_PARAM`（参数非法；**时程步数不足**）/ `XF_NOT_IMPLEMENTED`
- **写故障槽？可**（有 `void* ctx`）
- 出参：`normal`（3 元素单位向量）、`param`（该平面上的应力参数：幅值/均值；长度 ≥ 2）
- 硬约束：**固定角度步长**（默认 36 步）而不是自适应细分 —— 自适应会让结果随初始点依赖而变，破坏确定性门禁（`:188`、`:198-199`）
- 符号约定：`n` 与 `−n` 等价 ⇒ 约定「使第三剪应变为正」的方向（`:200-201`）
- ⚠ **完全不碰曲线**（无 `curveName` 形参）—— 这是裁定 134 裁定③ 订正的依据（`FatigueCurve.h:36-39`）

#### ⑥ `XfFatigue_Damage`

- 签名（`Fatigue.h:223-225`）：
  ```c
  XfStatus XfFatigue_Damage(const double* loadSpectrum, int32_t specNums,
                            const XfFatigueCurve* curve, double kf,
                            double* damage, double* lifeTotal);
  ```
- 失败码（矩阵 `Fatigue.h:237`）：`XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / **`XF_MATH_DOMAIN`**（曲线外推，**不是错误**：外推段本就不该用）
- **写故障槽？否**（无 `ctx`）
- 关键细节（`:219-220`）：「谱内条目**按给定次序**累加，故同一谱在不同次序下结果相同（加法可交换在浮点下不严格，故 **XF 内部按幅值降序归约**以保逐位一致）」⇒ **归约次序是契约的一部分**（可被外部 oracle 验证）

### 1.3 「哪些入口已由别处实现」—— 逐条核实

**结论：6 个入口 today 全部无实现，且没有任何一个被别处实现。**

| 入口 | 是否已由别处实现 | 证据 |
|---|---|---|
| `XfFatigue_Defaults` | ❌ | `gen_stub --report` 实测：`Solver/Fatigue.h 声明 6 / 真实 0 / 桩 6` |
| `XfFatigue_RegisterCurve` | ❌ | 同上；`src/Solver/Fatigue/Stub.cpp:45-49` 是生成桩 |
| `XfFatigue_AskCurve` | ❌ | 同上；`src/Solver/Fatigue/Stub.cpp:51-55` 是生成桩 |
| `XfFatigue_Life` | ❌ | 同上；`src/Solver/Fatigue/Stub.cpp:57-61` |
| `XfFatigue_CriticalPlane` | ❌ | 同上；`src/Solver/Fatigue/Stub.cpp:63-68` |
| `XfFatigue_Damage` | ❌ | 同上；`src/Solver/Fatigue/Stub.cpp:70-75` |

⚠ **易混淆点（务必分清）**：`src/Solver/FatigueCurve/FatigueCurve.cpp` 实现的是 `XfFatigueCurve_Register` / `XfFatigueCurve_Ask`（`FatigueCurve.h:105-106`、`:124-125`）—— **函数名不同、头文件不同** ⇒ **不满足 `Fatigue.h` 的任何一个入口**。`gen_stub --report` 实测也分列两行：`Solver/Fatigue.h 声明 6 / 真实 0 / 桩 6` 与 `Solver/FatigueCurve.h 声明 2 / 真实 2 / 桩 0`。

⇒ **「族侧接线」的真实工作量 = 6 个入口全写**，而不是「曲线通道已通、只差接线」。裁定 134 登记项① 已如实登记过这点：「族**数值行为今天不存在**」。

### 1.4 族侧可用的数据结构（逐字段）

**`XfFatigueCurve`**（`Fatigue.h:89-98`，只读静态数据）：

| 字段 | 类型 | 语义（头注逐字） |
|---|---|---|
| `structSize` | `int32_t` | **首字段，必须 == `sizeof(XfFatigueCurve)`** |
| `points` | `int32_t` | 数据点数（≥ 3） |
| `logN[32]` | `double` | 对数循环数（base 10） |
| `stress[32]` | `double` | 「对数应力幅**或应变幅**」（与 `logN` 同索引，**升序**） |
| `fatigueLimit` | `double` | 「疲劳极限（低于此循环数视为无限寿命）」 |
| `eModulus` | `double` | 弹性模量（SI Pa；应变寿命换算用） |
| `nuRatio` | `double` | 泊松比 |
| `_pad0` | `double` | 显式填充至 8 字节对齐 |

**`XfFatigueConfig`**（`Fatigue.h:101-113`）：`structSize` · `kind`（`XfFatigueKind`）· `multiaxial`（`XfMultiaxialMethod`）· `meanStress`（`XfMeanStressKind`）· `angleSteps`（默认 36）· `notchR`（mm）· `weldThroat`（mm）· `kT`（应力集中系数）· `safetyFactor`（≥1）· `useFpm`（1 = 启用 FPM 加速）· `_pad0`。

**`XfFatigueResult`**（`Fatigue.h:116-127`）：`status`（XfStatus 值）· `kind`（复述）· `criticalFound` · `_pad0` · `lifeMin` · `lifeAtMax` · `damage`（Miner 累积损伤）· `safetyUsed` · `planeAngle`（rad）· `hotElemId`（−1 = 无）。

⚠ **两处实测到的契约缺口**：
1. **F4（网格尺寸无承载）**：`Fatigue.h:180-181` 硬写「结果元数据**必须**带网格尺寸」，但 `XfFatigueResult` **没有网格尺寸字段** ⇒ 冻结头**自相矛盾**。
2. **F5（曲线名回填无承载）**：`XfFatigueResult` **无曲线名字段** ⇒ 裁定 134 登记项② 列的「F4/F5（结果层元数据：网格尺寸 / 曲线名回填）」**未取证**这一项，**现经实测确认存在**。
3. （轻）`XfFatigueResult.status`（`:117`）与入口返回码并存，而失败时「保持出参原值」⇒ 该字段**永远拿不到失败状态** ⇒ 语义悬空。

### 1.5 同族已落地范例的对照

| 头 | rev | 冻结状态 | 族侧实现 | 入口数 | 备注 |
|---|---|---|---|---|---|
| `include/XF/Solver/FatigueCurve.h` | **rev2** | 已冻结 | `src/Solver/FatigueCurve/FatigueCurve.cpp` | 2 | 裁定 115 丙-3；rev2 = 裁定 130 的纯散文订正 + 裁定 134 的矛盾订正（`FatigueCurve.h:50-69`） |
| `include/XF/Solver/CoupledFault.h` | **rev5** | 已冻结 | `src/Solver/Coupled/CoupledFault.cpp` | 2 | 裁定 79；**真 3′ 族范式**（写 ctx 故障槽 + 判定） |
| `include/XF/Solver/Fatigue.h` | **rev3** | 已冻结（原型不动） | **不存在**（只有 `src/Solver/Fatigue/Stub.cpp`） | 6 | **本次波次的目标** |

`FatigueCurve.h` 的**规范化纪律**（`FatigueCurve.h:17-23`）值得逐字记住，因为它决定了疲劳族**不该**做什么：

> 「`Fatigue.h` 的 `XfFatigue_RegisterCurve` 登记的是**进程级**曲线 —— **无注销入口**、**不随分析释放**、**同名跨分析共用** ⇒ 它**不是规范路径**，仅保留符号以维持 ABI 兼容；**新代码不得**用它登记将要参与分析的曲线。⚠ **后果（宿主必须看见）**：用旧入口登记的曲线**对族侧不可见** —— 族只查**分析级表** ⇒ 宿主若「登记成功却在族里查不到曲线」，原因是**登记错了入口**，这不是缺陷。」

以及 `FatigueCurve.h:30-32`：

> 「**本入口不持有任何进程级状态**：曲线表随分析分配、随分析释放（落**族私有状态槽**，裁定 78 的 D2/D6：**分配点唯一，族只填槽、不分配不释放**）⇒ 进程级注册表（旧入口）不参与本入口的读路径，**两者互不串台**。」

`FatigueCurve.cpp:12-14` 把同一句落实在代码里：「本文件**不持有任何进程级注册表** ⇒ 旧入口 `XfFatigue_RegisterCurve` 的进程级表与本表**互不串台**（族只查分析级表 ⇒ 旧入口登记的曲线对族侧不可见）。」

⇒ **推论（本波次的第一个决策输入）**：若族侧要实现 `XfFatigue_RegisterCurve` / `XfFatigue_AskCurve`（入口 ②③），就**必须**另建一份**进程级**存储 ⇒ 与上述三处「不持有进程级状态」的口径正面冲突 ⇒ **这不是组员能自行决定的**（见 §5 批 D）。

---

## 2. 已落地范例的族侧骨架（FatigueCurve / CoupledFault）

> 目标：**照着已有唯一实现做**，不发明第二套。以下逐条给出可复用的骨架要素及其**逐字出处**。

### 2.1 族私有状态槽：怎么取

| 要素 | FatigueCurve 侧 | CoupledFault 侧 |
|---|---|---|
| 私有头 include | `#include "SolverInternal.h"`（**裸文件名**，`FatigueCurve.cpp:50`） | `#include "SolverInternal.h"`（`CoupledFault.cpp:86`） |
| 取槽（创建） | `XfSolver_AskFamilyState(ana, XF_FAMILY_FATIGUE, 1, &state)`（`FatigueCurve.cpp:119`） | `XfSolver_AskCtxFamilyState(c, XF_FAMILY_COUPLED, 1, &raw)`（`CoupledFault.cpp:176`） |
| 取槽（只查） | `XfSolver_AskFamilyState(ana, XF_FAMILY_FATIGUE, 0, &state)`（`FatigueCurve.cpp:168`） | `XfSolver_AskCtxFamilyState(c, XF_FAMILY_COUPLED, 0, &raw)`（`CoupledFault.cpp:143`） |
| 形状校验 | （`ana` 由 `ResolveAnalysis` 解析，非法 ⇒ `XF_BAD_PARAM`） | `LayerCtxOf(void*)` 校验 `fault.structSize` 与 `ctx->structSize`（`CoupledFault.cpp:116-129`） |
| 槽未建 | `table == nullptr` ⇒ `XF_NOT_IMPLEMENTED`（`FatigueCurve.cpp:124-126`、`:172-175`） | `StateOf` 返回 `nullptr` ⇒ 不可用（`CoupledFault.cpp:144-146`） |

**两条接缝的分工（这是族侧接线最关键的一条事实）**：

- `XfSolver_AskFamilyState(XfAnalysis* ana, XfFamilyId fam, int32_t create, void** out)`（声明 `src/Solver/SolverInternal.h:311-312`）
- `XfSolver_AskCtxFamilyState(XfSolverCtx* ctx, XfFamilyId fam, int32_t create, void** out)`（声明 `src/Solver/SolverInternal.h:309-310`；实现 `src/Solver/Analysis/Analysis.cpp:1119-1152`）

`Analysis.cpp:1129-1141` 的**反查**是这条接缝的全部机关：

```cpp
// 反查归属：ctx 必须是**某个存活分析**的内嵌 ctx
for (uint64_t i = 0; i < static_cast<uint64_t>(kAnalysisSlotCap); ++i) {
    AnalysisImpl* a = t.slot[i];
    if (a != nullptr && a->live != 0u && &a->ctx == ctx) { owner = a; break; }
}
if (owner == nullptr) { return XF_BAD_PARAM; }   // **不是分析层内上下文** ⇒ 通道不可用
```

⇒ **对疲劳族的直接后果**：`XfFatigue_Life` 与 `XfFatigue_CriticalPlane` 的 `void* ctx` 形参**必须**被当成 `XfSolverCtx*`（`include/XF/Solver/LayerCtx.h:77-81`：`fault` 是首字段、偏移 0；`familyState` 是族状态表挂载点）⇒ 族侧按名解析曲线走的就是 `XfSolver_AskCtxFamilyState(c, XF_FAMILY_FATIGUE, 0, &raw)` 这条路 —— 裁定 134 的「候选丙」**在代码上就是这一行**（裁定 134 原文：「**层内通道早就存在** … **按 ctx 反查归属分析** ⇒ 族可**按名**查分析级表」）。

⚠ **`ctx` 的形状校验不可省**：`CoupledFault.cpp:116-129` 的 `LayerCtxOf` 明确写「`ctx` 必须是 `XfSolverCtx`（`Solver/LayerCtx.h` 的层内上下文唯一公共类型）：本族私有状态挂在它的**族状态挂载点**上 ⇒ 只认这一种形状」⇒ 不校验 ⇒ 会把任意内存当成故障槽/族状态。

### 2.2 族私有状态结构体：长什么样

`src/Solver/SolverInternal.h`（**内核私有头**，不进 `include/` ⇒ 不参与 ABI 快照，`:11-14`）：

```cpp
// :203 / :205 —— 定容常量
#define XF_FATIGUE_CURVE_NAME_CAP 64
#define XF_FATIGUE_CURVE_CAP      32

// :211-214
typedef struct XfFatigueCurveEntry {
    char           name[XF_FATIGUE_CURVE_NAME_CAP]; ///< 深拷贝；NUL 结尾
    XfFatigueCurve curve;                          ///< 深拷贝；不持宿主指针
} XfFatigueCurveEntry;

// :224-228
typedef struct XfFatigueState {
    int32_t              count;                          ///< 已登记曲线数
    int32_t              _pad0;
    XfFatigueCurveEntry  entries[XF_FATIGUE_CURVE_CAP];  ///< 曲线表（按下标升序扫描）
} XfFatigueState;
```

配套：
- 族槽枚举（`:109-117`）：`XF_FAMILY_TRANSIENT=0 / SPECTRAL=1 / HEAT=2 / FLUID=3 / **FATIGUE=4** / COUPLED=5 / COUNT=6` ⇒ **「追加，不改既有成员的值与顺序」**（`:84-86`）
- 尺寸分派（`:258-276`）：`case XF_FAMILY_FATIGUE: return sizeof(XfFatigueState);`（`:269-270`）
- 族槽结构（`:120-124`）：`void* state` + `int32_t created`
- 表结构（`:248-253`）：`XfFamilyTable { structSize; createdMask; _pad0; XfFamilySlot slots[XF_FAMILY_COUNT]; }`

**族私有状态的三条纪律（`SolverInternal.h` 文件头逐字）**：
- `:20-23`：**族只填自己的槽，不分配、不释放**（表与族状态块都由**分析层**从**分析自己的 Arena** 分配 ⇒ 随分析销毁整体释放）
- `:25-27`：**槽是惰性创建的**（D4）⇒ 未启用任何族时挂载点保持为空
- `:28-30`：**复位口径两件事别混** —— ① **故障槽 = 步级**（每步开始前由分析层复位）；② **族私有状态 = 分析级**（跨步累积、不随步清）
- `:32`：**诊断不进私有表**（D8）⇒ `XfFaultCtx` 是唯一的诊断事实源 ⇒ 本表只放族内部工作面

⇒ ⚠ **对疲劳族的直接后果**：`XF_FAMILY_FATIGUE` 槽**已被曲线表占用**（`FatigueCurve.cpp:119-126`）。族自己的工作面（末次结果、累计计数等）**必须与曲线表共存于同一个 `XfFatigueState`** ⇒ **需要扩 `src/Solver/SolverInternal.h`**（**私有头 ⇒ ABI 零影响**）。这是接线波次**必然**要动的一个文件。

### 2.3 怎么写判定与故障

`XfSolver_ReportVerdict` / `XfSolver_AskVerdict` / `XfSolver_AskFaultCtx` 声明在 `include/XF/Solver/Fault.h:102` / `:128` / `:115`；实现 `src/Solver/Fault/Fault.cpp:76` / `:134` / `:118`（**已落地，非桩**）。

`Fault.h:96-99` 的硬约束：

> 「判定非「已收敛」而故障缺失、故障无判别类别（类别为「无」）或故障尺寸不符时，**一律返回 `XF_BAD_PARAM`**：写不出故障就绝不能报成功（裁定 164⑤）。判定为「已收敛」时故障必须为空（两者并存自相矛盾）。」

`CoupledFault.cpp` 的三条范式（**逐字**）：

**① 数值失败 ⇒ 返 `XF_OK` + 写判定与故障**（`:437-444`、`:481-494`）：
```cpp
const XfConvergeFault fault = MapToFault(state->report);
const XfStatus rv = XfSolver_ReportVerdict(c, static_cast<int32_t>(XF_STEP_CUTBACK), &fault);
if (rv != XF_OK) { return rv; }   // 写不出故障 ⇒ **绝不降级 XF_OK**
return XF_OK;                      // 数值失败也是 XF_OK（判定与故障已写入 ctx）
```

**② 成功 ⇒ 写「已收敛」判定 + 故障为空**（`:497-505`）：
```cpp
const XfStatus rv = XfSolver_ReportVerdict(c, static_cast<int32_t>(XF_STEP_CONVERGED), nullptr);
```

**③ 「不臆断」的约定值**（`:186-208`）—— 父层拿不到的量一律取「未知」：
```cpp
fault.stepId = -1;          // 父层不知步序号 ⇒ 与步无关
fault.incId  = -1;          // 父层不知增量号
fault.tryNums = 0;          // 父层不知本增量内的尝试次数
fault.cutbackCount = 0.0;   // 连续切割次数由宿主掌握
fault.dominantDofNums = 0;  // 报告不含主导自由度
fault.contactPairNums = 0;  // 报告不含活动接触对数
```

**④ 故障类别的映射（不臆断，只转发）**（`:184-211` `MapToFault` / `:213-245` `MakeCouplingFault`）。

⚠ **对疲劳族的直接后果（★ 硬约束）**：
- `Fatigue.h` 6 个入口里**只有 ④⑤ 有 `ctx`** ⇒ **只有 `XfFatigue_Life` 与 `XfFatigue_CriticalPlane` 能写判定/故障**；①②③⑥ **物理上无法写故障槽** ⇒ 派工单里的「族每次返回 `XF_OK` 都必须写一次判定」**只对 ④⑤ 成立**，验收判据必须按入口分列。
- `XfConvergeFaultCode`（`include/XF/Solver/Convergence.h:117-133`）逐字枚举实测：`XF_CONV_F_NONE=0 / FORCE_RESIDUAL=1 / DISP_CORRECTION=2 / ENERGY=3 / CONTACT_STATE=4 / CONTACT_CHURN=5 / SLIP=6 / TANGENT_SINGULAR=7 / LINE_SEARCH=8 / ARCLEN=9 / SNAPBACK=10 / NEGATIVE_JACOBIAN=11 / PLASTIC_REMAP=12 / ITER_LIMIT=13 / DISPLACEMENT_CTRL=14` ⇒ **没有任何疲劳域类别** ⇒ 这正是裁定 134 登记项② 点名的 **F3（判定类别映射）未取证**，现实测确认：**没有现成的疲劳类别可映射** ⇒ 要么复用 `XF_CONV_F_ITER_LIMIT`（语义含混），要么扩枚举（**公共冻结头 ⇒ 负责人 + minor + ABI**）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 commit `d8e15cb` 为准；成稿时该行号区间指向枚举 `XfConvergeFaultCode` 的整块定义（`typedef enum` 至闭合花括号，含 `XF_CONV_F_NONE` + 14 个故障类别），至 HEAD 该区间**仍落在同一块**（仅底层类型由无固定类型改为 `: int`，15 个取值与顺序未变）⇒ **本行结论不变，请按符号名 `XfConvergeFaultCode` 核对**。
- `XfConvergeAction`（`Convergence.h:146-160`）实测：`XF_ACT_NONE=0 … XF_ACT_REVIEW_MATERIAL=9 / XF_ACT_REVIEW_MESH=10 / XF_ACT_FIX_MODEL=12` ⇒ **`XF_ACT_REVIEW_MATERIAL`（检查材料曲线）** 是与「疲劳曲线外推 / S-N 反解失败」最贴近的既有动作 ⇒ 复用它**不需要**动公共面。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 commit `d8e15cb` 为准；成稿时该行号区间指向枚举 `XfConvergeAction` 的整块定义（`typedef enum` 至闭合花括号，含 `XF_ACT_NONE` … `XF_ACT_FIX_MODEL` 共 13 个动作），至 HEAD 该区间**仍落在同一块**（仅底层类型改为 `: int`，13 个成员与取值未变）⇒ **本行结论不变，请按符号名 `XfConvergeAction` 核对**。

### 2.4 注释口径怎么落地

`FatigueCurve.cpp:1-43` / `CoupledFault.cpp:1-83` 的盒式头把同一组口径写成了**可检查的句子**：

| 口径 | 逐字出处 |
|---|---|
| **归属写在代码里，不只在散文里** | `FatigueCurve.cpp:11-14` |
| **族只填槽、不分配、不释放** | `FatigueCurve.cpp:16-18`；`CoupledFault.cpp:164-169` |
| **不编造**（报告里没有的量一律取「未知」的约定值） | `CoupledFault.cpp:19-21`、`:186-188` |
| **零分配**（求解路径零分配 ⇒ 栈上定长块 ⇒ 超出明确降级为「不可测」，**不静默截断**） | `CoupledFault.cpp:98-110`、`:373-375`、`:70-75` |
| **确定性**（归约按下标升序串行 ⇒ 逐位可复现） | `FatigueCurve.cpp:28-29`、`:82-94`；`CoupledFault.cpp:29-31`、`:296`、`:458` |
| **诚实边界**（测不到就不测 ⇒ 不据此判不收敛） | `CoupledFault.cpp:481-484` |
| **不回滚**（失败后场半更新 ⇒ 调用方须整族重解） | `CoupledFault.cpp:22-24`、`:404-405` |
| **别名禁令结构上成立** | `CoupledFault.cpp:25-27` |
| **同线程同步**（无文件作用域可变状态、无 RNG、无时间戳、无指针入报告） | `CoupledFault.cpp:29-31` |
| **深拷贝**（逐字段拷贝，不是整结构体赋值 ⇒ 宿主缓冲里的未初始化填充字节不带进内核） | `FatigueCurve.cpp:136-152` |

`FatigueCurve.cpp` 的**可复用小骨架**（族侧最常写的两样东西）：

```cpp
// :86-94 —— 按名查找：按下标升序串行 ⇒ 确定性
int32_t FindEntry(const XfFatigueState* state, const char* name)
{
    for (int32_t i = 0; i < state->count; ++i) {
        if (std::strcmp(state->entries[i].name, name) == 0) { return i; }
    }
    return -1;
}

// :64-80 —— 数据合法性校验：版本化尺寸 + 点数范围 + 升序
bool CurveDataValid(const XfFatigueCurve* curve)
{
    if (curve->structSize != static_cast<int32_t>(sizeof(XfFatigueCurve))) { return false; }
    const int32_t maxPoints = static_cast<int32_t>(sizeof(curve->logN) / sizeof(curve->logN[0]));
    if (curve->points < 3 || curve->points > maxPoints) { return false; }
    for (int32_t i = 1; i < curve->points; ++i) {
        if (!(curve->stress[i - 1] < curve->stress[i])) { return false; }   // NaN 亦被拒
    }
    return true;
}
```

⚠ **口径注意**：`FatigueCurve.cpp:59-63` 明确「`logN[]` **不校验**（头未要求它有序 ⇒ 不自造判据）」—— 但 §6 的 **G-13** 指出：**族侧算寿命需要 `logN` 单调** ⇒ 这是一条**新判据**，不能照抄范例的「不校验」，必须由负责人裁定（要么族侧加校验并登记，要么补公共头契约）。

### 2.5 骨架小结（族侧接线应当长什么样）

1. `#include "XF/Solver/Fatigue.h"` + `#include "SolverInternal.h"`（裸文件名，靠 `src/CMakeLists.txt:258` 的 `target_include_directories(xf_solver PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Solver)` 生效）。
2. `LayerCtxOf(void* ctx)` 形状校验（照抄 `CoupledFault.cpp:116-129`）。
3. `StateOf(c)` / `EnsureState(c)` 取 `XF_FAMILY_FATIGUE` 槽（照抄 `CoupledFault.cpp:137-148` / `:170-182`）。
4. 按名解析曲线：`FindEntry(table, curveName)`（照抄 `FatigueCurve.cpp:86-94`）—— **这就是裁定 134 候选丙的全部内容，公共面零变化**。
5. 判定与故障：成功 → `XF_STEP_CONVERGED` + `nullptr`；数值失败 → 非 CONVERGED + `code != XF_CONV_F_NONE` 的 `XfConvergeFault` ⇒ **返回 `XF_OK`**；写不出故障 → 返回该错误码，**绝不降级 `XF_OK`**。
6. 零分配：栈上定长块，超限明确降级为「不可测」，不静默截断。
7. 确定性：归约按下标升序串行；输出对象先 `memset` 归零。
8. 不臆断：报告/故障里拿不到的量取「未知」约定值。

---

## 3. 依赖链与阻塞

### 3.1 疲劳计算内核：**不存在**（实测）

**实测命令**（在 `E:\MiniMax\XF\src` 全树递归、大小写不敏感）：
```
grep -rniE 'fatigue|rainflow|basquin|miner|fatemi|dirlik|morrow|criticalplane|cyclecount|damage' src/
```
命中 **6 个文件**，逐个核对后**没有一个是疲劳数值内核**：

| 命中文件 | 性质 | 结论 |
|---|---|---|
| `src/CMakeLists.txt` | 构建清单 | 含 `Solver/Fatigue/Stub.cpp` 行 |
| `src/Solver/SolverInternal.h` | 私有头 | 只有 `XF_FAMILY_FATIGUE` 槽与**曲线表**结构 |
| `src/Solver/Analysis/Analysis.cpp` | 编排层 | 分派路径 |
| `src/Solver/FatigueCurve/FatigueCurve.cpp` | 曲线登记 | **只做登记/回读，零数值** |
| `src/Solver/Fatigue/Stub.cpp` | 生成桩 | 6 个入口全 `XF_NOT_IMPLEMENTED` |
| `src/Material/Damage/Stub.cpp` | **L6 材料层**连续损伤（`XfDamage_*`，5 个入口） | 全部 `XF_NOT_IMPLEMENTED`；且它是**材料本构的损伤**，**不是**疲劳的 Miner 累积 ⇒ 不可复用 |

**全仓真实实现文件共 40 个**（`tools/deadopts.py` 实测：`src/ 真实实现文件 40 个 / 函数 619 个（生成桩不计）`）⇒ 覆盖 L0 Core、L1 Math、L2 Linalg、L3 Mesh、L4 Field、L8 Solver —— **L8 真实实现的族只有 6 个**：`Transient` / `Spectral` / `Fluid` / `Heat` / `Coupled` / `CoupledFault` / `FatigueCurve` / `Fault` / `FaultText` / `Convergence` / `Analysis`。

⇒ **结论：疲劳族今天没有任何可复用的数值内核。** 求 S-N 曲线（对数插值 / Basquin 反解）、Miner 线性损伤累积、雨流计数、循环历程装载 —— **四项全部要从零写**，而且**能不能写**取决于正本是否给出可实现口径（§6）。

### 3.2 可复用的现成件（实测存在的底层能力）

| 能力 | 位置 | 对疲劳族的用途 |
|---|---|---|
| 张量运算全套 | `include/XF/Math/Tensor.h`：`XfTensor_VoigtToTensor6`(:151) / `TensorToVoigt6`(:161) / `Contract33`(:65) / `Product33`(:77) / `EquivalentStress`(:140) / `Deviatoric`(:88) / `I1 I2 I3`(:97/:107/:117) / `J2`(:129) | 临界平面法：`σ_n = n·σ·n`（Contract33）、`τ_n = |σ·n − σ_n·n|`（Product33）、Voigt 序互转（`XfFatigue_CriticalPlane` 的 `stress` 正是「长度 = 时程数 × 6，Voigt 序」，`Fatigue.h:192`） |
| 对称 3×3 特征分解 | `include/XF/Math/Tensor.h:177` `XfEigen_Symmetric3`（`src/Linalg/Eigen/Eigen.cpp` 真实实现） | 平面内主应力 ⇒ 幅值/均值分解（`param[2]` 的来源） |
| 判定与故障通道 | `include/XF/Solver/Fault.h:102/:115/:128`（`src/Solver/Fault/Fault.cpp:76/:118/:134` 真实实现） | 族写 ctx 故障槽 |
| 层内接缝 | `src/Solver/SolverInternal.h:309-312`（`Analysis.cpp:1119-1152` 实现） | 族取自己的私有状态槽 / 按名查分析级曲线表 |
| 曲线分析级表 | `src/Solver/FatigueCurve/FatigueCurve.cpp` + `SolverInternal.h:211-228` | 曲线按名解析的**数据源已在**（但只有**登记/回读**，无反解） |

⇒ **可复用件集中在「张量运算」与「判定/接缝」两处；疲劳自己的算法内核无处可借。**

### 3.3 逐项存在性核实（路径 + 行号）

| 件 | 存在？ | 证据 |
|---|---|---|
| `src/Solver/Fatigue/Fatigue.cpp` | ❌ **不存在** | `glob src/Solver` ⇒ `Solver\Fatigue\Stub.cpp` **唯一文件** |
| 疲劳数值内核（S-N 反解 / Miner / 雨流 / 历程装载） | ❌ **不存在** | §3.1 实测 grep |
| `XfCycleSpectrum`（循环历程载体） | ✅ **存在，但未冻结** | `include/XF/Solver/CycleSpectrum.h:144-173`（⚠ **2026-10-22 rev1 起自 L9 `Post/Result.h` 下沉到 L8** · D-10 裁定 138 方案 (a) · 头注 `:21` 自陈「**本头是纯数据类型**：无入口、无状态、**不返码**」）；配套枚举 `XfCycleSpectrumKind`(`include/XF/Solver/CycleSpectrum.h:69-74`)、`XfCycleCountMethod`(`:83-89`) |
| 族槽 `XF_FAMILY_FATIGUE` | ✅ **已定义** | `src/Solver/SolverInternal.h:114`（`XF_FAMILY_FATIGUE = 4`）；`:116` `XF_FAMILY_COUNT = 6` |
| 族私有状态结构体 `XfFatigueState` | ✅ **已存在，但被曲线表占用** | `src/Solver/SolverInternal.h:224-228`；成员只有 `count` + `entries[32]`（`:227`）⇒ **族自己的工作面无处安放** ⇒ 须扩这个结构体（**私有头 ⇒ ABI 零影响**） |
| `XfSolver_AskCtxFamilyState` / `XfSolver_AskFamilyState` | ✅ 声明 + 实现 | 声明 `SolverInternal.h:309-312`；实现 `Analysis.cpp:1119-1152` / 分析句柄版同文件 |
| `tests/Unit/Solver/TestFatigueCurve.cpp` | ✅ 存在（9 个用例） | 覆盖见 §3.6 |
| `tests/Unit/Solver/TestFatigue.cpp` | ❌ 不存在 | 队列项 `L8-FAM-FATIGUE-VERDICT` 的 owns 里已登记（`docs/BACKLOG/queue.json:4106`） |

### 3.4 ★ 族侧「能做什么 / 不能做什么」—— 逐入口裁决

**这是本报告最重要的一张表。** 判据：**该入口的输入是否自带所需的量**。

| 入口 | 输入自带？ | 循环历程载体依赖 | 正本口径是否足够 | ⇒ 族侧能做什么 |
|---|---|---|---|---|
| `XfFatigue_Defaults` | — | ❌ 无 | ✅ 够（默认值就在头里） | **可立即实现**（纯填默认值，零数值） |
| `XfFatigue_RegisterCurve` | — | ❌ 无 | — | ⚠ **建议不做**（§5 批 D：需进程级存储 ⇒ 与三处「不持有进程级状态」口径冲突） |
| `XfFatigue_AskCurve` | — | ❌ 无 | — | ⚠ **建议不做**（同上；且 `TestFatigueCurve.cpp:375` 要求它**看不见**分析级曲线） |
| `XfFatigue_CriticalPlane` | ✅ **自带**：`stress`（时程 × 6，Voigt 序）+ `elemId` + `steps` | ❌ **无** | ⚠ **有公式，但与冻结头的算法不一致**（G-3） | **可实现（受口径裁定约束）**：张量运算在 L1 现成（§3.2）；算法有二选一（固定步长扫描 vs 正本的不动点枚举）⇒ **须负责人裁定** |
| `XfFatigue_Damage` | ✅ **自带**：`loadSpectrum` + `specNums` + `curve` + `kf` | ❌ **无** | ✅ **够**（Miner 公式 `Σ n_i/N_i = 1`，`14 篇:899`） | **可立即实现（唯一能交付"可验证的数值实现"的入口）**；但受 G-1（插值口径）/ G-2（谱布局）/ G-13（`logN` 单调性）三条缺口制约 |
| `XfFatigue_Life` | ❌ **不自带** —— 只有 `ctx`（族私有状态挂载点）+ `curveName` | ✅ **强依赖** | ❌ 不足（G-4 / G-11 / G-12 / G-6） | **暂缓**（§5 批 C） |

⇒ **一句话结论**：
> **族侧今天能做的** = ① 纯结构类（`Defaults`）；② **自带输入的数值类**（`Damage` 的 Miner 累积、`CriticalPlane` 的平面搜索）—— 这两个是本波**唯一可能交付「可外部验证的数值实现」**的地方。
> **族侧今天不能做的** = ① `XfFatigue_Life`（主入口）—— 因为它的输入（循环历程）**既不在公共面入口上、也没有跨层通道**；② 所有**依赖材料卡参数**的模型（ε-N、焊接、裂纹、TMF、平均应力修正）—— 因为**公共面的曲线结构承载不了那些参数**；③ 所有**依赖网格**的东西（网格依赖级别、热点外推）—— 因为 L8 公共面**无网格取值通道**。

### 3.5 ★ 跨层通道缺口（裁定 135 落点与 L8 消费方向的冲突）—— 须如实报出

**实测事实链**：

1. `XfCycleSpectrum` 现落在 **L8 Solver**（`include/XF/Solver/CycleSpectrum.h:144`）—— ⚠ **2026-10-22 rev1 起自 L9 `Post/Result.h` 下沉到 L8**（D-10 裁定 138 方案 (a)）⇒ ⇒ **本条的「L8 include L9 头 = D001 违规」依赖冲突已消解**（**结论**订正留待 `DOC-LINE-REF-STALE`）；疲劳族在 **L8 Solver**（`src/Solver/Fatigue/`）。
2. `tools/depscan.py` 的 **D001 规则判红**：`if dlayer > own: ... "依赖向上（{dep} 属 L{dlayer} > 本文件 L{own}）"`（`depscan.py:101-104`）。L8=8、L9=9（`depscan.py:43-44`；`txt/XF/02_分层架构与数据流.md:33-34` 同源）⇒ **L8 include L9 头 = D001 违规 = 门禁红**。
3. `src/CMakeLists.txt:250`：`target_link_libraries(xf_solver PUBLIC xf_linalg xf_mesh xf_field xf_core)` ⇒ **`xf_solver` 的链接闭包里没有 `xf_post`** ⇒ 就算头能 include，链接也缺符号来源。
4. **实测**：`grep -rn '#include "XF/Post/' src/Solver/ include/XF/Solver/` ⇒ **命中 0 条**（今天 L8 一处都没碰过 L9）。
5. `tools/depscan.py` 当前 **PASS**（142 文件 0 违规）⇒ 这条红线**现在还是干净的**。
6. **正本自己也把 rainflow 放在 L9**：`14 篇 §1.3`（`txt/XF/14_疲劳与寿命设计.md:59-65`）：
   > `L9  Post     名义 → 局部的映射、循环计数（rainflow）、热点提取   ← 本篇 §5/§10`
   > `L8 Fatigue   局部量 → 寿命（材料库 + 模型 + 损伤累积 +  Miner）  ← 本篇 §3/§4/§12`

⇒ **这是本波发现的最重的一处前提冲突，必须如实报出**：

> **裁定 135 把载体放在 L9（合正本 §1.3 的分工），但正本 §1.3 本身隐含「L8 消费 L9 产出的循环历程」这一步 —— 而 XF 的层序纪律（依赖只向下）下，L8 → L9 是被 `depscan` D001 明文判红的方向。**
> ⇒ 「通道已通」只在**曲线**这一条上成立（曲线表在 L8 族私有状态槽里，裁定 134 候选丙靠 `XfSolver_AskCtxFamilyState` 走 L8 内部）；在**循环历程**这一条上**通道并不存在**，且**按现在的落点不能靠加一个 include 解决**。

**可选落法（只列事实面与后果，不代裁）**：

| 落法 | 做法 | 公共面影响 | 门禁影响 | 后果 / 风险 |
|---|---|---|---|---|
| **甲** | L8 族直接 `#include "XF/Post/Result.h"` | 零（只是读已有类型） | ❌ **D001 判红**；`xf_solver` 还需加 `xf_post` 链接（层序倒挂）⇒ 要改 `depscan.py` 的层序表或加显式豁免（**门禁改动是负责人职责**） | 最小改动，但**把一条干净的红线打破**；且「L8 依赖 L9」与 XF 第一纪律正面冲突 |
| **乙** | 循环历程**不进 L8 公共面**：L9 生产者把计数结果**写进 L8 的族私有状态槽**（`XF_FAMILY_FATIGUE`）⇒ L8 族从 `ctx → 族状态表 → 疲劳槽` 读；**载体类型在 L8 私有头另立一份**（或把承载类型下沉到 L8 私有头、L9 的 `XfCycleSpectrum` 成为其公共外壳） | **零公共面变更**（私有头 + 已冻结的公共头都不动） | ✅ D001 不触发（L9 → L8 是**向下**，允许） | ⚠ 代价：① 需要 L9 侧有一个**写入 L8 族私有状态**的入口（今天没有）；② 类型若在两处各定义一份 ⇒ **漂移风险**（须有单一事实源）；③ **L9 → L8 私有头的跨层写通道在 XF 里没有先例**（耦合族那次是 L8 内部）；④ 需要 `src/CMakeLists.txt` 把 `xf_post` 链到 `xf_solver` 之上游（**层序问题依旧**：`xf_post` 位于 `xf_solver` 之下游，链接方向须重新定） |
| **丙** | 族只做寿命评估，循环历程由宿主经**已有公共面**喂进族 | ❌ **不可能**：`XfFatigue_Life` 的原型**没有**历程入口（`Fatigue.h:184-185`）⇒ 改原型 = 候选乙 = 裁定 134 已否决 | — | 已排除 |

⚠ **我不断言乙一定可行**：乙的每一步都需要负责人确认（L9 → L8 的跨层写通道是否可开、类型单一事实源放哪、链接方向怎么定）。**本报告只把「甲会撞 D001、丙不可能、乙是唯一不动公共面签名的候选但代价未清」这三条事实摆出来，裁定归负责人。**

### 3.6 已有单测覆盖了什么（`tests/Unit/Solver/TestFatigueCurve.cpp`）

**9 个用例**（`main` 在 `:397-411`，逐一登记）：

| 用例 | 行号 | 覆盖 |
|---|---|---|
| `CaseDeepCopy` | `:140` | 宿主释放自己的副本后，内核仍能读回**逐字相同**的曲线 ⇒ 把「持有指针」的实现当场判红 |
| `CaseDuplicateName` | `:171` | **同名即失败，绝不静默覆盖**（第二次登记 ⇒ `XF_BAD_PARAM`，原曲线逐字未变，视图地址不变） |
| `CaseCrossAnalysis` | `:199` | 不同分析的同名曲线互不影响（两张表、两个视图地址、内容不同） |
| `CaseAskMissing` | `:228` | 查不到 ⇒ `XF_NOT_IMPLEMENTED`（MILD）且**不写出参**（哨兵保持）；空指针 ⇒ `XF_BAD_PARAM` 且不写出参 |
| `CaseStaleHandle` | `:257` | 分析销毁后 ⇒ `XF_STALE_HANDLE`（登记与回读都失败）；句柄形态非法 ⇒ `XF_BAD_PARAM` |
| `CaseBadParams` | `:278` | `structSize` 不符（+1 / 0）· 点数 < 3（2 / 0）· 应力幅非升序 ⇒ 全部 `XF_BAD_PARAM` |
| `CaseOutOfMemory` | `:319` | 「一直登记到失败」⇒ 失败码必须是 `XF_OOM`（**不写死容量**，只断言失败码来源是容量而非参数） |
| `CaseDeterminism` | `:343` | 同一 (分析, 名字) 两次回读 ⇒ **同一地址 + 逐位相同**（`memcmp == 0`）；且视图 ≠ 宿主缓冲 |
| `CaseOwnershipIsolation` | `:366` | **两张表互不串台**：① 分析级登记的曲线 ⇒ 旧入口 `XfFatigue_AskCurve` 查不到（`:375` 断言 `XF_NOT_IMPLEMENTED`）；② 旧入口登记的曲线 ⇒ 分析级查不到（`:385`）；③ 分析级那条仍可回读 |

⚠ **对本波的两条硬约束**（派工时必须写进验收判据）：

1. **`:375` 是回归锁** ⇒ 若族侧实现了 `XfFatigue_AskCurve`（入口③），它**必须看不见**分析级曲线 ⇒ 需两套独立存储 ⇒ 与「不持有进程级状态」口径冲突（§5 批 D）。
2. **`:379-383` 明确不断言旧入口的返回码**（「旧入口今天是**生成桩**（恒返 `XF_NOT_IMPLEMENTED`）⇒ 这里**不断言**它的返回码（将来它落地后应是 `XF_OK`）⇒ 只断言「两张表互不可见」这一**语义**（今天与将来都成立）」）⇒ ⇒ **实现 `XfFatigue_RegisterCurve` 是被现有测试允许的**，但也**不被要求** ⇒ 保持为桩**不会让任何现有测试变红**。

**该测试文件目前没有任何疲劳数值相关覆盖**（全是曲线登记/回读的归属语义）⇒ **疲劳族的数值行为 today 零测试覆盖**。

### 3.7 设计正本 `txt/XF/14_疲劳与寿命设计.md` 是否足够具体

**结论：部分足够、部分不足。** 逐条列在 §6。摘要：

| 正本段落 | 给了什么 | 够不够写出**可验证的数值实现** |
|---|---|---|
| §2.2（`:85-95`）rainflow 三必答 | 半循环按 0.5、默认 `n_bins=200` 对数分箱、必须同时输出 1D 幅值谱 + 2D 幅-均值直方图 | ⚠ **是「输出形态」规定，不是「计数算法」** ⇒ 够写**输出契约**，不够写**雨流算法**（且雨流按 §1.3 属 L9，不属本族） |
| §2.3（`:97-101`）残余段 | 单独输出一行（`residualHalfCycle`）+ 幅值/均值 + 默认计入 0.5 | ✅ 够（输出侧） |
| §10.1（`:758-764`）PSD 输入 | PSD 必须转成循环计数 | ⚠ 够写**流程**，不够写**公式** |
| §10.2（`:766-772`）三条路 | Dirlik / Morrow / 时域合成 | ⚠ 够写**选型** |
| §10.3（`:774-793`）Dirlik | **公式带省略号**（`√(2 m_0) · ...`、`n · sqrt(m_1/(2·n) ...)`）· D 因子「常见 0.8–1.0 量级，随 n 与谱形而变」 | ❌ **不够** ⇒ **正本未给出可实现的 Dirlik/Morrow 公式** |
| §10.4（`:795-810`）窄带 Rice | 公式**带省略号**（`exp( −σ²/(2σ_rms²) ) ...`）；带宽判据写成「**如** `f_lower/f_upper ≥ 0.1`」⇒ 是举例不是裁定 | ❌ **不够** |
| §12.1（`:895-907`）Miner | `Σ n_i/N_i = 1`；默认 Miner 线性；必须注明所用规则 | ✅ **够**（配合 G-1 的插值口径） |
| §3.1（`:107-121`）Basquin | `σ_a = σ'_f·(2N)^b`；拟合 = 对数线性回归；单位纪律（内部恒 SI Pa，报告双份） | ⚠ **够写 Basquin**，但公共面的曲线是**点表**不是参数 ⇒ 两者不同构（G-1） |
| §6.2（`:469-494`）临界平面 FS | 公式 + 不动点约束 + 全枚举 | ⚠ **有公式**，但**与冻结头的「固定角度步长 36」是两套算法**（G-3） |
| §3.2（`:123-141`）平均应力修正 | Goodman/Gerber/Soderberg 公式 + 裁定（默认 Goodman / 三者同时输出 / σ_UTS 与 σ_YS 缺失时拒绝计算） | ❌ **不够**：σ_UTS / σ_YS **公共面无处可取**（`XfFatigueCurve` 只有 `eModulus` 与 `nuRatio`）⇒ 按正本裁定 4，这三种修正**全部不可算** |
| §18.1 TBD-1（`:1161`） | 网格依赖级别切换阈值 `K_f` **待裁定** | ❌ **不够** |
| G-1 缺口表（`:1173`） | 循环历程载体 = L9 新增 `XfCycleSpectrum` | ✅ 载体设计有正本答案（已由裁定 135 落地为草稿） |

⇒ **逐条缺口清单见 §6。**

---

## 4. 与桩的切换面（`tools/gen_stub.py` 行为 + CMakeLists 上下文）

### 4.1 桩现在覆盖几个入口（逐个）

`src/Solver/Fatigue/Stub.cpp` 覆盖 **`Fatigue.h` 的全部 6 个入口**：

| # | 入口 | 桩定义行号 | 桩返回 |
|---|---|---|---|
| 1 | `XfFatigue_Defaults` | `:39-43` | `XF_NOT_IMPLEMENTED` |
| 2 | `XfFatigue_RegisterCurve` | `:45-49` | `XF_NOT_IMPLEMENTED` |
| 3 | `XfFatigue_AskCurve` | `:51-55` | `XF_NOT_IMPLEMENTED` |
| 4 | `XfFatigue_Life` | `:57-61` | `XF_NOT_IMPLEMENTED` |
| 5 | `XfFatigue_CriticalPlane` | `:63-68` | `XF_NOT_IMPLEMENTED` |
| 6 | `XfFatigue_Damage` | `:70-75` | `XF_NOT_IMPLEMENTED` |

桩文件盒式头自陈（`Stub.cpp:6` / `:10-12` / `:31`）：「实现 `Fatigue.h` 全部入口」·「本文件实现 `Fatigue.h` 的全部 **6** 个入口」·「2026-10-12 rev1 自动生成（覆盖 **6** 个入口）」；哨兵行 `:33`（`// XF_STUB_GENERATED 1`）；生成标记 `:28`（`tools/gen_stub.py`）。

**实测交叉验证**：`python3 tools/gen_stub.py --report --root .` ⇒ `Solver/Fatigue.h  声明 6 / 真实 0 / 桩 6  → src/Solver/Fatigue/Stub.cpp`（与桩文件自陈一致）。

### 4.2 生成器行为（逐条核实，行号分 [工作区]/[HEAD] 两套）

#### ① 「已实现」的判据 = **在构建里**（这是接线波次最关键的一条）

- `built_sources(root)`（**[工作区]** `gen_stub.py:485-519` / **[HEAD]** 同函数）解析 `src/CMakeLists.txt`：
  - 逐行列出的 `*.cpp` = 显式成员（`:508` 正则）
  - `file(GLOB_RECURSE …)` 的模式 = 目录前缀规则（`:509-511`）
  - **解析失败 ⇒ raise `BuildManifestError` ⇒ 不写盘、退出码 2**（`:512-515`、`:888-892`）
- `real_implementations(src)`（`:526-543`）扫 `src/**/*.cpp`，**跳过生成文件**（`:537-538`），**且只认在构建里的**（`:539-540` 注释：「在飞实现（树上有、构建外）⇒ 其桩仍必需」）。

⇒ ★ **派工单里的规则已逐字核实**：**只有 `src/CMakeLists.txt` 的 SOURCES 里列出的 .cpp 才算「已实现」** ⇒ **族侧文件落地 ≠ 被认作已实现** ⇒ **接线（改 CMakeLists）没做，桩就还在**。

#### ② 部分实现时：桩**留在原地**并被改写；全部实现时：**整份桩文件被删**

- `render_all`（**[工作区]** `:841-873` / **[HEAD]** `:817-847`）：
  ```python
  for d in h.decls:
      if d.name in real or d.gap: continue     # 已实现 / 契约缺口 ⇒ 不出桩
      ...
      stubs.append(d)
  if not stubs:
      continue                                  # ← 本头没有待桩入口 ⇒ **不产出任何文件**
  ```
- `run`（写模式，**[工作区]** `:924-949` / **[HEAD]** `:898-923`）：
  ```python
  for path, (text, _) in sorted(wanted.items()):      # 写入 / 刷新
      ...
  for f in sorted((root / "src").rglob("Stub.cpp")):
      if is_generated(f) and f not in wanted:
          f.unlink()                                  # ← **整份删除**
  ```
- `--check` 模式（**[工作区]** `:982-990`）会把这两种情况**分别点名**：
  - 「多余的桩 `src/.../Stub.cpp`（公共头已无待桩入口，本文件应删除）」← 桩该删没删
  - 「缺失的实现 `XfFatigue_xxx`（公共头有声明、无真实实现、也无桩）」← 桩该留没留（因为 .cpp 没进构建）

⇒ **对疲劳族的两种情形（逐条结论）**：

| 情形 | 接线后桩应剩 | 生成器行为 |
|---|---|---|
| **6 个入口全实现** | **0 个** | `if not stubs: continue` ⇒ 不产出文件；写模式下 `unlink()` **整份删除 `src/Solver/Fatigue/Stub.cpp`** ⇒ ⇒ **`src/CMakeLists.txt` 的 `Solver/Fatigue/Stub.cpp` 行必须同批删掉**，否则 CMake 报 "Cannot find source file" |
| **只实现一部分**（例如只做 ①④⑥） | 剩下的那几条 | 桩文件**留在原地并被改写**（只保留未实现入口）；**但 `src/CMakeLists.txt` 的那行要保留**（文件还在） |
| **族侧 .cpp 已写但没进 CMake SOURCES** | 全部 6 个（**不变**） | 该 .cpp **不算「已实现」**（不在构建里）⇒ 桩照旧 ⇒ **`gen_stub --check` 仍绿，但族侧代码根本没被链接** ⇒ ★ **假绿陷阱**：门禁不会提醒你"忘了接线" |

⇒ ★ **接线波次的硬性次序（不可颠倒）**：
1. 族侧 `.cpp` 写好 → 2. **`src/CMakeLists.txt` 的 SOURCES 换行**（加族侧 .cpp、删/留桩行）→ 3. **跑生成器**（`gen_stub.py` 写模式）刷新/删除桩 → 4. `gen_stub --check` 必须绿。
**漏掉第 2 步 ⇒ 第 4 步会红（「缺失的实现」）；先跑第 3 步再改第 2 步 ⇒ CMake 断链。** ⇒ **第 2 步是负责人的职责**（派工单已如此规定）。

#### ③ ⚠ 桩文件盒式头的措辞：**工作区版已修好，HEAD 版会自证假账**

- **[HEAD] `d8e15cb`**：`render_stub(h, stub_decls, entry_count)`（`:603`、`:845`）—— `entry_count` 传的是 **`len(h.decls)`（该头声明总数）**，而文件正文只渲染 `stub_decls`（待桩子集）⇒ ⇒ **部分实现后，桩文件仍写「本文件实现 `Fatigue.h` 的全部 6 个入口」「自动生成（覆盖 6 个入口）」** ⇒ **同一份文件自证假账**（读者会以为该头还全无实现）。
- **[工作区]**：`render_stub(h, stub_decls, entry_count, real_n=0, gap_n=0)`（`:603-604`），并在 `:612-636` 补了**部分覆盖措辞**：
  ```python
  full = len(stub_decls) == entry_count
  if full: ... "全部 {entry_count} 个入口"
  else:
      duty      = f"骨架期桩实现：实现 {h.rel.stem}.h 的 {len(stub_decls)} 个待桩入口，…"
      scope_note= f"**本文件实现 {h.rel.stem}.h 的 {len(stub_decls)} 个待桩入口**（该头共 {entry_count} 个入口：…）"
      changelog = f"自动生成（覆盖 {len(stub_decls)} 个待桩入口 / 该头共 {entry_count} 个）"
  ```
  注释里写明了动机（`:613-617`）：「一旦该头的部分入口被真实实现摘掉，桩文件仍写"全部 N 个入口"，则**同一份文件自证假账**」。

  **实测佐证**：`src/Solver/Coupled/Stub.cpp`（工作区已改）盒式头 `:6` = 「实现 `Coupled.h` 的 **9 个待桩入口**」、`:11` = 「本文件实现 `Coupled.h` 的 9 个待桩入口（该头共 10 个入口：1 个已有真实实现、本文件覆盖 9 个待桩入口）」、`:32` = 「自动生成（覆盖 9 个待桩入口 / 该头共 10 个）」⇒ ⇒ **部分覆盖措辞已在工作区生效**。

⇒ ★ **接线波次的前置条件**：**必须先把工作区版 `tools/gen_stub.py` 合入**（或至少让它先被负责人接受），否则部分实现后 `src/Solver/Fatigue/Stub.cpp` 的盒式头会说谎 ⇒ 会被评审当场抓住。

### 4.3 `src/CMakeLists.txt` 上下文（带行号）

`xf_solver` 目标的 SOURCES 块：**`:217`**（`xf_add_library(xf_solver SOURCES`）→ **`:249`**（`)`）。

```
216: # ── L8 Solver：静力·非线性·屈曲·模态·瞬态·显式·热·流·耦合·优化·疲劳 ──────
217: xf_add_library(xf_solver SOURCES
218:     Solver/Analysis/Analysis.cpp
219:     Solver/Convergence/Convergence.cpp
220:     Solver/Coupled/Stub.cpp
221:     # ✅ `Solver/Coupled/Coupled.cpp` **已接线**（2026-10-21，负责人集成验证 · 裁定 137）：
...
227:     Solver/Coupled/Coupled.cpp
228:     # ✅ `Solver/Coupled/CoupledFault.cpp` **已接线**（2026-10-21，负责人集成验证 · 裁定 131）：
...
232:     Solver/Coupled/CoupledFault.cpp
233:     Solver/Explicit/Stub.cpp
234:     Solver/Fault/Fault.cpp
235:     Solver/FaultText/FaultText.cpp
236:     Solver/Fatigue/Stub.cpp            ← ★ 疲劳族桩的当前唯一构建成员
237:     # ✅ `Solver/FatigueCurve/FatigueCurve.cpp` **已接线**（2026-10-21，负责人集成验证 · 裁定 130）：
238:     #   疲劳曲线的**分析级**登记与回读落地（裁定 115 丙-3）⇒ **`Solver/FatigueCurve/Stub.cpp`
239:     #   已同批摘除**（桩与实现同批切换）。曲线表住在**族私有状态槽**
240:     #   `XF_FAMILY_FATIGUE`（分配点唯一在分析层 ⇒ 随分析 Arena 释放）。
241:     Solver/FatigueCurve/FatigueCurve.cpp
242:     Solver/Fluid/Fluid.cpp
243:     Solver/Heat/Heat.cpp
244:     Solver/LayerCtx/LayerCtx.cpp
245:     Solver/Nonlinear/Stub.cpp
246:     Solver/Optimization/Stub.cpp
247:     Solver/Spectral/Spectral.cpp
248:     Solver/Transient/Transient.cpp
249: )
250: target_link_libraries(xf_solver PUBLIC xf_linalg xf_mesh xf_field xf_core)
251: target_compile_definitions(xf_solver PRIVATE XF_LAYER=8)
252: # ⚠ **层内私有头的包含路径**（**与 L2 同构的既有范式**，见裁定 3 / G9-SEAM）：
253: #   `src/Solver/SolverInternal.h` 收容 L8 的族私有状态表（内核私有，**不入 include/**、
254: #   **不进 ABI 快照**、内部符号保持内部）⇒ 使用者以**裸文件名** include
255: #   （`#include "SolverInternal.h"`）⇒ 包含路径加 `src/Solver`。
...
258: target_include_directories(xf_solver PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Solver)
```

⚠ 三点必须注意：
1. **`:236` 就是接线波次要改的那一行**（或删）。**改 CMakeLists 是负责人的职责**（派工单明文）。
2. **`:250` 没有 `xf_post`** ⇒ 与 §3.5 的跨层缺口直接相关。
3. **`:258` 是 `#include "SolverInternal.h"` 能工作的原因** ⇒ 族侧 .cpp 若要取族槽，**必须**能被这条路径找到（`src/CMakeLists.txt:258` 的 `target_include_directories` 是 **PRIVATE**，只对 `xf_solver` 目标生效 ⇒ 族侧 .cpp **必须**编进 `xf_solver` 目标，否则裸文件名 include 失败）。
4. **同款范式先例已在仓内**：`src/CMakeLists.txt:221-232`（耦合族两次接线）与 `:237-241`（疲劳曲线族接线）⇒ ⇒ **「桩与实现同批切换」是本仓既有的、已验证过的切换面范式** ⇒ 疲劳族照此办理即可。

---

## 5. 实现波的建议批次划分

> **说明**：以下划分是**取证结论 + 建议**，**不代替裁定**。凡涉及公共面契约、层序通道、算法二选一的地方，标为「**须负责人裁定**」，并给出该裁定未下时的**阻塞后果**。

### 5.0 批次总览

| 批 | 内容 | 能否交付**可验证的数值实现** | 前置 | 建议 |
|---|---|---|---|---|
| **A** | `XfFatigue_Defaults` + `XfFatigue_Damage` | ✅ **能**（Miner 累积，oracle = 解析值） | G-1（插值口径）/ G-2（谱布局 + `kf` 语义）/ G-13（`logN` 单调性）**三条小裁定** | **可派**（裁定落下后） |
| **B** | `XfFatigue_CriticalPlane` | ✅ **能**（oracle = 解析可判的方向与幅值） | **G-3（算法二选一）** 须裁定 | **可派**（与 A 同文件 ⇒ 建议合并派） |
| **C** | `XfFatigue_Life`（主入口） | ❌ **不能** | C-1~C-7（§5.4） | **暂缓** |
| **D** | `XfFatigue_RegisterCurve` / `XfFatigue_AskCurve` | — | 进程级存储归属未裁 | **建议保持为桩** |

### 5.1 批 A ｜`XfFatigue_Defaults` + `XfFatigue_Damage`

**改哪些文件**

| 文件 | 动作 | 归属 |
|---|---|---|
| `src/Solver/Fatigue/Fatigue.cpp` | **新建** | 组员 |
| `tests/Unit/Solver/TestFatigue.cpp` | **新建** | 组员 |
| `src/Solver/SolverInternal.h` | **改**（扩 `XfFatigueState`：追加族工作面；**私有头 ⇒ ABI 零影响**） | 组员（⚠ 与 `L8-FAM-COUPLED-VERDICT` 串行，见 §5.5） |
| `tools/deadopts.py` | **改**（登记 `XfFatigueConfig` 未消费字段，**必须同批**） | 组员 |
| `include/XF/Solver/Fatigue.h` | **改**（**仅散文/失败矩阵块**；**原型一字不动** ⇒ ABI 零影响） | ⚠ **公共面冻结是负责人职责**（队列 `L8-FAM-FATIGUE-VERDICT` 的 owns 允许改散文 + 矩阵块） |
| `src/CMakeLists.txt` | **改**（`:236` 换行：`Solver/Fatigue/Stub.cpp` → `Solver/Fatigue/Fatigue.cpp`） | ⚠ **负责人**（派工单明文） |
| `src/Solver/Fatigue/Stub.cpp` | **由生成器自动删除**（§4.2） | 自动 |

**验收判据（每条都必须能由外部 oracle 验证；「跑通即算过」不成立）**

1. **`XfFatigue_Defaults` 的 oracle = 公共头散文本身**（`Fatigue.h:133`）：逐字段断言 `kind == XF_FAT_SN`、`multiaxial == XF_MPFA_CRITICAL_PLANE`、`meanStress == XF_MEAN_NONE`、`angleSteps == 36`、`structSize == sizeof(XfFatigueConfig)`。
   ⇒ **oracle 不是「实现自己说什么」而是「冻结头承诺什么」** ⇒ 实现若改了默认值，断言立刻红。
2. **`cfg == NULL` ⇒ `XF_BAD_PARAM` 且不写出参**（哨兵保持）⇒ oracle = `Fatigue.h:132`。
3. **`XfFatigue_Damage` 的数值 oracle = 解析值**（构造可手算的曲线与谱，**不依赖实现自身输出**）：
   - 曲线 3 点：`logN = {3, 5, 7}`、`stress = {100, 200, 400}`（**线性应力**，便于手算）；`fatigueLimit` 取 0。
   - 谱 1 条：n = 1000、σ_a = 200 ⇒ σ_a **恰在第 2 点** ⇒ N = 10⁵（精确命中，无插值）⇒ 损伤 D = 1000/100000 = 0.01（相对容差 1e-12）⇒ `lifeTotal` = 100000。
     ⇒ **oracle 是闭式解析值** ⇒ 实现插值口径写错、改了归约次序、或漏了 1/N 都会红。
4. **归约次序的 oracle = 逐位相等**：同一 3 条谱**打乱次序**重算 ⇒ `damage` 与 `lifeTotal` **逐位相同**（`memcmp`）。
   ⇒ oracle = `Fatigue.h:219-220` 的逐字承诺（「**按幅值降序归约**以保逐位一致」）。
   ⇒ **隔离变异（≥3 组，队列硬要求）**：把「降序」改成「升序」⇒ 断言必须红（**红不了 ⇒ 断言无牙 ⇒ 拒收**）。
5. **曲线外推 ⇒ `XF_MATH_DOMAIN` 且不写出参**（哨兵保持）⇒ oracle = `Fatigue.h:217-218` + 矩阵 `:237`。
6. **`kf` 截断**：算得寿命 > `kf` ⇒ `lifeTotal == kf` ⇒ oracle = `Fatigue.h:214` 的逐字承诺（**口径需先定，见 G-2(b)**）。
7. **`damage` 语义**：> 1 即失效（`Fatigue.h:215`）⇒ 单条谱给一个必然 > 1 的 n ⇒ 断言 `damage > 1` 且 `lifeTotal` 落在规定区间。
8. **判定纪律按入口分列**：本批两个入口**都没有 `ctx` 形参** ⇒ **物理上无法写故障槽** ⇒ 验收判据**不得**对它们要求「返 `XF_OK` 就写判定」（派工单的通用表述在此不适用）。
9. **`deadopts` 登记**：`XfFatigueConfig` 的 `multiaxial` / `meanStress` / `angleSteps` / `notchR` / `weldThroat` / `kT` / `useFpm` 若未消费 ⇒ **必须同批登记**（实测：`tools/deadopts.py` 当前**零条** Fatigue 登记；族侧一落地、这些字段被 const 接收却未读 ⇒ 门禁立刻报 ⇒ 登记是**验收项**不是事后补）。
10. **门禁**：`gen_stub --check` 绿（**且桩文件已按 §4.2 处理**）· `lint` 0 · `plancheck` 0 · `matrix_geom --check` 0 违规 · `abi --check` **与基线逐字一致**（本批不动公共面签名 ⇒ ABI 条目零变化）· `depscan` 0 违规 · `ctest --preset dev` 全绿。

### 5.2 批 B ｜`XfFatigue_CriticalPlane`（建议与批 A 合并派）

**为什么建议合并**：与批 A **同一个 `.cpp`**、同一个族私有状态、同一个 CMake 行 ⇒ 拆成两批只是让两次接线各动一次同一个文件 ⇒ **无收益**。合并后**桩文件一次性消失**（§4.2）。

**前置（须负责人裁定 G-3）**：冻结头承诺「**固定角度步长**（默认 36 步）」（`Fatigue.h:106`、`:188`、`:198-199`），正本 §6.2 给的是 Fatemi-Socie「**不动点 + 全枚举**」（`14 篇:471-494`）⇒ **两套算法，结果不同** ⇒ 二选一：
- **选「固定步长扫描」** ⇒ 与冻结头一致 ⇒ 但正本 §6.2 的不动点约束落不了 ⇒ **非保守**（正本 :493-494 明写「不做不动点约束的实现会漏掉最危险平面 ⇒ **非保守**」）。
- **选「正本不动点枚举」** ⇒ 保守且合正本 ⇒ 但**与冻结头的 `angleSteps` 承诺冲突** ⇒ 要改冻结头散文（公共面职责）。

**验收判据（oracle = 解析可判）**

1. **单轴拉伸**时程（σxx = 100 / −50 交替，σyy = σzz = 0）⇒ 临界平面法向的 y、z 分量 ≈ 0、x 分量 ≈ ±1 ⇒ **oracle = 力学解析**（单轴时最大剪应力面必过轴向）。
2. **纯剪切**（σxy 交替，其余 0）⇒ 法向 ≈ ±z ⇒ **oracle = 力学解析**。
3. **幅值**：单轴 ⇒ `param[0] == (σmax − σmin)/2` ⇒ **oracle = 闭式**。
4. **确定性**：同一输入两次调用 ⇒ `normal` 与 `param` **逐位相同**（`memcmp`）⇒ oracle = `Fatigue.h:198-199` 的「保证确定性」承诺。
5. **符号约定**：头注 `:200-201` 承诺「使第三剪应变为正」⇒ 同一输入恒同号（断言可复现，不规定具体符号）。
6. **`steps < 2` ⇒ `XF_BAD_PARAM` 且不写出参**；`stress == NULL` / `normal == NULL` / `param == NULL` ⇒ 同 ⇒ oracle = `Fatigue.h:196-197`。
7. **判定纪律（本入口有 `ctx` ⇒ 适用）**：
   - 成功 ⇒ `XF_Solver_AskVerdict` 读回 `outcome == XF_STEP_CONVERGED` 且**故障为空**（`Fault.h:98` 的「判定为已收敛时故障必须为空」）；
   - 数值失败 ⇒ 入口仍返 **`XF_OK`**，读回的 verdict **非 CONVERGED** 且 `fault.code != XF_CONV_F_NONE` ⇒ **oracle 是宿主侧读回的成对结构**，不是实现内部的返回值；
   - **写不出故障 ⇒ 绝不降级 `XF_OK`**（`Fault.h:96-99`、裁定 52⑤）。
8. **不臆断**：故障里族拿不到的量取「未知」约定值（如 `stepId = -1`、`incId = -1`、`tryNums = 0`）⇒ 照抄 `CoupledFault.cpp:197-208` 的口径。
9. **门禁**：同批 A 第 10 条。

### 5.3 批 C ｜`XfFatigue_Life`（主入口）—— **暂缓**

**阻塞清单（逐条带证据）**

| # | 阻塞 | 证据 | 谁能解 |
|---|---|---|---|
| **C-1** | ★ **循环历程的跨层通道未裁定**（L9 载体 → L8 消费，D001 判红） | §3.5；`depscan.py:101-104`；`src/CMakeLists.txt:250`；实测 L8 include L9 = 0 处 | **负责人**（公共面/层序） |
| **C-2** | 正本 §5.5（`:423-434`）给了「幅-均值谱 → Neuber → SWT → Miner」的完整流程，但**依赖材料单调拉伸曲线 f(ε)** ⇒ 缺口表 **G-5**（`14 篇:1177`）明写「无该查询入口 ⇒ Neuber 必须有它」⇒ **Neuber/SWT 路径不可算** | `14 篇:349-366`、`:423-434`、`:1177` | **负责人**（补 L6 材料卡曲线字段或裁定放弃 ε-N 路径） |
| **C-3** | `XfFatigueResult` **无网格尺寸字段、无 `gridDependenceLevel`** ⇒ `Fatigue.h:180-181` 的硬 `@warning` 与正本 §5.4 裁定 2（`14 篇:419`）**无法兑现** | `Fatigue.h:116-127`、`:180-181`；`14 篇:410-421` | **负责人**（扩结果结构 = ABI 变更，或降级散文） |
| **C-4** | 正本 ADR-10（`14 篇:1147`）「寿命输出**分布 + 保守性标记表**，不是单值」+ §3.2 裁定 3（`:140`）「三种修正同时输出」⇒ `XfFatigueResult` 只有 `lifeMin/lifeAtMax/damage/safetyUsed/planeAngle/hotElemId` ⇒ **承载不了** | `Fatigue.h:121-126`；`14 篇:140`、`:1147` | **负责人** |
| **C-5** | **F3（判定类别映射）**：`XfConvergeFaultCode` **无疲劳域类别**（实测枚举 15 项全列）⇒ 只能复用 `XF_CONV_F_ITER_LIMIT`（语义含混）或扩枚举（**公共冻结头 ⇒ minor + ABI**） | `include/XF/Solver/Convergence.h:117-133` ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 commit `d8e15cb` 为准；成稿时该行号区间指向枚举 `XfConvergeFaultCode` 的整块定义（`typedef enum` 至闭合花括号，含 `XF_CONV_F_NONE` + 14 个故障类别），至 HEAD 该区间**仍落在同一块**（仅底层类型由无固定类型改为 `: int`，15 个取值与顺序未变）⇒ **本行结论不变，请按符号名 `XfConvergeFaultCode` 核对**。 | **负责人** |
| **C-6** | `Fatigue.h:178` 承诺 `XF_MATH_NO_CONVERGE`（矩阵 `:235` 亦列）⇒ 与「数值失败不是状态码 ⇒ 返 `XF_OK` + 判定 + 故障」范式**正面冲突** ⇒ 撤承诺 = 改冻结散文 + 矩阵块 | `Fatigue.h:178`、`:235`；`Fault.h:96-99`；`CoupledFault.cpp:437-444` | **负责人** |
| **C-7** | 平均应力修正需 `σ_UTS` / `σ_YS` ⇒ `XfFatigueCurve` 只有 `eModulus` 与 `nuRatio` ⇒ **无处可取** ⇒ 正本 §3.2 裁定 4 要求「拒绝计算并报缺数据」 | `Fatigue.h:95-96`；`14 篇:141` | **负责人**（或裁定：默认路径不做平均应力修正） |

⇒ **建议**：把批 C 拆成 **C-0（负责人：裁 C-1 + C-3 + C-4 + C-5 + C-6 + C-7 的公共面部分）** 与 **C-1（组员：族侧实现）**；**C-1 在 C-0 完成前不可派工**（否则组员会在没有输入通道、没有判定类别、没有结果字段的情况下硬写 ⇒ 必然返工）。

### 5.4 批 D ｜`XfFatigue_RegisterCurve` / `XfFatigue_AskCurve` —— **建议保持为桩**

**理由（三条，均有逐字证据）**：
1. **需要一份进程级存储** ⇒ 与三处「不持有进程级状态」的口径正面冲突：`FatigueCurve.h:30-32`（「**本入口不持有任何进程级状态**…进程级注册表（旧入口）不参与本入口的读路径，**两者互不串台**」）· `FatigueCurve.cpp:12-14`（「本文件**不持有任何进程级注册表**」）· `SolverInternal.h:20-23`（「族只填自己的槽，不分配、不释放」）。
2. **两张表必须互不可见** ⇒ `tests/Unit/Solver/TestFatigueCurve.cpp:375` 断言：分析级登记的曲线 ⇒ 旧入口 `XfFatigue_AskCurve` 查不到 ⇒ ⇒ 实现旧入口**必须**另建独立存储。
3. **正本/冻结头已把它冻结为非规范**：`Fatigue.h:149-151`（「**保留仅供 ABI 兼容**…**新代码不得**用它登记将要参与分析的曲线」）· `Fatigue.h:164-166`（同款）· `FatigueCurve.h:17-23`（同款 + 「宿主若『登记成功却在族里查不到曲线』，原因是**登记错了入口**，这不是缺陷」）。

**代价核算（实测）**：桩保留 ⇒ `src/Solver/Fatigue/Stub.cpp` 仍在 ⇒ `gen_stub --check` **仍绿**（实测今天就绿：公共头 66 / 入口 439 / 真实实现 242 / 桩 235 / 桩同步问题 0 处）⇒ ⇒ **保持为桩没有任何门禁代价**。

**若负责人坚持实现**，须先裁定：进程级注册表放哪（文件作用域静态？另一个族槽？另一个头？）、谁分配、谁释放、如何与分析级表隔离、如何满足「不持有进程级状态」的三处措辞。**本报告不断言可行。**

### 5.5 ★ 与其它在飞批次的文件所有权冲突排查

**实测**（`docs/BACKLOG/queue.json`，183 项；`policy.maxParallel = 4`）：

| 队列项 | status | owns | 与疲劳族的冲突面 |
|---|---|---|---|
| `L8-FAM-FATIGUE-VERDICT` | **blocked** | `src/Solver/Fatigue/Fatigue.cpp` · `include/XF/Solver/Fatigue.h` · `tests/Unit/Solver/TestFatigue.cpp` | ★★ **本报告建议的批 A/B 的三个文件全部落在这个队列项的 owns 内** ⇒ ⇒ **派工前必须先把这个队列项的 owns 拆开**（否则要么与该 owner 撞车，要么同一活被派两遍）。其 `blockedBy` 现为 `["L9-CYCLE-SPECTRUM-TYPE"]`（`:4124-4126`）⇒ **裁定 135 后它就该解锁** ⇒ 建议**由本波拆出的批 A/B 直接承接它的 owns**，而不是另开新项 |
| `L8-FAM-COUPLED-VERDICT` | **ready** | `src/Solver/Coupled/Coupled.cpp` · `include/XF/Solver/Coupled.h` · `tests/Unit/Solver/TestCoupled.cpp` | ⚠ **无文件重叠**；但其 readScope 含 `src/Solver/SolverInternal.h`（**可追加** `XF_FAMILY_COUPLED`，`:4146`）⇒ ★ **它是唯一可能与疲劳族撞同一私有头的在飞项 ⇒ 两族必须串行**。⚠ 注意：队列 notes 原写「都要动 `Analysis.cpp` 的分派路径」⇒ **实测本波不需要动 `Analysis.cpp`**（族私有状态槽与接缝都已就位）⇒ **冲突面从 `Analysis.cpp` 转移到 `SolverInternal.h`，实质不变** |
| `L9-CYCLE-SPECTRUM-TYPE` | **ready** | `include/XF/Post/Result.h` · `tests/Unit/Post/TestResultModel.cpp` | ⚠ **无文件重叠**（工作区已改 `Result.h` ⇒ **疲劳族不得碰该头**）；但若 §3.5 的落法选「乙」，需要 L9 侧新增「写入 L8 族私有状态」的入口 ⇒ 那是**该队列项**的 owns ⇒ **不得由疲劳族组员代办** |
| `SOLVER-FAMILY-SLOT-MIGRATION` | done | （曾 owns `src/Solver/SolverInternal.h`） | ✅ **已结案** ⇒ `SolverInternal.h` 当前**无在飞 owner** ⇒ 疲劳族可独占修改（但仍须与 `L8-FAM-COUPLED-VERDICT` 串行） |
| `DOC-SOLVER-REF-FOLLOWUP` | ready | `txt/XF/{09,13,03,00}_*.md` | ✅ 无重叠 |
| `FAILMATRIX-02` / `OPER-VALUETYPE` / `ITER-VTABLE2` / `PUSH-HOLD` | blocked/ready | Linalg / 队列 | ✅ 无重叠 |

**另两条硬约束**：
- **`src/CMakeLists.txt` 是所有接线批次的共同写入面** ⇒ ⇒ **只能由负责人集中改**；并行组员改同一 CMakeLists 必然冲突（派工单已明文规定接线是负责人职责）。
- **`tools/deadopts.py`**：全仓只有一个文件，登记项是追加式 ⇒ 疲劳族与其它族**同文件** ⇒ 登记动作须**与其它在飞登记项合并提交**（或串行）。

**并行建议（≤ 3 个并发组员）**：
- 组员 1：**批 A+B**（`src/Solver/Fatigue/Fatigue.cpp` + `tests/Unit/Solver/TestFatigue.cpp` + `src/Solver/SolverInternal.h` + `tools/deadopts.py`）
- 组员 2：**不与疲劳族并发**（`L8-FAM-COUPLED-VERDICT` 须等组员 1 交还 `SolverInternal.h`）⇒ 或把 `SolverInternal.h` 的改动**整体交给组员 1**、组员 2 只读 ⇒ 需负责人裁 `SolverInternal.h` 的归属。
- 组员 3：**批 C-0 的取证/设计部分**（把 §6 的缺口清单转成公共面设计选项）—— 但这属于**公共面契约设计 ⇒ 负责人职责 ⇒ 不派组员**（队列 notes 反复强调：「**公共面冻结是负责人职责**」）。

⇒ ⇒ **净结论：疲劳族接线波次**同时**最多只能开 1 个组员**（文件高度集中），**可并行的只有 `L9-CYCLE-SPECTRUM-TYPE`（不同文件、不同头）**。这与「最大化并行」的口径存在张力，但**不是本波能解决的**（根因是疲劳族的 6 个入口全挤在一个 `.cpp` + 一个私有头 + 一个 CMake 行上）⇒ **如实登记，供负责人裁量**。

---

## 6. 附录：正本口径缺口清单

> **判据**：一条口径「够用」= **能写出结果可由外部 oracle 复算的数值实现**。
> **不够** = 需要正本之外的补充信息、或正本自身矛盾、或公共面承载不了。
> 每条给出：缺口 → 证据（路径:行号）→ **后果** → **谁能解**。

### G-1 ★ S-N 曲线的**插值口径**未给出（且正本与公共面**不同构**）

- **正本**：`14 篇 §3.1`（`:107-121`）给的是**参数化** Basquin `σ_a = σ'_f·(2N)^b` + §3.3（`:143-160`）的**三段式**（数据卡声明段数与每段 `(σ'_f, b)` 与切点 `N`）⇒ **参数化**。
- **公共面**：`XfFatigueCurve`（`Fatigue.h:89-98`）是**点表**：`logN[32]` + `stress[32]` + `points` ⇒ **点表**。
- ⇒ **正本与公共面不同构** ⇒ 正本**没有给「点表 → 寿命」的插值口径**。具体缺：
  1. `stress[]` 是**应力幅**还是**对数应力幅**？头注 `Fatigue.h:93` 写「对数应力幅**或应变幅**」⇒ **二义**。
  2. 插值以哪条为自变量？头注只承诺 `stress[]` **升序**（`:93`），**不承诺 `logN[]` 单调** ⇒ `N(σ_a)` 可能多值。
  3. 插值形式（在 log-log 上分段线性？分段三次？逐段 Basquin？）—— **正本未给**。
  4. `fatigueLimit` 的语义：头注 `:94` 写「疲劳极限（低于此循环数视为无限寿命）」⇒ **「低于此循环数」与「疲劳极限」的常规定义（应力阈值）矛盾** ⇒ 正本 §3 **未定义**该字段。
- **后果**：批 A 的 `XfFatigue_Damage` **无法定口径** ⇒ 若组员自选插值 ⇒ **数值不可复现** ⇒ 违反「可验证的数值实现」这一验收底线。
- **谁解**：**负责人**（补正本或补公共头散文；插值口径属**可观察的数值契约**，放公共头最合适）。

### G-2 ★ `XfFatigue_Damage` 的**入参语义**在公共面**未定义**

1. **`loadSpectrum` 的布局未定义**：头注 `Fatigue.h:211` 只写「载荷谱（循环数 n_i 与应力幅 σ_a_i；**长度 = 谱长**）」，而 `specNums` 是「谱条数（≥1）」（`:212`）⇒ **是交错 `(n0,σ0,n1,σ1,…)`（长度 = 2×specNums）还是两个并行数组？** —— **未定义** ⇒ 族侧只能猜 ⇒ **同一份调用在不同实现下语义不同**。
2. **`kf` 的语义二义**：头注 `:214`「循环次数截断（超过即按该值取寿命）」⇒ 既是「循环次数」又是「寿命」⇒ **截断的是寿命还是谱中的循环数？**
3. **损伤 > 1 时 `lifeTotal` 怎么算**：头注 `:216`「出参总寿命（循环数；由损伤 = 1 反解）」⇒ D > 1 时反解出的寿命 < 1 ⇒ **是否要截断到 `kf`？还是允许 < 1？**
4. **幅值低于 `fatigueLimit` 的谱条**：算 0 损伤？跳过？还是报外推？—— **正本未定义**（且 `fatigueLimit` 本身语义就歧 ⇒ 见 G-1.4）。
5. **归约次序已在头里承诺**（`:219-220`「按幅值降序归约以保逐位一致」）⇒ ✅ 这一条**够用**（可作 oracle）。
- **后果**：批 A 的入参口径全靠猜 ⇒ 不可交付。
- **谁解**：**负责人**（公共头散文补齐；属可观察契约）。

### G-3 ★ 临界平面算法：**冻结头与正本是两套算法**（冲突，非缺口）

- 冻结头：`**固定角度步长**（默认 36 步）」（`Fatigue.h:106`、`:188`、`:198-199`）⇒ **固定步长扫描**。
- 正本：Fatemi-Socie「**不动点 + 全枚举**」（`14 篇:471-494`），裁定「**不动点约束必须实现**…不做不动点约束的实现会漏掉最危险平面 ⇒ **非保守**」（`:492-494`）。
- ⇒ **两套算法的结果不同**（保守性也不同）。
- **额外缺**：正本 §6.2 给的判据是 `f(σ_n, τ_n)`（FS 的疲劳参数），而冻结头的出参是 `normal[3]` + `param[2]`（**幅值/均值**）⇒ **正本没有给「在固定步长扫描下如何求幅值/均值」的完整口径**（需：Voigt → 张量 → 投影到平面 → 平面内主应力 → 幅/均值分解）⇒ **张量运算在 L1 现成**（§3.2），但**算法选型**没定。
- **谁解**：**负责人**（二选一 + 散文同步；若选正本则须改冻结头的 `angleSteps` 承诺）。

### G-4 ★ 「循环历程 → 寿命」的映射口径**只给了 ε-N 路径，而该路径不可算**

- 正本 §5.5（`:423-434`）给了完整流程：`时程 → rainflow 计数 → 幅-均值谱 → 每个 bin: ε_n = (ε_max−ε_min)/2, ε_m = (ε_max+ε_min)/2 → Neuber 联立求 (σ_e, ε_e) → SWT: σ_max = σ_m + σ_e → N = f(σ_max·ε_e) → Σ(n_i/N_i) = 1`。
- **但**它依赖 **材料单调拉伸曲线 f(ε)**（`:353`、`:360`）⇒ **缺口表 G-5**（`:1177`）明写：「无『材料单调拉伸曲线』的查询入口 | **Neuber 必须有它**（§15.3 纪律 2） | L6 材料卡新增曲线字段」⇒ ⇒ **Neuber / SWT 路径不可算**。
- ⇒ ⇒ **从「2D 幅-均值直方图」到「S-N 寿命」的那一步（纯 S-N 路径）在正本里没有给**（1D 谱的 bin 循环数 × 该 bin 幅值直接进 Miner？均值信息怎么用？`meanStress` 修正的输入从哪来？）—— **正本未给出可实现的口径**。
- **谁解**：**负责人**（补正本 §2.2/§5.5 的 **S-N 路径**口径，或裁定「疲劳族只支持名义 S-N + 无平均应力修正」）。

### G-5 ★ 材料强度参数（`σ_UTS` / `σ_YS`）**无处可取** ⇒ 三种平均应力修正**全部不可算**

- 正本 §3.2（`:128-133`）给了 Goodman / Gerber / Soderberg 的**公式** ⇒ 公式够。
- 但正本裁定 4 明写：「`σ_UTS` 与 `σ_YS` 都缺失时**拒绝计算并报缺数据**」（`:141`）⇒ ⇒ **按正本，这三种修正全部不可算**。
- 而 `XfFatigueCurve`（`Fatigue.h:89-98`）只有 `eModulus` 与 `nuRatio` ⇒ **没有 `σ_UTS` / `σ_YS` 字段**；`XfFatigueConfig` 也没有 ⇒ **公共面无处可取**。
- 另：`XF_MEAN_SMITH`（SWT）按正本 §3.2 表（`:133`）是「**本质是 ε-N 的高周版**（§4.3）」⇒ 与 `XF_FAT_SN` 混用时语义不清 ⇒ 需裁定。
- **谁解**：**负责人**（或裁定默认路径只支持 `XF_MEAN_NONE` + 明确登记其余三档不可算）。

### G-6 ★ `XfFatigueKind` 六个取值里**只有 `XF_FAT_SN` 有可实现的数值路径**

| 取值 | 依赖 | 状态 |
|---|---|---|
| `XF_FAT_SN`（`:63`） | 名义 S-N + Miner | ✅ **唯一可算**（受 G-1/G-2/G-4 制约） |
| `XF_FAT_EPSN`（`:64`） | Coffin-Manson `ε'_f, b', c`（正本 §4.1 `:254-271`） | ❌ **`XfFatigueCurve` 无这些参数** ⇒ 不可算 |
| `XF_FAT_WELD`（`:65`） | IIW 曲线 / 热点应力外推（正本 §7 `:539-625`） | ❌ 缺口表 **G-2**（无分位数归约，`:1174`）+ **G-6**（无每一积分步历史，`:1178`）+ §14.2 外推需**已知路径**的积分点排列线（L8 无网格通道） |
| `XF_FAT_CRITICAL`（`:66`） | 多轴临界平面 | ⚠ 受 G-3 制约 |
| `XF_FAT_CRACK`（`:67`） | Paris 律 + `ΔK`（正本 §8 `:626-702`） | ❌ 缺口表 **G-3**：「无 `K`（应力强度因子）提取入口」（`:1175`） |
| `XF_FAT_TMF`（`:68`） | 温度-时间匹配（正本 §9 `:704-754`） | ❌ 无温度-应变相位数据通道 |
- ⇒ ⇒ **族侧必须对其余五个「明确不支持」**（返 `XF_NOT_IMPLEMENTED`，即失败矩阵 `:249` 的第二义「**该能力尚未落地**」），**而不是「假装算」**。
- **谁解**：**负责人**（裁定「本波只支持 `XF_FAT_SN`」并写进族头散文）。

### G-7 ★ PSD 路径（§10）的公式**在正本里就带省略号**

- §10.3 Dirlik（`:776-783`）：
  ```
  σ_a,eq = √( 2 m_0 ) · ...  常用简化式：
  Dirlik： σ_eq = D · √(m_0 · m_1)  有效循环数 n_eq = n · sqrt(m_1/(2·n) ... )
  ```
  ⇒ **`...` 处没有公式** ⇒ 不可实现。
- §10.4 窄带 Rice（`:799-801`）：`n(σ) = (N·f_e / (2√π)) · (2σ/σ_rms)² · exp( −σ²/(2σ_rms²) ) ...` ⇒ **同样带省略号** ⇒ 不可实现。
- **谁解**：**负责人**（补正本公式；否则 PSD 路径**不得**实现）。

### G-8 ★ 带宽判据的具体阈值**正本只给了「如」**

- §10.4（`:809-810`）：「XF 必须在文档中声明**带宽判据**（**如** `f_lower/f_upper ≥ 0.1` 视为窄带），超界时拒绝并提示用 Dirlik」⇒ 「**如**」= 举例，**不是裁定** ⇒ 不可实现为确定阈值。
- **谁解**：**负责人**（把 `0.1` 从举例升为裁定）。

### G-9 ★ 谱形因子 `D` 无公式

- §10.3（`:782`）：「`D` 为谱形因子（常见 **0.8–1.0 量级**，随 n 与谱形而变）」+ 裁定 1 要求「结果必须标注 `method = DIRLIK` 与所用的 `D` 值」（`:790`）⇒ **D 无公式** ⇒ 即便 G-7 的 Dirlik 公式补全了，**D 仍不可算**。
- **谁解**：**负责人**（给 D 的公式或固定取值 + 来源声明）。

### G-10 ★ 网格依赖级别 `K_f` 阈值**正本明写「待裁定」**

- §18.1 TBD-1（`:1161`）：「网格依赖级别切换阈值（`K_f` 多大时切 Glinka）」**待裁定**。
- §5.3 裁定 1（`:389`）：「当缺口半径 `r < 某阈值`（按 `K_t` 判定）时**自动切 Glinka**」⇒ 阈值未定 ⇒ 不可实现。
- §5.4 裁定 2（`:419`）：「**结果必须声明网格依赖等级**（`gridDependenceLevel`）」⇒ `XfFatigueResult` **无该字段**（见 G-11）。
- **谁解**：**负责人**（TBD-1 是正本自己的待裁项）。

### G-11 ★ 「结果元数据必须带网格尺寸」在**冻结头内部无承载**（冻结头自相矛盾）

- 硬 `@warning`：`Fatigue.h:180-181`「结果元数据**必须**带网格尺寸：局部应变法的寿命随网格细化而变，不带网格尺寸的寿命数值没有可比性。」
- 但 `XfFatigueResult`（`:116-127`）的字段是 `status / kind / criticalFound / _pad0 / lifeMin / lifeAtMax / damage / safetyUsed / planeAngle / hotElemId` ⇒ **无网格尺寸、无 `gridDependenceLevel`、无 `extrapolated` 标记**（后者是正本 §14.2 规定 3，`:1037`）。
- ⇒ **冻结头承诺的结果元数据无处可放** ⇒ 要么扩结果结构（**ABI 变更 ⇒ 负责人 + minor + 接口评审**），要么改 `@warning`（散文 ⇒ 负责人）。
- **谁解**：**负责人**（这正是裁定 134 登记项② 的 F4，现经实测确认）。

### G-12 ★ 正本要求的**输出形态**承载不了

- ADR-10（`:1147`）：「寿命输出**分布 + 保守性标记表**，不是单值」（否决单值：「一个『1.2e6 次』没有信息量」）。
- §3.2 裁定 3（`:140`）：「**输出时同时给出三种修正下的寿命**」。
- §12.2（`:909-915`）：保守性来源清单（**XF 必须逐条标记**）。
- 但 `XfFatigueResult` 只有单值的 `lifeMin` / `lifeAtMax` ⇒ ⇒ **正本要求的形态与冻结头的结构矛盾**。
- **谁解**：**负责人**（扩结果结构 = ABI 变更）。

### G-13 ★ `logN[]` 的单调性**无契约** ⇒ 反解 `N(σ_a)` 可能多值

- `Fatigue.h:93` 只承诺 `stress[]` **升序** ⇒ `logN[]` **不保证单调**。
- `FatigueCurve.cpp:59-63` 明确「`logN[]` **不校验**（头未要求它有序 ⇒ **不自造判据**）」⇒ ⇒ **范例不校验**。
- 但寿命反解 `N(σ_a)` **需要 `logN` 单调** ⇒ ⇒ **族侧若照抄范例的「不校验」，遇到非单调 `logN` 时结果无定义**。
- ⇒ 二择一：族侧加校验（拒绝非单调 `logN` ⇒ `XF_BAD_PARAM`）**并登记**，或补公共头契约（承诺 `logN` 单调）。**前者是「自造判据」** ⇒ 须授权。
- **谁解**：**负责人**。

### G-14 ★ `XfFatigueConfig` 的**多数算法字段在族侧没有可实现口径**

| 字段 | 归属正本 | 族侧可实现性 |
|---|---|---|
| `angleSteps`（`:106`，默认 36） | §6.2 的不动点枚举 | ❌ 与 G-3 冲突 |
| `notchR`（`:107`） | §5.3 Glinka（`:375-392`） | ❌ 阈值待裁（G-10）+ L8 **无网格通道** |
| `weldThroat`（`:108`） | §7 焊接（`:539-625`） | ❌ 依赖 §7.3 热点外推 + §14.2 路径拟合 + 缺口 G-2/G-6 |
| `kT`（`:109`） | §5.1 应力集中（`:338-339`） | ⚠ 公式平凡，但**「名义 vs 局部」转换需要网格通道** |
| `useFpm`（`:111`） | §11 FPM（`:814-889`） | ⚠ 正本裁定 2：**FPM 专有因子是「数据卡输入」**（`:851`）⇒ **公共面没有数据卡入口** ⇒ 只能实现「标准时间加速公式」（`:838`）⇒ 与 `useFpm` 这个「0/1 开关」不匹配 |
| `safetyFactor`（`:110`） | §12.2 保守性 | ✅ **可实现**（寿命除以安全系数） |
| `kind` / `multiaxial` / `meanStress` | §1.1 / §6 / §3.2 | ⚠ 受 G-3 / G-5 / G-6 制约 |

⇒ ⇒ **若批 A/B 不消费这些字段 ⇒ 必须同批在 `tools/deadopts.py` 登记**（实测该文件当前**零条** Fatigue 登记）⇒ **登记是验收项**。

### G-15 ★ 正本 §18.1 的 TBD-5 **已过期**，且正本 §16.1 性能目标全 TBD

- TBD-5（`:1165`）：「`XfSNCard` / `XfEpsNCard` / `XfFatigueResult` 在已冻结公共头中不存在，需 B3 新增 `XF/Solver/Fatigue.h`」⇒ **`XF/Solver/Fatigue.h` 早已存在** ⇒ **该 TBD 已过期**（正本订正批的遗留）⇒ 建议在下一批正本订正中清掉（**不改本波**）。
- §16.1（`:1109`）：性能目标「**全部 TBD**」⇒ ⇒ **族侧无性能验收基线**（⇒ 批 A/B 的验收判据**不能**含性能指标，只能含数值正确性）。

### 6.1 缺口清单汇总（按「谁能解」分组）

| 组 | 缺口编号 | 数量 | 说明 |
|---|---|---|---|
| **必须由负责人裁公共面/正本** | G-1 G-2 G-3 G-4 G-5 G-6 G-10 G-11 G-12 G-13 G-14 | **11** | 其中 **G-1/G-2/G-13** 是**批 A 的三个硬前置**；**G-3** 是**批 B 的唯一前置** |
| **必须由负责人补正本公式** | G-7 G-8 G-9 | **3** | ⇒ **PSD 路径（`XF_CYCLE_PSD`）整体不可实现** |
| **正本订正（不阻塞）** | G-15 | **1** | TBD-5 过期清理 |
| **已由既有裁定覆盖、不必再裁** | C-1 的**载体设计**（裁定 135 已给答案）· 曲线通道（裁定 134 候选丙已定） | — | 但 C-1 的**跨层消费通道**仍缺（§3.5） |

---

## 7. 声明与自查

- **本报告不含实现代码**，不修改 `include/`、`src/`、`tests/`、`tools/`、`txt/`、`docs/` 下任何既有文件；**唯一写入** = 本文件 `docs/DEFECTS/evidence/fatigue_family_wiring.md`。
- **临时脚本**：`build/_wc_gates.sh`、`build/_wc_layers.sh`（只读门禁实测用，非交付物；按项目纪律落 `build/`）。
- **未做**：`git add` / `git commit` / `git push`；**未改任何 `CMakeLists.txt`**；**未跑编译与 ctest**（本次会话 Windows 侧无 cmake/g++，且本波不产出实现代码 ⇒ 编译验证属实现波次）。
- **实测与转述的边界**：§0.2 的全部门禁数字、§3.1 的 grep 结果、§4.1 的 `--report` 数字、§3.3 的存在性、§5.5 的队列状态与 owns **均为本波实测**；§1 的行号、§2 的骨架出处、§3.5 的层序规则、§6 的正本行号 **均为本波实读**。**未转述他人报告的数字当事实。**
- **行号基准**：`d8e15cb` + 会话末工作区；`tools/gen_stub.py` 的两套行号已分标（§0.3）。
- **未代裁**：§3.5 的三条落法、§5.3 的 C-1~C-7、§5.4 的批 D、§6 全部 15 条缺口，**均只给证据 + 后果 + 可选方案**，裁定权归负责人。
