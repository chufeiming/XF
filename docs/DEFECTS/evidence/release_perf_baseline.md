# XF `release` 构型性能基线（**首基线** · 仓内无旧基线可对照）

> **派工**：项目负责人裁定并派工（组员只测量、不决策、不改实现）。
> **测量日期**：2026-10-23。
> **测量构型**：`release` 预设（`-O3 -DNDEBUG` ＋ LTO）—— 按 `CMakeLists.txt` 文件头纪律 ③，
> 这是**唯一有效的性能构型**（dev/debug 构型的耗时不是性能数据）。
> **平台**：WSL2（Ubuntu 26.04，内核 6.18.54.1）· Intel Xeon E5-2696 v3 @ 2.30 GHz ×2 插槽/18 核
> = 36 vCPU · L3 90 MiB · 31 GiB RAM · 编译器 GNU 15.2.0 · CMake 4.2.3 · Ninja。
> **本文件只新增一个文件**；构建产物与测量驱动全部落在仓外（WSL `/tmp/xf-perf/`），
> 仓库树内**零改动**（未 `git add` / `commit` / `push`）。

---

## 1. 结论

### 1.1 这是**首基线**，不是「回归对比」

⇒ **仓内没有任何可对照的旧性能基线。** 精确事实如下（均已实读，不是推断）：

| 检索对象 | 实测状态 | 含义 |
|---|---|---|
| `docs/BENCH/current-bench.txt` | **存在**，但全文只有一行：`suite=core/topo-probe best_ms=0.0000 median_ms=0.0000 samples=5 peak_bytes=0` | 唯一条目是**占位套件**、耗时 0.0000 ms ⇒ **不含任何可用的性能读数** |
| `tools/benchgate.py`（`docs/BENCH/README.md` 指名的 G6 基线生成器） | **不存在** | ⇒ `current-bench.txt` **无法被再生**；G6 性能门禁当前**没有可运行的基线机制** |
| `tools/bench/BenchMain.cpp` | 只注册了 `core/topo-probe` 一个占位套件；文件头明写「它**不产生**任何可进基线的数字——基线文件里不会出现它的名字」 | ⇒ 仓内**没有**可产出稀疏算例性能数据的基准用例 |
| 全仓 `docs/**` 检索 `perf_baseline|性能基线|baseline.*\.txt` | 命中 5 个文件，均为**文字提及**（`D-10-dense-rulings.md`、`gate_tool_path_dependency.md`、`sanitizer_baseline.md`、`docs/BENCH/README.md`、`docs/README.md`），**无任何稀疏算例性能数据** | ⇒ 无旧基线可对照 |

⇒ ⇒ **本文件是 XF 的第一个稀疏算例性能基线**。
⇒ ⇒ 它的作用是「**建立可比基线**」，**不是**「对比历史、判定回归」——
后续任何性能回归判定都必须以**本文件**为第一份参照物。

### 1.2 实际达到的规模（**真实数字，未拿小规模冒充**）

| 口径 | 实际达到 | 目标 | 差距 |
|---|---|---|---|
| **迭代求解路径的实测规模** | **n = 1,000,000**（= 100 万 DOF；三维七点 Laplacian，k=100） | 100 万 DOF | ✅ **已达到** |
| **建模路径的实测规模** | **n = 1,000,000**（同算例，建模 218.447 ms / 31,760,072 B Arena 峰值） | 100 万 DOF | ✅ **已达到** |
| **直解（分解）路径的实测规模** | **n = 8,000**（k=20；单次分解 89.3–97.6 s） | 100 万 DOF | ❌ **未达到**，差 **125 倍** |
| **路线图 §1.5 ③ 判据「与直解解的偏差 <1e-10」的实测规模** | **n = 8,000**（实测 rel_max 偏差 **9.353584e-14**） | 100 万 DOF | ❌ **未达到**，差 **125 倍** |

⇒ **「100 万 DOF 未实测」这条缺口需要拆成两半来看**（`txt/XF/19_开发路线图与里程碑.md §1.5 ③`）：

- ✅ **规模那一半已经补上**：迭代路径（PCG + IC / PCG + SA-AMG）在 **n = 1,000,000** 上
  实测收敛，相对残差 **9.356796e-09**（IC）与 **9.631509e-09**（SA-AMG），均 ≤ 容差 1e-8。
- ❌ **判据那一半仍然没补上**：§1.5 ③ 要的是「**与直解解的偏差** <1e-10」，
  它需要一个**同规模的直解参照解**；而本实现下直解在 n = 8,000 就要 **89–98 s**，
  且实测标度 ≈ **n^2.638** ⇒ 外推到 n = 1,000,000 需 **≈ 3.0e7 s ≈ 964 天**（**外推值，非实测**）。
  ⇒ ⇒ **「100 万 DOF 下与直解解对账」在本实现下物理不可达**，缺口**未闭合**。
- ✅ **但判据本身已在真实规模上被验证过**（此前只在 6×6 = 36 DOF 上测过）：
  实测 **n = 8,000**（k=20）时，迭代解与直解解的相对偏差
  = **9.353584e-14**（tol=1e-12）/ **9.409593e-15**（tol=1e-14）⇒ **判据 <1e-10 成立**。
  ⇒ 规模由 **36 DOF 提升到 8,000 DOF（222 倍）**，见 §3.5。

### 1.3 瓶颈归因（**瓶颈在分解，不在建模，也不在迭代**）

| 阶段 | 占比（n = 1,000,000，PCG + IC） | 标度指数（实测拟合） | 判定 |
|---|---|---|---|
| 建模（CSR 构造 + XF 建矩阵 + 装配） | 218 ms / 总 11,242 ms ≈ **1.9%** | **≈ 1.05**（近线性） | **不是瓶颈** |
| 预条件器构建（IC） | 155 ms ≈ 1.4% | — | 不是瓶颈 |
| 迭代求解本身 | 10,869 ms ≈ **96.7%** | 1.461（总）/ **1.169（每次迭代）** | **主瓶颈，但可接受** |
| — 其中迭代次数增长 | 24 → 55 → 98 | **0.291**（次线性，符合 3D 的 ~n^1/3 理论） | 正常 |
| — **每次迭代成本增长** | 0.392 → 9.19 → 110.90 ms | **1.169（超线性）** | ⚠ **非线性来源在此** |
| 直解分解（n = 8,000） | 89.3 s（建模仅 1.4 ms ⇒ **分解是建模的 6.5e4 倍**） | **2.638** | ❌ **致命瓶颈** |

⇒ **三个「随规模非线性增长」的部位**（全部由实测反推，非拍脑袋）：

1. **直解路径的时间**：标度 **n^2.638**，而同一批实测里因子非零元数只增长 **n^1.582**、
   进程 RSS 只增长 **n^0.744** ⇒ ⇒ **时间增长不能由因子规模解释** ⇒ 直解路径存在一个
   **与因子规模无关的超线性分量**（实测佐证：n=8,000 时分配次数 127,322 次、
   累计分配字节 9.58 GB，而实际驻留只有 65.91 MiB ⇒ **反复分配/释放大块工作区**是主要嫌疑）。
2. **迭代路径的每次迭代成本**：标度 **n^1.169**（SpMV 本身应是 O(nz)≈O(n)）⇒
   增量来自**预条件器施加**（IC 三角求解 / AMG 循环）的填充随规模增长。
3. **建模**：标度 **n^1.05**，近线性 ⇒ **不是问题**。

⇒ ⇒ **性能工作的第一优先级是直解路径，不是迭代路径。**

### 1.4 四个附带发现（本次测量顺带暴露，均已复算）

| # | 发现 | 证据 | 影响 |
|---|---|---|---|
| F1 | **`XfMem_Stats` 的 `liveBytes` / `peakBytes` 不是「存活 / 峰值」，而是「累计分配量」及其高水位** —— 与冻结头 `include/XF/Core/Mem.h` 的措辞（「当前存活字节」/「历史峰值字节」）**不符** | 实测探针：分配 64 MiB ⇒ `live=67108864`；**释放后 `live` 仍为 67108864**；再分配 64 MiB ⇒ `live=134217728`（见 §3.6） | ⇒ **不能把 `peak_bytes` 当「峰值内存」引用**。本文件因此改用进程 RSS 高水位 + Arena 已用峰值，并单独标注累计口径 |
| F2 | **G6 性能门禁缺三件套**：`tools/benchgate.py` 不存在；`tools/bench/BenchMain.cpp` 只有占位套件；`docs/BENCH/current-bench.txt` 只有 0.0000 ms 的占位行 | §1.1 表 | ⇒ **门禁目前跑不起来**；落地清单见 §5.4 |
| F3 | **`XfPrecond_Create` 的第 4 个出参 `XfPrecond*` 实为「8 字节句柄槽地址」**，传 `nullptr` 被入口以 `XF_BAD_PARAM` 拒绝（公共头未写明） | 首次实测即踩：传 `nullptr` ⇒ `precond_status=XF_BAD_PARAM`；按仓内既有测试写法（`reinterpret_cast` 到 `int64_t` 槽）⇒ `XF_OK` | ⇒ **复算者必须照 §2.3 的写法**；公共头措辞建议由负责人另行处置（本组无权改公共面） |
| F4 | **基线的源码出处没有被钉住**：测量是在**含其它组员未提交在途改动**的工作树上做的；二进制**内部自洽**（全部 TU 编译于 09:08:07–09:08:09），但**构建时的源码内容已被后续改动覆盖且从未提交 ⇒ 第三方无法按字节复现** | §4.6 的完整时间戳表 + `git rev-parse HEAD` = `0ca5fa9e10c792b4649db6fbff7142bdbf75077b` | ⇒ **本基线可用于裁「门禁指标与容差」，但不宜直接作为长期门禁基线入库**；须先落 commit 再在 commit 上重测 |

---

## 2. 构型与可复算命令

### 2.1 构型证据（**四项独立证据，全部可复算**）

**① CMake 缓存（`/tmp/xf-perf-build/CMakeCache.txt` 实际内容）**

```
XF_THREAD_MAX:STRING=0
CMAKE_BUILD_TYPE:STRING=Release
CMAKE_CXX_FLAGS_RELEASE:STRING=-O3 -DNDEBUG
CMAKE_CXX_FLAGS_RELEASE-ADVANCED:INTERNAL=1
XF_LTO:BOOL=ON
XF_SANITIZE:STRING=
CMAKE_CXX_COMPILER:FILEPATH=/usr/bin/c++
```

**② 配置期构建纪律自检（`cmake --preset release` 的实际输出，逐字）**

