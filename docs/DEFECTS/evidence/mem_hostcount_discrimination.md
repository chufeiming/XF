# 判别力验证报告 —— 内存计量「宿主分配/释放计数」断言（`g_hostAllocCalls` / `g_hostFreeCalls`）

> ⚠ **本报告只做判别力验证 + 测试侧补强**：本组员的仓库写入**仅两处** ⇒
> ① `tests/Unit/Core/TestMem.cpp`（新增一个用例 + 一处口径注释 + 头注 rev2）；
> ② 本文件（新建）。
> ⇒ ⇒ **生产代码零改动**（`src/**` 全程只读）⇒ ⇒ 变异体只在**隔离副本**里
> 临时注入，**全部已复原**（自证见 §⑤）⇒ ⇒ **不需要 CMake 接线**（新用例在
> 既有 `xf_tests_mem` 目标内 ⇒ `tests/CMakeLists.txt` **未改**）。

| 项 | 值 |
|---|---|
| **基准 commit** | `ef6a7e1e7a2612762d50174009ea6833d7d91be9`（2026-10-24 · `docs(backlog): 队列状态漂移全量对账`） |
| **报告生成** | 2026-10-24（判别力验证组员 · worker 角色） |
| **验证对象** | `tests/Unit/Core/TestMem.cpp` 中依赖 `XfMemHost_Count` 的断言（HEAD 版 `:251` / `:252`） |
| **被测实现** | `src/Core/Service/Mem.cpp`（**只读**）· `include/XF/Core/Mem.h`（**只读**） |
| **隔离副本** | `git worktree add /tmp/xf-memhost/wt HEAD`（**未用 `git archive`**）· 独立构建目录 `/tmp/xf-memhost/build`（**未用共享 `build/dev`**） |
| **工具链** | WSL Ubuntu-26.04 · g++ 15.2.0 · Python 3.14.4 · cmake 4.2.3 · ninja 1.13.2 |
| **复算脚本** | `/tmp/xf-memhost/s3_matrix.sh`（实验矩阵）· `m1_counter.py`（变异体 M1）· `m2_reset.py`（变异体 M2）· `s6_gates.sh`（门禁 + 自证） |
| **证据目录** | `/tmp/xf-memhost/evidence/`（`run_*.txt` / `ctest_*.txt` / `build_*.txt` / `matrix_final.txt` / `lint.txt` / `dispatch.txt`） |

**结论摘要（6 条，全部有自跑数字支撑）**

1. ★ **原断言是恒真断言（判别力 = 0）**：在**两个**变异体下原测试**全绿**
   —— M1（删掉计数器的自增）⇒ `asserts=459 failed=0`（用例 B）；M2（复位
   路径惊动宿主）⇒ `asserts=459 failed=0`（用例 C）⇒ ⇒ **原断言既抓不到
   「计数器本身失效」，也抓不到「复位违约向宿主要内存」**。
2. ★ **计数口径（实测）**：`g_hostAllocCalls` / `g_hostFreeCalls` **只在注入了
   自定义宿主时**递增（`Mem.cpp:260` / `:271` 位于 `HostAlloc` / `HostFree`
   的注入分支内）⇒ ⇒ **默认宿主不计入** ⇒ ⇒ 默认宿主上下文里读数**恒为 0**
   （实测读数：注入前 `alloc 0 / free 0`，而此前各用例已做过多次分配/释放）。
3. ★ **公共头散文与实现有漂移**：`Mem.h:242` 写「查询**宿主分配器调用次数**
   （用于断言『零宿主调用』的自测）」、`:245` 写「『零外部依赖』主张需要可
   验证的证据；此计数即证据之一」⇒ ⇒ 按实现，该计数**只计注入宿主**的调用
   ⇒ ⇒ 「零宿主调用」在默认构型下**结构成立**（恒真）、在注入构型下**结构
   不成立**（必然 > 0）⇒ ⇒ **该散文描述的断言无法被非平凡地满足** ⇒ ⇒
   **公共面裁定不在本批写面** ⇒ 建议登记队列项（§⑥）。
4. ★ **修法已落地（只加严、不放宽）**：新增 `CaseHostCountDiscrimination`
   —— **注入计数宿主** ⇒ 把计数**真的驱动起来** ⇒ ⇒ 断言有牙；原断言**保留
   未删**，仅加口径注释（判据集合只增不减）。
