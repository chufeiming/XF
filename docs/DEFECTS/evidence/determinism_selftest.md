# G8 确定性门禁 · 自证证据（`tools/determinism.py`）

> **本文件是门禁自检纪律的落地物**（`tools/lint.py` 头注：「任何一条规则的『新增即红』承诺，
> 都必须有一条**能触发它的反例测试**，否则该规则视为未验证」）。
> 记录时间：2026-10-20　执行环境：**WSL Ubuntu-26.04**（`python3 3.14.4` / `g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0`）
> 执行人：组员（`worker-det`）　最后复验与裁定：项目负责人。
>
> ⚠ **本文档里的每个数字都是实跑出来的**。凡未实跑到的，一律写「**未实测**」，
> 不写"预期值"充数（`docs/DEFECTS/README.md` 经验 3/4/5 的同一条纪律）。

---

## 0. 这份文件是什么

`txt/XF/01_工程与代码规范.md §3` 的门禁表承诺了 **G8 ⇒ `tools/determinism.py`**，
而该文件**一直不存在** ⇒ CI 上这一门禁**根本没有跑**，却看上去"门禁全过"——
这正是 `txt/XF/24_安全与稳健性设计.md §8` 说的**门禁假绿**。

XF 的**头号技术主张就是确定性**（`23 篇 §2`）：同一输入 + 任意线程数 ⇒ 逐位相同的输出。
代价是确定性模式下峰值并行效率低 5–15%，XF 明确选确定性。
⇒ G8 就是这条主张的**可执行形态**。

| 项 | 值 |
|---|---|
| 工具 | `tools/determinism.py`（rev2） |
| 零第三方依赖 | 只用 Python 3 标准库；`python3 -I`（隔离模式，不读 site-packages）实跑通过（§4） |
| 当前树实跑 | `python3 tools/determinism.py --root .` ⇒ **退出码 0、违规 0 处**（§2） |
| 自证 | `python3 tools/determinism.py --selftest` ⇒ **退出码 0**；四条不变性**各有一条确定性反例**（§3） |
| 幂等 | 同树连跑 4 次，stdout **逐字节相同**（md5 `182232b4f1ee13b0653756f43cb5fc9d`）（§4） |
| 已接线？ | ❌ **未接线**（ctest 接线归负责人，见 §8） |

---

## 1. 工具与判据

### 1.1 四条不变性（逐条独立判据）

| 编号 | 名称 | 判据（逐位） | 比较次数（每用例） |
|---|---|---|---|
| **I1** | 线程数不变性 | 同一入口在 1/2/4/8 个**并发执行器线程**下跑同一输入 ⇒ 每个线程的结果**逐位相同**于串行参考 | 1+2+4+8 = 15 |
| **I2** | 重复不变性 | 同一输入在同一进程内重复 **100** 次 ⇒ 每次结果**逐位相同** | 100 |
| **I3** | 跨进程不变性 | 同一输入在**两个独立进程**里跑 ⇒ stdout **逐字节相同** | 1 |
| **I4** | 域划分不变性 | 同一输入在 1/2/4/8 个装配域下（行→域归属不同、数值按域分块写入）⇒ 结果**逐位相同** | 4 |

合计 **每用例 120 次比较**；19 个用例 ⇒ **2280 次**（实测值，§2）。

### 1.2 逐位比较的实现形态（为什么不是容差比较）

被测入口的**输出缓冲原始字节**由 C++ 侧转成**十六进制**逐字节打印
（`DET <case> <mode> <tag> <nbytes> <hex>`），Python 侧把 hex 解回 **bytes** 再做**逐字节**比较。

⇒ **不经过任何浮点文本格式化**（`%.17g` 之类）⇒ 位差异不会被四舍五入吃掉；
也不存在"散列碰撞"掩盖差异的可能（比的是完整结果字节，不是散列值）。

### 1.3 被测面（19 个用例）

| 族 | 用例 | 被测入口 |
|---|---|---|
| SpMV | `spmv_sym` `spmv_gen` | `XfMat_SpMV`（`src/Linalg/Sparse/Csr.cpp`） |
| 转置 SpMV | `spmvt_sym` `spmvt_gen` | `XfMat_SpMVTranspose` |
| 排序 | `order_amd_sym` `order_amde_sym` `order_colamd_sym` `order_rcm_sym` `order_nd_sym` `order_nds_sym` `order_amd_gen` | `XfOrder_Create`（`src/Linalg/Ordering/Ordering.cpp`） |
| 预条件 | `ilu0_gen` `ilu0_sym` `iluk_gen` `ilut_gen` `ic_sym` `jacobi_gen` | `XfPrecond_Create` / `XfPrecond_Apply` |
| 直解 | `solve_lu_gen` `solve_ldlt_sym` | `XfMat_Solve`（`src/Linalg/Solve/Solve.cpp`） |

矩阵：12×12 网格的 5 点 Laplacian（n = 144），对角 4.0、邻接 −1.0 ⇒ 严格对角占优 ⇒ SPD。
排序族**一律用对称存储**（XF 的存储契约：对称矩阵**只存下三角**），
**唯一**用全存储的排序用例是 `order_amd_gen`——原因见 **§6**。

### 1.4 退出码语义（与 `tools/deadopts.py` 同口径）

| 码 | 含义 | 触发条件 |
|---|---|---|
| **0** | 通过 | 四条不变性全部成立 |
| **1** | 判红 | 发现**逐位差异**（或用例执行失败：状态码非 `XF_OK`） |
| **2** | 门禁**自身不可用** | 找不到编译器 / 编译失败 / **源文件基数为 0** / **用例基数为 0** / **比较基数为 0** / 参数错 |

> ⚠ **rev2 的一处语义细化（已报负责人裁定）**：基数为 0 的退出码由 **1 改为 2**，
> 与 `tools/deadopts.py`（G10）同口径——「扫了 0 个公共头」在 G10 里是 **2**，不是 1。
> 理由：CI 需要区分「**代码有问题**」（1）与「**门禁没跑起来**」（2）。
> **改前改后都非 0 ⇒ 这不是放宽**；`--selftest` 里已把这条做成硬断言（§3.4）。

### 1.5 本门禁**明确不查**什么（写在这里是为了不让"门禁全过"被误读）

- ✗ **不查浮点容差内的差异**——只比逐位。数值精度由各单测的容差判据负责。
- ✗ **不查结果是否正确**——正确性由各单测的**独立 oracle** 负责。本门禁只问"同输入是否同输出"。
- ✗ **不查内存安全/数据竞争**——那是 G7（ASan/TSan）的职责。
- ✗ **不查跨编译器/跨机器一致**——只在本机同一次构建内比。
- ✗ **不查 XF 内部是否真的开了 N 个线程**——XF 的 `XfPool_ForEach` 当前是
  **在调用线程直接执行**（不真并行）⇒ XF **没有**"线程数"参数可传给被测入口。
  ⇒ 本工具**自己搭一个多线程执行器**（标准库 `std::thread`），把**同一个入口并发地跑 N 次**
  （每个线程一份独立数据），验证**并发执行下的结果**与串行结果**逐位相同**。
  ⇒ **诚实的边界**：本门禁**不能**证明"XF 内部开 8 线程时结果不变"（它现在根本不开线程），
  它证明的是"**并发**执行时结果不变"。

---

## 2. 当前树实跑（逐条数字）

**命令**（WSL Ubuntu-26.04，仓库根）：

```
$ cd /mnt/e/MiniMax/XF
$ python3 tools/determinism.py --root . > build/det_final.out 2> build/det_final.err
$ echo $?
```

**实测输出（stdout 原文）**：

```
determinism: G8 确定性门禁（**逐位比较**；不查浮点容差内的差异）
determinism:   网格        12×12（n=144）5 点 Laplacian
determinism:   用例        19 个
determinism:   线程数      1, 2, 4, 8
determinism:   重复        100 次
determinism:   域数        1, 2, 4, 8
determinism:   比较次数    2280（全部为**逐字节**比较）
  spmv_sym       参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  spmv_gen       参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  spmvt_sym      参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  spmvt_gen      参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  order_amd_sym  参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  order_amde_sym 参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  order_colamd_sym 参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  order_rcm_sym  参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  order_nd_sym   参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  order_nds_sym  参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  order_amd_gen  参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  ilu0_gen       参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  ilu0_sym       参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  iluk_gen       参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  ilut_gen       参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  ic_sym         参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  jacobi_gen     参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  solve_lu_gen   参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
  solve_ldlt_sym 参考   1152 B | 线程数[1,2,4,8]=同 | 重复[100]=同 | 跨进程=同 | 域数[1,2,4,8]=同
determinism: 判绿（四条不变性全部成立：线程数 / 重复 / 跨进程 / 域划分）
```