```
-- XF: LTO 已启用（XF_LTO=ON ∧ CMAKE_BUILD_TYPE=Release）—— 由 CMAKE_INTERPROCEDURAL_OPTIMIZATION 驱动
-- XF: 编译纪律已施加于 59 个目标
-- XF: LTO 自检通过（59 个目标均开启 IPO；旗串：-flto=auto -fno-fat-lto-objects）
-- XF: 消毒器自检：XF_SANITIZE 为空 ⇒ 未请求任何消毒器 ⇒ 本次不施加旗串，旗串核对**未运行**（这不是'通过'）
-- XF 0.1.0 构型=Release 线程=0 消毒器='' 测试=ON
```

**③ 实际编译命令（`compile_commands.json` 中 `src/Linalg/Sparse/Csr.cpp` 的真实条目）**

```
/usr/bin/c++ -DXF_BUILD_COMPILER="\"GNU 15.2.0\"" -DXF_SANITIZE=\"\" -DXF_BUILD_TYPE=\"Release\"
  -DXF_LAYER=2 -I/mnt/e/MiniMax/XF/include -I/mnt/e/MiniMax/XF/src -I/mnt/e/MiniMax/XF/src/Linalg
  -O3 -DNDEBUG -std=c++20 -flto=auto -fno-fat-lto-objects -fPIC
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion -Wcast-qual -Wcast-align
  -Wold-style-cast -Woverloaded-virtual -Wredundant-decls -Wnon-virtual-dtor -Wnull-dereference
  -Wformat=2 -Wundef -Werror -fno-fast-math -fno-finite-math-only -fno-associative-math
  -fno-reciprocal-math -ffp-contract=off -fno-omit-frame-pointer -msse2
  -o src/CMakeFiles/xf_linalg.dir/Linalg/Sparse/Csr.cpp.o -c .../Csr.cpp
```

⇒ `-O3 -DNDEBUG` ✅ · `-flto=auto -fno-fat-lto-objects`（LTO）✅ · `XF_BUILD_TYPE="Release"` ✅ ·
`XF_SANITIZE=""`（**无消毒器**）✅ · 严格浮点（`-fno-fast-math`、`-ffp-contract=off`）✅。

**④ 运行期构建标识（`XfBuild_Ask()`，每个测量进程的第一行输出）**

```
build=XF 0.2.0 [Release GNU 15.2.0]
```

⇒ **本文件的全部读数都来自 `release` 构型**；**没有任何一个数字来自 dev/debug 构型**。

### 2.2 构建命令（**全新配置 + 全新构建；独立构建目录；`-j 8`**）

```bash
# Windows 侧（本机无 cmake/g++ ⇒ 一律走 WSL）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cmake --preset release -B /tmp/xf-perf-build'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cmake --build /tmp/xf-perf-build -j 8'
```

**关于 `-B` 覆盖的说明（重要，勿误读）**：

- 预设 `release` 的默认 `binaryDir` 是 `${sourceDir}/build/release`（`CMakePresets.json`）。
  本次**显式**改到 `/tmp/xf-perf-build`，理由有二：
  ① **不在仓内留构建树**（保持仓库清洁，且避免与其它在飞组员的 `build/release` 抢同一棵缓存）；
  ② WSL 的 `/tmp` 在 ext4 上，编译不被 drvfs（`/mnt/e`）拖慢。
- **两者缓存变量完全相同**：仓内既有的 `build/release/CMakeCache.txt` 实读为
  `CMAKE_BUILD_TYPE=Release` / `CMAKE_CXX_FLAGS_RELEASE=-O3 -DNDEBUG` / `XF_LTO=ON` / `XF_SANITIZE=`
  / `CMAKE_CXX_COMPILER=/usr/bin/c++` / `CMAKE_GENERATOR=Ninja`，
  与 §2.1① 的 `/tmp/xf-perf-build/CMakeCache.txt` **逐项一致**。
- **第三方复算时**可直接用预设默认路径（无需 `-B`）：
  ```bash
  wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cmake --preset release'
  wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cmake --build --preset release -j 8'
  ```
  ⇒ **两种路径产出同一构型**，§2.1③ 的编译命令与 §3 的全部读数均不受影响。
- CMake 4.2.3 **允许** `--preset` 与 `-B` 共存（本次实测通过，返回码 0）。
- 构建产物：`183` 个目标全部完成，`BUILD_RC=0`；13 个静态库 `libxf_{core,math,linalg,mesh,field,solver,post,comp,runtime,io,elem,material,form}.a` 全部产出。

### 2.3 测量驱动（**完整源码内嵌 ⇒ 第三方可零依赖复算**）

> ⚠ **为什么驱动不入库**：本次派工硬约束「只写这一个文件、临时脚本落 `/tmp`」。
> ⇒ 故把驱动源码**逐字内嵌在本文件里**（§2.3.1），第三方复制即可编译复算；
> **但长期看它应当入库**（见 §5.4 的落地清单）。

**编译命令**：

```bash
wsl -e bash -lc 'cd /tmp/xf-perf && g++ -O3 -DNDEBUG -std=c++20 -I /mnt/e/MiniMax/XF/include \
    driver.cpp -o driver -L /tmp/xf-perf-build/src -lxf_linalg -lxf_math -lxf_core -lpthread'
```

**驱动用法**：

```
driver --mode=model|direct|iter|compare --case=lap|cd --k=<int> \
       [--precond=sa_amg|ic|ilu0|jacobi|none] [--tol=1e-8] [--maxit=0]
```

| `--mode` | 做什么 | 输出行 |
|---|---|---|
| `model` | 只建模（自建 CSR + `XfMat_CreatePattern` + `XfMat_Data` + `XfMat_Assemble`） | `case=… build_ms=… model_peak_bytes=… model_arena_peak_bytes=…` |
| `iter` | 建模 + 建预条件器 + `XfIter_Solve` | `mode=iter prec=… precond_ms=… solve_ms=… iters=… report_resid_rel=… oracle_resid_rel=… peak_bytes=… rss_hwm_kb=…` |
| `direct` | 建模 + `XfMat_Solve`（直解分解） | `mode=direct status=… solve_ms=… factor_bytes=… factor_nums=… oracle_resid_rel=…` |
| `compare` | 建模 + 直解解 + 迭代解 + **两者解偏差** | `mode=compare … rel_max_diff=… rel_l2_diff=…` |

**驱动自身的四条测量纪律**（与 `docs/BENCH/README.md` 的三条同源，且更严）：

1. **只用 XF 的公共面**（`include/XF/**`）⇒ 测的是**产品路径**，不是内部捷径。
2. **残差由驱动自建的 CSR 独立复算**（`OracleResidRel`，不借 XF 的乘法路径）⇒ 独立 oracle。
   实测结果：**XF 自报残差与独立 oracle 残差逐位相同**（§3.3 全部算例）。
3. **右端向量确定性构造**（`b_i = 1 + ((37·i + 7) mod 23)/7`，不取随机数；
   且刻意避开 Laplacian 的正弦特征模态 ⇒ CG 不会一步收敛）。
4. **对称矩阵的残差按 `A = L + Lᵀ − diag(L)` 独立复算**，不假设 XF 的对称展开方式。

#### 2.3.1 驱动源码（逐字内嵌，414 行）

