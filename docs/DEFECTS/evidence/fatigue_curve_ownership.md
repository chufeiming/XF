# L8-FAM-FATIGUE-SCOPE · Fatigue 族接线前的公共面方案：「宿主怎么把曲线交给内核」（方案对比 + 公共面影响评估 · **不代裁**）

> **本项只出报告**：不改任何源文件/头文件/测试/CMake/队列/裁定文档；不 `git add` / `commit` / `push`。
> **来源**：D-10 裁定 113（`docs/DEFECTS/D-10-dense-rulings.md:2711`）—— 方向已钉到「注册表改分析级」，**具体形态待定**，交组员出方案、负责人裁。
> **取证基线**：仓库 `/mnt/e/MiniMax/XF`，HEAD = `27d9956`；命令全部在 WSL `Ubuntu-26.04` 下执行；一次性脚本落 `build/`（`.gitignore:4` 已排除 `build/`，`git check-ignore -v` 实录见 §1.3）。
> **阻断关系**：本项**阻塞** `L8-FAM-FATIGUE-VERDICT`（裁定 113：「要接线**必须**先定『宿主怎么把曲线交给内核』」）。

---

## 0. 结论速览（各一句）

1. **裁定 113 的方向（丙）在「签名不动」的字面约束下不可直接实现**：「注册表分析级」必须表达「这条曲线归哪个分析」，而 `XfFatigue_RegisterCurve(const char*, const XfFatigueCurve*)`（`include/XF/Solver/Fatigue.h:151`）**没有任何归属参数** ⇒ 不动签名就只能新增一个携带归属的入口 ⇒ **丙必须再分形态**（§3.3）。
2. **裁定 113 里「宿主在 `XfAnalysis_Create` 之前注册」与「注册表分析级」互斥**：分析级注册表要先有分析才能注册 ⇒ 该句须订正为「Create 之后、第一次 RunStep 之前」（§3.3.2 / §6-D2）—— **这是本项最硬的一条纠正**。
3. **实测 ABI 条目数（副本上，`tools/abi.py`）**：甲 **2541→2542（+1）** · 乙 **2541→2542（+1）** · 丙-2（改签名）**2541→2541（条目数不变但内容漂移、G5 判红）** · 丙-3（新增入口）**2541→2544（+2 FN + 1 头标记行）** ⇒ **「条目数不变」≠「ABI 零变化」**（§4）。
4. **甲/乙只解决「算哪条曲线」，不解决「曲线归谁」**：两条路的曲线**数据**仍在进程级注册表里 ⇒ 裁定 113 登记①（同名曲线跨分析共用）与「随分析销毁释放」**均未被满足** ⇒ **甲/乙不是裁定 113 那条路的等价替代**（§3.1 / §3.2）。
5. **丙-3（新增分析级登记入口，旧入口一字未动）是唯一同时满足三条的形式**：① 裁定 113 的「签名不动」② 「曲线随分析销毁释放」③ 对既有宿主**零破坏**（实测 `abi_ptr` 绿、既有 FN 行零删除）⇒ 但它引入**双注册表**，须裁一条**优先级规则**（§6-D6）。
6. **族侧仍缺判据，且比曲线更靠前的缺口是「循环历程」**：`XfFatigue_Life` 的 ctx「含循环历程与应力场序列」（`Fatigue.h:167`）⇒ **公共面无任何循环历程载体** ⇒ 这是与「曲线名」同类的**第二个诚实来源缺口**，本项只登记、不代裁（§5.4 / §9）。
7. **验收门禁绿**：`python3 tools/prose_matrix_check.py --root .` ⇒ **退出码 0**，309 处差异（PM001 **0**）⇒ 本报告未破坏任何对账（§1.1）。

---

## 1. 取证方法与基线（命令 + 实测输出）

### 1.1 验收命令（必跑项）· 实录

```
$ wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/prose_matrix_check.py --root ."
...
prose_matrix_check: 扫描 64 个公共头（44 个含失败矩阵块 / 20 个无块，本门禁不覆盖） / 对账 289 个入口 / 状态码登记表 62 码
prose_matrix_check: 发现 309 处差异（PM001 0、PM002 12、PM003 1、PM004 296）
prose_matrix_check: 逐码分布 `XF_NOT_IMPLEMENTED` 162、`XF_OVERFLOW` 134、`XF_BAD_PARAM` 11、`XF_MESH_NOT_FOUND` 1
prose_matrix_check: PM002 逐码分布 `XF_BAD_PARAM` 11、`XF_MESH_NOT_FOUND` 1
prose_matrix_check: PM004 逐码分布 `XF_NOT_IMPLEMENTED` 162、`XF_OVERFLOW` 134
prose_matrix_check: 「共同纪律」段解析到声明的头 42 个
prose_matrix_check: 散文里的**非承诺提及** 6 处（否定式 1 / 历史引述·对比性 5）
=== prose_matrix_check 退出码 = 0 ===
```

- **PM001 = 0 ⇒ 对账是绿的**（`l8_fam_write_scope.md` §7.1 的口径：只有 PM001 判红）。
- **与前序报告基线的差异（非本项造成）**：`l8_fam_write_scope.md` §1 记的基线是「63 头 / 对账 281 入口 / **325** 处差异（PM001 0、PM002 12、PM003 1、PM004 312）」⇒ 现为「**64** 头 / **289** 入口 / **309** 处差异（PM001 0、PM002 12、PM003 1、PM004 **296**）」⇒ 树在裁定 109/110/112 等批次后已前进 ⇒ **本报告不背这个差**。

### 1.2 ABI 实测（副本上 · `tools/abi.py` + `tools/abi_ptr.py`）

脚本：`build/l8_fat_abi_probe.sh` + `build/l8_fat_abi_edit.py`（**一次性**；`build/` 已 gitignore ⇒ 不进版本库）。
副本构造：`cp -r include` + `cp -r docs/ABI` 到 `build/abi_probe/<变体>/`，**排除**工作树中他人未提交的新头（见 §1.3）。

```
基线：abi = docs/ABI/XF_0.2.0-abi.txt（2541 条）· abi-ptr = 179 行（140 槽位 / 48 结构体）

变体 v0   （对照组：原样副本）      变体条目数 = 2541
  abi.py --check ⇒ abi: 快照一致（版本 0.2.0，2541 条）            退出码 = 0
  abi_ptr --check ⇒ 指针字段契约一致（140 条槽位 / 48 个结构体）    退出码 = 0
  ⇒ 副本流程自洽（绿），后续读数可归因。

变体 v0c  （污染对照：保留未跟踪头）  变体条目数 = 2543（+2）
  abi.py --check ⇒ 公共头契约漂移…    退出码 = 1
    + 新增：# include/XF/Solver/FaultText.h
    + 新增：FN XfStatus XfSolver_FaultTextStatus(const XfConvergeFault* fault, char* buf, int32_t cap, int32_t* written);

变体 va   （甲：XfAnalysisSpec 加 const char* curveName）  变体条目数 = 2542（+1）
  abi.py --check ⇒ 公共头契约漂移…    退出码 = 1
    + 新增：FL curveName
  abi_ptr --check ⇒ 公共面契约漂移 1 项 · 退出码 = 1
    [contract] 新增：XfAnalysisSpec.curveName（槽位 5（const char）在公共头中新增（新增或改名未配对））

变体 vb   （乙：XfStepSpec 加 const char* curveName）      变体条目数 = 2542（+1）
  abi.py --check ⇒ 公共头契约漂移…    退出码 = 1
    + 新增：FL curveName
  abi_ptr --check ⇒ 公共面契约漂移 1 项 · 退出码 = 1
    [contract] 新增：XfStepSpec.curveName（槽位 12（const char）在公共头中新增（新增或改名未配对））

变体 vc2  （丙-2：XfFatigue_RegisterCurve 加 XfAnalysis* 参数）  变体条目数 = 2541（±0！）
  abi.py --check ⇒ 公共头契约漂移…    退出码 = 1
    - 删除：FN XfStatus XfFatigue_RegisterCurve(const char* name, const XfFatigueCurve* curve);
    + 新增：FN XfStatus XfFatigue_RegisterCurve(XfAnalysis* ana, const char* name, const XfFatigueCurve* curve);
  abi_ptr --check ⇒ 指针字段契约一致（140 条槽位 / 48 个结构体）    退出码 = 0

变体 vc3  （丙-3：新头 FatigueScope.h + 2 个新入口，旧入口一字未动）  变体条目数 = 2544（+3）
  abi.py --check ⇒ 公共头契约漂移…    退出码 = 1
    + 新增：# include/XF/Solver/FatigueScope.h
    + 新增：FN XfStatus XfFatigueCurve_Ask(XfAnalysis* ana, const char* name, const XfFatigueCurve** curve);
    + 新增：FN XfStatus XfFatigueCurve_Register(XfAnalysis* ana, const char* name, const XfFatigueCurve* curve);
  abi_ptr --check ⇒ 指针字段契约一致（140 条槽位 / 48 个结构体）    退出码 = 0
```

