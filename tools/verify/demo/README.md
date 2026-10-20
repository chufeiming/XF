# XF 端到端 demo（`tools/verify/demo/`）

> **目的**：用**真实运行**验证已落地实现的**可行性与正确性** —— 每个数字都对照
> **独立 oracle**（解析解 / 闭式特征值 / 契约自洽性），**不与实现自证**。
>
> **落位理由**：`tools/verify/` 是仓内既有的**验证工具区**（`run_l2.sh` / `hdrcheck.sh` /
> `syntaxcheck.sh`）⇒ demo 归此处 ⇒ **不新建顶层目录**。
> **不进主构建**：demo 是验证工具、不是库 ⇒ 不动任何 `CMakeLists.txt` ⇒ 编译产物落
> `build/demo/`（已 gitignored）⇒ 仓库根无可执行文件。

## 怎么跑

```bash
# L8 求解编排段（判定与诊断通道）
bash tools/verify/demo/run_demo_solver.sh

# L2 线性代数段（稀疏求解 / 特征值 / 预条件）—— 交稿后补
bash tools/verify/demo/run_demo_linalg.sh
```

两个脚本都会：**构建 → 跑第 1 遍 → 跑第 2 遍 → `cmp` 比对两次 stdout** ⇒ 结尾打印
`DETERMINISM: 两次运行 stdout 逐字节相同` ⇒ **确定性**是 demo 自带的一条判据。

## 编译旗串的来源

**不是手编的** —— 逐字取自 `build/dev/compile_commands.json` 里对应 `.cpp` 的条目
（`-std=c++20 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion
-Wcast-qual -Wcast-align -Wold-style-cast -Woverloaded-virtual -Wredundant-decls
-Wnon-virtual-dtor -Wnull-dereference -Wformat=2 -Wundef -Werror …`），
链接行取自 `build/dev/build.ninja` 的 `LINK_LIBRARIES`（`xf_tests_solver_*` 那组）。

---

## L8 段：求解编排与 fault 通道

### 判据与实测

| # | 验证什么 | 判据 | 实测 | 结论 |
|---|---|---|---|---|
| 1 | **建分析** | `XfAnalysis_Create` 返回 `XF_OK` | `rc=0(XF_OK)` · handle `0x0000100000000101`（domain=1 slot=1 gen=1） | ✅ |
| 2 | **加步 → 跑步** | 瞬态收敛步：`RunStep` 返 `XF_OK` 且 `result.outcome=XF_STEP_CONVERGED`、`converged=1` | `rc=0` · `outcome=1` · `incCount=2` · `tau=1` · `time=1` · `converged=1` | ✅ |
| 3 | **不收敛步**（真实路径：步内跨度 < 族默认 `dtMin`） | 返 `XF_OK`（**不收敛不是状态码**）且判定 = `XF_STEP_TERM_MININC` + 故障 `code=XF_CONV_F_ITER_LIMIT` | `rc=0` · `outcome=6(TERM_MININC)` · `incCount=1` · `tau=0.5` · `converged=0` · `fault code=13(ITER_LIMIT)` · `action=1(REDUCE_STEP)` · `residRatio=0.99949999995862981` | ✅ |
| 4 | **热族（模型病态）** | 动作 = `XF_ACT_FIX_MODEL`（**≠** 瞬态的 `REDUCE_STEP`） | `outcome=6` · `code=13` · `action=12(FIX_MODEL)` | ✅ |
| 5 | **未接入族（静力）** | 返 `XF_NOT_IMPLEMENTED`（**是「后端未接入」，不是「不收敛」**）· 出参**保持原值** · 故障槽**未写** | `rc=5(XF_NOT_IMPLEMENTED)` · result 全零 · 槽未写 | ✅ |
| 6 | **双视图同址性** | `XfSolver_AskVerdict(ctx)` 与 `XfSolver_AskFault(&ana)` 读到**同一份**故障 ⇒ 码**逐字相同**且**指针同址** | 三处故障均 `same_code=1 same_addr=1` | ✅ |
| 7 | **规则表真在跑**（09 篇 §7.4 rev2 的 **20 条**） | 对 21 个合成故障（覆盖 20 条 · 规则 13 两支）逐条喂 `XfSolver_NextAction` ⇒ 建议动作与 hint 文本**逐条相符** | `sweep cases=21 matched=21 mismatched=0` | ✅ |
| 8 | **稳定报告行** | `XfSolver_FaultText` 产出**自足**的报告文本 | 161 字符：「第 1 步第 1 增量第 2 次尝试第 1/1 次迭代：XF_CONV_F_ITER_LIMIT 残差比 9.99e-1/0.00e+0 超标，主导自由度 0 个，建议 XF_ACT_REDUCE_STEP」 | ✅ |
| 9 | **双通道真实存在**（Spectral） | 不收敛时**既返 `XF_LINALG_NO_CONVERGE`**（段语义正确 ⇒ 保留）**又写 ctx 槽** | `rc=131074(XF_LINALG_NO_CONVERGE)` **且同时写槽** | ✅ |
| 10 | **确定性** | 两次运行 stdout **逐字节相同** | `bytes=16838 cksum=2342285365` · `cmp` 无差异 | ✅ |

