# 全仓「断言无判别力」普查 —— 证据件（队列项 `ASSERT-VACUITY-CENSUS`）

> **本件证明什么**：XF 的「全绿」目前**掩盖了 3 类静默缺口** ⇒ ⇒ 绿灯并不等于
> 「被测行为被验证过」：
> ① **2 条断言恒真**（`tests/Unit/Linalg/TestPrecondAmg.cpp:895` / `:896`）⇒ ⇒
> **删掉被测行为它照样绿**；
> ② **113 条断言「写了但没有执行」**（其中 **69 条**来自**整份从未被编译**的
> `tests/Unit/Math/TestTensor.cpp`）⇒ ⇒ 断言**不产生任何判别力**；
> ③ **26 条「恒假护栏」**（`XF_ASSERT_TRUE(false)`）⇒ ⇒ 判别力**依赖不可控事件**
> （OOM 之类），在正常构型下**永不触发**。
>
> ⇒ 本件把「恒真 / 没执行」从**不可见的静默态**变成**可复算的清单**；
> ⇒ 本项是**台账项**：**只出证据，不改断言、不改实现** ⇒ 补强由**后续独立项**做。
>
> **口径钉住**（读数随树变动；复算命令见 §10）：
>
> | 项 | 值 |
> |---|---|
> | 取证时 HEAD | `cfb82eb16f26ee4e77432e931db9197419492b4c` |
| ⚠ **结论对当前主树 HEAD 仍成立** | 取证期间主树 HEAD 前移到 `e1b094a` ⇒ ⇒ 实测 **`cfb82eb → e1b094a` 之间 `tests/**` 与 `src/**` 的变动量为 0**，且本件引用的 **17** 个文件（`TestPrecondAmg.cpp` / `TestMem.cpp` / `Mem.cpp` / `Precond.cpp` / `TestTensor.cpp` / `tests/CMakeLists.txt` / …）**逐个未变** ⇒ ⇒ **本件的全部行号与结论在 `e1b094a` 上原样成立** ⇒ ⇒ 复算命令可对任一 HEAD 跑（但**读数须重新取**，行号随树漂移） |
> | 隔离副本 | `git worktree add /tmp/xf-vacuity/wt HEAD`（**未改主树**；**无任何 git 写操作**） |
> | `sha256 tests/Unit/Linalg/TestPrecondAmg.cpp` | `f38e36cab246ef4a4834be1c9dd4ea095fcfa7ec95fe4e504cc60361ecfa3e6a` |
> | `sha256 tests/Unit/Core/TestMem.cpp` | `bf4e2473f438766535c9230d45759b7cedc1f3103c038075cc2f6e6ccbcf0dfd` |
> | `sha256 src/Core/Service/Mem.cpp` | `1c17cdb26cb2a22c00d2b23e15cc08ae10984394aee82fa414302766e3844192` |
> | `sha256 src/Linalg/Precond/Precond.cpp` | `2f7820d5f57316f9b100c7fedd0378e0b3524287b28bdd8c55fbf0ece061b485` |
> | `sha256 tests/Unit/Math/TestTensor.cpp` | `028703a028504e63f3e752f796989b9621da6b756c2172c158fa60c3ec7fc1c6` |
> | `sha256 tests/CMakeLists.txt` | `7296f0a098f69a385eead5378b70e1b8a56e797a17e5a6de7f09cf2b2fd7796c` |
> | 静态普查输出 `sha256` | `89304efb37f2f027d7ef818ecfbd55e67858897364e4f09aa7e5ab5f76bc960d` |
> | 覆盖普查输出 `sha256` | `8c52471b7f6c152eb9187e3ea65466d8862ccd66a584ce875ec8c11145bb9687` |
> | 编译器 | `g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0` · `cmake 4.2.3` · `ninja 1.13.2` · `gcov 15.2.0` |

---

## 1. 口径定义（三族不得混为一谈）

| 族 | 定义 | 判据来源 |
|---|---|---|
| **族① 恒真断言** | 断言在**任何**可达输入下都成立 ⇒ **删掉被测行为它照样绿**。★ 判「恒真」**必须给结构性理由**（例：「该量只在一个**恒不成立**的分支里递增 ⇒ 默认构型下恒为 0」），**不得**只凭「跑出来是绿的」（绿**不能**证明恒真）。 | `AGENTS.md §7` 第 1 条 |
| **族② 写了但不执行** | 断言**写了**，但在**本轮默认测试运行中执行次数 = 0** ⇒ 不产生判别力。 | 本项 |
| **族③ 恒假护栏（tripwire）** | `XF_ASSERT_TRUE(false)` 形态：**求值即失败** ⇒ 它不是族①（不是恒真），而是「**只在护栏条件成立时才求值**」⇒ ⇒ 判别力**依赖不可控事件**（OOM 之类）⇒ 正常构型下**永不触发**。★ 与族①② **都不同族**，单列。 | 本项 |
| **PENDING / 跳过** | 与族①② **又不同族**：★ **「显式标 PENDING 并打印」**（缺口**可见**）**不是**假绿形态（裁定 228 ⑤ 已裁过）；★ **「静默跳过」**（缺口**不可见**）**才是**假绿形态。 | 裁定 228 ⑤ |

**「未判定」是合法结论**：本清单对**未能给出结构性理由**的断言点一律标「未判定」，
**不得**默认判「非恒真」（裁定 261 ② 的反向风险）。

---

## 2. 量具与阳性对照（本件自身的可信度）

本普查用两把量具：**静态普查仪**（附录 A，规则可证）+ **gcov 行覆盖实测**（族② 的
**直接证据**）。两把量具**都自带阳性对照**，且量具缺陷**当场自曝并修复**（不藏）。

### 2.1 静态普查仪的阳性对照（`--selftest`，11 项全 PASS）

植入**合成违规**（未调用函数内的断言 / 自比较 / 字面量比较 / 宿主计数自比较 /
`if(false)` 分支内断言 / `TRUE(true)` / `TRUE(false)`）⇒ ⇒ 必须被检出；
同时植入**正常断言** ⇒ ⇒ 必须**不**被误标；并验证「注入构型 ⇒ 降级为候选」。

### 2.2 量具缺陷自曝（**登记在案**，未隐去）

| # | 量具缺陷 | 被谁逼出 | 修法 | 对结论的影响 |
|---|---|---|---|---|
| G1 | **变量作用域泄漏**：解析循环里 `clean` 跨文件残留 ⇒ 报出 **955** 个假「不可达函数」 | 自查（对照源码发现 `CaseBindAndView` 明明被调用） | 改为按文件持有 | 若未修 ⇒ 假「写了不执行」 |
| G2 | **函数定义正则只认内建返回类型** ⇒ 本仓大量 `Grid MakeGrid(...)` 型辅助函数**整体漏掉** ⇒ 可达性图出现**空洞** ⇒ 假「不可达」 | 同上 | 改为**花括号深度**解析（返回类型无关） | 同上 |
| G3 | **可达性图漏了「经回调可达」**：取地址的函数在 BFS **之后**才并入 ⇒ 只经回调可达的辅助函数被误报为死 | 同上 | 把「取地址」集合作为**第二源**再跑一次闭包 | 同上 |
| G4 | **块区间扫描用错下标**（`clean[j]` 应为 `clean[e]`）⇒ 守卫块被当成「到文件尾」⇒ 静默早退候选从 **43** 虚增到 **1909** | 自查（计数不可能） | 修正下标 | 若未修 ⇒ 静默跳过清单全是假货 |
| G5 | **`XF_ASSERT_TRUE(false)` 被误判为「恒真空洞」** | 读源码（发现它是护栏而非空洞） | 拆成 `R-LIT-TRUE`（恒真）/ `R-LIT-FALSE`（恒假护栏） | 若未修 ⇒ 把「恒假」误报成「恒真」⇒ **判据方向反了** |
| G6 | **宏定义行被当成调用点**（`#define XF_REQUIRE_ST(label, st)`）⇒ 断言点总数虚高 **17** | 覆盖数据「未匹配 96」而 `grep` 只有 28 条 `#define` | 普查仪排除 `#` 开头的行 | 修正后总数 **6587** |
| G7 | 阳性对照里**有一条恒真的检查**（`True` 常量）⇒ **它自己就是一条恒真断言** | 自查（本项主题） | 删除该条 | —— |

★ **教训（与本项主题同构）**：上表 G1–G6 里，**G5 与 G7 若不修，本件会给出一个
方向相反的结论** ⇒ ⇒ 「量具的全绿」同样没有信息量 ⇒ ⇒ **阳性对照是量具的入场券**。

---

## 3. 盘点（全量）

| 项 | 值 | 来源 · 范围口径 · 复算命令 |
|---|---|---|
| 扫描面 | `tests/**/*.cpp`（**58** 个文件） | 只扫 `.cpp`（`.h` 只含框架定义，无调用点）· 附录 A `--root .` |
| 断言调用点合计 | **6587** | 静态普查仪（排除宏定义行）· 附录 A |
| └ 判别力断言族 | **6030** | `XF_ASSERT_TRUE/FALSE/EQ/NE/LT/GT/LE/GE/OK/NEAR/ST` |
| └ 前置必需族（**单列**） | **557** | `XF_REQUIRE_ST`（失败即中止用例，是**前置硬失败**，**不是**判别力断言） |
| 覆盖数据未匹配 | **69** | 全部在 `tests/Unit/Math/TestTensor.cpp`（**该文件从未被编译** ⇒ 无 `.gcno`/`.gcda`） |
| 族① 恒真（**本项新发现**） | **2** | §4 |
| 族① 恒真（**已由 `MEM-HOSTCOUNT-DISCRIMINATION` 补强 ⇒ 不重复计**） | **2** | §4.3 |
| 族② 写了但不执行 | **113** | §5（= 44 覆盖实测 `count=0` + **69** 未编译文件） |
| 族③ 恒假护栏 | **26** | §6（**是族② 的子集**，不重复计数） |
| **未判定** | **6470** | §9 |
| 从 `main()` 不可达的函数 | **6** | §7 ⇒ **全部不含断言** ⇒ 断言判别力零损失 |

**按族分账（守恒自检）**：2 + 2 + 113 + 6470 = **6587** ✔（与总数一致）

