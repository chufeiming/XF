# L2 稀疏实现缺陷单（D-nn）— W1-O800 批次

> **状态**：待修（**缺陷单未关闭**）。⚠ **现状订正（2026-10-24 · 负责人复核 · 裁定 263 ②③）**：本行原述「实现已移出构建，存于 `build/wip-linalg/`，**不进 SOURCES**」是 **2026-07/08 的历史状态**，**已被盘上事实推翻** ⇒ ⇒ L2 稀疏三件套已于 **2026-10-20 搬进受管位置**（`src/Linalg/Sparse/Csr.cpp` · `src/Linalg/Oper/Oper.cpp` · `src/Linalg/Ordering/Ordering.cpp`）并进 `src/CMakeLists.txt` 的 SOURCES ⇒ ⇒ ctest `unit_linalg_sparse` ⇒ **asserts=1103 failed=0** ⇒ ⇒ ★ **「不进 SOURCES」不成立**（原临时目录作为历史副本仍留在盘上 · 未受版本管理 · 本批起**不再被任何脚本引用**）。
> **判定依据**：`01 篇 §8`「实现未达标就不进构建」——宁可保持桩（行为诚实），
> 也不让一个跑不过自己测试的实现挂在构建里。
>
> **变更记录**：2026-10-24 · 负责人（裁定 263 ②③）—— 订正的是本单的**状态字段**（其断言的实现位置与构建状态**已被盘上事实推翻** ⇒ 属**活表述**）⇒ ⇒ **原句逐字保留为引述的历史留痕** ⇒ ⇒ 本单其余内容（嫌疑分析 · `XfArena_*` 调用统计 · ASAN 复现命令 · 「已排除」记录）**一字未改** ⇒ ⇒ ★ **嫌疑②（直接访问 `XfArena` 字段）已排除**（实测 `src/Linalg/{Ordering/Ordering,Sparse/Csr}.cpp` **0 处**直接字段访问）；★ 嫌疑①（`struct XfArena` 的 **ODR 违规**）与嫌疑③（Arena 跨 `extern "C"` 边界的 **ABI 可见性**）**仍未查** ⇒ ⇒ **不得据此结案**。

---

## D-01 排序入口在 Arena 上崩溃（阻断级）

**状态**：待修（**缺陷单未关闭**）· ⚠ 现状订正见**文首**（2026-10-24 · 负责人 · 裁定 263 ②③）：实现**已进构建**（2026-10-20 搬进受管位置 ⇒ ctest `unit_linalg_sparse` ⇒ asserts=1103 failed=0）⇒ ⇒ 原述「**不进 SOURCES**」**已被推翻**（那是 2026-07/08 的历史状态）⇒ ⇒ ★ 嫌疑②已排除 · 嫌疑①③**未查** ⇒ **不得据此结案**。
**判定依据**：`01 篇 §8`「实现未达标就不进构建」——宁可保持桩（行为诚实），
也不让一个跑不过自己测试的实现挂在构建里。

### D-01-A 首要嫌疑已排除（2026-10-16）

曾假设「排序实现内部对 arena 调了 `XfArena_Reset`，导致此前发出的指针悬空」
（`23 篇` 纪律：Arena 只整体释放，中途 Reset 会让所有已发出指针失效）。

**已排除**。`build/wip-linalg/{Ordering,Csr,Oper}.cpp` 全文统计 `XfArena_*` 调用：

| API | 次数 |
|---|---|
| `XfArena_Create` | 6 |
| `XfArena_Calloc` | 7 |
| `XfArena_Destroy` | 6 |
| **`XfArena_Reset`** | **0** |

⇒ 假设不成立。**下一嫌疑应转向**：
① `struct XfArena` 的 **ODR 违规**（某个 TU 以不同布局重新定义；
   已 grep 到的只有 `Mem.cpp`，但**含私有头间接定义的**未排查）；
② `Ordering.cpp` / `Csr.cpp` 对 `XfArena` 的**字段直接访问**绕过了访问器；
③ Arena 跨 `extern "C"` 边界的 ABI/可见性问题（如某 TU 未包含 `Core/Mem.h`
   而自行声明了原型，返回类型或调用约定不一致）。
```bash
g++ -std=c++20 -g -fsanitize=address -Iinclude -Isrc -Itests/Framework \
    tests/Unit/Linalg/TestSparse.cpp src/Linalg/Oper/Oper.cpp \
    src/Linalg/Ordering/Ordering.cpp src/Linalg/Sparse/Csr.cpp \
    src/Core/Service/Mem.cpp src/Core/Service/Status.cpp \
    src/Core/Service/Diag.cpp src/Core/Service/Handle.cpp -o /tmp/tsan
/tmp/tsan
```

**现象**：
```
==ERROR: AddressSanitizer: unknown-crash on address 0x...8000
WRITE of size 400 at 0x...8000 thread T0
    #1 XfArena_Calloc          src/Core/Service/Mem.cpp:335
    #2 ArenaCallocT<int>       src/Linalg/Ordering/Ordering.cpp:95
    #3 XfOrder_Create          src/Linalg/Ordering/Ordering.cpp:1214
    #4 CaseOrderingDeterminism tests/Unit/Linalg/TestSparse.cpp:465
Address 0x...8000 is a wild pointer inside of access range of size 0x190
```

**已排除的假设**（都做过对照实验）：

