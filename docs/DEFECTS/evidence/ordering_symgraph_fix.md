# ORDER-SYMGRAPH 修复证据（`BuildSymGraph` 压缩趟「改了偏移却不搬数据」）

> **本文件是缺陷修复的落地物**，与 `docs/DEFECTS/evidence/determinism_selftest.md` §6
> 同族（那一节是**独立复核组员**对本缺陷的复现，本文件是**修复组员**的复现 + 修复证据）。
> 记录时间：2026-10-20　执行环境：**WSL Ubuntu-26.04**（`python3 3.14.4` /
> `g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0` / `cmake 4.2.3` / `ninja 1.13.2`）
> 执行人：组员（`worker`，ORDER-SYMGRAPH）　裁定：D-08 裁定 18（负责人）。
>
> ⚠ **本文档里的每个数字都是实跑出来的**。凡未实跑到的，一律写「**未实测**」，
> 不写"预期值"充数（`docs/DEFECTS/README.md` 经验 3/4/5 的同一条纪律）。
>
> ⚠ **构建目录是隔离的**：本组用 `build/ord-symgraph/`（Dev）与
> `build/ord-symgraph-asan/`（ASan），**不碰** `build/dev`（并行组员在用）。
> ⇒ 复现时请把 `build/ord-symgraph` 换成自己的目录。

---

## 0. 这份文件是什么

| 项 | 值 |
|---|---|
| 缺陷 | `BuildSymGraph` 压缩趟改了偏移、**不搬数据** ⇒ 图被重复边污染 |
| 触发条件 | 存储模式里**同时含 (i,j) 与 (j,i)**（对称矩阵按**全存储**存放） |
| 后果 | RCM/ND/NDS 出**非双射**置换 ⇒ `XF_LINALG_ORDER_REJECT`（归因分两处） |
| 契约内是否触发 | **否**（XF 对称存储**只存下三角**）⇒ 是**鲁棒性缺陷**，非当前正确性缺陷 |
| 修法 | 压缩趟**把去重后的邻接搬到前部**（重排 + 更新偏移）⇒ 根因修复 |
| 契约内行为 | **逐位不变**（实测见 §5） |
| 改动面 | `src/Linalg/Ordering/Ordering.cpp`（`BuildSymGraph`）、`tests/Unit/Linalg/TestOrdering.cpp`（**只新增**用例） |

---

## 1. 源码事实与根因

### 1.1 缺陷点（修复前的 `src/Linalg/Ordering/Ordering.cpp:614`-`:625`）

```cpp
    // 逐行升序 + 去重并压缩
    int64_t w = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t b = g->off[i];
        const int64_t e = g->off[i + 1];
        SortAsc(g->adj + b, static_cast<int32_t>(e - b));
        const int32_t u = Unique(g->adj + b, static_cast<int32_t>(e - b));
        g->off[i] = w;      // ← 偏移被改写成"压缩后"的位置
        w += u;
    }
    g->off[n] = w;
```

**逐行推理**（纯逻辑，不依赖任何实测）：

1. `g->off[i]` 被改写成**压缩后**的起点 `w`；但 `g->adj` 里的**数据从未被搬到 `w` 处**
   —— `Unique` 是**原地**去重，数据仍在原位 `b_i`。
2. 下游 `GraphRow(g, i)`（修复后 `Ordering.cpp:563`）读的是 `g->adj + g->off[i]`，长度
   `off[i+1] - off[i]` ⇒ 下游读到的是**压缩后偏移指向的那一段**，而行 i 的真数据在 `b_i`。
3. 两者重合的充要条件：`w_i == b_i` ⇔ 对所有 `j < i` 有 `u_j == deg_j`
   ⇔ **每一行都没有重复元素**。
4. 「每行零重复」在什么输入上成立？
   - **对称存储（只存下三角）**：行 i 的邻接多重集 = `{i} ∪ 下三角邻居 ∪ 上三角邻居`，
     每个邻居**恰好一次** ⇒ 零重复 ⇒ **不触发**。
   - **全存储**：行 i 的邻接多重集 = `{i} ∪ N(i) ∪ N(i)`（出边一份 + 对称补全的反向边一份）
     ⇒ 每个非对角邻居**出现两次** ⇒ **必然触发**。

### 1.2 两条拒绝路径（**状态码相同、归因不同**）

| 族 | 拒绝点 | 位置（**修复后**行号；修复前括号内） | 判据 |
|---|---|---|---|
| RCM | 双射校验 | `Ordering.cpp:1890`（修复前 `:1837`）：`v < 0 \|\| v >= nn \|\| invPerm[v] != -1` | 置换里有重复项 ⇒ 命中 |
| ND / NDS | 置换**没写满** | `Ordering.cpp:1128`（修复前 `:1075`）：`return (k == n) ? XF_OK : XF_LINALG_ORDER_REJECT;` | `k != n` ⇒ 命中 |

⇒ 两处都返回 `XF_LINALG_ORDER_REJECT`（`131077`）⇒ **只看状态码无法区分归因**。

---

## 2. 修法（根因修复，不是绕过校验）