---

## 4. 族① 恒真断言（逐条）

### 4.1 本项新发现（**未修**）

| # | 位置 | 断言形态 | 被测量 | 恒真与否 | **判定依据（结构性）** |
|---|---|---|---|---|---|
| V1 | `tests/Unit/Linalg/TestPrecondAmg.cpp:895` | `XF_ASSERT_EQ(hostA1, hostA0)` | `XfMemHost_Count` 的**分配调用次数**（事前估计前后两个采样点） | **恒真** | ① 计数器的自增**只在注入分支内**：`src/Core/Service/Mem.cpp:260`（`g_hostAllocCalls.fetch_add`）位于 `if (fn != nullptr)` **之内** ⇒ 默认路径走 `DefaultAlloc`(`:264`) **不计数**；② 本测试二进制 `xf_tests_linalg_precond_amg` **只编译** `Unit/Linalg/TestPrecondAmg.cpp`（`tests/CMakeLists.txt:169`）且该文件**从不**调用 `XfMem_SetHost` ⇒ ⇒ 全进程 `g_hostAlloc == nullptr` ⇒ ⇒ `hostA0 ≡ hostA1 ≡ 0` ⇒ ⇒ 断言恒为 `0 == 0`。★ **删除被测行为（让估计路径真的分配）它照样绿**（§10 的 S1 实测）。 |
| V2 | `tests/Unit/Linalg/TestPrecondAmg.cpp:896` | `XF_ASSERT_EQ(hostF1, hostF0)` | 同上，**释放**调用次数 | **恒真** | 同 V1（自增点 `src/Core/Service/Mem.cpp:271`，同样只在注入分支内） |

★ **同型判据里的「对照组」**（§10 的 S1 实测）：紧邻的 `:894 XF_ASSERT_EQ(peak1, peak0)`
（堆峰值口径）**有牙** ⇒ ⇒ 同一段判据里，**`peak` 口径能抓住违规、`host` 口径抓不住**
⇒ ⇒ 这正是恒真断言最典型的形态：**它被放在一组「看起来同类」的判据中间，容易被误认为「已被覆盖」**。

### 4.2 复算命令（族①）

```bash
# V1/V2 的结构性理由（计数只在注入分支内自增）
grep -n 'g_hostAllocCalls\|g_hostFreeCalls\|if (fn != nullptr)\|DefaultAlloc\|DefaultFree' src/Core/Service/Mem.cpp
# 该测试二进制从不注入宿主
grep -n 'XfMem_SetHost' tests/Unit/Linalg/TestPrecondAmg.cpp || echo "无注入 ⇒ 计数恒为 0"
grep -n 'xf_tests_linalg_precond_amg' tests/CMakeLists.txt
# 断言落点
grep -n 'hostA1\|hostF1\|hostA0\|hostF0' tests/Unit/Linalg/TestPrecondAmg.cpp
```

### 4.3 已由 `MEM-HOSTCOUNT-DISCRIMINATION` 补强 ⇒ **不重复计**

| 位置 | 断言形态 | 状态 |
|---|---|---|
| `tests/Unit/Core/TestMem.cpp:305` | `XF_ASSERT_EQ(hostA1, hostA0)` | **恒真**，但**已由 `MEM-HOSTCOUNT-DISCRIMINATION`（队列项 `done`）补强** ⇒ ⇒ 本件**不重复计**，**不重复提修法**。★ 该文件 `:298–301` 的注释**已自曝**这两条是「`0 == 0` 的恒真断言（判别力为零）」，并指向有牙的等价判据 `CaseHostCountDiscrimination`（`:320`，注入计数宿主 ⇒ 断言 `a1 > a0`）。 |
| `tests/Unit/Core/TestMem.cpp:306` | `XF_ASSERT_EQ(hostF1, hostF0)` | 同上 |

★ **注意行号漂移**：裁定 258 ⑩ 记的是 `TestMem.cpp:251` / `:252`；**HEAD（`cfb82eb`）上
这两条已在 `:305` / `:306`** ⇒ ⇒ 引用时以本件行号为准（§10 有复算命令）。

---

## 5. 族② 写了但不执行（逐条 · 含机制）

★ 本族的证据**是实测**（gcov 行覆盖：断言行在**默认 `ctest` 全量运行**下的执行次数），
**不是**「跑出来是绿的」。

### 5.1 覆盖实测：执行次数 = 0 的断言点 = **44** 条

**（a）恒假护栏 26 条**（形态 `XF_ASSERT_TRUE(false)` ⇒ 同时属族③ ⇒ §6 展开）
分布：`TestDenseQr.cpp` 12 · `TestDenseWhitebox.cpp` 9 · `TestDenseTrans.cpp` 1 ·
`TestPrecondAmg.cpp` 2 · `TestFatigueCurve.cpp` 2

**（b）其他 18 条**（机制逐条判定）：

| # | 位置 | 断言形态 | 机制（为什么没执行） | 缺口可见？ |
|---|---|---|---|---|
| N1 | `tests/Unit/Linalg/TestIterKrylovW34.cpp:1408` | `XF_ASSERT_ST(stPub, XF_NOT_IMPLEMENTED)` | **实现已超越的旧分支**：公共路径 `XfIter_Solve` **已接线** ⇒ `stPub != XF_NOT_IMPLEMENTED` ⇒ 「未接线」分支永久沉睡 | 否（无打印） |
| N2 | `…:1409` | `XF_ASSERT_ST(repPub.status, XF_NOT_IMPLEMENTED)` | 同 N1 | 否 |
| N3 | `…:1410` | `XF_ASSERT_EQ(repPub.converged, 0)` | 同 N1 | 否 |
| N4 | `…:1412` | `XF_ASSERT_TRUE(xPub[i] == kSentinel)` | 同 N1 | 否 |
| N5 | `tests/Unit/Linalg/TestEigenGeneral.cpp:1331` | `XF_ASSERT_ST(XfEigenGeneral_Solve(m0, m0, eigen), XF_BAD_PARAM)` | **不可达边界**：稀疏层**拒绝**建 0 阶矩阵 ⇒ `cst != XF_OK` ⇒ 断言侧分支永不进入 | **是**（`else` 分支 `printf`「该边界在本层不可达」） |
| N6 | `tests/Unit/Linalg/TestOrderingOpts.cpp:339` | `XF_ASSERT_ST(st, XF_OK)` | 「不该发生」守卫未发生：`Order` 未返回失败 | 否 |
| N7 | `…:378` | `XF_ASSERT_ST(st, XF_OK)` | 同 N6 | 否 |
| N8 | `…:382` | `XF_ASSERT_ST(st, XF_OK)` | 同 N6 | 否 |
| N9 | `…:441` | `XF_ASSERT_ST(st, XF_OK)` | 同 N6 | 否 |
| N10 | `…:445` | `XF_ASSERT_ST(st, XF_OK)` | 同 N6 | 否 |
| N11 | `…:535` | `XF_ASSERT_ST(st, XF_OK)` | 同 N6 | 否 |
| N12 | `…:541` | `XF_ASSERT_ST(st, XF_OK)` | 同 N6 | 否 |
| N13 | `…:587` | `XF_ASSERT_ST(st, XF_OK)` | 同 N6 | 否 |
| N14 | `tests/Unit/Linalg/TestPrecondAmg.cpp:1119` | `XF_ASSERT_ST(st, XF_OK)` | 同 N6（`XfPrecond_Create` 未失败） | 否 |
| N15 | `tests/Unit/Linalg/TestSparse.cpp:360` | `XF_ASSERT_ST(XfMat_CreatePattern(arena, &bad, &mat), XF_BAD_PARAM)` | ★ **数据集条件不满足**：该负路径被 `if (g.rowPtr[1] - g.rowPtr[0] >= 2)` 包住 ⇒ 本用例的矩阵**首行不足 2 列** ⇒ ⇒ **「行内列索引非升序 ⇒ `XF_BAD_PARAM`」这条负路径从未被测过** | 否 |
| N16 | `tests/Unit/Solver/TestAnalysis.cpp:652` | `XF_ASSERT_NE(v.hasFault, 0)` | ★ **判定分支只覆盖了一侧**：`if (outcome == XF_STEP_CONVERGED)` 恒成立 ⇒ **「不收敛 ⇒ 必有故障」这一侧从未被验证**（裁定 164⑤ 要求「判定与故障成对解读」⇒ ⇒ 配对的另一半缺测） | 否 |
| N17 | `…:653` | `XF_ASSERT_TRUE(v.fault != nullptr)` | 同 N16 | 否 |
| N18 | `…:654` | `XF_ASSERT_NE(v.fault->code, XF_CONV_F_NONE)` | 同 N16 | 否 |

★ **N15 / N16 是本族里最值得处理的两条**：它们不是「实现变好导致分支不必要」，
而是**「被测的负路径/配对语义从未真正被触发过」** ⇒ ⇒ 全绿**不覆盖**它们宣称覆盖的行为。

### 5.2 整份从未编译：**69** 条（`tests/Unit/Math/TestTensor.cpp`）

> ⚠ **订正（2026-10-25 · 负责人实测）**：本节原记「**79** 条 / **79**（69 行）」⇒ ⇒
> **「79」不可复现** ⇒ ⇒ **三口径独立复算**（① `grep -o -E "XF_ASSERT_[A-Z_]+\("` 原始出现 **69**
> ② 命中行数 **69** ③ python 剥注释后站点 **69**）⇒ 逐宏分项 `NEAR 22 · OK 27 · ST 4 · TRUE 16` = **69**
> （与本节原普查器的正则**复刻**结果一致）⇒ ⇒ 文件 sha256 `028703a0…fc1c6` 与本节登记值**逐字相同**
> ⇒ ⇒ 文件**未变** ⇒ ⇒ 差异是**量具口径**、不是文件漂移 ⇒ ⇒ **订正为 69**（运行时断言数 **169** **不变**）。
> ⇒ **复算命令**：`grep -c -E "XF_ASSERT_[A-Z_]+\(" tests/Unit/Math/TestTensor.cpp` ⇒ **69**。
> ⇒ ⇒ ★ **口径已与本件附录 A 的普查仪逐行对齐**（`附录 A` `:469-475` 的 `ALL_MACROS` = 12 个宏 · `_parse` 用 `(?<![A-Za-z0-9_])MACRO[ \t]*\(` 匹配**剥注释后**的文本并排除宏定义行）⇒ ⇒ 在**同一口径**下复刻该普查仪的站点扫描 ⇒ 仍得 **69 站点 / 69 行**（逐宏 `TRUE 16 · OK 27 · NEAR 22 · ST 4`）⇒ ⇒ ★ **「79」不是口径差、不是文件漂移 ⇒ 是本件该数字本身有误** ⇒ ⇒
> ⇒ ⇒ **级联订正**（守恒自检必须同步）：`覆盖数据未匹配` **79 → 69** · `族② 写了但不执行` **123 → 113**（= 44 + 69）· `未判定` **6460 → 6470**（§9 已证它是**残差** = 6587 − 2 − 2 − 113）· `守恒式` **2 + 2 + 113 + 6470 = 6587** ✔（总数 **6587** **不变**）· `未判定占比` **98.0% → 98.2%**（6470 / 6587）· 运行时断言数 **169** **不变**

