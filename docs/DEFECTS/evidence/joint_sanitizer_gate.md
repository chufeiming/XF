# 联合消毒构型门禁（`JOINT-SANITIZER-GATE`）证据件

> 记录时间：2026-10-22　执行环境：**WSL Ubuntu-26.04**
> （`cmake 4.2.3` / `g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0` / `ninja` / `python3 3.14.4` / 36 核 / 31 GiB）
> 钉住的 commit：**`61061d0`（`master`）**；工作树含 **3 个未提交的新文件**
> （本文档 · `tools/sanitizer_gate.py` · `tests/Unit/Gate/TestSanitizerGate.py`）
> 执行人：组员（`JOINT-SANITIZER-GATE`）
>
> ⚠ **本文档里的每个数字都是实跑出来的**；凡未实跑到的，一律写「**未实测**」，
> 不写"预期值"充数（`docs/DEFECTS/README.md` 经验 3/4/5 的同一条纪律）。
> ⚠ **消毒器构型的耗时不是性能数据**（项目既有纪律，见 `CMakePresets.json`
> 的 `release` 预设说明）⇒ 本文档里的耗时**一律带构型标识**。
> ⚠ **构建目录**：`build/w29_asan_ubsan/`（**未**使用共享暂存区 `build/asan-ubsan/`）。

---

## 0. 摘要

| 项 | 实测读数 |
|---|---|
| 真树 · 联合构型 ctest | **74 项 · 通过 74 · 失败 0** |
| 真树 · runtime error 条数 | **0 条**（UBSan **0** · ASan **0** · LSan **0**） |
| 真树 · 门禁判定 | **绿**（`rc=0`） |
| 隔离副本负控（还原「枚举无固定底层类型」） | **runtime error 2 条 ⇒ 红**（`rc=1`），指名 `src/Linalg/Eigen/Eigen.cpp:2044:19` |
| 工具量具自检 `--selftest` | **asserts=23 failed=0** |
| 反例自测 `tests/Unit/Gate/TestSanitizerGate.py` | **asserts=84 failed=0** |
| lint / plancheck / enccheck | **0 处 / 0 处 / 0 处**（`rc=0` / `rc=0` / `rc=0`） |

**一句话结论**：联合构型（`asan-ubsan`）在**真树**上 **74/74 通过且 runtime error
总 = 0**；门禁**有牙齿**——把根因（枚举无固定底层类型）还原回隔离副本后，
门禁**立刻判红**并**逐字指名**到 `src/Linalg/Eigen/Eigen.cpp:2044:19`
（与历史证据件 `enum_fixed_underlying_type.md:523` 记录的**同一处**）。

---

## 1. 交付物与写面

| 文件 | 行数 | 性质 |
|---|---|---|
| `tools/sanitizer_gate.py` | **1141** | **新建** · 只读门禁脚本（标准库 · 零第三方依赖） |
| `tests/Unit/Gate/TestSanitizerGate.py` | **440** | **新建** · 反例自测 |
| `docs/DEFECTS/evidence/joint_sanitizer_gate.md` | 本文件 | **新建** · 证据件 |

**未触碰**（只读面）：`cmake/XFSanitize.cmake` · `CMakePresets.json` ·
`tests/Framework/Assert.h` · `docs/DEFECTS/D-10-dense-rulings.md` ·
`docs/DEFECTS/evidence/sanitizer_baseline.md`（B-1 原始记录保持不动）·
`include/**` · `src/**` · `tests/CMakeLists.txt` · `src/CMakeLists.txt` ·
`CMakePresets.json` · `cmake/**` · `docs/BACKLOG/queue.json`。

> ⚠ **接线待负责人**：`tests/CMakeLists.txt` 归负责人 ⇒ 本反例自测**尚未**接入
> 常规 ctest（本项不自行接线，避免越权）。建议接线形态：
> `add_test(NAME gate_sanitizer_selftest COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestSanitizerGate.py)`
> —— 该自测**不跑**消毒器构型的全量 ctest（只跑 3 个**秒级**独立探针）⇒ 不会撞
> `set_tests_properties(... TIMEOUT 300)`。