**修复后的 `src/Linalg/Ordering/Ordering.cpp:643`-`:676`**（`BuildSymGraph` 的压缩趟）：

```cpp
    // ── 压缩趟：逐行升序 + 去重，并把**去重后的邻接搬到前部** ──────────────
    // ⚠ **必须搬**（rev10 根因修复）：本趟把偏移改写成「压缩后」的位置
    //   （`off[i] = w`），而下游 `GraphRow(g, i)` 读的是 `adj + off[i]`、长度
    //   `off[i+1] - off[i]` ⇒ **偏移与数据必须同时在压缩后的位置**。
    //   旧实现只改偏移、**不搬数据**（`Unique` 是**原地**去重，数据仍在原位
    //   `b_i`）⇒ 下游读到的是**压缩后偏移指向的那一段**，而行 i 的真数据在
    //   `b_i` 处 ⇒ 两者重合的充要条件是 `w_i == b_i` ⇔ **每行零重复**。
    //   ⇒ 对称矩阵按**全存储**存放时（存储里同时含 (i,j) 与 (j,i)）每行都有
    //   重复邻居 ⇒ 必然错位 ⇒ 图被重复边污染 ⇒ RCM/ND/NDS 出**非双射**置换
    //   ⇒ `XF_LINALG_ORDER_REJECT`（ND/NDS 的拒绝点另在 `k != n`）。
    //   ⇒ 修法是**搬数据**（重排 + 更新偏移），**不是**绕过双射校验、
    //   **不是**在族里加特判：根因修好 ⇒ 双射自然成立。
    // ⚠ **搬移方向恒为左移**（⇒ `memmove`，源/目标可能重叠）：
    //   `w = Σ_{j<i} u_j ≤ Σ_{j<i} deg_j = b_i`（`u_j ≤ deg_j` 恒成立）⇒
    //   目标区起点 `w` 不晚于源区起点 `b_i`；且 `w + u_i ≤ b_i + deg_i = e_i`
    //   ⇒ **目标区整体落在本行原区间内** ⇒ 不会覆盖**尚未处理**的行
    //   （行 i+1 的数据在 `e_i` 之后）；目标区起点 `w` 恰是前一行压缩后的终点
    //   ⇒ 也不会覆盖前一行**已搬好**的数据。
    // ⚠ **契约内的输入逐位不变**：下三角（对称存储契约）与上三角（非对称）
    //   的每行都**零重复** ⇒ `u_i == deg_i` ⇒ `w_i == b_i` ⇒ 搬移是**恒等**操作
    //   ⇒ `adj` 缓冲逐字节不变 ⇒ 全部族的结果逐位不变。
    int64_t w = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t b = g->off[i];
        const int64_t e = g->off[i + 1];
        SortAsc(g->adj + b, static_cast<int32_t>(e - b));
        const int32_t u = Unique(g->adj + b, static_cast<int32_t>(e - b));
        if (u > 0 && w != b) {
            std::memmove(g->adj + w, g->adj + b,
                         static_cast<size_t>(u) * sizeof(int32_t));
        }
        g->off[i] = w;
        w += u;
    }
    g->off[n] = w;
    g->nnz = w;
    return XF_OK;
```

**为什么 `memmove` 是安全的**（三条，逐条可核）：

1. **方向恒为左移**：`u_j ≤ deg_j` ⇒ `w = Σ_{j<i} u_j ≤ Σ_{j<i} deg_j = b_i` ⇒ 目标起点 `w ≤ b_i`。
2. **不越本行**：`w + u_i ≤ b_i + deg_i = e_i` ⇒ 目标区 `[w, w+u_i)` ⊆ 本行原区间 `[b_i, e_i)`
   ⇒ **不会覆盖尚未处理的行**（行 i+1 的数据在 `e_i` 之后）。
3. **不压前行**：目标区起点 `w` 恰是前一行压缩后的终点 ⇒ 前一行**已搬好**的数据在 `[0, w)` 内
   ⇒ 不被覆盖。

⇒ 源区 `[b_i, b_i+u_i)` 与目标区 `[w, w+u_i)` **可能重叠** ⇒ 必须 `memmove`（不是 `memcpy`）。

---

## 3. 黑盒实测（**公共 API**，修复前 vs 修复后）

**探针**：`build/ord-symgraph/probe_order.cpp`（**只落 `build/`，不进仓库**）。
手法：只经 `XfMat_*` / `XfOrder_*` 造三种存储形态的同一个 12×12 网格 5 点 Laplacian
（n = 144），对 6 个族调 `XfOrder_Create`。

**编译与运行**（WSL Ubuntu-26.04）：