| 假设 | 对照 | 结果 |
|---|---|---|
| `XfArena` 被多个 TU 重复定义（ODR） | grep 全仓 `struct XfArena` | 仅 `Mem.cpp` 一处，排除 |
| `src/Math/` 下 E 组未验证文件引入符号冲突 | 链接 / 不链接 `src/Math/**` 两版对照 | **两次同样崩**，排除 |
| Arena 本身有缺陷 | 独立探针：`Create(16MB)` → `Alloc(400)` → `Calloc(400)` ×20 | **全部正常**，排除 |
| 尺寸计算溢出（`nn` 为垃圾值） | `n = 100` 时 `nn*sizeof(int32) = 400`，与崩溃写入的 400 一致 | 尺寸正确 |
| `XfCsr_PatternView` 未校验句柄 | 读实现：`Resolve(mat)==nullptr → XF_STALE_HANDLE` | 校验正确，排除 |

**剩余指向**：`Mem.cpp:335` 的 `memset(*out, 0, size)` 收到**野指针**，说明
`XfArena_Alloc` 返回的 `p` 非法。而 Arena 单独可用、尺寸正确 ⇒
**在"矩阵已从同一 Arena 分配、随后再从该 Arena 分配"的组合路径上失效**。

**下一步定位建议**（按性价比排序）：
1. 在 `Mem.cpp` 的 `ArenaTryAlloc` 里加断言 `a->head != nullptr`，
   确认是 arena 结构本身被写坏，还是 `a->head->capacity/used` 被越界写坏；
2. 用 ASan 的 `--detect-stack-use-after-scope` 重跑，怀疑**栈上 Arena 悬垂**
   （测试里 arena 是 `XfArena*` 堆分配，理论上不该——但若 `BuildMat` 内部
   有 `XfArena_Reset` 或局部 arena 逃逸，会呈现此形态）；
3. 检查 `Ordering.cpp` 是否对 arena 做了 `Reset`（`23 篇` 的纪律：Arena 只整体释放，
   **中途 Reset 会让此前发出的指针全部悬空**）——这与现象高度吻合：
   `BuildMat` 先分配矩阵，若排序实现内部对同一 arena 调了 Reset，
   则矩阵指针悬空，后续分配落到已释放块上。

> 假设 3 值得优先验证：它同时能解释"单独用 Arena 正常、组合用就崩"。

---

## D-02 测试自身未检查 `XfMat_CreatePattern` 的返回值

`tests/Unit/Linalg/TestSparse.cpp` 的 `BuildMat()` 直接忽略
`XfMat_CreatePattern(...)` 的返回值，`mat` 失败时仍是 `XF_HANDLE_NULL`。

**违反**：`00 篇 §6`「API 边界校验……非法输入一律结构化错误码」对应的**调用侧**义务——
XF 的测试同样必须判码。这不是风格问题：它让"矩阵创建失败"被后续的
段错误掩盖，真因与症状之间隔了一层。

---

## D-03 CMake 对 `src/Math` 用 GLOB（临时措施）

并发写入（失败的子智能体延迟落盘）导致显式文件列表频繁失效，
表现为「CMake Generate 失败」把一次写入事故放大成整仓不可构建。
现改为 `file(GLOB_RECURSE ... CONFIGURE_DEPENDS ...)`。

**代价**：新增文件需重新配置；**可审查性下降**（不再逐文件列出）。
**撤销条件**：并发写入彻底结束后改回显式列表。

---

## D-01-B `XfCsr_SpMVTransposeRaw` 不满足 Aᵀᵀ = A（阻断级，独立于崩溃）

**发现者**：测试修正批次（2026-10-16），在其补全负路径后暴露。
**状态**：待修。

**实测**（100×100 对称下三角网格）：
```
SpMV 对稠密三元组      : max|Δ| = 0.000e+00      ← 正向 SpMV 正确
转置 SpMV             : ‖(Aᵀᵀx) − Ax‖∞ = 2.510e+01   ← 错误
```
正向 SpMV 与稠密三元组**逐位一致**（误差 0），说明 CSR 存储与取数正确；
唯独**转置路径**破坏了结构恒等式 ⇒ 缺陷集中在转置的行/列映射逻辑，
**不是**存储层问题。

**为什么这个发现有意义**：它是「把失败暴露得更清楚」的收益——
在测试补全负路径判码、且不靠段错误掩盖之后，这个**正路径**上的实质错误
才显形。`TestSparse.cpp:388` 的断言三元组（文件:行号 + 表达式 + 实测数值）
齐全，可直接复现。

**验证方法**：与 D-01 相同的探针方式——构造对称矩阵 `A`，
取任意 `x`，比较 `SpMV(SpMVᵀ(Aᵀᵀ), x)` 与 `SpMV(A, x)`。

---

## D-01-C 崩溃时 stdout 全丢，排障成本最高（流程缺陷）

**现象**：段错误时，若 stdout 被重定向到管道或文件（**全缓冲**），
缓冲内容全部丢失 —— 表现为**空输出**。

**危险之处**：第一次运行时我拿到的是「空输出 + 退出码 0」的假象。
「无输出」极易被读成「测试没跑到」或「静默通过」，而真相是崩在 `main` 里。

**对策**（三选一，建议第一项）：
1. 测试 `main()` 开头加 `std::setvbuf(stdout, nullptr, _IOLBF, 0)`（行缓冲）
2. 验证脚本固定用 `stdbuf -o0` 调用
3. 用 pty（`script -qec`）

> 这条属于 `24 篇 §8` 的同一族：**产生"看起来正常"的假信号**。
> 本条的教训是：崩溃类缺陷下，**"没输出" 是比"有错误输出"更危险的状态**。