### 诚实边界（demo 自己打印在开头，不是事后补的）

1. **本 demo 验证的是「判定与诊断通道的真实贯通」，不是「物理求解的正确性」** ——
   L8 各族公共面**无场输入** ⇒ 族**不解方程** ⇒ 输出里的「收敛」是**执行性**判定
   （步长 / 迭代可行性 / 模型病态），**不是**物理收敛。
2. **[6] 的 sweep 是合成故障对象**（只喂纯函数）⇒ 用来**证明规则表在跑**，**不代表族能产生那些类别**。
3. **族通道实测只命中规则 17 与 14**（Transient/Heat/Spectral 的 `XF_CONV_F_ITER_LIMIT`
   与 Heat 的 `XF_CONV_F_ENERGY`）⇒ **其余 18 条规则在本仓 L8 族通道上不可达**（族侧能产生的
   故障类别有限）⇒ **如实报出**，不粉饰。
4. **编排层的数值失败码翻译分支（`IsNumericFailureCode`）在本仓公共 API 下不可达**
   ——编排层只用 `Defaults`（`modeNums=10` < 维数上限 3000）⇒ ⇒ **既未观察到
   `XF_LINALG_NO_CONVERGE` 从编排层外泄，也无法据此断言它不外泄** ⇒ **如实报出**；
   若要实锤该翻译分支，需另开**可注入族配置**的测试口（**属被测实现改动，本次未做**）。

---

## L2 段：稀疏求解 / 特征值 / 预条件

### 判据与实测（全部对照**独立 oracle**，不与实现自证）

> **oracle 的来源**：解 = **解析 sin 模态** `u(i,j)=sin(πi/(k+1))·sin(πj/(k+1))`（Poisson 齐次 Dirichlet
> 的离散解）· 残差 = **demo 自己另算**（**未采信实现回显**）· 特征值 = **闭式**
> `λ_pq = 4 − 2cos(pπ/(k+1)) − 2cos(qπ/(k+1))`（**天然独立 oracle**，不依赖任何参考实现）。

| # | 验证什么 | 判据（+ 来源） | k=24 实测 | k=48 实测 | 结论 |
|---|---|---|---|---|---|
| 1 | **稀疏直解**（`XF_DIRECT_LDLT`） | 最大绝对误差 ≤ **1e-9**（来源：双精度 Poisson 离散解舍入量级，cond₂≈254/973 ⇒ 前向误差≈cond·eps） | 误差 **1.443e-15** · 残差 **1.855e-14** | 误差 **8.216e-15** · 残差 **8.337e-14** | ✅ |
| 2 | **稀疏迭代解**（`XF_ITER_PCG`，无预条件） | 相对残差 ≤ **1e-10**（来源：双精度可分辨地板） | 单模态 **2** 步 · **5.378e-13**；多模态 **15** 步 · 7.226e-13 | 单模态 **5** 步 · 7.674e-13；多模态 **31** 步 · 8.551e-13 | ✅ |
| 3 | **特征值**（Lanczos） | 前 6 阶相对误差 ≤ **1e-8**（来源：Lanczos + Rayleigh-Ritz 理论精度） | `XF_OK` · converged=6/6 · 最大相对误差 **5.831e-14** | `XF_OK` · converged=6/6 · 最大相对误差 **2.126e-13** | ✅ |
| 4 | **AMG 预条件**（SA-AMG + PCG） | 迭代数与收敛因子**对照**无预条件 | 迭代 **11**（无预条件 15，**−26.7%**）· ρ 7.750e-02 vs 1.551e-01 | 迭代 **12**（无预条件 31，**−61.3%**）· ρ 9.291e-02 vs 4.080e-01 | ✅ |
| 5 | **跨规模** | AMG 迭代数**不随规模劣化** | **11** | **12** | ✅（预条件确实起作用） |
| 6 | **确定性** | 两次运行 stdout **逐字节相同** | ✅ | ✅ | ✅ |