```
$ cd /mnt/e/MiniMax/XF
$ cmake -S . -B build/ord-symgraph -G Ninja -DCMAKE_BUILD_TYPE=Dev \
        -DXF_BUILD_TESTS=ON -DXF_BUILD_BENCH=OFF -DXF_BUILD_SNAPSHOT=OFF \
        -DXF_WITH_GTEST=OFF -DXF_SANITIZE=
$ cmake --build build/ord-symgraph --target xf_tests_linalg_ordering \
        xf_tests_linalg_ordopts xf_tests_linalg_estfill -j 16
$ g++ -std=c++20 -O1 -fno-fast-math -ffp-contract=off -fno-omit-frame-pointer \
      -Wall -Wextra -I include -I src -I src/Linalg \
      -o build/ord-symgraph/probe_order build/ord-symgraph/probe_order.cpp \
      -Wl,--start-group build/ord-symgraph/src/libxf_linalg.a \
      build/ord-symgraph/src/libxf_math.a build/ord-symgraph/src/libxf_core.a \
      -Wl,--end-group -lpthread
$ ./build/ord-symgraph/probe_order 12
```

**修复前实测输出（stdout 原文，退出码 0）**：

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

**修复后实测输出（stdout 原文，退出码 0）**：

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
  全存储 AMD    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=0 11 132 143 1 3 
  全存储 AMDe   st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=9 108 119 141 6 20 
  全存储 COLAMD st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=101 75 88 76 112 86 
  全存储 RCM    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=143 142 131 141 130 119 
  全存储 ND     st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=12 1 0 38 27 26 
  全存储 NDS    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=12 1 0 38 27 26 
── 存储形态 2：上三角（XF_MAT_GENERAL，但**非对称**存储） ──
  上三角 AMD    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=0 11 132 143 1 3 
  上三角 AMDe   st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=9 108 119 141 6 20 
  上三角 COLAMD st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=143 141 119 130 131 142 
  上三角 RCM    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=143 142 131 141 130 119 
  上三角 ND     st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=12 1 0 38 27 26 
  上三角 NDS    st=0   XF_OK                  | perm: 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k 的处数=0 | perm[0..5]=12 1 0 38 27 26 
```

### 3.1 逐格结果表（**修复前 vs 修复后**）

✅ = `XF_OK` **且**置换是 `[0,n)` 的**排列**（独立 oracle 判据，见 §4.1）；
❌ = `XF_LINALG_ORDER_REJECT`（`131077`）。

| 存储形态 | 存储 nnz | AMD | AMDe | COLAMD | **RCM** | **ND** | **NDS** |
|---|---|---|---|---|---|---|---|
| 0 下三角（`XF_MAT_SYMMETRIC`，契约形态） | 408 | ✅ → ✅ | ✅ → ✅ | ✅ → ✅ | ✅ → ✅ | ✅ → ✅ | ✅ → ✅ |
| 1 **全存储**（`XF_MAT_GENERAL`） | 672 | ✅ → ✅ | ✅ → ✅ | ✅ → ✅ | ❌ → **✅** | ❌ → **✅** | ❌ → **✅** |
| 2 上三角（`XF_MAT_GENERAL`，非对称） | 408 | ✅ → ✅ | ✅ → ✅ | ✅ → ✅ | ✅ → ✅ | ✅ → ✅ | ✅ → ✅ |

**逐格统计**：修复前 **15/18** 合法；修复后 **18/18** 合法。
**变更的 3 格**（全存储 × RCM/ND/NDS）由 `XF_LINALG_ORDER_REJECT` 转为 `XF_OK` 且置换是合法排列。
**AMD / AMDe / COLAMD 在全存储下未回归**（修复前后都是 ✅；但**置换内容变了** —— 见 §3.2）。

### 3.2 置换**内容**的变化（全存储形态）

修复前全存储下的 AMD/AMDe/COLAMD 虽然「合法双射」，但**置换是错的**（图被污染）：

| 族 | 全存储 · 修复前 `perm[0..5]` | 全存储 · 修复后 `perm[0..5]` | 下三角（正确参照） |
|---|---|---|---|
| AMD | `0 1 2 3 11 18` | `0 11 132 143 1 3` | `0 11 132 143 1 3` |
| AMDe | `9 108 119 141 0 3` | `9 108 119 141 6 20` | `9 108 119 141 6 20` |
| COLAMD | `86 143 132 66 55 11` | `101 75 88 76 112 86` | `101 75 88 76 112 86` |

⇒ 修复后全存储的置换与下三角**逐元素相同** ⇒ 图不再被污染。
⚠ **COLAMD 的上三角形态仍是另一组值**（`143 141 119 130 131 142`）：这是**按构造**的，
不是缺陷 —— CAM 的消元树取自**矩阵自身模式**（`OrderCam` 调 `XfCsr_SymbolicAnalyze(rowPtr,
colIdx, …)`，吃的是矩阵的 `rowPtr/colIdx`），故它随存储形态变化（详见 §4.3）。

### 3.3 跨形态恒等判据（**独立 oracle**，见 §4.2）

**修复前**（实测）：

```
── 跨形态恒等（依赖图的族；CAM/COLAMD 的消元树取自矩阵模式，按构造随形态变化 ⇒ 不参与）──
  AMD    下三角≡全存储: 否  下三角≡上三角: 是  全存储≡上三角: 否
  AMDe   下三角≡全存储: 否  下三角≡上三角: 是  全存储≡上三角: 否
  RCM    下三角≡全存储: 否  下三角≡上三角: 是  全存储≡上三角: 否
  ND     下三角≡全存储: 否  下三角≡上三角: 是  全存储≡上三角: 否
  NDS    下三角≡全存储: 否  下三角≡上三角: 是  全存储≡上三角: 否
  恒等判据通过 0 / 5