```cpp
/*==============================================================================
 *  XF release 性能基线测量驱动（**临时文件**；落 WSL /tmp，不入库）
 *------------------------------------------------------------------------------
 *  用法:
 *    driver --mode=model|direct|iter|compare --case=lap|cd --k=<int> \
 *           [--precond=sa_amg|ic|ilu0|jacobi|none] [--tol=1e-8] [--maxit=0]
 *
 *  输出: 一行 key=value（供外部聚合）
 *
 *  纪律:
 *    · 只用 XF 的**公共面**（include/XF/**）⇒ 测的是产品路径，不是内部捷径。
 *    · 残差由本驱动**自建的 CSR 独立复算**（不借 XF 的乘法路径）⇒ 独立 oracle。
 *    · 右端向量为**确定性**构造（不取随机数）⇒ 跨进程可复算。
 *    · 峰值内存：XF 口径用 XfMem_Stats/XfArena_Stat；进程口径用 /proc/self/status
 *      的 VmHWM（**含本驱动自己的 std::vector 开销**，故两者分别报告）。
 *============================================================================*/
#include "XF/Core/Entity.h"
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Status.h"
#include "XF/Linalg/Iter.h"
#include "XF/Linalg/Precond.h"
#include "XF/Linalg/Sparse.h"
#include "XF/XF.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

double Ms(Clock::time_point a, Clock::time_point b)
{
    return std::chrono::duration<double, std::milli>(b - a).count();
}

/// 稀疏三件套（对称族只存下三角；一般族存全行）
struct Sparse {
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
    int64_t n = 0;
    bool    lowerOnly = true;   ///< true = 只存下三角（对称矩阵）
};

/// 三维七点 Laplacian（**对称，下三角存储**）
/// 约定沿用仓内既有基（tests/Unit/Linalg/TestIter.cpp 的 MakeLaplacian2D）：
///   越界邻居直接省略（= 齐次 Dirichlet 的等价处理），对角恒为 2*维数，离对角 -1。
/// 下三角存储 ⇒ 只保留 col < row 的 3 个轴向邻居 + 对角，行内列索引天然升序。
void MakeLap3D(int32_t k, Sparse* sp)
{
    const int64_t kk = k;
    sp->n = kk * kk * kk;
    sp->lowerOnly = true;
    sp->rowPtr.push_back(0);
    for (int64_t iz = 0; iz < kk; ++iz) {
        for (int64_t iy = 0; iy < kk; ++iy) {
            for (int64_t ix = 0; ix < kk; ++ix) {
                const int64_t me = (iz * kk + iy) * kk + ix;
                if (iz > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - kk * kk)); sp->val.push_back(-1.0); }
                if (iy > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - kk));      sp->val.push_back(-1.0); }
                if (ix > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - 1));       sp->val.push_back(-1.0); }
                sp->colIdx.push_back(static_cast<int32_t>(me));
                sp->val.push_back(6.0);
                sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
            }
        }
    }
}

/// 三维对流-扩散算子（**非对称，全存储**）：-Δ(中心差分) + c·u_x（一阶迎风）
/// ⇒ A(i, i-1) = -1-c 而 A(i-1, i) = -1 ⇒ A ≠ Aᵀ。
void MakeConvDiff3D(int32_t k, double c, Sparse* sp)
{
    const int64_t kk = k;
    sp->n = kk * kk * kk;
    sp->lowerOnly = false;
    sp->rowPtr.push_back(0);
    for (int64_t iz = 0; iz < kk; ++iz) {
        for (int64_t iy = 0; iy < kk; ++iy) {
            for (int64_t ix = 0; ix < kk; ++ix) {
                const int64_t me = (iz * kk + iy) * kk + ix;
                if (iz > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - kk * kk)); sp->val.push_back(-1.0); }
                if (iy > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - kk));      sp->val.push_back(-1.0); }
                if (ix > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - 1));       sp->val.push_back(-1.0 - c); }
                sp->colIdx.push_back(static_cast<int32_t>(me));
                sp->val.push_back(6.0 + c);
                if (ix + 1 < kk) { sp->colIdx.push_back(static_cast<int32_t>(me + 1));       sp->val.push_back(-1.0); }
                if (iy + 1 < kk) { sp->colIdx.push_back(static_cast<int32_t>(me + kk));      sp->val.push_back(-1.0); }
                if (iz + 1 < kk) { sp->colIdx.push_back(static_cast<int32_t>(me + kk * kk)); sp->val.push_back(-1.0); }
                sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
            }
        }
    }
}

/// 确定性右端（**不取随机数**；且刻意避开 Laplacian 的正弦特征模态 ⇒ CG 不会一步收敛）
void MakeRhs(int64_t n, std::vector<double>& b)
{
    b.assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        const uint64_t v = (static_cast<uint64_t>(i) * 37ull + 7ull) % 23ull;
        b[static_cast<size_t>(i)] = 1.0 + static_cast<double>(v) / 7.0;
    }
}

/// 独立后验残差：r = b - A x（A 由本驱动自建的 CSR 独立复算，**不借 XF 的乘法路径**）
/// 对称（下三角）情形：A = L + Lᵀ − diag(L) ⇒ (Ax)_i = y_i + z_i − diag_i·x_i
double OracleResidRel(const Sparse& sp, const std::vector<double>& b,
                      const std::vector<double>& x, double* outAbs)
{
    const int64_t n = sp.n;
    std::vector<double> y(static_cast<size_t>(n), 0.0);
    std::vector<double> z(static_cast<size_t>(n), 0.0);
    std::vector<double> dg(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        double acc = 0.0;
        for (int64_t p = sp.rowPtr[static_cast<size_t>(i)]; p < sp.rowPtr[static_cast<size_t>(i) + 1]; ++p) {
            const int32_t j = sp.colIdx[static_cast<size_t>(p)];
            const double  v = sp.val[static_cast<size_t>(p)];
            acc += v * x[static_cast<size_t>(j)];
            z[static_cast<size_t>(j)] += v * x[static_cast<size_t>(i)];
            if (j == static_cast<int32_t>(i)) { dg[static_cast<size_t>(i)] = v; }
        }
        y[static_cast<size_t>(i)] = acc;
    }
    double num = 0.0;
    double den = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        const double ax = sp.lowerOnly
            ? (y[static_cast<size_t>(i)] + z[static_cast<size_t>(i)] - dg[static_cast<size_t>(i)] * x[static_cast<size_t>(i)])
            : y[static_cast<size_t>(i)];
        const double r = b[static_cast<size_t>(i)] - ax;
        num += r * r;
        den += b[static_cast<size_t>(i)] * b[static_cast<size_t>(i)];
    }
    *outAbs = std::sqrt(num);
    return (den > 0.0) ? std::sqrt(num / den) : std::sqrt(num);
}

/// 进程峰值 RSS（KB）；取不到则返回 -1
long RssHwmKb()
{
    std::FILE* f = std::fopen("/proc/self/status", "r");
    if (f == nullptr) { return -1; }
    char  line[256];
    long  val = -1;
    while (std::fgets(line, sizeof(line), f) != nullptr) {
        if (std::strncmp(line, "VmHWM:", 6) == 0) {
            val = std::strtol(line + 6, nullptr, 10);
            break;
        }
    }
    std::fclose(f);
    return val;
}

XfField MakeField(uint64_t slot, void* buf, int64_t nums)
{
    const XfField h = XF_MAKE_HANDLE(1u, slot, 1u);
    XfField_BindData(h, buf, nums, XF_VALUE_F64);
    return h;
}

const char* StatusName(int32_t s)
{
    switch (s) {
    case XF_OK:                    return "XF_OK";
    case XF_BAD_PARAM:             return "XF_BAD_PARAM";
    case XF_STALE_HANDLE:          return "XF_STALE_HANDLE";
    case XF_OOM:                   return "XF_OOM";
    case XF_NOT_IMPLEMENTED:       return "XF_NOT_IMPLEMENTED";
    case XF_INVALID_DATA:          return "XF_INVALID_DATA";
    case XF_OVERFLOW:              return "XF_OVERFLOW";
    case XF_LINALG_SHAPE:          return "XF_LINALG_SHAPE";
    case XF_LINALG_NO_CONVERGE:    return "XF_LINALG_NO_CONVERGE";
    case XF_LINALG_SINGULAR:       return "XF_LINALG_SINGULAR";
    case XF_LINALG_ILL_COND:       return "XF_LINALG_ILL_COND";
    case XF_LINALG_FILL_EXCEED:    return "XF_LINALG_FILL_EXCEED";
    case XF_LINALG_PRECOND_APPLIC: return "XF_LINALG_PRECOND_APPLIC";
    case XF_LINALG_NO_BACKEND:     return "XF_LINALG_NO_BACKEND";
    case XF_LINALG_BACKEND_CAP:    return "XF_LINALG_BACKEND_CAP";
    default:                       return "XF_OTHER";
    }
}

struct Args {
    std::string mode = "iter";
    std::string cs   = "lap";
    int32_t     k    = 10;
    std::string prec = "sa_amg";
    double      tol  = 1e-8;
    int32_t     maxit = 0;
};

bool ParseArgs(int argc, char** argv, Args* a)
{
    for (int i = 1; i < argc; ++i) {
        const std::string s = argv[i];
        if (s.rfind("--mode=", 0) == 0)         { a->mode = s.substr(7); }
        else if (s.rfind("--case=", 0) == 0)    { a->cs   = s.substr(7); }
        else if (s.rfind("--k=", 0) == 0)        { a->k    = static_cast<int32_t>(std::atoi(s.c_str() + 4)); }
        else if (s.rfind("--precond=", 0) == 0) { a->prec = s.substr(10); }
        else if (s.rfind("--tol=", 0) == 0)      { a->tol  = std::atof(s.c_str() + 6); }
        else if (s.rfind("--maxit=", 0) == 0)    { a->maxit = static_cast<int32_t>(std::atoi(s.c_str() + 8)); }
        else { return false; }
    }
    return true;
}

}  // namespace

int main(int argc, char** argv)
{
    Args args;
    if (!ParseArgs(argc, argv, &args)) {
        std::fprintf(stderr, "bad args\n");
        return 2;
    }

    const bool isLap     = (args.cs == "lap");
    const bool symmetric = isLap;

    std::printf("build=%s\n", XfBuild_Ask());

    /* ── ① 建模：自建 CSR 模式 + 数值 ───────────────────────────────────── */
    Sparse sp;
    const auto tb0 = Clock::now();
    if (isLap) {
        MakeLap3D(args.k, &sp);
    } else {
        MakeConvDiff3D(args.k, 1.0, &sp);
    }
    const auto tb1 = Clock::now();
    const double csrBuildMs = Ms(tb0, tb1);

    std::vector<double> b;
    MakeRhs(sp.n, b);
    std::vector<double> x(static_cast<size_t>(sp.n), 0.0);

    /* ── ② 建 XF 矩阵（两遍装配：建模式 → 填值 → Assemble）────────────── */
    XfArena* arena = nullptr;
    const size_t hint = 1u << 20;
    XfStatus st = XfArena_Create(hint, &arena);
    if (st != XF_OK) { std::fprintf(stderr, "arena failed %d\n", (int)st); return 3; }

    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize   = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry     = symmetric ? XF_MAT_SYMMETRIC : XF_MAT_GENERAL;
    desc.valueKind    = XF_VALUE_F64;
    desc.rowNums      = sp.n;
    desc.rowPtrNums   = sp.n + 1;
    desc.colIdxNums   = static_cast<int64_t>(sp.colIdx.size());
    desc.rowPtr       = sp.rowPtr.data();
    desc.colIdx       = sp.colIdx.data();
    desc.domainNums   = 1;
    desc.rowOwner     = nullptr;

    const auto tp0 = Clock::now();
    XfMat mat = XF_HANDLE_NULL;
    st = XfMat_CreatePattern(arena, &desc, &mat);
    if (st != XF_OK) { std::fprintf(stderr, "create_pattern %d\n", (int)st); return 4; }
    void* data = nullptr;
    st = XfMat_Data(mat, &data);
    if (st != XF_OK) { std::fprintf(stderr, "mat_data %d\n", (int)st); return 5; }
    std::memcpy(data, sp.val.data(), sp.val.size() * sizeof(double));
    st = XfMat_Assemble(mat, 0);
    if (st != XF_OK) { std::fprintf(stderr, "assemble %d\n", (int)st); return 6; }
    const auto tp1 = Clock::now();
    const double xfBuildMs = Ms(tp0, tp1);
    const double buildMs = csrBuildMs + xfBuildMs;

    int64_t nnz = 0;
    (void)XfMat_Nnz(mat, &nnz);

    /* 建模口径峰值（XF 内部） */
    size_t peakLive = 0;
    size_t peakPeak = 0;
    uint64_t allocs = 0;
    (void)XfMem_Stats(&peakLive, &peakPeak, &allocs);
    XfArenaStat ast;
    std::memset(&ast, 0, sizeof(ast));
    (void)XfArena_Stat(arena, &ast);

    std::printf("case=%s k=%d n=%lld nnz=%lld csr_build_ms=%.4f xf_build_ms=%.4f build_ms=%.4f "
                "model_peak_bytes=%zu model_arena_peak_bytes=%zu\n",
                args.cs.c_str(), (int)args.k, (long long)sp.n, (long long)nnz,
                csrBuildMs, xfBuildMs, buildMs, peakPeak, ast.peak);

    if (args.mode == "model") {
        std::printf("mode=model done\n");
        return 0;
    }

    /* ── ③ 求解 ────────────────────────────────────────────────────────── */
    const XfField rhs = MakeField(11u, b.data(), sp.n);
    const XfField xf  = MakeField(12u, x.data(), sp.n);

    (void)XfMem_ResetPeak();

    /* ── 对比模式：直解解 vs 迭代解（路线图 §1.5 ③ 的判据口径）──────────── */
    if (args.mode == "compare") {
        std::vector<double> xdir(static_cast<size_t>(sp.n), 0.0);
        std::vector<double> xitr(static_cast<size_t>(sp.n), 0.0);
        const XfField fdir = MakeField(21u, xdir.data(), sp.n);
        const XfField fitr = MakeField(22u, xitr.data(), sp.n);

        XfSolverOpts so;
        std::memset(&so, 0, sizeof(so));
        so.structSize       = static_cast<int32_t>(sizeof(XfSolverOpts));
        so.kind             = symmetric ? XF_DIRECT_LDLT : XF_DIRECT_LU;
        so.fillLimit        = 0;
        so.memoryLimitBytes = 0;
        so.reuseSymbolic    = 0;
        XfSolveReport srep;
        std::memset(&srep, 0, sizeof(srep));
        const auto td0 = Clock::now();
        const XfStatus dst = XfMat_Solve(mat, rhs, fdir, &so, &srep);
        const auto td1 = Clock::now();
        double drabs = 0.0;
        const double drrel = OracleResidRel(sp, b, xdir, &drabs);

        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
        if (args.prec == "sa_amg") { po.kind = XF_PRECOND_SA_AMG; }
        else if (args.prec == "ic") { po.kind = XF_PRECOND_IC; }
        else if (args.prec == "ilu0") { po.kind = XF_PRECOND_ILU0; }
        else if (args.prec == "jacobi") { po.kind = XF_PRECOND_JACOBI; }
        else { po.kind = XF_PRECOND_NONE; }

        XfArena* arena2 = nullptr;
        (void)XfArena_Create(1u << 20, &arena2);
        int64_t preSlot2 = 0;
        XfPrecond* pre2 = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot2));
        const XfStatus pst2 = XfPrecond_Create(arena2, mat, &po, pre2);

        XfIterOpts io;
        std::memset(&io, 0, sizeof(io));
        io.structSize   = static_cast<int32_t>(sizeof(XfIterOpts));
        io.kind         = symmetric ? XF_ITER_PCG : XF_ITER_BICGSTAB;
        io.iterativeMax = args.maxit;
        io.initPolicy   = XF_ITER_INIT_ZERO;
        io.iterativeTol = args.tol;
        XfIterReport irep;
        std::memset(&irep, 0, sizeof(irep));
        irep.structSize = static_cast<int32_t>(sizeof(XfIterReport));
        const auto ti0 = Clock::now();
        const XfStatus ist = XfIter_Solve(arena2, mat, rhs, fitr, pre2, &io, &irep);
        const auto ti1 = Clock::now();
        double irabs = 0.0;
        const double irrel = OracleResidRel(sp, b, xitr, &irabs);

        double maxDiff = 0.0;
        double maxAbsD = 0.0;
        double l2Diff = 0.0;
        double l2Dir = 0.0;
        for (int64_t i = 0; i < sp.n; ++i) {
            const double d = xdir[static_cast<size_t>(i)] - xitr[static_cast<size_t>(i)];
            const double ad = (d < 0.0) ? -d : d;
            if (ad > maxDiff) { maxDiff = ad; }
            const double a = (xdir[static_cast<size_t>(i)] < 0.0) ? -xdir[static_cast<size_t>(i)]
                                                                  : xdir[static_cast<size_t>(i)];
            if (a > maxAbsD) { maxAbsD = a; }
            l2Diff += d * d;
            l2Dir += xdir[static_cast<size_t>(i)] * xdir[static_cast<size_t>(i)];
        }
        l2Diff = std::sqrt(l2Diff);
        l2Dir = std::sqrt(l2Dir);
        std::printf("mode=compare prec=%s direct_status=%s direct_ms=%.4f direct_resid_rel=%.6e "
                    "iter_status=%s precond_status=%s iter_ms=%.4f iters=%d iter_resid_rel=%.6e "
                    "max_abs_diff=%.6e max_abs_x=%.6e rel_max_diff=%.6e rel_l2_diff=%.6e "
                    "rss_hwm_kb=%ld\n",
                    args.prec.c_str(), StatusName((int)dst), Ms(td0, td1), drrel,
                    StatusName((int)ist), StatusName((int)pst2), Ms(ti0, ti1), (int)irep.iterNums, irrel,
                    maxDiff, maxAbsD,
                    (maxAbsD > 0.0) ? (maxDiff / maxAbsD) : 0.0,
                    (l2Dir > 0.0) ? (l2Diff / l2Dir) : 0.0,
                    RssHwmKb());
        return 0;
    }

    if (args.mode == "direct") {
        XfSolverOpts so;
        std::memset(&so, 0, sizeof(so));
        so.structSize        = static_cast<int32_t>(sizeof(XfSolverOpts));
        so.kind              = symmetric ? XF_DIRECT_LDLT : XF_DIRECT_LU;
        so.iterativeMax      = 0;
        so.iterativeTol      = 0.0;
        so.fillLimit         = 0;      // 0 = 不限
        so.memoryLimitBytes  = 0;
        so.reuseSymbolic     = 0;
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        const auto ts0 = Clock::now();
        const XfStatus s2 = XfMat_Solve(mat, rhs, xf, &so, &rep);
        const auto ts1 = Clock::now();
        double rabs = 0.0;
        const double rrel = OracleResidRel(sp, b, x, &rabs);
        size_t pk = 0; size_t lv = 0; uint64_t al = 0;
        (void)XfMem_Stats(&lv, &pk, &al);
        XfArenaStat a2; std::memset(&a2, 0, sizeof(a2)); (void)XfArena_Stat(arena, &a2);
        std::printf("mode=direct status=%s solve_ms=%.4f factor_bytes=%lld factor_nums=%d "
                    "report_resid_rel=%.6e oracle_resid_rel=%.6e oracle_resid_abs=%.6e "
                    "peak_bytes=%zu live_bytes=%zu alloc_nums=%llu arena_peak_bytes=%zu rss_hwm_kb=%ld\n",
                    StatusName((int)s2), Ms(ts0, ts1), (long long)rep.factorBytes, (int)rep.factorNums,
                    rep.residRelative, rrel, rabs, pk, lv, (unsigned long long)al, a2.peak, RssHwmKb());
        return 0;
    }

    /* ── 迭代路径 ─────────────────────────────────────────────────────── */
    XfPrecondOpts po;
    std::memset(&po, 0, sizeof(po));
    po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
    if (args.prec == "sa_amg") { po.kind = XF_PRECOND_SA_AMG; }
    else if (args.prec == "ic") { po.kind = XF_PRECOND_IC; }
    else if (args.prec == "ilu0") { po.kind = XF_PRECOND_ILU0; }
    else if (args.prec == "jacobi") { po.kind = XF_PRECOND_JACOBI; }
    else { po.kind = XF_PRECOND_NONE; }

    /* ⚠ `XfPrecond*` 是**不透明句柄槽**：调用方须给出 8 字节存储的地址，
     *   传 nullptr 会被入口以 XF_BAD_PARAM 拒绝（与仓内既有测试同款写法）。*/
    int64_t preSlot = 0;
    XfPrecond* pre = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));
    const auto tpc0 = Clock::now();
    const XfStatus pst = XfPrecond_Create(arena, mat, &po, pre);
    const auto tpc1 = Clock::now();

    XfIterOpts io;
    std::memset(&io, 0, sizeof(io));
    io.structSize   = static_cast<int32_t>(sizeof(XfIterOpts));
    io.kind         = symmetric ? XF_ITER_PCG : XF_ITER_BICGSTAB;
    io.iterativeMax = args.maxit;
    io.initPolicy   = XF_ITER_INIT_ZERO;
    io.iterativeTol = args.tol;

    XfIterReport rep;
    std::memset(&rep, 0, sizeof(rep));
    rep.structSize = static_cast<int32_t>(sizeof(XfIterReport));

    const auto ts0 = Clock::now();
    const XfStatus s2 = XfIter_Solve(arena, mat, rhs, xf, pre, &io, &rep);
    const auto ts1 = Clock::now();

    double rabs = 0.0;
    const double rrel = OracleResidRel(sp, b, x, &rabs);
    size_t pk = 0; size_t lv = 0; uint64_t al = 0;
    (void)XfMem_Stats(&lv, &pk, &al);
    XfArenaStat a2; std::memset(&a2, 0, sizeof(a2)); (void)XfArena_Stat(arena, &a2);

    std::printf("mode=iter prec=%s precond_status=%s precond_ms=%.4f solve_status=%s "
                "solve_ms=%.4f iters=%d converged=%d report_resid_rel=%.6e report_resid_abs=%.6e "
                "oracle_resid_rel=%.6e oracle_resid_abs=%.6e tol_used=%.6e max_iter_used=%d "
                "workspace_bytes=%lld peak_bytes=%zu live_bytes=%zu alloc_nums=%llu "
                "arena_peak_bytes=%zu rss_hwm_kb=%ld\n",
                args.prec.c_str(), StatusName((int)pst), Ms(tpc0, tpc1), StatusName((int)s2),
                Ms(ts0, ts1), (int)rep.iterNums, (int)rep.converged,
                rep.residRelative, rep.residNorm, rrel, rabs, rep.tolUsed, (int)rep.maxIterUsed,
                (long long)rep.workspaceBytes, pk, lv, (unsigned long long)al, a2.peak, RssHwmKb());
    return 0;
}
```