### 1.3 基线污染与工作树状态（诚实登记）

- **工作树在我测量期间被他人改动**（我未动这些文件）：
  - `include/XF/Solver/FaultText.h` —— **未跟踪**的新公共头 ⇒ 它给 ABI 快照 **+2 条**（1 条头标记行 + 1 条 FN）⇒ **仓库本体的 `abi.py --check` 当前就是红的（退出码 1，实录见 §1.2 的 v0c）** ⇒ **本项的所有 ABI 读数均已排除它**，否则不可归因。
  - `docs/DEFECTS/D-10-dense-rulings.md` —— **1 行改动**（`git diff -U1` 实录：裁定 113 第 2716 行「族侧写槽」这`<mojibake>`**必须知道要算哪条曲线** ⇒ 「族侧写槽」**这一步**必须知道要算哪条曲线）⇒ **是乱码修复，裁定的实质内容一字未变**。
  - `docs/BACKLOG/queue.json` —— 他人改动（队列登记）。
- `git check-ignore -v build/l8_fat_abi_probe.sh build/abi_probe` ⇒ `.gitignore:4:build/` 命中 ⇒ 我的临时脚本与副本**不进版本库**。

### 1.4 结构体尺寸实测（`g++`，`build/l8_fat_sizeof.cpp`）

```
--- 变体 v0（基线）---
sizeof(XfAnalysisSpec)=56 sizeof(XfStepSpec)=64
offsetof(XfAnalysisSpec.parallel)=28
offsetof(XfStepSpec.rampTable)=48 offsetof(XfStepSpec.tablePairs)=56
--- 变体 va（甲）---
sizeof(XfAnalysisSpec)=64 sizeof(XfStepSpec)=64
offsetof(XfAnalysisSpec.parallel)=36
offsetof(XfStepSpec.rampTable)=48 offsetof(XfStepSpec.tablePairs)=56
--- 变体 vb（乙）---
sizeof(XfAnalysisSpec)=56 sizeof(XfStepSpec)=80
offsetof(XfAnalysisSpec.parallel)=28
offsetof(XfStepSpec.rampTable)=48 offsetof(XfStepSpec.tablePairs)=56
```

⇒ 甲：`sizeof(XfAnalysisSpec)` **56→64**；乙：`sizeof(XfStepSpec)` **64→80**（因 8 字节对齐，+8 字段变 +16 总量）。
⇒ **乙的 `rampTable` 偏移 48 不变** ⇒ 指针槽位序号未移位（我插在 `tablePairs` 之后）⇒ `abi_ptr` 只报「新增槽位 12」而不报移位。

---

## 2. 事实层：公共面的现状（逐条带符号名与行号）

| # | 事实 | 证据 |
|---|---|---|
| F1 | 曲线注册入口是**进程级**、语义写死为「一次性」 | `Fatigue.h:141`（`@brief 注册材料疲劳曲线（进程级，一次性）`）· 声明 `Fatigue.h:151` |
| F2 | 注册**同名重复** ⇒ `XF_BAD_PARAM`；未注册 ⇒ `XF_NOT_IMPLEMENTED`（**MILD**） | `Fatigue.h:145-146`（@return）· `Fatigue.h:157-158`（AskCurve @return） |
| F3 | 注册表**没有任何释放/注销入口** | `Fatigue.h` 导出清单 `:28-31` 与全文 6 个入口中无注销项 ⇒ **进程级曲线活到进程结束** |
| F4 | 注册**必须内部拷贝**（不持有宿主指针） | `Fatigue.h:143-144`（`curve` 参数注）· `:147-148`（`@note **必须内部拷贝**`） |
| F5 | 曲线名是**宿主给的标识**，且「恒非 NULL，不释放；进结果元数据」 | `Fatigue.h:142` |
| F6 | 疲劳族的**唯一**曲线消费入口带 `curveName` 形参 | `Fatigue.h:178-179`：`XfFatigue_Life(void* ctx, const XfFatigueConfig* cfg, const char* curveName, XfFatigueResult* result)` |
| F7 | `XfAnalysisSpec` **无任何曲线字段**（`structSize` / `mesh` / `domainNums` / `stepReserve` / `_pad0` / `parallel`） | `Analysis.h:129-136` |
| F8 | `XfStepSpec` **无任何曲线字段**（末位是 `rampTable` / `tablePairs` / `_pad0`） | `Analysis.h:101-114` |
| F9 | 两个规格结构体**都是版本化**的：`structSize` 必须逐字等于 `sizeof(...)`，不符 ⇒ `XF_BAD_PARAM` | `Analysis.cpp:657`（Create）· `Analysis.cpp:296`（AddStep 的 `ValidateStepSpec`） |
| F10 | 编排层**不持有场**、只持有网格与分析对象 | `Analysis.cpp:186-199`（`AnalysisImpl`：`ctx` / `arena` / `mesh` / `parallel` / `familyTable` / …）· `Analysis.h:131` |
| F11 | `XF_STEPKIND_FATIGUE` 今天**走「后端未接入」**的明确失败路径，注释明写「FATIGUE → `XfFatigue_Life` 需**曲线名**」 | `Analysis.cpp:617-628`（`case XF_STEPKIND_FATIGUE:` 落在 default 分支 ⇒ `return XF_NOT_IMPLEMENTED`） |
| F12 | 族私有状态表**由分析层惰性创建**、从**分析自己的 Arena** 分配 ⇒ 随分析销毁释放、无跨分析串台 | `Analysis.cpp:461-512`（`EnsureFamilyState`；`:482-492` 分配与挂载 `impl->ctx.familyState = table`）· 裁定 78 D2/D6（`D-10:2005` / `:2009`） |
| F13 | 步的 `rampTable`（指针 + 计数）**在 AddStep 时深拷贝进分析 Arena** ⇒ 已有「指针字段的生命期由分析承担」的先例 | `Analysis.cpp:815-826` |
| F14 | 分析销毁 = **Arena 整体释放**（分析对象本体、步记录、步槽位数组、ramp 表副本一并失效） | `Analysis.cpp:1057-1082`（`:1081` `XfArena_Destroy(impl->arena)`）· `Mem.h:135` |
| F15 | 「后端未接入」在步驱动里**立即早退**，不写出参、不写故障槽 ⇒ **MILD**（`XF_NOT_IMPLEMENTED` 严重级 = MILD） | `Analysis.cpp:928-935` · `Status.h:107` · `Status.h:246-258`（「**MILD 不等于成功**」） |
| F16 | 族侧**必须**每次返 `XF_OK` 都写一次判定，否则整步失败 | `Analysis.cpp:954-957`（`AskVerdict` 失败 ⇒ `return XF_BAD_PARAM`）· 裁定 78 D9（`D-10:2012`） |
| F17 | Fatigue 族的实现**仍是生成桩**（`src/Solver/Fatigue/Stub.cpp`）⇒ 族侧**无任何数值行为**可观察 | grep `src/`：`src/Solver/Fatigue/Stub.cpp:39` / `:45` 两个**待桩**入口定义（⚠ rev3 起 `XfFatigue_Life` / `XfFatigue_CriticalPlane` / `XfFatigue_Damage` 已真实化于 `src/Solver/Fatigue/Fatigue.cpp:743` / `:991` / `:653`）；`l8_fam_write_scope.md` §2.1 记「实现是 `src/Solver/Fatigue/Stub.cpp` 生成桩，6 入口」 |
| F18 | `XfFatigueResult` **没有 `structSize` 字段**，也**没有网格尺寸字段** | `Fatigue.h:116-127`（`status` / `kind` / `criticalFound` / `_pad0` / `lifeMin` / `lifeAtMax` / `damage` / `safetyUsed` / `planeAngle` / `hotElemId`） |
| F19 | Fatigue 头**承诺**「寿命结果必须带网格尺寸」 | `Fatigue.h:22-25`（文件头「网格相关性的诚实登记」）· `Fatigue.h:174-175`（`XfFatigue_Life` 的 `@warning`）⇒ **与 F18 对撞**（见 §5.3 F4） |
| F20 | `XfAnalysis` 的类型声明在 `XF/Core/Entity.h`（L0 唯一登记点）⇒ 任何在 Fatigue.h 里用 `XfAnalysis*` 的声明都**必须补 include** | `Analysis.h:72`（头注） |
| F21 | 族私有表布局在**内核私有头** `src/Solver/SolverInternal.h` ⇒ **不进 ABI 快照**（`abi.py` 只扫 `include/XF/**`） | `Analysis.cpp:129-131`（裸文件名 include + 「内核私有头」自述）· `tools/abi.py` 的 `public_headers()` 只取 `include/XF` |