```

**修复后**（实测）：

```
── 跨形态恒等（依赖图的族；CAM/COLAMD 的消元树取自矩阵模式，按构造随形态变化 ⇒ 不参与）──
  AMD    下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
  AMDe   下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
  RCM    下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
  ND     下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
  NDS    下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
  恒等判据通过 5 / 5
```

---

## 4. 独立 oracle 复现（**双证**：黑盒 + 算法级模型）

### 4.1 oracle 一：置换是否为 `[0,n)` 的**排列**（黑盒侧）

判据**不复用被测实现的任何数据结构**：探针与单测各自备一份 `seen` 表，逐项判
**越界 / 重复 / 缺失**，再独立核对 `invPerm[perm[k]] == k`。

**实测**：修复前全存储的 RCM/ND/NDS 根本没产出置换（被拒）⇒ 无从判；
修复后 **18/18** 格的 `越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0`（§3 的 stdout 原文）。

### 4.2 oracle 二：跨形态恒等（**由契约推出**，与实现无关）

`BuildSymGraph` 的自述契约是「由矩阵模式构造**对称去重邻接**」⇒ 行 i 的邻接 =
`{c ∈ 存储行 i} ∪ {j : (j,i) ∈ 存储}` ⇒ **与「存哪一半」无关** ⇒ 三种存储形态的
对称图**相同** ⇒ 只依赖图的族（RCM/ND/NDS/AMD/AMDe）必须给出**同一个置换**。

**独立验证这个前提**（算法层模型，`build/ord-symgraph/model_graph.py`，**只落 `build/`**）：
把契约写成**两个互相独立的实现**（A = oracle 期望图；B = 修复前布局；C = 修复后布局），
**不读** `src/` 的实现代码。

**实测输出（stdout 原文，退出码 0）**：

```
独立 oracle 模型：BuildSymGraph 压缩趟「搬数据 / 不搬数据」的后果
（k×k 网格 5 点 Laplacian；三种存储形态）

── 存储形态：下三角（XF_MAT_SYMMETRIC） （12×12，n=144，存储 nnz=408）
   修复前（压缩趟不搬数据）：
      有重复邻居的行数 = 0 / 144（前 5 个：[]）
      压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = None
      「下游读到的邻接」≠「oracle 期望邻接」的行数 = 0 / 144（前 5 个：[]）
      行 0：oracle 期望 [0, 1, 12] == 实际读到 [0, 1, 12]
   修复后（搬到前部）：
      有重复邻居的行数 = 0 / 144（前 5 个：[]）
      压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = None
      「下游读到的邻接」≠「oracle 期望邻接」的行数 = 0 / 144（前 5 个：[]）
      行 0：oracle 期望 [0, 1, 12] == 实际读到 [0, 1, 12]

── 存储形态：全存储（XF_MAT_GENERAL） （12×12，n=144，存储 nnz=672）
   修复前（压缩趟不搬数据）：
      有重复邻居的行数 = 144 / 144（前 5 个：[0, 1, 2, 3, 4]）
      压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = 1
      「下游读到的邻接」≠「oracle 期望邻接」的行数 = 143 / 144（前 5 个：[1, 2, 3, 4, 5]）
      例（行 1）：oracle 期望 [0, 1, 2, 13]
                 实际读到 [1, 12, 0, 1]（off[1]=3，而数据实际在 b_i=5）
   修复后（搬到前部）：
      有重复邻居的行数 = 144 / 144（前 5 个：[0, 1, 2, 3, 4]）
      压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = 1
      「下游读到的邻接」≠「oracle 期望邻接」的行数 = 0 / 144（前 5 个：[]）
      行 0：oracle 期望 [0, 1, 12] == 实际读到 [0, 1, 12]

── 存储形态：上三角（XF_MAT_GENERAL，非对称存储） （12×12，n=144，存储 nnz=408）
   修复前（压缩趟不搬数据）：
      有重复邻居的行数 = 0 / 144（前 5 个：[]）
      压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = None
      「下游读到的邻接」≠「oracle 期望邻接」的行数 = 0 / 144（前 5 个：[]）
      行 0：oracle 期望 [0, 1, 12] == 实际读到 [0, 1, 12]
   修复后（搬到前部）：
      有重复邻居的行数 = 0 / 144（前 5 个：[]）
      压缩后 off[i] 与数据实际位置 b_i 首次背离的行 = None
      「下游读到的邻接」≠「oracle 期望邻接」的行数 = 0 / 144（前 5 个：[]）
      行 0：oracle 期望 [0, 1, 12] == 实际读到 [0, 1, 12]

── oracle 期望图的跨形态比对（前提：三种形态的期望图相同）──
   下三角 ≡ 全存储：不同的行数 = 0 / 144
   下三角 ≡ 上三角：不同的行数 = 0 / 144
   全存储 ≡ 上三角：不同的行数 = 0 / 144