### 2.4 逐算例复算命令（**全部读数都能用这些命令原样复跑**）

```bash
# ── 建模 ──
wsl -e bash -lc '/tmp/xf-perf/driver --mode=model --case=lap --k=20'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=model --case=lap --k=50'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=model --case=lap --k=100'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=model --case=cd  --k=20'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=model --case=cd  --k=50'

# ── 迭代（对称：PCG + IC / PCG + SA-AMG；非对称：BiCGSTAB + ILU0）──
wsl -e bash -lc '/tmp/xf-perf/driver --mode=iter --case=lap --k=20 --precond=ic     --tol=1e-8'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=iter --case=lap --k=20 --precond=sa_amg --tol=1e-8'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=iter --case=lap --k=50 --precond=ic     --tol=1e-8'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=iter --case=lap --k=50 --precond=sa_amg --tol=1e-8'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=iter --case=lap --k=100 --precond=ic     --tol=1e-8'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=iter --case=lap --k=100 --precond=sa_amg --tol=1e-8'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=iter --case=cd  --k=20 --precond=ilu0    --tol=1e-8'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=iter --case=cd  --k=50 --precond=ilu0    --tol=1e-8'

# ── 直解（分解）──
wsl -e bash -lc '/tmp/xf-perf/driver --mode=direct --case=lap --k=6'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=direct --case=lap --k=8'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=direct --case=lap --k=10'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=direct --case=lap --k=12'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=direct --case=lap --k=15'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=direct --case=lap --k=20'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=direct --case=cd  --k=6'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=direct --case=cd  --k=8'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=direct --case=cd  --k=10'

# ── 直解解 vs 迭代解（§1.5 ③ 判据）──
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=lap --k=12 --precond=ic     --tol=1e-12'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=lap --k=12 --precond=ic     --tol=1e-14'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=lap --k=12 --precond=sa_amg --tol=1e-12'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=lap --k=15 --precond=ic     --tol=1e-12'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=lap --k=15 --precond=ic     --tol=1e-14'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=lap --k=15 --precond=sa_amg --tol=1e-12'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=lap --k=20 --precond=ic     --tol=1e-12'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=lap --k=20 --precond=ic     --tol=1e-14'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=lap --k=20 --precond=sa_amg --tol=1e-12'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=cd  --k=8  --precond=ilu0    --tol=1e-12'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=cd  --k=8  --precond=ilu0    --tol=1e-14'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=cd  --k=10 --precond=ilu0    --tol=1e-12'
wsl -e bash -lc '/tmp/xf-perf/driver --mode=compare --case=cd  --k=10 --precond=ilu0    --tol=1e-14'
```