---

## 2. 判据口径（**两条，必须分清**）

| 口径 | 含义 | 能不能单独当判据 |
|---|---|---|
| **口径①**（ctest 通过 / 失败数） | 只反映"用例**是否被判失败**" | ❌ **不能**。UBSan **默认不中止**（除非 `halt_on_error=1`）⇒ recover 模式下"打了 runtime error 却仍然通过"的用例会让口径①**报绿** |
| **口径②**（**runtime error 条数**） | 消毒器实际打出的错误条数 | ✅ **本门禁的判据用它** ⇒ 与 `halt_on_error` 无关 ⇒ recover 模式下照样抓得到 |

**判定 = 口径②（runtime error 条数 > 0 ⇒ 判红）**，并叠加三条**守门**
（否则门禁会在下列三种情形给出**绿灯** ⇒ 假绿）：

1. **旗串自检失败** —— 核验不到 `-fsanitize=<name>` 真的在**每一条**编译命令里
   ⇒ 不产出读数（"消毒器跑过了"这句话没有证据支撑）；
2. **ctest 失败数 > 0** —— 用例本身红了；
3. **门禁自身执行失败或墙钟预算耗尽** —— 超时 ⇒ 门禁**自己**判红
   （不把超时伪装成"用例失败"，也不借用常规 ctest 的 `TIMEOUT 300`）。

**runtime error 条数的构成**（逐条可清点）：

| 计数 | 口径 | 计入判据 |
|---|---|---|
| UBSan `runtime error:` 行 | 一行 = 一次 UB | ✅ |
| ASan `ERROR: AddressSanitizer:` 报告块 | 一块 = 一次内存错误 | ✅ |
| LSan `ERROR: LeakSanitizer:` 报告块 | 一块 = 一次泄漏 | ✅ |
| UBSan `SUMMARY: UndefinedBehaviorSanitizer:` 行 | **同指**上方某次错误 | ❌（否则同一次错误被数两遍）⇒ 单独计数、单独报出 |
| TSan `WARNING: ThreadSanitizer:` | 本构型不含 thread | ❌ 计入 runtime error；**单独计数**，> 0 仍判红（守门） |

---

## 3. 复现命令（**可复跑**）

### 3.1 正控：真树 · 联合构型全量

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  cmake --preset asan-ubsan -B build/w29_asan_ubsan && \
  cmake --build build/w29_asan_ubsan -j 8 && \
  python3 tools/sanitizer_gate.py \
      --build-dir build/w29_asan_ubsan --config asan-ubsan \
      --run --jobs 8 --timeout 3600 --ctest-timeout 1800"
```

> ⚠ **为什么用 `cmake --preset asan-ubsan -B build/w29_asan_ubsan`**：
> `CMakePresets.json` 是**只读面** ⇒ 用 `-B` **覆盖**预设的 `binaryDir`，
> 既复用预设的全部缓存变量（`XF_SANITIZE=address,undefined` / `CMAKE_BUILD_TYPE=Dev`），
> 又**不**碰共享暂存区 `build/asan-ubsan/`、**不**改 `CMakePresets.json`。

### 3.2 量具自检 + 反例自测

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 tools/sanitizer_gate.py --selftest && \
  python3 tests/Unit/Gate/TestSanitizerGate.py"
```

### 3.3 负控：隔离副本（端到端，见 §6）

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && bash build/w29_negctl.sh"
```

### 3.4 自查

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  python3 tools/lint.py --root . && python3 tools/plancheck.py --root . && \
  python3 tools/enccheck.py --root . && python3 tools/dispatch.py --check"
```

---

## 4. 量具自检（**正控 + 负控**，先在"已知答案"上跑通）

### 4.1 探针形态的实测（11 组 · 全部**真编译真运行**）

**为什么要先测形态**：任务书给的示例是「越界读取一个 `unsigned char` 底层类型的枚举值」。
**实测结果是：该形态根本不触发 UBSan（0 条）** ⇒ 若照抄示例写正控，量具会**恒空**
（「阳性断言全红 + 阴性断言全绿」正是"提取器恒空"的故障签名）。