**stderr**：0 字节（实测 `wc -c` = 0）。
**退出码**：**0**（实测）。

> **本节的输出是 `build/det_v2.out` 的逐字抄录**（该文件在 `build/` 下，被 gitignore，不入库；
> md5 = `182232b4f1ee13b0653756f43cb5fc9d`，与 §4 的四次运行**同哈希**）。
> 复核请重跑 §7 的 ① 并与本节**逐字比对**。
> 实测时该次运行的树状态：`git HEAD = 651918034e0d2d33b720ae0d6cf19f4e70873507`，
> 工作区有并行改动（`include/XF/Linalg/Precond.h`、`src/Linalg/Precond/Precond.cpp`、
> `tests/CMakeLists.txt`、`tests/Unit/Linalg/TestPrecond.cpp`、`tools/deadopts.py` 已改，
> `include/XF/Linalg/Iter.h`、`tests/Unit/Linalg/TestPrecondAmg.cpp` 为新增未跟踪）。
> ⇒ **§2 的数字是"该时刻的快照"**；判据本身不变（`--selftest` 的反例在任意时刻都必然触发）。

### 2.1 逐条判据的实测数字

| 判据 | 实测结论 | 实测数字 |
|---|---|---|
| I1 线程数不变性 | 成立 | 19/19 用例 = 同；线程数 {1,2,4,8}；比较 19×15 = **285** 次 |
| I2 重复不变性 | 成立 | 19/19 用例 = 同；重复 100 次；比较 19×100 = **1900** 次 |
| I3 跨进程不变性 | 成立 | 19/19 用例 = 同；比较 **19** 次（每用例两次独立进程） |
| I4 域划分不变性 | 成立 | 19/19 用例 = 同；域数 {1,2,4,8}；比较 19×4 = **76** 次 |
| **合计** | — | **2280** 次逐字节比较，**0** 处差异，**0** 处违规 |
| 参考缓冲长度 | — | 19 个用例均 **1152 B**（= 144×8 B；排序用例是 perm+invPerm 各 144×4 B） |

---

## 3. 反例自测（`--selftest`）：每条不变性都有**确定性**反例

样本**只落在 `build/determinism/` 之下**（`build/` 被 gitignore ⇒ 不进仓库），
样本源码以字符串常量写在 `tools/determinism.py` 的 `VIOLATION_SRC` 里 ⇒ **可复现**。

### 3.1 实测输出（原文）

```
$ python3 tools/determinism.py --selftest
determinism --selftest: 反例自测（违规样本 vs 正例样本）
determinism --selftest: 样本源码内置于 tools/determinism.py（可复现）；样本只落在 build/ 之下，不进仓库
determinism --selftest: 正例（真探针）比较 2280 次，差异 0 处
determinism --selftest: 反例 viol_i1 ⇒ 比较 28 次，差异 11 处，命中不变性 ['I1']
determinism --selftest: 反例 viol_i2 ⇒ 比较 28 次，差异 7 处，命中不变性 ['I2']
determinism --selftest: 反例 viol_i3 ⇒ 比较 28 次，差异 28 处，命中不变性 ['I1', 'I2', 'I3', 'I4']
determinism --selftest: 反例 viol_i4 ⇒ 比较 28 次，差异 4 处，命中不变性 ['I4']
determinism --selftest: 反例 viol_racy（无锁共享累加器）比较 28 次，差异 15 处（条数随调度变化 ⇒ 只断言「抓到过」，不锁定条数）
determinism --selftest: 源文件基数为 0 ⇒ 退出码 2（应非 0：扫了 0 个待测实现不是「通过」）
determinism --selftest: 用例基数为 0 ⇒ 退出码 2（应非 0：什么都没比却显示通过不是「通过」）
determinism --selftest: 比较器自证 ✓（差 1 bit 报出、同字节不报）
determinism --selftest: 逐条不变性自证 ⇒ I1/I2/I3/I4 各有一条**确定性**反例，且 I1/I2/I4 的反例**只**命中目标（⇒ 四条判据彼此可区分）
determinism --selftest: 通过（每条规则都有能触发它的反例）
```

**退出码**：**0**（实测）。**stderr**：0 字节（实测）。

### 3.2 五个反例的设计（**为什么是五个，而不是一个**）

| 反例 | 破的是 | 载荷 | 确定性？ |
|---|---|---|---|
| `viol_i1` | I1 线程数不变性 | 结果 = **线程号** | ✅ 确定性 |
| `viol_i2` | I2 重复不变性 | 结果 = **重复次数** | ✅ 确定性 |
| `viol_i3` | I3 跨进程不变性 | 结果 = **进程号（PID）** | ✅ 确定性 |
| `viol_i4` | I4 域划分不变性 | 结果 = **域数** | ✅ 确定性 |
| `viol_racy` | （真实形态） | **无锁共享累加器** ⇒ 浮点归约顺序随调度变化 | ❌ 条数随调度变化 |

> **为什么必须另配四条确定性反例**（这是 rev2 补齐的核心）：
> 前任版本只有「一个竞态样本」。**实测竞态样本的差异条数在 287–315 处/轮之间跳**，
> 且在 5 轮连测中**有一轮 I2/I3/I4 全部为 0 命中** ⇒
> 拿它断言「某条不变性必被命中」= **flaky 断言** ⇒ **门禁自己变成不稳定的东西，比没有自证更糟**。
> ⇒ 硬断言改由四条**只依赖一个维度**的确定性反例承担；竞态样本降级为「只断言抓到过」。

### 3.3 硬断言（`--selftest` 的退出码由这些断言决定）

1. **正例**：真探针跑 19 个用例 ⇒ **0 差异**（工具不过灵敏）。
2. **逐条命中**：`viol_i1` ⇒ 必须命中 `I1`；`viol_i2` ⇒ `I2`；`viol_i3` ⇒ `I3`；`viol_i4` ⇒ `I4`。
   任一条未命中 ⇒ 该条判据**视为未验证** ⇒ 退出码 1。
3. **可区分性**：`viol_i1` / `viol_i2` / `viol_i4` **只依赖一个维度**
   ⇒ 断言它们**不得**命中其余三条 ⇒ **证明四条判据彼此可区分**（不是同一个检查换名字）。
   实测：`viol_i1` ⇒ `['I1']`；`viol_i2` ⇒ `['I2']`；`viol_i4` ⇒ `['I4']` ✅
4. **竞态样本**：必须抓到（≥1 处）。
5. **假绿纪律**：源文件基数为 0 ⇒ 退出码 **2**；用例基数为 0 ⇒ 退出码 **2**。
6. **比较器单测**：差 1 bit 必报出（首差下标 = 137）；同字节必不报（返回 −1）。

### 3.4 一处**结构性重叠**（诚实登记，不是缺陷）

`viol_i3` 命中了 `['I1','I2','I3','I4']` **四条**。原因：**I1/I2/I4 的"串行参考值"
也是在另一个进程里取的** ⇒ 任何**进程本地量**（PID、地址、ASLR）都会同时命中它们。

⇒ 这是门禁**结构**的性质，不是误报：门禁**保守**（红了总比绿了安全）。
⇒ 但它带来一个**归因**上的弱点：一条"进程相关"的缺陷会被同时标成 I1/I2/I4。
⇒ **可选的改进方向（未实施，交负责人裁定）**：让 C++ 探针在 `threads` 模式里
**同时输出同进程内的串行参考**（`tag = "ref"`），使 I1 变成**同进程内**比较 ⇒ 归因变干净。
⚠ **本组未实施**：那会改**判据的构造方式**，超出"只执行已定判据"的授权范围。

---

## 4. 幂等 / PYTHONHASHSEED / 零第三方依赖（实测）