5. ★ **三态实测齐全**：**绿**（A：原版干净 / F：补强版干净）⇒ **红**（D：
   补强版 + M1 ⇒ `:367 a1 > a0` 判红；E：补强版 + M2 ⇒ `:375 a2 == a1`、
   `:376 f2 == f1` 判红）⇒ **绿**（F：补强版复原）。
6. **回归与门禁**：全量 `ctest` **112/112 通过**（342.91 s）· `lint.py` **0 处
   发现**（RC=0）· `dispatch.py --check` **通过**（RC=0）。

---

## ① 断言的实际口径（**实测**，非推断）

### ①.1 计数器的真实递增点

| 计数器 | 定义 | **自增点** | 递增条件 | 读取点 |
|---|---|---|---|---|
| `g_hostAllocCalls` | `Mem.cpp:214` | `Mem.cpp:260` | `HostAlloc` 中 **`fn != nullptr`（注入了自定义宿主）分支内** | `Mem.cpp:477`（`XfMemHost_Count`） |
| `g_hostFreeCalls` | `Mem.cpp:215` | `Mem.cpp:271` | `HostFree` 中 **`fn != nullptr`（注入了自定义宿主）分支内** | `Mem.cpp:480`（`XfMemHost_Count`） |

⇒ ⇒ **默认宿主路径（`DefaultAlloc` / `DefaultFree`）不经过任何自增** ⇒ ⇒
**默认宿主不计入**这两个计数器。

### ①.2 实测读数（补强用例打印，源码 `tests/Unit/Core/TestMem.cpp`）

| 读数点 | `allocCalls` | `freeCalls` | 含义 |
|---|---|---|---|
| **注入计数宿主之前**（此前各用例已做过多次分配/释放） | **0** | **0** | ⇒ **默认宿主不计入**（若计入，此时应 > 0） |
| 注入后、`XfArena_Create` + 20 次 `XfArena_Alloc`（扩块至 **3** 块） | **4** | 0 | 增量 4 = **块数 3 + arena 对象 1**（交叉核对自洽） |
| `XfArena_Reset` 之后 | **4** | 0 | ⇒ 复位**不惊动宿主**（块保留） |
| `XfArena_Destroy` 之后 | 4 | **> 0** | ⇒ 销毁**归还宿主** |

### ①.3 由此得出的口径结论

- 「宿主分配/释放计数」= **注入宿主**被调用的次数（**不是** XF 向操作系统要
  内存的总次数）；默认构型下**恒为 0** ⇒ ⇒ 任何在默认构型下写的
  「计数不变」断言都是 **0 == 0** 的**恒真**断言。
- 计数器**累计不清零**（无 reset 接口）⇒ 判据必须用**差值**，且**基准值
  必须非零**才具备判别力。

---

## ② 原断言为何恒真（**恒绿实测**）

HEAD 版 `tests/Unit/Core/TestMem.cpp`（`CaseArenaResetAccounting` 末尾）：

```
222:    (void)XfMemHost_Count(&hostA0, &hostF0);     ← 基准读数（默认宿主 ⇒ 0）
...
250:    (void)XfMemHost_Count(&hostA1, &hostF1);     ← 比较读数（默认宿主 ⇒ 0）
251:    XF_ASSERT_EQ(hostA1, hostA0);                 ← 0 == 0 ⇒ 恒真
252:    XF_ASSERT_EQ(hostF1, hostF0);                 ← 0 == 0 ⇒ 恒真
```

该用例**全程不注入宿主** ⇒ ⇒ 两个读数**必为 0** ⇒ ⇒ 两条断言**结构上不可能
判红**。实测（用例 B / C）见 §③。

---

## ③ 判别力对照实验矩阵（**绿 → 红 → 绿 三态实测**）

### ③.1 矩阵设计

每个用例都从**原始备份**重新起（测试文件 + `Mem.cpp` 全部复位）⇒ 用例之间
**互不污染**；变异体注入与复原均用文件操作完成，**全程无任何 git 写操作**
（`add`/`commit`/`restore`/`checkout`/`stash`/`clean`/`reset` 一律未用）。