**总计 18/18 判据达标**（含多档容差与多模态用例）。

### ⚠ demo 如实报出的一处「不可达」（不是缺陷，但必须记）

1. **1e-14 容差档数学上不可达** —— 由解析谱估 cond₂ 得残差地板 ≈ eps·cond₂ =
   **5.61e-14**（k=24）/ **2.16e-13**（k=48）⇒ **数学不可达，非内核故障** ⇒ 判据只用 1e-12 档。

⚠ **原第 1 条已过期并删除**（诚实边界只许随事实更新，不许保留过期条目充数）：原文写「k=48 的
`XfEigen_Solve` 返 `XF_LINALG_NO_CONVERGE`（收敛标志覆盖**全部 300 个请求对**，只有 66 个达
`tol=1e-10`）」—— 那是**旧口径**（`howMany` 同时决定「要几阶」与「子空间多大」）下的事实；
**裁定 116/119 修掉该耦合后**，本 demo 按真实需要填 `howMany=6` ⇒ **k=24 与 k=48 均返
`XF_OK` 且 converged=6/6** ⇒ 该条**不再成立** ⇒ **删改**。

### ✅ demo 曾暴露的**接口口径缺陷**——**已修复**（裁定 111 登记 → 裁定 116/119 修掉）

**原缺陷（裁定 111 登记，真实存在）**：实现侧 Krylov 维数是
`mCap = min(max(2·howMany, howMany+8), maxIter, n)` ⇒ `howMany` **同时**决定「要几阶」与
「子空间多大」⇒ **要 6 个特征值就必须请求 `howMany = 300`**（否则 `mCap = 14` ⇒ 前 6 阶相对
误差 **1.707000e+01**，实测完全错位）⇒ **接口参数与内部维数口径耦合** ⇒ 宿主无法只取 6 个。

**修复后（裁定 116 采纳「预算与请求解耦 + 收敛驱动停止」，裁定 119 验收）**：
- `howMany` 只决定「**要几阶**」；子空间**按需增长**（初始 64 维 ⇒ 2 倍递增 ⇒ 上限
  `min(maxIter, n)`）；**停止判据两道**：选中的对全达 tol **且** `npick ≥ howMany` **且**与
  上一阶段取值一致（谱序稳定 ⇒ 位置不错位）。
- 实测：k=24 `howMany=6` ⇒ `XF_OK` · 6/6 · **5.831e-14**；k=48 `howMany=6` ⇒ `XF_OK` · 6/6 ·
  **2.126e-13**（旧口径须填 300 ⇒ 18.320 s / 40 MiB）。
- ⚠ **代价如实登记**：k=48 拿到同样精度 **18.320 s → 77.505 s（4.2×）**、峰值 **40 → 76 MiB**
  ⇒ 旧口径的「66/300 + `NO_CONVERGE`」并不是更便宜 —— **它没交付宿主要的东西**。
- ⚠ **可迁移的教训**：实测 **m=128 时「残差 6/6 全绿」却交付错 17 倍的特征值** ⇒ **残差是逐对的、
  错位是跨对的** ⇒ 任何以「残差达标」为判据的停止判据都修不了它 ⇒ 凡「按位置取前 N 个」的
  特征类求解，停止判据**必须含跨阶段一致性**这一道。

### 诚实边界

- **场的构造走 L0 的 `XfField_BindData` + 自造句柄**（`XF_MAKE_HANDLE(1,slot,1)`）⇒ **原因**：
  L4 的 `XfField_Create` **仍是桩**（`XF_NOT_IMPLEMENTED`，且要求网格建出的 `XfDofMap`）⇒
  demo 不建网格 ⇒ 与 `tests/Unit/Core/TestFieldView.cpp`、`tests/Unit/Linalg/TestIter.cpp`
  **同款做法** ⇒ ⇒ **本 demo 不是「场层可用」的证据**。
- **迭代求解在 `Linalg/Iter.h`**（`XfIter_Solve`）⇒ `Sparse.h` 的 `XfMat_Solve` 对迭代族返
  `XF_NOT_IMPLEMENTED` ⇒ **不是**迭代入口。
- **本 demo 不覆盖 L4（Mesh）与 L5（Form）** ⇒ 那些层仍是桩。