| # | 探针形态 | UBSan `runtime error` 行数 |
|---|---|---|
| a | `enum class E : unsigned char` · **局部变量**装载 | **0** |
| b | `enum class E`（无固定底层类型）· **局部变量**装载 | **0** |
| c | 有符号整数溢出（`y * 2147483647 * 2`） | **1** |
| d | 干净程序 | **0** |
| e | C 风格 `typedef enum E {…} E;` · **局部变量**装载 | **0** |
| f | C 风格 `typedef enum E : int {…} E;` · **局部变量**装载 | **0** |
| g | C 风格 `typedef enum E : unsigned char {…} E;` · **局部变量**装载 | **0** |
| h | 无固定底层类型 · **运行时来源** · **局部变量**装载 | **0** |
| i | `: int` · **运行时来源** · **局部变量**装载 | **0** |
| j | `: unsigned char` · **运行时来源** · **局部变量**装载 | **0** |
| k | 无固定底层类型 · **运行时来源** · **结构体字段**装载 | **1** ✅ |

**三条实测结论**（均与标准一致，且**独立复现**了裁定 198 的机制）：

1. **固定底层类型 ⇒ 该值合法 ⇒ 不是 UB**（a/f/i/j 全部 **0**）
   ⇒ 任务书示例里的「`unsigned char` 底层类型」**恰恰是不会触发的那一种**。
   ⇒ 这也**独立佐证**了裁定 198 的根因结论：给公共枚举加固定底层类型之后，
   同样的越界读取**不再**是 UB ⇒ UBSan 不再报 ⇒ 那 10 个红灯消失。
2. **值必须来自运行时**（h vs k：常量来源会被 GCC 折叠掉 ⇒ 0 条）。
3. **装载必须不可折叠**（局部变量被折叠 ⇒ 0 条；**结构体字段**装载 ⇒ 1 条）
   ⇒ XF 那 10 个历史红灯的形态正是"结构体字段装载"。

**正控探针（k 形态）的真实输出**（逐字）：

```
build/w29_probe/k_rt_field.cpp:7:43: runtime error: load of value 200, which is not a valid value for type 'E'
```

**与历史证据件的对照**：隔离副本负控（§6）打出的那一条，与
`docs/DEFECTS/evidence/enum_fixed_underlying_type.md:523` 记录的
`src/Linalg/Eigen/Eigen.cpp:2044:19: runtime error: load of value 99, which is not a valid value for type 'XfEigenKind'`
**同一处、同一句式** ⇒ 说明本门禁抓到的就是**那类**错误。

### 4.2 工具自带的 `--selftest`（**真探针** ⇒ 正控必须命中、负控必须 0 条）

```
sanitizer_gate --selftest: 量具自检（正控 = 真探针 / 负控 = 干净输入）
  编译器: /usr/bin/g++
sanitizer_gate --selftest: asserts=23 failed=0
```

| 组 | 内容 | 断言数 |
|---|---|---|
| 正控 1 | 枚举越界读取（结构体字段装载 · 无固定底层类型）⇒ **必须** ≥ 1 条 + 行号 > 0 + 消息含 `not a valid value for type` | 8 |
| 负控 1 | 同形态 + 固定底层类型 ⇒ **必须** 0 条 ⇒ 判绿 | 4 |
| 正控 2 | 有符号整数溢出 ⇒ **必须** ≥ 1 条 | 3 |
| 负控 2 | 干净程序 ⇒ **必须** 0 条 ⇒ 判绿 | 4 |
| 判据 | 空输入 ⇒ 守门判红（不可推定为绿） | 2 |
| 输出 | 同一输入两次渲染逐字相同 + deterministic 档无耗时行 | 2 |
| **合计** | | **23**（`failed=0`） |

---

## 5. 真树实测读数（联合构型 · 全量）

### 5.1 构建