```
$ cd /mnt/e/MiniMax/XF
$ python3 tools/determinism.py --root . > build/idem_a.out 2> build/idem_a.err ; echo A_EXIT=$?
$ PYTHONHASHSEED=0    python3 tools/determinism.py --root . > build/idem_b.out 2> build/idem_b.err ; echo B_EXIT=$?
$ PYTHONHASHSEED=12345 python3 tools/determinism.py --root . > build/idem_c.out 2> build/idem_c.err ; echo C_EXIT=$?
$ python3 -I tools/determinism.py --root . > build/idem_iso.out 2> build/idem_iso.err ; echo ISO_EXIT=$?
$ md5sum build/idem_a.out build/idem_b.out build/idem_c.out build/idem_iso.out
$ wc -c build/idem_a.err build/idem_b.err build/idem_c.err build/idem_iso.err
```

**实测输出（原文）**：

```
A_EXIT=0
B_EXIT=0
C_EXIT=0
ISO_EXIT=0
182232b4f1ee13b0653756f43cb5fc9d  build/idem_a.out
182232b4f1ee13b0653756f43cb5fc9d  build/idem_b.out
182232b4f1ee13b0653756f43cb5fc9d  build/idem_c.out
182232b4f1ee13b0653756f43cb5fc9d  build/idem_iso.out
0 build/idem_a.err
0 build/idem_b.err
0 build/idem_c.err
0 build/idem_iso.err
0 total
```

| 纪律 | 验证方式 | 实测结果 |
|---|---|---|
| **幂等**（同一棵树重复运行 stdout 逐字节相同） | 连跑 4 次比 md5 | ✅ 四次**全等**：`182232b4f1ee13b0653756f43cb5fc9d` |
| **不依赖哈希序遍历**（`PYTHONHASHSEED` 变化不改结论） | `PYTHONHASHSEED=0` / `=12345` / 默认，三次比 md5 | ✅ 三次**全等** |
| **零第三方运行时依赖** | `python3 -I`（隔离模式，**不读 site-packages**）实跑 | ✅ 退出码 0，输出与普通跑**逐字节相同** |
| **编译诊断不污染 stdout** | 4 次运行的 stderr 均 0 字节 | ✅ 0 / 0 / 0 / 0 |
| **临时产物落 `build/`** | 探针与样本落在 `<root>/build/determinism/` | ✅ `build/` 已在 `.gitignore` |
| **仓库根不留临时/0 字节文件** | `find . -maxdepth 1 -type f -size 0` | ✅ **无输出**（实测） |
| **通过 G3（`tools/lint.py`）门禁** | `python3 tools/lint.py --root .` | ✅ **本文件 0 告警**（实测输出见下） |

**G3 lint 门禁实测输出（原文，退出码 1）**：

```
  /mnt/e/MiniMax/XF/tools/deadopts.py:218: [L004] 裸分配/释放（一律走 XfMem/XfArena）
  /mnt/e/MiniMax/XF/tools/deadopts.py:828: [L004] 裸分配/释放（一律走 XfMem/XfArena）
lint: 扫描 160 文件，发现 2 处
```

> ⚠ **这 2 处不在本组文件内**（`tools/deadopts.py` 是**另一位组员在飞**的文件，
> 本组无权修改）⇒ **本组交付的两个文件在 G3 门禁下 0 告警**。
> ⚠ 顺带记录：rev2 初版曾在违规样本里 `#include <process.h>`（取 `_getpid`）
> ⇒ 被 L001 判红（`process.h` 不在白名单，`unistd.h` 在）⇒ **已改为只用 POSIX
> `getpid()`**（工具本就 `-lpthread`，非跨平台）⇒ 现 0 告警。
> **这就是"门禁能抓到自己"的一个实例**。

**为什么不会依赖哈希序**：工具里所有集合都被**显式排序**或**显式定序**遍历 ——
`xf_sources()` 对 glob/rglob 结果 `sorted()`；`run_suite()` 按 `CASES` 元组顺序；
`caught_cases` 用 `sorted({...})`；报告按 `outcomes` 列表顺序打印。
**无任何 dict/set 的遍历顺序进入输出**。

---

## 5. 门禁的已知边界（宁可承认，不假装覆盖）

1. **不覆盖"XF 内部开 N 线程"**（因为 XF 现在不开线程）——见 §1.5。
2. **不覆盖内存安全/数据竞争**——G7（ASan/TSan）的职责。
3. **不覆盖数值精度**——各单测容差判据的职责。
4. **不覆盖跨编译器/跨机器**——只在本机同一次构建内比。
5. **覆盖的是"19 个用例 × 120 次比较"这一个面**：矩阵只有 12×12 网格 5 点 Laplacian
   **一种**；未覆盖非规则网格、多材料、各类边界条件、真实 3D 网格。
   ⇒ **"G8 通过"** 的准确含义是「**这 19 个用例在这台机器上逐位可复现**」，
   **不是**「XF 的确定性主张已被证明」。
6. **排序族的全存储形态只在 `order_amd_gen` 一个用例里**（因 RCM/ND/NDS 在全存储下
   直接返 `XF_LINALG_ORDER_REJECT` ⇒ 无法取到置换做比较）——见 §6。

---

## 6. 独立验证：`BuildSymGraph` 压缩趟不搬数据（**疑似既有缺陷**）

> 本节回答负责人指定的三问：**① 压缩后邻接是否真的留在原位未前移？
> ② 后果是否真是"非双射置换"？③ 是否只在非标准输入上触发？**
>
> ⚠ **本组不修这个缺陷**（不在授权范围内，也未经负责人裁定）。
> 本节只把**事实**查清并给出**可复现的最小复现**。
>
> **被授权的读取范围**：`src/Linalg/Ordering/Ordering.cpp`（找 `BuildSymGraph`）与
> `include/XF/Linalg/Ordering.h`。除此之外**未读** `src/` 与 `include/` 的任何文件。
> 探针只经**公共 API**（`XfMat_*` / `XfOrder_*`）调用内核。

### 6.0 结论（先给答案）

| 判定要点 | 结论 |
|---|---|
| ① 压缩后邻接是否留在原位未前移 | ✅ **成立**（源码 + 模型双重确认） |
| ② 后果是否真是"非双射置换" | ✅ **成立**（RCM：144 项置换里 **114 个重复 + 114 个缺失** ⇒ 非双射 ⇒ `ORDER_REJECT`）；⚠ ND/NDS 的拒绝点是**另一处**（`k != n`），见 §6.5 |
| ③ 是否只在非标准输入上触发 | ✅ **成立**，且可精确刻画：触发条件 = **存储的模式里同时含 (i,j) 与 (j,i)**（即对称矩阵按**全存储**存放）。下三角存储 ✅不触发；上三角（非对称）存储 ✅不触发 |
| 总体判定 | **成立**（前任组员的主张**正确**，且被独立复现） |
| 后果范围 | **只影响 RCM / ND / NDS** 三个族；AMD / AMDe / COLAMD 在全存储下**仍返 `XF_OK` 且置换合法双射**（实测） |
| 是不是本门禁引入的 | ❌ **不是**。门禁只**读** `XfOrder_Create` 的返回值，不改 `src/` |

### 6.1 源码事实（`src/Linalg/Ordering/Ordering.cpp`）

`BuildSymGraph`（`:555`）的最后一段 —— 压缩趟（`:614`-`:625`）：

```cpp
    // 逐行升序 + 去重并压缩
    int64_t w = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t b = g->off[i];
        const int64_t e = g->off[i + 1];
        SortAsc(g->adj + b, static_cast<int32_t>(e - b));
        const int32_t u = Unique(g->adj + b, static_cast<int32_t>(e - b));
        g->off[i] = w;      // ← 偏移被改成"压缩后"的位置
        w += u;
    }
    g->off[n] = w;
```

**逐行推理（这是纯逻辑，不依赖任何实测）**：

1. `g->off[i]` 被改写成**压缩后**的起点 `w`；但 `g->adj` 里的**数据从未被搬到 `w` 处**
   （`Unique` 是**原地**去重，数据仍在原位 `b`）。
