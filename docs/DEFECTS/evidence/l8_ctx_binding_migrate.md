# L8 层内上下文绑定迁移：删过渡表、绑定改由分析对象持有（`L8-CTX-BINDING-MIGRATE`）

> **快照**：2026-10-20 13:40–15:20 (+08:00)；仓库 `E:\MiniMax\XF`（WSL 路径 `/mnt/e/MiniMax/XF`）；
> 工具链 WSL Ubuntu-26.04 + GCC（**Python 只在 WSL 可用**）。
> **本项归属**：`docs/BACKLOG/queue.json` 的 `L8-CTX-BINDING-MIGRATE` ⇒ `owns` 恰为三个文件：
> `src/Solver/LayerCtx/LayerCtx.cpp`、`tests/Unit/Solver/TestLayerCtx.cpp`、
> `docs/DEFECTS/evidence/l8_ctx_binding_migrate.md`（本文件）。
> **公共面零变化**：`include/XF/Solver/LayerCtx.h`、`include/XF/Solver/Analysis.h`、
> `include/XF/Solver/Fault.h`、`include/XF/Core/Entity.h` **只读**，一个字节未改
> （实测 `abi.py --check`：**快照一致（0.1.0，2541 条）**）。
> `src/Solver/Analysis/Analysis.cpp`（本批另一组员的产物）**只读**，一个字节未改。
> **本项未提交**：按纪律留在工作树（未 `git add` / `commit` / `push` / `stash`）。
>
> **复现命令**（WSL；临时产物落 `build/_l8mig/`，**不进仓库**）：
> ```bash
> cd /mnt/e/MiniMax/XF
> bash build/_l8mig_check.sh      # ① 独立编译 + 链接 + 运行 + 确定性
> bash build/_l8mig_static_count.sh   # ② 模块级可变状态清零计数（改前/改后）
> bash build/_l8mig_build2.sh     # ③ cmake --build build/dev -j + ctest --preset dev
> bash build/_l8mig_gates2.sh     # ④ 全部门禁
> bash build/_l8mig_asan.sh       # ⑤ ASan + UBSan
> python3 build/_l8mig_mut.py    # ⑥ 变异对照（反向自证）
> ```

---

## 0. 结论（各一句）

1. **过渡绑定表已删除**：`src/Solver/LayerCtx/LayerCtx.cpp` 的**固定容量 32** 的「分析句柄 ↔ 层内上下文」绑定表、其**私有自旋锁**、以及与**分析层同名**的 `XfSolver_AskCtx` 定义**全部清除** ⇒ 该文件由 142 行降到 **66 行**，**只剩 `XfSolverCtx_Init`**。
2. **模块级可变状态清零（实测计数 2 → 0）**：`src/Solver/LayerCtx/` 下**文件作用域 static 可变状态 0 处**、**函数内 static 可变状态 0 处**（改前各 0 / 2）⇒ 本仓**唯一的模块级可变状态**已消失。
3. **绑定关系改为由分析对象自身持有**：`XfSolver_AskCtx` 的实现落在 `src/Solver/Analysis/Analysis.cpp`（句柄 → 分析表 → `AnalysisImpl::ctx` 内嵌成员 ⇒ 借出借用视图）⇒ **链接期重复符号消失**，`cmake --build build/dev -j` 实测 **rc=0**，`ctest --preset dev` 实测 **41/41 全绿**。
4. **失效的既有测试已按新归属模型改写**：`tests/Unit/Solver/TestLayerCtx.cpp` 由 257 行改为 **375 行**，断言由 **110 条**改为 **974 条**（`failed=0`）⇒ 逐条改动表见 §4。
5. **判据有牙齿（6 个变异体全部变红）**：改前 0 报 / 改后 1、824、3、2、1、1 报 ⇒ 断言不是恒真（§5.5）。
6. **⚠ 契约缺口 4 条已登记（§6）**：其中 **G-4（`XF_OOM` 对 `XfSolver_AskCtx` 不可达）** 与 **G-7（两份等价的 ctx 初始化实现）** 需要负责人裁定；**本项一律只报告、不改公共面**。

---

## 1. 交付物与文件所有权

| 文件 | 状态 | 行数（改前 → 改后） | 说明 |
|---|---|---|---|
| `src/Solver/LayerCtx/LayerCtx.cpp` | **改写** | 142 → **66** | 删过渡表 + 自旋锁 + 同名 `XfSolver_AskCtx`；只余 `XfSolverCtx_Init` |
| `tests/Unit/Solver/TestLayerCtx.cpp` | **改写** | 257 → **375** | 假句柄模型 → 真分析模型；断言 110 → **974** |
| `docs/DEFECTS/evidence/l8_ctx_binding_migrate.md` | **新建** | — | 本报告 |

**未改动**（逐个确认）：`include/XF/Solver/LayerCtx.h`、`include/XF/Solver/Analysis.h`、
`include/XF/Solver/Fault.h`、`include/XF/Solver/Convergence.h`、`include/XF/Core/Entity.h`、
`include/XF/Core/Status.h`、`src/Solver/Analysis/Analysis.cpp`、`src/Solver/Fault/Fault.cpp`、
`src/CMakeLists.txt`、`tests/CMakeLists.txt`、`tools/**`、`docs/BACKLOG/queue.json`、
`docs/DEFECTS/D-10-dense-rulings.md`。

**⚠ 工作区有并行写者**：本项成稿期间，**负责人**在会话中途完成了接线 —— `src/CMakeLists.txt`
加入 `Solver/Analysis/Analysis.cpp`（并移除 `Solver/Analysis/Stub.cpp`）、
`tests/CMakeLists.txt` 注册 `xf_tests_solver_analysis` ⇒ 本报告 §5 的两轮构建输出
（接线前红 / 接线后绿）**如实并列**，未修改任何 CMake 文件。