| 项 | 实测 |
|---|---|
| configure | **rc=0**（`cmake --preset asan-ubsan -B build/w29_asan_ubsan`） |
| 项目自带的防假绿自检 | **消毒器自检通过**（2 个消毒器 `[address,undefined]` · 存在 + 形状 + 逐目标 **59** 个 · 编译/链接双侧） |
| build | **rc=0** · ninja 目标 **182** · 墙钟 **1:26.12**（`/usr/bin/time -v`） |
| 旗串自检（本门禁 · 独立复核） | `compile_commands.json` **123** 条编译命令 · `-fsanitize=address` **123/123** · `-fsanitize=undefined` **123/123** ⇒ **通过** |

### 5.2 门禁报告（**原文**）

```text
XF 消毒器门禁报告
========================================================================
构型标识      : asan-ubsan · 消毒器=address,undefined · 构建类型=Dev
编译器        : c++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0
编译器 ID/版本: GNU 15.2.0
消毒器开关    : XF_SANITIZE=address,undefined → -fsanitize=address -fsanitize=undefined
源码时点      : git 61061d0 · 工作树 有未提交改动
旗串自检      : 来源 compile_commands.json · 编译命令 123 条 · 命中 address 123/123 · undefined 123/123 ⇒ 通过
CTest 结果    : 74 项 · 通过 74 · 失败 0
runtime error : 0 条（UBSan 0 · ASan 0 · LSan 0） · 去重后 0 条
判据口径      : 口径②（runtime error 条数 > 0 ⇒ 判红）；口径①（ctest 失败数）作为守门条件一并计入

判定          : 绿（门禁通过）
耗时          : 171.0 s   [非确定性字段 · 不参与判定 · 消毒器构型的耗时不是性能数据]
```

### 5.3 读数的三要素（口径 · 时点 · 范围）

| 要素 | 取值 |
|---|---|
| **口径** | runtime error 条数 = UBSan `runtime error:` 行 + ASan/LSan `ERROR:` 报告块（**不含** UBSan `SUMMARY:` 行） |
| **时点** | commit **`61061d0`**（`master`）· 工作树**有未提交改动**（见下注 · **均不涉及编译输入**） |
| **范围** | `build/w29_asan_ubsan/`（`asan-ubsan` 预设 · `XF_SANITIZE=address,undefined` · `CMAKE_BUILD_TYPE=Dev`）· **全量** ctest **74 项** |

> ⚠ **工作树差异不涉及编译输入**（实测 `git status --porcelain`）：
> 未提交项为**纯文档**（`txt/XF/14_…md` 的修改 + 若干在途证据件）
> 与本项新增的两个**门禁脚本**（`tools/sanitizer_gate.py` ·
> `tests/Unit/Gate/TestSanitizerGate.py`，二者**不参与编译**）
> ⇒ ⇒ **`include/` `src/` `tests/` `cmake/` 与构建脚本零改动**
> ⇒ ⇒ 本次 ctest 读数对应的就是 commit **`61061d0`** 的代码。
> （具体未提交条目数随并发组员的在途文件增减而变，故此处只声明**性质**。）

> ⚠ **74 vs 68 的差是"树前进了"，不是构型差异**（实测核对）：
> `git diff 2b00e3f..HEAD -- tests/CMakeLists.txt | grep -c '^+.*add_test'` = **6**，
> `grep -c '^-.*add_test'` = **0** ⇒ 历史那 68 项的基线之后**新增注册 6 个** ctest
> （`gate_premise` / `gate_premise_exempt` / `gate_failmatrix_expiry_selftest` /
> `gate_determinism_sources_selftest` / `gate_xref_anchor` / `gate_xref_anchor_selftest`）
> ⇒ **68 + 6 = 74** ✅ 与本次实测的 74 项吻合。

### 5.4 ⚠ **耗时不可当性能数据**

- 本次 ctest 段墙钟 **171.0 s**（联合构型 `asan-ubsan` · `-j 8` · 四次复跑实测
  **164.1 / 165.8 / 171.0 / 172.3 s** ⇒ 波动 ±3% ⇒ **离散度本身就说明它不是稳定量**），