2. 下游 `GraphRow(g, i)`（`:534`）读的是 `g->adj + g->off[i]`，长度 `off[i+1] - off[i]`。
   ⇒ 下游读到的是**压缩后偏移指向的那一段**，而**行 i 的真实数据在 `b_i` 处**。
3. 两者重合的充要条件：`w_i == b_i` ⇔ 对所有 `j < i` 有 `u_j == deg_j`
   ⇔ **每一行都没有重复元素**。
4. 「每行零重复」什么时候成立？
   - **对称存储（只存下三角）**：行 i 的邻接多重集 = `{i} ∪ 下三角邻居 ∪ 上三角邻居`，
     每个邻居**恰好一次** ⇒ 零重复 ⇒ **不触发**。
   - **全存储**：行 i 的邻接多重集 = `{i} ∪ N(i) ∪ N(i)`（出边一份 + 对称补全的反向边一份）
     ⇒ 每个非对角邻居**出现两次** ⇒ **必然触发**。

### 6.2 黑盒实测（**公共 API**，最小复现）

**复现程序**（`build/det_orderprobe.cpp`，**只落 `build/`，不进仓库**；源码全文见 §6.6）：

```cpp
//=== xf_det_orderprobe.cpp =================================================
//  独立验证探针（**只落 build/，不进仓库**）
//
//  目的：独立验证下面这条主张是否成立 ——
//    「`BuildSymGraph` 的压缩没有把去重后的邻接移到前部 ⇒ 全存储矩阵下图被
//      重复边污染 ⇒ RCM/ND/NDS 出非双射置换 ⇒ `ORDER_REJECT`」
//
//  手法：**黑盒**。只经公共 API（`XfMat_*` + `XfOrder_*`）造三种存储形态的
//  同一个 5 点 Laplacian，对每个排序族调 `XfOrder_Create`，然后：
//    · 打印状态码（并与 `XF_LINALG_ORDER_REJECT` 比对）
//    · 若成功，**独立校验** perm 是否为双射、invPerm[perm[k]]==k
//  ⇒ 不读 `src/` 任何实现文件，不复制 `BuildSymGraph` 的代码。
//=== ======================================================================
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Field.h"
#include "XF/Core/Status.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Ordering.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace {

// `XfOrdering` 在公共头里只有前向声明 ⇒ 调用方自备指针槽（与内核做法同款）。
struct OrdSlot {
    void* p = nullptr;
    XfOrdering* As() { return static_cast<XfOrdering*>(static_cast<void*>(&p)); }
};

struct Csr {
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
};

int32_t Node(int32_t k, int32_t i, int32_t j) { return j * k + i; }

/// k×k 网格的 5 点 Laplacian。
/// @param form 0 = 只存下三角（XF_MAT_SYMMETRIC 的存储契约）
///             1 = 存全矩阵（XF_MAT_GENERAL）
///             2 = 只存上三角（XF_MAT_GENERAL，但**非对称**存储）
Csr MakeLaplacian(int32_t k, int form)
{
    Csr c;
    c.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            std::vector<std::pair<int32_t, double> > row;
            if (form != 2) {
                // 下三角项：(i-1,j) 与 (i,j-1) ⇒ 列号 ≤ 行号
                if (i > 0) { row.push_back(std::make_pair(Node(k, i - 1, j), -1.0)); }
                if (j > 0) { row.push_back(std::make_pair(Node(k, i, j - 1), -1.0)); }
            }
            row.push_back(std::make_pair(Node(k, i, j), 4.0));
            if (form != 0) {
                // 上三角项：(i+1,j) 与 (i,j+1) ⇒ 列号 ≥ 行号
                if (i + 1 < k) { row.push_back(std::make_pair(Node(k, i + 1, j), -1.0)); }
                if (j + 1 < k) { row.push_back(std::make_pair(Node(k, i, j + 1), -1.0)); }
            }
            std::sort(row.begin(), row.end(),
                      [](const std::pair<int32_t, double>& a,
                         const std::pair<int32_t, double>& b) { return a.first < b.first; });
            for (size_t t = 0; t < row.size(); ++t) {
                c.colIdx.push_back(row[t].first);
                c.val.push_back(row[t].second);
            }
            c.rowPtr.push_back(static_cast<int64_t>(c.colIdx.size()));
        }
    }
    return c;
}

const char* FormName(int form)
{
    switch (form) {
    case 0: return "下三角";
    case 1: return "全存储";
    default: return "上三角";
    }
}

const char* KindName(XfOrderingKind k)
{
    switch (k) {
    case XF_ORDER_AMD:    return "AMD";
    case XF_ORDER_AMDE:   return "AMDe";
    case XF_ORDER_COLAMD: return "COLAMD";
    case XF_ORDER_RCM:    return "RCM";
    case XF_ORDER_ND:     return "ND";
    case XF_ORDER_NDS:    return "NDS";
    default:              return "?";
    }
}

const char* StatusName(int32_t st)
{
    if (st == XF_OK) { return "XF_OK"; }
    if (st == XF_LINALG_ORDER_REJECT) { return "XF_LINALG_ORDER_REJECT"; }
    if (st == XF_LINALG_FILL_EXCEED) { return "XF_LINALG_FILL_EXCEED"; }
    if (st == XF_BAD_PARAM) { return "XF_BAD_PARAM"; }
    return "(其它)";
}

/// 跑一个（存储形态, 族）组合。
void One(int form, XfOrderingKind kind, int32_t kGrid)
{
    const Csr csr = MakeLaplacian(kGrid, form);
    const int64_t n = static_cast<int64_t>(kGrid) * static_cast<int64_t>(kGrid);

    XfArena* arena = nullptr;
    if (XfArena_Create(1u << 21, &arena) != XF_OK) {
        std::printf("  arena 失败\n");
        return;
    }
    std::vector<int32_t> owner(static_cast<size_t>(n), 0);
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = (form == 0) ? XF_MAT_SYMMETRIC : XF_MAT_GENERAL;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = n;
    desc.rowPtrNums = n + 1;
    desc.colIdxNums = static_cast<int64_t>(csr.colIdx.size());
    desc.rowPtr = csr.rowPtr.data();
    desc.colIdx = csr.colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = owner.data();

    XfMat mat = XF_HANDLE_NULL;
    XfStatus st = XfMat_CreatePattern(arena, &desc, &mat);
    if (st != XF_OK) {
        std::printf("  CreatePattern 失败 st=%d\n", static_cast<int>(st));
        XfArena_Destroy(arena);
        return;
    }
    void* data = nullptr;
    if (XfMat_Data(mat, &data) != XF_OK) {
        std::printf("  Data 失败\n");
        XfMat_Destroy(mat);
        XfArena_Destroy(arena);
        return;
    }
    double* v = static_cast<double*>(data);
    for (size_t t = 0; t < csr.val.size(); ++t) { v[t] = csr.val[t]; }
    if (XfMat_Assemble(mat, 0) != XF_OK) {
        std::printf("  Assemble 失败\n");
        XfMat_Destroy(mat);
        XfArena_Destroy(arena);
        return;
    }

    XfOrderingOpts opts;
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(opts));
    std::vector<int32_t> ext;
    if (kind == XF_ORDER_AMDE) {
        ext.assign(static_cast<size_t>(n), 0);
        for (int64_t i = 0; i < n; ++i) {
            ext[static_cast<size_t>(i)] = static_cast<int32_t>((i * 7 + 3) % 11);
        }
        opts.externalDeg = ext.data();
        opts.externalDegNums = static_cast<int32_t>(n);
    }
    OrdSlot slot;
    st = XfOrder_Create(arena, mat, kind, &opts, slot.As());

    std::printf("  %-8s %-6s st=%-3d %-22s",
                FormName(form), KindName(kind),
                static_cast<int>(st), StatusName(static_cast<int>(st)));
    if (st == XF_OK) {
        const int32_t* perm = nullptr;
        const int32_t* inv = nullptr;
        if (XfOrder_AskPerm(slot.As(), &perm, &inv) != XF_OK) {
            std::printf(" AskPerm 失败\n");
        } else {
            // **独立校验双射**（不依赖内核自己的校验）
            std::vector<int8_t> seen(static_cast<size_t>(n), 0);
            int32_t bad = 0;       // 越界
            int32_t dup = 0;       // 重复
            for (int64_t i = 0; i < n; ++i) {
                const int32_t x = perm[i];
                if (x < 0 || x >= n) { ++bad; continue; }
                if (seen[static_cast<size_t>(x)] != 0) { ++dup; }
                seen[static_cast<size_t>(x)] = 1;
            }
            int32_t missing = 0;
            for (int64_t i = 0; i < n; ++i) {
                if (seen[static_cast<size_t>(i)] == 0) { ++missing; }
            }
            int32_t invBad = 0;
            for (int64_t i = 0; i < n; ++i) {
                const int32_t x = perm[i];
                if (x < 0 || x >= n) { ++invBad; continue; }
                if (inv[x] != static_cast<int32_t>(i)) { ++invBad; }
            }
            std::printf(" | perm: 越界=%d 重复=%d 缺失=%d invPerm[perm[k]]!=k 的处数=%d",
                        static_cast<int>(bad), static_cast<int>(dup),
                        static_cast<int>(missing), static_cast<int>(invBad));
            std::printf(" | perm[0..5]=");
            for (int32_t i = 0; i < 6 && i < static_cast<int32_t>(n); ++i) {
                std::printf("%d ", perm[i]);
            }
        }
    }
    std::printf("\n");
    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

}  // namespace

int main(int argc, char** argv)
{
    int32_t kGrid = 12;
    if (argc >= 2) { kGrid = static_cast<int32_t>(std::atoi(argv[1])); }
    std::printf("独立验证探针：%d×%d 网格（n=%d）5 点 Laplacian\n",
                static_cast<int>(kGrid), static_cast<int>(kGrid),
                static_cast<int>(kGrid * kGrid));
    const XfOrderingKind kinds[] = {
        XF_ORDER_AMD, XF_ORDER_AMDE, XF_ORDER_COLAMD,
        XF_ORDER_RCM, XF_ORDER_ND, XF_ORDER_NDS,
    };
    const char* formTitles[] = {
        "存储形态 0：下三角（XF_MAT_SYMMETRIC）——XF 对称存储的**契约**形态",
        "存储形态 1：全存储（XF_MAT_GENERAL）——同一矩阵按全矩阵存放",
        "存储形态 2：上三角（XF_MAT_GENERAL，但**非对称**存储）",
    };
    for (int form = 0; form < 3; ++form) {
        std::printf("── %s ──\n", formTitles[form]);
        for (XfOrderingKind k : kinds) { One(form, k, kGrid); }
    }
    return 0;
}
```

