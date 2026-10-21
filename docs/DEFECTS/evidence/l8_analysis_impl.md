# L8 Analysis 族：从生成桩到最小可用的真实实现（`L8-ANALYSIS-IMPL`）

> **快照**：2026-10-20 13:11–14:40 (+08:00)；仓库 `E:\MiniMax\XF`（WSL 路径 `/mnt/e/MiniMax/XF`）；
> 工具链 WSL Ubuntu-26.04 + GCC（**Python 只在 WSL 可用**）。
> **本项归属**：`docs/BACKLOG/queue.json` 的 `L8-ANALYSIS-IMPL`（owner = `worker-analysis`）⇒ `owns` 恰为三个文件：
> `src/Solver/Analysis/Analysis.cpp`、`tests/Unit/Solver/TestAnalysis.cpp`、`docs/DEFECTS/evidence/l8_analysis_impl.md`。
> **公共面零变化**：`include/XF/Solver/Analysis.h`、`include/XF/Solver/LayerCtx.h`、
> `include/XF/Solver/Fault.h`、`include/XF/Solver/Convergence.h` **只读**，一个字节未改；
> `src/Solver/LayerCtx/LayerCtx.cpp`（过渡绑定表）**只读**，一个字节未改。
> 契约缺口一律**只报告不修改**（§7）。
>
> **复现命令**（WSL，全部临时产物落 `/tmp/xf_l8ana/`，不进仓库）：
> ```bash
> cd /mnt/e/MiniMax/XF
> # ① 独立编译（实现按任务书旗串；单测按任务书旗串）
> g++ -std=c++20 -Wall -Wextra -Werror -Iinclude -Isrc -c src/Solver/Analysis/Analysis.cpp -o /tmp/xf_l8ana/an.o
> g++ -std=c++20 -Wall -Wextra -Iinclude -Itests -Itests/Framework -c tests/Unit/Solver/TestAnalysis.cpp -o /tmp/xf_l8ana/ta.o
> # ② 链接 + 运行（依赖 Core 四件套 + Fault；**不链 LayerCtx.o**，见 §5.1）
> g++ -std=c++20 /tmp/xf_l8ana/an.o /tmp/xf_l8ana/ta.o \
>   /tmp/xf_l8ana/{Handle,Status,Mem,Diag,Fault}.o -o /tmp/xf_l8ana/test_analysis
> /tmp/xf_l8ana/test_analysis
> # ③ 门禁
> python3 tools/lint.py --root . ; python3 tools/plancheck.py --root . ; python3 tools/enccheck.py --root .
> ```

---

## 0. 结论（各一句）

1. **分析从桩变成真实对象**：`src/Solver/Analysis/Analysis.cpp`（**新文件**，759 行）实现 `Analysis.h` 的**全部 8 个入口**，
   并实现 `LayerCtx.h` 的借用入口 `XfSolver_AskCtx` ⇒ **层内上下文即分析对象的内嵌成员**（`XfSolverCtx ctx;`，
   定长 ⇒ **ctx 零堆分配**），**一分析一 ctx** 由对象布局保证，不再由外部绑定表保证。
2. **一分析一 ctx 三条判据全部钉住**：同一分析两次借用返回**同一** ctx；不同分析返回**不同** ctx；
   分析销毁后借用**失败且不写出参** ⇒ 单测 **asserts=178 failed=0**。
3. **步驱动最小可跑**：`XfAnalysis_RunStep` 跑的是**真**的增量循环与切回记账骨架；求解后端未接入 ⇒
   增量不获求解 ⇒ 步**合法终止**（`XF_STEP_TERM_MAXCUTBACK`）并把结构化故障写进**该分析自己的 ctx 故障槽**
   ⇒ **不收敛走判定不走状态码**（XF_OK + `outcome` + `XfConvergeFault`），**不伪造「已收敛」**。
4. **变异对照三处全部变红**（改前 0 报 / 改后 1、6、3 报）⇒ 断言有牙齿，不是恒真（§6）。
5. **⚠ 接线须知（必读，§5.1）**：本项落地后 `XfSolver_AskCtx` **在两个 .cpp 里各有一份定义** ⇒
   **链接期重复符号**；这是「分析真实化」与「删过渡表」被拆成两项的**必然中间态**，
   迁移项 `L8-CTX-BINDING-MIGRATE` 删掉 `LayerCtx.cpp` 那份后即消失（§5.2 已实测验证：删后链接通过、单测全绿）。