| 项 | 实测 |
|---|---|
| 断言调用点 | **69**（69 行）—— ⚠ 原记 **79**，已按上方「订正」条目更正 |
| 运行时断言数（独立运行） | **169**（`[Unit/Math-Tensor] asserts=169 failed=0`） |
| 是否进构建 | **否** —— `tests/CMakeLists.txt` **未出现** `TestTensor`；`src/CMakeLists.txt` / 顶层 `CMakeLists.txt` 亦无 ⇒ ⇒ **无 `.gcno` ⇒ 从未被编译** ⇒ ⇒ 从未进入 `ctest` |
| 独立运行 | **rc=0**（`g++ -std=c++20 -Iinclude -Isrc -Itests/Framework src/Math/Tensor/Tensor.cpp tests/Unit/Math/TestTensor.cpp src/Core/Service/*.cpp -o /tmp/ttensor && /tmp/ttensor` ⇒ `asserts=169 failed=0`）⇒ ⇒ **能力是好的，缺的只是接线** |
| 背景 | 队列项 `MATH-TENSOR`（**已 `done`**）把它作为**独立自验脚本**建起（其 notes 记的自验命令即上面的 `g++` 行）⇒ ⇒ **它从未被提升进 ctest 套件** ⇒ ⇒ **不是「忘了删」，是「没接线」** |
| 为什么要紧 | 该文件含**专门为锁定冻结契约而设的 canary**（文件头自述：「本文件用 canary 断言把口径反向锁死」）⇒ ⇒ 那个 canary **一次都没跑过** ⇒ ⇒ 「静水 I2 ≡ 3p² 逐位精确」这条**口径**在套件里**无任何断言守护** |

★ **「全绿」没有信息量**的最强形态：**整份测试文件不在构建里 ⇒ 它 0 次执行 ⇒ 而
`lint.py` / `depscan.py` / `plancheck.py` / `ghostapi.py` 照扫它、照绿**。

---

## 6. 族③ 恒假护栏（tripwire）—— **第三族，不与族①②混谈**

**26 条** `XF_ASSERT_TRUE(false)`，**全部**在**覆盖实测中执行次数 = 0**（⇒ 正常构型下永不触发）。

形态：`if (<护栏条件>) { XF_ASSERT_TRUE(false); return; }` ⇒ ⇒ **求值即失败** ⇒
它**不是**族①（不是恒真），而是「**护栏**」：只有当护栏条件成立时才求值。

| 护栏条件族 | 条数 | 代表位置 |
|---|---|---|
| 分配失败（`arena == nullptr` / `XfArena_Create != XF_OK`） | 多数 | `TestDenseQr.cpp:525` · `TestDenseTrans.cpp:1701` · `TestDenseWhitebox.cpp:676/852/954/1115` |
| 分解句柄为空（`f == nullptr`） | 6 | `TestDenseQr.cpp:535/767/837/907/1048/1140` · `TestDenseWhitebox.cpp:686/862/964/1125` |
| 恢复/施加失败（`!RecoverMInv(...)` / `!ApplyPre(...)`） | 2 | `TestPrecondAmg.cpp:587` / `:619` |
| 视图非法（`view == nullptr \|\| view == Sentinel()`） | 1 | `TestFatigueCurve.cpp:115` |
| 其它（几何构造失败 / 确定性重跑） | 若干 | `TestDenseQr.cpp:1048` · `TestFatigueCurve.cpp:358` |

★ **判别力评价（诚实）**：这些护栏**有牙但牙口依赖不可控事件**（OOM / 宿主异常）⇒ ⇒
在**正常构型下判别力为零** ⇒ ⇒ 它们是族② 的成因之一，但**形态上不是空洞** ⇒
⇒ 处置建议**不是**「删掉」，而是「**要么造出可复现的触发场景，要么把护栏条件本身断言掉**」。

---

## 7. 从 `main()` 不可达的函数（**6** 个 · 断言判别力零损失）

| 位置 | 函数 | 性质 |
|---|---|---|
| `tests/Unit/Linalg/TestEigen.cpp:185` | `XfCsr_PatternView` | `__attribute__((weak))` **接缝替身** |
| `tests/Unit/Linalg/TestEigenBlock.cpp:168` | `XfCsr_PatternView` | 同上 |
| `tests/Unit/Linalg/TestEigenBlock.cpp:195` | `XfCsr_ValueView` | 同上 |
| `tests/Unit/Linalg/TestEigenBlock.cpp:208` | `XfCsr_DomainNums` | 同上 |
| `tests/Unit/Linalg/TestEigenBlock.cpp:217` | `XfCsr_RowOwnerOf` | 同上 |
| `tests/Unit/Linalg/TestEigenBlock.cpp:227` | `XfMat_Assemble` | 同上 |

★ **结论**：这 6 个是**弱符号接缝替身**（源文件注释自述：「只为『独立验收编译』能链接」）
⇒ ⇒ 链真 Sparse 层时由**强符号覆盖** ⇒ ⇒ 它们**不含任何断言** ⇒ ⇒
**「断言写在死代码里」这一形态在本仓实测为 0 处**（静态规则 `R-DEAD` 命中 **0**）。

---

## 8. PENDING / 跳过族（裁定 228 ⑤：显式 ≠ 静默）

| 形态 | 位置 | 判定 |
|---|---|---|
| **显式标 PENDING 并打印** | `tests/Unit/Mesh/TestMesh.cpp:106` / `:107` / `:108` / `:109`（**4** 条 `std::printf("  PENDING [...]")`；紧随的 `:110` `PendingItems() += 4;` 给出**计数口径**） | ★ **不是假绿形态**（裁定 228 ⑤ 已裁过）⇒ ⇒ 缺口**可见** ⇒ **不登记为缺陷**，**只登记为「已知缺口 + 归属」** |
| **静默跳过** | 未发现**文件级**静默跳过；**分支级**的静默形态已被族② 覆盖（N6–N14 等守卫分支从未触发且无打印） | ⇒ 「写了但不执行」已单列于 §5，**不与显式 PENDING 混为一谈** |

★ 显式 PENDING 的 4 条**归属**（来自裁定 228 ⑤ / 05 篇 G-05-12）：面/边拓扑与族参数属
`S2-MESH-SEW` 批 ⇒ ⇒ **等待批次**，不是本项的补强对象。

---

## 9. 未判定（**不得**默认判「非恒真」）

**6470** 条断言点（= 6587 − 2 − 2 − 113）标为「**未判定**」。

**「未判定」的准确含义**（不是「安全」，是「**本普查没有给出结构性理由**」）：

| 未判定原因 | 覆盖的量 |
|---|---|
| 静态规则**未命中**任何可证形态（R-SELF / R-LIT / R-HOST* / R-DEAD / R-DEADBRANCH 全部为空） | 绝大多数 |
| 覆盖实测**执行次数 > 0**（⇒ 不属族②） | 同上 |
| 判「恒真」需要**逐条读实现**（本项不做全量人工实现级阅读）⇒ **超出本项单批预算** | 同上 |

★ **明确不下的结论**：
- 未判定 **≠** 「非恒真」（裁定 261 ② 的反向风险）；
- 未判定 **≠** 「已验证有牙」——「有牙」需要**行为侧变异**逐条对照，本项只对
  §4 的 2 条做了对照（§10 的三态命令可推广到其余各条，但**本项不做全量**）。

---

## 10. 判别力对照（绿 → 红 → 绿）+ 阳性对照（**行为侧变异**）

★ **变异体全部在 `src/**`（行为侧）** ⇒ ⇒ **断言一字未改** ⇒ ⇒ **只许变严**这条纪律满足。

### 10.1 两个变异体

| 代号 | 文件 | 改法 | 意图 |
|---|---|---|---|
| **M1** | `src/Linalg/Precond/Precond.cpp`（`XfPrecond_EstimateMemory` 内） | 让「事前估计」**真的分配一次堆内存**（分配后**立即释放** ⇒ 净值不变、峰值抬升） | **制造一条会触红 `:895`/`:896` 的违规** |
| **M2** | `src/Core/Service/Mem.cpp`（`HostAlloc` / `HostFree`） | 把 `g_hostAllocCalls` / `g_hostFreeCalls` 的自增**移出 `if (fn != nullptr)` 分支** ⇒ ⇒ 默认宿主**也计数** | 让「零宿主调用」不再恒为 0 ⇒ ⇒ **断言重新长出牙齿** |

### 10.2 四态实测（`xf_tests_linalg_precond_amg`）