**编译与运行**（WSL Ubuntu-26.04）：

```
$ cd /mnt/e/MiniMax/XF
$ g++ -std=c++20 -O1 -fno-fast-math -ffp-contract=off -fno-omit-frame-pointer \
      -Wall -Wextra -I include -I src -I src/Linalg \
      -o build/det_orderprobe build/det_orderprobe.cpp \
      src/Core/Service/*.cpp $(find src/Math -name '*.cpp' | sort) \
      src/Linalg/Sparse/Csr.cpp src/Linalg/Oper/Oper.cpp src/Linalg/Ordering/Ordering.cpp \
      src/Linalg/Precond/Precond.cpp src/Linalg/Solve/Solve.cpp src/Linalg/Backend/Stub.cpp \
      -lpthread
$ echo $?          # → 0（无编译告警）
$ ./build/det_orderprobe 12
```

**实测输出（原文，退出码 0）**：

```
独立验证探针：12×12 网格（n=144）5 点 Laplacian
── 存储形态 0：下三角（XF_MAT_SYMMETRIC）——XF 对称存储的**契约**形态 ──
  下三角 AMD    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=0 11 132 143 1 3 
  下三角 AMDe   st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=9 108 119 141 6 20 
  下三角 COLAMD st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=101 75 88 76 112 86 
  下三角 RCM    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=143 142 131 141 130 119 
  下三角 ND     st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=12 1 0 38 27 26 
  下三角 NDS    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=12 1 0 38 27 26 
── 存储形态 1：全存储（XF_MAT_GENERAL）——同一矩阵按全矩阵存放 ──
  全存储 AMD    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=0 1 2 3 11 18 
  全存储 AMDe   st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=9 108 119 141 0 3 
  全存储 COLAMD st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=86 143 132 66 55 11 
  全存储 RCM    st=131077 XF_LINALG_ORDER_REJECT
  全存储 ND     st=131077 XF_LINALG_ORDER_REJECT
  全存储 NDS    st=131077 XF_LINALG_ORDER_REJECT
── 存储形态 2：上三角（XF_MAT_GENERAL，但**非对称**存储） ──
  上三角 AMD    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=0 11 132 143 1 3 
  上三角 AMDe   st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=9 108 119 141 6 20 
  上三角 COLAMD st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=143 141 119 130 131 142 
  上三角 RCM    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=143 142 131 141 130 119 
  上三角 ND     st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=12 1 0 38 27 26 
  上三角 NDS    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=12 1 0 38 27 26 
```

**逐格判定**（✅ = `XF_OK` 且置换是合法双射；❌ = `XF_LINALG_ORDER_REJECT`）：

| 存储形态 | 存储 nnz | AMD | AMDe | COLAMD | **RCM** | **ND** | **NDS** |
|---|---|---|---|---|---|---|---|
| 0 下三角（`XF_MAT_SYMMETRIC`） | 408 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |
| 1 **全存储**（`XF_MAT_GENERAL`） | 672 | ✅ | ✅ | ✅ | ❌ | ❌ | ❌ |
| 2 上三角（`XF_MAT_GENERAL`，非对称） | 408 | ✅ | ✅ | ✅ | ✅ | ✅ | ✅ |

**⇒ 触发条件被精确刻画**：只有**存储的模式里同时含 (i,j) 与 (j,i)**
（= 对称矩阵按**全存储**存放）才触发；**下三角**与**上三角**都不触发。
⇒ 即：**XF 契约内的标准输入不触发**；**非标准输入触发**。

### 6.3 算法层模型（**独立 oracle**）：为什么是"不搬数据"

`build/det_graph_model.py`（**只落 `build/`**；零第三方依赖）把 `BuildSymGraph` 的**契约**
写成**两个互相独立的实现**：

- **A) oracle（期望图）**：行 i 的邻接 = `{c ∈ 存储行 i} ∪ {j : (j,i) ∈ 存储}`，升序去重。
- **B) 实际布局（模型）**：两趟填充（第一趟数真实度数＝出边+入边 ⇒ 前缀和得 `off`；
  第二趟填充）+ **压缩趟**（逐行升序去重后 `off[i] = w; w += u`，**但不把数据搬到 `w` 处**）。

然后比较：A 的第 i 行邻接 与 B 让下游 `GraphRow(g,i)` 读到的区间 `[off[i], off[i+1])`。

**实测输出（原文，退出码 0）**：

```
算法层模型：BuildSymGraph「压缩趟不搬数据」的后果
（k×k 网格 5 点 Laplacian；三种存储形态）

── 存储形态：下三角（XF_MAT_SYMMETRIC） （12×12，n=144，存储 nnz=408）
   有重复邻居的行数 = 0 / 144（前 5 个：[]）
   压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = None
   「下游读到的邻接」≠「oracle 期望邻接」的行数 = 0 / 144（前 5 个：[]）
   行 0：oracle 期望 [0, 1, 12] == 实际读到 [0, 1, 12]（off[0]=0=b_0 ⇒ 行 0 恰好正确）

── 存储形态：全存储（XF_MAT_GENERAL） （12×12，n=144，存储 nnz=672）
   有重复邻居的行数 = 144 / 144（前 5 个：[0, 1, 2, 3, 4]）
   压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = 1
   「下游读到的邻接」≠「oracle 期望邻接」的行数 = 143 / 144（前 5 个：[1, 2, 3, 4, 5]）
   例（行 1）：oracle 期望 [0, 1, 2, 13]
              实际读到 [1, 12, 0, 1]（off[1]=3，而数据实际在 b_i=5）

── 存储形态：上三角（XF_MAT_GENERAL，非对称存储） （12×12，n=144，存储 nnz=408）
   有重复邻居的行数 = 0 / 144（前 5 个：[]）
   压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = None
   「下游读到的邻接」≠「oracle 期望邻接」的行数 = 0 / 144（前 5 个：[]）
   行 0：oracle 期望 [0, 1, 12] == 实际读到 [0, 1, 12]（off[0]=0=b_0 ⇒ 行 0 恰好正确）
```