6. **契约缺口 6 条已登记**（§7）：其中 **G-1（出参是双指针，与 `typedef XfHandle XfAnalysis` 冲突 ⇒ 惯用写法编译不过）**
   是**硬缺口**，其余 5 条为散文/矩阵/结构体的口径问题。**本项一律只报告、不改公共面。**

---

## 1. 交付物与文件所有权

| 文件 | 状态 | 行数 | 说明 |
|---|---|---|---|
| `src/Solver/Analysis/Analysis.cpp` | **新建** | 759 | 8 个 `Analysis.h` 入口 + `XfSolver_AskCtx`；零第三方依赖、禁异常、禁 RTTI、禁裸 `new`/`delete` |
| `tests/Unit/Solver/TestAnalysis.cpp` | **新建** | 603 | 12 个用例；**asserts=178 failed=0** |
| `docs/DEFECTS/evidence/l8_analysis_impl.md` | **新建** | 本文件 | 证据报告 |

**未改动**（只读，逐个确认）：`include/XF/Solver/Analysis.h`、`include/XF/Solver/LayerCtx.h`、
`include/XF/Solver/Fault.h`、`include/XF/Solver/Convergence.h`、`src/Solver/LayerCtx/LayerCtx.cpp`、
`src/Solver/Analysis/Stub.cpp`、`src/CMakeLists.txt`、`tests/CMakeLists.txt`、`tools/gen_stub.py`。
`git status --porcelain` 中本项**只新增**上面三个文件（另有 10 个**他人在飞**的既有改动，非本项）。

**readScope 声明**：读了任务书列明的 8 个文件，另加只读参考
`src/Core/Service/{Handle,Status,Mem,Diag}.cpp`、`src/Solver/Fault/Fault.cpp`、
`src/Solver/Convergence/Convergence.cpp`、`src/Linalg/Sparse/Csr.cpp`（句柄表范式）、
`src/Linalg/LinalgInternal.h`（层内接缝范式）、`tests/Framework/Assert.h`、
`tests/Unit/Solver/{TestSolverFault,TestLayerCtx,TestConvergence}.cpp`、
`tools/{lint,plancheck,enccheck,depscan,ghostapi,failmatrix,gen_stub}.py`、
`docs/BACKLOG/queue.json`、`docs/DEFECTS/evidence/convergence_pure_impl.md`（报告体例）。
**未读**：与本项无关的层实现、`txt/` 设计资料全文。

---

## 2. 分析对象的内存布局

### 2.1 布局（`AnalysisImpl`，`Analysis.cpp` 的 `struct AnalysisImpl`）

| 字段 | 类型 | 内嵌/arena | 含义 |
|---|---|---|---|
| `ctx` | `XfSolverCtx` | **内嵌成员**（定长） | **层内上下文**：首字段即 `XfFaultCtx` 故障槽 ⇒ **ctx 零堆分配** |
| `arena` | `XfArena*` | 句柄 | 本分析**自有**的 Arena（步记录、步槽位数组、ramp 表副本都在此） |
| `mesh` | `XfMesh` | 内嵌（句柄值） | 关联网格（只做**形态**登记；活性判定属网格层） |
| `parallel` | `XfParallelConfig` | 内嵌 | 并行配置（值拷贝） |
| `domainNums` | `int32_t` | 内嵌 | 并行域数（≥1） |
| `stepCount` | `int32_t` | 内嵌 | 已登记步数（步序号连续） |
| `stepCap` | `int32_t` | 内嵌 | 步槽位数组容量 |
| `stepSlots` | `uint32_t*` | **Arena 分配** | 步的**全局槽位号**数组（按需翻倍增长） |
| `gen` | `uint32_t` | 内嵌 | 世代号（每槽 +1，8 位回卷） |
| `live` | `uint8_t` | 内嵌 | 1 = 对象存活 |

`StepSlot`（步记录）同样在 **Arena** 内：`ownerAna`（所属分析句柄）、`stepId`、`spec`（`XfStepSpec` 值拷贝）、
`committedIncs`、`restartInc`、`gen`、`live`。

### 2.2 谁分配、谁释放

- **分配**：`XfArena_Create` → `XfArena_Calloc`（**禁裸 `new`/`delete`**；`Mem.h` 的纪律：一切分配经 `XfMem`/`XfArena`）。
  分析对象本体、步记录、步槽位数组、ramp 表副本**全部**落在**该分析自己的 Arena** 里。