- 对照：无消毒器的 `dev` 构型同一套用例在历史取证里是 **66.93 s**
  （`docs/DEFECTS/evidence/sanitizer_baseline.md` §4.0），
  两者**不可比** ⇒ 消毒器构型的任何耗时**都不得进入基准基线**
  （`CMakePresets.json` 的 `release` 预设已写明该纪律）。

---

## 6. 端到端负控（**判据有牙齿**的证明）

**做法**（主树**不被改动**）：

1. 复制源码树到隔离副本 `build/w29_negctl/`（**不含** `build/` 与 `.git`）；
2. 在**副本**里把 `typedef enum XfEigenKind : int {` 改回 `typedef enum XfEigenKind {`
   （= **还原裁定 198 修复前的形态** ⇒ 制造一个**真实的** UBSan `enum` 越界读取）；
3. 用**联合消毒构型**构建副本（configure rc=0 · build rc=0 · 消毒器自检通过）；
4. 用**主树那份**门禁脚本（`tools/sanitizer_gate.py`）跑副本的 ctest。

**实测结果**：

```text
XF 消毒器门禁报告
========================================================================
构型标识      : asan-ubsan-negctl · 消毒器=address,undefined · 构建类型=Dev
编译器        : c++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0
编译器 ID/版本: GNU 15.2.0
消毒器开关    : XF_SANITIZE=address,undefined → -fsanitize=address -fsanitize=undefined
源码时点      : git 61061d0 · 工作树 上层仓库（根非仓库根 ⇒ SHA 与本树内容不对应）
旗串自检      : 来源 compile_commands.json · 编译命令 123 条 · 命中 address 123/123 · undefined 123/123 ⇒ 通过
CTest 结果    : 4 项 · 通过 2 · 失败 2
runtime error : 2 条（UBSan 2 · ASan 0 · LSan 0） · 去重后 1 条
判据口径      : 口径②（runtime error 条数 > 0 ⇒ 判红）；口径①（ctest 失败数）作为守门条件一并计入

runtime error 命中（逐条 · 文件:行 + 逐字内容）：
  [UBSAN] (unit_linalg_eigen) src/Linalg/Eigen/Eigen.cpp:2044:19: runtime error: load of value 99, which is not a valid value for type 'XfEigenKind'
  [UBSAN] (unit_linalg_eigen_block) src/Linalg/Eigen/Eigen.cpp:2044:19: runtime error: load of value 99, which is not a valid value for type 'XfEigenKind'

判红理由：
  · runtime error 条数 2 > 0（UBSan 2 · ASan 0 · LSan 0） ⇒ 判红（判据口径 ②）
  · ctest 失败用例 2 个 ⇒ 判红
  · ctest 退出码 8（非 0）⇒ 判红

判定          : 红（门禁不通过）
耗时          : 0.7 s   [非确定性字段 · 不参与判定 · 消毒器构型的耗时不是性能数据]
```

**结论**：门禁在**真构型、真 ctest、真消毒器**下**判红**，并**逐字指名**到
`src/Linalg/Eigen/Eigen.cpp:2044:19` —— 与历史证据件
`enum_fixed_underlying_type.md:523` 记录的**同一处、同一句式**
⇒ ⇒ 这不是"扫描器在合成文本上能匹配"，而是"**门禁在真树上抓得住真 UB**"。

> ⚠ **副本的"源码时点"标注**：`build/w29_negctl/` 是仓库**子目录** ⇒
> `git -C` 会**向上**找到上层仓库 ⇒ 工具会把时点标成
> 「上层仓库（根非仓库根 ⇒ SHA 与本树内容不对应）」⇒ **不谎报** SHA。
> （这是本轮实测发现并当场修正的一处口径失真，见 §9 决定 8。）

---

## 7. 反例自测（`tests/Unit/Gate/TestSanitizerGate.py`）

```
TestSanitizerGate: asserts=84 failed=0
```