---

## 2. 逐处改动清单（`src/Solver/LayerCtx/LayerCtx.cpp`）

> 引用公共头以**符号名为主、行号为辅**（行号随在飞改动漂移）。

### 2.1 **删除**的过渡形态（符号名为主）

| # | 符号 / 位置 | 改前 | 改后 | 理由 |
|---|---|---|---|---|
| D1 | 匿名 namespace 的 `struct Binding` | `{ XfHandle owner; XfSolverCtx ctx; }` —— 「分析句柄 ↔ ctx」的绑定槽 | **删除** | 与「一分析一 ctx」的真实归属模型**重复**（分析对象自己持有 ctx ⇒ 不需要外部映射） |
| D2 | 匿名 namespace 的 `kBindingCap` | `constexpr int32_t kBindingCap = 32` | **删除** | 固定容量上限随表一起消失 ⇒ 表满 ⇒ `XF_OOM` 的**伪失败路径**不再存在 |
| D3 | 匿名 namespace 的 `Bindings()` | 函数内 `static Binding table[kBindingCap]` —— **模块级可变状态 ①** | **删除** | 本仓**唯一**的模块级可变状态 ⇒ 违反「禁模块级可变状态」纪律 |
| D4 | 匿名 namespace 的 `BindLock()` | 函数内 `static std::atomic_flag lock` —— **模块级可变状态 ②** | **删除** | 只为保护 D3 那张表而存在 ⇒ 表没了，锁也没了 |
| D5 | 匿名 namespace 的 `class BindGuard` | 自旋锁 RAII 守卫 | **删除** | 同 D4 |
| D6 | `extern "C"` 的 `XfSolver_AskCtx` | 与分析层**同名**的定义（句柄 → 过渡表 → 槽内 ctx） | **删除**（实现归**分析层**：句柄 → 分析表 → `AnalysisImpl::ctx`） | 两份定义 ⇒ 链接期 `multiple definition of 'XfSolver_AskCtx'`；迁移后绑定归属唯一 |
| D7 | `#include "XF/Core/Handle.h"` | 仅为 `XF_HANDLE_VALID` 而引入 | **删除** | 删掉 D6 后本文件不再判句柄形态 |
| D8 | `#include <atomic>` | 仅为 `std::atomic_flag` 而引入 | **删除** | 同 D4 |

### 2.2 **保留**的实现

| # | 符号 / 位置 | 改前 | 改后 | 理由 |
|---|---|---|---|---|
| K1 | `extern "C"` 的 `XfSolverCtx_Init` | `ctx==NULL ⇒ XF_BAD_PARAM`；写 `structSize`；清 `familyState`；`XfFaultCtx_Init(&ctx->fault)` | **逐字未改** | 公共头 `LayerCtx.h` 声明的入口；零分配；与绑定形态**无关**（初始化的是**调用方给的存储**，不是「某个分析的 ctx」） |

### 2.3 **改写**的文件头（盒式头）

| # | 字段 / 位置 | 改前 | 改后 | 理由 |
|---|---|---|---|---|
| H1 | `职责` | 「实现 LayerCtx.h 的两个入口：层内上下文初始化、按分析的借用入口」 | 「实现 LayerCtx.h 的**初始化入口** `XfSolverCtx_Init`（层内上下文的就地初始化；零分配）」 | 借入口已不在本文件 |
| H2 | `说明` 段 | 描述「过渡形态的绑定表」「表没有回收路径 ⇒ 表满时明确失败」「借用入口的并发：私有自旋锁」 | 描述**迁移后形态**：只剩一个入口；借用入口在分析层；**过渡形态已清除**（三条删除理由）；本文件**纯函数式**、**零模块级可变状态**；首字段约定；与 `Analysis.cpp` 就地初始化的等价性与重复取舍 | 文件头是契约的一部分 ⇒ 过渡形态的描述必须随实现一起改掉，否则下一个读者会按「表」去理解本文件 |
| H3 | `导出` 行 | `XfSolverCtx_Init、XfSolver_AskCtx` | `XfSolverCtx_Init` | 与实际实现一致 |
| H4 | `不变量` 行 | 「故障槽恒在偏移 0；同一分析句柄恒映射到同一上下文；绑定表零分配」 | 「故障槽恒在偏移 0；初始化零分配（只写既有内存）；本文件**不含任何模块级可变状态**」 | 前两条中的「同一句柄映射同一上下文」已不在本文件 |
| H5 | `线程` 行 | 「ctx-confined（同一 ctx 不并发写）；**借用入口内部串行化（私有自旋锁）**」 | 「ctx-confined（只写调用方提供的存储；**无共享状态 ⇒ 无需串行化**）」 | 自旋锁删除 ⇒ 串行化口径随之删除。⚠ 仍用 `ctx-confined` 词 ⇒ 与 `LayerCtx.h` 的 `线程` 行（取义 B）**同词不冲突**（见 §6 的 G-8） |
| H6 | `依赖` 行 | `solver/layerctx（include/XF/Solver/LayerCtx.h）、core/handle` | `solver/layerctx（include/XF/Solver/LayerCtx.h）` | `core/handle` 随 D7 一起去掉 |
| H7 | `变更` 段 | rev1 一行 | 增 rev2：**迁移**（删过渡表 + 自旋锁 + 同名定义；借入口改由分析对象持有 ctx 后在分析层实现） | 变更纪律 |

**行宽实测**（lint L003 同口径，字符数）：改后 `LayerCtx.cpp` 全文最长 **80**（第 1 行）；
盒式字段行号 `文件 4 / 模块 5 / 职责 6 / 版权 8 / 依赖 39 / 导出 40 / 不变量 41 / 线程 43`
⇒ **全部落在 plancheck P004 的前 46 行内** ✔。

---