- **释放**：`XfAnalysis_Destroy` ⇒ 先在表里**清空步槽**（步视图随之失效）⇒ 再清空分析表槽位
  ⇒ 最后 `XfArena_Destroy(impl->arena)` **整体释放**（不逐对象释放 ⇒ 不混用两套内存纪律）。
- **步的 ramp 表是深拷贝**进 Arena 的 ⇒ 步视图的有效期**只取决于分析的存活**（与
  `Analysis.h` 的「只读视图，随分析销毁而失效」一致）；宿主自己的表数组在加步后即可释放。
- **零分配点**：层内上下文（`ctx` 是定长内嵌成员）⇒ 借用与诊断路径零分配、零失败模式。

### 2.3 模块级可变状态（`lint.py` L013 只禁**文件作用域**静态可变状态）

本文件有 **3 个函数内 static**（Meyers 单例，初始化线程安全），逐个显式说明：

| 符号 | 性质 | 说明 |
|---|---|---|
| `AnalysisTable()` | 句柄表（`AnalysisImpl*` + 每槽世代号） | 函数内 static ⇒ 不落文件作用域；零初始化 ⇒ 全为空槽 |
| `StepTable()` | 步句柄表（`StepSlot*` + 每槽世代号） | 同上 |
| `TableLock()` | 私有 `std::atomic_flag` 自旋锁 | 仓内无互斥原语（`Core/Thread.h` 明写内核不代管宿主线程策略）⇒ 沿用 `LayerCtx.cpp` 的**私有自旋锁**范式；临界区只有「认领槽位 + 登记」几条指令 |

（其余为 `constexpr` 编译期常量，非可变状态。）

**槽位分配是线性扫描**（不落哈希序）⇒ 句柄取值可跨机器比对；**世代号按槽递增**（8 位回卷 ⇒ ABA 风险按
`Core/Handle.h` 的既定说明降级为「极低概率且可观测」）。

---

## 3. ctx 与分析对象的绑定方式

### 3.1 绑定形态：**向分析对象索取**（零新增公共入口）

```
XfSolver_AskCtx(ana, ctx)          ← include/XF/Solver/LayerCtx.h（**公共头已声明，本项未新增任何公共声明**）
      │  *ana → 句柄值（域|槽位|世代）
      ▼
ResolveAnalysis(句柄)               ← 校验形态 + 槽位越界 + 世代号
      ▼
AnalysisImpl::ctx                   ← **内嵌成员**（定长 ⇒ 零堆分配）
      ▼
*ctx = &impl->ctx                   ← 借出**借用视图**（不转移所有权、不可单独释放）
```

⇒ **公共面零变化**：`include/XF/Solver/LayerCtx.h` 一字未改；**不需要新入口**，故 §7 里没有「待裁的接缝入口」。

### 3.2 为什么 ctx 是**内嵌成员**而不是表项

- 借用视图的**生命周期**由分析对象的生命周期决定（销毁 ⇒ 视图失效）⇒ 布局上就是「分析的一部分」；
- `LayerCtx.h` 的不变量「同一分析两次借用返回同一 ctx；借用视图随分析销毁失效」**由布局直接保证**，
  不依赖任何外部表的正确性；
- **零堆分配**：定长内嵌 ⇒ 借用路径零分配、零失败模式（`XF_OOM` 在本入口**不可达**，见 §7 的 G-4）。

### 3.3 上下文的初始化为什么**不**调用 `XfSolverCtx_Init`

`XfSolverCtx_Init` 定义在 `src/Solver/LayerCtx/LayerCtx.cpp`；若本文件调用它，链接器会把 `LayerCtx.o`
拉进每个目标的链接 ⇒ §5.1 的重复符号会**扩散到全部目标**（而不只是用到 ctx 的目标）。
故本文件用 `InitCtxInPlace` **就地**做同样的三行初始化（`structSize` / `familyState=nullptr` /
`XfFaultCtx_Init`）⇒ **故障槽的初始化仍只有一处实现**（`Solver/Fault.h` 的 `XfFaultCtx_Init`）。
迁移完成后，建议把这段就地初始化改回调用公共入口 `XfSolverCtx_Init`（**待办，非缺陷**）。

---

## 4. 入口的契约要点