| 用例 | 测试文件 | 变异体 | 期望 | 实测 |
|---|---|---|---|---|
| **A** | 原版（HEAD） | 无 | 绿 | **绿** `asserts=459 failed=0` · RUN_RC=0 · CTEST_RC=0 |
| **B** | 原版（HEAD） | **M1** 计数器侧 | 绿（⇒ 恒真证明） | **绿** `asserts=459 failed=0` · RUN_RC=0 · CTEST_RC=0 |
| **C** | 原版（HEAD） | **M2** 行为侧 | 绿（⇒ 违约不可见） | **绿** `asserts=459 failed=0` · RUN_RC=0 · CTEST_RC=0 |
| **D** | **补强版** | **M1** | **红** | **红** `FAIL …TestMem.cpp:367  a1 > a0` · `asserts=516 failed=1` · RUN_RC=1 · CTEST_RC=8 |
| **E** | **补强版** | **M2** | **红** | **红** `FAIL …TestMem.cpp:375  a2 == a1` + `FAIL …TestMem.cpp:376  f2 == f1` · `asserts=516 failed=2` · RUN_RC=1 · CTEST_RC=8 |
| **F** | **补强版** | 无 | **绿**（三态闭合） | **绿** `asserts=516 failed=0` · RUN_RC=0 · CTEST_RC=0 |

⇒ ⇒ **三态齐全**：绿（A/F）→ 红（D/E）→ 绿（F）。
⇒ ⇒ **判别力对照成立**：同一变异体（M1 / M2）在**原版**下**抓不到**（B/C
全绿），在**补强版**下**抓得到**（D/E 判红）。

### ③.2 实测输出（逐字，来源 `/tmp/xf-memhost/evidence/run_*.txt`）

**用例 A（原版 · 无变异）—— 绿**
```
=== XF 单元测试 · L0 内存计量口径（D-10 裁定 214 ①）===
  多块 arena：4 块 / 载荷 20480 B / used=20736 / capacity=33280 / peak=20736
[Unit/Core/Mem] asserts=459 failed=0
```

**用例 B（原版 · M1）—— 仍绿 ⇒ 恒真证明**
```
=== XF 单元测试 · L0 内存计量口径（D-10 裁定 214 ①）===
  多块 arena：4 块 / 载荷 20480 B / used=20736 / capacity=33280 / peak=20736
[Unit/Core/Mem] asserts=459 failed=0
```

**用例 C（原版 · M2）—— 仍绿 ⇒ 违约不可见**
```
=== XF 单元测试 · L0 内存计量口径（D-10 裁定 214 ①）===
  多块 arena：4 块 / 载荷 20480 B / used=20736 / capacity=33280 / peak=20736
[Unit/Core/Mem] asserts=459 failed=0
```

**用例 D（补强版 · M1）—— 红（判红点 = 计数必须前进）**
```
=== XF 单元测试 · L0 内存计量口径（D-10 裁定 214 ①）===
  多块 arena：4 块 / 载荷 20480 B / used=20736 / capacity=33280 / peak=20736
  FAIL /tmp/xf-memhost/wt/tests/Unit/Core/TestMem.cpp:367  a1 > a0
  默认宿主上下文计数：alloc 0 / free 0
  计数宿主：块 3 / alloc 0→0→0 / free 0→0→0
[Unit/Core/Mem] asserts=516 failed=1
```

**用例 E（补强版 · M2）—— 红（判红点 = 复位不得惊动宿主）**
```
=== XF 单元测试 · L0 内存计量口径（D-10 裁定 214 ①）===
  多块 arena：4 块 / 载荷 20480 B / used=20736 / capacity=33280 / peak=20736
  FAIL /tmp/xf-memhost/wt/tests/Unit/Core/TestMem.cpp:375  a2 == a1
  FAIL /tmp/xf-memhost/wt/tests/Unit/Core/TestMem.cpp:376  f2 == f1
  默认宿主上下文计数：alloc 0 / free 0
  计数宿主：块 3 / alloc 0→4→5 / free 0→0→1
[Unit/Core/Mem] asserts=516 failed=2
```
⇒ M2 下计数读数 `alloc 0→4→5 / free 0→0→1` ⇒ 复位**恰好多惊动宿主一次**
（+1 alloc / +1 free）⇒ 与变异体语义**逐字吻合**。