```

**逐条数字**：

| 量 | 下三角 | **全存储** | 上三角 |
|---|---|---|---|
| 有重复邻居的行数（修复前 / 修复后） | 0 / 0 | **144 / 144** | 0 / 0 |
| `off[i]` 与数据实际位置 `b_i` 首次背离的行 | 无 | **行 1** | 无 |
| 「下游读到的邻接」≠ oracle 期望邻接的行数（修复前） | 0 / 144 | **143 / 144** | 0 / 144 |
| 同上（修复后） | 0 / 144 | **0 / 144** | 0 / 144 |
| 行 1 的对照（修复前） | — | oracle `[0, 1, 2, 13]` vs 实际读到 `[1, 12, 0, 1]` | — |

⇒ 与 `docs/DEFECTS/evidence/determinism_selftest.md` §6.3 的独立复核数字**逐项吻合**
（144/144、首次背离行 1、143/144、行 1 的 `[0,1,2,13]` vs `[1,12,0,1]`）⇒ **两份证据互不依赖且一致**。

⚠ **模型与实现的一致性说明**：模型（Python，按契约写）给出「修复后 0/144 失配」，
黑盒（真实现）给出「修复后 18/18 合法双射」⇒ 两者对**同一件事**的结论一致。

### 4.3 边界：**COLAMD 不参与跨形态恒等**（**按构造**，不是缺陷）

`OrderCam`（修复后 `Ordering.cpp:1561`）在 AMD 序上建**消元树**，而消元树由
`XfCsr_SymbolicAnalyze(rowPtr, colIdx, n, amd, symmetric, etree, …)` 产生 ⇒ 它吃的是
**矩阵自身的 `rowPtr/colIdx`**（不是对称图）⇒ **按构造随存储形态变化**。
⇒ 本组**不**把 COLAMD 纳入跨形态恒等判据（纳入就是固化一个错误的期望）。
⇒ 只对 COLAMD 断言「双射 + `XF_OK`」（验收判据②要求的那一条）。

---

## 5. 回归：**既有黄金基线逐字节不变**

### 5.1 实现改动前后，既有 3 个排序单测的 stdout **逐字节相同**

```
$ bash build/ord-symgraph/capture_base.sh before   # 修复前
$ bash build/ord-symgraph/capture_base.sh after    # 修复后
$ bash build/ord-symgraph/diff_base.sh
ordering: 逐字节相同
ordopts: 逐字节相同
estfill: 逐字节相同
--- md5 对照 ---
d6fcab0b9909c524c52e492c3cb2be8c  before_estfill.txt
7cf3dacf077d5f1fe1595ad769ab8ed9  before_ordering.txt
477b83ebfa14c748176d305990d8df9f  before_ordopts.txt
d6fcab0b9909c524c52e492c3cb2be8c  after_estfill.txt
7cf3dacf077d5f1fe1595ad769ab8ed9  after_ordering.txt
477b83ebfa14c748176d305990d8df9f  after_ordopts.txt
```

（三个 stderr 均为 **0 字节**。）

### 5.2 G8 确定性门禁的 stdout **逐字节不变**（19 个既有用例）

```
$ python3 tools/determinism.py --root . > build/ord-symgraph/det_after.out 2> build/ord-symgraph/det_after.err
$ echo $?          # → 0
$ wc -c build/ord-symgraph/det_after.err
0 build/ord-symgraph/det_after.err
$ md5sum build/ord-symgraph/det_after.out
182232b4f1ee13b0653756f43cb5fc9d  build/ord-symgraph/det_after.out
```

⇒ md5 与 `docs/DEFECTS/evidence/determinism_selftest.md` §2 / §4 记录的基线
`182232b4f1ee13b0653756f43cb5fc9d` **完全相同** ⇒ 19 个既有用例的
**参考缓冲逐字节未变**（含 7 个排序族的下三角用例）。

### 5.3 「为什么契约内必然不变」——可证的机制（不是运气）

契约内（对称矩阵**只存下三角**）每行**零重复** ⇒ `u_i == deg_i` ⇒ 压缩趟里 `w_i == b_i`
⇒ **搬移是恒等操作**（`memmove` 目标区与源区重合）⇒ `adj` 缓冲**逐字节不变**
⇒ 全部族的结果**逐位不变**。
⚠ 上三角（非对称存储）同理零重复 ⇒ 同样不变（实测见 §3.1 的 ✅ → ✅ 与 §5.1 的 md5）。
⚠ 唯一会变的是**存储里同时含 (i,j) 与 (j,i)** 的输入（即**全存储**）⇒
**XF 契约内的用户不受影响**（验收判据⑤）。

---

## 6. 新增用例（`tests/Unit/Linalg/TestOrdering.cpp`）

**只新增**（既有 4 个用例的断言与输出**一字未改**）：
用例 5 `CaseStorageFormsAllFamilies`、用例 6 `CaseGraphEquivalentAcrossForms`。
新增的辅助件：`StorageForm` 枚举、`MakeGridForm`、`BuildMatForm`、`Bijection` /
`CheckBijection`（**独立 oracle**）、`PermOf`。

### 6.1 判据

| 用例 | 判据 |
|---|---|
| 5 | 三形态 × 六族**全部** `XF_OK`；置换是 `[0,n)` 的**排列**（独立 oracle：自备 `seen` 表判越界/重复/缺失 + 核 `invPerm[perm[k]] == k`） |
| 6 | **跨形态恒等**：只依赖图的族（RCM/ND/NDS/AMD/AMDe）在三种形态下给出**同一个置换** |

### 6.2 实测输出（stdout 原文，退出码 0）

```
== L2 排序 · ORDER-SYMGRAPH 存储形态 × 排序族对账 ==
  下三角 AMD    st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  下三角 AMDe   st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  下三角 COLAMD st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  下三角 RCM    st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  下三角 ND     st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  下三角 NDS    st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  全存储 AMD    st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  全存储 AMDe   st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  全存储 COLAMD st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  全存储 RCM    st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  全存储 ND     st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  全存储 NDS    st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  上三角 AMD    st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  上三角 AMDe   st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  上三角 COLAMD st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  上三角 RCM    st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  上三角 ND     st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  上三角 NDS    st=0 XF_OK | 越界=0 重复=0 缺失=0 invPerm[perm[k]]!=k=0
  AMD    下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
  AMDe   下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
  RCM    下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
  ND     下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
  NDS    下三角≡全存储: 是  下三角≡上三角: 是  全存储≡上三角: 是