| 入口（符号名为主） | 契约要点 | 失败码（留在冻结矩阵内） |
|---|---|---|
| `XfAnalysis_Create` | 版本化 `structSize` 必等；`domainNums ≥ 1`；`stepReserve ≥ 0`；`parallel.structSize` 必等；网格句柄可空但形态须合法；分析对象 + 步槽位数组在**自有 Arena**；句柄 = 域 1 + 线性槽位 + 世代号 | `XF_BAD_PARAM` / `XF_OOM` |
| `XfAnalysis_AddStep` | 步类型/ramp 枚举范围；`incInitial>0`、`0<incMin<incInitial`、`incMax>incInitial`、`maxCutback≥0`、`tauEnd≥0`；表 ramp 必须带表、**非表 ramp 不得携带表**；**步时间连续**（首步须为 0；后续步 = 上一步 `stepTime+tauEnd`，相对容差 1e-9）；ramp 表**深拷贝**进 Arena；步序号连续递增 | `XF_BAD_PARAM`（+ `XF_OOM`，**矩阵未列** ⇒ G-3） |
| `XfAnalysis_AskStep` | 序号越界（含负号）⇒ 拒绝；返回的是**只读视图**（随分析销毁失效） | `XF_BAD_PARAM` |
| `XfAnalysis_RunStep` | 取该分析的 ctx（内嵌成员）→ 驱动增量循环 → 写 `XfStepResult`（**必填**）；**步不属于该分析 ⇒ 拒绝**；不收敛 ⇒ `XF_OK` + `outcome` + 写进 ctx 故障槽的结构化故障 | `XF_BAD_PARAM` |
| `XfStep_AskSpec` | 规格**值拷贝**（含 `structSize`）；分析销毁后 ⇒ 拒绝（视图失效） | `XF_BAD_PARAM` |
| `XfStep_Restart` | 增量号须落在 `[0, 已提交增量数]`；本项尚无已提交增量 ⇒ 只有 0 合法 | `XF_BAD_PARAM` |
| `XfRamp_Eval` | 闭集：`CONST/LINEAR/STEP/EXP/SIN/SMOOTH/TABLE` 解析导数；`τ ∈ [0,1]`（NaN 也拒）；`USER` ⇒ 不可求值（**结构体无回调字段** ⇒ G-2）；表插值要求 τ **严格升序**；非有限值 ⇒ `XF_OVERFLOW`；**一切失败不写出参** | `XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` |
| `XfAnalysis_Destroy` | 空句柄/已销毁 ⇒ 无操作；**幂等**；先清步槽（步视图失效）再清分析槽，最后 `XfArena_Destroy` 整体释放 | —（void） |
| `XfSolver_AskCtx` | **借用视图**；句柄非法/悬空/已销毁 ⇒ 拒绝且**不写出参**；**惰性创建不再存在** ⇒ `XF_OOM` 不可达（⇒ G-4） | `XF_BAD_PARAM` |

**统一纪律**：除 `XF_OVERFLOW` 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
**数值失败（不收敛）一律不走状态码**（走 `XfStepResult.outcome` + `XfConvergeFault`）。

---

## 5. 独立编译与门禁的实测输出

### 5.1 独立编译（任务书旗串）

```
$ g++ -std=c++20 -Wall -Wextra -Werror -Iinclude -Isrc -c src/Solver/Analysis/Analysis.cpp -o /tmp/xf_l8ana/an.o
COMPILE OK
$ g++ -std=c++20 -Wall -Wextra -Iinclude -Itests -Itests/Framework -c tests/Unit/Solver/TestAnalysis.cpp -o /tmp/xf_l8ana/ta.o
TEST COMPILE OK
```

**按仓库严格旗串再编一遍**（`docs/DEFECTS/evidence/convergence_pure_impl.md` 用的那套，含
`-Wconversion -Wold-style-cast -Wpedantic -Wshadow -Wcast-qual -Wdouble-promotion -Wundef` 等）：**零告警通过**。

### 5.2 ⚠ 接线须知：迁移前的**重复符号**（两段式迁移的必然中间态）

本项与「删过渡绑定表」被拆成两项 ⇒ 迁移完成前 `XfSolver_AskCtx` **有两份定义**。实测：

```
$ g++ ... /tmp/xf_l8ana/an.o /tmp/xf_l8ana/layerctx.o /tmp/xf_l8ana/ta.o ... -o /tmp/xf_l8ana/test_dup
/usr/bin/x86_64-linux-gnu-ld.bfd: /tmp/xf_l8ana/layerctx.o: in function `XfSolver_AskCtx':
LayerCtx.cpp:(.text+0x16e): multiple definition of `XfSolver_AskCtx'; /tmp/xf_l8ana/an.o:Analysis.cpp:(.text+0x1c26): first defined here
collect2: error: ld returned 1 exit status
```

