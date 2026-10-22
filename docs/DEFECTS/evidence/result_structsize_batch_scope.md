# 公共出参结构体 `structSize` 缺口的**分档判定**（上游 39 个违例 → 当前 HEAD 仍违例 **38** 个）

> **性质**：**只读取证 + 判定**。本件由组员产出，**未改动任何受管文件**
> （未碰 `include/**`、`src/**`、`tests/**`、`tools/**`、`txt/**`、`CMakeLists.txt`、
> `docs/BACKLOG/queue.json`、`docs/DEFECTS/D-10-dense-rulings.md`、
> `docs/DEFECTS/evidence/result_structsize_audit.md`）。
> **本件不改任何公共头** —— 补 `structSize` 是公共面变更（⇒ ABI 重基线），归负责人。
> 全部中间产物落在 `%TEMP%\xf_rs_scope\` 与 WSL `/tmp/xf_rs_scope/`
> （**未写共享暂存区 `build/`**）。
>
> **取证基线**：`master` @ `cc24ef3451574f81aafa3ff1c0710f68c52bcf60`（2026-10-22T07:22:12+08:00）
> · WSL `Ubuntu-26.04`（Windows 侧无 cmake/g++ ⇒ **一切走 WSL**）
> · g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0 · Python 3.14.4 · cmake 4.2.3
>
> **一句话结论**：上游审计的 **39** 个违例，在当前 HEAD 上**只剩 38** ——
> `XfFatigueResult` 已被**裁定 185（疲劳族批 C-2）**补上 `structSize` 并同时**摘桩**
> ⇒ **这批不是同质的活**。按「**消费者形态 × 实现态**」分档 ⇒
> **必补 16 · 可缓 20 · 不该补 1 · 待定 1**；
> 其中 **1 个（`XfSolverCtx`）根本不该按「首字段」补**（首字段被硬约定占用，且它**已经有** `structSize`），
> **1 个（`XfMatlState`）的补法是一个设计岔口**（AoS/SoA 位兼容承诺）⇒ 需负责人裁。

---

## 1. 口径段：39 这个数怎么复核的

### 1.1 结论：**上游的 39 在当前 HEAD 上是 38**（口径一致，但基数漂移）

| 量 | 上游审计（基线 `3505de82`，2026-10-22T02:14） | **本件实测（基线 `cc24ef34`，2026-10-22T07:22）** | 差异原因 |
|---|---|---|---|
| 公共头 | 68 | **69** | 批 C 新增 `include/XF/Solver/CycleSpectrum.h` |
| 公共结构体 typedef | 169 | **170** | 批 C 新增 `XfFatigueLoad` |
| 公共入口 | 449 | **449** | **一致** ✓ |
| 出参结构体（缓冲型，C1） | 90 | **90** | **一致** ✓ |
| ├ 首字段 = `structSize`（合规） | 51 | **52** | `XfFatigueResult` 已补 |
| └ **首字段 ≠ `structSize`（违例）** | **39** | **38** | **同上** |
| 出参结构体（句柄槽型 · 不透明） | 3 | 3（不透明类型共 10） | 一致 ✓ |

⇒ **判据口径与上游完全一致**（入口 449 / 缓冲型出参 90 两项逐字吻合），
**唯一差异是基数漂移 39 → 38**，且漂移原因可归因到单条提交：

```
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && git log --oneline 3505de82..HEAD -- include/"
# ⇒ da881e8 feat(fatigue): 裁定 185 —— 疲劳族批 C 落地（… 结果结构 S-2 …）
# ⇒ a8624bf docs(ledger): 裁定 178…184 …
```

`XfFatigueResult` 现已自带 `structSize`（`include/XF/Solver/Fatigue.h:217-218`），
且其出参入口 `XfFatigue_Life` **已由生成桩换成真实实现**（`src/Solver/Fatigue/Fatigue.cpp:743`）
⇒ 它从上游的 B 档（桩）变成今天的 **A 档（内核今天就在写宿主缓冲）**。

### 1.2 复现命令

```bash
# ① 环境与基线
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && git rev-parse HEAD && g++ --version|head -1 && python3 --version"
# ⇒ cc24ef3451574f81aafa3ff1c0710f68c52bcf60 / g++ 15.2.0 / Python 3.14.4

# ② 全量普查（自足脚本见 §7 附录；脚本本体在 %TEMP%\xf_rs_scope\recount.py）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && python3 <scr>/recount.py /mnt/e/MiniMax/XF"
# ⇒ headers: 69
# ⇒ struct typedefs: 170  opaque: 10
# ⇒ entries parsed: 449
# ⇒ OUT_STRUCT structs (C1): 90
# ⇒   compliant (first==structSize): 52
# ⇒   VIOLATIONS (first!=structSize): 38
# ⇒ 随后逐条打印 38 行「结构体|头:行|首字段|字段数|出参入口(方向)」

# ③ 与上游 39 的集合差（唯一差集 = XfFatigueResult）
# ⇒ upstream - mine = ['XfFatigueResult'] ; mine - upstream = []

# ④ 违例已带 structSize 但不在首字段的（全集只有 1 个）
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && grep -n 'structSize' include/XF/Solver/LayerCtx.h"
# ⇒ 79:    int32_t     structSize;  ///< 本上下文的尺寸（== sizeof(XfSolverCtx)；**不占首字段**）

# ⑤ A/B 档（出参入口在 src/ 有**顶层定义** ⇒ 内核今天在写；否则全是 */Stub.cpp 生成桩）
# ⇒ A 档 14（含 XfFatigueResult）/ B 档 25
# ⚠ 判据要点：必须匹配**行首列 0 的定义**，不能只 grep 名字
#   （`src/Solver/Analysis/Analysis.cpp:607` 是**调用点**不是定义 —— 误判会把 XfOptResult 错分到 A 档）

# ⑥ 宿主回调槽成员（57 个公共回调 typedef 全扫）
# ⇒ 6 个违例在回调槽形参里：XfSolveReport(2) / XfDamageState(2) / XfMatlState(6)
#   / XfPlasticState(3) / XfViscoState(1) / XfSymmBreak(1)

# ⑦ 正本公开契约（txt/XF 逐字定义 / 原型 / 明写「已冻结」）
# ⇒ 命中 10 / 38

# ⑧ ABI 快照实测增量（临时副本树，仓库零改动）
# ⇒ abi:    FL 1262→1300 (+38) / FN 450→450 (+0) / EN 501→501 (+0)；set 差 +38 / −0
# ⇒ abi_ptr: 条目 148→148，但 2 条改写（slot 序号 +1）
# ⇒ XfSolverCtx 若补首字段：abi_ptr.py **退出码 2**（门禁不可用）

# ⑨ sizeof / offsetof 实测（插首字段）
# ⇒ Δsizeof: +8 B × 30 / +4 B × 1（XfHwTopology，alignof=4）/ 0 × 6
# ⇒ 6 个 Δ=0 的是**静默错位**（sizeof 不变、首字段偏移 +4）⇒ 不是「无害」