```

### 6.3 断言数与「既有输出逐字节不变」

```
$ # 既有 4 个用例的输出行（新增 banner 之前）与新增前逐字节比对
$ bash build/ord-symgraph/check_existing_lines.sh
既有 4 个用例的输出行：逐字节相同（1334 字节）
--- 末尾 Report 行对照 ---
旧: [LinalgOrdering] asserts=583 failed=0
新: [LinalgOrdering] asserts=699 failed=0
```

⇒ 断言数 **583 → 699**（**+116**，全为新增断言，全绿）；**既有 1334 字节输出逐字节未变**；
唯一的差异是末尾 `asserts=` 计数（新增断言必然带来的计数变化）。

### 6.4 **判据不是恒真**：用修复前的实现跑同一份新测试 ⇒ 真的红

```
$ bash build/ord-symgraph/red_check.sh      # 用 git show HEAD:... 的 Ordering.cpp 链接新测试
--- HEAD 版压缩趟（修复前）---
    // 逐行升序 + 去重并压缩
    int64_t w = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t b = g->off[i];
        const int64_t e = g->off[i + 1];
        SortAsc(g->adj + b, static_cast<int32_t>(e - b));
        const int32_t u = Unique(g->adj + b, static_cast<int32_t>(e - b));
        g->off[i] = w;
        w += u;
    }
    g->off[n] = w;
    g->nnz = w;
    return XF_OK;
}
--- 运行（修复前实现 + 新测试）---
exit=16
  全存储 RCM    st=131077（≠XF_OK）
  FAIL tests/Unit/Linalg/TestOrdering.cpp:644  static_cast<int32_t>(st) == static_cast<int32_t>((static_cast<XfStatus>(0)))
  全存储 ND     st=131077（≠XF_OK）
  FAIL tests/Unit/Linalg/TestOrdering.cpp:644  static_cast<int32_t>(st) == static_cast<int32_t>((static_cast<XfStatus>(0)))
  全存储 NDS    st=131077（≠XF_OK）
  ...
  FAIL tests/Unit/Linalg/TestOrdering.cpp:718  eq01
  FAIL tests/Unit/Linalg/TestOrdering.cpp:720  eq12
  AMD    下三角≡全存储: 否  下三角≡上三角: 是  全存储≡上三角: 否
  ...
[LinalgOrdering] asserts=690 failed=16
--- 失败行数 ---
16
```

⇒ **16 处失败、退出码 16**（修复前）⇒ **699/0 通过**（修复后）⇒ 新判据**能抓住**该缺陷。

---

## 7. 门禁（**逐条实跑**）

```
$ bash build/ord-symgraph/run_gates.sh
===== G3 lint =====
lint: 扫描 162 文件，发现 0 处
lint exit=0

===== G? depscan =====
depscan: 扫描 123 文件，发现 0 处
depscan exit=0