## 3. 过渡表的**删除证据**

### 3.1 删前 / 删后的**状态清单**对比

| 项 | 改前（HEAD 版，142 行） | 改后（工作树版，66 行） |
|---|---|---|
| 「分析句柄 ↔ ctx」的映射结构 | `struct Binding { XfHandle owner; XfSolverCtx ctx; }` + `Binding table[32]` | **无**（映射由 `AnalysisImpl::ctx` 的**内嵌成员**承担） |
| 映射的持有者 | **模块级**（函数内 `static` 数组） | **分析对象**（`AnalysisImpl::ctx`，随分析存活/销毁） |
| 映射容量 | **固定 32**（表满 ⇒ `XF_OOM`，头注对 `XF_OOM` 的承诺却是「惰性创建失败」） | **无固定容量**（一分析一 ctx ⇒ 数量随分析数线性增长） |
| 映射的回收路径 | **无**（分析销毁尚不可用 ⇒ 槽位只增不回收） | **随分析销毁整体释放**（`XfAnalysis_Destroy` ⇒ Arena 整体释放） |
| 并发保护 | 私有 `std::atomic_flag` 自旋锁 + `BindGuard` | **不需要**（ctx 由对象布局保证唯一 ⇒ 无共享可变状态） |
| 借用入口的定义处 | `src/Solver/LayerCtx/LayerCtx.cpp`（**与分析层同名**） | `src/Solver/Analysis/Analysis.cpp`（**唯一**） |
| 上下文初始化 | 借用时惰性创建（`XfSolverCtx_Init(&slot->ctx)`） | 创建分析时就地初始化（`InitCtxInPlace`，与 `XfSolverCtx_Init` 逐行等价） |
| 本文件实现的入口数 | **2**（`XfSolverCtx_Init` + `XfSolver_AskCtx`） | **1**（`XfSolverCtx_Init`） |

### 3.2 模块级可变状态**清零的实测计数**

判据脚本：`build/_l8mig_count_static.py`（剥注释与字符串 ⇒ 扫 `static` 声明 ⇒ 按「可变 / 不可变」分类 ⇒ 区分**文件作用域**（花括号深度 0）与**函数内**（深度 > 0））。

```
===== 改前（HEAD:src/Solver/LayerCtx/LayerCtx.cpp）=====
  文件作用域 static 声明 : 0（其中可变 0）
  函数内   static 声明 : 2（其中可变 2）
      L24 [可变] static Binding table[kBindingCap]
      L31 [可变] static std::atomic_flag lock
  ⇒ **可变 static 合计 2**
TOTAL_MUTABLE_STATIC=2

===== 改后（工作树 src/Solver/LayerCtx/LayerCtx.cpp）=====
  文件作用域 static 声明 : 0（其中可变 0）
  函数内   static 声明 : 0（其中可变 0）
  ⇒ **可变 static 合计 0**
TOTAL_MUTABLE_STATIC=0
```

**交叉核对**（`grep 'static' src/Solver/LayerCtx/LayerCtx.cpp`）：改后全文的 `static` 只剩 **3 处**，
其中 **1 处是 `static_cast`（C++ 转换关键字，不是静态变量）**、**2 处是注释里对已删形态的记述** ⇒
**可变的 static 存储 = 0**；`grep 'atomic'` 改后只剩 1 处（注释）⇒ **自旋锁 = 0**。
目录内容：`src/Solver/LayerCtx/` 下**只有** `LayerCtx.cpp` 一个文件（无 `Stub.cpp`）。

---

## 4. `TestLayerCtx.cpp` 的**逐条**断言改动表

### 4.1 旧断言**为什么必然失效**（根因）

旧套件建模的是「**任何形态合法的句柄都能借到 ctx**」—— 这是**过渡绑定表**的语义。
分析对象持有 ctx 之后：句柄 → 分析表 → 分析对象 ⇒ **不存在于分析表里的句柄借不到 ctx**
（被拒 ⇒ `XF_BAD_PARAM`）⇒ 旧套件里所有用 `MakeAnalysis(slot)` 造的**假句柄**全部失效
（另一组员已实测：先红、随后在解引用空 ctx 处**段错误**）。

### 4.2 逐条改动表（**原断言 → 新断言 → 理由**）