# ⑩ 消费者命中数交叉校验（与上游 §4 表逐条比对）
# ⇒ 除 XfFatigueResult（因批 C 摘桩而变）外，**37 个的 src/tests 命中数与上游逐字一致**
```

### 1.3 本件采用的三条判定轴（与上游的 A/B 档正交）

| 轴 | 判据 | 落地证据 |
|---|---|---|
| **(a) 内核今天写** | 出参入口在 `src/` 有**顶层定义**（非 `*/Stub.cpp`） | `src/<path>:<line>` |
| **(b) 宿主回调槽** | 出现在**公共回调 typedef** 的形参里（宿主实现的槽直接写它） | `include/XF/<path>.h:<line>` |
| **(c) 正本公开契约** | `txt/XF/**` 出现逐字 `typedef struct XfX {` / 其出参原型 / 明写「已冻结」 | `txt/XF/<file>.md:<line>` |

> **「消费者判定 = 有」的门槛**：**(a) 或 (b) 或 (c) 任一命中**。
> ⚠ **仅凭「它是个 public struct」不算消费者**（上游 §4.3 已写此纪律，本件照办）。
> ⚠ 仅命中 (c) 而不命中 (a)/(b) ⇒ 判「**有（仅文档）**」：宿主**可能**依赖，但内核今天不写、
> 也不在任何宿主实现的槽里 ⇒ 归「可缓」档。

---

## 2. 逐条判定表（39 行：38 个仍在违例 + 1 个已闭合）

**排序**：按建议分档（必补 → 待定 → 不该补 → 可缓），档内按 `头:行`。
**「补的类型」**：纪律原文（`txt/XF/22_接口先行与头文件冻结计划.md:40`）要求首字段一律 `int32_t structSize` ⇒ **38 个全部应为 `int32_t`**；但**能不能放在首字段**因结构体而异（见 §4）。

| # | 结构体 | 头:行 | 字段清单（简写） | 消费者 | 证据（可复现） | 建议 | 补的类型 |
|---|---|---|---|---|---|---|---|
| 1 | `XfArenaStat` | `Core/Mem.h:112` | capacity/used/peak/allocNums/blockNums | 有 | 内核今天写:`src/Core/Service/Mem.cpp:397` | **必补** | `int32_t` |
| 2 | `XfHwTopology` | `Core/Thread.h:78` | socketNums/corePerSocket/threadPerCore/cacheLine/numaNodeNums | 有 | 内核今天写:`src/Core/Service/Thread.cpp:160`；正本契约:`txt/XF/04_线性代数与稀疏求解设计.md:156` | **必补** | `int32_t`（⚠ `alignof`=4 ⇒ Δ=+4 B） |
| 3 | `XfSolveReport` | `Linalg/Sparse.h:384` | status/iterNums/fallback/residNorm/residRelative/factorBytes/factorNums/…(8) | 有 | 内核今天写:`src/Linalg/Solve/Solve.cpp:1471`；宿主回调槽:`include/XF/Linalg/Backend.h:198`(共 2 槽)；正本契约:`txt/XF/04_线性代数与稀疏求解设计.md:1097` | **必补** | `int32_t` |
| 4 | `XfDamageState` | `Material/Damage.h:88` | d/wOut/dPrev/failed/_pad0 | 有 | 宿主回调槽:`include/XF/Material/Damage.h:108`(共 2 槽) | **必补** | `int32_t` |
| 5 | `XfPlasticState` | `Material/Plasticity.h:107` | eqPlasticStrain/backStress[6]/hardeningStress/damageLike | 有 | 宿主回调槽:`include/XF/Material/Plasticity.h:128`(共 3 槽) | **必补** | `int32_t` |
| 6 | `XfViscoState` | `Material/Viscoelastic.h:84` | q[PRONY_MAX]/aged/_pad0 | 有 | 宿主回调槽:`include/XF/Material/Viscoelastic.h:105`(共 1 槽) | **必补** | `int32_t` |
| 7 | `XfMat3` | `Math/Value.h:75` | m[3][3] | 有 | 内核今天写:`src/Math/Tensor/Tensor.cpp:333`；正本契约:`txt/XF/03_数学与数值内核设计.md:931` | **必补** | `int32_t`（⚠ 双角色：`const XfMat3*` 入参 13 处） |
| 8 | `XfQuat` | `Math/Value.h:85` | w/x/y/z | 有 | 内核今天写:`src/Math/Tensor/Tensor.cpp:735` | **必补** | `int32_t`（⚠ 双角色） |
| 9 | `XfRot3` | `Math/Value.h:93` | m[3][3] | 有 | 内核今天写:`src/Math/Tensor/Tensor.cpp:778`；正本契约:`txt/XF/03_数学与数值内核设计.md:441` | **必补** | `int32_t`（⚠ 双角色） |
| 10 | `XfTolSet` | `Math/Value.h:108` | model/relModel/pos/edge/face/angle/jacobian/resFrac | 有 | 内核今天写:`src/Math/Value/Value.cpp:110`；正本契约:`txt/XF/03_数学与数值内核设计.md:147` | **必补** | `int32_t`（⚠ 双角色） |
| 11 | `XfSymmBreak` | `Mesh/Symmetry.h:117` | entityId/item/kind/_pad0/deviation | 有 | 宿主回调槽:`include/XF/Mesh/Symmetry.h:146`(共 1 槽) | **必补** | `int32_t` |
| 12 | `XfStepResult` | `Solver/Analysis.h:117` | outcome/stepId/incCount/cutbackTotal/tau/time/converged/…(8) | 有 | 内核今天写:`src/Solver/Analysis/Analysis.cpp:890`；正本契约:`txt/XF/09_非线性与线性求解设计.md:1589` | **必补** | `int32_t` |
| 13 | `XfFvCell` | `Solver/Fluid.h:127` | vol/centroid/normal/faceArea/gradMag/cellType/neighbors/…(8) | 有 | 内核今天写:`src/Solver/Fluid/Fluid.cpp:465` | **必补** | `int32_t` |
| 14 | `XfModalMode` | `Solver/Spectral.h:112` | modeId/freq/freqHz/dampRatio/mass/participation/shape/…(7) | 有 | 内核今天写:`src/Solver/Spectral/Spectral.cpp:381` | **必补** | `int32_t`（⚠ 含指针槽 ⇒ `abi_ptr` 同批改 1 条） |
| 15 | `XfSpectralReport` | `Solver/Spectral.h:123` | status/kind/modeNums/iterTotal/fallback/factorBytes/_pad0/…(9) | 有 | 内核今天写:`src/Solver/Spectral/Spectral.cpp:275` | **必补** | `int32_t` |
| 16 | `XfEnergyBalance` | `Solver/Transient.h:115` | workIn/strainEn/kineticEn/dampWork/residual/relResid/steps/…(8) | 有 | 内核今天写:`src/Solver/Transient/Transient.cpp:312` | **必补** | `int32_t` |
| 17 | `XfMatlState` | `Material/MaterialModel.h:123` | v[CAP]/n/flags | 有 | 宿主回调槽:`include/XF/Material/MaterialModel.h:170`(共 6 槽)；正本契约:`txt/XF/07_材料本构设计.md:207` | **待定** | `int32_t`（⚠ **补法是设计岔口**，见 §4.3） |
| 18 | `XfSolverCtx` | `Solver/LayerCtx.h:77` | fault/**structSize**(第 2 位)/familyState | 有 | 内核今天写:`src/Solver/LayerCtx/LayerCtx.cpp:56`；**已带 `structSize`**:`include/XF/Solver/LayerCtx.h:79` | **不该补** | **不补（首字段）**，见 §4.4 |
| 19 | `XfLoadResultant` | `Form/Load.h:91` | force/moment/scalar/itemNums/_pad0 | 无 | 仅生成桩:`src/Form/Load/Stub.cpp:98` | **可缓** | `int32_t` |
| 20 | `XfMeshIoStat` | `IO/MeshIO.h:86` | nodes/elems/faces/bytes/format/unitTag/domains/…(8) | 无 | 仅生成桩:`src/IO/MeshIO/Stub.cpp:44` | **可缓** | `int32_t` |
| 21 | `XfModelIoStat` | `IO/ModelIO.h:79` | bytes/format/matlCards/bcs/loads/constraints/steps/…(8) | 无 | 仅生成桩:`src/IO/ModelIO/Stub.cpp:44` | **可缓** | `int32_t` |
| 22 | `XfResultIoStat` | `IO/ResultIO.h:85` | bytes/steps/items/format/filtered/checksumBad/_pad0/…(7) | 无 | 仅生成桩:`src/IO/ResultIO/Stub.cpp:57` | **可缓** | `int32_t` |
| 23 | `XfElemInfo` | `Mesh/Mesh.h:130` | elemType/nodeNums/dim/isSolid/isLayered/isShell/order/…(9) | 有（仅文档） | 正本契约:`txt/XF/05_网格与离散化设计.md:1121` | **可缓** | `int32_t`（⚠ 含指针槽 ⇒ `abi_ptr` 同批改 1 条） |
| 24 | `XfMeshStat` | `Mesh/Mesh.h:175` | nodeNums/elemNums/faceNums/edgeNums/dofNums/fixedDofNums/linalgNums | 有（仅文档） | 正本契约:`txt/XF/01_工程与代码规范.md:165` | **可缓** | `int32_t` |
| 25 | `XfElemQuality` | `Mesh/Quality.h:102` | aspect/skew/warp/jacobianRatio/minDetAbs/maxDetAbs/radiusRatio/…(10) | 无 | 仅生成桩:`src/Mesh/Quality/Stub.cpp:45` | **可缓** | `int32_t` |
| 26 | `XfQualityStat` | `Mesh/Quality.h:116` | elemNums/gradeNums/negativeJacNums/sliverNums/meanSkew/maxAspect/…(6) | 无 | 仅生成桩:`src/Mesh/Quality/Stub.cpp:52` | **可缓** | `int32_t` |
| 27 | `XfQualityHist` | `Mesh/Quality.h:126` | metric/binNums/belowLoNums/aboveHiNums/lo/hi/mean/…(10) | 无 | 仅生成桩:`src/Mesh/Quality/Stub.cpp:58` | **可缓** | `int32_t` |
| 28 | `XfBadJacobian` | `Mesh/Quality.h:151` | elemId/_pad0/xi/detAbs | 无 | 仅生成桩:`src/Mesh/Quality/Stub.cpp:72` | **可缓** | `int32_t` |
| 29 | `XfRenumberReport` | `Mesh/Renumber.h:90` | method/domainNums/itemNums/movedItems/bandwidthBefore/bandwidthAfter/profileBefore/…(12) | 无 | 仅生成桩:`src/Mesh/Renumber/Stub.cpp:46` | **可缓** | `int32_t` |
| 30 | `XfRepairPending` | `Mesh/Repair.h:102` | elemId/step/kind/metric/value | 无 | 仅生成桩:`src/Mesh/Repair/Stub.cpp:70` | **可缓** | `int32_t` |
| 31 | `XfRepairReport` | `Mesh/Repair.h:111` | logTruncated/pendingUserAction/srcNodeNums/srcElemNums/outNodeNums/mergedNodeNums/mergedPairNums/…(15) | 无 | 仅生成桩:`src/Mesh/Repair/Stub.cpp:46` | **可缓** | `int32_t` |
| 32 | `XfSewReport` | `Mesh/Sew.h:169` | sewn/orientationComplete/breakTruncated/faceNums/interiorFaceNums/boundaryFaceNums/freeEdgeNums/…(11) | 有（仅文档） | 正本契约:`txt/XF/05_网格与离散化设计.md:1092` | **可缓** | `int32_t` |
| 33 | `XfResultStep` | `Post/Result.h:87` | stepId/incId/tau/time/outcome/fallback/_pad0 | 无 | 仅生成桩:`src/Post/Result/Stub.cpp:57` | **可缓** | `int32_t`（⚠ **Δ=0 ⇒ 静默错位**，见 §4.2） |
| 34 | `XfEnergyCheck` | `Post/Result.h:117` | workIn/strainEn/kineticEn/plasticEn/contactEn/hgEn/relResid/…(9) | 无 | 仅生成桩:`src/Post/Result/Stub.cpp:63` | **可缓** | `int32_t` |
| 35 | `XfExtreme` | `Post/Result.h:130` | kind/itemNums/elemId/_pad0/dofId/value/pos/…(8) | 无 | 仅生成桩:`src/Post/Result/Stub.cpp:69` | **可缓** | `int32_t` |
| 36 | `XfExplicitStat` | `Solver/Explicit.h:98` | dtCritical/dtActual/massRatio/massAdded/hgEnergy/internalEn/kineticEn/…(10) | 无 | 仅生成桩:`src/Solver/Explicit/Stub.cpp:63` | **可缓** | `int32_t` |
| 37 | `XfNewtonReport` | `Solver/Nonlinear.h:114` | outcome/iterNums/lineTries/lineFallback/cutbackNums/_pad0/forceRatio/…(11) | 无 | 仅生成桩:`src/Solver/Nonlinear/Stub.cpp:44` | **可缓** | `int32_t` |
| 38 | `XfOptResult` | `Solver/Optimization.h:124` | status/iters/evals/feasible/_pad0/objective/objHist/…(10) | 无 | 仅生成桩:`src/Solver/Optimization/Stub.cpp:45` | **可缓** | `int32_t`（⚠ **Δ=0 ⇒ 静默错位**） |
| 39 | `XfFatigueResult` | `Solver/Fatigue.h:217` | **structSize**(已置首)/status/kind/criticalFound/_pad0/lifeMin/… | 有 | 内核今天写:`src/Solver/Fatigue/Fatigue.cpp:743`（**裁定 185 批 C-2 已补**） | **已闭合**（不再是违例） | 已补（`int32_t`） |

---

## 3. 分档汇总（数字均为本件实测）

| 建议 | 个数 | 判据 | 成员 |
|---|---|---|---|
| **必补** | **16** | 内核今天就在写宿主缓冲（A 档 **12** 个）**或** 它是宿主实现的回调槽形参（B 档 **4** 个）⇒ 追加字段即越界/插件 ABI 破坏 ⇒ **0.2.0 内补齐** | `XfArenaStat` `XfDamageState` `XfEnergyBalance` `XfFvCell` `XfHwTopology` `XfMat3` `XfModalMode` `XfPlasticState` `XfQuat` `XfRot3` `XfSolveReport` `XfSpectralReport` `XfStepResult` `XfSymmBreak` `XfTolSet` `XfViscoState` |
| **可缓** | **20** | 无内核写入、无宿主回调槽（20 个：17 个仅 ABI 基线 + 3 个仅正本文档契约）⇒ 今天追加字段**零风险** ⇒ 登记 + 冻结尺寸，**0.3.0 前可选清理** | `XfBadJacobian` `XfElemInfo` `XfElemQuality` `XfEnergyCheck` `XfExplicitStat` `XfExtreme` `XfLoadResultant` `XfMeshIoStat` `XfMeshStat` `XfModelIoStat` `XfNewtonReport` `XfOptResult` `XfQualityHist` `XfQualityStat` `XfRenumberReport` `XfRepairPending` `XfRepairReport` `XfResultIoStat` `XfResultStep` `XfSewReport` |
| **不该补** | **1** | 补 `structSize` 置首与**硬约定**冲突；且该结构体**已版本化** ⇒ 纪律的**目的**已达成，缺的只是**形式** ⇒ 只登记例外 | `XfSolverCtx` |
| **待定** | **1** | 补法是一个**设计岔口**（AoS/SoA 位兼容承诺 vs 宿主回调槽）⇒ 需负责人裁 | `XfMatlState` |
| **合计（仍违例）** | **38** | | |
| 已闭合（上游 39 里的第 39 个） | 1 | 裁定 185 批 C-2 已补 | `XfFatigueResult` |

**消费者判定分布**（38 个，三个互斥类别）：**有 18**（内核今天写 或 宿主回调槽）·
**有（仅文档）3**（只命中正本/文档契约，内核不写也不在任何宿主槽里）· **无 17** ⇒ 合计 **38**。

**实现态分布**（38 个）：**A 档 13**（内核今天就在写宿主缓冲）· **B 档 25**（出参入口全为生成桩）⇒ 合计 **38**。

**两轴交叉**（解释「必补 16」的构成）：

| | A 档（内核今天写） | B 档（全为生成桩） | 小计 |
|---|---|---|---|
| **必补** | **12**（A 档 13 减去 `XfSolverCtx`） | **4**（宿主回调槽型：`XfDamageState` `XfPlasticState` `XfViscoState` `XfSymmBreak`） | **16** |
| **可缓** | 0 | **20** | **20** |
| **不该补** | **1**（`XfSolverCtx`） | 0 | **1** |
| **待定** | 0 | **1**（`XfMatlState`） | **1** |
| **小计** | **13** | **25** | **38** |

---

## 4. 补法建议（**只给建议，不改头**）

### 4.1 通则（适用于「必补 16」）

| 项 | 建议 | 依据 |
|---|---|---|
| **位置** | 插在 `typedef struct XfX {` 之后**第一行**（首字段），**不是**末尾追加 | 纪律原文 `txt/XF/22_接口先行与头文件冻结计划.md:40`「**首字段**一律是 `int32_t structSize`」；`21 篇 ADR-0017:838` 同款 |
| **类型** | `int32_t` | 同上 |
| **约定** | `structSize == sizeof(XfX)`；**内核写出参前先写** `structSize = (int32_t)sizeof(XfX)`；**宿主读出参前先校验**，不符 ⇒ `XF_BAD_PARAM` | `21 篇 ADR-0017:838`「入口校验 `structSize == sizeof(T)`，不符返回 `XF_BAD_PARAM`」 |
| **体积代价（实测）** | 插首字段：**Δ=+8 B × 30** · **Δ=+4 B × 1**（`XfHwTopology`，`alignof`=4）· **Δ=0 × 6** ⇒ 合计 **+244 B**（37 个可测） | §1.2 命令 ⑨ |
| **偏移代价（实测）** | **所有 37 个的既有字段偏移全部后移**（+4 或 +8 B）⇒ 对**已发布**宿主是**破坏性变更**；对 **0.2.0（未发布）= 零破坏** | §1.2 命令 ⑨ |
| **与 ADR-0017 的张力** | ADR-0017 同款写「**追加字段只允许加在末尾**（保持既有偏移不变）」⇒ 补 `structSize` 置首是**移动**既有偏移 ⇒ 它是**一次性窗口动作**：现在做零破坏，发布后做即破坏性变更 | `txt/XF/21_架构决策记录.md:838` |

### 4.2 ⚠ 6 个「Δ=0」不是「无害」，是**静默错位**

实测（`g++ -std=c++20` · `offsetof`）：

| 结构体 | `sizeof` 前→后 | 首字段偏移 前→后 | 末字段偏移 前→后 | 含义 |
|---|---|---|---|---|
| `XfSolveReport` | 48 → **48** | 0 → **4** | 44 → 44 | **无越界，但旧宿主按旧偏移读 ⇒ 读到的全是错值** |
| `XfSewReport` | 80 → **80** | 0 → **4** | 72 → 72 | 同上 |
| `XfResultStep` | 48 → **48** | 0 → **4** | 40 → 40 | 同上 |
| `XfOptResult` | 64 → **64** | 0 → **4** | 56 → 56 | 同上 |
| `XfModalMode` | 72 → **72** | 0 → **4** | 64 → 64 | 同上 |
| `XfSpectralReport` | 56 → **56** | 0 → **4** | 48 → 48 | 同上 |

⇒ 这 6 个**缓冲区够大 ⇒ 不越界 ⇒ 宿主收不到任何错误**，但**每个字段都错位 4 B**。
⇒ **`structSize` 的保护力 100% 依赖宿主侧校验** ⇒ 若只加字段、不把「宿主读前先校验 `structSize`」
写进**头注 + 宿主指南**，这 6 个反而比不补**更危险**（从「越界写」变成「静默读错值」）。
⇒ **建议：这 6 个与其余 10 个必补项同批，且同批必须补上宿主侧校验口径。**

### 4.3 ⚠ 双角色结构体（8 个）：`const S*` 入参路径也会带上 `structSize`

| 结构体 | 入参（`const S*`）处数 | 出参处数 |
|---|---|---|
| `XfMat3` | **13** | 4 |
| `XfQuat` | 3 | 4 |
| `XfTolSet` | 2 | 2 |
| `XfMatlState` | 3 | 3（+6 回调槽） |
| `XfRot3` | 1 | 1 |
| `XfDamageState` | 1 | 1（`[in,out]`） |
| `XfPlasticState` | 1 | 1（`[in,out]`） |
| `XfResultStep` | 1 | 1 |

⇒ **建议**：入参路径**也要校验** `structSize == sizeof(T)`。
理由：纪律要防的失效模式正是「旧调用方按旧头编译 ⇒ 传进来的结构体比内核预期小 ⇒ **静默越界读**」
（`21 篇 ADR-0017:836`）⇒ 不校验入参路径 ⇒ 保护是半截的。
⇒ ⚠ **代价**：宿主每次调用这 8 个类型的入参入口都要填 `structSize` ⇒ 这是**宿主侧的使用成本**，
须写进 `docs/BREAKING-CHANGES.md`（0.2.0 未发布 ⇒ 对已发布宿主零破坏，但对**未来**宿主是新增义务）。

### 4.4 ⚠ `XfSolverCtx`：**不该按「首字段」补**（本件最硬的一条「不该补」）

**三条独立证据**：

1. **它已经有 `structSize`** —— `include/XF/Solver/LayerCtx.h:79`：
   `int32_t structSize;  ///< 本上下文的尺寸（== sizeof(XfSolverCtx)；**不占首字段**）`
   ⇒ 纪律的**目的**（宿主能判版本）**已达成**；缺的只是「首字段」这个**形式**。
2. **首字段被硬约定占用** —— `include/XF/Solver/LayerCtx.h:71-73` 明写：
   「⚠ **首个数据成员是 `XfFaultCtx`**（硬约定，不是巧合）：`Solver/Fault.h` 的取槽方式把入参
   **直接当作故障槽**读 ⇒ 故障槽必须位于偏移 0」
   ⇒ `include/XF/Solver/Fault.h:92/106/119` 三处 `@param[in] ctx 层内上下文（**首字段必须是 XfFaultCtx**）`
   ⇒ `src/Solver/Fault/Fault.cpp:46`：`XfFaultCtx* slot = static_cast<XfFaultCtx*>(ctx);`
   ⇒ **把 `structSize` 放到首字段 ⇒ `SlotOf()` 读到的不是故障槽 ⇒ 故障通道整体失效。**
3. **补了会让门禁不可用** —— 实测 `tools/abi_ptr.py` 对「同名成员 `structSize`」**拒绝解析并退出码 2**：
   `abi_ptr: 门禁不可用：include/XF/Solver/LayerCtx.h: XfSolverCtx: 结构体里有**同名成员** `structSize`（槽位映射有歧义 ⇒ 不猜）`
   ⇒ 即便有人强行补首字段，**ABI 指针门禁会当场不可用**。

⇒ **建议**：**不补首字段**；改为在 `22 篇 §2.1` 的例外条款里**显式登记**
「`XfSolverCtx` 的 `structSize` 因「故障槽必须在偏移 0」而位于第 2 字段 —— 这是**唯一**的经批准的例外」。
⇒ ⚠ **留给负责人的开口**：若要「首字段一律」无例外，则须改 `SlotOf()` 的取槽机制
（如 `XfSolverCtx` 改为**不透明句柄**或改为显式 `faultSlot` 指针）⇒ 那是**公共面重构**，
不在本批范围，**本件不自行裁决**。

### 4.5 ⚠ `XfMatlState`：补法是一个**设计岔口** ⇒ 判「待定」

**两方证据（互相冲突）**：

| 方 | 证据 | 指向 |
|---|---|---|
| **它是宿主回调槽的形参** | `include/XF/Material/MaterialModel.h:170/186/203/215/228/241` 共 **6 个宿主实现的槽**直接读写 `XfMatlState*`（`initState` / `stress` 的 `out` / `tangent` / `commitState` / `energy` / `rollback` 的 `out`） | **该补**（宿主今天就在构造它） |
| **它是「AoS 视图」，与内核 SoA 平面「位兼容」** | `include/XF/Material/MaterialModel.h:122`：「一点的状态切片（**AoS 视图**：内核内部按分量拆平面数组，**二者位兼容**）」 | **不该补**（视图不该背版本号；加字段会打破位兼容承诺） |

⇒ 关键事实：**材料族在 `src/` 里今天全是生成桩**
（`src/Material/MaterialModel/Stub.cpp:57/71/77` 恒返 `XF_NOT_IMPLEMENTED`），
⇒ **SoA/AoA 落地代码还不存在** ⇒ 「位兼容」目前只是一句**未兑现的设计承诺**。
⇒ ⇒ **趁材料族尚未落地时补 `structSize` 是最便宜的时机**（0.2.0 未发布 ⇒ 零破坏；
且可顺势把「位兼容」承诺改写为「`v[]` 在 `structSize` 之后」的明确定义）。
⇒ ⇒ **建议**：**归「必补」执行，但补法由负责人裁**（三选一）：
**(i)** 补 `structSize` 置首 + 同步改写「位兼容」表述；
**(ii)** 不补，改用**独立的版本化包装**（宿主侧持有 `XfMatlState` + 单独的版本字段）；
**(iii)** 暂缓到材料族落地那一批同批做。
⇒ **本件不自行裁决**（这是正本 `07 篇` 的契约面，属负责人职责）。

### 4.6 「可缓 20」的补法建议（若将来补）

- 同样**置首** + 同样 `int32_t` + 同样 `sizeof` 约定（与 §4.1 同款，不因「可缓」而降格）；
- **但必须登记「尺寸冻结」**：头注写死「本结构体尺寸冻结，追加字段须走 minor 提升 + 显式破坏性变更公告」
  （即上游 §6.1 的选项 ②「先冻结尺寸并登记」）；
- ⇒ **登记 ≠ 豁免**（裁定 182 ④①：`22 篇` 的 A-nnn 登记表须补登这批）。

---

## 5. 风险段 + 合批建议

### 5.1 ABI 快照实测增量（临时副本树，仓库零改动）

| 基线 | 前 | 后 | Δ | set 差 | 备注 |
|---|---|---|---|---|---|
| `docs/ABI/XF_0.2.0-abi.txt` · `FL` | 1262 | 1300 | **+38** | **+38 / −0** | 每个结构体恰好 **+1 条** `FL structSize int32_t ///< …` |
| 同上 · `FN` | 450 | 450 | **+0** | 0 | ⚠ **上游 §6.1 估「+39 FN」是错的**（见 §6 第 2 条） |
| 同上 · `EN` | 501 | 501 | +0 | 0 | 不涉及枚举 |
| 同上 · 总行数 | 2688 | 2726 | +38 | — | unified diff **153 行** |
| `docs/ABI/XF_0.2.0-abi-ptr.txt` | 148 | 148 | **0 条** | **+2 / −2** | 2 条**改写**（指针槽序号 +1）：<br>`P XfElemInfo.name slot=9` → `slot=10`<br>`P XfModalMode.shape slot=7` → `slot=8` |

⚠ **`abi_ptr` 的口径注记**（`tools/abi_ptr.py:37-40`）：它记**成员序号**（源码级量）不记字节偏移
⇒ 插首字段 ⇒ 指针成员序号 **+1** ⇒ 这 2 条**必须同批重基线**，否则门禁判红。

### 5.2 风险清单

| # | 风险 | 证据 | 处置建议 |
|---|---|---|---|
| R1 | **所有 C 调用方必须重编**（`sizeof` 变了）⇒ 对 0.2.0（未发布）= 零破坏，对**未来**宿主 = 新义务 | §4.1 | `docs/BREAKING-CHANGES.md` 记一条，**写清「这次是零破坏」的理由**（0.2.0 未发布） |
| R2 | **6 个 Δ=0 的结构体补完反而更危险**（无越界但静默错位） | §4.2 实测 | 这 6 个**必须**与宿主侧校验口径同批 |
| R3 | **8 个双角色结构体的入参路径若不校验 ⇒ 保护半截**（静默越界**读**） | §4.3 | 入参路径一并校验；成本写进公告 |
| R4 | **`XfSolverCtx` 补首字段 ⇒ 破坏故障槽取槽 + `abi_ptr` 退出码 2** | §4.4 | 不补首字段；登记例外 |
| R5 | **`XfMatlState` 的「位兼容」承诺与加字段冲突** | §4.5 | 负责人裁三选一 |
| R6 | **ABI 重基线互斥**（裁定 180 rev2 队列串行化原则）：任何动公共头的批次都要重基线 `docs/ABI/XF_0.2.0-abi.txt` ⇒ 彼此**互斥** | `tools/dispatch.py:38-40` | 本批与任何其它公共头批次**必须串行**，**一个批一次重基线** |
| R7 | **目录级 owns 撞车**：`SOLVER-HEADER-FANOUT` 的 `owns` 含 **`include/XF/Solver/`（目录）** + `docs/ABI/XF_0.2.0-abi.txt`；本批含 **9 个** `include/XF/Solver/**` 的结构体 ⇒ 按 `tools/dispatch.py:59 paths_conflict()`（**目录前缀即冲突**，裁定 180 rev2）**必然撞** | `docs/BACKLOG/queue.json` 的 `SOLVER-HEADER-FANOUT` 条目 | **显式 `blockedBy` 串行**，不得并行 |
| R8 | `SOLVER-HEADER-FANOUT` 的 **6 个 `blockedBy` 已全部 `done`** ⇒ 它**语义上已解阻**（status 仍是 `blocked`）⇒ 随时可能被翻成 `ready` 并抢走 `include/XF/Solver/` + ABI 基线 | §1.2 命令 + queue 实测 | 本批**先登记**（owns 逐头列举，**不写目录**）⇒ 取得先手 |

### 5.3 合批建议

**建议 1（主批，1 次公共面变更 + 1 次重基线）** —— 把下列**合成同一批**：

| 内容 | 说明 |
|---|---|
| ① **必补 16 个**的 `structSize` 置首 | 含 `XfDamageState`/`XfPlasticState`/`XfViscoState`/`XfSymmBreak` 4 个回调槽型（**宿主侧须同步在构造时填 `structSize`** ⇒ 写进公告） |
| ①' **批次规模** | 必补 16 个分布在 **16 个公共头**；**全部 38 个违例**分布在 **27 个公共头**（共 69 个）⇒ 若将来全补 ⇒ 一次动 27 个头 ⇒ 这是「不一次性全补」在**改动面**上的量化理由 |
| ② **`abi` + `abi_ptr` 同批重基线** | 实测 `FL +38`、`abi_ptr` 2 条改写（§5.1） |
| ③ **`docs/BREAKING-CHANGES.md`** 记一条 | 写清「0.2.0 未发布 ⇒ 这次是零破坏」（R1）+ 宿主新增义务（校验 + 填 `structSize`） |
| ④ **`22 篇 §5.1` 的 A-nnn 登记表补登** | 裁定 182 ④①；**登记 ≠ 豁免** |
| ⑤ **「该结构体有没有 `structSize`」做成门禁规则** | 裁定 182 ③（**比补完这 39 个更重要**）；`22 篇:55` 已承诺「门禁 `tools/deadopts.py` 的对偶规则会查」但**实测不存在**（§6 第 6 条）⇒ **必须与本批同批落地，否则明天还会再长出来** |
| ⑥ **`22 篇 §2.1` 增 1 条例外**（`XfSolverCtx`） | §4.4 建议 |

**建议 2（不并入主批）**：
- **`可缓 20`** ⇒ **不并入 0.2.0** ⇒ 按裁定 182 ②「登记 + 冻结尺寸」处置，
  归 **0.3.0 前的可选清理**；**但每一条都要登记「触发器」**：
  *该结构的出参入口从生成桩换成真实实现的那一版，必须同批补 `structSize`*。
- **`XfMatlState`** ⇒ **不并入主批**，等负责人在 §4.5 三选一里裁完再定；
  若裁「(i) 补」，则**与材料族落地那一批同批**（趁 SoA/AoA 还没写）。
- **不与 `L8-FAM-FATIGUE-VERDICT` 合批** ⇒ 它 owns `include/XF/Solver/Fatigue.h`，
  而该头**已无违例**（`XfFatigueResult` 已闭合）⇒ **无交集**。

**建议 3（顺序）**：本批登记为队列项时，`owns` **逐头列举**（**不写 `include/XF/Solver/` 目录**），
并对 `SOLVER-HEADER-FANOUT` 显式设 `blockedBy`（或反之，取决于谁先）⇒ **串行，不并行**（R7/R8）。

---

## 6. 本件发现的与上游审计不一致之处（**只报告，不自行裁决**）

| # | 上游结论（`result_structsize_audit.md`） | 本件实测 | 差异性质 |
|---|---|---|---|
| **1** | **39 个违例**（§1.1/§4） | **38 个** | **基数漂移，非口径分歧** —— `XfFatigueResult` 已由**裁定 185 批 C-2**补上 `structSize`（`include/XF/Solver/Fatigue.h:217-218`）。上游的**判据口径与本件逐字一致**（入口 449 / 缓冲型出参 90 均吻合）。⚠ 上游 §4 的表**已陈旧**（其行号基线为 `3505de82`，当前 HEAD 为 `cc24ef34`；如 `XfResultStep` 上游记 `Post/Result.h:74`，现为 `:87`） |
| **2** | ABI 代价「**约 +78 `FL` / +39 `FN`**」（§6.1 选项 ①） | **`FL` +38 / `FN` +0 / `EN` +0**（实测） | **上游把 `FN` 算重了**：`FL` 记「名字+类型+维数+尾随注释」，`FN` 记**原型文本**；加一个结构体字段**不改任何入口的原型文本** ⇒ **`FN` 增量必为 0**。上游的「+39 FN」应作废 ⇒ **重基线的真实成本只有 `FL` +38 + `abi_ptr` 2 条改写** |
| **3** | 追加 `int32_t` ⇒ **3 个不增长**（`XfEnergyBalance`/`XfModelIoStat`/`XfResultStep`，§4.1） | 纪律要求的是**置首** ⇒ 实测 **6 个不增长**（`XfSolveReport`/`XfSewReport`/`XfResultStep`/`XfOptResult`/`XfModalMode`/`XfSpectralReport`） | **量具口径差异**（上游测「末尾**追加**」，纪律要「**首字段**」）⇒ 上游的「越界字节数」对这 6 个**不适用**：置首时 `sizeof` 不变 ⇒ **不越界，但首字段偏移 +4 ⇒ 静默错位**（本件 §4.2）⇒ 这是**比越界更难发现**的失效模式 |
| **4** | `XfSolverCtx` 归 A 档，建议「**① 补 `structSize`**」（§6.2） | **它已经有 `structSize`**（`LayerCtx.h:79`，第 2 字段，注释明写「**不占首字段**」）；首字段被 `XfFaultCtx` **硬约定**占用（`Fault.h:64/92/106/119` + `src/Solver/Fault/Fault.cpp:46` 的 `static_cast<XfFaultCtx*>(ctx)`）；补首字段 ⇒ **故障通道失效** + `abi_ptr.py` **退出码 2** | **建议方向相反** ⇒ 本件判「**不该补**」。上游 §4 的表**没查「首字段 ≠ 违例 = 完全没 structSize」**，把「位置不合规」与「完全缺失」混为一谈 ⇒ §5.2 的逐条建议对这一个是错的 |
| **5** | `XfMatlState` 的出参入口列了 **3 个**（§3 表第 63 行，含 `XfMatl_CommitState`） | C1 判据的第 ③ 条要求 `@param[out]` 或 `[in,out]` ⇒ `XfMatl_CommitState` 的 `st` 是 **`@param[in]`** ⇒ **出参入口实为 2 个** | **口径微差**（上游已在同行注明「`[in]` 方向 ⇒ 同类型另有入参用法」）⇒ 不影响任何结论，但本件的口径更严 |
| **6** | §5.4 结论：「`22 篇:55` 承诺的『对偶规则』**在当前仓库里不存在**」 | **独立复核成立**：实测 `tools/` 全目录**无任何**「公共结构体首字段必须是 `structSize`」的判定规则 | **一致** ✓（本件把它列为**合批建议 1 的第 ⑤ 项**：机制必须与补字段同批落地） |
| **7** | §4 的 `src 命中` / `tests` 列 | **37 个违例（除 `XfFatigueResult`）逐条吻合**（含 `XfSolverCtx` src 44 / tests 153、`XfMat3` src 26、`XfQuat` src 10 等） | **一致** ✓ —— 这是本件量具的**交叉验证**：两套独立实现（上游的词边界扫描 vs 本件的多后缀单遍扫描）在 37 个上逐字相同 ⇒ 量具有分辨力 |
| **8** | 未区分「**宿主回调槽**」这一消费者形态 | 本件查明 **6 个**违例出现在**公共回调 typedef** 形参里（`XfSolveReport` 2 / `XfDamageState` 2 / `XfMatlState` 6 / `XfPlasticState` 3 / `XfViscoState` 1 / `XfSymmBreak` 1）⇒ **宿主插件今天就在构造它们** | **新增维度**（上游 §4.3 只分「内核今天写 / 不写」）⇒ 直接改变分档：`XfDamageState`/`XfPlasticState`/`XfViscoState`/`XfSymmBreak` 由「可缓」升「**必补**」 |

---

## 7. 附录：自足复算脚本（`recount.py`，供独立复核）

> ⚠ 脚本**未随本交付物入库**（brief 限定只写这一个文件）⇒ 全文附此，使 §1.1 / §2 / §3 / §5 的每个数字都能被独立复算。
> ⚠ 本件自己的脚本在 `%TEMP%\xf_rs_scope\recount.py`（Windows 侧）⇒ WSL 可经
> `/mnt/c/Users/<user>/AppData/Local/Temp/xf_rs_scope/recount.py` 访问。

```python
#!/usr/bin/env python3
# recount.py -- XF public out-param struct census (C1 criterion), INDEPENDENT re-derivation.
# Read-only w.r.t. the repo. Usage: python3 recount.py <repo-root>
import re, sys, pathlib, json

ROOT = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".").resolve()
INC  = ROOT / "include" / "XF"

def strip_comments(t):
    out=[]; i=0; n=len(t); st=0
    while i<n:
        c=t[i]
        if st==0:
            if c=='"': st=1; out.append(c); i+=1
            elif c=="'": st=2; out.append(c); i+=1
            elif c=='/' and i+1<n and t[i+1]=='/': st=3; out.append("  "); i+=2
            elif c=='/' and i+1<n and t[i+1]=='*': st=4; out.append("  "); i+=2
            else: out.append(c); i+=1
        elif st in (1,2):
            out.append(c)
            if c=='\\': out.append(t[i+1]); i+=2; continue
            if (st==1 and c=='"') or (st==2 and c=="'"): st=0
            i+=1
        elif st==3:
            out.append("\n" if c=="\n" else " "); i+=1
            if c=="\n": st=0
        else:
            if c=="*" and i+1<n and t[i+1]=="/": out.append("  "); i+=2; st=0
            else: out.append("\n" if c=="\n" else " "); i+=1
    return "".join(out)

def line_of(t, idx):   # 1-based line number of char index
    return t.count("\n", 0, idx) + 1

def split_top(s, sep=","):
    out=[]; depth=0; cur=""
    for ch in s:
        if ch in "([{<": depth+=1
        elif ch in ")]}>": depth-=1
        if ch==sep and depth==0: out.append(cur); cur=""
        else: cur+=ch
    out.append(cur)
    return out

# ---------------- 1. collect headers ----------------
headers = sorted(p for p in INC.rglob("*.h"))

structs = {}   # typedefname -> dict
entries = []   # dict

for hp in headers:
    raw  = hp.read_text(encoding="utf-8")
    code = strip_comments(raw)
    rel  = str(hp.relative_to(ROOT)).replace("\\", "/")

    # ---- struct definitions ----
    for m in re.finditer(r'typedef\s+struct\s+([A-Za-z_]\w*)?\s*\{', code):
        ob = code.index("{", m.start())
        depth=0; i=ob
        while i < len(code):
            if code[i]=="{": depth+=1
            elif code[i]=="}":
                depth-=1
                if depth==0: break
            i+=1
        if depth!=0: continue
        body = code[ob+1:i]
        tail = code[i+1:i+80]
        tm = re.match(r'\s*([A-Za-z_]\w*)\s*;', tail)
        if not tm: continue
        tname = tm.group(1)
        opaque = False
        # opaque: typedef struct XfArena XfArena;  (no braces) handled elsewhere
        members=[]
        stmts = split_top(body, ";")
        for st in stmts:
            s = st.strip()
            if not s: continue
            if s.startswith("#"): continue
            if s.startswith("typedef"): continue
            s2 = re.sub(r'\[[^\]]*\]', '', s).strip()
            mm = re.search(r'([A-Za-z_]\w*)\s*$', s2)
            if not mm: continue
            members.append((mm.group(1), " ".join(s.split())[:60]))
        structs.setdefault(tname, {
            "name": tname, "tag": m.group(1), "header": rel,
            "line": line_of(code, m.start()), "opaque": False,
            "members": members, "first": members[0][0] if members else None,
        })

    # ---- opaque typedefs (no braces) ----
    for m in re.finditer(r'typedef\s+struct\s+([A-Za-z_]\w*)\s+([A-Za-z_]\w*)\s*;', code):
        if m.group(1)==m.group(2) and m.group(1) not in structs:
            structs[m.group(1)] = {"name":m.group(1), "tag":m.group(1), "header":rel,
                "line":line_of(code,m.start()), "opaque":True, "members":[], "first":None}

    # ---- entry prototypes ----
    # neutralise the `extern "C" {` wrapper so brace depth stays 0 for prototypes
    c2 = code
    em = re.search(r'extern\s*"C"\s*\{', c2)
    if em:
        ob2 = c2.index("{", em.start()); d2=0; j2=ob2
        while j2 < len(c2):
            if c2[j2]=="{": d2+=1
            elif c2[j2]=="}":
                d2-=1
                if d2==0: break
            j2+=1
        c2 = c2[:ob2] + " " + c2[ob2+1:j2] + " " + c2[j2+1:]
    lines = c2.split("\n")
    depth=0; buf=""; start=None; startline=0
    for ln, line in enumerate(lines, 1):
        d0 = depth
        # accumulate a candidate prototype statement at depth 0
        if depth==0 and start is None and re.match(r'^[A-Za-z_][A-Za-z0-9_ \t\*]*\bXf[A-Za-z0-9_]*\s*\(', line) \
           and not re.match(r'^\s*typedef\b', line):
            start=ln; buf=line.strip()
        elif start is not None:
            buf += " " + line.strip()
        # update depth
        for ch in line:
            if ch=="{": depth+=1
            elif ch=="}": depth-=1
        if start is not None and re.search(r'\)\s*;', buf) and depth==d0 and depth==0:
            st=buf.strip()
            if st.endswith(";"): st=st[:-1].strip()
            mm = re.match(r'^([A-Za-z_][A-Za-z0-9_ \t\*]*?)\b(Xf[A-Za-z0-9_]*)\s*\((.*)\)$', st, re.S)
            if mm:
                entries.append({"ret":mm.group(1).strip(), "name":mm.group(2),
                                "params_raw":mm.group(3), "header":rel, "line":start})
            start=None; buf=""
        elif start is not None and ";" in buf and depth==0:
            # malformed / not a prototype
            start=None; buf=""
    # ---- doc blocks: map (header,line) -> params dir ----
    # gather per header: for each prototype find nearest preceding comment block
    rawlines = raw.split("\n")
    for e in entries:
        if e["header"]!=rel: continue
        # walk up collecting comment lines
        blk=[]; i=e["line"]-2
        while i>=0:
            s=rawlines[i].strip()
            if s.startswith("*/"): blk.append(s); i-=1; continue
            if s.startswith("*") or s.startswith("///") or s.startswith("//"):
                blk.append(s); i-=1; continue
            break
        doc="\n".join(reversed(blk))
        e["doc"]=doc
        dirs={}
        for dm in re.finditer(r'@param\s*\[\s*([^\]]*)\]\s*([A-Za-z_]\w*)', doc):
            dirs[dm.group(2)] = dm.group(1)
        e["dirs"]=dirs