**模型源码**（`build/det_graph_model.py` 全文）：

```python
#!/usr/bin/env python3
#===============================================================================
#  独立验证 · 算法层模型（**只落 build/，不进仓库**；零第三方依赖）
#
#  目的：把 `BuildSymGraph` 的**契约**（函数自述：「由矩阵模式构造对称去重邻接」
#  「逐行升序 + 去重并压缩」）写成**两个互相独立的实现**：
#
#    A) 期望图（oracle）：逐行取 {c ∈ 存储行 i} ∪ {j : (j,i) ∈ 存储}，
#       升序去重 ⇒ 「行 i 的邻接 = 它的邻居集合」。
#    B) 实际布局（模型）：两趟填充（第一趟数真实度数＝出边+入边 ⇒ 前缀和得 off；
#       第二趟填充）+ **压缩趟**（逐行升序去重后 `off[i] = w; w += u`，
#       **但不把数据搬到 w 处**）。
#
#  然后比较：A 的第 i 行邻接 与 B 让下游 `GraphRow(g,i)` 读到的区间
#  `[off[i], off[i+1])` 里的内容。
#
#  判定要点：
#    · 若 B 的压缩趟**不搬数据**，则只有当「每行去重后长度 u_i == 原度数 deg_i」
#      （即**每行零重复**）时，`off[i]` 才会与数据实际位置 b_i 重合。
#    · 对称存储（只存下三角）⇒ 每行零重复 ⇒ 不触发。
#    · 全存储 ⇒ 每行每个非对角邻居出现**两次** ⇒ 必然触发。
#===============================================================================
import sys


def make_laplacian(k: int, form: int):
    """与 `tools/determinism.py` 的 C++ 探针**同款** 5 点 Laplacian CSR。

    form 0 = 只存下三角（XF_MAT_SYMMETRIC 的存储契约）
    form 1 = 存全矩阵（XF_MAT_GENERAL）
    form 2 = 只存上三角（XF_MAT_GENERAL，但**非对称**存储）
    """
    row_ptr = [0]
    col_idx = []
    for j in range(k):
        for i in range(k):
            row = []
            if form != 2:
                if i > 0:
                    row.append(j * k + (i - 1))
                if j > 0:
                    row.append((j - 1) * k + i)
            row.append(j * k + i)
            if form != 0:
                if i + 1 < k:
                    row.append(j * k + (i + 1))
                if j + 1 < k:
                    row.append((j + 1) * k + i)
            row.sort()
            col_idx.extend(row)
            row_ptr.append(len(col_idx))
    return row_ptr, col_idx


FORM_NAME = {0: "下三角（XF_MAT_SYMMETRIC）", 1: "全存储（XF_MAT_GENERAL）",
             2: "上三角（XF_MAT_GENERAL，非对称存储）"}


def expected_graph(row_ptr, col_idx, n):
    """A) oracle：行 i 的邻接 = {c ∈ 存储行 i} ∪ {j : (j,i) ∈ 存储}，升序去重。"""
    adj = [[] for _ in range(n)]
    for i in range(n):
        s = set()
        for k in range(row_ptr[i], row_ptr[i + 1]):
            c = col_idx[k]
            s.add(c)                       # 出边：存进第 i 行
            if c != i:
                s.add(i)                   # 反向边：存进第 c 行
        adj[i] = sorted(s)
    # 反向边也要落到对方行
    for i in range(n):
        for k in range(row_ptr[i], row_ptr[i + 1]):
            c = col_idx[k]
            if c != i and i not in adj[c]:
                adj[c] = sorted(set(adj[c]) | {i})
    return adj


def actual_layout(row_ptr, col_idx, n):
    """B) 模型：两趟填充 + 压缩趟（**压缩趟不搬数据**，与实现同形）。

    返回 (off 压缩后, adj 物理内容, 原始 off, 原始区间边界)
    """
    # ── 第 1 趟：真实度数（出边 + 入边）──────────────────────────────────
    deg = [0] * n
    for i in range(n):
        for k in range(row_ptr[i], row_ptr[i + 1]):
            c = col_idx[k]
            deg[c] += 1                   # 出边写进第 i 行 ⇒ 计入行 c 的入度
            if c != i:
                deg[i] += 1               # 反向边写进第 c 行 ⇒ 计入行 i
    off = [0] * (n + 1)
    for i in range(n):
        off[i + 1] = off[i] + deg[i]
    total = off[n]
    # ── 第 2 趟：填充 ────────────────────────────────────────────────────
    adj = [0] * (total + 1)
    cur = list(off[:n])
    for i in range(n):
        for k in range(row_ptr[i], row_ptr[i + 1]):
            c = col_idx[k]
            adj[cur[i]] = c
            cur[i] += 1
            if c != i:
                adj[cur[c]] = i
                cur[c] += 1
    orig_off = list(off)
    orig_b = [orig_off[i] for i in range(n)]
    orig_e = [orig_off[i + 1] for i in range(n)]
    # ── 压缩趟：逐行升序 + 去重，`off[i] = w; w += u`（**不搬数据**）──────
    w = 0
    uniq_len = [0] * n
    for i in range(n):
        b, e = orig_b[i], orig_e[i]
        seg = sorted(adj[b:e])
        ded = []
        for x in seg:
            if not ded or ded[-1] != x:
                ded.append(x)
        uniq_len[i] = len(ded)
        adj[b:b + len(ded)] = ded          # 原地去重（数据仍在原位 b）
        off[i] = w
        w += len(ded)
    off[n] = w
    return off, adj, orig_b, orig_e, uniq_len


def report(form: int, k: int = 12) -> None:
    row_ptr, col_idx = make_laplacian(k, form)
    n = k * k
    exp = expected_graph(row_ptr, col_idx, n)
    off, adj, ob, oe, ul = actual_layout(row_ptr, col_idx, n)

    dup_rows = [i for i in range(n) if ul[i] < (oe[i] - ob[i])]
    first_div = None
    for i in range(n):
        if off[i] != ob[i]:
            first_div = i
            break

    print(f"── 存储形态：{FORM_NAME[form]} （{k}×{k}，n={n}，存储 nnz={len(col_idx)}）")
    print(f"   有重复邻居的行数 = {len(dup_rows)} / {n}"
          f"（前 5 个：{dup_rows[:5]}）")
    print(f"   压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = {first_div}")
    mism = []
    for i in range(n):
        read = adj[off[i]:off[i + 1]]          # 下游 GraphRow(g,i) 读到的
        if read != exp[i]:
            mism.append(i)
    print(f"   「下游读到的邻接」≠「oracle 期望邻接」的行数 = {len(mism)} / {n}"
          f"（前 5 个：{mism[:5]}）")
    if first_div is not None:
        i = first_div
        print(f"   例（行 {i}）：oracle 期望 {exp[i][:8]}")
        print(f"              实际读到 {adj[off[i]:off[i + 1]][:8]}"
              f"（off[{i}]={off[i]}，而数据实际在 b_i={ob[i]}）")
    else:
        i = 0
        print(f"   行 0：oracle 期望 {exp[i][:8]} == 实际读到 {adj[off[i]:off[i + 1]][:8]}"
              f"（off[0]=0=b_0 ⇒ 行 0 恰好正确）")
    print()


def main() -> int:
    print("算法层模型：BuildSymGraph「压缩趟不搬数据」的后果")
    print("（k×k 网格 5 点 Laplacian；三种存储形态）\n")
    report(0)
    report(1)
    report(2)
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

### 6.4 排序层模型：为什么后果是"非双射置换"

`build/det_order_model.py`（**只落 `build/`**）把 `src/Linalg/Ordering/Ordering.cpp` 的
`GraphRow`（`:534`）、`BfsOrder`（`:640`）、`OrderRcm`（`:668`）**逐行复刻**到 Python，
跑在 §6.3 的「压缩趟不搬数据」布局之上 ⇒ 观察置换 `p` 是否是双射。

> ⚠ 本文件是**模型**（按源码逐行复刻），**不是**被测实现本身；
> 被测实现的行为由 §6.2 的**黑盒**探针独立给出。**两份证据互不依赖**：
> 黑盒给「是什么」，模型给「为什么」。

**实测输出（原文，退出码 0）**：

```
排序层模型：`OrderRcm` 在「压缩趟不搬数据」的图上的行为
（`OrderRcm`/`BfsOrder`/`GraphRow` 按 Ordering.cpp 逐行复刻）