---

## 3. 三条路的逐条评估（**不代裁**）

> 术语固定：**「公共面」** = `include/XF/**` 下已冻结的头文件；**「ABI 条目数」** = `tools/abi.py` 快照的行数（基线 **2541**）；**「破坏性变更」** = 既有调用方在**不重编**的情况下行为改变，或既有**发布签名/结构体**被改。

### 3.1 （甲）曲线加到 `XfAnalysisSpec`（分析级）

| 维度 | 评估 |
|---|---|
| **公共面影响** | 改 `include/XF/Solver/Analysis.h`（**已冻结头**）：`XfAnalysisSpec`（`:129-136`）增一个字段（候选 `const char* curveName;`）。**不改任何入口签名** ⇒ `abi.py` 的 FN 行零变化。 |
| **ABI 条目数（实测）** | **2541 → 2542（+1）**，唯一新增条目 `FL curveName` ⇒ `abi.py --check` **红**（exit 1）。`abi_ptr.py` **红**：新增 `XfAnalysisSpec.curveName`（槽位 5，const char）。 |
| **破坏性判定** | **破坏性（显式失败型）**：`sizeof(XfAnalysisSpec)` **56→64**（§1.4）⇒ 旧宿主以旧 `structSize` 调用 ⇒ `Analysis.cpp:657` 判不符 ⇒ **`XF_BAD_PARAM`** ⇒ **响亮失败，不会静默错算**。仍须「提升 minor + 接口评审 + `abi.py --accept` 重基线」。 |
| **装配顺序** | 宿主填 `spec.curveName` → `XfAnalysis_Create` → `XfAnalysis_AddStep` → `XfAnalysis_RunStep`。**曲线数据本身**仍须**先**在进程级注册表登记（`XfFatigue_RegisterCurve`）⇒ **实际是两步**：「先注册数据（进程级）→ 再在 spec 里指名」。 |
| **生命周期** | 曲线**名**：可深拷贝进分析 Arena（同 `rampTable` 先例，`Analysis.cpp:815-826`）⇒ 随分析销毁释放。曲线**数据**：仍在进程级注册表 ⇒ **随进程存活**（F3：无注销入口）⇒ **裁定 113 要求的「曲线随分析销毁释放」未被满足**。 |
| **并发语义** | 曲线**名**是分析级对象（分析内不可变）⇒ 多分析各有各的名，无串台。但曲线**数据**共享：两个分析用同名曲线 ⇒ 第二次注册被拒（F2）；同名不同数据 ⇒ 宿主被迫改名 ⇒ **裁定 113 登记①（同名曲线跨分析共用/覆盖）未被消除**。 |
| **误用风险** | ① 宿主忘了填名 ⇒ 须在 `Create` 或步驱动**之前**显式失败（不可默认成空串）。② 名字写错 ⇒ 只在族内 `AskCurve` 时暴露为 **`XF_NOT_IMPLEMENTED`（MILD）**（F2/F15）⇒ **宿主若按 severity 宽松处理会静默跳过** ⇒ **建议编排层在步驱动前预解析**（§6-D8）。③ 旧宿主（未填名）⇒ `XF_BAD_PARAM`（响亮）。 |
| **可验证判据** | ① `abi.py` 快照恰为 **2542** 且只有 `+ FL curveName`、**零删除行**；② `abi_ptr.py` 恰报 1 项新增槽位 5；③ `sizeof(XfAnalysisSpec) == 64`；④ 单测：旧 `structSize` ⇒ `XF_BAD_PARAM`；⑤ 单测：未设名 ⇒ 明确失败码（非 MILD）；⑥ 单测：两分析同名不同数据 ⇒ **第二注册被拒**（= 登记①仍在的证据）。 |
| **能力边界** | **整条分析只能用一条曲线** ⇒ 多材料/多工况疲劳**做不到**（这是与（乙）的唯一实质差异）。 |

### 3.2 （乙）曲线加到 `XfStepSpec`（步级）

| 维度 | 评估 |
|---|---|
| **公共面影响** | 改 `include/XF/Solver/Analysis.h`（**已冻结头**）：`XfStepSpec`（`:101-114`）增一个字段（候选 `const char* curveName;`）。入口签名零变化 ⇒ FN 行零变化。 |
| **ABI 条目数（实测）** | **2541 → 2542（+1）**，唯一新增条目 `FL curveName` ⇒ `abi.py --check` **红**。`abi_ptr.py` **红**：新增 `XfStepSpec.curveName`（槽位 12，const char）⇒ ⚠ **若把字段插在 `rampTable` 之前，`rampTable` 的槽位 10 会移位** ⇒ 报「移位」而非「新增」⇒ 我按「插在 `tablePairs` 之后」测量 ⇒ 实测 `offsetof(rampTable) == 48` **不变**。 |
| **破坏性判定** | **破坏性（显式失败型）**：`sizeof(XfStepSpec)` **64→80**（§1.4）⇒ 旧宿主旧 `structSize` ⇒ `Analysis.cpp:296` 判不符 ⇒ **`XF_BAD_PARAM`**（响亮）。同样须 minor 提升 + 重基线。 |
| **装配顺序** | 每步各自指名：`XfAnalysis_AddStep` 前填好该步的 `curveName` ⇒ 步内不同曲线天然可行。 |
| **生命周期** | 步记录是**值拷贝**进 `StepSlot`（`Analysis.cpp:810`）⇒ 名若是指针则指向宿主缓冲 ⇒ **必须深拷贝**（`rampTable` 有先例，但那是「指针 + 计数」；**NUL 结尾字符串需新增 `strlen` + 拷贝**）⇒ 新增一条 `XF_OOM` 失败路径（`AddStep` 内）。⚠ **`XfStep_AskSpec` 返回的是值拷贝**（`Analysis.cpp:1032`）⇒ 拷贝里的名指针**有效期规则必须写进散文**。 |
| **并发语义** | 名是步级（分析内多步可各不同）⇒ 能力最强；但**数据**仍共享进程级注册表 ⇒ 登记①仍未消除。 |
| **误用风险** | ① 某步忘填名 ⇒ 该步失败（须显式）。② 名字写错 ⇒ 同（甲），MILD 暴露点在族内。③ **步与步的曲线名可能互不相同** ⇒ 结果元数据里的曲线名必须**逐结果**带出（`Fatigue.h:142` 说曲线名「进结果元数据」）⇒ 而 `XfFatigueResult`（F18）**没有曲线名字段** ⇒ **又一处「承诺 vs 结构体」缺口**（与 F19 同型）。 |
| **可验证判据** | ① `abi.py` 恰 **2542**、`+ FL curveName`、零删除；② `abi_ptr.py` 恰 1 项新增槽位 12 且 **`rampTable` 槽位仍为 10**；③ `sizeof(XfStepSpec) == 80`；④ 单测：两分析各一步、两条不同曲线 ⇒ 各自结果带出各自的曲线名；⑤ 单测：`AskSpec` 拿到的名在分析销毁前有效、销毁后失效。 |
| **能力边界** | 能力最强，但**曲线数据归属问题依旧没解**（同（甲））⇒ **同样不满足裁定 113 的「随分析销毁释放」**。 |