⚠ **两条复算纪律**（否则数字对不上）：

1. **`--tol` 必须显式给**：默认 1e-8；§3.5 的判据对照用 1e-12 / 1e-14。
2. **`--precond` 决定算法路径**：对称算例走 `XF_ITER_PCG`，非对称算例走 `XF_ITER_BICGSTAB`
   （由 `--case` 决定，不随 `--precond` 变）。

### 2.5 测量方法学（**每条读数的采样口径**）

| 项 | 本次做法 |
|---|---|
| 采样方式 | **每个配置跑 3 次独立进程**；报 **min / median / max**（`docs/BENCH/README.md` 纪律 ②：min 是最稳统计量） |
| 计时器 | `std::chrono::steady_clock`（与 `tools/bench/BenchMain.cpp` 同款；不用 `high_resolution_clock`） |
| 峰值内存复位 | `XfMem_ResetPeak()` 在**计时区之外**调用（`docs/BENCH/README.md` 纪律 ③） |
| 预热 | ⚠ **本次未做进程内预热轮**（每个进程都是冷启动，首次触页延迟被计入）⇒ 这一点在 §4.5 明列为局限；`min` 口径对此最不敏感 |
| 进程隔离 | 逐个进程串行执行；同批测量期间未并行跑其它负载 |
| 确定性核对 | 3 次独立进程的**迭代数与残差逐位相同**（§3.3）⇒ 数值侧确定性成立 |

---

## 3. 逐算例读数

### 3.1 算例定义（**构造规则逐字给出 ⇒ 可被第三方重建**）

| 算例族 | 算子 | 存储 | n | 构造规则 |
|---|---|---|---|---|
| `lap`（**对称**） | 三维七点 Laplacian | `XF_MAT_SYMMETRIC`（**只存下三角**） | k³ | 节点 `(ix,iy,iz)` 的编号 `me = (iz·k + iy)·k + ix`；保留 3 个下三角轴向邻居（`me−k²`、`me−k`、`me−1`）+ 对角；**对角恒 6.0**，轴向邻居 **−1.0**；越界邻居直接省略（齐次 Dirichlet 的等价处理） |
| `cd`（**非对称**） | 三维对流-扩散 `−Δ + c·u_x`（c = 1.0，一阶迎风） | `XF_MAT_GENERAL`（**全存储**） | k³ | 同上 7 点邻接，但 `A(i, i−1) = −1−c = −2.0` 而 `A(i−1, i) = −1.0` ⇒ **A ≠ Aᵀ**；对角 `6.0 + c = 7.0` |

⇒ 约定沿用仓内既有基（`tests/Unit/Linalg/TestIter.cpp` 的 `MakeLaplacian2D`：越界邻居省略、
对角恒 2·维数、离对角 −1）⇒ **与仓内既有的数值基一致**，不是另起炉灶。

**右端向量（确定性，不取随机数）**：`b_i = 1 + ((37·i + 7) mod 23)/7`，`i = 0…n−1`。
刻意避开 Laplacian 的正弦特征模态 ⇒ CG 不会一步收敛（与仓内 `FixedVector` 同款理由）。

### 3.2 建模读数（**3 次独立进程；min / median / max**）

| 算例 | n | nnz | build_ms min | median | max | XF Arena 已用峰值 (B) | 驱动自身占用 (MiB) |
|---|---|---|---|---|---|---|---|
| `lap` k=20 | 8,000 | 30,800 | **1.378** | 1.450 | 1.546 | 465,860 | 0.72 |
| `lap` k=50 | 125,000 | 492,500 | **16.698** | 20.428 | 24.978 | 3,940,072 | 11.36 |
| `lap` k=100 | 1,000,000 | 3,970,000 | **218.447** | 254.546 | 352.476 | 31,760,072 | 91.21 |
| `cd` k=20 | 8,000 | 53,600 | **1.878** | 1.983 | 2.160 | 739,460 | 0.98 |
| `cd` k=50 | 125,000 | 860,000 | **29.387** | 32.329 | 46.332 | 6,880,072 | 15.56 |

复算命令见 §2.4「建模」段。

⇒ **Arena 已用峰值在 3 次运行中逐位相同**（确定性分配）⇒ 内存读数可作硬门禁（与挂钟不同）。
⇒ **建模标度 ≈ n^1.05**（近线性）⇒ **建模不是瓶颈**。

### 3.3 迭代求解读数（**3 次独立进程；`--tol=1e-8`**）

| 算例 | 预条件器 | 迭代数 | 相对残差（XF 自报 = 独立 oracle，**逐位相同**） | 预条件构建 ms min | 求解 ms min | median | max | 进程 RSS 高水位 (KB) min | Arena 已用峰值 (B) | XF 累计分配 (B) |
|---|---|---|---|---|---|---|---|---|---|---|
| `lap` k=20 | IC | **24** | 5.188554e-09 | 1.079 | **9.411** | 10.662 | 15.754 | 6,616 | 1,028,096 | 10,692,384 |
| `lap` k=20 | SA-AMG | **21** | 5.929861e-09 | 23.774 | **36.600** | 51.560 | 60.585 | 9,196 | 1,873,280 | 13,144,472 |
| `lap` k=50 | IC | **55** | 5.572415e-09 | 17.339 | **505.398** | 665.616 | 732.742 | 41,608 | 8,000,064 | 316,613,008 |
| `lap` k=50 | SA-AMG | **34** | 6.580796e-09 | 390.918 | **1,347.571** | 1,625.836 | 2,054.231 | 84,260 | 25,187,136 | 278,739,552 |
| `lap` k=100 | IC | **98** | 9.356796e-09 | 155.099 | **10,868.632** | 20,780.348 | 21,359.966 | 303,812 | 64,000,064 | 4,257,933,024 |
| `lap` k=100 | SA-AMG | **61** | 9.631509e-09 | 4,439.145 | **47,333.575** | 53,151.157 | 64,880.618 | 653,860 | 206,161,856 | 3,316,776,592 |
| `cd` k=20 | ILU0 | **15** | 5.801250e-09 | 2.082 | **9.052** | 9.991 | 12.227 | 7,932 | 1,013,568 | 4,980,864 |
| `cd` k=50 | ILU0 | **27** | 4.975406e-09 | 31.232 | **358.621** | 390.366 | 913.654 | 61,384 | 11,000,064 | 60,389,872 |

**逐次确定性**：3 次独立进程的**迭代数与相对残差逐位相同**（24/24/24、55/55/55、98/98/98、…）
⇒ ⇒ **迭代数与残差是确定性指标 ⇒ 可作硬门禁**（挂钟不是，见 §4.3）。

**由上表反推的标度（min 口径）**：

| 量 | n: 8,000 → 125,000 → 1,000,000 | 标度指数 |
|---|---|---|
| PCG+IC 求解总时长 | 9.411 → 505.398 → 10,868.632 ms | **1.461** |
| PCG+IC **每次迭代**成本 | 0.392 → 9.19 → 110.90 ms | **1.169** |
| PCG+IC 迭代次数 | 24 → 55 → 98 | **0.291** |
| PCG+SA-AMG 求解总时长 | 36.600 → 1,347.571 → 47,333.575 ms | **1.484** |
| PCG+SA-AMG **每次迭代**成本 | 1.743 → 39.63 → 775.96 ms | **1.263** |
| PCG+SA-AMG 迭代次数 | 21 → 34 → 61 | **0.221** |
| BiCGSTAB+ILU0（`cd`）求解总时长 | 9.052 → 358.621 ms（n: 8,000 → 125,000） | **1.338** |

⇒ **迭代次数增长是次线性的（0.22–0.29，符合 3D 的 ~n^{1/3} 理论）⇒ 收敛品质没有失控**。
⇒ ⚠ **每次迭代成本超线性（1.17–1.26）** ⇒ **增量在预条件器施加侧，不在 SpMV 侧**（SpMV 应为 O(nz)≈O(n)）。

**内存归属（1M DOF，`lap` k=100）**：

| 口径 | PCG+IC | PCG+SA-AMG |
|---|---|---|
| 进程 RSS 高水位（VmHWM） | 303,812 KB = 296.69 MiB | 653,860 KB = 638.54 MiB |
| 驱动自身占用（`8(n+1) + 12·nnz + 24n + 24n`） | 91.21 MiB | 91.21 MiB |
| ⇒ **XF 侧净占用** | **≈ 205.48 MiB** | **≈ 547.33 MiB** |

⇒ **IC 路径的内存比 SA-AMG 少 2.7 倍，但迭代次数多 1.61 倍**；
⇒ **SA-AMG 路径在 1M DOF 上用 547 MiB、47.3 s 换 61 次迭代；IC 用 205 MiB、10.9 s 换 98 次迭代**
⇒ ⇒ **在本基线上 IC 是 1M DOF 的更优解（快 4.4 倍、省 2.7 倍内存）**，
与 `04 篇` 把 SA-AMG 定为「3D 默认主路径」的选型**在性能上不一致** ⇒ **建议负责人复核该选型**（本组不决策）。

### 3.4 直解（分解）路径读数

**对称算例（`XF_DIRECT_LDLT`，`lap`）**：