| 组 | 覆盖内容 | 断言数 |
|---|---|---|
| 1 `--help` | 16 个参数**逐个**在帮助文本里出现 + 口径说明在 | 18 |
| 2 默认档 | **不构型、不跑**（`rc=2`「未执行」）+ **不创建构建目录** + 命令回显**不含绝对路径** | 7 |
| 3 扫描器 · 阳性 | UBSan 行 ⇒ 1 条 · 路径相对化 · 行 2044 · 列 19 · **逐字内容**保留 | 6 |
| 4 扫描器 · 阴性 | 干净 ctest 输出 ⇒ 0 条 · 取到总数/失败数 | 3 |
| 5 扫描器 · ASan | 报告块的定位在**栈帧**里 ⇒ 必须抽到 `文件:行` | 3 |
| 6 扫描器 · LSan | 单独一类（泄漏），**不**混进 ASan 计数 | 2 |
| 7 扫描器 · TSan | 单独计数，**不**混入 runtime error 计数 | 2 |
| 7b 扫描器 · ctest 前缀 | `1: src/…` 的「用例序号: 」前缀**必须剥掉** + 命中**指名来源用例** | 4 |
| 7c 归因按序号 | 并行跑时输出交错 ⇒ 归因必须**按前缀序号查表**（不得按"最近一个 Start"猜） | 3 |
| 8 判据有牙齿 | 正控红 / 负控绿 / 旗串失败红 / ctest 失败红 / 超时红 / 摘要缺失红 | 7 |
| 9 输出确定性 | 两次渲染逐字相同（deterministic 档）+ 非 deterministic 档**只差耗时行** | 4 |
| 10 无绝对路径 | 输出里**不得**出现仓库根 / `/mnt/` / `/home/` / `/usr/` | 4 |
| 11 命中格式 | 必须打印**文件:行** + **逐字内容** | 2 |
| 12 旗串自检有牙齿 | 有命令缺旗串 ⇒ 红；无命令可核验 ⇒ 红 | 3 |
| 13 自管超时 | 墙钟耗尽 ⇒ 报超时 + 退出码非 0；预算充足 ⇒ 不报超时 | 4 |
| 14 真触发 | **真编译真运行**的 3 个探针（越界 ⇒ 红 / 固定底层类型 ⇒ 绿 / 干净 ⇒ 0 条） | 7 |
| 15 工具自检 | `--selftest` ⇒ `rc=0` · `failed=0` · 断言数 ≥ 12 | 5 |
| **合计** | | **84**（`failed=0`） |

> ⚠ **探针独立于被测工具**：本文件自带探针源码（**不复用** `tools/sanitizer_gate.py`
> 里的常量）⇒ 工具的探针若写错，本文件仍能独立验证判据 ⇒ **不循环论证**。

---

## 8. 自查（对既有门禁**零增量红灯**）

| 门禁 | 命令 | 实测 | rc |
|---|---|---|---|
| lint | `python3 tools/lint.py --root .` | 扫描 **236** 文件 · **0 处** | **0** |
| plancheck | `python3 tools/plancheck.py --root .` | 扫描 **199** 文件 · **0 处** | **0** |
| enccheck | `python3 tools/enccheck.py --root .` | 扫描 **409** 个文本文件 · **0 处**（替换字符 0 · 非 UTF-8 0）<br>（基数随并发组员的在途文件增减而变，**本项三个新文件的编码均已单测**，见下） | **0** |
| dispatch（写面） | `python3 tools/dispatch.py --check` | 队列 **239** 项 · 校验通过 | **0** |

**扫描面覆盖的证明**（不是"我的文件恰好没被扫到"）：

```
tools/sanitizer_gate.py: lint 扫描面内=True · plancheck 扫描面内=False
tests/Unit/Gate/TestSanitizerGate.py: lint 扫描面内=True · plancheck 扫描面内=False
lint 扫描基数=236 · plancheck 扫描基数=199
```

⚠ **如实说明**：`plancheck.py` 的扫描面**只含 `.h` / `.cpp`**（`tools/plancheck.py:194`）
⇒ 本次新增的两个 `.py` **不在 plancheck 的扫描面内** ⇒ ⇒ **对 plancheck 的增量为 0**
（不是"扫过且 0 处"，是"不扫"）；`lint.py` 的扫描面**含 `.py`**（`tools/lint.py:330`）
⇒ 我的两个 `.py` **被 lint 实扫**且 **0 处**。