### 3.3 （丙）曲线注册表从进程级改为分析级（裁定 113 已钉的方向）

**先说一条必须纠正的前提**（§0-2）：

> 裁定 113 `:2720-2721` 原文：「3. **曲线注册表**从**进程级**改为**分析级**（随分析存活 ⇒ 与私有表同寿）**且**由**宿主在分析创建前**注册 ⇒ ⇒ **改现有公共入口的语义**（`XfFatigue_RegisterCurve` 的生命周期）⇒ 同样是**破坏性变更**，但**不改签名**。」/「⇒ ⇒ **裁定：走第 3 条**（**签名不动** ⇒ ABI 条目数不变 ⇒ 破坏性最小）⇒ ⇒ 宿主在 `XfAnalysis_Create` 之前注册曲线，曲线随分析销毁释放」

**两句互斥，且第二句的括注只在一种形态下成立**：

1. **「分析级」必须能表达「这条曲线归哪个分析」** ⇒ 现有入口无归属参数（F1/F5）⇒ **要么改签名**（⇒ 回到甲/乙的「多一个归属通道」），**要么新增一个携带归属的入口**（旧入口不动）。
2. **「宿主在 `XfAnalysis_Create` 之前注册」与「注册表分析级」不可同真**：注册到分析 ⇒ 分析得先存在 ⇒ 装配顺序只能是 **Create → Register → AddStep → RunStep**（或把曲线随 spec 传入，那本身就是甲/乙）。⇒ **裁定 113 的该句须订正**（§6-D2）。
3. **「ABI 条目数不变」≠「ABI 零变化」**：实测 vc2（加归属参数）⇒ **条目数 2541 不变，但 G5 判红**（-1/+1 FN 行）⇒ 按 `tools/abi.py` 自述（「任何签名或枚举的漂移都会让 G5 判红，逼变更者走『提升 minor + 重新评审』」）⇒ **仍属破坏性变更**。

⇒ **丙必须再分三个形态**：

#### 3.3.1 丙-1（只改语义、签名一字不动）

| 维度 | 评估 |
|---|---|
| **公共面影响** | 零。 |
| **ABI 条目数（实测）** | **2541 → 2541**（= v0 对照组，§1.2）⇒ `abi.py` 绿、`abi_ptr` 绿。 |
| **可实现性** | **不可实现**（不是「难」而是「不成立」）：注册入口无归属参数 ⇒ 注册只能落进程级 ⇒ 「分析级」无从表达。唯一「不动签名」的物理解法是引入一个**进程级待绑定池**再由 `Create` 搬走 ⇒ ① 该池本身是**静态可变全局状态**（违反项目纪律「禁静态可变全局状态」）② 多个分析从同一池「搬走」时**归属转移语义二义**（move 还是 copy）③ 又把「谁拥有曲线」变成运行期不确定 ⇒ **该形态排除**。 |
| **结论** | **仅作为「丙不动签名的字面读法」列出并排除**；它不是可落地的形态。 |

#### 3.3.2 丙-2（改现有注册入口签名：加「归属哪个分析」参数）

| 维度 | 评估 |
|---|---|
| **公共面影响** | 改 `include/XF/Solver/Fatigue.h`（**已冻结头**）的**已发布签名** `XfFatigue_RegisterCurve`（`:151`）⇒ 顺带 `XfFatigue_AskCurve`（`:163`）也要跟着分析级化，否则读写不同源 ⇒ **两个已发布签名都变**。⚠ 另需补 `#include "XF/Core/Entity.h"`（`XfAnalysis` 的声明点，F20）。 |
| **ABI 条目数（实测）** | **2541 → 2541（条目数不变）**，`abi.py --check` **红**（-1/+1 FN 行）⇒ **必须**走「提升 minor + 接口评审 + 重基线」。`abi_ptr.py` **绿**（未动公共结构体指针槽位）。 |
| **破坏性判定** | **破坏性，且失败模式最危险**：C ABI 下**符号名不变 ⇒ 旧二进制仍能链接并调用** ⇒ 旧调用方把 `const char* name` 传进 `XfAnalysis* ana` 的位置 ⇒ 内核拿一个字符串指针去解析句柄（`Analysis.cpp:252-269` 的 `ResolveAnalysis` 会 `XF_HANDLE_VALID` + 槽位越界判 ⇒ 大概率 `XF_BAD_PARAM`，但**"指针长得像合法句柄"的概率不可忽略**）⇒ **可能静默错算**。⇒ **对比（甲）/（乙）：那两条是「结构体尺寸变 ⇒ 必失败」，本条是「可能静默失败」** ⇒ 若走丙-2，**必须同时改符号名**（如 `XfFatigue_RegisterCurveIn`）或强制全量重编，否则不可接受。 |
| **装配顺序** | Create → Register(ana) → AddStep → RunStep（**与裁定 113 字面相反**，须订正）。 |
| **生命周期** | 曲线数据深拷贝进**分析的 Arena** ⇒ 随分析销毁释放（F14）⇒ **裁定 113 的核心诉求被满足**；顺带解决 F3（进程级曲线**无释放路径**）。 |
| **并发语义** | 每分析一份曲线表 ⇒ **无跨分析共用** ⇒ 裁定 113 登记①**被消除**。⚠ 但族侧取曲线的通道仍需裁定（§6-D7）。 |
| **误用风险** | ① 宿主传错句柄（已销毁/别的分析）⇒ `XF_BAD_PARAM`/`XF_STALE_HANDLE`（`Status.h:105`）⇒ 可检出。② 名字写错 ⇒ `XF_NOT_IMPLEMENTED`（MILD）⇒ 仍建议编排层预解析（§6-D8）。③ 旧宿主（未迁移）⇒ **静默错参风险**（见上）。 |
| **可验证判据** | ① `abi.py` 漂移恰为 **-1/+1**（**零新增**）⇒ 说明这是「替换」而非「增量」；② 迁移测试：旧调用形态 ⇒ **必须**被显式拒绝（若做不到 ⇒ 该形态不安全）；③ 单测：分析 A 注册同名曲线数据 A、分析 B 注册同名曲线数据 B ⇒ **两者都成功且各自解析到自己的数据**（= 登记①消除的证据）；④ 单测：`XfAnalysis_Destroy` 后曲线视图失效（`XF_BAD_PARAM` 而非悬空读）。 |

#### 3.3.3 丙-3（新增分析级登记入口，旧入口一字未动 ⇒ 纯增量）