===== G? abi --check =====
abi: 快照一致（版本 0.1.0，2495 条）
abi exit=0
```

⚠ 扫描文件数（162 / 123）比本组开工时（160 / 122）多，是因为**本证据文档本身**
与并行组员的新文件被计入；**判红数恒为 0**。

| 门禁 | 结果 |
|---|---|
| `python3 tools/lint.py --root .` | **0 处**（扫描 162 文件），退出码 **0** |
| `python3 tools/depscan.py --root .` | **0 处**（扫描 123 文件），退出码 **0** |
| `python3 tools/abi.py --check --root .` | **快照一致**（2495 条），退出码 **0** |
| `python3 tools/determinism.py --root .` | **判绿**，退出码 **0**，stderr **0 字节**，stdout md5 **与基线相同**（§5.2） |
| `ctest`（全树，隔离构建目录 `build/ord-symgraph`） | **27/28 通过**；唯一红的 `gate_plancheck` 的 2 处判红**不在本组文件**（见下方注） |
| **ASan**（`build/ord-symgraph-asan`，`XF_SANITIZE=address`） | 三个排序单测 **退出码 0、stderr 0 字节、无泄漏无越界**（`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:abort_on_error=1`） |

⚠ **公开头一字未动** ⇒ ABI 快照一致是**必然**的（本组未改任何 `include/XF/**`）。

⚠ **关于 `gate_plancheck` 的 1 处红（**不是本组引入的**）**：全树 ctest 里唯一的失败是
`gate_plancheck`，实测输出（原文）：

```
P004 /mnt/e/MiniMax/XF/src/Linalg/Iter/Iter.cpp:2: 盒式头缺字段：线程
P004 /mnt/e/MiniMax/XF/src/Linalg/LinalgInternal.h:2: 盒式头缺字段：线程
plancheck: 扫描 150 文件，发现 2 处
```

⇒ 这 2 处指向**并行组员在飞**的文件（ITER 族：新增 `src/Linalg/Iter/Iter.cpp`、
改 `src/Linalg/LinalgInternal.h`），**均不在本组路权内**（本组只写
`Ordering.cpp` / `TestOrdering.cpp` / 本证据文档）。
⇒ **本组三个文件不在判红清单里**。
⇒ 交接时请以**本组的三个门禁（lint / depscan / abi）全绿** + 排序三个单测全绿为准；
`gate_plancheck` 由对应组员（或负责人集成时）收口。

---

## 8. G8 覆盖缺口：**可用的测试数据**（供负责人加用例）

### 8.1 为什么之前加不了

`docs/DEFECTS/evidence/determinism_selftest.md` §5-6 登记的缺口：
「全存储 + RCM/ND/NDS」在 G8 里**恒失败**（`XfOrder_Create` 返 `XF_LINALG_ORDER_REJECT`
⇒ **取不到置换** ⇒ 无参考缓冲可比）⇒ 加了就是恒红 ⇒ 门禁被整体忽略。
**修复后这三个组合全部 `XF_OK` 且置换可取** ⇒ 缺口**已具备补上的条件**。

### 8.2 数据格式与来源

探针的 `dump` 模式按 G8 的 `DET <case> <mode> <tag> <nbytes> <hex>` 形态吐出参考缓冲
（排序族 = `perm ‖ invPerm`，各 n×4 B ⇒ n=144 时 **1152 B**，与既有排序用例同口径）：

```
$ ./build/ord-symgraph/probe_order 12 dump
```

**三个新增用例的参考缓冲（修复后，1152 B = 2304 个十六进制字符）**：

```
DET order_rcm_full ref ref 1152 8f0000008e000000830000008d00000082000000770000008c00000081000000760000006b0000008b00000080000000750000006a0000005f0000008a0000007f00000074000000690000005e00000053000000
   ...（中略）...
   050000004e00000043000000380000002e000000250000001d00000016000000100000000b00000007000000040000000200000042000000370000002d000000240000001c000000150000000f0000000a00000006000000030000000100000000000000

DET order_nd_full ref ref 1152 0c0000000100000000000000260000001b0000001a000000190000000e000000240000002800000031000000330000003e0000002500000027000000320000005400000049000000480000003c0000000d0000001
   ...（中略）...
   560000006e0000006c000000770000007300000071000000800000005c000000620000005a000000630000005e000000670000006f00000078000000750000007400000072000000700000007900000061000000640000005d0000005f00000060000000

DET order_nds_full ref ref 1152 0c0000000100000000000000260000001b0000001a000000190000000e000000240000002800000031000000330000003e0000002500000027000000320000005400000049000000480000003c0000000d000000
   ...（中略）...
   560000006e0000006c000000770000007300000071000000800000005c000000620000005a000000630000005e000000670000006f00000078000000750000007400000072000000700000007900000061000000640000005d0000005f00000060000000
```

（完整十六进制在 `build/ord-symgraph/dump_after.txt`；**未入库**。）

### 8.3 全部 18 格的参考缓冲指纹（**逐字节**可比）

```
===== 修复前 =====
order_amd_lower         1152 bytes  hex-md5=e1798d1f74f25cf48177e5ed0bb67540
order_amde_lower        1152 bytes  hex-md5=e207dc35f2d8b87c4a9638449169f2d2
order_colamd_lower      1152 bytes  hex-md5=4e40edd61b8cae1e500c9458bfb2f40e
order_rcm_lower         1152 bytes  hex-md5=88350ddb339a8081ef0ff238a32a1a25
order_nd_lower          1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
order_nds_lower         1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
order_amd_full          1152 bytes  hex-md5=52e1958b13d1d33f61ed14a74aa29cf1
order_amde_full         1152 bytes  hex-md5=4d20ea76a6d7fc3da6226ac307b8f112
order_colamd_full       1152 bytes  hex-md5=258aae341396f650d574c514aaea5a1d
order_rcm_full          SKIP st=131077（无参考缓冲）
order_nd_full           SKIP st=131077（无参考缓冲）
order_nds_full          SKIP st=131077（无参考缓冲）
order_amd_upper         1152 bytes  hex-md5=e1798d1f74f25cf48177e5ed0bb67540
order_amde_upper        1152 bytes  hex-md5=e207dc35f2d8b87c4a9638449169f2d2
order_colamd_upper      1152 bytes  hex-md5=813fa9a963eff17615be977f111b7875
order_rcm_upper         1152 bytes  hex-md5=88350ddb339a8081ef0ff238a32a1a25
order_nd_upper          1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
order_nds_upper         1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
===== 修复后 =====
order_amd_lower         1152 bytes  hex-md5=e1798d1f74f25cf48177e5ed0bb67540
order_amde_lower        1152 bytes  hex-md5=e207dc35f2d8b87c4a9638449169f2d2
order_colamd_lower      1152 bytes  hex-md5=4e40edd61b8cae1e500c9458bfb2f40e
order_rcm_lower         1152 bytes  hex-md5=88350ddb339a8081ef0ff238a32a1a25
order_nd_lower          1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
order_nds_lower         1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
order_amd_full          1152 bytes  hex-md5=e1798d1f74f25cf48177e5ed0bb67540
order_amde_full         1152 bytes  hex-md5=e207dc35f2d8b87c4a9638449169f2d2
order_colamd_full       1152 bytes  hex-md5=4e40edd61b8cae1e500c9458bfb2f40e
order_rcm_full          1152 bytes  hex-md5=88350ddb339a8081ef0ff238a32a1a25
order_nd_full           1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
order_nds_full          1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
order_amd_upper         1152 bytes  hex-md5=e1798d1f74f25cf48177e5ed0bb67540
order_amde_upper        1152 bytes  hex-md5=e207dc35f2d8b87c4a9638449169f2d2
order_colamd_upper      1152 bytes  hex-md5=813fa9a963eff17615be977f111b7875
order_rcm_upper         1152 bytes  hex-md5=88350ddb339a8081ef0ff238a32a1a25
order_nd_upper          1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
order_nds_upper         1152 bytes  hex-md5=0087fbe59de8813e5869817e9945078b
```

### 8.4 结论（**交负责人裁定工具侧**）

1. **三个新增用例（`order_rcm_full` / `order_nd_full` / `order_nds_full`）现在有参考缓冲了**
   ⇒ G8 的「全存储 + RCM/ND/NDS」覆盖缺口**已具备补上的条件**。
2. **全存储的缓冲与下三角的缓冲逐字节相同**（`order_*_full` 的 hex-md5 == `order_*_lower` 的）
   ⇒ 这一点本身可作 G8 的一条**可证关系**（不是记下来的魔法数）：
   「同一矩阵的两种等价存储 ⇒ 同一对称图 ⇒ 同一置换」。
3. ⚠ **工具的判据与自证由负责人加**（本组只提供数据与结论）：
   若负责人把 `order_*_full` 加进 G8，**它们与既有的 `order_*_lower` 应当逐位相同**
   ⇒ 可作为「跨进程/跨线程不变性」之外的**额外一致性**检查点。
4. ⚠ **注意 `order_colamd_upper` 与 `order_colamd_lower` 不同**（按构造，§4.3）
   ⇒ **不要**把「全形态同族必相同」写成 G8 的通用判据。

---

## 9. 已知边界（**宁可承认，不假装覆盖**）

1. **只覆盖了「5 点 Laplacian 的三种存储形态」这一族输入**（12×12 网格，n=144）。
   未覆盖：3D 网格、非常规模式、重复列的 CSR、含孤立点的模式。
   ⇒ 结论的准确含义是「**这 18 格在本机实测通过**」，不是「所有输入都正确」。
2. **COLAMD 在全存储下的置换**经修复后与下三角相同（§3.2），但**上三角仍是另一组值** ——
   这是 CAM 的构造（消元树取自矩阵模式），**不是**本缺陷的残留。
3. **本组未改任何公共头** ⇒ `include/XF/Linalg/Ordering.h` 的失败矩阵**没有**新增条目
   （全存储 + RCM/ND/NDS 从「被拒」变成「成功」，属**行为修复**而非**新增失败码**）。
   ⚠ 若负责人认为该形态应当被**显式支持**（而不是「恰好能算对」），需要**冻结头**层面的
   表述 ⇒ 那是**另一个裁定**，本组不自行扩权。
4. **`docs/DEFECTS/README.md` 的「当前条目」表**与 **`docs/BACKLOG/queue.json` 的
   `ORDER-SYMGRAPH` 项状态**（`in-flight`）**未由本组更新**（不在本组路权内）⇒ 交负责人。
5. **未实测**：其它编译器 / 其它平台 / 3D 大规模（n=10⁶）下的表现；`tools/determinism.py`
   加入三个新用例后的门禁输出（工具侧由负责人加）。
6. ⚠ **`gate_plancheck` 当前全树红**（2 处判红，指向并行组员在飞的
   `src/Linalg/Iter/Iter.cpp` 与 `src/Linalg/LinalgInternal.h`）⇒ **不是本组引入**，
   本组也**无权修改**那两处 ⇒ 交负责人集成时收口。
