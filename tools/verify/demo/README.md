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