| 维度 | 评估 |
|---|---|
| **公共面影响** | **新建**公共头（ADR-0016 先例：裁定 79 走「新头 + 新回调 typedef + 新入口」，`D-10:2035`）⇒ 候选 `include/XF/Solver/FatigueScope.h`，含 2 个入口（注册 / 查询）。**既有两个入口签名、`XfAnalysisSpec`、`XfStepSpec`、`XfFatigueCurve` 一字不动**。 |
| **ABI 条目数（实测）** | **2541 → 2544（+3 行 = +2 条 FN + 1 条头文件标记行）** ⇒ `abi.py --check` **红**（纯新增、**零删除行**）⇒ 走「评审 + `--accept` 重基线」，但**对既有调用方零破坏**。`abi_ptr.py` **绿**（**零公共结构体指针槽位变化**）⇒ 140 槽位 / 48 结构体**原样**。 |
| **破坏性判定** | **非破坏性（纯增量）**：既有入口的签名、既有结构体的布局、`structSize` 语义**全部不变** ⇒ 旧宿主**无需重编**即可继续工作（新增入口只是多一个可选项）。⚠ 门禁仍会红（快照变了）⇒ 按 `tools/abi.py` 的口径「变更须走『提升 minor + 接口评审』」⇒ **流程上仍要走一遍**，但**破坏性为零**。 |
| **装配顺序** | **Create → Register(ana) → AddStep → RunStep**（注册入口需要一个**已存在的分析句柄**）⇒ 与裁定 113 字面表述不同，须订正（§6-D2）。 |
| **生命周期** | 曲线数据在**注册时深拷贝进该分析的 Arena** ⇒ 随 `XfAnalysis_Destroy` 整体释放（F14）⇒ **裁定 113 的「曲线随分析销毁释放」被满足**；同时消除 F3（无释放路径）与登记①（跨分析共用）。宿主侧的曲线缓冲在注册返回后即可释放（沿用 F4 的既有承诺）。 |
| **并发语义** | 每分析一份曲线表 ⇒ 多分析各自独立、互不影响。⚠ **表放在哪里**需裁定（§6-D3）：落在**族私有状态槽**（`XF_FAMILY_FATIGUE`）⇒ 与 Transient/Spectral/Heat/Fluid 同款（F12）⇒ 分配点唯一、随分析 Arena 释放、族只填槽不分配不释放（裁定 78 D2/D6）⇒ **公共面零泄漏**（`familyState` 保持 `void*`，宿主不得解引用）。 |
| **误用风险** | ① 宿主忘注册 ⇒ 步驱动前预解析失败（建议，§6-D8）⇒ **不进入族**。② 名字写错 ⇒ 同上。③ **双注册表并存 ⇒ 同名时谁赢？**（§6-D6）⇒ 这是本形态**唯一的结构性新风险**。④ 注册时的曲线数据非法（点数 < 3 / 非升序）⇒ `XF_BAD_PARAM`（沿用 `Fatigue.h:241-242` 的既有口径）。 |
| **可验证判据** | ① `abi.py` 快照恰 **2544**、**只有新增无删除**、`abi_ptr.py` 绿；② 单测：两分析注册**同名不同数据** ⇒ 都成功、各自解析到自己的数据（= 登记①消除 + 零串台的证据）；③ 单测：注册后**销毁分析** ⇒ 曲线视图失效（无悬空读、无泄漏 ⇒ `XfMem_Stats` 活字节回基线）；④ 单测：宿主缓冲在注册返回后立即释放/改写 ⇒ 内核数据**逐位不变**（F4 深拷贝的证据）；⑤ 单测：`XfAnalysis_Destroy` 之后用旧句柄注册 ⇒ 明确失败（`XF_BAD_PARAM`/`XF_STALE_HANDLE`）。 |
| **代价** | ① **双注册表**（进程级旧表 + 分析级新表）⇒ 需优先级规则与生命周期口径；② 旧表**永不释放**（F3）仍存在，但**只服务直调/兼容期**；③ 新入口落在**新头** ⇒ 需 ADR-0016 的新头评审 + 失败矩阵块（若建）；④ **实现位置**需裁定：公共入口的实现在**分析层**（`Analysis.cpp` 持有 `AnalysisImpl` / `ResolveAnalysis` / `EnsureFamilyState`；先例：`XfSolver_AskCtx` 声明在 `LayerCtx.h`、实现于 `Analysis.cpp:1086-1097`）⇒ 由分析层**代族写入族私有槽**（分配唯一入口仍在分析层，符合裁定 78 D2）。 |

---

## 4. 「ABI 条目数变化」的逐条评估（实测汇总）

| 形态 | `abi.py` 条目数 | 漂移构成 | `abi.py --check` | `abi_ptr.py --check` | 结构体尺寸 | 破坏性 |
|---|---|---|---|---|---|---|
| 基线（`docs/ABI/XF_0.2.0-abi.txt`） | **2541** | — | — | 140 槽位 / 48 结构体 | `XfAnalysisSpec` 56 / `XfStepSpec` 64 | — |
| 对照组 v0（未改） | 2541 | 零 | **绿**（exit 0） | 绿 | 同基线 | — |
| **甲** | **2542（+1）** | `+ FL curveName` | **红**（exit 1） | **红**：新增 `XfAnalysisSpec.curveName`（槽位 5） | `XfAnalysisSpec` **56→64** | **破坏性（显式失败）** |
| **乙** | **2542（+1）** | `+ FL curveName` | **红**（exit 1） | **红**：新增 `XfStepSpec.curveName`（槽位 12；`rampTable` 槽位仍 10） | `XfStepSpec` **64→80** | **破坏性（显式失败）** |
| **丙-1**（只改语义） | 2541（±0） | 零 | 绿 | 绿 | 不变 | **不可实现**（无归属通道） |
| **丙-2**（改签名） | **2541（±0）** | **-1 / +1 FN** | **红**（exit 1） | 绿 | 不变 | **破坏性（可能静默错参）** |
| **丙-3**（新增入口） | **2544（+3）** | `+ 2 FN` + `+ 1 头标记行` | **红**（exit 1，纯新增） | **绿** | 不变 | **非破坏性（纯增量）** |

**三条结论**（均为实测，不是推断）：

1. **「ABI 条目数不变」不等于「ABI 零变化」** ⇒ 丙-2 条目数 2541 一字不动，G5 **照样判红** ⇒ 裁定 113 `:2721` 的括注「签名不动 ⇒ ABI 条目数不变 ⇒ 破坏性最小」**只在「新增入口而不动旧入口」（丙-3）时才成立**。
2. **「条目数 +1」有两种截然不同的破坏性质**：甲/乙是**结构体布局变**（`structSize` 变 ⇒ 旧宿主必 `XF_BAD_PARAM`，**响亮失败**）；丙-2 是**签名变而符号名不变**（旧宿主**可能静默错参**）⇒ 后者风险更高。
3. **指针门禁是第二道牙**：`tools/abi_ptr.py` 冻结的是公共结构体**指针字段的存在性 · 槽位序号 · 指针类别**（基线 140 槽位 / 48 结构体）⇒ 甲/乙**各新增 1 个指针槽位 ⇒ 红**；丙-2/丙-3 **不动公共结构体 ⇒ 绿**。

---

## 5. 族侧还需解决什么（③：族侧判据的候选与取证要求）

> 裁定 113 登记② 原文：「`Fatigue` 族**今天完全未落地**（实现是桩）⇒ 族侧的**收敛判据**（寿命评估的「不收敛」是什么意思）**尚无任何事实**⇒ ⇒ 即便公共面问题解决，**族侧仍需先立判据** ⇒ 登记。」

### 5.1 族侧现状（事实）

- 实现是生成桩（F17）⇒ **族侧没有任何数值行为** ⇒ 「不收敛」 today **没有承载物** ⇒ 判据必须**先立后测**，不能靠「跑跑看」。
- 族侧必须遵守的**最小契约**已由裁定 78 D9 定死（F16）：**每次返 `XF_OK` 都要写一次判定**；收敛写 `XF_STEP_CONVERGED` + 故障为空。
- 裁定 78 类甲要求：族侧落地**之后**才可撤 `XfFatigue_Life` 的 `XF_MATH_NO_CONVERGE` 承诺（`D-10:2017`）⇒ **撤承诺是族侧落地之后的最后一步**（§7 批次 F4）。