**迁移后形态的验证**（在**临时副本** `/tmp/xf_l8ana/postmig/LayerCtx.cpp` 上删掉过渡绑定表与
`XfSolver_AskCtx` 定义，即迁移项应当做的动作；**仓库内的 `LayerCtx.cpp` 未被改动**）：

```
迁移后副本已生成：/tmp/xf_l8ana/postmig/LayerCtx.cpp（原 143 行 → 新 70 行）
编译迁移后 LayerCtx： OK
链接（含迁移后 LayerCtx.o）： OK
运行：exit=0
[Unit/Solver/Analysis] asserts=178 failed=0
```

⇒ **迁移项的动作清单**（`L8-CTX-BINDING-MIGRATE`）：
① 删 `LayerCtx.cpp` 的**过渡绑定表**（`Binding` / `Bindings` / `BindLock` / `BindGuard`）与
`XfSolver_AskCtx` 的定义（保留 `XfSolverCtx_Init`）；② 公共面**零变化**（`LayerCtx.h` 不许改）；
③ **必须**同时改写 `tests/Unit/Solver/TestLayerCtx.cpp`（见 §5.3）。

### 5.3 ⚠ 既有套件 `TestLayerCtx.cpp` 在迁移后**必然失效**（须随迁移项改写）

`tests/Unit/Solver/TestLayerCtx.cpp` 建模的是「**任何形态合法的句柄都能借到 ctx**」（过渡表语义）。
分析对象持有 ctx 之后这条不再成立 ⇒ 迁移后该套件**先变红、再崩溃**（实测，临时副本形态）：

```
  FAIL tests/Unit/Solver/TestLayerCtx.cpp:148  XfSolver_AskCtx(&ana, &first) == XF_OK
       got=1 (非法参数（含空指针/越界/非法枚举）)
  FAIL tests/Unit/Solver/TestLayerCtx.cpp:149  first != nullptr
  ...
Segmentation fault        ← 崩在 160 行：first 为空却解引用 first->structSize
```

**受影响的用例**（符号名为主，行号以当前文件为准）：
`CaseAskUnique`（假句柄 `MakeAnalysis(slot)`）、
`CaseFaultInterop`（假句柄）、
`CaseFamilyNotEnabled`（假句柄）、
`CaseOomWhenTableFull`（**依赖过渡表填满 ⇒ XF_OOM**；迁移后该路径**消失**，须删除或改写）。
`CaseAskNegative` 的「空句柄 ⇒ `XF_BAD_PARAM`」与「`ctx` 为 NULL ⇒ `XF_BAD_PARAM`」两条**仍成立**。
⚠ 该文件**不在本项 owns 内** ⇒ 本项**未改动它一个字节**，只在此登记。

### 5.4 门禁实测输出（全部在本项落地后重跑）

```
$ python3 tools/lint.py --root .
lint: 扫描 186 文件，发现 0 处
$ python3 tools/plancheck.py --root .
plancheck: 扫描 171 文件，发现 0 处
$ python3 tools/enccheck.py --root .
enccheck: 扫描 287 个文本文件，发现 0 处（替换字符 0 · 非 UTF-8 0）
$ python3 tools/depscan.py --root .
depscan: 扫描 134 文件，发现 0 处违规（软阈告警 1 处：include/XF/Solver 文件数 13 > 软阈 12 · **既有**）
$ python3 tools/ghostapi.py
ghostapi --check: 公共头声明 439 个 / src/ 文件 71 个 / 真实实现 207 个 / 生成桩 268 个
ghostapi --check: 判红 0 处；已登记待裁定 0 处
ghostapi --check: 层内接缝 28 处（内部头有声明、刻意不在公共面，不判红）
$ python3 tools/failmatrix.py --root .
failmatrix: 发现 0 处违规（0）；告警 1 处（W003 1 —— **既有**，来自 src/Linalg/Sparse/Csr.cpp）；登记 11 处
```

> **注**：`ghostapi` 的「真实实现 199 → 207」= 本项新增 8 个 `Analysis.h` 入口；
> `XfSolver_AskCtx` 已由公共头声明 ⇒ 不构成 G901「实现外泄」⇒ **判红 0 处**。
> `failmatrix` 的 W003 粒度是**头**不是**入口**（工具自述）⇒ 本项「`AddStep` 可能返 `XF_OOM` 而该行未列」
> 这条**逐入口**落差工具抓不到 ⇒ 由 §7 的 G-3 人工登记。

---

## 6. 单测与变异对照