# ---------------- 2. classify ----------------
# param type normalization
def param_type_and_name(p):
    p = p.strip()
    if not p: return (None,None)
    if p=="void": return (None,None)
    mm = re.match(r'^(.*?)([A-Za-z_]\w*)\s*(\[[^\]]*\])?$', p, re.S)
    if not mm: return (None,None)
    typ = " ".join(mm.group(1).split())
    name = mm.group(2)
    # "int32_t" alone (unnamed param) -> type=int32_t, name=None
    if typ=="":
        return (name, None)
    return (typ, name)

out_struct = {}   # struct name -> list of entry descriptors
for e in entries:
    if e["params_raw"].strip() in ("", "void"): continue
    for p in split_top(e["params_raw"]):
        typ, nm = param_type_and_name(p)
        if not typ or not nm: continue
        base = typ.replace("const","").strip()
        if not base.endswith("*"): continue
        styp = base[:-1].strip()
        if styp not in structs: continue
        d = e["dirs"].get(nm, "")
        dout = ("out" in d) or ("in,out" in d.replace(" ", "")) or d.replace(" ","")=="in,out"
        if not dout: continue
        ptrdepth = base.count("*")
        constness = "const" in typ
        kind = "OUT_STRUCT" if (ptrdepth==1 and not constness) else \
               ("VIEW_ONLY" if (ptrdepth==2 and constness) else
                ("OUT_OBJ_PTR2" if ptrdepth==2 else ("IN_CONST_PTR" if constness else "OTHER")))
        out_struct.setdefault(styp, []).append(
            {"entry": e["name"], "header": e["header"], "line": e["line"],
             "param": nm, "dir": d, "kind": kind, "ptrdepth": ptrdepth,
             "const": constness})