── 存储形态：下三角（XF_MAT_SYMMETRIC）（12×12，n=144）
   RCM 写入的置换项数 k = 144 / 144  ⇒ 填满
   perm 中重复值 0 个 / 越界值 0 个 / 缺失的节点 0 个 / 值为 0 的项 1 个
   ⇒ perm 是双射吗：是（内核的校验点：Ordering.cpp:1837 ⇒ 返 XF_LINALG_ORDER_REJECT）

── 存储形态：全存储（XF_MAT_GENERAL）（12×12，n=144）
   RCM 写入的置换项数 k = 144 / 144  ⇒ 填满
   perm 中重复值 114 个 / 越界值 0 个 / 缺失的节点 114 个 / 值为 0 的项 5 个
   ⇒ perm 是双射吗：**否**（内核的校验点：Ordering.cpp:1837 ⇒ 返 XF_LINALG_ORDER_REJECT）

── 存储形态：上三角（XF_MAT_GENERAL，非对称存储）（12×12，n=144）
   RCM 写入的置换项数 k = 144 / 144  ⇒ 填满
   perm 中重复值 0 个 / 越界值 0 个 / 缺失的节点 0 个 / 值为 0 的项 1 个
   ⇒ perm 是双射吗：是（内核的校验点：Ordering.cpp:1837 ⇒ 返 XF_LINALG_ORDER_REJECT）
```

**模型源码**（`build/det_order_model.py` 全文）：

```python
#!/usr/bin/env python3
#===============================================================================
#  独立验证 · 排序层模型（**只落 build/，不进仓库**；零第三方依赖）
#
#  目的：回答「后果是否真是『非双射置换』」这个问题。
#
#  做法：把 `src/Linalg/Ordering/Ordering.cpp` 里的
#    · `GraphRow`   （:534）
#    · `BfsOrder`   （:640）
#    · `OrderRcm`   （:668）
#  **逐行复刻**到 Python，跑在 `det_graph_model.py` 那个「压缩趟不搬数据」的
#  实际布局模型之上 ⇒ 观察 `p`（置换）被写满了多少项、是否双射。
#
#  ⚠ 本文件是**模型**（按源码逐行复刻），**不是**被测实现本身；被测实现的
#    行为由 `build/det_orderprobe.cpp`（**黑盒 · 公共 API**）独立给出。
#    两份证据互不依赖：黑盒给「是什么」，模型给「为什么」。
#===============================================================================
import sys

from det_graph_model import actual_layout, make_laplacian  # noqa: E402


def graph_row(off, adj, i):
    """`GraphRow`（Ordering.cpp:534）：邻接 = adj[off[i] .. off[i+1])。"""
    return adj[off[i]:off[i + 1]]


def bfs_order(off, adj, start, seen, queue, order):
    """`BfsOrder`（Ordering.cpp:640）——逐行复刻。"""
    head = 0
    tail = 0
    cnt = 0
    queue[tail] = start
    tail += 1
    seen[start] = 1
    while head < tail:
        v = queue[head]
        head += 1
        order[cnt] = v
        cnt += 1
        for w in graph_row(off, adj, v):
            if seen[w] == 0:
                seen[w] = 1
                queue[tail] = w
                tail += 1
    return cnt, order[cnt - 1]


def order_rcm(off, adj, n):
    """`OrderRcm`（Ordering.cpp:668）——逐行复刻。"""
    seen = [0] * n
    tmp = [0] * n
    queue = [0] * n
    order = [0] * n
    p = [0] * n          # `ArenaCallocT` ⇒ 未写处恒 0
    k = 0
    for s in range(n):
        if seen[s] != 0:
            continue
        t = s
        for _ in range(2):                      # 伪周界：两轮「取最远点」
            tmp = [0] * n
            last = s
            _, last = bfs_order(off, adj, t, tmp, queue, order)
            t = last
        cnt, t = bfs_order(off, adj, t, seen, queue, order)
        for i in range(cnt - 1, -1, -1):
            p[k] = order[i]
            k += 1
    return p, k


def report(form: int, k_grid: int = 12) -> None:
    row_ptr, col_idx = make_laplacian(k_grid, form)
    n = k_grid * k_grid
    off, adj, ob, oe, ul = actual_layout(row_ptr, col_idx, n)
    p, k = order_rcm(off, adj, n)

    seen = [0] * n
    dup = 0
    oob = 0
    for x in p:
        if x < 0 or x >= n:
            oob += 1
            continue
        if seen[x]:
            dup += 1
        seen[x] = 1
    missing = sum(1 for i in range(n) if not seen[i])
    zeros = sum(1 for x in p if x == 0)

    from det_graph_model import FORM_NAME
    print(f"── 存储形态：{FORM_NAME[form]}（{k_grid}×{k_grid}，n={n}）")
    print(f"   RCM 写入的置换项数 k = {k} / {n}"
          f"  ⇒ {'填满' if k == n else '**未填满** ⇒ 末尾仍为 calloc 的 0'}")
    print(f"   perm 中重复值 {dup} 个 / 越界值 {oob} 个 / 缺失的节点 {missing} 个 / 值为 0 的项 {zeros} 个")
    print(f"   ⇒ perm 是双射吗：{'是' if (dup == 0 and oob == 0 and missing == 0) else '**否**'}"
          f"（内核的校验点：Ordering.cpp:1837 ⇒ 返 XF_LINALG_ORDER_REJECT）")
    print()


def main() -> int:
    print("排序层模型：`OrderRcm` 在「压缩趟不搬数据」的图上的行为")
    print("（`OrderRcm`/`BfsOrder`/`GraphRow` 按 Ordering.cpp 逐行复刻）\n")
    report(0)
    report(1)
    report(2)
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

### 6.5 拒绝点在哪（**两个不同的拒绝点**，如实区分）

| 族 | 拒绝点 | 依据 |
|---|---|---|
| **RCM** | `Ordering.cpp:1837` 的**双射校验**：`if (v < 0 || v >= nn || invPerm[v] != -1) return XF_LINALG_ORDER_REJECT;` | 模型实测：置换 144 项里 **114 个重复 + 114 个缺失** ⇒ **非双射** ⇒ 命中该点 |
| **ND / NDS** | `Ordering.cpp:1075` 的**填充数校验**：`return (k == n) ? XF_OK : XF_LINALG_ORDER_REJECT;`（`OrderNd` 内部） | ND 递归在坏图上没能把 144 个顶点全部写入 `p` ⇒ `k != n` ⇒ 命中该点 |

⚠ ⇒ 前任组员的原话「RCM/ND/NDS 出**非双射置换** ⇒ `ORDER_REJECT`」：
**RCM 部分字面准确**；**ND/NDS 的拒绝点不是"非双射"而是"置换没写满"**
（两者的可观测结果都是 `XF_LINALG_ORDER_REJECT`，故原话**不误导**，但归因不同）。

### 6.6 这个缺陷对 G8 门禁本身的影响（**如实说明**）

1. **不是 G8 引入的**：门禁**只读** `XfOrder_Create` 的返回值，不改 `src/`。
2. **门禁的排序用例因此只剩全存储下的 `order_amd_gen`**：
   RCM/ND/NDS 在全存储下**直接返 `ORDER_REJECT`** ⇒ **取不到置换** ⇒ 无法做逐位比较。
   ⇒ 这正是 `tools/determinism.py` 头注里那句「`order_amd_gen` 是**唯一**用全存储的排序用例」的原因。
   **实测与该注记一致**（本节 §6.2）。
3. **门禁的盲区（诚实登记）**：⇒ **G8 目前没有覆盖"全存储矩阵上 RCM/ND/NDS 的确定性"**
   （不是"覆盖了且通过了"，是"**根本没测到**"）。
   ⇒ 若该缺陷被修复，`order_rcm_gen` / `order_nd_gen` / `order_nds_gen` 三个用例
   应当**补进** `CASES`（本组**未加**，因为在缺陷修复前它们会让门禁恒红——
   那不是门禁的问题，但会让 G8 变成"恒红的门禁"而被整体忽略）。