### 6.1 单测实测

```
$ /tmp/xf_l8ana/test_analysis
=== XF 单元测试 · L8 Analysis 族真实化（D-10 裁定 175）===
[Unit/Solver/Analysis] asserts=178 failed=0
（退出码 0）
```

**12 个用例**（`tests/Unit/Solver/TestAnalysis.cpp`，符号名为主）：
`CaseCreateDestroy`（生命周期/销毁幂等）、`CaseCreateNegative`（创建负路径）、
`CaseCtxUnique`（★ 同一分析同 ctx / 不同分析不同 ctx）、`CaseCtxNegative`（借用负路径）、
`CaseCtxAfterDestroy`（★ 销毁后借用失败且不写出参）、`CaseAddAskStep`（加步/查步/规格往返）、
`CaseStepNegative`（加步负路径 + 步时间连续性）、`CaseRunStep`（★ 判定落进**该分析自己的 ctx** + 不串台）、
`CaseRunStepNegative`、`CaseRamp`（ramp 闭集 + 失败不写出参）、`CaseRestart`、`CaseDeterminism`。

**ASan + UBSan**（`-fsanitize=address,undefined`，全部对象重编）：`asserts=178 failed=0`，**零 sanitizer 报告**。

**确定性**：同一二进制两次运行 ⇒ stdout **逐字节相同**（两次 `md5sum` 均为 `06e68c919b799ece1be9b41be4cf2b35`）。

### 6.2 变异对照（反向自证：改坏实现 ⇒ 单测必须变红）

变异在**临时副本** `/tmp/xf_l8ana/mut/` 上进行（仓库文件零改动），驱动脚本
`C:\Users\徐成\AppData\Local\Temp\xf_l8ana_mut.py`（系统临时目录）。

| 变异 | 手法 | 改前 | 改后 | 变红的断言 |
|---|---|---|---|---|
| **M1** | `XfSolver_AskCtx` 每次借用**发一份新上下文**（⇒ 两次借用不同 ctx） | 0 报 | **1 报** | `c1 == c2` |
| **M2** | `XfAnalysis_Destroy` **不清槽、不释放**（⇒ 销毁不失效） | 0 报 | **6 报** | 销毁后借用失败、出参保持原值、步规格视图失效、查步失败、步重启失败 |
| **M3** | `XfAnalysis_RunStep` 把不收敛**降级成状态码** `XF_NOT_IMPLEMENTED` | 0 报 | **3 报** | 三处 `RunStep(...) == XF_OK` |

实测输出（节选）：

```
[BASE 改前] exit=0  FAIL lines=0  [Unit/Solver/Analysis] asserts=178 failed=0
[M1 两次AskCtx返回不同ctx] exit=1  FAIL lines=1  [Unit/Solver/Analysis] asserts=178 failed=1
      FAIL .../TestAnalysis.cpp:167  c1 == c2
[M2 Destroy不失效] exit=1  FAIL lines=6  [Unit/Solver/Analysis] asserts=178 failed=6
[M3 不收敛降级成状态码] exit=1  FAIL lines=3  [Unit/Solver/Analysis] asserts=178 failed=3
```

⇒ **「改前 0 报 / 改后 1、6、3 报」**：三处变异全部变红 ⇒ 本套件的判据**有牙齿**。

---

## 7. 契约缺口报告（**只报告，不改公共面**）