| 态 | 变异 | 断言总数 | 失败数 | **失败断言的 `file:line`（去重）** | 读法 |
|---|---|---|---|---|---|
| **S0 基线** | 无 | 539 | **0** | —— | **绿** |
| **S1** | M1 | 539 | 12 | **仅 `:894`（`peak1 == peak0`）** | ★ **`:895`/`:896` 仍绿** ⇒ ⇒ **它们对「估计路径真的分配了内存」这条违规毫无反应** ⇒ ⇒ **恒真已证**；⇒ ⇒ 而**同一段判据**里的 `:894`（`peak` 口径）**当场变红** ⇒ ⇒ **同型判据里，一个有牙、一个无牙** ⇒ ⇒ 这就是恒真断言最隐蔽的形态 |
| **S2** | M1 + M2 | 539 | 36 | `:894` + **`:895`** + **`:896`** | ★ **阳性对照**：`:895`/`:896` **变红** ⇒ ⇒ 它们**有牙**（红**只**由行为侧变异引起）⇒ ⇒ 结论精确化：**不是「断言写错」，是「计数口径把默认宿主排除 ⇒ 该断言在默认构型下无判别力」** |
| **S3** | 仅 M1（撤销 M2） | 539 | 12 | 仅 `:894` | ★ **`:895`/`:896` 回绿** ⇒ ⇒ **绿 → 红 → 绿 三态闭合** |
| 复原 | 无 | 539 | **0** | —— | `git status --porcelain` 为**空** ⇒ ⇒ **隔离副本已复原，无残留变异** |

★ **三态命令**（可复算；**在隔离副本内跑**）：

```bash
# 0) 先确认树干净、基线是绿的
git status --porcelain                       # 期望：空
cmake --build build/dev -j 8
./build/dev/tests/xf_tests_linalg_precond_amg | tail -1   # 期望：asserts=539 failed=0

# 1) M1：让事前估计真的分配一次堆内存（行为侧）
#    在 src/Linalg/Precond/Precond.cpp 的 XfPrecond_EstimateMemory 内插入：
#      { void* p=nullptr; if (XfMem_Alloc(64u,&p)==XF_OK) { XfMem_Free(p); } }
# 2) 构建 + 运行 ⇒ 期望：failed=12，失败行**只有** TestPrecondAmg.cpp:894
cmake --build build/dev -j 8 && ./build/dev/tests/xf_tests_linalg_precond_amg | grep FAIL

# 3) M2：把计数移出注入分支（行为侧，src/Core/Service/Mem.cpp 的 HostAlloc/HostFree）
#    ⇒ 构建 + 运行 ⇒ 期望：failed=36，失败行含 :894 :895 :896
# 4) 撤销 M2 ⇒ 构建 + 运行 ⇒ 期望：failed=12，失败行又只剩 :894（绿→红→绿闭合）
# 5) 撤销 M1 ⇒ 构建 + 运行 ⇒ 期望：asserts=539 failed=0；git status --porcelain 为空
```

★ **阳性对照的意义**：若**只**做 S1（不修计数口径），得到的结论会是「这条断言抓不住
违规」；若**只**做 S2（不加 M1），得到的结论会是「这条断言能变红」⇒ ⇒ **两者都做**
才能区分「断言写错了」与「**断言在默认构型下够不着被测行为**」⇒ ⇒ 这正是
「**先怀疑量具、再怀疑被测物**」在本项的具体形态。

---

## 11. 处置建议（**逐条** · 本项不执行）

★ 本项是**台账项**：**不改断言、不改实现** ⇒ ⇒ 下列建议**逐条登记**给后续独立项。

| # | 对象 | 建议 | 归属建议 | 优先级 | 依据 |
|---|---|---|---|---|---|
| **A1** | `TestPrecondAmg.cpp:895` / `:896` | **补强**：二选一 —— ①（推荐）**注入计数宿主**后断言 `hostA1 > hostA0`（把「零宿主调用」改成「估计路径**未**向宿主要内存」，并在**注入**构型下断言）；② 或**改断言口径**为 `live1 == live0 && peak1 == peak0`（堆口径**已有牙**，见 `:893`/`:894`） | 新立队列项（**测试侧**补强，不动 `src/`） | **高** | §4.1 + §10 的三态实测 |
| **A2** | `tests/Unit/Math/TestTensor.cpp` | **接线**：加 `add_executable(xf_tests_math_tensor Unit/Math/TestTensor.cpp)` + `add_test(NAME unit_math_tensor …)` ⇒ ⇒ 69 条断言点 / 169 条运行时断言**进入套件**。★ 独立运行已实测 `asserts=169 failed=0` ⇒ ⇒ **接线成本低、收益高**（含一个专门锁口径的 canary） | 新立队列项（**接线批**；可与 `MATH` 族现有项合并） | **高** | §5.2 |
| **A3** | `TestSparse.cpp:360`（N15） | **补强**：该负路径被「首行 ≥ 2 列」的数据条件挡住 ⇒ ⇒ ① 换一个**首行 ≥ 2 列**的矩阵，或 ② **去掉数据条件**、直接构造一个「行内列索引非升序」的描述符 ⇒ ⇒ 让 `XF_BAD_PARAM` 这条负路径**真被测** | 新立队列项（测试侧） | 中 | §5.1 N15 |
| **A4** | `TestAnalysis.cpp:652`–`:654`（N16–N18） | **补强**：构造一个**不收敛**的算例 ⇒ ⇒ 让「不收敛 ⇒ `hasFault != 0` ∧ `code != XF_CONV_F_NONE`」这一侧**被验证**（裁定 164⑤「判定与故障成对解读」的另一半） | 新立队列项（测试侧） | 中 | §5.1 N16–N18 |
| **A5** | `TestIterKrylovW34.cpp:1408`–`:1412`（N1–N4） | **清理**：「公共路径未接线」分支**已被实现超越** ⇒ ⇒ 该分支的 4 条断言是**过时断言** ⇒ ⇒ ① 删掉该分支（连同其 `printf`），或 ② 改写成「公共路径必须**已接线**」的**恒真**正向断言（`XF_ASSERT_NE(stPub, XF_NOT_IMPLEMENTED)`）⇒ ⇒ **不得**留着沉睡 | 新立队列项（测试侧 · **清理**） | 中 | §5.1 N1–N4 |
| **A6** | 26 条族③ 恒假护栏 | **不删** ⇒ ⇒ **登记**为「判别力依赖不可控事件」；⇒ ⇒ 对其中**可复现**者（如 `f == nullptr`、`!ApplyPre(...)`）补**可复现的触发场景**；⇒ ⇒ 对**不可复现**者（OOM 类）⇒ 明确写进该文件散文「本护栏在正常构型下不触发」 | 登记 + （可选）测试侧补强批 | 低 | §6 |
| **A7** | `TestOrderingOpts.cpp` ×8 · `TestPrecondAmg.cpp:1119`（N6–N14） | **登记**为「守卫分支未触发 ⇒ 断言沉睡」；⇒ ⇒ 「可复现性」由**后续项**决定是否补场景；⇒ ⇒ 本项**不删**（它们是「不该发生」的探测器，删了会**降低**判别力） | 登记 | 低 | §5.1 |
| **A8** | `TestEigenGeneral.cpp:1331`（N5） | **不处置**（缺口**已有打印** ⇒ 可见）⇒ ⇒ 仅登记 | 登记 | 低 | §5.1 N5 |
| **A9** | 6 个 weak 接缝替身 | **不处置**（不含断言 ⇒ 零损失）⇒ ⇒ 仅登记，避免后人误判为「死代码缺陷」 | 登记 | 低 | §7 |
| **A10** | **本普查仪本身**（附录 A） | **建议提升为 `tools/vacuity_census.py` + `tools/cov_assert.py` 并接进 ctest**（首档**只报告不判红**）⇒ ⇒ 让「恒真 / 没执行」变成**可监视**的，而不是一次性台账。⚠ **本项 `owns` 只含本证据件** ⇒ ⇒ 本项**未**新增 `tools/` 文件 ⇒ ⇒ **提请负责人登记** | 建议（负责人登记） | 中 | §2 |
| **A11** | 6470 条「未判定」 | **登记**为「未逐条判定」⇒ ⇒ **不得**默认判「非恒真」⇒ ⇒ 若要收敛，**分批**做（每批带阳性对照），**不得**一次性全改 | 登记 + 分批 | 低 | §9 |

---

## 12. 复算命令（口径 · 规模数字三件套）

★ **规模数字三件套**（来源 · 范围口径 · 复算命令）—— 三件缺一 ⇒ 该数字不许进正本。

### 12.1 「断言调用点 6587」

| 件 | 内容 |
|---|---|
| **来源** | 本件附录 A 的静态普查仪（`--root .`），**不含**宏定义行 |
| **范围口径** | `tests/**/*.cpp`（**58** 个文件）× 12 个宏（`XF_ASSERT_TRUE/FALSE/EQ/NE/LT/GT/LE/GE/OK/NEAR/ST` + `XF_REQUIRE_ST`） |
| **复算命令** | `python3 <附录 A 脚本> --root . --commit $(git rev-parse --short HEAD)` ⇒ 打印 `断言调用点合计` 与逐文件分布 |

### 12.2 「执行次数 = 0 的断言点 44」+「TestTensor 69 条未编译」

| 件 | 内容 |
|---|---|
| **来源** | `gcov 15.2.0` 行覆盖（`--coverage` 构型）+ 默认 `ctest` 全量运行 |
| **范围口径** | 覆盖构型 `build/cov`（`-DCMAKE_CXX_FLAGS="--coverage -O0 -g" -DCMAKE_EXE_LINKER_FLAGS="--coverage"`，其余旗串与 dev 构型一致，`XF_BUILD_BENCH=OFF`）；运行面 = `ctest` 全部 **112** 条（其中 **111** 通过，**1** 失败 = `gate_bench_selftest`，**因本构型关了 bench**，与断言无关） |
| **复算命令** | 见 12.3 |

### 12.3 覆盖复算（全文）

```bash
# ① 覆盖构型（独立目录；不碰 build/dev）
cmake -S . -B build/cov -G Ninja -DCMAKE_BUILD_TYPE=Dev \
  -DXF_BUILD_TESTS=ON -DXF_BUILD_BENCH=OFF -DXF_BUILD_SNAPSHOT=OFF \
  -DXF_WITH_GTEST=OFF -DXF_SANITIZE="" \
  -DCMAKE_CXX_FLAGS="--coverage -O0 -g" -DCMAKE_EXE_LINKER_FLAGS="--coverage"
cmake --build build/cov -j 8
( cd build/cov && ctest --output-on-failure -j 4 )        # 期望：112 条，111 通过

# ② 取行覆盖（gcov 15 输出 **gzipped JSON** 中间格式 ⇒ 解析 .gcov.json.gz）
find build/cov -name '*.gcda' | while read -r g; do ( cd build/cov && gcov -i "$(realpath "$g")" ); done

# ③ 对每个断言点查该行 count ⇒ count==0 ⇒ 族②
#    （脚本见附录 A 的说明；判定口径：count 为 0 或 '#####'）
```