**编码自检**（逐字节判定）：

```
tools/sanitizer_gate.py: bytes=57436 lines=1141 crlf=0 bom=False ufffd=0
tests/Unit/Gate/TestSanitizerGate.py: bytes=23909 lines=440 crlf=0 bom=False ufffd=0
```

⇒ **UTF-8 · LF · 无 BOM · 无 U+FFFD**（与 `tools/lint.py`、`tests/Unit/Gate/TestXrefAnchor.py`
逐项一致）。

---

## 9. 决定 + 依据 + 反向风险（**技术决策由组员按判断做，并留痕**）

| # | 决定 | 依据 | 反向风险 |
|---|---|---|---|
| 1 | **判据用口径②（runtime error 条数 > 0 ⇒ 判红）**，口径①（ctest 失败数）只作守门 | UBSan **默认不中止** ⇒ recover 模式下口径①会**报绿**；口径②与 `halt_on_error` 无关 | 若只看口径②，**非消毒器原因**的失败用例不会触发 runtime error 计数 ⇒ 故叠加口径①作守门（两条都要） |
| 2 | 门禁**自管墙钟预算**（`--timeout`）+ **自管用例超时**（`--ctest-timeout`）+ **默认不构型/不跑**（`--run` 才跑） | 联合构型 ctest 实测 **171.0 s**（全量 · 四次复跑 164.1 / 165.8 / 171.0 / 172.3 s）⇒ 常规 ctest 的 `TIMEOUT 300` 在**更慢的机器/更满的负载**下会**假红**；默认跑 ⇒ 会误触发长任务 | 默认不跑 ⇒ 有人只跑不带 `--run` 会得到 `rc=2`（"未执行"）⇒ **不会**被误当成"通过"（`rc=2` 明确区别于 `rc=0`） |
| 3 | 门禁**不进常规 ctest**（本次**不**改 `tests/CMakeLists.txt`） | 联合构型 ctest 慢 ⇒ 进常规 ctest 会假红；而**反例自测**只跑 3 个秒级探针 ⇒ 可以进 | 反例自测**未**接入 ctest ⇒ 门禁本身无人自动跑 ⇒ 待负责人接线（§10） |
| 4 | **旗串自检**独立于项目自检（读 `compile_commands.json` 逐条核对） | 项目自检在**配置期**；门禁在**运行期**复核 ⇒ 两处独立 ⇒ 一处失效还有一处兜底（XK 假绿同族形态的防线） | 若将来改用非 Ninja 生成器且无 `compile_commands.json`，退到 `flags.make` 扫描 ⇒ 覆盖面可能变窄（但**核验不到仍判红**，不会静默放行） |
| 5 | 输出**不含时间戳、不含绝对路径**；耗时单独一行并标 `[非确定性字段]`，另提供 `--deterministic` 把它去掉 | 门禁输出要能被负责人**逐字比对**、要能写进证据件 | 耗时行本身**不逐次相同** ⇒ 若有人直接 diff 两次默认输出会看到差异 ⇒ 故同档提供 `--deterministic`（该档输出**逐次逐字相同**，已实测） |
| 6 | 命中**指名来源用例**（按 ctest `-V` 的**用例序号前缀**查表，不按"最近一个 Start"猜） | 只给文件:行，读者还要自己去猜是哪个用例 ⇒ 归因成本高；且 `-j N` 并行时输出**交错** ⇒ "最近一个 Start"**不可靠**（实测两次复跑分别归到 `unit_linalg_eigengeneral` 与 `unit_linalg_eigen_shift`） | 归因依赖 ctest `-V` 的输出形态 ⇒ 若将来换 ctest 版本改了前缀格式 ⇒ 归因会**丢失**（但**不影响判据**：计数与定位都不依赖它） |
| 7 | **正控探针**不用任务书举例的 `unsigned char` 固定底层类型形态 | 实测该形态 **0 条**（§4.1 a/g/j 行）⇒ 照抄会得到"恒空量具" | 与任务书举例不一致 ⇒ 已在本文件 **§4.1** 用 11 组实测数据说明取舍依据（不是凭据，是实测） |
| 8 | 隔离副本负控放在仓库的 `build/w29_negctl/`（**主树不被改动**），且**用主树那份**工具跑 | 工具一律用主树那份 ⇒ 副本里的旧工具不会给出假结论 | 副本落在仓库 `build/` 下 ⇒ `git -C` 会向上找到上层仓库 ⇒ 工具把时点标成「上层仓库（根非仓库根 ⇒ SHA 与本树内容不对应）」⇒ **不谎报**（本轮实测发现并当场修正） |
| 9 | **命令回显与计划档一律相对化**构建目录（仓库内 ⇒ `build/…`） | 终检实测抓到：回显里的**绝对构建目录**让"输出不含绝对路径"这条承诺**破掉**（本轮当场修正，并加了回归断言） | 构建目录在**仓库外**时只能显示绝对路径（不可避免）⇒ 此时报告照实显示，不假装没有 |