| 编号 | 缺口 | 证据 | 影响的公共面 | 实现如何应对 | 建议（裁定权归负责人） |
|---|---|---|---|---|---|
| **G-1**（硬） | **出参是双指针，与 `typedef XfHandle XfAnalysis` 冲突** ⇒ 惯用写法 `XfAnalysis ana; XfAnalysis_Create(&spec, &ana);` **编译不过** | `include/XF/Core/Entity.h` 的 `typedef XfHandle XfAnalysis`（⇒ `XfAnalysis` 即 `uint64_t`）× `include/XF/Solver/Analysis.h` 的 `XfAnalysis_Create(..., XfAnalysis** ana)` / `XfAnalysis_AddStep(..., XfStep** step)` / `XfAnalysis_AskStep(..., XfStep** step)`；全仓其余层（`XfMesh_Create` / `XfField_Create` / `XfMat_CreatePattern`）一律是**单指针** `XfXxx*` | `include/XF/Solver/Analysis.h`（3 个出参签名） | 只能写 `**ana` / `**step`（唯一类型正确的形态）；调用方须写 `XfAnalysis* out = &ana; XfAnalysis_Create(&spec, &out);` | 把三处 `**` 改成 `*`（**一行三处**的公共头改动）⇒ 本实现**只需改 3 行**（`Analysis.cpp` 里三处 `**ana`/`**step` 各减一级）。⚠ **本项无权改公共头**，故登记待裁 |
| **G-2** | `XF_RAMP_USER` **无法求值**：冻结的 `XfStepSpec` **不携带任何回调字段**（只有 `rampTable`/`tablePairs`）；`XF_RAMP_EXP` 的散文提到「按 α 归一」但结构体**没有 α 字段** | `Analysis.h` 的 `XfStepSpec` 字段表 + `XfRampKind` 的 `XF_RAMP_USER`/`XF_RAMP_EXP` 说明 | `include/XF/Solver/Analysis.h` | `XF_RAMP_USER` ⇒ `XF_NOT_IMPLEMENTED`（MILD，失败不写出参）；`XF_RAMP_EXP` ⇒ 取固定 `α = 1.0` 并按 `λ(1)=1` 归一（实现内 `kExpAlpha`，已注释） | 二选一：① 给 `XfStepSpec` 补回调指针与 `alpha` 字段（**破坏冻结结构体** ⇒ 需 ABI 重基线）；② 把 `XF_RAMP_USER`/`XF_RAMP_EXP` 的散文改写成「按固定 α」并把 `USER` 标为**预留**（**推荐**：不动 ABI） |
| **G-3** | `XfAnalysis_AddStep` 的失败矩阵**未列 `XF_OOM`**，但实现必须为「步记录 + 步槽位数组 + ramp 表深拷贝」分配内存 ⇒ OOM 真实可达 | `Analysis.h` 失败矩阵块中 `XfAnalysis_AddStep` 行（`XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW`）× 实现 `AddStep` 的三处 `XfArena_Calloc` | `include/XF/Solver/Analysis.h` | OOM 时返回 `XF_OOM` 且不写出参（**不降级成成功**） | 矩阵补 `XF_OOM`（`Create` 行已有 ⇒ 口径一致）。⚠ `tools/failmatrix.py` 的 W003 粒度是**头**不是**入口** ⇒ 这条**工具抓不到**，须人工登记 |
| **G-4** | `LayerCtx.h` 的 `XfSolver_AskCtx` 失败矩阵列了 `XF_OOM`（「惰性创建失败」）——分析对象自有 ctx 后**惰性创建不再存在** ⇒ 该码**不可达** | `include/XF/Solver/LayerCtx.h` 的失败矩阵块 + 实现的 `XfSolver_AskCtx`（零分配） | `include/XF/Solver/LayerCtx.h` | 迁移后 `XF_OOM` 对该入口不可达（族私有状态表将来若惰性创建仍可能 OOM） | 迁移项被明确要求报告此事（其验收 ④）：建议**保留**该码并注明「留给将来的族状态表惰性创建」，或在矩阵里标注「当前不可达」 |
| **G-5** | `XfAnalysis_AskStep` 的 **`@return` 与 `@note` 互斥**：`@return` 说「序号越界返回 `XF_BAD_PARAM`」，`@note` 说「步序号不连续返回 `XF_MESH_NOT_FOUND`」；而步序号**恒连续**（构造保证）⇒ `XF_MESH_NOT_FOUND` 那条场景**不可达**，但矩阵行里仍列着它 | `include/XF/Solver/Analysis.h` 的 `XfAnalysis_AskStep` 文档 + 失败矩阵行 | `include/XF/Solver/Analysis.h` | 按 `@return` 返 `XF_BAD_PARAM`（越界/负号都拒），**不写出参** | 二选一：① 把 `@note` 的 `XF_MESH_NOT_FOUND` 句删掉（**推荐**：该场景不可达）；② 把 `@return` 改成 `XF_MESH_NOT_FOUND`（与 `@note` 一致）。**当前实现按 ① 的读法**（`@return` 是调用方的操作依据） |
| **G-6** | `Analysis.h` 的失败矩阵**四个入口全未列 `XF_STALE_HANDLE`**，而 `Core/Handle.h` 明写「世代号比对检出 ⇒ 返回 `XF_STALE_HANDLE`」 | `include/XF/Core/Handle.h` 的 `XF_HANDLE_VALID` 文档 × `Analysis.h` 的失败矩阵块 | `include/XF/Solver/Analysis.h`（+ `LayerCtx.h` 同款） | 悬空/已销毁句柄一律返 `XF_BAD_PARAM`（**留在冻结矩阵内**），不返矩阵外的 `XF_STALE_HANDLE` | 二选一：① 矩阵补 `XF_STALE_HANDLE` 并让实现改返该码（**更精确**，但会让调用方的 `switch` 多一个分支）；② 保留 `XF_BAD_PARAM` 并在头注里说明「本层的句柄失效一律并入 `XF_BAD_PARAM`」。**本项按 ② 实现**（矩阵优先） |