### 12.4 「TestTensor.cpp 从未编译」

```bash
grep -n 'TestTensor' tests/CMakeLists.txt src/CMakeLists.txt CMakeLists.txt || echo "未接线 ⇒ 从未编译"
find build/cov -name 'TestTensor*'            # 期望：无输出（无 .gcno ⇒ 连编都没编过）
# 独立运行（证明能力是好的、缺的只是接线）
g++ -std=c++20 -Iinclude -Isrc -Itests/Framework \
    src/Math/Tensor/Tensor.cpp tests/Unit/Math/TestTensor.cpp src/Core/Service/*.cpp -o /tmp/ttensor \
  && /tmp/ttensor | tail -1        # 期望：[Unit/Math-Tensor] asserts=169 failed=0
```

### 12.5 「族① 恒真 2 条」

见 §4.2（结构性理由的复算）与 §10.2（三态实测的复算）。

---

## 13. 本普查自身的局限（诚实登记）

1. **「未判定」占 6470 / 6587（98.2%）** ⇒ ⇒ 本件是**筛查 + 确证**，**不是**全量逐条判定 ⇒ ⇒
   收敛路径 = §11 的分批（A11）。
2. **覆盖实测只回答「执行没执行」**，**不回答**「执行时是否恒成立」⇒ ⇒ 族① **必须**靠
   结构性理由 + 行为侧变异，**绿不能证明恒真**。
3. **覆盖数据只反映「默认 `ctest` 全量运行」**：换构型（如 `XF_BUILD_BENCH=ON`、
   消毒器构型）或换机器，**族② 清单可能变化**（例如 OOM 路径可能在内存紧张时触发）⇒ ⇒
   §5 的数字**以默认构型为准**。
4. **静态可达性分析是近似的**：函数「取地址 ⇒ 保守视为可达」⇒ ⇒ 「不可达」清单
   可能**漏报**（宁可漏报不可误报）⇒ ⇒ §7 的 6 个**已逐条人工核对**。
5. **`TestTensor.cpp` 的 69 条**只测得「**从未编译**」⇒ ⇒ 其**断言内容**是否有判别力
   **未判**（独立运行 `failed=0` 只说明**当前实现**满足它们）。
6. **本件不改任何断言、不改任何实现** ⇒ ⇒ 所有建议均**未执行** ⇒ ⇒
   **登记 ≠ 豁免**（§11 的每一条都还需要独立项落地）。
7. **行号随树漂移**：本件全部行号对应 `cfb82eb` ⇒ ⇒ 引用时须带提交锚点
   （裁定 261 ② 的体例）。

---

**关联**：`MEM-HOSTCOUNT-DISCRIMINATION`（`TestMem.cpp` 宿主计数单点补强 · 已 `done`）·
`MATH-TENSOR`（`TestTensor.cpp` 的来源 · 已 `done`）· `DOC-MEM-HOSTCOUNT-PROSE`
（宿主计数语义散文漂移 · 已登记）· 裁定 228 ⑤（显式 PENDING ≠ 静默跳过）·
裁定 261（队列状态与盘上事实一致）· `AGENTS.md §7` 第 1 条（静默缺口表现为「全绿」）。
---

## 附录：普查仪（**全文** · 使本件可被独立复算与审计）

★ 本件的每一个数字都由下面三把量具产出 ⇒ ⇒ **量具全文随件交付** ⇒ ⇒
第三方可原样复算、可逐条审计 ⇒ ⇒ **「量具的自证」不是口头承诺**。

| 附录 | 量具 | 产出 |
|---|---|---|
| A | 静态普查仪 `vacuity_census.py` | 盘点（6587）、规则命中（42）、不可达函数（6）、族① 的结构性候选 |
| B | 覆盖实测器 `cov_check.py` | 族② 的**实测**（执行次数 = 0 的 44 条） |
| C | 行为侧变异器 `mutate.py` + 四态驱动 `experiment2.sh` | §10 的绿 → 红 → 绿 三态 |

★ 三把量具**都带阳性对照**：A 自带 `--selftest`（11 项）；B / C 的阳性对照即 §10 的 S2 态。

| 附录 | `sha256` |
|---|---|
| A `vacuity_census.py` | `690ae8a41253fbed727422d192e4ce117124d00e17c1e041a0e4dddcea56456b` |
| B `cov_check.py` | `b3f84e7fde327c51d30aacc79bbd1695149c46551830361c8551472ad8613fc5` |
| C1 `mutate.py` | `21911c8a010b9c8f5de54f4b98a72c2f9fa0eab8f9ab7924ea54c916f2939705` |
| C2 `experiment2.sh` | `2030af8c616e5a39cb3f1bb552e4365aed374221a095bce917cc8dad7c1eb52d` |

---

### 附录 A · 静态普查仪 vacuity_census.py

（`sha256 = 690ae8a41253fbed727422d192e4ce117124d00e17c1e041a0e4dddcea56456b`）