| k | n | 分解耗时 ms（单次） | 3 次独立进程 min / median / max | 因子非零元数 | 因子字节 | 进程 RSS 高水位 (KB) | 分配次数 | XF 累计分配 (B) | 独立 oracle 相对残差 |
|---|---|---|---|---|---|---|---|---|---|
| 6 | 216 | 7.0281 | — | 3,218 | 42,080 | 4,600 | 2,315 | 2,618,048 | 2.349884e-15 |
| 8 | 512 | 67.2672 | — | 12,268 | 155,416 | 5,256 | 6,246 | 12,951,772 | 4.699331e-15 |
| 10 | 1,000 | 367.5731 | **270.628 / 319.611 / 378.688** | 34,570 | 430,848 | 6,712 | 13,083 | 60,374,436 | 7.874608e-15 |
| 12 | 1,728 | 1,406.5545 | — | 79,517 | 981,860 | 9,920 | 23,998 | 210,745,696 | 1.276607e-14 |
| 15 | 3,375 | 7,859.7512 | — | 226,236 | 2,768,840 | 19,484 | 48,467 | 1,041,610,664 | 2.121716e-14 |
| 20 | 8,000 | 96,667.2492 | **89,320.751 / 95,892.526 / 97,603.249** | 975,669 | 11,836,036 | 67,496 | 127,322 | 9,579,131,408 | 4.780012e-14 |

**非对称算例（`XF_DIRECT_LU`，`cd`）**：

| k | n | 分解耗时 ms（单次） | 因子非零元数 | 因子字节 | 进程 RSS 高水位 (KB) | 分配次数 | XF 累计分配 (B) | 独立 oracle 相对残差 |
|---|---|---|---|---|---|---|---|---|
| 6 | 216 | 11.8995 | 3,218 | 79,840 | 4,712 | 3,257 | 2,839,516 | 1.730422e-15 |
| 8 | 512 | 107.1098 | 12,268 | 300,592 | 5,696 | 8,620 | 13,775,488 | 3.256186e-15 |
| 10 | 1,000 | 598.6684 | 34,570 | 841,696 | 7,808 | 17,867 | 63,900,368 | 5.267838e-15 |

**直解路径的标度（`lap`，n: 216 → 8,000，37.0×）**：

| 量 | 变化 | 标度指数 |
|---|---|---|
| **分解耗时** | 7.0281 → 96,667.2492 ms（13,750×） | **2.638** |
| 因子非零元数 | 3,218 → 975,669（303.2×） | 1.582 |
| 进程 RSS 高水位 | 4,600 → 67,496 KB（14.67×） | 0.744 |
| 分配次数 | 2,315 → 127,322（55.0×） | 1.109 |
| XF 累计分配字节 | 2,618,048 → 9,579,131,408（3,659×） | 2.272 |

⇒ ⇒ **分解耗时的指数（2.638）远高于因子规模指数（1.582）** ⇒
**时间增长不能由因子规模解释** ⇒ 直解路径存在**与因子规模无关的超线性分量**。
⇒ 实测佐证：n = 8,000 时分配次数 **127,322** 次、累计分配 **9.58 GB**，
而实际驻留只有 **65.91 MiB**（相差 **138.6 倍**）⇒ **反复分配/释放大块工作区**是主要嫌疑。

⇒ ⚠ **外推（仅供量级参考，**不是实测**）**：按 n^2.638 从 n = 8,000 外推 ⇒
n = 125,000 约 **1.26e5 s ≈ 4 天**；n = 1,000,000 约 **3.04e7 s ≈ 964 天**。
⇒ ⇒ **直解路径在本实现下无法支撑 100 万 DOF**；
⇒ ⇒ 同规模下迭代路径（PCG+IC，n = 1,000,000）实测 **10.87 s**
⇒ ⇒ **直解与迭代在 100 万 DOF 上的外推差距 ≈ 2.8e6 倍**。

### 3.5 直解解 vs 迭代解（**路线图 §1.5 ③ 判据的真实规模实测**）

判据：「与直解解的偏差 < 1e-10」。
⇒ **方法学要点**：迭代容差必须**显著严于** 1e-10，否则观测到的偏差只是「按请求容差停的」结果
⇒ ⇒ 同时给 **tol=1e-12** 与 **tol=1e-14** 两组。
⇒ 偏差口径：`rel_max_diff = max|x_direct − x_iter| / max|x_direct|`；
`rel_l2_diff = ‖x_direct − x_iter‖₂ / ‖x_direct‖₂`。

**迭代容差 = 1e-12**：

| 算例 | n | 直解耗时 ms | 直解 oracle 残差 | 迭代数 | 迭代 oracle 残差 | `rel_max_diff` | `rel_l2_diff` | **判据 <1e-10** |
|---|---|---|---|---|---|---|---|---|
| `lap` k=12 IC | 1,728 | 1,254.0505 | 1.276607e-14 | 24 | 6.248971e-13 | **1.629067e-13** | 9.449339e-14 | ✅ 成立 |
| `lap` k=12 SA-AMG | 1,728 | 1,197.3970 | 1.276607e-14 | 13 | 1.452400e-13 | **2.168129e-14** | 1.105770e-14 | ✅ 成立 |
| `lap` k=15 IC | 3,375 | 7,313.3827 | 2.121716e-14 | 28 | 8.795658e-13 | **1.507604e-13** | 7.982358e-14 | ✅ 成立 |
| `lap` k=15 SA-AMG | 3,375 | 6,886.6552 | 2.121716e-14 | 29 | 4.715528e-13 | **5.134488e-14** | 2.604498e-14 | ✅ 成立 |
| `lap` k=20 IC | 8,000 | 90,330.9136 | 4.780012e-14 | 36 | 3.431437e-13 | **9.353584e-14** | 5.418829e-14 | ✅ 成立 |
| `lap` k=20 SA-AMG | 8,000 | 112,053.9619 | 4.780012e-14 | 30 | 5.745345e-13 | **9.093140e-14** | 2.635977e-14 | ✅ 成立 |
| `cd` k=8 ILU0 | 512 | 79.8573 | 3.256186e-15 | 10 | 5.946337e-13 | **5.711448e-13** | 3.258080e-13 | ✅ 成立 |
| `cd` k=10 ILU0 | 1,000 | 459.3742 | 5.267838e-15 | 12 | 2.048038e-13 | **9.309268e-14** | 7.467389e-14 | ✅ 成立 |

**迭代容差 = 1e-14（收紧到机器精度量级）**：

| 算例 | n | 直解耗时 ms | 迭代数 | 迭代 oracle 残差 | `rel_max_diff` | `rel_l2_diff` | **判据 <1e-10** |
|---|---|---|---|---|---|---|---|
| `lap` k=12 IC | 1,728 | 1,523.3115 | 28 | 8.087914e-15 | **6.385586e-15** | 4.298573e-15 | ✅ 成立 |
| `lap` k=15 IC | 3,375 | 7,291.6924 | 33 | 6.608491e-15 | **9.992485e-15** | 6.191970e-15 | ✅ 成立 |
| `lap` k=20 IC | 8,000 | 93,462.0975 | 43 | 1.123838e-14 | **9.409593e-15** | 4.935746e-15 | ✅ 成立 |
| `cd` k=8 ILU0 | 512 | 80.2936 | 12 | 2.810307e-15 | **2.091011e-15** | 1.056073e-15 | ✅ 成立 |
| `cd` k=10 ILU0 | 1,000 | 492.9898 | 13 | 8.517320e-15 | **5.226752e-15** | 3.793696e-15 | ✅ 成立 |

⇒ ✅ **§1.5 ③ 的判据在 n = 8,000 上实测成立**（此前只在 6×6 = 36 DOF 上测过 ⇒ **规模提升 222 倍**）。
⇒ ⚠ **但 tol=1e-14 时的偏差已经落到直解解自身精度量级**（直解 oracle 残差 4.780012e-14）
⇒ ⇒ **该尺度上的偏差数字不再能区分「迭代解更准」与「直解解的误差」** ⇒ 判据取 **1e-10** 是合理的余量。
⇒ ❌ **该判据在 100 万 DOF 上仍未实测**（直解参照不可达，见 §1.2）⇒ **§1.5 ③ 未完全达标**。

### 3.6 附带实测：`XfMem_Stats` 的语义（发现 F1 的直接证据）

探针源码（`memprobe.cpp`，与主驱动同链接方式）：

```cpp
size_t live = 0, peak = 0; uint64_t calls = 0;
void* p = nullptr; const size_t kSize = 64u * 1024u * 1024u;
(void)XfMem_Stats(&live, &peak, &calls);   /* before */
(void)XfMem_Alloc(kSize, &p);
(void)XfMem_Stats(&live, &peak, &calls);   /* after_alloc  */
XfMem_Free(p);
(void)XfMem_Stats(&live, &peak, &calls);   /* after_free   */
void* q = nullptr; (void)XfMem_Alloc(kSize, &q);
(void)XfMem_Stats(&live, &peak, &calls);   /* after_realloc */
```

实测输出（逐字）：

```
before_alloc live=0 peak=0 allocs=0
after_alloc  live=67108864 peak=67108864 allocs=1
after_free   live=67108864 peak=67108864 allocs=1
after_realloc live=134217728 peak=134217728 allocs=2
```

⇒ **释放 64 MiB 后 `live` 仍为 67,108,864；再分配 64 MiB 后变为 134,217,728**
⇒ ⇒ `liveBytes` 是**累计分配量**（只增不减），`peakBytes` 是**该累计量的高水位**
⇒ ⇒ **与冻结头 `include/XF/Core/Mem.h` 的「当前存活字节」/「历史峰值字节」措辞不符**
（实现侧 `src/Core/Service/Mem.cpp` 的 `XfMem_Free` 不对计数做任何减法，全文无 `fetch_sub`）。
⇒ ⇒ **本文件的所有「内存」读数均不采用 `XfMem_Stats` 的 `peak_bytes`**；
它只以「XF 累计分配 (B)」的身份出现，并已注明口径。

---

## 4. 诚实边界

### 4.1 ① 仓内无旧基线可对照 ⇒ 本文件是**首基线**，**不是**回归对比

⇒ §1.1 已逐项列出实读证据：`docs/BENCH/current-bench.txt` 只有占位套件的 0.0000 ms 行；
`tools/benchgate.py` 不存在；`tools/bench/BenchMain.cpp` 只注册占位套件。
⇒ ⇒ **本文件不能回答「这次改动比上次快还是慢」**（因为没有上次）；
它只能回答「**当前状态是多少钱**」，并为**将来**的回归判定提供第一份参照。

### 4.2 ② 实际达到的最大规模，与 100 万 DOF 目标的差距

| 口径 | 实测达到 | 与 100 万 DOF 的差距 | 差距的**原因**（实测支撑） |
|---|---|---|---|
| 迭代求解 | **n = 1,000,000** | ✅ **无差距** | — |
| 建模 | **n = 1,000,000** | ✅ **无差距** | — |
| 直解分解 | **n = 8,000** | ❌ 差 **125 倍** | 分解耗时标度 **n^2.638**（远超因子规模指数 1.582）⇒ 外推 n=1e6 需 ≈964 天 |
| §1.5 ③ 判据（与直解解对账） | **n = 8,000** | ❌ 差 **125 倍** | 同上：判据需要**同规模直解参照解**，而直解参照解不可达 |