> **附带登记（非缺口，是本项的实现取舍）**：
> ① `Analysis.h` 的 `XfAnalysis_AddStep` 文档提到「选项组合非法（如已启用弧长又指定位移控制）返回 `XF_BAD_PARAM`」——
> 冻结的 `XfStepSpec` **没有任何选项字段**（无弧长/位移控制标志）⇒ 该条**不可达**，本实现无对应校验；
> ② `XfAnalysisSpec.mesh` 只做**形态**登记（不校验网格活性：网格层没有「句柄是否活着」的查询入口在本层可见）；
> ③ `XfAnalysis_Destroy` 的文档说「分析内部持有网格引用」——本实现存的是**句柄值拷贝**（`Core` 无引用计数机制），
> 「先于网格销毁」这条顺序要求由**调用方**保证。

---

## 8. 未做与下一步（**本项的边界**）

**本项不含求解算法**（任务书明确）：九族（Fatigue / Fluid / Coupled / Explicit / Heat / Transient /
Spectral / Nonlinear / Optimization）的实现是另一批。本项给出的是**可插拔的接入点**：
`XfAnalysis_RunStep` 的增量循环内**唯一一处**标记调用（注释标出「求解后端接入点」）——
族入口落地时在此调用，族入口把判定写进**同一 ctx** 的故障槽（`Solver/Fault.h`），
`XfStepResult` 的写入点与「不收敛 ⇒ `XF_OK` + 判定」的口径**不必再改**。

**建议的下一批（顺序由负责人定）**：

1. **迁移项 `L8-CTX-BINDING-MIGRATE`**（已 `blockedBy` 本项）：按 §5.2 删过渡表与同名定义；
   **必须**同时改写 `tests/Unit/Solver/TestLayerCtx.cpp`（§5.3）。
2. **负责人接线**：`src/CMakeLists.txt` 加 `Solver/Analysis/Analysis.cpp` ⇒ 重跑
   `python3 tools/gen_stub.py --root .` ⇒ `src/Solver/Analysis/Stub.cpp` 的 8 个桩自动摘除
   （生成器只认**构建内**的真实实现 ⇒ 接线顺序必须是「先加 CMake、后跑生成器」）。
3. **G-1 裁定**（公共头三处 `**` → `*`）：裁定后本实现改 3 行（`Analysis.cpp` 三处出参解引用）。
4. **3′（L8 写 fault + 强制 verdict 出参）** 与 **4（撤那 6 处承诺）**：按裁定 164⑥ 的顺序，**不得颠倒**。
5. `tests/CMakeLists.txt` 注册本套件（`Unit/Solver/Analysis`）——归负责人。

---

## 9. 自证清单（本报告的每个数字都可复跑）

| 结论 | 复跑方式 | 实测 |
|---|---|---|
| 实现零告警编译 | `g++ -std=c++20 -Wall -Wextra -Werror -Iinclude -Isrc -c src/Solver/Analysis/Analysis.cpp -o /tmp/xf_l8ana/an.o` | 通过 |
| 单测全绿 | 链接并运行 `/tmp/xf_l8ana/test_analysis` | `asserts=178 failed=0`，退出码 0 |
| 确定性 | 两次运行比 `md5sum` | 均为 `06e68c919b799ece1be9b41be4cf2b35` |
| 内存安全 | ASan+UBSan 全量重编 | 零报告 |
| 变异对照 | `python3 xf_l8ana_mut.py /mnt/e/MiniMax/XF /tmp/xf_l8ana/mut` | 改前 0 报 / 改后 1、6、3 报 |
| 迁移后形态可链接且全绿 | `python3 xf_l8ana_postmig.py /mnt/e/MiniMax/XF /tmp/xf_l8ana` | 链接 OK · `asserts=178 failed=0` |
| 门禁 | `lint / plancheck / enccheck / depscan / ghostapi / failmatrix` | 见 §5.4 |
| 行号引用 | 以**符号名为主、行号为辅**；本报告行号取自成稿时的当前文件（他人并发改动会移动行号） | — |