| # | 原用例 / 原断言 | 新用例 / 新断言 | 为什么旧断言在迁移后必然失效 / 理由 |
|---|---|---|---|
| 1 | `CaseLayout`：5 条 `static_assert` + 5 条运行时断言（`offsetof(fault)==0`、`structSize` 紧随、`familyState` 在其后、`sizeof`、`alignof`、运行时 `&ctx.fault == &ctx`） | **逐字保留**（5 条运行时断言） | 纯**类型布局**断言，与「谁持有 ctx」无关 ⇒ 迁移不触及 |
| 2 | `CaseInit`：8 条断言（`Init(NULL)==XF_BAD_PARAM`；`structSize`；`fault.structSize`；`hasVerdict/hasFault==0`；`outcome==XF_STEP_CONTINUE`；`familyState==nullptr`） | **逐字保留**（8 条） | `XfSolverCtx_Init` 的契约（初始化**调用方给的存储**）与绑定形态无关 ⇒ 迁移不触及。**这是本文件改后唯一仍由 `LayerCtx.cpp` 实现的入口的契约测试** |
| 3 | `CaseAskNegative`：`AskCtx(nullptr,&ctx)==XF_BAD_PARAM` + 哨兵保持 | **保留**（2 条） | 前置参数检查与绑定形态无关 |
| 4 | `CaseAskNegative`：`AskCtx(&ana,nullptr)==XF_BAD_PARAM`（`ana` 是**假句柄**） | 改用**真分析**句柄，断言**保留**（1 条） | 假句柄在新模型下**本就借不到 ctx** ⇒ 用它测「出参为 NULL」这条负路径已无判别力（失败原因会与「句柄不存在」混淆）⇒ 必须换成真分析才测的是「出参为 NULL」这一条 |
| 5 | `CaseAskNegative`：空句柄 `XF_HANDLE_NULL` ⇒ `XF_BAD_PARAM` + 哨兵保持 | **保留**（2 条） | 空句柄的形态非法判定与绑定形态无关 |
| 6 | `CaseAskNegative`：（无） | **新增**：真分析用完 `XfAnalysis_Destroy` 收尾 | 引入真分析对象 ⇒ 必须释放，否则后续用例的资源纪律失守 |
| 7 | `CaseAskUnique`：`AskCtx(&ana,&first)==XF_OK` + `first!=nullptr`（**假句柄**） | 改用**真分析**（`XfAnalysis_Create` 造），断言**保留**（2 条） | 假句柄必然被拒 ⇒ 旧断言**必然失效** |
| 8 | `CaseAskUnique`：`first == second`（同一分析 ⇒ 同一 ctx） | **保留**（1 条） | ★ 迁移后**依然必须成立**的核心契约（`LayerCtx.h` 不变量「同一分析两次借用返回同一 ctx」）⇒ 保留原判据，只换句柄来源 |
| 9 | `CaseAskUnique`：`third != first`（不同分析 ⇒ 不同 ctx） | **保留**（1 条） | ★ 同上（「一分析一 ctx」） |
| 10 | `CaseAskUnique`：`first->structSize` / `first->fault.structSize` | **保留**，但加**空指针守卫**（`if (first != nullptr) { … }`） | 旧版在断言失败后会**解引用空 ctx ⇒ 段错误**（判据失声）⇒ 守卫后失败表现为**一条断言失败**而非崩溃（实测见 §5.5 的 M2/M2b） |
| 11 | `CaseAskUnique`：（无） | **新增**：`a1 != a2`（两个真分析的句柄必不同） | 前提自检：后面的「不同 ctx」结论依赖两个分析确实是两个对象 |
| 12 | `CaseFaultInterop`：写/读往返 6 条（`hasVerdict/hasFault/outcome`、`v.fault!=nullptr`、`fault->code`、`fault->iterNums`、`fault->dominantDof[0].elemId`） | **保留**（6 条） | 故障槽接缝与绑定形态无关 ⇒ 保留原判据，只换句柄来源 |
| 13 | `CaseFaultInterop`：`v.fault == &ctx->fault.fault`（写进去的就是槽内那份对象，不是副本） | **保留**（1 条，加守卫） | 同 10 |
| 14 | `CaseFaultInterop`：`ctx->fault.hasFault` / `ctx->fault.fault.code` | **保留**（2 条，加守卫） | 同 10 |
| 15 | `CaseFaultInterop`：（无） | **新增**：`again == ctx` 且 `again->fault.hasFault == 1`、`again->fault.fault.code` | ★ **借出的是借用视图而非副本**：判定必须留在**分析自持的** ctx 里 ⇒ 再次借用仍是同一份。这是迁移后**新增**的可观测契约（过渡表模型下无法表达） |
| 16 | `CaseFaultInterop`：（无） | **新增**：`otherCtx != ctx` | 「不串台」的前提是两个 ctx 确实不同 |
| 17 | `CaseFaultInterop`：不串台 3 条（另一分析 `AskVerdict` ⇒ `XF_NOT_IMPLEMENTED`；`ov.hasVerdict==0`；`otherCtx->fault.hasVerdict/hasFault==0`） | **保留**（4 条，加守卫） | 句柄来源换成真分析；判据本身不变 |
| 18 | `CaseFamilyNotEnabled`：`familyState==nullptr`、`structSize`、`fault.structSize`、`AskVerdict==XF_NOT_IMPLEMENTED`（6 条） | **保留**（6 条，加守卫） | 「尚未启用族 ⇒ 空壳上下文」是**公共契约**（`LayerCtx.h` 的 `@note`），与绑定形态无关 |
| 19 | `CaseFamilyNotEnabled`：（无） | **新增**：`hasVerdict==0`、`hasFault==0`（借来的新 ctx 必然是干净的） | 借用入口不得把上一次分析用过的判定带进来（**不串台**的前置条件） |
| 20 | `CaseOomWhenTableFull`：循环造 **4096** 个假句柄逐一借用 ⇒ 第 33 个起 `XF_OOM` ⇒ 断言 `XF_OOM` 是 `XF_SEV_FATAL`（**26 条**） | **整体删除** | ★ 该用例**测的正是过渡表**：表容量 32 ⇒ 表满 ⇒ `XF_OOM`。迁移后**表不存在 ⇒ 这条路径整体消失** ⇒ 旧用例在新模型下**永远等不到 `XF_OOM`** ⇒ 必然失败（`oomSeen` 恒为 0） |
| 21 | （同上） | **新增 `CaseBorrowAfterDestroy`**：借用 ⇒ `XfAnalysis_Destroy` ⇒ 再借 ⇒ `XF_BAD_PARAM` **且哨兵保持**（5 条） | ★ 替代 20 的**「失败要有牙齿」**：头注不变量「**借用视图随分析销毁失效**」在迁移后**才真正成立**（过渡表无回收路径 ⇒ 销毁后借用仍成功 ⇒ 旧模型**做不到**这条契约）⇒ 这才是新模型下**等价强度**的负路径 |
| 22 | （同上） | **新增 `CaseBorrowManyAnalyses`**：造 **40** 个真分析（**> 过渡表容量 32**）逐一借用 ⇒ 全部 `XF_OK`（零分配 ⇒ 不可能 `XF_OOM`）、ctx **两两不同**（780 条两两比较）、`XF_OOM` 的 `XF_SEV_FATAL` 严重级承诺（1 条） | ★ 替代 20 的**「容量上限消失」**：旧模型下第 33 个借用必返 `XF_OOM` ⇒ 用 40 个分析把「**无固定容量上限**」钉死（**这是迁移的可观测后果**）；同时在规模上验证「一分析一 ctx」；`XF_OOM` 的严重级是**头注对调用方的承诺**（矩阵仍列该码）⇒ 承诺本身要钉住 |
| 23 | （无） | **新增**：所有借来的 ctx 都加了**空指针守卫** | 旧套件的「先红后段错误」症状（另一组员已实测）⇒ 改写后必须**只红不崩**，否则变异对照看不到红（实测：加守卫前 M2/M2b 变 `exit=-11`（SIGSEGV），加守卫后变 `exit=1` + 断言失败） |