⇒ **不得**把 n = 8,000 的判据结果说成「100 万 DOF 已验证」——
⇒ **判据验证的规模是 8,000 DOF**，比原来的 36 DOF 提升 222 倍，但**离 100 万还差 125 倍**。

### 4.3 ③ 哪些读数受**挂钟 / 共享机器**影响，**不能当严格门禁**

| 读数 | 是否受挂钟影响 | 实测离散度（3 次独立进程，max/min） | 能否作门禁 |
|---|---|---|---|
| **迭代数** | 否（确定性） | 1.000 | ✅ **可作硬门禁（±0）** |
| **相对残差** | 否（确定性） | 1.000 | ✅ **可作硬门禁** |
| **直解因子非零元数 / 因子字节** | 否（确定性） | 1.000 | ✅ **可作硬门禁** |
| **解偏差 rel_max / rel_l2** | 否（确定性） | 1.000 | ✅ **可作硬门禁** |
| **Arena 已用峰值** | 否（确定性分配） | 1.000 | ✅ **可作硬门禁** |
| **建模耗时** | ✅ 是 | 1.12–1.61 | ⚠ 只能作**宽松上限** |
| **迭代求解耗时** | ✅ 是 | 1.35–1.97 | ⚠ 只能作**宽松上限** |
| **预条件器构建耗时** | ✅ 是 | 1.14–1.92 | ⚠ 只能作**宽松上限** |
| **直解耗时** | ✅ 是 | 1.09–1.40 | ⚠ **不建议设门禁**（单次已 89–98 s） |

**全部 15 个配置的挂钟离散度（max/min）**：区间 **[1.09, 2.55]**，**中位 1.50**。

⚠ **为什么离散度这么大**：本机是 **WSL2 虚拟机**（Microsoft hypervisor 客户机，36 vCPU，2 NUMA 节点），
**宿主机层面的争用无法排除**；且每个测量进程都是**冷启动**（无进程内预热轮，§2.5）。
⇒ ⇒ **任何基于挂钟的硬门禁，容差不得低于 2.55×**（否则假红），建议按 **3.0×** 取。

### 4.4 ④ 内存读数的口径坑（**读本文件数字前必读**）

| 口径 | 本文件用法 | 说明 |
|---|---|---|
| 进程 RSS 高水位（`/proc/self/status` 的 `VmHWM`） | ✅ **主口径** | 真实驻留峰值；**但含驱动自身的 `std::vector`**（已在 §3.3 给出拆分公式与净占用） |
| `XfArena_Stat(...).peak` | ✅ **XF 侧口径** | Arena **已用**字节的真实高水位（不含未触碰的保留容量） |
| `XfMem_Stats(...).peakBytes` | ⚠ **仅作「XF 累计分配」引用** | **不是峰值内存**（§3.6 已实测证明）；直解 n=8,000 处它比实际驻留高 **138.6 倍** |

⇒ ⇒ **引用本文件的内存数字时，请用「进程 RSS 高水位 − 驱动自身占用」作为 XF 的净占用**，
**不要**把「XF 累计分配」叫作「峰值内存」。

### 4.5 ⑤ 测量方法学本身的局限（**不掩饰**）

1. **未做进程内预热轮**：每个测量进程都是冷启动，首次触页延迟被计入。
   ⇒ 取 `min` 口径可最大程度中和，但 `min` 仍可能**偏乐观**（相对「长期稳态」）。
   ⇒ **本基线不是稳态基线**；门禁落地时建议在驱动里补 `warmup` 轮（`docs/BENCH/README.md` 纪律 ①）。
2. **只测了 L2 的稀疏算子路径**：算例是驱动自建的离散化，**未覆盖 L7 装配 / L8 求解器的真实链**，
   也**未覆盖网格层（L3，当前为桩）**。⇒ **本基线是「L2 线性代数」的性能基线，不是「XF 整机」的性能基线**。
3. **未做线程数扫描**：`XF_THREAD_MAX=0`（自动探测物理核），本批**未**测量 1/2/4/8 线程的差异
   ⇒ **「并行加速比」在本文件中无数据**。
4. **直解路径的规模上界是「测不动」而非「跑不出错」**：n = 8,000 全部返回 `XF_OK`；
   再往上没有跑（预计单次数十分钟到数小时），故「直解在 n=12,500 上会不会 OOM」**未测**。
5. **`cd` 算例只做到 n = 125,000**（非对称算例未上 100 万 DOF）⇒
   **非对称路径的 100 万 DOF 表现未实测**。
6. **单个编译器/单个平台**：只有 GNU 15.2.0 + WSL2 一组；MSVC / clang 下**未测**。

### 4.6 ⑥ **基线的源码出处没有被钉住**（**本节是本文件最重要的诚实边界**）

⚠ **本次测量是在一个**含有其它组员**未提交在途改动的**工作树**上做的** ⇒ 基线刻画的是
「**当时工作树里的实现**」，**不是**某个已提交修订。

**构建窗口与源码快照的精确关系（实测时间戳）**：

| 事件 | 时间（2026-10-23） |
|---|---|
| `cmake --preset release -B /tmp/xf-perf-build`（配置期） | 09:07:47 |
| 全部目标文件编译完成（`IterKrylov.cpp.o` 09:08:08.628 … `Precond.cpp.o` 09:08:08.960） | **09:08:07 – 09:08:09** |
| `libxf_linalg.a` 链接完成 | 09:08:09 |
| 构建结束（`BUILD_RC=0`） | 09:08:32 |
| `src/Linalg/Precond/Precond.cpp` 最后修改（**在构建之前** ⇒ 含在本二进制里） | 08:45:47 |
| `src/Linalg/Iter/IterKrylov.cpp` 最后修改（**在构建之后** ⇒ 不含） | 09:09:03 |
| `src/Linalg/LinalgInternal.h` 最后修改（**在构建之后** ⇒ 不含） | 09:10:27 |
| `include/XF/Linalg/Iter.h` 最后修改（**在构建之后** ⇒ 不含） | 09:12:08 |
| `include/XF/Linalg/Precond.h` 最后修改（**在构建之后** ⇒ 不含） | 09:13:50 |
| `src/Linalg/Solve/Solve.cpp` 最后修改（**在构建之后** ⇒ 不含） | 09:18:37 |
| `src/Linalg/Iter/Iter.cpp` 最后修改（**在构建之后** ⇒ 不含） | 09:44:50 |

⇒ ⇒ **好消息**：全部目标文件都在 **09:08:07–09:08:09 这 3 秒内**编译完成，
且所有「构建后被改动」的文件都在 **09:09:03 之后**才动 ⇒
**本二进制内部自洽**，对应「**2026-10-23 09:08:09 的工作树快照**」，
**不存在**「同一棵构建树里混编两个版本」的问题。

⇒ ⇒ **坏消息（必须写明）**：

1. **基线不是钉在某个 commit 上的**。`git rev-parse HEAD` = `0ca5fa9e10c792b4649db6fbff7142bdbf75077b`
   （2026-10-22 21:29:57），而测量时工作树相对 HEAD 有 **27 个已修改文件 + 6 个未跟踪文件**，
   其中**直接落在本次被测路径上**的有：
   `src/Linalg/Precond/Precond.cpp`（**含在本二进制里**）、
   `src/Linalg/Iter/Iter.cpp`、`src/Linalg/LinalgInternal.h`、`include/XF/Linalg/Iter.h`、
   `include/XF/Linalg/Precond.h`、`include/XF/Linalg/Eigen.h`、`src/Linalg/Eigen/Eigen.cpp`
   （以上五项均**不含**在本二进制里），以及未跟踪的新文件 `src/Linalg/Iter/IterKrylov.cpp`（**不含**）。
2. ⇒ **第三方无法按字节复现本二进制**：上述「构建后被改动」的文件，其**构建时的内容已被覆盖且从未提交**
   ⇒ **无法还原** ⇒ **「同一条命令 ⇒ 同一读数」这一条在本基线上目前只对 §2.4 的算例定义与命令成立，
   对「源码状态」不成立**。
3. ⇒ **本文件的数字仍然有效**（它们是**真实测量**，且二进制自洽），但它们刻画的是**在途实现**。
   ⇒ ⇒ **作为门禁基线，它还差一步**：**须先把这些 L2 改动提交，然后在那个 commit 上重测一次**，
   本文件（或其继任者）才能成为**可复现的**门禁基线。

⇒ **给负责人的一句话**：本基线足以支撑**裁「性能门禁」的指标与容差**（§5 的建议不依赖源码出处），
但**不宜直接当作长期门禁基线**入库 —— **建议：先落 commit，再在 commit 上重跑 §2.4 的命令重生成基线**。

---

## 5. 门禁化建议（**供负责人裁「性能门禁」**）

### 5.1 建议的门禁指标（**分两档：确定性硬门禁 / 挂钟软门禁**）

**档 A —— 可作硬门禁（确定性，容差 ±0 或按判据）**

| # | 指标 | 基线值（本次实测） | 建议容差 | 依据 |
|---|---|---|---|---|
| A1 | PCG+IC 迭代数（`lap` k=20 / 50 / 100） | **24 / 55 / 98** | **±0** | 3 次独立进程逐位相同 |
| A2 | PCG+SA-AMG 迭代数（`lap` k=20 / 50 / 100） | **21 / 34 / 61** | **±0** | 同上 |
| A3 | BiCGSTAB+ILU0 迭代数（`cd` k=20 / 50） | **15 / 27** | **±0** | 同上 |
| A4 | 直解因子非零元数（`lap` k=10 / 20） | **34,570 / 975,669** | **±0** | 同上；这是填充量的直接指纹 |
| A5 | 直解因子字节（`lap` k=10 / 20） | **430,848 / 11,836,036** | **±0** | 同上 |
| A6 | 迭代相对残差（`--tol=1e-8`） | 见 §3.3 | **≤ 1.0e-8** | 与请求容差一致 |
| A7 | **直解解 vs 迭代解偏差**（`--mode=compare --tol=1e-12`） | `lap` k=12/15/20：**1.63e-13 / 1.51e-13 / 9.35e-14**；`cd` k=8/10：**5.71e-13 / 9.31e-14** | **≤ 1e-10** | **路线图 §1.5 ③ 判据**；建议把它做成**独立门禁**（它同时守住迭代与直解两条路径的正确性） |
| A8 | Arena 已用峰值（`lap` k=20/50/100） | **465,860 / 3,940,072 / 31,760,072 B** | **±0** | 确定性分配 |

⚠ **A1–A8 的适用前提**：算例与算法族不变。**任何算法换法都必须同时更新基线**
（这正是 `docs/BENCH/README.md` 要求的「基线变更与产生该变更的代码改动必须同一个 PR」，
且要写明「为什么回退是预期的」而**不是**「阈值放宽」）。