### 5.2 族侧判据候选（每条：判据 · 取证要求 · 门禁形式）

| # | 候选判据 | 内容 | 取证要求 | 门禁形式 |
|---|---|---|---|---|
| **F1** | **域内即收敛** | 若寿命计算是「对数插值 + 反解」，则**无迭代** ⇒ 「收敛」= 曲线存在 ∧ 目标幅值落在曲线域内 ∧ 插值成功 | 单测断言：族返 `XF_OK` ⇒ `XfSolver_AskVerdict` 读到 `outcome == XF_STEP_CONVERGED` **且** `hasFault == 0` | 单测（断言存在性） |
| **F2** | **域外 ⇒ 状态码，不是判定** | 幅值超出曲线域 ⇒ `XF_MATH_DOMAIN`（`Fatigue.h:212` + 矩阵行 `:231` 已承诺该码）⇒ 它是**模型事实**，**不是数值失败** ⇒ 不进 fault 通道 | 单测：域外幅值 ⇒ 返 `XF_MATH_DOMAIN` **且不写判定** | 单测 + `failmatrix`（矩阵已列该码） |
| **F3** | **「临界平面未找到」归哪边** | `XfFatigueResult.criticalFound`（`Fatigue.h:119`）已有该字段 ⇒ 需裁：它是**模型事实**（该点本就无控制平面）还是**数值失败**（搜索失败）？候选：(a) 写进结果字段 + 返 `XF_OK`；(b) 写判定（非 CONVERGED）+ 故障类别 | ⚠ **本项未取证**：可用的判定类别（`XfStepOutcome` 枚举）与故障类别（`XF_CONV_F_*` 宏）的完整清单在 `include/XF/Solver/Convergence.h`（**不在本项读范围**）⇒ 见 §9 申请 | **需负责人裁定 + 单测** |
| **F4** | **网格尺寸登记 —— 公共面缺口** | `Fatigue.h:22-25` 与 `:174-175` 承诺「寿命结果必须带网格尺寸」，但 `XfFatigueResult`（`:116-127`）**没有该字段**（F18/F19）⇒ 候选：(a) 给 `XfFatigueResult` 加 `double meshSize;` ⇒ ABI **+1 条 FL**（与 §1.2 的 `FL` 同型）；(b) 走内核既有元数据通道 ⇒ ⚠ **我未取证**（需结果层头）；(c) 撤掉该散文承诺<br>⚠ **额外风险**：`XfFatigueResult` **没有 `structSize`**（F18）⇒ 加字段**没有版本护栏** ⇒ 旧二进制会**静默**误读 ⇒ 比改版本化结构体更危险 | 裁定 (a)/(b)/(c) 之一；若 (a) ⇒ 必须同时加 `structSize` 护栏或同步 minor 提升 | 裁定 + ABI 批次 + 单测（断言结果里能读回网格尺寸） |
| **F5** | **曲线名回填** | `Fatigue.h:142` 承诺曲线名「进结果元数据」，但 `XfFatigueResult` **也没有曲线名字段**（F18）⇒ 与 F4 **同型缺口** ⇒ 候选同 F4 的 (a)/(b)/(c) | 同上 | 同上 |
| **F6** | **确定性** | 同一输入逐位相同；临界平面角度扫描**固定步长 36**（`Fatigue.h:192-193` 已承诺）⇒ 归约按域号升序串行（23 篇 关卡 3） | 单测：两次运行逐位比对（含 `lifeMin` / `damage` / `planeAngle`） | 单测 |
| **F7** | **雨流计数的前置归属** | 文件头 `:11-13` 承诺「循环计数（雨流计数）发生在本层之前，且计数结果带进元数据」；`XfFatigue_Life` 的 ctx「含循环历程与应力场序列」（`:167`）⇒ **公共面没有任何「循环历程」载体**（`ctx` 是不透明 `void*`；`XfFatigue_Life` 无历程形参）⇒ **这是与「曲线名」同类的第二个诚实来源缺口，且更靠前** | ⚠ **我未取证**：`XfSolverCtx` 的字段构成在 `include/XF/Solver/LayerCtx.h`（不在读范围）⇒ 见 §9 申请 | **需负责人裁定**（曲线名之外，曲线「历程」也必须定来源） |

### 5.3 族侧判据与公共面的耦合（结论）

- **F3/F4/F5 三条都可能要求公共面再动一次**（加字段 / 加枚举 / 撤承诺）⇒ ⇒ **公共面的一次性落地批次应排在族侧判据之后**（§7 的顺序），否则会出现**两次 ABI 批次**。
- **F7 是本项发现的第二个「诚实来源」缺口**：裁定 113 只登记了「曲线名」，而 `XfFatigue_Life` 要的**循环历程**同样无来源 ⇒ **即便公共面（曲线）定了，族侧仍接不上** ⇒ 必须在裁定里一并登记。

---

## 6. 必须先裁的决策点清单（④：问题 / 读法 / 后果 / 倾向）

| # | 问题 | 读法 | 后果 | 倾向（技术倾向，非裁定） |
|---|---|---|---|---|
| **D-1** | **形态总选** | A=丙-3（新增分析级入口）· B=丙-2（改旧入口签名）· C=甲（名进 `XfAnalysisSpec`）· D=乙（名进 `XfStepSpec`） | A：ABI 2541→2544 纯增量、零破坏，但**双注册表**；B：条目数不变但 G5 红 + **旧二进制可能静默错参**；C/D：+1 FL + 结构体尺寸变 ⇒ 旧宿主显式失败，但**曲线数据归属问题没解**（登记①仍在） | **A（丙-3）**—— 唯一同时满足「签名不动」「曲线随分析销毁释放」「对既有宿主零破坏」三条；**C/D 可在 A 之后叠加**（甲/乙解决「多曲线/多步换曲线」的能力问题） |
| **D-2** | **装配顺序**（裁定 113 字面与「分析级」互斥） | A=订正为「Create → Register → AddStep → RunStep」· B=曲线随 spec 传入（即甲/乙，注册发生在 Create 之前但那时**尚未归属任何分析**） | A：与「分析级归属」自洽，但**须订正裁定 113 的一句**；B：实为甲/乙 | **A**，并请负责人**明文订正裁定 113**（否则实现方会照字面做不出「分析级」） |
| **D-3** | **分析级曲线表放哪** | A=**族私有状态槽**（`XF_FAMILY_FATIGUE`，与四族同款）· B=`AnalysisImpl` 新增成员 · C=ctx 之外第三处 | A：分配点唯一（分析层）、随分析 Arena 释放、族只填槽不分配不释放（裁定 78 D2/D6）、公共面零泄漏（`familyState` 仍 `void*`）；B：族**取不到**（族只能经 ctx 触达分析私有数据）⇒ 排除；C：无归属、无释放点 | **A**（需 `src/Solver/SolverInternal.h` 增 `XF_FAMILY_FATIGUE` ⇒ **私有头 ⇒ 零 ABI**） |
| **D-4** | **公共入口落哪个头** | A=**新头**（`include/XF/Solver/FatigueScope.h`）· B=改已冻结的 `Fatigue.h` | A：ADR-0016 先例（裁定 79 的「新头 + 新入口」）；B：同样是改已冻结头 ⇒ 破坏性相当但**污染既有头的既有语义** | **A** |
| **D-5** | **新入口的实现位置** | A=**分析层**（`Analysis.cpp`）· B=Fatigue 侧新建 `.cpp` | A：分析层持有 `AnalysisImpl` / `ResolveAnalysis` / `EnsureFamilyState` ⇒ 可**代族写入族私有槽**（分配唯一入口仍在分析层）；先例：`XfSolver_AskCtx` 声明在 `LayerCtx.h`、实现于 `Analysis.cpp:1086-1097`。B：需要新增「句柄 → 分析私有对象」的内部通道 ⇒ 成本更高 | **A** |
| **D-6** | **双注册表同名谁赢** | A=编排路径**只**查分析级表（旧表只服务直调/兼容期）· B=先查分析级、未命中再查进程级 | A：单源可判，未命中显式暴露为 `XF_NOT_IMPLEMENTED`；B：同名两套数据 ⇒ **事实上的二义** ⇒ 与「绝不返回伪成功」纪律相悖 | **A**（把二义变成显式的「查不到」） |
| **D-7** | **族侧从哪取曲线** | A=保留 `XfFatigue_Life` 的 `curveName` 形参，族在**族私有槽**里按名查（**族签名不动 ⇒ ABI 零影响**）· B=编排层解析后把**曲线数据**传给族 | A：族签名零变化；B：要改 `XfFatigue_Life` 的已发布签名 ⇒ 破坏性 | **A** |
| **D-8** | **未注册 / 名字写错的失败形态与严重级** | A=编排层在**步驱动之前**预解析 ⇒ 未命中即返 `XF_NOT_IMPLEMENTED`（**不写出参**）· B=保持到族内再解析 | 事实：`XF_NOT_IMPLEMENTED` 严重级 = **MILD**（`Status.h:107`），而 `Status.h:246-258` 明写「**MILD 不等于成功**」「调用方须用 `XfStatus_Severity` 决定」⇒ 宽松宿主可能**静默跳过**；A 把失败**提前**到编排层 ⇒ fail-fast | **A**（fail-fast；不新增状态码） |
| **D-9** | **曲线数据何时深拷贝** | A=**注册时**由分析层拷进分析 Arena（一次）· B=查询时拷 | A：宿主注册返回后即可释放自己的缓冲（沿用 `Fatigue.h:147-148` 的既有承诺）⇒ 随分析销毁释放；B：每次查询多一次拷贝，且宿主缓冲须活到查询时 | **A** |
| **D-10** | **族侧判据落点**（F1/F2/F3/F4/F5/F7 的组合） | A=F1+F2 为主、F3 待裁、F4/F5 走公共面同批、F7 需另立来源裁定 | 属负责人裁定范围（裁定 113 登记②）⇒ 我只给候选与取证要求 | **不代裁**（本项只登记） |