### 4.3 断言数对照

| | 改前 | 改后 |
|---|---|---|
| 运行时断言总数 | **110**（**实测**：把 `HEAD` 版 `LayerCtx.cpp` + `HEAD` 版 `TestLayerCtx.cpp` 编成临时副本单独跑 ⇒ `asserts=110 failed=0`；见 `build/_l8mig_old_count.sh`） | **974**（实测：`asserts=974 failed=0`） |
| 用例数 | 7 | **8** |
| 其中「两两不同」比较贡献 | 0 | 780（`CaseBorrowManyAnalyses` 的 40×39/2） |

> **注**：改前的 110 条在**过渡表模型下自洽且全绿** ⇒ 说明本项改的**不是实现，是模型**：
> 旧套件没有错，错的是它建模的「任何形态合法的句柄都能借到 ctx」这条**过渡语义**。

**改后逐用例断言数**（实测总和 = 974）：`CaseLayout` 5 · `CaseInit` 8 · `CaseAskNegative` 6 ·
`CaseAskUnique` 12 · `CaseFaultInterop` 27 · `CaseFamilyNotEnabled` 10 ·
`CaseBorrowAfterDestroy` 5 · `CaseBorrowManyAnalyses` 901。

**仍然验证 ctx 的公共契约**（任务书第 7 项要求）——
① `XfSolver_AskCtx` 的**借用语义**（同一分析 ⇒ 同一 ctx、不同分析 ⇒ 不同 ctx、借的是**借用视图**而非副本）；
② **失败不写出参**（哨兵 `0x1234` 逐位保持，覆盖「分析为 NULL」「出参为 NULL」「句柄形态非法」「分析已销毁」四条负路径）；
③ **ctx 内 `fault` 槽的可写性**（经 `XfSolver_ReportVerdict` 写入 ⇒ 经 `XfSolver_AskVerdict` 读回 ⇒
写进去的**就是** `&ctx->fault.fault` 那一份，且**别的分析看不到**）；
④ `LayerCtx.h` 的布局不变量（`fault` 在偏移 0）与 `XfSolverCtx_Init` 的契约。⇒ **不是只测新实现细节**。

---

## 5. 实测输出（**真实输出原样**）

### 5.1 独立编译（任务书旗串）

```
===== ① 独立编译 LayerCtx.cpp（任务书旗串）=====
rc=0 (LayerCtx.o)
===== ② 独立编译（测试层 + 严格旗串 -Werror）=====
rc=0 (TestLayerCtx.o)
===== ③ 链接（LayerCtx + Analysis + Fault + Core）=====
rc=0 (链接)
```

旗串：`g++ -std=c++20 -Wall -Wextra -Werror -Iinclude -Isrc -c src/Solver/LayerCtx/LayerCtx.cpp`
（测试层另加 `-Itests -Itests/Framework`）⇒ **零告警通过**。

### 5.2 单测运行（独立链接，不依赖 CMake 接线）

```
===== ④ 运行 =====
=== XF 单元测试 · L8 层内上下文公共面（D-10 裁定 172）===
[Unit/Solver/LayerCtx] asserts=974 failed=0
exit=0
```

### 5.3 确定性（两次运行逐字节比较）

```
===== ⑤ 确定性：两次运行比 md5 =====
c0f8f951f7a80be6566781c08c4bf313  build/_l8mig/run1.txt
c0f8f951f7a80be6566781c08c4bf313  build/_l8mig/run2.txt
DETERMINISM: 逐字节相同
```

### 5.4 全量构建与 ctest（**两轮**：接线前 / 接线后）

**第 1 轮（负责人尚未把 `Solver/Analysis/Analysis.cpp` 接进 `src/CMakeLists.txt`）—— 预期失败，**如实贴出****：

```
[1/2] Linking CXX executable tests/xf_tests_solver_layerctx
FAILED: [code=1] tests/xf_tests_solver_layerctx
/usr/bin/x86_64-linux-gnu-ld.bfd: tests/CMakeFiles/xf_tests_solver_layerctx.dir/Unit/Solver/TestLayerCtx.cpp.o: in function `(anonymous namespace)::CaseAskNegative()':
TestLayerCtx.cpp:(.text+0x651): undefined reference to `XfSolver_AskCtx'
...
collect2: error: ld returned 1 exit status
build_rc=1
```

⇒ **链接期重复符号已消失**（改前是 `multiple definition of 'XfSolver_AskCtx'`），
现在的失败是**缺实现** ⇒ 正是任务书预告的「尚未接线」形态。

**第 2 轮（负责人完成接线后）—— 全绿**：

```
[3/15] Building CXX object src/CMakeFiles/xf_solver.dir/Solver/Analysis/Analysis.cpp.o
[11/15] Linking CXX executable tests/xf_tests_solver_layerctx
[12/15] Linking CXX executable tests/xf_tests_solver_analysis
build_rc=0

===== ctest --preset dev =====
26/41 Test #26: unit_solver_layerctx .............   Passed    0.01 sec
27/41 Test #27: unit_solver_analysis .............   Passed    0.01 sec
...
100% tests passed, 0 tests failed out of 41
ctest_rc=0
```