**档 B —— 只能作软门禁（挂钟；容差按实测离散度取）**

| # | 指标 | 基线值（min 口径） | 建议**告警**阈值 | 建议**硬门禁**阈值 | 依据 |
|---|---|---|---|---|---|
| B1 | 建模耗时（`lap` k=20 / 50 / 100） | 1.378 / 16.698 / 218.447 ms | ×1.5 | **×3.0** | 实测离散度 1.12–1.61 |
| B2 | 迭代求解耗时（`lap` k=20 / 50，IC） | 9.411 / 505.398 ms | ×1.5 | **×3.0** | 实测离散度 1.45–1.67 |
| B3 | 迭代求解耗时（`lap` k=20，SA-AMG） | 36.600 ms | ×1.5 | **×3.0** | 实测离散度 1.66 |
| B4 | 迭代求解耗时（`cd` k=20，ILU0） | 9.052 ms | ×1.5 | **×3.0** | 实测离散度 1.35 |
| B5 | 直解耗时 | 270.628 ms（k=10） | ×1.5 | **不设硬门禁** | 单次已 89–98 s（k=20），CI 上不可接受 |
| B6 | 预条件器构建耗时 | 1.079–4,439.145 ms | ×1.5 | **×3.0** | 实测离散度 1.14–1.92 |

⇒ **档 B 的硬门禁统一取 ×3.0**，因为实测最坏离散度是 **2.55×**（`cd` k=50 ILU0）⇒ ×3.0 覆盖它且留余量。

### 5.2 门禁跑在什么构型、跑哪些套件、单次耗时多少

**构型**：`release` 预设（**唯一有效构型**）· `-j 8` 构建 · `XF_SANITIZE` 为空 · LTO 开启。
⇒ **禁止**在 dev/debug 构型上跑性能门禁（`CMakeLists.txt` 文件头纪律 ③）。

**档 ①「每次 CI」最小集**（单次合计 **≈ 2.15 s**，按 min 口径）：

| 套件 | 单次耗时 | 门禁类型 |
|---|---|---|
| `model lap k=20` | 1.4 ms | B1 |
| `model lap k=50` | 16.7 ms | B1 |
| `model cd k=20` | 1.9 ms | B1 |
| `iter lap k=20 ic`（含预条件构建） | 10.5 ms | A1 + B2 |
| `iter lap k=50 ic`（含预条件构建） | 522.7 ms | A1 + B2 |
| `iter lap k=20 sa_amg`（含构建） | 60.4 ms | A2 + B3 |
| `iter cd k=20 ilu0`（含构建） | 11.1 ms | A3 + B4 |
| `direct lap k=10`（含建模） | 270.8 ms | A4 + A5 + B5 |
| `compare lap k=12 ic tol=1e-12`（直解参照） | 1,256.1 ms | **A7** |
| **合计** | **2.15 s** | — |

**档 ②「发布 / 夜间」追加集**（单次合计 **≈ 242.7 s ≈ 4.0 分钟**）：

| 套件 | 单次耗时 | 门禁类型 |
|---|---|---|
| `model lap k=100` | 218.4 ms | B1 + A8 |
| `iter lap k=100 ic`（含构建） | 11,023.7 ms | A1 + B2 |
| `iter lap k=100 sa_amg`（含构建） | 51,772.7 ms | A2 + B3 |
| `direct lap k=20`（含建模） | 89,322.1 ms | A4 + A5 + B5 |
| `compare lap k=20 ic tol=1e-12`（直解参照） | 90,344.0 ms | **A7** |
| **合计** | **242.7 s** | — |

⇒ **建议**：档 ① 进每次 CI（**2.15 s**，成本可忽略）；档 ② 进发布前 / 夜间任务（**4.0 分钟**）。
⇒ ⇒ **注意**：档 ② 里 `direct lap k=20` 与 `compare lap k=20` 合计已占 **179.7 s（74%）**
⇒ ⇒ 若档 ② 太贵，**优先砍 `direct lap k=20`**（保留 `compare lap k=20`，
因为后者同时提供 A7 的判据读数，而 A7 比 A4/A5 更有价值）。

### 5.3 建议的门禁产出物格式（**接回 G6 现有约定**）

`docs/BENCH/README.md` 规定 G6 的比对基准是 `docs/BENCH/current-bench.txt`，
格式为 `suite=<名> best_ms=<> median_ms=<> samples=<> peak_bytes=<>`。

⇒ **建议**：本基线的读数按**每个套件一行**写入同一文件，**扩展字段**（不破坏既有解析）：

```
suite=linalg/lap3d/ic/k20 best_ms=9.411 median_ms=10.662 samples=3 peak_bytes=1028096 iters=24 resid_rel=5.188554e-09
suite=linalg/lap3d/sa_amg/k20 best_ms=36.600 median_ms=51.560 samples=3 peak_bytes=1873280 iters=21 resid_rel=5.929861e-09
suite=linalg/cd3d/ilu0/k20 best_ms=9.052 median_ms=9.991 samples=3 peak_bytes=1013568 iters=15 resid_rel=5.801250e-09
suite=linalg/direct/lap3d/k10 best_ms=270.628 median_ms=319.611 samples=3 peak_bytes=430848 factor_nums=34570
```

⇒ ⚠ **`peak_bytes` 这一列需要裁定**：现有格式的 `peak_bytes` 若沿用 `XfMem_Stats` 口径，
就会把「累计分配量」写进基线（§3.6 已证明它不是峰值内存）⇒
**建议该列改填进程 RSS 高水位**（或 Arena 已用峰值），并在 `docs/BENCH/README.md` 里写明口径。

### 5.4 落地前必须先补的缺口（**否则门禁跑不起来**）

| # | 缺口 | 现状（实读） | 建议动作 | 归属建议 |
|---|---|---|---|---|
| L1 | **基准用例不存在** | `tools/bench/BenchMain.cpp` 只注册占位套件 `core/topo-probe`，文件头明写它不产生任何可进基线的数字 | 把 §2.3.1 的驱动源码**入库**（如 `tools/bench/cases/LinalgSparseCases.cpp`），按套件注册进 `BenchMain.cpp` | 组员可做 |
| L2 | **基线生成器不存在** | `tools/benchgate.py` **不存在**（`docs/BENCH/README.md` 指向它） | 新建：调用 release 构型的用例、读本文件的格式、写 `docs/BENCH/current-bench.txt`、按 §5.1 的容差判红 | 组员可做 |
| L3 | **基线文件只有占位行** | `docs/BENCH/current-bench.txt` 只有 `suite=core/topo-probe ... 0.0000` | 由 L2 的工具在 release 构型下重新生成 | 随 L2 |
| L4 | **内存计量口径与冻结头不符** | `XfMem_Stats` 的 live/peak 实为累计量（§3.6 有实测） | 二选一：**修实现**（在 `XfMem_Free` 里减计数，冻结头无需改）或**改基线字段口径**（用 RSS）并写进 `docs/BENCH/README.md` | **须负责人裁定**（涉及冻结头措辞 vs 实现） |
| L5 | **`XfPrecond_Create` 出参语义未写明** | 第 4 个出参 `XfPrecond*` 实为「8 字节句柄槽地址」，传 `nullptr` 返 `XF_BAD_PARAM`（§1.4 F3） | 在 `include/XF/Linalg/Precond.h` 的 `@param[out] pre` 补一句说明（纯注释、ABI 中性） | **须负责人裁定**（公共面目录本组无权改） |

### 5.5 本节明确**不建议**做的事

- ❌ **不建议**用 dev/debug 构型的耗时做任何门禁（`CMakeLists.txt` 纪律 ③）。
- ❌ **不建议**对 1M DOF 的 SA-AMG 迭代耗时设硬门禁（单次 47–65 s，且离散度 1.37）。
- ❌ **不建议**对直解耗时设硬门禁（n=8,000 单次 89–98 s）。
- ❌ **不建议**把 §3.4 的外推值（n=1e6 约 964 天）当作实测结论引用 —— 它是**外推**，本文件已逐处标注。
- ❌ **不建议**把本文件的任何数字直接当「XF 整机性能」结论 —— 它只覆盖 L2 稀疏算子路径（§4.5②）。

---

## 附：本次测量的执行足迹（**供追溯**）

| 项 | 值 |
|---|---|
| 源码基点 | `git rev-parse HEAD` = `0ca5fa9e10c792b4649db6fbff7142bdbf75077b`（2026-10-22 21:29:57）**＋工作树未提交改动**，快照时刻 **2026-10-23 09:08:09** ⇒ 详见 §4.6（**这是本基线最重要的边界**） |
| 构建目录 | `/tmp/xf-perf-build`（`cmake --preset release -B …`，独立于 `build/dev` / `build/release`） |
| 构建窗口 | 配置 09:07:47 → 全部 TU 编译 09:08:07–09:08:09 → 链接 09:08:09 → `BUILD_RC=0` 09:08:32 |
| 构建规模 | 183 个目标，`-j 8`，`BUILD_RC=0`；13 个静态库全部产出 |
| 驱动与脚本 | `/tmp/xf-perf/{driver.cpp,memprobe.cpp,run_matrix.sh,run_repeat.sh,run_direct_extra.sh,run_compare.sh,aggregate.py}` |
| 原始读数 | `/tmp/xf-perf/{matrix.out,repeat.out,direct_extra.out,compare.out,agg.tsv}` |
| 进程数 | 建模/迭代/直解：3 配置 × 3 次；直解加密扫描：11 次；解偏差对照：13 次；内存探针：1 次 |
| 仓库树改动 | **仅** `docs/DEFECTS/evidence/release_perf_baseline.md`（本文件，新建） |
| git 操作 | **无**（未 add / 未 commit / 未 push） |

**关联**：`CMakePresets.json`（`release` 预设）· `CMakeLists.txt`（文件头纪律 ③：release 是性能门禁的唯一有效构型）
· `include/XF/Linalg/Sparse.h` · `include/XF/Linalg/Iter.h` · `include/XF/Linalg/Precond.h`
· `include/XF/Core/Mem.h` · `src/Core/Service/Mem.cpp` · `src/Linalg/Sparse/Csr.cpp`
· `src/Linalg/Precond/Precond.cpp` · `src/Linalg/Iter/Iter.cpp` · `src/Linalg/Iter/IterKrylov.cpp`
· `tools/bench/BenchMain.cpp` · `docs/BENCH/README.md` · `docs/BENCH/current-bench.txt`
· `txt/XF/19_开发路线图与里程碑.md`（§1.5 ③、§1.4b）