---

## 7. 推荐形态的落地批次划分（⑤：顺序与闸门）

> **倾向形态 = 丙-3（D-1/D-3/D-4/D-5/D-6/D-7/D-8/D-9 全部落到丙-3 一侧）**；甲/乙作为**能力补强**排在丙-3 之后。**顺序为技术倾向，批次与闸门由负责人裁定。**

| 批次 | 内容 | 动公共面？ | 前置 | 闸门（必须全绿才算过） |
|---|---|---|---|---|
| **F0** | **裁定 D-1~D-10** + 族侧判据 F1/F2/F3/F4/F5/F7 + **明文订正裁定 113 的「Create 之前注册」一句** | 否 | 本报告 | 裁定入册；每个决策点有结论、有反向风险登记 |
| **F2** | **族侧判据落地**（先于公共面）：F1/F2 的单测骨架；F3 的类别映射；F4/F5 的通道裁定；F7 的来源裁定 | 可能（若 F4/F5 裁定为加字段 ⇒ 记入 F1 一次做完） | F0 | 单测先红（红 = 断言存在的证明，**不得**放宽判据求绿）；判据文档入册 |
| **F1** | **公共面一次性落地**（丙-3：新头 + 2 入口 + 新头失败矩阵块与散文逐条对齐）；同批 `src/Solver/SolverInternal.h` 增 `XF_FAMILY_FATIGUE`（**私有头 ⇒ 零 ABI**）；`Analysis.cpp` 增实现（分析层代族写槽）；**`CallSolveBackend` 的 FATIGUE 分支保持未接线**（等 F3） | **是** | F0 + F2 | ① `abi.py` 漂移**恰为 +3 行（2 FN + 1 头标记）且零删除**；② `abi_ptr.py` **绿**；③ `prose_matrix_check` **PM001 = 0**；④ 新头矩阵与散文逐条对齐（PM001 判红）；⑤ `failmatrix` 无违规 |
| **F3** | **族侧实现 + 接线**：Fatigue 族真实现（摘桩，`src/Solver/Fatigue/Stub.cpp`）· `CallSolveBackend` 的 `XF_STEPKIND_FATIGUE` 分派接线 · 每次返 `XF_OK` 写判定（裁定 78 D9）· 曲线名解析走族私有槽 | 否（若 F2 另有裁定则同批） | F1 + F2 | ① 族单测绿（含 F1/F2/F6）；② 编排路径端到端：**两分析各自不同曲线**互不串台；③ `gen_stub.py --check` 绿；④ `failmatrix` / `prose_matrix_check` / `abi` / `abi_ptr` 全绿 |
| **F4** | **撤承诺**（**最后一步**）：删 `XfFatigue_Life` 的 `XF_MATH_NO_CONVERGE` 承诺 + 矩阵行与共同纪律段**同批**改（裁定 78 类甲 / 裁定 163③） | 纯注释 | **F3 通过**（裁定 164⑥ 的顺序硬约束：撤承诺严禁早于承载落地） | ① `prose_matrix_check` **PM001 = 0**；② 散文与矩阵**逐条人工对账**（门禁不拦语义失同步）；③ `failmatrix` 无违规 |

**顺序的一句话理由**：**公共面（F1）排在族侧判据（F2）之后**，是因为 F4/F5（网格尺寸 / 曲线名回填）**可能要求公共面再加字段** ⇒ 先立判据再一次性动公共面 ⇒ **避免两次 ABI 批次**；而**撤承诺（F4）必须排在族侧实现（F3）之后**，是裁定 164⑥ 的硬约束。

---

## 8. 事实 / 推断分离

### 8.1 事实（均附命令 + 输出）

1. `abi.py` 基线 **2541** 条；`abi_ptr.py` 基线 **140 槽位 / 48 结构体**（§1.2）。
2. 甲 = **2542**（`+ FL curveName`）、乙 = **2542**（`+ FL curveName`）、丙-2 = **2541**（`-1/+1`）、丙-3 = **2544**（`+2 FN +1 头标记行`）；对照组 v0 = **2541 绿**（§1.2）。
3. `abi_ptr.py`：甲红（`XfAnalysisSpec.curveName` 槽位 5）、乙红（`XfStepSpec.curveName` 槽位 12）、丙-2 绿、丙-3 绿（§1.2）。
4. `sizeof(XfAnalysisSpec)` **56→64**（甲）；`sizeof(XfStepSpec)` **64→80**（乙）；乙的 `offsetof(rampTable) == 48` **不变**（§1.4）。
5. `prose_matrix_check` 退出码 **0**，309 差异（**PM001 0**）、64 头 / 289 入口 / 62 码（§1.1）。
6. 仓库本体的 `abi.py --check` **当前就是红的**（exit 1），原因是他人**未跟踪**的 `include/XF/Solver/FaultText.h`（+2 条）⇒ 我的读数已排除它（§1.3）。
7. `XF_STEPKIND_FATIGUE` 今天走「后端未接入」；注释明写「FATIGUE → `XfFatigue_Life` 需**曲线名**」（`Analysis.cpp:617-628`）。
8. `XfAnalysisSpec` / `XfStepSpec` **无任何曲线字段**（`Analysis.h:129-136` / `:101-114`）。
9. 曲线注册是**进程级、无注销入口、必须内部拷贝**（`Fatigue.h:141-151`）。
10. 族私有表由分析层惰性创建、从分析 Arena 分配、随分析销毁释放（`Analysis.cpp:461-512` + `:1081`）。
11. 步的 `rampTable` 在 `AddStep` 时深拷贝进分析 Arena（`Analysis.cpp:815-826`）。
12. `XfFatigueResult` **无 `structSize`、无网格尺寸、无曲线名字段**（`Fatigue.h:116-127`），而头文件承诺了后两者（`:22-25` / `:142` / `:174-175`）。
13. Fatigue 族实现仍是生成桩（`src/Solver/Fatigue/Stub.cpp`，grep 命中 `:45` / `:51` / `:57`）。
14. `XF_NOT_IMPLEMENTED` 严重级 = **MILD**；`Status.h:246-258` 明写「MILD 不等于成功」。
15. `XfAnalysis` 的类型声明在 `XF/Core/Entity.h`（`Analysis.h:72`）。