**用例 F（补强版 · 无变异）—— 绿（三态闭合）**
```
=== XF 单元测试 · L0 内存计量口径（D-10 裁定 214 ①）===
  多块 arena：4 块 / 载荷 20480 B / used=20736 / capacity=33280 / peak=20736
  默认宿主上下文计数：alloc 0 / free 0
  计数宿主：块 3 / alloc 0→4→4 / free 0→0→0
[Unit/Core/Mem] asserts=516 failed=0
```

---

## ④ 变异体说明（**怎么注入 / 怎么复原**）

两个变异体都**只改隔离副本**的 `src/Core/Service/Mem.cpp`，注入脚本与复原
步骤见 `/tmp/xf-memhost/`（脚本本身随本报告一并交付）。

### M1（计数器侧）：删掉 `g_hostAllocCalls` 的自增

- **注入**：`m1_counter.py` 删除 `Mem.cpp:260` 一行
  （`g_hostAllocCalls.fetch_add(1, std::memory_order_relaxed);`）。
- **语义**：计数器**永远**报 0 ⇒ 「零宿主调用」类断言**静默恒真** ⇒ 本变异
  体专测「计数类断言能否发现**计数器本身失效**」。
- **实测**：原版**抓不到**（B 全绿）⇒ 补强版**抓得到**（D 判红于 `:367`）。

### M2（行为侧）：复位路径「惊动宿主」

- **注入**：`m2_reset.py` 在 `XfArena_Reset` 的 `return XF_OK;` 之前插入
  ```
  { void* junk = HostAlloc(HostBytes(arena->blockBytes)); HostFree(junk); }
  ```
- **语义**：公共头承诺 `XfArena_Reset` **块保留而非释放**（⇒ 步末批量清理
  不再向宿主要内存 —— 求解器最常见的性能陷阱之一）。本变异体让复位**向宿主
  要一块再立刻归还** ⇒
  · 净字节账**不变**（`HostAlloc`/`HostFree` 不做计量 ⇒ `liveBytes` 不变）、
  · arena 状态**不变**（块仍在、载荷仍在）、
  · **只有宿主调用计数变**（alloc +1 / free +1）
  ⇒ ⇒ 与真实违约（「释放块再重新申请」）在**计数器上等价** ⇒ ⇒ **专门探测
  「计数类断言能否抓到这类违约」**。
- **实测**：原版**抓不到**（C 全绿）⇒ 补强版**抓得到**（E 判红于 `:375` /
  `:376`）。

### 复原

每个用例开始前 `cp` 回原始备份（`/tmp/xf-memhost/backup_Mem.cpp`）⇒ 用例后
仍是 pristine；矩阵脚本 `trap` 兜底复原 ⇒ **工作树终态与 HEAD 逐字一致**
（自证见 §⑤）。

---

## ⑤ 交付补丁与自证（**补丁里无变异体**）

### ⑤.1 补丁内容

| 文件 | 变更 | 性质 |
|---|---|---|
| `tests/Unit/Core/TestMem.cpp` | **+145 行**（0 删除） | **纯测试**：新增 `CaseHostCountDiscrimination`（计数宿主 + 4 条判据）· 原断言保留并加口径注释 · 头注 rev2 |
| `docs/DEFECTS/evidence/mem_hostcount_discrimination.md` | 新建 | 本报告 |

⇒ ⇒ **`src/**` 零改动**；**`tests/CMakeLists.txt` 零改动**（新用例在既有
`xf_tests_mem` 目标内 ⇒ **无需接线**）。

### ⑤.2 自证（**变异体已复原**）

复算命令（工作树 `/tmp/xf-memhost/wt`）：
```
git status --porcelain              # ⇒ 只有 M tests/Unit/Core/TestMem.cpp + ?? 本报告
git diff --stat                     # ⇒ 1 file changed, 145 insertions(+)（仅测试文件）
git diff --stat -- src/             # ⇒ **空**（生产代码逐字未改）
git diff --exit-code -- src/Core/Service/Mem.cpp ; echo "RC=$?"   # ⇒ RC=0（与 HEAD 逐字一致）
grep -rn "MUTANT M2" src/ tests/    # ⇒ **无命中**（M2 已复原）
grep -n "g_hostAllocCalls.fetch_add" src/Core/Service/Mem.cpp
#   ⇒ 命中 :260 **且该行存在** ⇒ M1 是「删行」型变异 ⇒ 其存在即**已复原**
```