violations=[]; compliant=[]
for name, s in structs.items():
    if s["opaque"]: continue
    outs = out_struct.get(name, [])
    real = [o for o in outs if o["kind"]=="OUT_STRUCT"]
    if not real: continue
    s["out_entries"]=real
    (compliant if s["first"]=="structSize" else violations).append(s)

def key(s): return (s["header"], s["line"])
violations.sort(key=key); compliant.sort(key=key)

print("=== COUNTS ===")
print("headers:", len(headers))
print("struct typedefs:", len(structs), " opaque:", sum(1 for s in structs.values() if s["opaque"]))
print("entries parsed:", len(entries))
print("OUT_STRUCT structs (C1):", len(compliant)+len(violations))
print("  compliant (first==structSize):", len(compliant))
print("  VIOLATIONS (first!=structSize):", len(violations))
print()
print("=== VIOLATIONS ===")
for s in violations:
    ents="; ".join(f"{o['entry']}@{o['header']}:{o['line']}({o['dir']})" for o in s["out_entries"])
    print(f"{s['name']}|{s['header']}:{s['line']}|first={s['first']}|members={len(s['members'])}|{ents}")

json.dump({"violations":[{"name":s["name"],"header":s["header"],"line":s["line"],
    "first":s["first"],"members":s["members"],
    "outs":s["out_entries"]} for s in violations],
    "compliant":[s["name"] for s in compliant],
    "opaque":[s["name"] for s in structs.values() if s["opaque"]],
    "headers":len(headers),"entries":len(entries),
    "out_struct_total":len(compliant)+len(violations)},
    open(str(pathlib.Path(__file__).parent/"recount.json"),"w"), ensure_ascii=False, indent=1)