> **注**：第 1 轮的 ctest 里另有 2 项门禁红（`gate_plancheck` 命中 `include/XF/Solver/Analysis.h:136`、
> `gate_enccheck` 命中 `docs/DEFECTS/evidence/abi_voidptr_impact.md:479` 的 U+FFFD）——
> **两者都是他人在飞文件的瞬时状态**（我未读、未改那两个文件），复跑即绿（见 §5.6 的最终门禁输出）。

### 5.5 变异对照（反向自证：改坏实现 ⇒ 单测必须变红）

变异全部在 **`build/_l8mig/mut/` 的临时副本**上做（**仓库文件零改动**），
每个变异体单独重编 + 链接 + 运行：

```
[BASE 改前] exit=0  FAIL 行数=0
      [Unit/Solver/LayerCtx] asserts=974 failed=0

[M1 借用失败时写出参（Analysis.cpp）] exit=1  FAIL 行数=1  变红 ✔
      FAIL .../TestLayerCtx.cpp:169  ctx == SentinelCtx()

[M2 句柄解析忽略槽位 ⇒ 全体分析共用一个 ctx（Analysis.cpp）] exit=1  FAIL 行数=824  变红 ✔
      FAIL .../TestLayerCtx.cpp:203  XfSolver_AskCtx(&a2, &third) == XF_OK
      FAIL .../TestLayerCtx.cpp:204  third != nullptr

[M2b 全部分析抢占同一槽位 ⇒ 一分析一 ctx 失效（Analysis.cpp）] exit=1  FAIL 行数=3  变红 ✔
      FAIL .../TestLayerCtx.cpp:197  XfSolver_AskCtx(&a1, &first) == XF_OK

[M3 销毁分析不清槽 ⇒ 销毁后借用仍成功（Analysis.cpp）] exit=1  FAIL 行数=2  变红 ✔
      FAIL .../TestLayerCtx.cpp:325  XfSolver_AskCtx(&ana, &after) == XF_BAD_PARAM
      FAIL .../TestLayerCtx.cpp:326  after == SentinelCtx()

[M4 初始化不初始化故障槽（LayerCtx.cpp）] exit=1  FAIL 行数=1  变红 ✔
      FAIL .../TestLayerCtx.cpp:157  ctx.fault.structSize == sizeof(XfFaultCtx)

[M5 初始化写错 structSize（LayerCtx.cpp）] exit=1  FAIL 行数=1  变红 ✔
      FAIL .../TestLayerCtx.cpp:156  ctx.structSize == sizeof(XfSolverCtx)

ALL_MUTANTS_RED=YES
```

⇒ **对照数字：改前 0 报 / 改后 1、824、3、2、1、1 报**；**全部是 `exit=1` + 断言失败，无一崩溃**
（加空指针守卫前，M2/M2b 曾表现为 `exit=-11`（SIGSEGV）⇒ 见 §4.2 第 23 条）。

### 5.6 门禁（**最终一轮**，全部落 `build/_l8mig/gates.log`）

```
lint: 扫描 185 文件，发现 0 处
plancheck: 扫描 170 文件，发现 0 处
abi: 快照一致（版本 0.1.0，2541 条）
enccheck: 扫描 288 个文本文件，发现 0 处（替换字符 0 · 非 UTF-8 0）
depscan: 扫描 133 文件，发现 0 处违规（软阈告警 1 处）
failmatrix: 扫描 63 个公共头（42 个含失败矩阵块 / 21 个无块，本门禁不覆盖）/ 状态码登记表 60 码 / 实现文件 17 个
failmatrix: 发现 0 处违规（0）；告警 1 处（W003 1）；登记 11 处（别名 0 项、预留 11 项）
ghostapi --check: 公共头声明 439 个 / src/ 文件 70 个 / 真实实现 207 个 / 生成桩 260 个
ghostapi --check: 判红 0 处；已登记待裁定 0 处
gen_stub --check: 公共头 62 个 / 入口 429 个；真实实现 203 个 / 桩 260 个
gen_stub --check: 桩同步问题 0 处；公共头契约缺口 0 处（默认只告警）
```

**逐项解读**：

| 门禁 | 结果 | 与本项的关系 |
|---|---|---|
| `lint` | **0 处** | 本项两个文件零命中（含 L013 文件作用域静态可变状态、L003 行宽、L004 裸分配、L005 异常/RTTI） |
| `plancheck` | **0 处** | 盒式 8 项齐全（P004）、注释块内无声明（P001）、导出清单一致（P005/P006，只查 `.h`） |
| `abi --check` | **快照一致（2541 条）** | ★ **公共面零变化**的机器证据（`include/**` 一字未改） |
| `enccheck` | **0 处** | 本项两个文件与本报告均无 U+FFFD、全 UTF-8 |
| `depscan` | 0 违规 / **软阈告警 1** | 告警是 `include/XF/Solver` 头数 13 > 软阈 12 —— **既有**（裁定 175 已登记，与本项无关） |
| `failmatrix` | 0 违规 / **告警 1（W003）** / 登记 11 | W003 来自 `src/Linalg/Sparse/Csr.cpp` —— **既有**；11 条登记是 `Core/Status.h` 的预留码 —— **既有** |
| `ghostapi --check` | **判红 0** | `XfSolver_AskCtx` 已由公共头声明 ⇒ 不构成「实现外泄」 |
| `gen_stub --check` | **桩同步问题 0** | ★ 关键：`XfSolver_AskCtx` 的实现虽在 `src/Solver/Analysis/Analysis.cpp`（与声明它的头不同目录），但生成器按**构建清单**（`src/CMakeLists.txt`）判定「真实实现」⇒ 负责人把 `Solver/Analysis/Analysis.cpp` 接进构建后，生成器**不再**为它生成桩 ⇒ **不会**在 `src/Solver/LayerCtx/Stub.cpp` 造出重复符号 |