### ⑤.3 回归与门禁（实测读数）

| 项 | 命令 | 结果 |
|---|---|---|
| 全量测试 | `ctest --test-dir /tmp/xf-memhost/build --output-on-failure` | **112/112 通过** · 总耗时 **342.91 s** · RC=0 |
| 内存计量套件 | `ctest --test-dir … -R '^unit_mem$'` | 用例 A/F 绿 · D/E 红（见 §③） |
| 静态检查（G3） | `python3 tools/lint.py --root .` | **扫描 267 文件 · 0 处发现** · RC=0 |
| 队列自检（G13） | `python3 tools/dispatch.py --check` | **队列校验通过**（302 项 · blocked=17 · done=274 · in-flight=2 · ready=9）· RC=0 |

---

## ⑥ 范围外发现（**不在本批写面 ⇒ 建议登记队列项**）

1. **公共头散文漂移（`include/XF/Core/Mem.h:242` / `:245`）**：散文按「宿主
   分配器调用次数」并把它称作「零外部依赖」主张的**证据**，但实现**只计
   注入宿主的调用** ⇒ ⇒ 「零宿主调用」在默认构型下**结构恒真**、在注入构型
   下**结构不成立** ⇒ ⇒ 该散文描述的断言**无法被非平凡地满足** ⇒ ⇒ 建议
   **公共面散文订正**（安静窗口单批 · 公共头一字未动则 ABI 零漂移）。
   ⚠ 本组员**未改**公共头（**不在写面**）。
2. **同类恒真断言（`tests/Unit/Linalg/TestPrecondAmg.cpp:895` / `:896`）**：
   `XF_ASSERT_EQ(hostA1, hostA0)` / `XF_ASSERT_EQ(hostF1, hostF0)` —— 与
   原 `TestMem.cpp` **同型**（默认宿主上下文 ⇒ 两边都是 0）⇒ ⇒ **该文件不
   在本批写面** ⇒ ⇒ 建议**同主题合并登记**（按主题搜既有项 ⇒ 勿新建重复
   队列项）⇒ ⇒ 修法与本批同源（注入计数宿主）。
3. **本批的「不钉死口径」取舍**：补强用例对「默认宿主计不计入」**只打印
   不断言**（实测读数已留证）⇒ ⇒ 理由：该口径在公共头散文与实现之间**尚未
   裁定** ⇒ ⇒ 把未裁定的语义**钉成断言**会造出未来的假红灯 ⇒ ⇒ 待 §⑥①
   裁定后，再决定是否把该读数**升格为断言**。

---

## ⑦ 复算命令（**全套**）

```bash
# 0) 隔离副本（必须 /tmp 路径；禁 git archive）
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && git worktree add /tmp/xf-memhost/wt HEAD"
wsl -e bash -lc "cd /tmp/xf-memhost/wt && cmake --preset dev -B /tmp/xf-memhost/build"

# 1) 实验矩阵（A/B/C/D/E/F 六用例 + 收尾全量 ctest + 工作树自证）
wsl -e bash -lc "bash /tmp/xf-memhost/s3_matrix.sh"
#   ⇒ 逐字输出：/tmp/xf-memhost/evidence/matrix_final.txt
#   ⇒ 逐用例：/tmp/xf-memhost/evidence/{run,ctest,build}_<用例名>.txt

# 2) 门禁 + 自证
wsl -e bash -lc "bash /tmp/xf-memhost/s6_gates.sh"

# 3) 单独复算「计数口径」（默认宿主不计数的直接证据）
wsl -e bash -lc "cd /tmp/xf-memhost/wt && grep -n -e g_hostAllocCalls -e g_hostFreeCalls src/Core/Service/Mem.cpp"
#   ⇒ :214/:215 定义 · :260/:271 **注入分支内**自增 · :477/:480 读取

# 4) 单独复算「原断言恒真」（同一行在两个变异体下都绿）
#   用例 B/C 的 run_*.txt 里均为 "asserts=459 failed=0"
```