```

---

## 8. 交付自检

| 验收项 | 状态 |
|---|---|
| 本件存在且含 6 节（口径 / 逐条判定表 / 分档汇总 / 补法建议 / 风险+合批 / 与上游不一致） | ✅ |
| 判定表覆盖**全部**上游违例（39 行：38 仍违例 + 1 已闭合），**逐条**非抽样 | ✅ |
| 每个「有消费者」断言附**可复现 `文件:行`** | ✅（三类落点：src 真实定义 / 公共回调 typedef / 正本契约） |
| 未动 `include/**` `src/**` `tests/**` `tools/**` `CMakeLists.txt` | ✅ 见 §9 `git status` |
| 未动 `docs/DEFECTS/evidence/result_structsize_audit.md`（上游证据，只读） | ✅ |
| 未 `git add` / `commit` / `push` | ✅ |
| 数字全部附复现命令 | ✅（§1.2 十条） |
| 未跑全量构建 / 全量门禁 | ✅（只跑只读命令 + 临时副本树上的 `abi.py`/`abi_ptr.py`/`g++` 测量） |
| 临时产物落 `%TEMP%` 与 WSL `/tmp`，**未写共享 `build/`** | ✅ |

## 9. 与上游审计的关联

- 上游证据：`docs/DEFECTS/evidence/result_structsize_audit.md`（938 行 · **只读**）
- 纪律原文：`txt/XF/22_接口先行与头文件冻结计划.md` §2.1（行 37–56）· `txt/XF/21_架构决策记录.md` ADR-0017（行 838）
- 裁定：`docs/DEFECTS/D-10-dense-rulings.md` **裁定 182**（分档原则）· **裁定 185**（批 C 落地 ⇒ `XfFatigueResult` 已闭合）
- 本件是**裁定 182 登记在案的「另立批次」**的输入：**只做判定，不改公共头**。