### 8.2 推断（标明为推断）

1. 「丙-1（只改语义、签名不动）**不可实现**」⇒ 依据是 F1/F5（现有入口无归属参数）+ 纪律「禁静态可变全局状态」⇒ **推断**（未经实现验证）。
2. 「丙-2 对旧二进制**可能静默错参**」⇒ 依据是 C ABI 符号名不变 + `ResolveAnalysis` 的句柄解析口径 ⇒ **推断**（未做二进制兼容实验；可由迁移测试证伪/证实）。
3. 「族私有状态槽是分析级曲线表的最佳落点」⇒ 依据是裁定 78 D2/D6 的既有口径 ⇒ **推断**（需 `src/Solver/SolverInternal.h` 的实际布局确认，见 §9 申请 3）。
4. 「寿命评估若是插值+反解则无迭代 ⇒ 收敛=域内」⇒ **推断**（族是桩，无任何实现事实；裁定 113 登记② 已明说「无任何事实」）。

### 8.3 未取证 / 本项无法判定（登记，不假装覆盖）

1. **族侧不收敛判据 ↔ `XF_STEP_*` / `XF_CONV_F_*` 的映射**（F3）—— 需 `include/XF/Solver/Convergence.h`（§9 申请 1）。
2. **ctx 是否承载「循环历程」**（F7）—— 需 `include/XF/Solver/LayerCtx.h`（§9 申请 2）。
3. **分析级曲线表的实际落点与代价**（D-3）—— 需 `src/Solver/SolverInternal.h`（§9 申请 3）。
4. **Fatigue 族「摘桩」的实际工作量** —— 需 `src/Solver/Fatigue/Stub.cpp`（§9 申请 4）。
5. **「结果元数据」是否另有内核通道**（F4/F5）—— 需结果层公共头（§9 申请 5）。

---

## 9. 需要扩大读范围的申请（**请负责人指定行段**）

> 我在本项内**没有**自行读下列文件。请指定行段或授权整读（其中 1–4 建议授权整读，文件都很小）：

| # | 文件 | 我需要的具体内容 | 为什么必须读 |
|---|---|---|---|
| 1 | `include/XF/Solver/Convergence.h` | `XfStepOutcome` 枚举段 + `XF_CONV_F_*` 宏段（各 ≤40 行） | 给 F3「临界平面未找到」找**可用的判定/故障类别**；没有类别清单就没法写族侧判据 |
| 2 | `include/XF/Solver/LayerCtx.h` | `XfSolverCtx` 结构体定义段（≈30 行） | 判定 F7「循环历程有没有载体」—— 这是与曲线名同类的第二个诚实来源缺口 |
| 3 | `src/Solver/SolverInternal.h` | 全文（≤120 行） | 确认 D-3「族私有状态槽」的实际布局与 `XF_FAMILY_*` 增项代价（**私有头 ⇒ 零 ABI**，但要确认） |
| 4 | `src/Solver/Fatigue/Stub.cpp` | 全文（≤80 行） | 确认「摘桩」的起点与 `XfFatigue_RegisterCurve`/`AskCurve` 今天是纯桩还是有半成品逻辑（影响 F3 的工作量） |
| 5 | 结果层公共头（`include/XF/Post/…` 或等价） | 「结果元数据」机制的定义段 | 判定 F4/F5 是「加字段」还是「走既有元数据通道」—— 这直接决定公共面要不要二次动 |

---

## 10. readScope 偏差声明（读了路权外的哪些文件 / 做了什么）

**在 readScope 内**：`include/XF/Solver/Fatigue.h`（整头）· `include/XF/Solver/Analysis.h`（整头）· `src/Solver/Analysis/Analysis.cpp`（整文件）· `include/XF/Core/{Status,Handle,Mem}.h`（整头）· `docs/DEFECTS/evidence/l8_fam_write_scope.md`（整文件）· `docs/DEFECTS/D-10-dense-rulings.md` 的裁定 78（`:1994-2026`）/ 108（`:2628-2643`）/ 113（`:2711-2727`）段。

**在 readScope 外（披露）**：

| # | 文件 | 读取方式 | 为什么读 |
|---|---|---|---|
| 1 | `tools/abi.py` | **整文件读**（112 行） | ② 的实测口径取证：它比的是**行集合**（签名 / 枚举 / 4 空格缩进的字段名），**不取注释** ⇒ 才能准确说清「条目数」是什么。⚠ 这是路权外读取，如认为越界请指出。 |
| 2 | `src/Solver/Fatigue/Stub.cpp` | **仅 grep**（未整读） | 核实「族实现仍是桩」这一事实（命中 `:45` / `:51` / `:57`） |
| 3 | `src/**` | **仅 grep**（`XfFatigue_RegisterCurve|AskCurve|Life`） | 同上，定位实现文件 |
| 4 | `docs/ABI/XF_0.2.0-abi.txt` | **仅 grep** | 核对基线里 `RegisterCurve` / `AskCurve` / `FaultText` 的存在性（确认未跟踪头不在基线内） |
| 5 | `docs/ABI/XF_0.2.0-abi-ptr.txt` | **前 40 行 + grep** | 确认指针门禁冻结的是「存在性 · 槽位序号 · 指针类别」而非宽度/偏移 |
| 6 | `docs/ABI/XF_0.2.0-typedef-prose.txt` | **仅 grep**（零命中） | 确认 typedef 散文冻结不覆盖 `XfFatigueCurve` / `XfAnalysisSpec` / `XfStepSpec` |
| 7 | `docs/ABI/XF_0.2.0-family-name.txt` | **仅 grep**（零命中 FATIGUE/FLUID/SPECTRAL） | 确认族名门禁不覆盖内部 `XF_FAMILY_*` ⇒ 增 `XF_FAMILY_FATIGUE` 零 ABI |
| 8 | `tools/abi_ptr.py` · `tools/prose_matrix_check.py` | **只运行，未读源码** | 取 ABI 指针门禁与验收门禁读数 |
| 9 | `git status` / `git diff` / `git log` | **只读** | 取基线与工作树状态（§1.3） |

**未读**：`txt/XF/` 下任何文档 · README · `docs/BACKLOG/queue.json` · `src/Solver/SolverInternal.h` · `src/Solver/Fatigue/Stub.cpp`（整读）· `include/XF/Solver/{Convergence,LayerCtx,Fault}.h` · 结果层任何头 · 除 `tools/abi.py` 外的任何工具源码。

---

## 11. 声明

- **本项未改任何源文件、头文件、测试、CMake、队列与裁定文档。**
- **新增文件仅两个**：本报告 `docs/DEFECTS/evidence/fatigue_curve_ownership.md`；一次性测量脚本 `build/l8_fat_abi_edit.py` / `build/l8_fat_abi_probe.sh` / `build/l8_fat_acceptance.sh` / `build/l8_fat_sizeof.cpp` 与副本目录 `build/abi_probe/`（**`build/` 已被 `.gitignore:4` 排除，`git check-ignore -v` 实录见 §1.3** ⇒ 不进版本库）。
- **未执行 `git add` / `git commit` / `git push`**；§1.3 列出的工作树改动**均为他人所改**，我未触碰。
- **本报告不代裁**：§3 的形态选择、§6 的 D-1~D-10、§5.2 的族侧判据、§7 的批次顺序，**均留待负责人裁定**；文中「倾向」是技术倾向与理由，**不构成裁定**。
- **未放宽任何判据**：验收门禁 `prose_matrix_check` 的 PM001 = 0（绿）；ABI 读数全部来自**副本**且含对照组与污染对照；未修改仓库的 `docs/ABI/*` 基线。