---

## 10. 遗留与接线事项（**待负责人**）

1. **接线 `tests/CMakeLists.txt`**（归负责人）：建议
   `add_test(NAME gate_sanitizer_selftest COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestSanitizerGate.py)`
   —— 该自测只跑 3 个秒级探针，**不会**撞 `TIMEOUT 300`。
2. **队列项 `JOINT-SANITIZER-GATE`** 的 `owns` 目前只登记了
   `docs/DEFECTS/evidence/joint_sanitizer_gate.md`（`docs/BACKLOG/queue.json:6243-6245`）；
   本次新增的 `tools/sanitizer_gate.py` 与 `tests/Unit/Gate/TestSanitizerGate.py`
   **未登记写面** ⇒ 建议负责人把这两个路径补进该队列项的 `owns`
   （**队列文件不是本项写面**，故组员**未**改动）。
3. **`CMakePresets.json` 的 `asan-ubsan` 预设描述**里仍写着
   「已知基线：联合构型下有 10 个 UBSan `enum` 越界读取红灯 … 在根因修掉前本预设**不是**门禁」
   （`CMakePresets.json:72`）⇒ 根因**已修完**（裁定 198）且本项已把该构型**升为门禁**
   ⇒ 那句描述**已过期**，但 `CMakePresets.json` 是**只读面** ⇒ 留给负责人。
4. **未实测项（如实标注）**：
   - `asan` / `ubsan` / `tsan` **单值**构型下的同一门禁读数 —— **未实测**（本项只做联合构型）；
   - **CI 接线**（门禁在 CI 的触发时机与超时预算）—— **未实测**（本仓无 CI 配置可核）；
   - **MacOS / clang** 上的读数 —— **未实测**（本环境只有 WSL/gcc）。

---

## 11. 附：本次落下的临时文件（**均在 `build/` 下 · 已 gitignore · 可删**）

| 文件 | 用途 |
|---|---|
| `build/w29_build.sh` | 联合构型配置 + 构建 + 旗串自检（输出见本文件 §5.1） |
| `build/w29_gate_run.log` | 正控门禁报告（原文） |
| `build/w29_negctl.sh` / `build/w29_negctl_*.txt` / `build/w29_negctl_gate.log` | 端到端负控（隔离副本 + 报告原文） |
| `build/w29_probe*.sh` / `build/w29_probe/` | 11 组探针形态实测（§4.1） |
| `build/w29_gates.sh` / `build/w29_{lint,plancheck,enccheck,dispatch}.txt` | 自查留痕 |
| `build/w29_final_runs.sh` / `build/w29_enc.py` / `build/w29_insert.py` / `build/w29_group_counts.py` | 最终复跑脚本 / 编码自检 / 报告插入 / 逐组断言数统计 |
| `build/w29_asan_ubsan/` | 联合构型构建目录（**共享暂存区 `build/asan-ubsan/` 未被使用**） |
| `build/w29_negctl/` | 隔离副本（含其自身的构建目录） |