---

## 7. 复现方式

```bash
# 主开发环境（WSL Ubuntu-26.04）
cd /mnt/e/MiniMax/XF

# ① 门禁本体：期望退出码 0、违规 0 处
python3 tools/determinism.py --root .

# ② 自证：期望退出码 0（四条不变性各有一条确定性反例）
python3 tools/determinism.py --selftest

# ③ 幂等 / PYTHONHASHSEED 无关 / 零第三方依赖
python3 tools/determinism.py --root . > /tmp/a.out
PYTHONHASHSEED=12345 python3 tools/determinism.py --root . > /tmp/b.out
python3 -I tools/determinism.py --root . > /tmp/c.out
md5sum /tmp/a.out /tmp/b.out /tmp/c.out      # 三者应全等

# ④ 独立验证（§6）：探针在 build/ 下，源码见 §6.2 / §6.3 / §6.4
g++ -std=c++20 -O1 -fno-fast-math -ffp-contract=off -fno-omit-frame-pointer \
    -Wall -Wextra -I include -I src -I src/Linalg \
    -o build/det_orderprobe build/det_orderprobe.cpp \
    src/Core/Service/*.cpp $(find src/Math -name '*.cpp' | sort) \
    src/Linalg/Sparse/Csr.cpp src/Linalg/Oper/Oper.cpp src/Linalg/Ordering/Ordering.cpp \
    src/Linalg/Precond/Precond.cpp src/Linalg/Solve/Solve.cpp src/Linalg/Backend/Stub.cpp \
    -lpthread
./build/det_orderprobe 12
cd build && python3 det_graph_model.py && python3 det_order_model.py
```

---

## 8. 已接线？——**没有**（ctest 接线归负责人）

`tools/determinism.py` **未被任何构建目标引用** ⇒ **G8 仍处在"文件在、门禁没跑"的状态**，
**接线前它对 CI 依然没有约束力**（这正是 `ghostapi_selftest.md` §8.4 记录过的同一形态）。

**交给负责人的接线清单**（可直接粘贴进 `tests/CMakeLists.txt` 的
`if(Python3_FOUND)` 块内，紧跟 `gate_ghostapi` 之后）：

```cmake
    # G8 确定性门禁：同一输入在 1/2/4/8 线程 / 重复 100 次 / 跨进程 / 1/2/4/8 域下
    # **逐位相同**（`tools/determinism.py`）。自证见
    # `docs/DEFECTS/evidence/determinism_selftest.md`。
    # ⚠ 它**自己编译**一份探针（落在 <root>/build/determinism/）⇒ 需要 C++ 编译器；
    #   找不到编译器 / 编译失败 ⇒ 工具退出码 2（门禁不可用）⇒ 该用例会**红**，
    #   不会"静默通过"（`24 篇 §8.3`：SKIP ≠ PASS）。
    # ⚠ 首次运行要编译 XF 的 L2 实现 ⇒ 耗时以**分钟**计 ⇒ TIMEOUT 给足。
    add_test(NAME gate_determinism
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/determinism.py
             --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(gate_determinism PROPERTIES TIMEOUT 1800)
```

并把 `gate_determinism` 加进已有的超时列表：

```cmake
    set_tests_properties(gate_lint gate_depscan gate_abi gate_plancheck gate_stubcheck
                         gate_deadopts gate_ghostapi gate_determinism
                         PROPERTIES TIMEOUT 300)
```

> ⚠ **不需要 `add_executable` / `target_link_libraries` / `target_include_directories` /
> `set(XF_TARGETS ...)`**：G8 与 G9（`gate_ghostapi`）、G10（`gate_deadopts`）同族，
> 是**脚本门禁**而非 C++ 目标 ⇒ 形态就是 `add_test` + `set_tests_properties`。
> **探针的编译由 `tools/determinism.py` 自己做**（旗串与源文件清单都写死在工具里），
> 不经 CMake ⇒ 门禁的判定口径**不依赖** CMake 配置 ⇒ 不会"CI 少配一个目标就静默不跑"。

---

## 9. 需要项目负责人裁定的问题

| # | 问题 | 本组的处理 | 反向风险 |
|---|---|---|---|
| 1 | **基数为 0 的退出码由 1 改为 2**（与 `tools/deadopts.py` 同口径） | 已改（rev2），理由写在 §1.4 | 若 CI 只区分 0/非 0 ⇒ 无影响；若 CI 区分 1（代码问题）/2（门禁故障）⇒ **需要同步改 CI 判读** |
| 2 | **`--selftest` 的硬断言从"竞态样本"改成"四条确定性反例"** | 已改（rev2），**未放宽任何判据**（反而多出「可区分性」断言） | 竞态样本的差异条数不再被锁定 ⇒ 它退化为"演示"而非"断言"；若日后有人把确定性反例删掉，竞态样本的条数波动会**掩盖**这个退化 |
| 3 | **§6 的疑似既有缺陷**（`BuildSymGraph` 压缩趟不搬数据） | **未修**（不在授权范围） | 触发条件 = 存储里同时含 (i,j) 与 (j,i) ⇒ XF 契约内不触发；但**对称矩阵按 `XF_MAT_GENERAL` 全存储**是现实可犯的错误 ⇒ 静默返回 `ORDER_REJECT`（不崩、不给半对置换，**行为是安全的**，但用户会看到" inexplicably 排序被拒"） |
| 4 | **是否把 `order_rcm_gen` / `order_nd_gen` / `order_nds_gen` 补进 `CASES`** | **未加** | 现在加 ⇒ 门禁**恒红**（缺陷未修）⇒ 门禁被整体忽略（`24 篇 §8` 点名的假红形态）；缺陷修好后**必须**补上，否则 G8 对全存储排序族**无覆盖**（§6.6.3） |
| 5 | **I1 的"串行参考值"取自另一个进程** ⇒ 进程本地量会同时命中 I1/I2/I4 | 保持现状（改它 = 改判据构造方式，超授权） | 归因不干净（一条"进程相关"缺陷会被标成四条）；**可选改进**见 §3.4 |
| 6 | **门禁覆盖面窄**（1 种矩阵 × 19 用例 × 120 次比较） | 如实登记在 §5.5 | "G8 通过" 容易被误读成"XF 确定性已被证明" ⇒ 需要在 CI/文档里带上 §5.5 的限定语 |
| 7 | **`tools/determinism.py` 与 `docs/DEFECTS/evidence/determinism_selftest.md` 的提交** | **本组未做任何 git 提交**（按指示由负责人统一提交） | 负责人提交时需**按显式路径添加**（禁 `git add -A`） |

---

## 10. 未完成 / 未实测 / 存疑（诚实登记）

| 项 | 状态 |
|---|---|
| `order_rcm_gen` / `order_nd_gen` / `order_nds_gen` 三个用例 | **未加入** `CASES`（见 §9 第 4 条） |
| G8 的 ctest 接线 | **未做**（归负责人；清单见 §8） |
| `BuildSymGraph` 缺陷的**修复** | **未做**（明确不在本组范围） |
| 缺陷在**非网格矩阵**（随机稀疏、非规则）上的表现 | **未实测**（本组只测了 12×12 网格 5 点 Laplacian；模型的"重复边"结论与矩阵形状无关，但**未在别的形状上跑过**） |
| 缺陷在**更大规模**（n > 144）上的表现 | **未实测** |
| AMD/AMDe/COLAMD 在全存储下为何**仍**返合法双射 | **未查明**（只测到"它们没坏"，未追到原因）⇒ 登记为**存疑项** |
| 竞态样本 `viol_racy` 的差异条数 | **不稳定**（实测 287–315 处/轮；rev2 起只断言「抓到过」） |
| 门禁在 **Windows 侧**的表现 | **未实测**（本组全部实跑在 WSL Ubuntu-26.04；`tools/ghostapi.py` 的证据文档已记录"本机 Windows 侧无可用 python"这一同族问题） |
| `PYTHONHASHSEED` 之外的环境敏感性（时区、locale、CPU 型号） | **未实测** |