### 5.7 ASan + UBSan（全量重编）

```
compile_rc=0
=== XF 单元测试 · L8 层内上下文公共面（D-10 裁定 172）===
[Unit/Solver/LayerCtx] asserts=974 failed=0
run_exit=0
```

（`-fsanitize=address,undefined -fno-omit-frame-pointer`，`ASAN_OPTIONS=detect_leaks=1`
⇒ **零 sanitizer 报告、零泄漏**。）

---

## 6. 契约缺口与待裁项（**只报告，不改公共面 / 不改他组文件**）

| 编号 | 缺口 | 证据 | 影响的公共面 | 本项如何应对 | 建议（裁定权归负责人） |
|---|---|---|---|---|---|
| **G-4**（承接 `l8_analysis_impl.md` 的登记） | `LayerCtx.h` 的 `XfSolver_AskCtx` 失败矩阵列了 `XF_OOM`（「惰性创建失败」）—— ctx 改为**内嵌成员**后**惰性创建不再存在** ⇒ 该码**不可达** | `include/XF/Solver/LayerCtx.h` 的失败矩阵块 + 分析层的 `XfSolver_AskCtx`（零分配） | `include/XF/Solver/LayerCtx.h` | 迁移后 `XF_OOM` 对该入口**不可达**（实测：40 个分析逐一借用全部 `XF_OK`）⇒ 单测改用「无固定容量上限」钉住这一事实 | ① **保留**该码并注明「留给将来的族私有状态表惰性创建」（**推荐**：不动 ABI）；② 在矩阵里标注「当前不可达」 |
| **G-7**（新登记） | **两份等价的 ctx 初始化实现**：`LayerCtx.cpp` 的 `XfSolverCtx_Init` 与 `Analysis.cpp` 的 `InitCtxInPlace`（后者是三行就地初始化） | `src/Solver/Analysis/Analysis.cpp` 的 `InitCtxInPlace`（文件头自述「与 `XfSolverCtx_Init` 逐行等价」）+ `src/Solver/LayerCtx/LayerCtx.cpp` | —（**公共面零影响**） | 本项**不改分析层（只读）**；两份实现**当前等价**（同经 `XfFaultCtx_Init` 初始化首字段的故障槽）⇒ 故障通道语义仍只有一处实现 | ⚠ 分析层文件头给出的理由（「不调用它会把 `LayerCtx.o` 拉进每个目标的链接 ⇒ 重复符号扩散」）**在迁移后已不成立** ⇒ 建议把分析层改回调用公共入口 `XfSolverCtx_Init`（**改 1 行 + 删 1 个 helper**），消除重复口径的漂移风险 |
| **G-8**（新登记 · **不冲突**） | `LayerCtx.h` 的 `线程` 行声明 `ctx-confined（取义 B：一分析一 ctx）`；改后 `LayerCtx.cpp` 的 `线程` 行是「只写调用方提供的存储；无共享状态 ⇒ 无需串行化」 | `include/XF/Solver/LayerCtx.h` 的 `线程` 行 + 改后 `LayerCtx.cpp` 的 `线程` 行 | `include/XF/Solver/LayerCtx.h` | **不冲突**：头声明的是「ctx **对象**的使用口径（一分析一 ctx）」，实现侧比它**更弱**（连共享状态都没有）⇒ **不需要停下裁定** | 仅登记：若将来 `XfSolverCtx_Init` 引入任何共享状态，必须回到头声明的 ctx-confined 口径 |
| **G-9**（新登记） | `tests/Unit/Solver/TestLayerCtx.cpp` 现在**依赖分析层实现**（借用入口的入参是分析句柄 ⇒ 必须有真分析对象）⇒ 该套件从「纯公共面自足」变成「跨层依赖」 | 本报告 §2.2 / §4 的全部改动 | `tests/CMakeLists.txt` | 依赖已由负责人接线满足（实测：`xf_tests_solver_layerctx` 链 `xf_solver` ⇒ 含 `Solver/Analysis/Analysis.cpp`） | 仅登记：若将来把分析实现移出 `xf_solver` 目标，本套件会链接失败 ⇒ 接线时须同步 |

> **附带登记（非缺口）**：本项**没有**自造任何公共入口；删除过渡表后**没有任何公共入口失去实现**
> —— `XfSolverCtx_Init` 由 `LayerCtx.cpp` 实现，`XfSolver_AskCtx` 由 `Analysis.cpp` 实现
> ⇒ **任务书第 6 项「无实现可依」的情形不成立**。

---

## 7. 未做与下一步（**本项的边界**）

- **未改公共面**：`include/**` 一个字节未改 ⇒ `abi.py --check` 快照一致（§5.6）。
- **未改接线**：`src/CMakeLists.txt` / `tests/CMakeLists.txt` / `tools/**` **零改动**
  （§5.4 第 2 轮的绿是**负责人**在会话中途完成接线后的结果）。
- **未改分析层**：`src/Solver/Analysis/Analysis.cpp` 只读。
- **未提交**：按纪律留在工作树（`git status` 显示 `M src/Solver/LayerCtx/LayerCtx.cpp`、
  `M tests/Unit/Solver/TestLayerCtx.cpp`、本报告为新增文件）⇒ **由负责人验收后统一提交**。
- **建议的下一批（顺序由负责人定）**：
  1. **G-7 裁定**（分析层改回调用 `XfSolverCtx_Init`）—— 消除两份等价初始化的漂移风险。
  2. **G-4 裁定**（`XF_OOM` 在 `LayerCtx.h` 矩阵里的口径）。
  3. **G-9 知会**（`xf_tests_solver_layerctx` 的接线依赖）。
  4. 裁定 172 的**第 3′ 步**（L8 层把不收敛写进 ctx fault 槽 + 强制 verdict 出参）
     与**第 4 步**（撤 6 处承诺）—— 顺序不得颠倒（裁定 164⑥）。