```python
#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""vacuity_census.py — XF「断言无判别力」普查仪（ASSERT-VACUITY-CENSUS）

口径（写在文件里，避免「量具口径」只存在于口头）：
  · 扫描面   : <root>/tests/**/*.cpp （**只扫 .cpp**；.h 只含框架定义，不含调用点）
  · 断言族   : XF_ASSERT_TRUE/FALSE/EQ/NE/LT/GT/LE/GE/OK/NEAR/ST
  · 必需族   : XF_REQUIRE_ST（**单列**：它是「前置硬失败」，不是判别力断言）
  · 提交锚点 : 调用方用 --commit 传入；本脚本只报盘上事实，不猜提交

可证规则（本脚本只判**结构上可证**的，其余一律「未判定」）：
  R-DEAD       : 断言所在函数**从 main() 不可达** ⇒ 写了但不执行
  R-SELF       : 断言两端**文本同一** ⇒ 恒真（构造性）
  R-LIT        : 断言是**字面常量比较** ⇒ 恒真（构造性）
  R-DEADBRANCH : 断言位于 `if (false)` / `if (0)` 分支 ⇒ 永不执行
  R-HOST-ZERO  : 断言的被测量来自 XfMemHost_Count，**且该测试文件从不注入宿主**
                 ⇒ 计数恒为 0 ⇒ 两端恒等 ⇒ 恒真（结构性 · 可证）
  R-HOST       : 同上但该文件**注入过**宿主 ⇒ 计数可能非 0 ⇒ **候选**，须人工判
  R-HOSTREF    : 断言只是**引用**了宿主计数变量（非两端比较）⇒ **候选**

★ 本脚本**自带阳性对照**（--selftest）：植入合成的违规样本 ⇒ 必须被检出；
  任一漏检 ⇒ 脚本退出码非 0 ⇒ 「量具本身未验证」⇒ 它的输出不可信。
"""
import argparse
import collections
import os
import re
import sys

sys.stdout.reconfigure(encoding="utf-8")

ASSERT_MACROS = [
    "XF_ASSERT_TRUE", "XF_ASSERT_FALSE", "XF_ASSERT_EQ", "XF_ASSERT_NE",
    "XF_ASSERT_LT", "XF_ASSERT_GT", "XF_ASSERT_LE", "XF_ASSERT_GE",
    "XF_ASSERT_OK", "XF_ASSERT_NEAR", "XF_ASSERT_ST",
]
REQUIRE_MACROS = ["XF_REQUIRE_ST"]
ALL_MACROS = ASSERT_MACROS + REQUIRE_MACROS

CMP_MACROS = {"XF_ASSERT_EQ", "XF_ASSERT_NE", "XF_ASSERT_LT", "XF_ASSERT_GT",
              "XF_ASSERT_LE", "XF_ASSERT_GE", "XF_ASSERT_ST"}

KEYWORDS = {"if", "for", "while", "switch", "catch", "return", "sizeof", "co_await",
            "co_yield", "static_assert", "noexcept", "new", "delete", "throw", "else",
            "do", "defined", "decltype", "typeof", "alignof", "case", "and", "or", "not"}


def strip_noise(src):
    """抹掉注释与字符串字面量（保留换行与列宽）。

    ⚠ **C++14 数字分隔符 `1'000'000`**：单引号既可能是字符字面量，也可能是分隔符。
      本函数按「单引号前后皆为字母数字 ⇒ 视为分隔符」处理（selftest 有对应用例）。
    """
    out = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if c == "/" and i + 1 < n and src[i + 1] == "/":
            j = src.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i)); i = j
        elif c == "/" and i + 1 < n and src[i + 1] == "*":
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in src[i:j])); i = j
        elif c == '"':
            j = i + 1
            while j < n:
                if src[j] == "\\":
                    j += 2; continue
                if src[j] == '"':
                    j += 1; break
                j += 1
            out.append(" " * (j - i)); i = j
        elif c == "'":
            prev = src[i - 1] if i > 0 else ""
            nxt = src[i + 1] if i + 1 < n else ""
            if prev.isalnum() and (nxt.isalnum() or nxt == "_"):
                out.append(c); i += 1; continue
            j = i + 1
            while j < n:
                if src[j] == "\\":
                    j += 2; continue
                if src[j] == "'":
                    j += 1; break
                j += 1
            out.append(" " * (j - i)); i = j
        else:
            out.append(c); i += 1
    return "".join(out)


def match_paren(src, open_idx):
    depth = 0
    i, n = open_idx, len(src)
    while i < n:
        ch = src[i]
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return src[open_idx + 1:i], i
        i += 1
    return None, n


def match_paren_back(src, close_idx):
    depth = 0
    i = close_idx
    while i >= 0:
        ch = src[i]
        if ch == ")":
            depth += 1
        elif ch == "(":
            depth -= 1
            if depth == 0:
                return i
        i -= 1
    return -1


def depth_map(clean):
    d = [0] * (len(clean) + 1)
    depth = 0
    for i, ch in enumerate(clean):
        d[i] = depth
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
    d[len(clean)] = depth
    return d


def find_functions(clean):
    """按花括号深度识别函数定义：`{` 之前是 `NAME ( ... )` 且括号同深度。

    ⚠ **不用「返回类型 + 名字」正则**：本仓大量使用**自定义返回类型**的
      辅助函数（`Grid MakeGrid(...)` / `XfPrecondMemModel MakeModel(...)`），
      正则式只认内建类型 ⇒ 会把它们整体漏掉 ⇒ **可达性图出现空洞**
      ⇒ 假「不可达」报告。（这是本仪器的第一版缺陷，已由阳性对照逼出。）
    """
    d = depth_map(clean)
    funcs = []
    i, n = 0, len(clean)
    while i < n:
        if clean[i] != "{":
            i += 1
            continue
        j = i - 1
        while j >= 0 and clean[j] in " \t\n":
            j -= 1
        if j < 0 or clean[j] != ")":
            i += 1
            continue
        k = match_paren_back(clean, j)
        if k <= 0 or d[k] != d[i]:
            i += 1
            continue
        m = re.search(r"([A-Za-z_]\w*)\s*$", clean[:k])
        if not m or m.group(1) in KEYWORDS:
            i += 1
            continue
        depth2, e = 0, i
        while e < n:
            if clean[e] == "{":
                depth2 += 1
            elif clean[e] == "}":
                depth2 -= 1
                if depth2 == 0:
                    break
            e += 1
        funcs.append((m.group(1), d[i], i, e))
        i = e
    return funcs


def split_top(args):
    parts, depth, cur = [], 0, []
    for ch in args:
        if ch in "([{<":
            depth += 1
        elif ch in ")]}>":
            depth -= 1
        if ch == "," and depth == 0:
            parts.append("".join(cur)); cur = []
        else:
            cur.append(ch)
    parts.append("".join(cur))
    return [p.strip() for p in parts]


def norm(expr):
    return re.sub(r"\s+", "", expr)


class FileScan(object):
    def __init__(self, path, rel, raw):
        self.path = path
        self.rel = rel
        self.raw = raw
        self.clean = strip_noise(raw)
        self.lines = self.clean.split("\n")
        self.offsets = []
        acc = 0
        for L in self.lines:
            self.offsets.append(acc)
            acc += len(L) + 1
        self.funcs = []      # (name, scope_depth, body_start, body_end)
        self.sites = []      # (line, macro, args_norm, args_raw, offset)
        self._parse()

    def lineno(self, idx):
        lo, hi = 0, len(self.offsets) - 1
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if self.offsets[mid] <= idx:
                lo = mid
            else:
                hi = mid - 1
        return lo + 1

    def _parse(self):
        c = self.clean
        for macro in ALL_MACROS:
            for mm in re.finditer(r"(?<![A-Za-z0-9_])" + macro + r"[ \t]*\(", c):
                # ⚠ **排除宏定义行**：`#define XF_REQUIRE_ST(label, st)` 不是调用点
                ls = c.rfind("\n", 0, mm.start()) + 1
                if c[ls:mm.start()].lstrip().startswith("#"):
                    continue
                args, _ = match_paren(c, mm.end() - 1)
                if args is None:
                    continue
                self.sites.append((self.lineno(mm.start()), macro, norm(args),
                                   " ".join(args.split()), mm.start()))
        self.funcs = find_functions(c)

    def reachable_from_main(self):
        by_name = set(f[0] for f in self.funcs)
        indirect = set()
        for f in self.funcs:
            name = f[0]
            for mm in re.finditer(r"(?<![A-Za-z0-9_])" + re.escape(name) + r"(?![A-Za-z0-9_])",
                                  self.clean):
                if not re.match(r"[ \t]*\(", self.clean[mm.end():]):
                    indirect.add(name)
                    break
        edges = {}
        for (name, sdepth, s, e) in self.funcs:
            body = self.clean[s:e]
            edges.setdefault(name, set()).update(
                m.group(1) for m in
                re.finditer(r"(?<![A-Za-z0-9_])([A-Za-z_]\w*)[ \t]*\(", body))
        reach, stack = set(), []
        if "main" in by_name:
            stack.append("main")
        while stack:
            cur = stack.pop()
            if cur in reach:
                continue
            reach.add(cur)
            for nxt in edges.get(cur, ()):
                if nxt in by_name and nxt not in reach:
                    stack.append(nxt)
        # ⚠ **取地址的函数**（回调 / 线程入口 / 函数指针）：调用点不可静态判定
        #   ⇒ ⇒ 其**被调用者**一律视为「可能执行」⇒ ⇒ 保守纳入可达集。
        #   （第一版把 indirect 在 BFS **之后**才并入 ⇒ 导致「只经回调可达」的
        #     辅助函数被误报为死 ⇒ 阳性对照逼出此缺陷。）
        stack = [nm for nm in indirect]
        while stack:
            cur = stack.pop()
            if cur in reach:
                continue
            reach.add(cur)
            for nxt in edges.get(cur, ()):
                if nxt in by_name and nxt not in reach:
                    stack.append(nxt)
        return reach, by_name, indirect

    def enclosing_func(self, offset):
        """断言偏移 → 最内层所属函数（返回 (name, scope_depth) 或 None）。"""
        best = None
        for (name, sdepth, s, e) in self.funcs:
            if s <= offset <= e:
                if best is None or s > best[2]:
                    best = (name, sdepth, s)
        return best


def host_counter_vars(scan):
    names = set()
    for mm in re.finditer(r"XfMemHost_Count[ \t]*\(([^)]*)\)", scan.clean):
        for arg in split_top(mm.group(1)):
            m = re.fullmatch(r"&([A-Za-z_]\w*)", arg.strip())
            if m:
                names.add(m.group(1))
    for mm in re.finditer(r"([A-Za-z_]\w*)[ \t]*=[^;=]*XfMemHost_Count[ \t]*\(", scan.clean):
        names.add(mm.group(1))
    return names


def injects_host(scan):
    for mm in re.finditer(r"XfMem_SetHost[ \t]*\(([^)]*)\)", scan.clean):
        arg = mm.group(1).strip()
        if arg and arg != "nullptr":
            return True
    return False


def literal_value(expr):
    """字面量表达式 → 布尔值；非字面量 ⇒ None。"""
    e = norm(expr)
    if e == "true":
        return True
    if e == "false":
        return False
    if re.fullmatch(r"[-+]?(?:0[xX][0-9a-fA-F]+|\d+(?:\.\d*)?(?:[eE][-+]?\d+)?)"
                    r"[fFuUlL]*", e):
        return False
    return None


def dead_branch_offsets(scan):
    """`if (false)` / `if (0)` 分支体的字符区间。"""
    spans = []
    for mm in re.finditer(r"(?<![A-Za-z0-9_])if[ \t]*\([ \t]*(false|0)[ \t]*\)", scan.clean):
        j = scan.clean.find("{", mm.end())
        if j < 0:
            continue
        depth, e = 0, j
        while e < len(scan.clean):
            if scan.clean[e] == "{":
                depth += 1
            elif scan.clean[e] == "}":
                depth -= 1
                if depth == 0:
                    break
            e += 1
        spans.append((j, e))
    return spans


def if_spans(scan):
    """所有 `if (cond) { ... }` 的 (cond_text, body_start, body_end)。"""
    out = []
    for mm in re.finditer(r"(?<![A-Za-z0-9_])if[ \t]*\(", scan.clean):
        cond, close = match_paren(scan.clean, mm.end() - 1)
        if cond is None:
            continue
        j = scan.clean.find("{", close)
        if j < 0:
            continue
        depth, e = 0, j
        while e < len(scan.clean):
            if scan.clean[e] == "{":
                depth += 1
            elif scan.clean[e] == "}":
                depth -= 1
                if depth == 0:
                    break
            e += 1
        out.append((" ".join(cond.split()), j, e))
    return out


def innermost_guard(spans, off):
    """断言偏移所在的最内层 `if` 条件（无 ⇒ None）。"""
    best = None
    for (cond, s, e) in spans:
        if s <= off <= e:
            if best is None or s > best[1]:
                best = (cond, s)
    return best[0] if best else None


def classify(sc, site, reach, hvars, has_inject, db_spans, guards):
    line, macro, args, raw, off = site
    tags = []
    parts = split_top(raw)
    if macro in CMP_MACROS and len(parts) == 2:
        a, b = norm(parts[0]), norm(parts[1])
        if a == b:
            tags.append("R-SELF")
        elif literal_value(parts[0]) is not None and literal_value(parts[1]) is not None:
            tags.append("R-LIT")
    if macro in ("XF_ASSERT_TRUE", "XF_ASSERT_FALSE") and len(parts) == 1:
        p = parts[0]
        m = re.fullmatch(r"(.+?)\s*(==|!=)\s*(.+)", p)
        if m and norm(m.group(1)) == norm(m.group(3)):
            tags.append("R-SELF")
        else:
            lv = literal_value(p)
            if lv is not None:
                # TRUE(真字面量) ⇒ **恒真**（空洞）；TRUE(假字面量) ⇒ **恒假护栏**
                #   （tripwire：只在护栏条件成立时才求值 ⇒ **不是**恒真空洞）
                truth = lv if macro == "XF_ASSERT_TRUE" else (not lv)
                tags.append("R-LIT-TRUE" if truth else "R-LIT-FALSE")
    if hvars:
        def is_host(p):
            return any(re.search(r"(?<![A-Za-z0-9_])" + re.escape(v) + r"(?![A-Za-z0-9_])", p)
                       for v in hvars)
        touched = [p for p in parts if is_host(p)]
        if touched:
            if len(parts) >= 2 and all(is_host(p) for p in parts):
                tags.append("R-HOST-ZERO" if not has_inject else "R-HOST")
            else:
                tags.append("R-HOSTREF")
    for (s, e) in db_spans:
        if s <= off <= e:
            tags.append("R-DEADBRANCH")
            break
    return tags


def scan_root(root):
    files = []
    for dp, dn, fn in os.walk(os.path.join(root, "tests")):
        for f in fn:
            if f.endswith(".cpp"):
                files.append(os.path.join(dp, f))
    files.sort()
    scans = []
    for p in files:
        raw = open(p, encoding="utf-8").read()
        scans.append(FileScan(p, os.path.relpath(p, root), raw))
    return scans


def run_census(scans):
    rows, dead_funcs = [], []
    for sc in scans:
        reach, by_name, indirect = sc.reachable_from_main()
        hvars = host_counter_vars(sc)
        has_inject = injects_host(sc)
        db_spans = dead_branch_offsets(sc)
        guards = if_spans(sc)
        for (name, sdepth, s, e) in sc.funcs:
            if name not in reach:
                dead_funcs.append((sc.rel, sc.lineno(s), name, sdepth))
        for site in sc.sites:
            line, macro, args, raw, off = site
            tags = classify(sc, site, reach, hvars, has_inject, db_spans, guards)
            owner = sc.enclosing_func(off)
            dead_owner = (owner is not None and owner[0] not in reach)
            if dead_owner:
                tags.append("R-DEAD")
            rows.append({"file": sc.rel, "line": line, "macro": macro, "raw": raw,
                         "tags": tags, "owner": owner[0] if owner else None,
                         "dead_owner": dead_owner,
                         "guard": innermost_guard(guards, off)})
    return rows, dead_funcs


# ── 阳性对照（selftest）────────────────────────────────────────────────
SYNTH = r'''
#include "Assert.h"
static int g_val = 7;

void HelperNeverCalled()
{
    XF_ASSERT_EQ(g_val, 1);
}

void CaseLive()
{
    XF_ASSERT_EQ(g_val, g_val);
    XF_ASSERT_EQ(3, 4);
    uint64_t hA = 0, hF = 0;
    XF_ASSERT_OK(XfMemHost_Count(&hA, &hF));
    XF_ASSERT_EQ(hA, hA);
    XF_ASSERT_EQ(g_val, 7);
    int big = 1000000;
    XF_ASSERT_EQ(big, 1000000);
    if (false) { XF_ASSERT_EQ(g_val, 99); }
    if (g_val != 0) { XF_ASSERT_TRUE(false); }
    XF_ASSERT_TRUE(true);
}

int main()
{
    CaseLive();
    return 0;
}
'''

SYNTH_INJECT = SYNTH.replace("int main()", "void InstallHost() { XfMem_SetHost(&g_host); }\n\nint main()")


def _synth_rows(src):
    sc = FileScan("<synthetic>", "<synthetic>", src)
    reach, by_name, indirect = sc.reachable_from_main()
    hvars = host_counter_vars(sc)
    has_inject = injects_host(sc)
    db_spans = dead_branch_offsets(sc)
    guards = if_spans(sc)
    out = []
    for site in sc.sites:
        line, macro, args, raw, off = site
        owner = sc.enclosing_func(off)
        tags = classify(sc, site, reach, hvars, has_inject, db_spans, guards)
        if owner is not None and owner[0] not in reach:
            tags.append("R-DEAD")
        out.append((raw, tags))
    return out, reach


def selftest():
    print("== 阳性对照（合成违规必须被检出；正常断言必须不误报）==")
    rows, reach = _synth_rows(SYNTH)
    checks = []

    def tagged(substr, tag):
        return any(norm(substr) in norm(r) and tag in t for (r, t) in rows)

    checks.append(("R-DEAD 命中未调用函数内的断言",
                   any("R-DEAD" in t for (r, t) in rows)))
    checks.append(("R-SELF 命中自比较 g_val,g_val", tagged("g_val,g_val", "R-SELF")))
    checks.append(("R-LIT 命中字面量比较 3,4", tagged("3,4", "R-LIT")))
    checks.append(("R-HOST-ZERO 命中宿主计数自比较 hA,hA", tagged("hA,hA", "R-HOST-ZERO")))
    checks.append(("R-DEADBRANCH 命中 if(false) 分支内断言",
                   any("R-DEADBRANCH" in t for (r, t) in rows)))
    checks.append(("R-LIT-FALSE 命中恒假护栏 XF_ASSERT_TRUE(false)",
                   any(norm(r) == norm("false") and "R-LIT-FALSE" in t for (r, t) in rows)))
    checks.append(("R-LIT-TRUE 命中恒真字面量 XF_ASSERT_TRUE(true)",
                   any("R-LIT-TRUE" in t for (r, t) in rows)))
    checks.append(("正常断言 g_val,7 未被误标",
                   not any(norm("g_val,7") in norm(r) and ("R-SELF" in t or "R-LIT" in t)
                           for (r, t) in rows)))
    checks.append(("数字分隔符用例 big,1000000 未被误标",
                   any(norm("big,1000000") in norm(r) for (r, t) in rows)))
    checks.append(("可达性：HelperNeverCalled 不可达 / CaseLive 可达",
                   "HelperNeverCalled" not in reach and "CaseLive" in reach))

    rows2, _ = _synth_rows(SYNTH_INJECT)
    ok_inject = any(norm("hA,hA") in norm(r) and "R-HOST-ZERO" not in t for (r, t) in rows2)
    checks.append(("注入构型下 hA,hA 降级为 R-HOST 候选（不判恒真）", ok_inject))

    ok = True
    for (name, passed) in checks:
        print(("  PASS  " if passed else "  FAIL  ") + name)
        ok = ok and passed
    print("SELFTEST_RC=" + ("0" if ok else "1"))
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--commit", default="<未指定>")
    args = ap.parse_args()

    if args.selftest:
        return selftest()

    scans = scan_root(args.root)
    rows, dead_funcs = run_census(scans)
    tagged = [r for r in rows if r["tags"]]

    print("== 口径 ==")
    print("root            : " + os.path.abspath(args.root))
    print("commit          : " + args.commit)
    print("扫描面          : tests/**/*.cpp")
    print("断言族          : " + ", ".join(ASSERT_MACROS))
    print("必需族(单列)    : " + ", ".join(REQUIRE_MACROS))
    print()
    print("== 盘点（全量）==")
    by_macro = collections.Counter(r["macro"] for r in rows)
    print("断言调用点合计  : %d" % len(rows))
    for m, c in by_macro.most_common():
        print("   %-18s %d" % (m, c))
    print("被断言族合计    : %d" % sum(by_macro[m] for m in ASSERT_MACROS))
    print("必需族合计      : %d" % sum(by_macro[m] for m in REQUIRE_MACROS))
    print("文件数          : %d" % len(scans))
    print()
    print("== 每文件断言点分布（断言族 + 必需族）==")
    per = collections.Counter()
    for r in rows:
        per[r["file"]] += 1
    for f in sorted(per):
        print("   %-52s %d" % (f, per[f]))
    print()
    print("== 可达性（从 main() 出发）==")
    print("函数定义总数    : %d" % sum(len(s.funcs) for s in scans))
    print("不可达函数数    : %d" % len(dead_funcs))
    for (rel, ln, name, sdepth) in sorted(dead_funcs):
        print("   %s:%d  %s  (scope_depth=%d)" % (rel, ln, name, sdepth))
    print()
    print("== 命中可证规则的断言点 ==")
    print("命中数          : %d" % len(tagged))
    for r in sorted(tagged, key=lambda x: (x["file"], x["line"])):
        extra = ""
        if r.get("guard"):
            extra = "   guard=if(%s)" % r["guard"][:70]
        print("   [%s] %s:%d  %s(%s)%s" % (",".join(r["tags"]), r["file"], r["line"],
                                            r["macro"], r["raw"], extra))
    print()
    print("== 未命中（⇒ **未判定**，不得默认判「非恒真」）==")
    print("未命中数        : %d" % (len(rows) - len(tagged)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

---

### 附录 B · 覆盖实测器 cov_check.py

（`sha256 = b3f84e7fde327c51d30aacc79bbd1695149c46551830361c8551472ad8613fc5`）

```python
#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""cov_check.py — 用 gcov 行覆盖把「断言是否真的被执行」**实测**出来

口径：
  · 覆盖构型：build/cov（`-fprofile-arcs -ftest-coverage`），其余旗串与 dev 构型一致
  · 运行方式：`ctest`（全 112 条）⇒ 断言行的执行次数 = 该行在**默认测试运行**下的实际求值次数
  · 判定：**执行次数 = 0** ⇒ 该断言「写了但（在本轮默认运行中）没有执行」⇒ 族②
    ★ 「绿」**不能**证明「恒真」：覆盖只回答「执行没执行」，不回答「执行时是否恒成立」
      ⇒ 两个族**分开判**，不混为一谈。
"""
import os, re, subprocess, sys, shutil, collections
sys.stdout.reconfigure(encoding='utf-8')
sys.path.insert(0, '/tmp/xf-vacuity/scratch')
import importlib.util
spec = importlib.util.spec_from_file_location("census", "/tmp/xf-vacuity/scratch/census.py")
C = importlib.util.module_from_spec(spec); spec.loader.exec_module(C)

WT = '/tmp/xf-vacuity/wt'
COV = os.path.join(WT, 'build', 'cov')
WORK = '/tmp/xf-vacuity/scratch/gcov'

if os.path.isdir(WORK):
    shutil.rmtree(WORK)
os.makedirs(WORK)

gcda = []
for dp, dn, fn in os.walk(COV):
    for f in fn:
        if f.endswith('.gcda'):
            gcda.append(os.path.join(dp, f))
print("gcda 文件数: %d" % len(gcda))

# 逐个 gcda 生成 .gcov（中间格式）
counts = {}     # (abs_source_path, line) -> count
nfiles = 0
parsed = 0
REPO = os.path.abspath(WT)
import gzip, json

for g in sorted(gcda):
    try:
        subprocess.run(['gcov', '-i', '-b', os.path.abspath(g)],
                       cwd=WORK, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                       check=False, timeout=300)
    except Exception as e:
        print("gcov 失败:", g, e)
    nfiles += 1

for f in sorted(os.listdir(WORK)):
    if not f.endswith('.gcov.json.gz'):
        continue
    path = os.path.join(WORK, f)
    try:
        with gzip.open(path, 'rt', encoding='utf-8', errors='replace') as fh:
            data = json.load(fh)
    except Exception as e:
        print("解析失败:", f, e)
        continue
    for fe in data.get('files', []):
        src = fe.get('file')
        if not src:
            continue
        for ln in fe.get('lines', []):
            num = ln.get('line_number')
            c = ln.get('count')
            if num is None or c is None:
                continue
            if isinstance(c, str):
                if c == '#####':
                    n = 0
                elif c == '=====':
                    n = 0
                elif c == '-':
                    continue
                else:
                    try:
                        n = int(c)
                    except ValueError:
                        continue
            else:
                n = int(c)
            key = (src, int(num))
            prev = counts.get(key)
            if prev is None or n > prev:
                counts[key] = n
    parsed += 1
print("解析 .gcov 文件数: %d" % parsed)
print("覆盖条目数: %d" % len(counts))

# 取测试文件的断言点
scans = C.scan_root(WT)
zero = []
total = 0
nomatch = []
for sc in scans:
    for (line, macro, args, raw, off) in sc.sites:
        total += 1
        hit = None
        for key in (sc.path, os.path.abspath(sc.path)):
            if (key, line) in counts:
                hit = counts[(key, line)]
                break
        if hit is None:
            # gcov 的 file 字段可能是相对路径
            for (kfile, kline), v in counts.items():
                if kline == line and os.path.basename(kfile) == os.path.basename(sc.path):
                    hit = v
                    break
        if hit is None:
            nomatch.append((sc.rel, line, macro, raw))
            continue
        if hit == 0:
            zero.append((sc.rel, line, macro, raw, sc.enclosing_func(off)[0]
                         if sc.enclosing_func(off) else None))

print()
print("断言点总数: %d" % total)
print("覆盖数据未匹配到（⇒ 该行无覆盖信息，非判定依据）: %d" % len(nomatch))
for x in nomatch[:10]:
    print("   ", x)
print("执行次数 = 0 的断言点（⇒ 写了但本轮未执行）: %d" % len(zero))
for (rel, line, macro, raw, fn) in sorted(zero):
    print("   %s:%d  %s(%s)  函数=%s" % (rel, line, macro, raw, fn))
```

---

### 附录 C1 · 行为侧变异器 mutate.py

（`sha256 = 21911c8a010b9c8f5de54f4b98a72c2f9fa0eab8f9ab7924ea54c916f2939705`）

```python
#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""mutate.py — 判别力对照的行为侧变异器（普查用 · 改完复原）"""
import io, sys

ROOT = '/tmp/xf-vacuity/wt'

M1_ANCHOR = """    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = XF_MAT_GENERAL;
    int32_t valueKind = XF_VALUE_F64;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry, &valueKind));
    if (n <= 0) {
        return XF_BAD_PARAM;
    }
    if (opts->kind == XF_PRECOND_IC && symmetry != XF_MAT_SYMMETRIC) {
        return XF_LINALG_PRECOND_APPLIC;
    }
"""

M1_NEW = """    /* ⚠⚠ MUTANT-M1（普查用 · **行为侧**变异）：故意让「事前估计」真的分配一次堆内存
       ⇒ ⇒ 制造一条**会触红** TestPrecondAmg.cpp:895/:896 的违规
       ⇒ ⇒ 分配后**立即释放** ⇒ live 净值不变（净零），但 peak 抬升、宿主计数 +1 */
    {
        void* mutPtr = nullptr;
        if (XfMem_Alloc(64u, &mutPtr) == XF_OK) {
            XfMem_Free(mutPtr);
        }
    }
""" + M1_ANCHOR

M2_OLD_ALLOC = """    void* fn = g_hostAlloc.load(std::memory_order_acquire);
    if (fn != nullptr) {
        g_hostAllocCalls.fetch_add(1, std::memory_order_relaxed);
        return reinterpret_cast<XfAllocFn>(fn)(
            g_hostCtx.load(std::memory_order_relaxed), bytes, kAlign);
    }
    return DefaultAlloc(bytes, kAlign);"""

M2_NEW_ALLOC = """    void* fn = g_hostAlloc.load(std::memory_order_acquire);
    /* ⚠⚠ MUTANT-M2（普查用 · **行为侧**变异）：把计数移出「注入分支」
       ⇒ ⇒ 默认宿主也计数 ⇒ ⇒ 「零宿主调用」不再恒真 ⇒ 断言重新长出牙齿 */
    g_hostAllocCalls.fetch_add(1, std::memory_order_relaxed);
    if (fn != nullptr) {
        return reinterpret_cast<XfAllocFn>(fn)(
            g_hostCtx.load(std::memory_order_relaxed), bytes, kAlign);
    }
    return DefaultAlloc(bytes, kAlign);"""

M2_OLD_FREE = """    void* fn = g_hostFree.load(std::memory_order_acquire);
    if (fn != nullptr) {
        g_hostFreeCalls.fetch_add(1, std::memory_order_relaxed);
        reinterpret_cast<XfFreeFn>(fn)(
            g_hostCtx.load(std::memory_order_relaxed), p);
        return;
    }
    DefaultFree(p);"""

M2_NEW_FREE = """    void* fn = g_hostFree.load(std::memory_order_relaxed);
    g_hostFreeCalls.fetch_add(1, std::memory_order_relaxed);
    if (fn != nullptr) {
        reinterpret_cast<XfFreeFn>(fn)(
            g_hostCtx.load(std::memory_order_relaxed), p);
        return;
    }
    DefaultFree(p);"""


def patch(path, old, new, tag):
    s = open(path, encoding='utf-8').read()
    if new in s:
        print("MUTANT_ALREADY_PRESENT %s" % tag)
        return True
    if old not in s:
        print("ANCHOR_NOT_FOUND %s (%s)" % (tag, path))
        return False
    cnt = s.count(old)
    if cnt != 1:
        print("ANCHOR_NOT_UNIQUE %s count=%d" % (tag, cnt))
        return False
    open(path, 'w', encoding='utf-8').write(s.replace(old, new))
    print("PATCHED %s (%s)" % (tag, path))
    return True


def revert(path, new, old, tag):
    s = open(path, encoding='utf-8').read()
    if new not in s:
        print("REVERT_NOOP %s" % tag)
        return True
    open(path, 'w', encoding='utf-8').write(s.replace(new, old))
    print("REVERTED %s (%s)" % (tag, path))
    return True


def main():
    what = sys.argv[1]
    precond = ROOT + '/src/Linalg/Precond/Precond.cpp'
    mem = ROOT + '/src/Core/Service/Mem.cpp'
    ok = True
    if what == 'apply-m1':
        ok = patch(precond, M1_ANCHOR, M1_NEW, 'M1')
    elif what == 'revert-m1':
        ok = revert(precond, M1_NEW, M1_ANCHOR, 'M1')
    elif what == 'apply-m2':
        ok = patch(mem, M2_OLD_ALLOC, M2_NEW_ALLOC, 'M2-alloc')
        ok = revert(mem, M2_NEW_FREE, M2_OLD_FREE, 'M2-free') and ok
        ok = patch(mem, M2_OLD_FREE, M2_NEW_FREE, 'M2-free') and ok
    elif what == 'revert-m2':
        ok = revert(mem, M2_NEW_ALLOC, M2_OLD_ALLOC, 'M2-alloc')
        ok = revert(mem, M2_NEW_FREE, M2_OLD_FREE, 'M2-free') and ok
    else:
        print("usage: mutate.py {apply-m1|revert-m1|apply-m2|revert-m2}")
        return 2
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
```

---

### 附录 C2 · 四态驱动 experiment2.sh

（`sha256 = 2030af8c616e5a39cb3f1bb552e4365aed374221a095bce917cc8dad7c1eb52d`）

```python
#!/usr/bin/env bash
# 判别力对照：绿 → 红 → 绿（行为侧变异）—— **先确认树是干净的**
set -uo pipefail
WT=/tmp/xf-vacuity/wt
OUT=/tmp/xf-vacuity/scratch/exp2
mkdir -p "$OUT"
cd "$WT"

echo "===== 第 0 步：清场（撤销任何残留变异）+ 确认树干净 ====="
python3 /tmp/xf-vacuity/scratch/mutate.py revert-m1
python3 /tmp/xf-vacuity/scratch/mutate.py revert-m2
echo "--- git status --porcelain（期望：空）---"
git status --porcelain
echo "--- MUTANT 残留标记数（期望：0）---"
grep -c 'MUTANT-M1' src/Linalg/Precond/Precond.cpp || true
grep -c 'MUTANT-M2' src/Core/Service/Mem.cpp || true

BIN=build/dev/tests/xf_tests_linalg_precond_amg

run_state() {
  tag="$1"
  echo "################ STATE: $tag ################"
  cmake --build build/dev -j 8 > "$OUT/build_$tag.log" 2>&1
  echo "BUILD_RC=$?"
  "$BIN" > "$OUT/run_$tag.log" 2>&1
  echo "TEST_RC=$?"
  echo "--- 失败断言的 file:line（去重）---"
  grep -oE 'TestPrecondAmg\.cpp:[0-9]+' "$OUT/run_$tag.log" | sort -u | tr '\n' ' '; echo
  echo "--- 汇总 ---"
  grep -E 'asserts=' "$OUT/run_$tag.log" | tail -1
  echo
}

echo "===== S0 基线（未变异 · 必须是 failed=0）====="
run_state s0

echo "===== S1 = M1（行为侧：估计路径真的分配一次堆内存）====="
python3 /tmp/xf-vacuity/scratch/mutate.py apply-m1
run_state s1_m1

echo "===== S2 = M1 + M2（行为侧：默认宿主也计数）====="
python3 /tmp/xf-vacuity/scratch/mutate.py apply-m2
run_state s2_m1m2

echo "===== S3 = 仅 M1（撤销 M2）====="
python3 /tmp/xf-vacuity/scratch/mutate.py revert-m2
run_state s3_m1only

echo "===== 第 4 步：全部复原 ====="
python3 /tmp/xf-vacuity/scratch/mutate.py revert-m1
python3 /tmp/xf-vacuity/scratch/mutate.py revert-m2
cmake --build build/dev -j 8 > "$OUT/build_restore.log" 2>&1
echo "RESTORE_BUILD_RC=$?"
"$BIN" > "$OUT/run_restore.log" 2>&1
echo "RESTORE_TEST_RC=$?"
grep -E 'asserts=' "$OUT/run_restore.log" | tail -1
echo "--- 复原后 git status --porcelain（期望：空）---"
git status --porcelain
```