---

## 8. 自证清单（本报告的每个数字都可复跑）

| 结论 | 复跑方式 | 实测 |
|---|---|---|
| 实现零告警编译 | `g++ -std=c++20 -Wall -Wextra -Werror -Iinclude -Isrc -c src/Solver/LayerCtx/LayerCtx.cpp` | **rc=0，零告警** |
| 单测全绿（独立链接） | `bash build/_l8mig_check.sh` | **asserts=974 failed=0**，exit=0 |
| 全量构建 | `cmake --build build/dev -j`（接线后） | **rc=0** |
| 全量测试 | `ctest --preset dev` | **41/41 通过，0 失败** |
| 确定性 | 两次运行 `md5sum` | 均 `c0f8f951f7a80be6566781c08c4bf313` |
| 内存安全 | ASan+UBSan 全量重编 | **零报告、零泄漏** |
| 模块级可变状态清零 | `bash build/_l8mig_static_count.sh` | **可变 static：2 → 0**（文件作用域 0 → 0，函数内 2 → 0） |
| 公共面零变化 | `python3 tools/abi.py --check --root .` | **快照一致（0.1.0，2541 条）** |
| 门禁 | `bash build/_l8mig_gates2.sh` | lint 0 · plancheck 0 · enccheck 0 · depscan 0 违规 · failmatrix 0 违规 · ghostapi 判红 0 · gen_stub 桩同步 0 |
| 判据有牙齿 | `python3 build/_l8mig_mut.py` | 改前 0 报 / 改后 **1、824、3、2、1、1** 报（6/6 变红，均 `exit=1`） |
| 改前的断言数（基线） | `bash build/_l8mig_old_count.sh` | **asserts=110 failed=0**（HEAD 版实现 + HEAD 版套件，单独编成临时副本） |
| 行号引用 | 以**符号名为主、行号为辅**；本报告行号取自成稿时的当前文件（他人并发改动会移动行号） | — |

---

## 9. readScope 披露（为核实而读了**路权外**哪些文件）

**任务书列明的读范围（8 个）**：`src/Solver/LayerCtx/LayerCtx.cpp` ·
`include/XF/Solver/LayerCtx.h` · `include/XF/Solver/Analysis.h` · `src/Solver/Analysis/Analysis.cpp` ·
`tests/Unit/Solver/TestAnalysis.cpp` · `tests/Unit/Solver/TestLayerCtx.cpp` ·
`docs/DEFECTS/evidence/l8_ctx_impl.md` · `docs/DEFECTS/evidence/l8_analysis_impl.md` ·
`docs/DEFECTS/D-10-dense-rulings.md` 的裁定 172 / 63 段。**以上全部只读，未改一字。**

**路权外、但为核实而**只读**的文件（逐个披露，均未改动）**：

| 文件 | 为什么读 |
|---|---|
| `include/XF/Solver/Fault.h`、`src/Solver/Fault/Fault.cpp` | 判定通道语义（`XfSolver_ReportVerdict` / `XfSolver_AskVerdict` 的失败码与「无判定 ⇒ `XF_NOT_IMPLEMENTED`」）—— 改写断言所必需 |
| `include/XF/Core/Status.h` | `XF_SEV_FATAL` / `XfStatus_Severity` 的口径（`XF_OOM` 严重级承诺） |
| `include/XF/Core/Entity.h`（grep） | `typedef XfHandle XfAnalysis` ⇒ 出参双指针的成因（契约缺口 G-1） |
| `include/XF/Solver/Convergence.h`（grep） | `XF_CONV_F_*` / `XF_ACT_*` / `XF_STEP_*` 枚举名在**在飞改动后**是否仍存在 |
| `src/Core/Service/{Handle,Status,Mem,Diag}.cpp` | 独立链接所需的 Core 依赖（`Analysis.cpp` 用到 `XfArena` / `XfHandle` / `XfStatus_Severity`） |
| `src/Core/Service/Diag.cpp` 等 | 同上（链接闭包） |
| `src/Solver/Analysis/Stub.cpp` | 确认生成桩的内容与归属（**会话中途被负责人删除**） |
| `src/CMakeLists.txt`、`tests/CMakeLists.txt` | 接线现状（判断「链接失败是未接线还是真缺陷」）—— **只读，未改** |
| `tools/lint.py`、`tools/plancheck.py`、`tools/gen_stub.py` | 门禁判据（L013 静态可变状态的**确切**口径、P004 盒式字段、P005/P006 导出清单、`built_sources` 只认**构建内**实现 ⇒ 决定「生成器会不会为 `XfSolver_AskCtx` 造重复桩」）—— **只读，未改** |
| `tools/{abi,enccheck,depscan,failmatrix,ghostapi}.py` | 仅看调用方式与输出口径 —— **只读，未改** |
| `tests/Framework/Assert.h` | 断言宏的语义（失败**不中断**套件 ⇒ 才有「先红后崩」的问题） |
| `tests/Unit/Core/TestFieldView.cpp` 等（grep 抽样） | 确认「`if (ptr == nullptr) { … }` 守卫解引用」是仓内**既有**惯例（⇒ 我的守卫写法与仓内一致） |
| `docs/DEFECTS/D-10-dense-rulings.md` 全文 grep | 裁定 172 / 63 的原文（迁移义务的措辞） |

**未读**：与本项无关的层实现、`txt/` 设计资料全文、`docs/DEFECTS/evidence/` 的其余报告。
**未改其中任何文件**（`git status` 可核：本项只动了 §1 表中的 3 个文件）。
