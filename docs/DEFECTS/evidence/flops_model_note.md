# `flops-model.txt` 的推导过程与证据 —— 稀疏 FLOPs 计数模型 v1.0.0

> **本文件是 `docs/BENCH/flops-model.txt`（模型 v1.0.0）的推导与证据件。**
> 模型的**正本**是 `docs/BENCH/flops-model.txt`；本文件只解释「公式怎么来的」、
> 「怎么复算」、「哪些还没确定」。
>
> | 项 | 值 |
> |---|---|
> | 队列项 | `BENCH-FLOPS-MODEL` |
> | 对应正本条款 | `txt/XF/17_性能基准与验收.md §4.6`（稀疏 FLOPs 计数模型） |
> | 对应已知未修项 | `txt/XF/17_性能基准与验收.md:567` 的 **A-202**（「稀疏 FLOPs 计数模型尚未定义」· 归属：基准层 · 清偿条件：「`flops-model.txt` 入库并版本化」） |
> | 模型版本 | `1.0.0` |
> | **模型状态** | ★ **`draft`（未定版）** —— 公式已由源码推导，但**尚未实测校验** ⇒ ⇒ 复验通过前**不得**用它给套件报 FLOPs 读数（见 §7.1） |
> | 推导时内核提交 | `181bc9796a8decf12c23d09299381b8f27fb6807` |
> | 推导日期 | 2026-10-23 |
> | **实测状态** | ★ **未实测** —— 全部公式由源码循环推导，**尚未在任何套件上跑过校验** |
> | **本轮** | ★ **返修轮**（首版验收 FAIL 后）—— 逐条改正见 §9 的对照表 |
>
> ⚠ **本文件不含独立裁定**：`docs/DEFECTS/` 里**没有**本项对应的裁定单 ⇒ ⇒
> 本文件的裁决栏只写「推导结论」，**不构成裁定** ⇒ ⇒ 需要裁定的部分（见 §7）
> **必须由负责人另行裁定**，不得以本文件为凭。

---

## 1. 本项做了什么 / 没做什么

### 1.1 做了

1. **新建** `docs/BENCH/flops-model.txt`（模型正本 · 版本化 · 参数化）
2. **新建**本证据件（推导过程 + 复算命令 + 存疑项）
3. 对模型文件里的**每一条 `文件:行` 证据锚点**做了**逐条自动校验**
   （锚点条数与校验读数见 §6.3 的原始输出）
4. ★ **返修轮**：按首版验收意见逐条改正（对照表见 §9）⇒ ⇒
   模型公式 6 处、引用 6 处、口径 1 处改动，并**新增「引用覆盖不变式」**这一校验项

### 1.2 没做（**明确**）

| 没做 | 原因 |
|---|---|
| 改 `tools/benchgate.py` | ★ 派工单明确「接入只出建议，不改工具」⇒ §7 只给建议 |
| 改 `tools/bench/BenchMain.cpp` | 同上（驱动是**只读**的）⇒ FLOPs 采集点的落地须由负责人在集成批做 |
| 改 `docs/BENCH/current-bench.txt` | ★ 基线是**受管资产**；本模型落地**不**使既有基线失效（见 §5.2） |
| 动 `src/**`、`include/**`、`tests/**`、`txt/XF/**` | 超出写面 |
| **实测校验模型** | 本项无构建/测量写面 ⇒ §4 的代入示例全部是**按公式推导**，不是实测读数 |
| 把模型登记进 `docs/DEFECTS/evidence/README.md` | ★ 超出写面（该 README 是本目录的**检索入口**）⇒ ⇒ **须由负责人补登记**（见 §8） |

---

## 2. 推导方法

### 2.1 原则

> ★ **公式从内核循环数出来，不从教科书抄。**
> XF 的算子有**填充、非对称、块结构、对称只存半边**等实现差异 ⇒ ⇒ 教科书公式
> 直接套用会错。

具体做法：对每个算子，**逐行读**内核循环，数清每一次浮点运算落在哪一行源码上，
再按 §2.2 的口径折算。

### 2.2 口径的推导（为什么是这个口径）

| 口径项 | 决定 | 依据 |
|---|---|---|
| 乘加记 **2** | `acc += a*b` 是**两次**浮点运算 | 源码里就是「乘」+「加」两处运算（例：`src/Linalg/Sparse/Csr.cpp:888`）。⇒ 模型是**运算口径**而非**指令口径** ⇒ ⇒ **不能**与硬件浮点指令计数器混谈 |
| 除法记 **1** | XF 用的是**真除法**（`/ piv`） | 例：`src/Linalg/Solve/Solve.cpp:404`、`src/Linalg/Precond/Precond.cpp:1050` ⇒ ⇒ 不按「乘以倒数」展开 |
| 开方记 **1** | `std::sqrt` | 例：`src/Linalg/Iter/Iter.cpp:125`（`Norm2` 内） |
| 比较记 **0** | 比较不是浮点运算 | 例：`src/Linalg/Precond/Precond.cpp:976-986`（IC 的公共模式扫描）⇒ ⇒ 单列 `cmp_count` |
| 访存记 **0** | 同上 | ⇒ 单列字节量 |
| 整数操作记 **0** | 同上 | ⇒ 符号分析、排序、装配全部 **0 flops** |

### 2.3 ★ 推导过程中发现的两处「教科书公式会错」

#### 发现 1：对称矩阵只存半边 ⇒ SpMV 的参与项数是 `2·nnz − n_diag`

XF 的对称矩阵**只存下三角**（`src/Linalg/Sparse/Csr.cpp:110` 的 `nnz` 注释
「存储的非零元数（对称按一半计）」）。计算时走 `SpMVExpanded`
（`src/Linalg/Sparse/Csr.cpp:341-365`）：

| 趟 | 计入哪些项 | 证据 |
|---|---|---|
| 第一趟 | 存储项中**列号 ≤ i** 的（下三角 + 对角） | `src/Linalg/Sparse/Csr.cpp:348-353` |
| 第二趟 | **镜像列 `i`** 中**行号 > i** 的（严格上三角，由镜像补上） | `src/Linalg/Sparse/Csr.cpp:354-359` |

镜像 `Mirror` 由 `BuildMirror`（`src/Linalg/Sparse/Csr.cpp:289-331`）从 CSR 归并成
CSC ⇒ ⇒ **镜像列 `i` 里存的是「存储项 `(r,i)`」** ⇒ 对下三角存储，`r ≥ i` ⇒
第二趟取 `r > i` ⇒ 就是严格上三角那份。

⇒ 参与累加的项数 =
`Σ_i #{stored (i,c) : c ≤ i} + Σ_i #{stored (r,i) : r > i}`
⇒ **存储恰为对称算子下三角时** = `nnz + (nnz − n_diag)` = **`2·nnz − n_diag`**。

⇒ ★ **教科书常写「SpMV = 2·nnz」** ⇒ XF 对称路径**不适用** ⇒ 必须用
`2·nnz_exp`（`nnz_exp = 2·nnz − n_diag`）。

#### 发现 2：符号阶段 **0 flops** ⇒ 直解的成本无法用 FLOPs 描述

`Eliminate(numeric = false)`（`src/Linalg/Solve/Solve.cpp:376-482`）在符号遍里
**只长结构、不做算术** ⇒ ⇒ **0 flops** ⇒ ⇒ 符号阶段的成本**只能**用时间与字节描述
⇒ ⇒ 这也是**必须并列报 `factorNums`** 的第二条理由（第一条是「FLOPs 变高可能只是
填充变多」）。

---

## 3. 逐算子推导（内核循环证据）

> 完整公式在 `docs/BENCH/flops-model.txt §2`；本节给**推导步骤**。

### 3.1 SpMV（一般）—— `src/Linalg/Sparse/Csr.cpp:874-897`

```
885  for (int64_t i = 0; i < n; ++i) {
886      double acc = 0.0;
887      for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
888          acc += val[k] * x[colIdx[k]];      ← 每个非零项：1 MUL + 1 ADD = 2
889      }
890      const double out = (beta == 0.0) ? (alpha * acc) : (alpha * acc + beta * y[i]);
891      y[i] = out;
```

推导：
- 累加项数 = `Σ_i len_i = nnz` ⇒ `2·nnz`
- 缩放：`β = 0` ⇒ `alpha * acc` = **1**；`β ≠ 0` ⇒ `alpha*acc + beta*y[i]`
  = 2 MUL + 1 ADD = **3** ⇒ `n·s(β)`

⇒ **`flops = 2·nnz + n·s(β)`**

### 3.2 SpMV（对称补全）—— `src/Linalg/Sparse/Csr.cpp:341-365`

```
348      for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
349          const int64_t c = colIdx[k];
350          if (c <= i) {              // 下三角 + 对角
351              acc += val[k] * x[c];            ← 2 flops
352          }
353      }
354      for (int32_t t = mi.colptr[i]; t < mi.colptr[i + 1]; ++t) {
355          const int64_t r = mi.rs[t];
356          if (r > i) {               // 严格上三角（由镜像补上）
357              acc += val[...mi.vs[t]...] * x[r];  ← 2 flops
358          }
359      }
360      const double out = (beta == 0.0) ? (alpha * acc) : (alpha * acc + beta * y[i]);
```

推导（见 §2.3 发现 1）：
- 参与项数 `nnz_exp = 2·nnz − n_diag`（下三角存储 + 对称算子）
- ⇒ **`flops = 2·nnz_exp + n·s(β)`**

⚠ **镜像构造不在 flops 内**：`BuildMirror`（`src/Linalg/Sparse/Csr.cpp:289-331`）
是 3 趟 `O(nnz+n)` 的**整数**扫描 ⇒ **0 flops**、但访存 ≈ `3·(nnz+n)`
⇒ ⇒ 报 SpMV 时间时必须标「含/不含镜像构造」。

### 3.3 PCG 单次迭代 —— `src/Linalg/Iter/Iter.cpp:545-630`

| 步骤 | 源码 | 位置 | flops |
|---|---|---|---|
| `q = A·p` | `XfCsr_SpMVRawSym(..., 1.0, 0.0)` | `src/Linalg/Iter/Iter.cpp:547` | `2·nnz_exp + n` |
| `pq = pᵀq` | `XfVec_DotRaw(p, q, n, &pq)` | `src/Linalg/Iter/Iter.cpp:555` | `2n` |
| ★ `α = ρ_old / pq` | `const double alpha = rhoOld / pq;` | `src/Linalg/Iter/Iter.cpp:565` | **1**（标量 DIV） |
| `x += α·p` | `XfVec_AxpyRaw(alpha, xw, p, n)` | `src/Linalg/Iter/Iter.cpp:570` | `2n` |
| `r −= α·q` | `XfVec_AxpyRaw(-alpha, r, q, n)` | `src/Linalg/Iter/Iter.cpp:571` | `2n` |
| `‖r‖₂` | `Norm2(r, n, &rn)` | `src/Linalg/Iter/Iter.cpp:573` | `2n + 1` |
| `ρ = rᵀz` | `XfVec_DotRaw(r, z, n, &rhoNew)` | `src/Linalg/Iter/Iter.cpp:612` | `2n` |
| ★ `β = ρ_new / ρ_old` | `const double beta = rhoNew / rhoOld;` | `src/Linalg/Iter/Iter.cpp:622` | **1**（标量 DIV） |
| `p = z + β·p` | `XfVec_AxpyRaw(beta, p, s, n)` | `src/Linalg/Iter/Iter.cpp:628` | `2n` |

⇒ 向量部分 `2n·6 + 1 = 12n + 1`（`2n·6` = 六项各 `2n` 的向量运算，
`+1` = `‖r‖₂` 的 SQRT）
⇒ 加**两次标量除法** `+2` ⇒ ⇒ 向量部分 `12n + 3`
⇒ 加 SpMV 的 `2·nnz_exp + n` ⇒ ⇒
**`flops_iter = 2·nnz_exp + 13n + 3`**（**不含**预条件施加）

⚠ ★ **首版曾漏记两次标量除法（每轮少 2 flop）**⇒ 已按 §9 的 **F1** 改正。

⇒ ★ **迭代次数变多 ⇒ FLOPs 变多，但内核没变慢** ⇒ ⇒ 迭代族套件必须并列报 `iters`。

### 3.4 直解数值阶段（对称 LDLT）—— `src/Linalg/Solve/Solve.cpp:376-482`

```
391      const RowBuf& ck = w->cols[k];
392      const int32_t m = ck.len;              ← m_k = 列 k 的活动列长度
...
400      if (numeric) {
401          for (int32_t t = 0; t < m; ++t) {
402              const int32_t i = ck.cols[t];
403              const int32_t pos = RowFind(&w->rows[i], static_cast<int32_t>(k));
404              w->mult[i] = (pos >= 0) ? (w->rows[i].vals[pos] / piv) : 0.0;   ← 1 DIV
405          }
...
417      if (symOp) {
422          for (int32_t a = 0; a < m; ++a) {          ← m 个对角更新
429              if (numeric) {
430                  w->rows[i].vals[dpos] -= w->mult[i] * piv * w->mult[i];  ← 2 MUL + 1 SUB = 3
431              }
432          }
433          for (int32_t a = 0; a < m; ++a) {
435              for (int32_t b = a + 1; b < m; ++b) {  ← C(m,2) 个非对角更新
447                  if (numeric) {
448                      w->rows[jb].vals[pos] -= w->mult[jb] * piv * w->mult[ja];  ← 3
449                  }
```

推导（每列 `k`）：
- 乘子：`m_k` 次除法 ⇒ `m_k`
- 对角更新：`m_k` 个位置，每个 3 flops ⇒ `3·m_k`
- 非对角更新：`C(m_k, 2)` 个位置，每个 3 flops ⇒ `3·m_k(m_k−1)/2`

⇒ ⇒ **`flops_LDLT_numeric = Σ_k [ 4·m_k + 3·m_k(m_k−1)/2 ]`**

⇒ ★ **填充产生量与 flops 同源**：非对角更新的位置数 `C(m_k, 2)` **就是**该列产生的
填充数（对称族）⇒ ⇒ 「FLOPs 变高」与「填充变多」在数学上是同一件事的两种说法
⇒ ⇒ **必须**并列报 `factor_nums`，否则无法区分「内核变慢」与「排序变差」。

### 3.5 直解数值阶段（一般 LU）—— `src/Linalg/Solve/Solve.cpp:452-479`

```
454      for (int32_t a = 0; a < m; ++a) {
455          const int32_t i = ck.cols[a];
456          for (int64_t t = 0; t < rk.len; ++t) {
457              const int32_t j = rk.cols[t];
458              if (j <= static_cast<int32_t>(k)) { continue; }   // 只取列号 > k 的
...
474              if (numeric) {
475                  w->rows[i].vals[pos] -= w->mult[i] * rk.vals[t];  ← 1 MUL + 1 SUB = 2
476              }
```

⇒ 每列 `k`：`m_k` 次除法 + `2·m_k·u_k`
⇒ ⇒ **`flops_LU_numeric = Σ_k [ m_k + 2·m_k·u_k ]`**

### 3.6 预条件器施加

| 族 | 公式 | 推导要点 | 证据 |
|---|---|---|---|
| Jacobi | `n` | 每分量一次除法 | `src/Linalg/Precond/Precond.cpp:4358` |
| IC 施加 | `4·nnzL_s + n` | 前代 `2·nnzL_s` + 对角 `n` 次除法 + 回代散射 `2·nnzL_s` | `:1064-1066`、`:1073`、`:1082` |
| ILU 施加（经典模式） | `2·nnzL_s + 2·nnzU + n` | 前代 + 回代 + 对角除法 | `:1036-1038`、`:1043-1045`、`:1050` |
| ILU 施加（**对称模式**） | **同 IC** | ⚠ 对称矩阵上 ILU 走 `ApplyIc`（`M = L·D·Lᵀ`）⇒ **不是** `ApplyIlu` | `src/Linalg/Precond/Precond.cpp:4395` |

⚠ **最后一行是 XF 特有的实现差异**：教科书说「ILU 的 M⁻¹ = U⁻¹L⁻¹（非对称）」，
但 XF 对**对称声明**的矩阵构造的是**对称一致**分解 ⇒ ⇒ 施加路径换成 `ApplyIc`
⇒ ⇒ **公式必须按 `symMode` 分叉**，不能照抄教科书。

### 3.7 SA-AMG 施加 —— 逐层递推

**（a）一个平滑步**（前平滑 `src/Linalg/Precond/Precond.cpp:2899-2908`、
后平滑 `:2918-2927`，两者逐字同构）：

| 分量 | 源码 | 位置 | flops |
|---|---|---|---|
| SpMV（`α = −1, β = 1`） | `XfCsr_SpMVRaw(..., -1.0, 1.0)` | `src/Linalg/Precond/Precond.cpp:2903` / `:2922` | `2·nnz_L + 3·n_L` |
| SGS 前扫（`j < i`） | 每项 1 MUL + 1 SUB | `src/Linalg/Precond/Precond.cpp:2784` | `2·SGS_L` |
| SGS 前扫对角 | 每行 1 次除法 | `src/Linalg/Precond/Precond.cpp:2787` | `n_L` |
| SGS 后扫（`j > i`） | 每项 1 MUL + 1 SUB | `src/Linalg/Precond/Precond.cpp:2794` | `2·SGS_U` |
| SGS 后扫对角 | 每行 1 次除法 | `src/Linalg/Precond/Precond.cpp:2797` | `n_L` |
| 累加 `x[i] += r[i]` | ★ **1 ADD/元素**（**无乘号**） | `src/Linalg/Precond/Precond.cpp:2906` / `:2925` | `n_L` |

⇒ ⇒ **通用式**：`S_L = 2·nnz_L + 2·(SGS_L + SGS_U) + 6·n_L`
⇒ ⇒ **对称层特化**（层矩阵对称 ⇒ `SGS_L + SGS_U = nnz_L − n_L`）：
**`S_L = 4·nnz_L + 4·n_L`**

⚠ ★ **首版两处都不自洽**：把累加当成 axpy 记成 `2·n_L`，且总式写 `4·nnz_L + 6·n_L`
——而它自己那三个分量的实和是 `4·nnz_L + 5·n_L` ⇒ ⇒ 已按 §9 的 **F5 / F6** 改正。

**（b）一个粗层校正块**（`src/Linalg/Precond/Precond.cpp:2910-2916`）：

| 分量 | 源码 | 位置 | flops |
|---|---|---|---|
| ★ **残差 SpMV**（`r = b − A·x`） | `XfCsr_SpMVRaw(L->rowPtr, ..., -1.0, 1.0)` | `src/Linalg/Precond/Precond.cpp:2914` | `R_L = 2·nnz_L + 3·n_L` |
| 限制 | `bc[b] += P[i][b]·r[i]` | `src/Linalg/Precond/Precond.cpp:2868` | `2·P_L` |
| 延拓 | `s += P[i][b]·xc[b]` | `src/Linalg/Precond/Precond.cpp:2876` | `2·P_L` |

⇒ ⇒ **`R_L + 4·P_L`**

⚠ ★ **首版整块漏掉这次残差 SpMV**（`:2914`）⇒ 已按 §9 的 **F7** 补上。

**（c）最粗层直解** = 稠密 Cholesky 回代/前代 ⇒ ⇒ **`2·m²`**
—— `src/Linalg/Precond/Precond.cpp:2810`、`:2817`

⇒ ⇒ **`flops_amg_cycle(L) = (ν₁+ν₂)·S_L
   + cyc·(R_L + 4·P_L + flops_amg_cycle(L+1))`**

⚠ **`nnz_L` 的口径** = **实际遍历项数** = `rowPtr[n_L]`
⇒ ⇒ **不得**用 `AmgLevel::nnz` 作代理（该字段自注为「**分配容量口径**」，
`src/Linalg/Precond/Precond.cpp:1377`）⇒ ⇒ 见 §9 的 **F8**。

⚠ **`cyc` 与层数、每层规模、插值稀疏度随矩阵而变** ⇒ ⇒ **不得**用单一常数近似。
⚠ **粗层过大时走 SGS 兜底**（`kAmgCoarseFallbackSweeps` 次，
`src/Linalg/Precond/Precond.cpp:2828`）⇒ **公式不同** ⇒ 报读数须标走的是哪条。

---

## 4. 代入示例（**按公式推导 · 非实测读数**）

> ⚠ **本节的数字全部是「把公式代进去算出来的」**，不是跑出来的读数。
> 它们的作用是**验证公式自洽**（量级、单调性），**不是**性能数据。
> ⇒ ⇒ **不得**把它们写进基线或任何性能报告。

### 4.1 算例：`linalg/iter/lap3d/ic/k20`（`tools/bench/BenchMain.cpp:117`）

`MakeLap3D`（`tools/bench/BenchMain.cpp:161-180`）构造**下三角存储**的 3D 七点
Laplacian：每个节点 1 个对角 + 最多 3 个下三角邻居。

| 量 | 推导 | 值 |
|---|---|---|
| `n` | `k³` | `8000` |
| `nnz`（存储） | `k³ + 3·(k−1)·k²` | `30800` |
| `n_diag` | `k³` | `8000` |
| `nnz_exp` | `2·nnz − n_diag` | `53600` |
| `nnzL_s`（IC(0) ⇒ A 的严格下三角项数） | `3·(k−1)·k²` | `22800` |

### 4.2 PCG 单次迭代（不含预条件）

`flops_iter = 2·nnz_exp + 13·n + 3` = `2·53600 + 13·8000 + 3` = **`211203`**

⚠ **首版此处的 `+1` 已按 §9 的 F1 改为 `+3`**（补两次标量除法）。

### 4.3 IC 施加（一次）

`flops_prec = 4·nnzL_s + n` = `4·22800 + 8000` = **`99200`**

⇒ ⇒ **PCG 每轮（含 IC 预条件）= `211203 + 99200` = `310403` flops**

### 4.4 整次求解（按基线里的 `iters = 24` 代入）

```
flops = iters·(2·nnz_exp + 13n + 3)            + iters·flops_prec
      + (2·nnz_exp + 9n + 2 + flops_prec)       ← 初始段
      + n_check·(2·nnz_exp + 5n + 1)            ← 真残差复核，n_check ≤ iters
```

代入 `iters = 24`：
- 主项 `24·310403` = `7449672`
- 初始段 `2·53600 + 9·8000 + 2 + 99200` = `278402`
- 复核项 `n_check·147201`（`n_check` **未实测**，取决于「递推残差达标但真残差不达标」
  的发生次数 ⇒ ⇒ **参数化保留**）

⇒ ⇒ 合计（不含复核项）`7449672 + 278402` = `7728074`；
若 `n_check = 24`（**未实测**、仅作上界示例）则合计 `11260898`。

⇒ ⇒ **本模型的输出必须保留 `n_check` 这个参数**，不得写成定值。

⚠ **复算入口**：`wsl -e bash -lc 'python3 /mnt/c/Users/徐成/AppData/Local/Temp/xf_flops_section4.py'`
（脚本落 `%TEMP%`、**不进仓** ⇒ ⇒ 算例的规模参数与算术可当场复核）。

### 4.5 直解族（LDLT）—— **不代入**

`flops_LDLT_numeric = Σ_k [4·m_k + 3·m_k(m_k−1)/2]` 需要**逐列的 `m_k`** ⇒ ⇒
`m_k` 只有真跑一次分解才知道 ⇒ ⇒ **本项不代入**（⇒ 「未实测」）。
同理 `factor_nums` 的口径见模型 §3.2（**含单位对角**，且是 **int32**，会溢出）。

---

## 5. 对既有基线的影响

### 5.1 模型落地**不**使既有基线失效

`docs/BENCH/current-bench.txt` 的 `meta.regression_baseline = false`
⇒ ⇒ 它是**首份基线**、**不是**回归对比 ⇒ ⇒ 本模型的落地**不**使它失效
⇒ ⇒ **本项不需要重采基线**。

### 5.2 但**改**模型会使基线失效

`17 篇 §4.6`：「改模型即基线作废重采」⇒ ⇒ 本模型 §8 的变更记录里写明：
- `model.version` 递增 ⇒ **全部** FLOPs 读数作废 ⇒ **重采**
  （`python3 tools/benchgate.py --accept --build-dir build/release --tier all`）
- 内核的相关循环改动（`src/Linalg/{Sparse,Oper,Iter,Precond,Solve}`）⇒
  **必须复审**模型 ⇒ 公式变了 ⇒ 递增版本 ⇒ 重采

⚠ **重采必须与「版本递增」在同一次落盘**：先改模型（升版本）⇒ 再重采基线 ⇒ ⇒
**收口提交必须是最后一个**（同本仓「钉住 SHA 的结论收口后不得再提交」纪律）。

⚠ **本轮返修不触发重采**：模型仍是 `model.status = draft`（**未定版**）
⇒ ⇒ **尚未由本模型产出过任何 FLOPs 读数** ⇒ ⇒ 没有需要作废的读数
⇒ ⇒ **本轮不重采基线**；待复验通过 ⇒ 定版（并递增 `model.version`）⇒ ⇒
**再**重采基线。

---

## 6. 复算命令

### 6.1 锚点自动校验（**本项的主要验证手段**）

> ★ **本节的全部数字以 §6.3 的「原始输出」为唯一出处**（其余位置只引用 §6.3，
> **不另写数字**）⇒ ⇒ 「一个数只留一处」。

校验由**五项**构成（脚本落 `%TEMP%`，**不进仓**；内嵌脚本本身在 §6.2）：

| # | 检查 | 内容 | 失败含义 |
|---|---|---|---|
| ① | **锚点逐条内容校验** | 对 CITES 里的每条 `(文件, 起行, 止行, 片段)` 检查「该区间是否含指定源码片段」 | 引用错 / 行号漂移 |
| ② | **引用覆盖不变式** | 模型文件里**每一条** `路径:行` 引用，都必须被 CITES 里的一条断言**覆盖**（区间相交） | 「引用了但没断言」= 缺口 |
| ③ | **全引用可解析性扫描** | 两个交付文件里所有 `路径:行` 引用逐条核对：文件存在 + 行号在 EOF 之内 | 路径拼错 / 行号越界 |
| ④ | **章节交叉引用扫描** | 所有 `§N` / `§N.M` / `§2.A1` 是否指向真实存在的章节标题 | 交叉引用悬空 |
| ⑤ | **机器可读头校验** | `key = value` 格式、键唯一、值非空、必需键齐全 + 报告三个可复现行号 | 门禁脚本读不了 |

★ ★ **单一事实源（v1.0.0 返修后的结构性修正）**：
**锚点列表只有一份** —— 就是 §6.2 内嵌在**本文件**里的那段 `CITES`。
独立校验脚本**从本文件抽取后运行**（而不是另存一份）⇒ ⇒
「内嵌脚本 vs 独立脚本」**结构上不可能**再漂移。
（★ 这是对验收意见「内嵌脚本跑出 174/174 而引用写 175/175」的**根治**，
见 §6.4。）

**复算步骤**：

```bash
# ① 把 §6.2 的 python 块原样存成 .py（也可直接用 §6.1 的抽取器）后运行
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 <脚本路径>"
# 期望输出：CITE_CHECK: OK  <N>/<N> anchors verified   （N 见 §6.3）
```

### 6.2 校验脚本全文

```python
#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""校验 flops-model.txt 里引用的每一条 `文件:行` 证据锚点。

退出码: 0 = 全部锚点命中; 1 = 有锚点失配（逐条打印）。
"""
import os
import sys

ROOT = "/mnt/e/MiniMax/XF"

# (相对路径, 起始行, 结束行, 该区间必须出现的子串)
CITES = [
    ("src/Linalg/Sparse/Csr.cpp", 110, 110, "对称按一半计"),
    ("src/Linalg/Sparse/Csr.cpp", 289, 289, "BuildMirror"),
    ("src/Linalg/Sparse/Csr.cpp", 341, 341, "SpMVExpanded"),
    ("src/Linalg/Sparse/Csr.cpp", 348, 353, "acc += val[k] * x[c]"),
    ("src/Linalg/Sparse/Csr.cpp", 354, 359, "acc += val[static_cast<int64_t>(mi.vs[t])] * x[r]"),
    ("src/Linalg/Sparse/Csr.cpp", 360, 360, "alpha * acc"),
    ("src/Linalg/Sparse/Csr.cpp", 371, 371, "SpMVTransposeExpanded"),
    ("src/Linalg/Sparse/Csr.cpp", 378, 389, "acc += val[k] * x[c]"),
    ("src/Linalg/Sparse/Csr.cpp", 390, 390, "alpha * acc"),
    ("src/Linalg/Sparse/Csr.cpp", 874, 874, "XfCsr_SpMVRaw"),
    ("src/Linalg/Sparse/Csr.cpp", 887, 889, "acc += val[k] * x[colIdx[k]]"),
    ("src/Linalg/Sparse/Csr.cpp", 890, 890, "alpha * acc"),
    ("src/Linalg/Sparse/Csr.cpp", 909, 909, "XfCsr_SpMVTransposeRaw"),
    ("src/Linalg/Sparse/Csr.cpp", 929, 932, "acc += val[static_cast<int64_t>(mi.vs[t])]"),
    ("src/Linalg/Sparse/Csr.cpp", 933, 933, "alpha * acc + beta * y[j]"),
    ("src/Linalg/Sparse/Csr.cpp", 951, 951, "XfCsr_SpMVRawSym"),
    ("src/Linalg/Sparse/Csr.cpp", 982, 982, "XfCsr_SpMVTransposeRawSym"),
    ("src/Linalg/Sparse/Csr.cpp", 1008, 1008, "XfVec_AxpyRaw"),
    ("src/Linalg/Sparse/Csr.cpp", 1015, 1015, "y[i] += alpha * x[i]"),
    ("src/Linalg/Sparse/Csr.cpp", 1023, 1023, "XfVec_ScalRaw"),
    ("src/Linalg/Sparse/Csr.cpp", 1030, 1030, "x[i] *= alpha"),
    ("src/Linalg/Sparse/Csr.cpp", 1041, 1041, "XfVec_DotRaw"),
    ("src/Linalg/Sparse/Csr.cpp", 1048, 1048, "acc += a[i] * b[i]"),
    ("src/Linalg/Sparse/Csr.cpp", 1088, 1088, "XfCsr_SymbolicAnalyze"),
    ("src/Linalg/Sparse/Csr.cpp", 1186, 1204, "精确列计数"),
    ("src/Linalg/Sparse/Csr.cpp", 1335, 1335, "XfCsr_BandwidthOf"),
    ("src/Linalg/Oper/Oper.cpp", 245, 245, "CheckBlock"),
    ("src/Linalg/Oper/Oper.cpp", 274, 274, "XfMat_ProbeSymmetry"),
    ("src/Linalg/Oper/Oper.cpp", 302, 302, "XfMat_CheckSymmetry"),
    ("src/Linalg/Oper/Oper.cpp", 481, 481, "XfMat_SpMV"),
    ("src/Linalg/Oper/Oper.cpp", 503, 503, "XfMat_MulVec"),
    ("src/Linalg/Oper/Oper.cpp", 514, 514, "XfMat_SpMVTranspose"),
    ("src/Linalg/Oper/Oper.cpp", 547, 547, "XfMat_SpMVBlock"),
    ("src/Linalg/Oper/Oper.cpp", 561, 561, "XfMat_MulVecBlock"),
    ("src/Linalg/Oper/Oper.cpp", 577, 577, "XfVec_Axpy"),
    ("src/Linalg/Oper/Oper.cpp", 597, 597, "XfVec_Scal"),
    ("src/Linalg/Oper/Oper.cpp", 614, 614, "XfVec_Dot"),
    ("src/Linalg/Iter/Iter.cpp", 118, 118, "Norm2"),
    ("src/Linalg/Iter/Iter.cpp", 125, 125, "std::sqrt"),
    ("src/Linalg/Iter/Iter.cpp", 162, 162, "ApplyPrec"),
    ("src/Linalg/Iter/Iter.cpp", 299, 299, "XfIter_Solve"),
    ("src/Linalg/Iter/Iter.cpp", 346, 346, "XF_NOT_IMPLEMENTED"),
    ("src/Linalg/Iter/Iter.cpp", 490, 490, "Norm2"),
    ("src/Linalg/Iter/Iter.cpp", 497, 497, "SpMVRawSym"),
    ("src/Linalg/Iter/Iter.cpp", 502, 502, "AxpyRaw"),
    ("src/Linalg/Iter/Iter.cpp", 504, 504, "Norm2"),
    ("src/Linalg/Iter/Iter.cpp", 525, 525, "ApplyPrec"),
    ("src/Linalg/Iter/Iter.cpp", 530, 530, "DotRaw"),
    ("src/Linalg/Iter/Iter.cpp", 547, 547, "SpMVRawSym"),
    ("src/Linalg/Iter/Iter.cpp", 555, 555, "DotRaw"),
    ("src/Linalg/Iter/Iter.cpp", 565, 565, "const double alpha = rhoOld / pq;"),
    ("src/Linalg/Iter/Iter.cpp", 570, 571, "AxpyRaw"),
    ("src/Linalg/Iter/Iter.cpp", 573, 573, "Norm2"),
    ("src/Linalg/Iter/Iter.cpp", 582, 582, "SpMVRawSym"),
    ("src/Linalg/Iter/Iter.cpp", 587, 587, "AxpyRaw"),
    ("src/Linalg/Iter/Iter.cpp", 589, 589, "Norm2"),
    ("src/Linalg/Iter/Iter.cpp", 607, 607, "ApplyPrec"),
    ("src/Linalg/Iter/Iter.cpp", 612, 612, "DotRaw"),
    ("src/Linalg/Iter/Iter.cpp", 622, 622, "const double beta = rhoNew / rhoOld;"),
    ("src/Linalg/Iter/Iter.cpp", 628, 628, "AxpyRaw"),
    ("src/Linalg/Iter/IterKrylov.cpp", 101, 101, "kBicgstabRefresh"),
    ("src/Linalg/Iter/IterKrylov.cpp", 108, 108, "Norm2"),
    ("src/Linalg/Iter/IterKrylov.cpp", 147, 147, "ApplyPrec"),
    ("src/Linalg/Iter/IterKrylov.cpp", 248, 248, "ApplyOperator"),
    ("src/Linalg/Iter/IterKrylov.cpp", 257, 257, "TrueResidual"),
    ("src/Linalg/Iter/IterKrylov.cpp", 298, 298, "SolveGmres"),
    ("src/Linalg/Iter/IterKrylov.cpp", 383, 384, "ApplyPrec"),
    ("src/Linalg/Iter/IterKrylov.cpp", 389, 389, "ApplyOperator"),
    ("src/Linalg/Iter/IterKrylov.cpp", 397, 397, "Norm2(w, n, &wnormBefore)"),
    ("src/Linalg/Iter/IterKrylov.cpp", 404, 404, "DotRaw"),
    ("src/Linalg/Iter/IterKrylov.cpp", 412, 412, "AxpyRaw"),
    ("src/Linalg/Iter/IterKrylov.cpp", 415, 415, "Norm2(w, n, &hnext)"),
    ("src/Linalg/Iter/IterKrylov.cpp", 425, 432, "cs[i] * hi + sn[i] * hip"),
    ("src/Linalg/Iter/IterKrylov.cpp", 435, 435, "std::hypot"),
    ("src/Linalg/Iter/IterKrylov.cpp", 444, 445, "cs[k] = H[kk] / rho;"),
    ("src/Linalg/Iter/IterKrylov.cpp", 448, 449, "-sn[k] * g[static_cast<size_t>(k)]"),
    ("src/Linalg/Iter/IterKrylov.cpp", 453, 453, "hnext <= kGmresBreakRel * wnormBefore"),
    ("src/Linalg/Iter/IterKrylov.cpp", 459, 461, "V[static_cast<size_t>(k + 1) * nv + i] = w[i] / hnext"),
    ("src/Linalg/Iter/IterKrylov.cpp", 474, 486, "y[static_cast<size_t>(i)] = acc / diag"),
    ("src/Linalg/Iter/IterKrylov.cpp", 492, 492, "AxpyRaw(yi, xw, Z + static_cast<size_t>(i) * nv, n)"),
    ("src/Linalg/Iter/IterKrylov.cpp", 497, 497, "TrueResidual"),
    ("src/Linalg/Iter/IterKrylov.cpp", 542, 542, "SolveBicgstab"),
    ("src/Linalg/Iter/IterKrylov.cpp", 578, 578, "Norm2(s.b, n, &bnorm)"),
    ("src/Linalg/Iter/IterKrylov.cpp", 586, 586, "TrueResidual(s, xw, ax, r, &rnorm)"),
    ("src/Linalg/Iter/IterKrylov.cpp", 604, 604, "DotRaw"),
    ("src/Linalg/Iter/IterKrylov.cpp", 617, 621, "beta = (rho / rhoPrev) * (alpha / omega);"),
    ("src/Linalg/Iter/IterKrylov.cpp", 628, 628, "p[i] = r[i] + beta * (p[i] - omega * v[i])"),
    ("src/Linalg/Iter/IterKrylov.cpp", 631, 631, "ApplyPrec"),
    ("src/Linalg/Iter/IterKrylov.cpp", 635, 635, "ApplyOperator"),
    ("src/Linalg/Iter/IterKrylov.cpp", 643, 643, "Norm2"),
    ("src/Linalg/Iter/IterKrylov.cpp", 652, 652, "DotRaw"),
    ("src/Linalg/Iter/IterKrylov.cpp", 662, 662, "alpha = rho / rhv;"),
    ("src/Linalg/Iter/IterKrylov.cpp", 667, 669, "sv[i] = r[i] - alpha * v[i]"),
    ("src/Linalg/Iter/IterKrylov.cpp", 671, 671, "Norm2"),
    ("src/Linalg/Iter/IterKrylov.cpp", 680, 681, "ResidOk(snorm, bnorm, s.tol)"),
    ("src/Linalg/Iter/IterKrylov.cpp", 699, 699, "ApplyPrec"),
    ("src/Linalg/Iter/IterKrylov.cpp", 703, 703, "ApplyOperator"),
    ("src/Linalg/Iter/IterKrylov.cpp", 712, 712, "DotRaw"),
    ("src/Linalg/Iter/IterKrylov.cpp", 723, 723, "DotRaw"),
    ("src/Linalg/Iter/IterKrylov.cpp", 730, 730, "omega = ts / tt;"),
    ("src/Linalg/Iter/IterKrylov.cpp", 739, 742, "xw[i] += alpha * ph[i] + omega * sh[i]"),
    ("src/Linalg/Iter/IterKrylov.cpp", 745, 745, "Norm2"),
    ("src/Linalg/Iter/IterKrylov.cpp", 768, 769, "kBicgstabRefresh"),
    ("src/Linalg/Iter/IterKrylov.cpp", 846, 846, "XF_NOT_IMPLEMENTED"),
    ("src/Linalg/Precond/Precond.cpp", 451, 451, "SelectFills"),
    ("src/Linalg/Precond/Precond.cpp", 506, 506, "FactorIlu"),
    ("src/Linalg/Precond/Precond.cpp", 585, 585, "lik = wik / ukk"),
    ("src/Linalg/Precond/Precond.cpp", 604, 604, "acc[j] -= lik * ujk"),
    ("src/Linalg/Precond/Precond.cpp", 613, 613, "acc[j] -= lik * ujk"),
    ("src/Linalg/Precond/Precond.cpp", 956, 956, "FactorIc"),
    ("src/Linalg/Precond/Precond.cpp", 987, 987, "s -= p->lVal[ip] * p->lVal[t] * p->diag[k]"),
    ("src/Linalg/Precond/Precond.cpp", 992, 992, "const double lij = s / p->diag[j]"),
    ("src/Linalg/Precond/Precond.cpp", 996, 996, "dsum += lij * lij * p->diag[j]"),
    ("src/Linalg/Precond/Precond.cpp", 1013, 1013, "const double di = aii - dsum"),
    ("src/Linalg/Precond/Precond.cpp", 1030, 1030, "ApplyIlu"),
    ("src/Linalg/Precond/Precond.cpp", 1036, 1038, "s -= p->lVal[t] * y[p->lCol[t]]"),
    ("src/Linalg/Precond/Precond.cpp", 1043, 1045, "s -= p->uVal[t] * z[p->uCol[t]]"),
    ("src/Linalg/Precond/Precond.cpp", 1050, 1050, "z[i] = s / ukk"),
    ("src/Linalg/Precond/Precond.cpp", 1058, 1058, "ApplyIc"),
    ("src/Linalg/Precond/Precond.cpp", 1064, 1066, "s -= p->lVal[t] * y[p->lCol[t]]"),
    ("src/Linalg/Precond/Precond.cpp", 1073, 1073, "y[i] /= p->diag[i]"),
    ("src/Linalg/Precond/Precond.cpp", 1082, 1082, "z[i] -= p->lVal[t] * wk"),
    ("src/Linalg/Precond/Precond.cpp", 1244, 1244, "kAmgDefaultMaxLevels"),
    ("src/Linalg/Precond/Precond.cpp", 1246, 1246, "kAmgDefaultCoarseNums"),
    ("src/Linalg/Precond/Precond.cpp", 1248, 1248, "kAmgDefaultSweep"),
    ("src/Linalg/Precond/Precond.cpp", 954, 955, "IC(0)"),
    ("src/Linalg/Precond/Precond.cpp", 976, 986, "if (ip >= lPos || p->lCol[ip] != k)"),
    ("src/Linalg/Precond/Precond.cpp", 1469, 1469, "c.cycNums = (opts->_pad0 == kAmgCycleTypeW) ? 2 : 1;"),
    ("src/Linalg/Precond/Precond.cpp", 1742, 1742, "AggregateLevel"),
    ("src/Linalg/Precond/Precond.cpp", 2492, 2492, "BuildInterpolation"),
    ("src/Linalg/Precond/Precond.cpp", 2600, 2600, "GalerkinCoarse"),
    ("src/Linalg/Precond/Precond.cpp", 2742, 2742, "DenseCholesky"),
    ("src/Linalg/Precond/Precond.cpp", 2747, 2752, "L->colIdx[q] == static_cast<int32_t>(j)"),
    ("src/Linalg/Precond/Precond.cpp", 1377, 1377, "分配容量口径"),
    ("src/Linalg/Precond/Precond.cpp", 1378, 1378, "rowPtr"),
    ("src/Linalg/Precond/Precond.cpp", 1458, 1460, "c.nu1 = sweep"),
    ("src/Linalg/Precond/Precond.cpp", 1542, 1542, "const int64_t nnzFull = full[n];"),
    ("src/Linalg/Precond/Precond.cpp", 1576, 1576, "newRow[n] = nnzFull;"),
    ("src/Linalg/Precond/Precond.cpp", 2649, 2649, "next->nnz = total;"),
    ("src/Linalg/Precond/Precond.cpp", 2680, 2680, "next->rowPtr[a + 1] = pos;"),
    ("src/Linalg/Precond/Precond.cpp", 2776, 2776, "SgsSweep"),
    ("src/Linalg/Precond/Precond.cpp", 2783, 2784, "static_cast<int64_t>(j) < i"),
    ("src/Linalg/Precond/Precond.cpp", 2787, 2787, "e[i] = s / L->diag[i]"),
    ("src/Linalg/Precond/Precond.cpp", 2793, 2794, "static_cast<int64_t>(j) > i"),
    ("src/Linalg/Precond/Precond.cpp", 2797, 2797, "e[i] = s / L->diag[i]"),
    ("src/Linalg/Precond/Precond.cpp", 2802, 2802, "AmgCoarseSolve"),
    ("src/Linalg/Precond/Precond.cpp", 2810, 2810, "s -= st->chol[i * m + k] * x[k]"),
    ("src/Linalg/Precond/Precond.cpp", 2817, 2817, "st->chol[k * m + i] * x[k]"),
    ("src/Linalg/Precond/Precond.cpp", 2828, 2828, "kAmgCoarseFallbackSweeps"),
    ("src/Linalg/Precond/Precond.cpp", 2855, 2855, "AmgCoarseCorrect"),
    ("src/Linalg/Precond/Precond.cpp", 2868, 2868, "bc[L->pCol[s]] += L->pVal[s] * r[i]"),
    ("src/Linalg/Precond/Precond.cpp", 2876, 2876, "s += L->pVal[t] * xc[L->pCol[t]]"),
    ("src/Linalg/Precond/Precond.cpp", 2886, 2886, "AmgCycle"),
    ("src/Linalg/Precond/Precond.cpp", 2899, 2903, "XfCsr_SpMVRaw(L->rowPtr"),
    ("src/Linalg/Precond/Precond.cpp", 2904, 2904, "SgsSweep(L, r, r);"),
    ("src/Linalg/Precond/Precond.cpp", 2906, 2906, "x[i] += r[i];"),
    ("src/Linalg/Precond/Precond.cpp", 2914, 2914, "XfCsr_SpMVRaw(L->rowPtr"),
    ("src/Linalg/Precond/Precond.cpp", 2915, 2915, "AmgCoarseCorrect(st, level, r, x);"),
    ("src/Linalg/Precond/Precond.cpp", 2922, 2923, "XfCsr_SpMVRaw(L->rowPtr"),
    ("src/Linalg/Precond/Precond.cpp", 2925, 2925, "x[i] += r[i];"),
    ("src/Linalg/Precond/Precond.cpp", 2935, 2935, "AmgFgmres"),
    ("src/Linalg/Precond/Precond.cpp", 3068, 3068, "L->nnz = nnz;"),
    ("src/Linalg/Precond/Precond.cpp", 3109, 3109, "L0->nnz = nnz;"),
    ("src/Linalg/Precond/Precond.cpp", 3426, 3426, "AmgApply"),
    ("src/Linalg/Precond/Precond.cpp", 3672, 3672, "XF_PRECOND_ILUB"),
    ("src/Linalg/Precond/Precond.cpp", 4122, 4122, "XF_PRECOND_HM_AMG"),
    ("src/Linalg/Precond/Precond.cpp", 4319, 4319, "XfPrec_ApplyRaw"),
    ("src/Linalg/Precond/Precond.cpp", 4333, 4333, "XF_NOT_IMPLEMENTED"),
    ("src/Linalg/Precond/Precond.cpp", 4353, 4353, "XF_PRECOND_NONE"),
    ("src/Linalg/Precond/Precond.cpp", 4358, 4358, "XF_PRECOND_JACOBI"),
    ("src/Linalg/Precond/Precond.cpp", 4367, 4367, "XF_PRECOND_IC"),
    ("src/Linalg/Precond/Precond.cpp", 4371, 4371, "XF_PRECOND_SA_AMG"),
    ("src/Linalg/Precond/Precond.cpp", 4374, 4374, "XF_PRECOND_ILU0"),
    ("src/Linalg/Precond/Precond.cpp", 4395, 4395, "p->symMode != 0"),
    ("src/Linalg/Precond/Precond.cpp", 4404, 4406, "return XF_NOT_IMPLEMENTED;"),
    ("src/Linalg/Solve/Solve.cpp", 376, 376, "Eliminate"),
    ("src/Linalg/Solve/Solve.cpp", 391, 392, "ck.len"),
    ("src/Linalg/Solve/Solve.cpp", 404, 404, "w->mult[i] = (pos >= 0) ? (w->rows[i].vals[pos] / piv) : 0.0"),
    ("src/Linalg/Solve/Solve.cpp", 430, 430, "w->rows[i].vals[dpos] -= w->mult[i] * piv * w->mult[i]"),
    ("src/Linalg/Solve/Solve.cpp", 433, 451, "w->rows[jb].vals[pos] -= w->mult[jb] * piv * w->mult[ja]"),
    ("src/Linalg/Solve/Solve.cpp", 454, 478, "w->rows[i].vals[pos] -= w->mult[i] * rk.vals[t]"),
    ("src/Linalg/Solve/Solve.cpp", 456, 457, "rk.cols[t]"),
    ("src/Linalg/Solve/Solve.cpp", 802, 802, "FlattenStructure"),
    ("src/Linalg/Solve/Solve.cpp", 815, 823, "ucount"),
    ("src/Linalg/Solve/Solve.cpp", 858, 858, "*nnzL = lcount + n"),
    ("src/Linalg/Solve/Solve.cpp", 962, 962, "Decompose"),
    ("src/Linalg/Solve/Solve.cpp", 1059, 1059, "Eliminate(&w, false"),
    ("src/Linalg/Solve/Solve.cpp", 1160, 1160, "Eliminate(&w, true"),
    ("src/Linalg/Solve/Solve.cpp", 1176, 1176, "f->factorBytes = FactorBytesOf(f)"),
    ("src/Linalg/Solve/Solve.cpp", 1198, 1198, "TriSolve"),
    ("src/Linalg/Solve/Solve.cpp", 1211, 1211, "y[f->lRowIdx[t]] -= f->lVal[t] * yk"),
    ("src/Linalg/Solve/Solve.cpp", 1217, 1217, "y[k] /= f->dVal[k]"),
    ("src/Linalg/Solve/Solve.cpp", 1223, 1223, "s -= f->lVal[t] * y[f->lRowIdx[t]]"),
    ("src/Linalg/Solve/Solve.cpp", 1232, 1232, "s -= f->uVal[t] * y[f->uColIdx[t]]"),
    ("src/Linalg/Solve/Solve.cpp", 1234, 1234, "y[k] = s / f->dVal[k]"),
    ("src/Linalg/Solve/Solve.cpp", 1452, 1455, "const int64_t nums = f->nnzL"),
    ("src/Linalg/Dense/DenseBlas.cpp", 71, 183, "XfDense_Symv"),
    ("src/Linalg/Dense/DenseFactor.cpp", 184, 435, "XfDense_LdltFactors"),
    ("src/Linalg/Dense/DenseQr.cpp", 260, 627, "XfDense_QrFactors"),
    ("src/Linalg/Dense/DenseTrans.cpp", 107, 410, "XfDense_Trsm"),
    ("src/Linalg/Eigen/Eigen.cpp", 2119, 2369, "XfEigen_AskReport"),
    ("src/Linalg/Eigen/EigenAsym.cpp", 1980, 1980, "XfEigenAsym_Solve"),
    ("src/Linalg/Eigen/EigenGeneral.cpp", 565, 915, "XfEigenGeneral_AskReport"),
    ("src/Linalg/Backend/Stub.cpp", 43, 43, "XF_NOT_IMPLEMENTED"),
    ("src/Linalg/Backend/Stub.cpp", 91, 91, "XF_NOT_IMPLEMENTED"),
    ("src/Linalg/Ordering/Ordering.cpp", 1909, 1909, "XF_NOT_IMPLEMENTED"),
    ("src/Linalg/Ordering/Ordering.cpp", 2261, 2261, "XfOrder_EstimateFill"),
    ("src/Linalg/Ordering/Ordering.cpp", 2273, 2273, "XF_NOT_IMPLEMENTED"),
    ("src/Linalg/Precond/PrecondRaw.cpp", 180, 180, "XF_NOT_IMPLEMENTED"),
    ("include/XF/Linalg/Sparse.h", 266, 271, "XF_DIRECT_LU"),
    ("include/XF/Linalg/Sparse.h", 271, 271, "XF_ITER_CG_HYPER"),
    ("include/XF/Linalg/Sparse.h", 391, 395, "factorNums"),
    ("include/XF/Linalg/Precond.h", 267, 276, "XF_PRECOND_NONE"),
    ("include/XF/Linalg/Precond.h", 272, 272, "XF_PRECOND_ILUB"),
    ("include/XF/Linalg/Precond.h", 275, 275, "XF_PRECOND_HM_AMG"),
    ("include/XF/Linalg/Iter.h", 132, 132, "XF_ITER_FALLBACK_PRECOND"),
    ("include/XF/Linalg/Ordering.h", 110, 117, "XF_ORDER_METIS"),
    ("tools/bench/BenchMain.cpp", 110, 139, "kSuites"),
    ("tools/bench/BenchMain.cpp", 161, 180, "MakeLap3D"),
    ("tools/bench/BenchMain.cpp", 184, 206, "MakeConvDiff3D"),
    ("tools/bench/BenchMain.cpp", 261, 261, "XF_PRECOND_IC"),
    ("tools/bench/BenchMain.cpp", 366, 377, "XfMat_CreatePattern"),
    ("tools/bench/BenchMain.cpp", 455, 456, "out->factorNums  = srep.factorNums"),
    ("tools/benchgate.py", 112, 125, "REQUIRED_META"),
    ("tools/benchgate.py", 128, 139, "ENV_FINGERPRINT_KEYS"),
    ("tools/benchgate.py", 154, 171, "FINGERPRINT_SUITE_KEYS"),
    ("tools/benchgate.py", 178, 190, "FINGERPRINT_META_KEYS"),
    ("tools/benchgate.py", 303, 316, "def fingerprint"),
    ("tools/benchgate.py", 815, 824, "SUITE_OUTPUT_KEYS"),
]


def main():
    cache = {}
    bad = []
    for rel, a, b, needle in CITES:
        path = os.path.join(ROOT, rel)
        if path not in cache:
            try:
                with open(path, "rb") as fh:
                    raw = fh.read()
                # ⚠ 只按 \n 切分（**与 `grep -n` / `sed -n` 的行号一致**）。
                #   Python 的 `splitlines()` 还会按 \x0b/\x0c/\x85/\u2028 等切分
                #   ⇒ 行号会比 grep -n 多/少 1 ⇒ 校验器自身失准。
                txt = raw.decode("utf-8", errors="replace").replace("\r\n", "\n")
                cache[path] = txt.split("\n")
            except OSError as exc:
                cache[path] = None
                print(f"READ-FAIL {rel}: {exc}")
                bad.append((rel, a, b, needle, "file unreadable"))
                continue
        lines = cache[path]
        if lines is None:
            continue
        if b > len(lines):
            bad.append((rel, a, b, needle, "range beyond EOF"))
            continue
        blob = "\n".join(lines[a - 1:b])
        if needle not in blob:
            bad.append((rel, a, b, needle, "substring not found in range"))

    total = len(CITES)
    if bad:
        print(f"CITE_CHECK: FAIL  {len(bad)}/{total} anchors mismatched")
        for rel, a, b, needle, why in bad:
            print(f"  MISS {rel}:{a}-{b}  want={needle!r}  ({why})")
        return 1
    print(f"CITE_CHECK: OK  {total}/{total} anchors verified")
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

### 6.3 校验结果（**实测原始输出**）

> ★ **本节是全文唯一的读数出处**：下面这段是**一次真实运行**的**原样输出**
> （命令见 §6.1）⇒ ⇒ 其它章节**只引用本节**、**不另写数字**。
> ⚠ **自指说明**：第 ③④ 两项的计数**包含本节自身** ⇒ ⇒ 下列计数是在
> **写入本节之后**的最终文件状态下测得的 ⇒ ⇒ 复核者照 §6.1 重跑应得到**同样的数**。
> ⚠ ★ **本节读数是「对交付时文件状态」的一次运行快照** ⇒ ⇒ 任何对本证据件或
> `docs/BENCH/flops-model.txt` 的**增删**（哪怕只改一个字）**都会改变它**
> ⇒ ⇒ **改动后必须重跑并回填 §6.3** ⇒ ⇒ 否则本节与文件状态**脱节**
> ⇒ ⇒ 复核者若发现数字对不上 ⇒ ⇒ **先确认自己跑的是同一份文件状态**
> ⇒ ⇒ 再判「是引用错了，还是读数过期了」。
>
> ⚠ ★ **唯一脚本来源**：本节与 §6.1 的校验**只有一份脚本** —— 就是 §6.2 里**内嵌**的
> 那段 `CITES`（由 §6.1 的抽取器从**本文件**抽出后运行）⇒ ⇒ `%TEMP%` 下的
> **独立副本**（`xf_flops_cite_check.py`）是**残留物** ⇒ ⇒ **已废弃、已删除**
> ⇒ ⇒ **不得**作为读数出处 ⇒ ⇒ 它报出的条数与本节**不同** ⇒ ⇒ 两者**不可混谈**。

复算命令：

```bash
wsl -e bash -lc 'bash /mnt/c/Users/徐成/AppData/Local/Temp/xf_flops_validate.sh'
```

原始输出：

```
===== ① 锚点逐条内容校验（从证据件抽取内嵌脚本后运行）=====
CITE_CHECK: OK  229/229 anchors verified
FLOPS_MODEL_CHECK_RC_CITE=0
===== ② 引用覆盖不变式（模型文件的每条引用都有内容断言）=====
COVERAGE_CHECK: 118 distinct model-file citations; 229 anchor assertions
COVERAGE_CHECK: OK  every model-file citation has a content assertion
FLOPS_MODEL_CHECK_RC_COV=0
===== ③ 全引用可解析性扫描 =====
REFS_SCAN: 210 path:line references found, 141 distinct
REFS_SCAN: OK  every path:line reference resolves
FLOPS_MODEL_CHECK_RC_SCAN=0
===== ④ 章节交叉引用扫描 =====
XREF_SCAN: 223 section references, 79 heading tokens, 2 files
XREF_SCAN: OK  every section reference resolves
FLOPS_MODEL_CHECK_RC_XREF=0
===== ⑤ 机器可读头校验 =====
HEADER_CHECK: 18 key=value entries, 18 distinct keys
HEADER_CHECK: last key=value at line 40; '# ---' terminator at line 49; first '## ' heading at line 51
HEADER_CHECK: OK  machine-readable header is well-formed
  model.version = 1.0.0
  model.status = draft
  model.file = docs/BENCH/flops-model.txt
  model.scope = sparse
  model.kernel_commit = 181bc9796a8decf12c23d09299381b8f27fb6807
  model.kernel_sources = src/Linalg/{Sparse,Oper,Iter,Precond,Solve}/*.cpp
  model.kernel_anchor = file:line
  model.unit = flop
  model.mul_add = 2
  model.mul = 1
  model.add = 1
  model.div = 1
  model.sqrt = 1
  model.cmp = 0
  model.mov = 0
  model.invalidation = 本文件任一条改动 ⇒ （定版后）model.version 必须递增 ⇒ 基线作废重采
  model.boundary = 只用于同内核跨版本相对比较；禁止与硬件计数器或稠密 GFLOPS 混谈
  model.verification = derived-from-source
FLOPS_MODEL_CHECK_RC_HEADER=0
```

⇒ ⇒ 五项检查的 `rc` **全部为 0** ⇒ ⇒ 逐项含义：

| # | 检查 | 结论 |
|---|---|---|
| ① | 锚点逐条内容校验 | 全部锚点**逐条命中**（条数见上） |
| ② | 引用覆盖不变式 | 模型文件的**每一条** `路径:行` 引用**都有**对应的内容断言 ⇒ ⇒ **无「引用了但没断言」的缺口** |
| ③ | 全引用可解析性扫描 | 两个交付文件里全部 `路径:行` 引用**可解析**（文件存在 + 行号在 EOF 之内 + 区间非空） |
| ④ | 章节交叉引用扫描 | 全部 `§N` / `§N.M` / `§2.A1` **指向真实存在的章节标题** ⇒ ⇒ **无悬空交叉引用** |
| ⑤ | 机器可读头校验 | `key = value` 格式良好、**键唯一**、**值非空**、必需键齐全 ⇒ ⇒ 门禁脚本可直读 |

⚠ **提交锚点的有效性**（实测）：模型头 `model.kernel_commit` 锚定的提交是
`181bc9796a8decf12c23d09299381b8f27fb6807`；本项引用的全部源码路径
（`src/Linalg`、`include/XF/Linalg`、`tools/bench`、`tools/benchgate.py`）在
**该提交与当前 `HEAD` 之间、以及与当前工作树之间均无差异** ⇒ ⇒
**实测命令**（输出为空即「逐字一致」）：

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && git diff --stat 181bc97 -- src/Linalg include/XF/Linalg tools/bench tools/benchgate.py'
```

⇒ ⇒ 空输出 ⇒ ⇒ 锚点**不会**因他人并发提交而漂移。

⚠ **「锚点全部命中」证明的是什么、不是什么**：
它证明的是「**本文件的每条引用与源码逐字对应**」⇒ ⇒
**不**证明「公式与实际执行的浮点运算次数一致」⇒ ⇒ 后者**未实测**
（见 §7.1）⇒ ⇒ 本模型仍是 `model.status = draft`。

### 6.4 ★ 校验过程中发现的四个「量具坑」（值得记）

> ⚠ **本节讲的是「量具（校验器）自己出错」的四次实例** ⇒ ⇒
> 结论一律是**先怀疑量具** ⇒ ⇒ 四次的根因、处置、复现命令都在下面。

#### 6.4.1 坑 ①：行号口径 —— Python `splitlines()` ≠ `grep -n`

首轮校验有 **3/170** 条失配 ⇒ ⇒ 追查后发现**不是**引用错，而是**校验器自己的行号
口径**与 `grep -n` 不一致：

- `src/Linalg/Ordering/Ordering.cpp` 内含 **1 个 `\x0b`（垂直制表符）**
  （在 `XfArena_Calloc` 的注释里）⇒ ⇒ Python 的 `splitlines()` 会**在它那里多切一行**
  ⇒ ⇒ 之后的行号全部**偏移 1** ⇒ ⇒ 校验器报「失配」，而 `grep -n` / `sed -n` 下的
  引用**是对的**。
- `include/XF/Linalg/Iter.h` 的 `XF_ITER_FALLBACK_PRECOND` **实际在第 132 行**
  （首轮引用写成 131）⇒ ⇒ **这一条是真的引用错了**，已改正。

⇒ ⇒ **教训（可复用到本仓其它「文件:行」类证据）**：
**行号引用一律以 `grep -n` / `sed -n` 为准**，且**校验器必须自己按 `\n` 切分**，
不能用 `splitlines()` ⇒ ⇒ 否则会造出「假缺陷」。

#### 6.4.2 坑 ②：第二轮查出的 3 处真引用错

第二轮（补充锚点 + 全引用可解析性扫描）查出 **3 处真引用错**（已在交付文件改正）：

| 位置 | 原写 | 改正为 | 性质 |
|---|---|---|---|
| ILU 对称模式的分流分支 | `src/Linalg/Precond/Precond.cpp:4374-4377` | `src/Linalg/Precond/Precond.cpp:4395` | 4374 是 `case XF_PRECOND_ILU0:`，**分流点在 4395** |
| `u_k` 的定义处 | `src/Linalg/Solve/Solve.cpp:456` | `src/Linalg/Solve/Solve.cpp:456-457` | `rk.cols[t]` 在 457 |
| `Norm2` 里的 `std::sqrt` | `src/Linalg/Iter/Iter.cpp:115` | `src/Linalg/Iter/Iter.cpp:125` | 115 是 `Norm2` 的**声明注释**，`sqrt` 在 125 |

⇒ ⇒ **两轮共查出 4 处真引用错 + 1 处「校验器量具坑」** ⇒ ⇒ **结论**：
「文件:行」这类引用**必须**逐条自动校验，**人读**会漏。

#### 6.4.3 ★★ 坑 ③（**验收意见的核心**）：锚点条数 174 vs 175 —— 根因在**校验器自己**

**现象**：验收方在本文件 §6.2 的**内嵌**脚本上跑出 **174/174**，而首版 §6.3 正文写的是
**175/175** ⇒ ⇒ 两个数字对不上，且**谁都复现不出**对方那个 ⇒ ⇒ 属「不可复现」缺陷。

**根因（已查实）**：首版的锚点清单**存在两份** ——
① 本文件 §6.2 内嵌的 `CITES`；
② `%TEMP%` 下一份**独立**校验脚本里**另抄**的 `CITES`。
两份**靠手工同步** ⇒ ⇒ 独立脚本里那条
`("src/Linalg/Precond/Precond.cpp", 451, 451, "SelectFills")`
**重复登记了两次** ⇒ ⇒
- 独立脚本**实际唯一断言 = 174 条**，而它的**计数打印按 175 走** ⇒ ⇒ 打印出 `174/174`；
- 内嵌脚本**没有那条重复** ⇒ ⇒ 它自己**没有**少断言。

⇒ ⇒ **结论（必须分清两件事）**：
**首版的锚点内容无误**（逐条内容校验全命中，**没有**任何一条引用本身是错的）；
**错的是「条数口径」与「双份维护」** ⇒ ⇒ 174 与 175 之差**全部**来自那一条重复登记。

**根治措施（本轮已做，三条）**：
1. **锚点清单只剩一份** —— 就是本文件 §6.2 内嵌的那段 `CITES`；
   独立校验脚本改为**从本文件抽取后运行**（§6.1 的抽取器）⇒ ⇒
   「内嵌 vs 独立」**结构上不可能**再漂移。
2. **新增「引用覆盖不变式」**（§6.1 第 ② 项）：模型文件里**每一条** `路径:行` 引用
   都必须被 `CITES` 的一条断言**覆盖**（区间相交）⇒ ⇒ 「引用了但没断言」= 缺口
   ⇒ ⇒ 174/175 这类「条数对不上」正是在这个缺口里生的。
3. **条数一律由脚本自己打印**，正文**不再手写**（见 §6.4.4）。

⇒ ⇒ **教训（可复用到本仓其它「计数」类证据）**：
**计数必须由量具自己打印**，**不得**在正文里手写；**同一份清单不得**存在两份副本。

#### 6.4.4 坑 ④：正文复述读数 = 必然漂移

首版正文多处复述校验读数（「175 条主锚点 + 41 条补充锚点」「153 处 `路径:行`」
「103 处章节交叉引用」「17 个 `key=value`」）⇒ ⇒ 这些数字与 §6.3 的原始输出**重复**
⇒ ⇒ 一旦改动就**必然**对不上 ⇒ ⇒ 漂移源。

**处置**：这些数字**全部下沉**到 §6.3 的原始输出块；§6.1 及全文各处改为**指向 §6.3**、
**不另写数字**（§6.1 的总则）⇒ ⇒ 「一个数只留一处」。

#### 6.4.5 手工复核命令（**本轮逐条重跑，原样输出**）

```bash
wsl -e bash -lc 'bash /mnt/c/Users/徐成/AppData/Local/Temp/xf_flops_manual_recheck.sh'
```

实测输出：

```
--- (a) Ordering.cpp 里 XF_NOT_IMPLEMENTED 的行号 ---
1909:        return XF_NOT_IMPLEMENTED;
2273:        return XF_NOT_IMPLEMENTED;
--- (b) Iter.h 第 131/132 行（XF_ITER_FALLBACK_PRECOND 在 132）---
    XF_ITER_FALLBACK_NONE    = 0,  ///< 未发生降级（**0.1.0 的唯一取值**：本族不静默降级）
    XF_ITER_FALLBACK_PRECOND = 1   ///< 预条件器在迭代路径上失效 ⇒ 退回无预条件运行
--- (c) Precond.cpp 的 4374 / 4395 / 4404-4406 ---
    case XF_PRECOND_ILU0:
        if (p->symMode != 0) {
    default:
        /* 未落地的族（ILUB / HM_AMG）与越界值：明确拒绝，绝不退回别的族*/
        return XF_NOT_IMPLEMENTED;
--- (d) Precond.cpp 第 1377 行（AmgLevel::nnz 的容量口径注释）---
    int64_t  nnz = 0;          ///< 本层非零元数（**分配容量口径**）
--- (e) Iter.cpp 第 565 / 622 行（PCG 的两次标量除法）---
        const double alpha = rhoOld / pq;
        const double beta = rhoNew / rhoOld;
--- (f) IterKrylov.cpp 第 397 / 415 行（GMRES 的两次 Norm2）---
            st = Norm2(w, n, &wnormBefore);
            st = Norm2(w, n, &hnext);
--- (g) IterKrylov.cpp 第 621 / 662 / 730 行（BiCGSTAB 的三处标量除法）---
            beta = (rho / rhoPrev) * (alpha / omega);
        alpha = rho / rhv;
        omega = ts / tt;
--- (h) Precond.cpp 第 2906 / 2925 行（AMG 的 x[i] += r[i]）---
            x[i] += r[i];
            x[i] += r[i];
--- (i) Precond.cpp 第 2914 / 2915 行（粗层校正前的残差 SpMV）---
        XfCsr_SpMVRaw(L->rowPtr, L->colIdx, L->val, L->n, x, r, -1.0, 1.0);
        AmgCoarseCorrect(st, level, r, x);
--- (j) IterKrylov.cpp 第 628 行（BiCGSTAB 的 p 更新）---
            p[i] = r[i] + beta * (p[i] - omega * v[i]);
```

⇒ ⇒ (e)–(j) 即 §9 表格里 F1 / F2 / F3 / F4 / F5 / F7 / F8 的**判定依据**，
逐条**当场可复核**。

### 6.5 其它复算入口
| 想复算 | 命令 |
|---|---|
| 基线现状（14 套件 · 首份基线） | `wsl -e bash -lc "cd /mnt/e/MiniMax/XF && head -30 docs/BENCH/current-bench.txt"` |
| 门禁的字段口径（`REQUIRED_META` / 指纹域 / 套件输出键） | `wsl -e bash -lc "cd /mnt/e/MiniMax/XF && sed -n '112,190p;815,824p' tools/benchgate.py"` |
| 基准套件清单（接入建议的采集点） | `wsl -e bash -lc "cd /mnt/e/MiniMax/XF && sed -n '110,139p' tools/bench/BenchMain.cpp"` |
| 复采基线（**改模型后**才需要） | `wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/benchgate.py --accept --build-dir build/release --tier all"` |

### 6.6 仓内既有门禁的复跑结果（**实测**）

本项只新增两个 `docs/` 下的文件（**未动** `src/**`、`include/**`、`tests/**`、
`tools/**`、`docs/BENCH/current-bench.txt`、`txt/XF/**`）⇒ ⇒ 复跑仓内既有门禁确认
**没有引入回退**：

| 门禁 | 命令 | 实测结果 |
|---|---|---|
| G3 静态检查 | `python3 tools/lint.py --root .` | **rc=0** · 扫描 252 文件 · 发现 0 处 |
| 盒式头检查 | `python3 tools/plancheck.py --root .` | **rc=0** · 扫描 213 文件 · 发现 0 处 |
| 队列自身完整性 | `python3 tools/dispatch.py --check` | **rc=0** · 队列 291 项 · `blocked=4 done=254 in-flight=4 ready=29` · 队列校验通过 |
| 跨文档锚点普查 | `python3 tools/xref_anchor.py --root .` | **rc=0**（**只登记不判红**档）· **内容**判红集合 = ∅ · 本批范围命中 = 0 处 |

⚠ **门禁读数的时效性**：上表是在**本轮返修完成后**、**当前工作树**上实测的
（队列项数会随他人推进而变 ⇒ ⇒ 复跑时以**当时**的输出为准）。

⚠ **未跑 `tools/depscan.py`**：该门禁实测耗时 ~475 s，且本项**未改任何
`src/` / `include/` 文件** ⇒ ⇒ 依赖方向、目录扇出、include↔src 镜像**不可能**因本项
变化 ⇒ ⇒ 未跑（**如实说明**：不是「跑过」，是「无需跑」）。

⚠ **受保护文件的未改动核实**（实测）：

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && git diff --stat -- tools/benchgate.py tools/bench/BenchMain.cpp docs/BENCH/current-bench.txt src/Linalg include/XF/Linalg tests txt/XF'
```

⇒ ⇒ **空输出** ⇒ ⇒ 本项**未**触碰任何受保护路径；
本项的两个交付文件在 `git status` 里为 **`??`（未跟踪）** ⇒ ⇒ **未 `git add`、
未 `git commit`**（按写面纪律）。

⚠ **两个交付文件的编码**：均为 **UTF-8 无 BOM**（实测首三字节 ≠ `EF BB BF`）
⇒ ⇒ 门禁脚本与 `git diff` 不会因 BOM 产生首行噪声。

---

## 7. 存疑项 / 未实测项（**诚实清单**）

### 7.1 ★ 最大的存疑：**公式全部未实测**

| 项 | 状态 |
|---|---|
| **全部 21 项算子公式** | **未实测** —— 由源码循环推导；**未在任何套件上跑过校验** |
| 模型头 `model.verification = derived-from-source` | 如实标注 |

⇒ ⇒ **首次实测校验的建议做法**（属下一项，不在本项写面）：
在 `BenchMain.cpp` 里加一个**只读**的 FLOPs 估算函数，用
**「插桩计数」**（在关键循环里累加一个计数器）对账 ⇒ ⇒ 派生量必须与插桩读数
**逐位相同**才算模型正确 ⇒ ⇒ 不相同 ⇒ **改模型**，不是改插桩。

### 7.2 逐条存疑

| # | 存疑项 | 性质 | 影响 |
|---|---|---|---|
| 1 | `std::hypot` 的**内部实现未公开** ⇒ GMRES 的 `flops_givens(k)` 只能记 `O(k)` + 1 次 SQRT | **未实测** | GMRES 总量的 `O(k²)` 小项不精确 ⇒ 影响小（相对 `O(n)` 主项可忽略） |
| 2 | `Norm2` 的 `std::sqrt` 是否被编译器常量折叠 | **未实测** | 影响可忽略 |
| 3 | `n_check`（PCG / BiCGSTAB 的真残差复核次数） | **未实测** | ⇒ 模型**保留该参数**，不写成定值 |
| 4 | 直解数值阶段的 `m_k` / `u_k` 逐列值 | **未实测**（需真跑分解） | ⇒ 模型**参数化保留**；`factor_nums` 仍是并列必报项 |
| 5 | AMG 的层数 / 每层 `nnz_L` / `P_L` | **未实测**（依赖具体矩阵与 SA 聚合） | ⇒ 模型**逐层参数化**；报读数须带层级签名 |
| 6 | AMG **FGMRES** 路径（`amgGMRESDepth > 0`） | **未覆盖**（真实内核，模型未给公式） | ⇒ 用到该选项的套件**不得**报本模型的 FLOPs |
| 7 | 粗层 Cholesky 的**缺元查找**是 `O(m·nnz)` 的**比较**扫描（`src/Linalg/Precond/Precond.cpp:2747-2752`） | **0 flops**，但**访存/比较量可能不小** | ⇒ 粗层很大时该扫描可能是**时间**热点 ⇒ 建议在实测校验时单列 |
| 8 | `factor_nums` 是 **int32**，3D 直解可溢出（`include/XF/Linalg/Sparse.h:391-395`） | **已知的契约陷阱** | ⇒ 模型 §3.2 要求显式标注溢出；§7.3 的建议判据须先判溢出 |
| 9 | `factor_nums` **只含 L**（不含 LU 族的 U） | 口径事实 | ⇒ 一般算子族必须**额外**报 U 的规模 |
| 10 | 「模型版本」在门禁里**加到 `FINGERPRINT_META_KEYS` 还是别处** | **待负责人裁定** | 本项只出建议（模型 §7.1） |
| 11 | 「模型版本变了」的处置档位命名（`MODEL_CHANGED`） | **待负责人裁定** | 建议与现有 `ENV_CHANGED` 同档（**不判定**） |
| 12 | `docs/DEFECTS/evidence/README.md` 的**登记**（本目录的检索入口） | **超出本项写面** | ⇒ **须由负责人补登记** |
| 13 | `17 篇` 的 A-202 行**何时由负责人勾销** | 超出本项写面（`txt/XF/**`） | ⇒ 本项只提供清偿条件的达成物（文件入库 + 版本化） |
| 14 | **稠密族**（`XfDense_*`）是否需要独立模型 | **未裁定** | ⇒ 本模型**明确不覆盖**并写明原因 |
| 15 | IC 构造的**幸存三元组数 `T`**（模型 §2.D5 新增的输入量） | **未实测**（需真跑一次 `FactorIc`）· **口径事实**：`T` **不可由 `n` / `nnzL_s` 推出** | ⇒ 模型 §2.D5 已写明「报 IC 构造的 FLOPs **必须同时报 `T`**」⇒ ⇒ 模型 §7.1 的建议字段集已补该字段（**建议面** · **不改** `tools/benchgate.py`）⇒ ⇒ **采集与报出方式待落地** |

### 7.3 本项**没有**验证的部分（**逐条列明**）

| 没验证 | 说明 |
|---|---|
| **公式的数值正确性** | 未跑过任何插桩对账 ⇒ ⇒ 只验证了「公式与源码循环**一致**」，没验证「公式与**实际执行的浮点运算次数**一致」 |
| **基线格式的兼容性** | 本项**没改** `tools/benchgate.py` ⇒ ⇒ §7 的接入建议**未经实现验证** ⇒ ⇒ 落地时须**先只报不判**、观察一轮再考虑加判据 |
| **模型与 `17 篇` 的措辞一致性** | 只核对了 `§4.6`（`:230-236`）、`§4.7`（`:238-240`）、`§5.1`（`:246-258`）、`§5.3`（`:270-276`）与 A-202 行（`:567`）⇒ ⇒ **未通读全篇**（本仓纪律：不得通读） |
| **环境指纹与模型的交互** | 只核对了 `tools/benchgate.py` 的 `ENV_FINGERPRINT_KEYS`（`:128-139`）、`FINGERPRINT_META_KEYS`（`:178-190`）、`fingerprint()`（`:303-316`）⇒ ⇒ 未跑 `--fingerprint` 验证「加字段后指纹确实变」 |
| **AMG 的 FGMRES 路径** | 明确未覆盖 |

---

## 8. 变更记录

| 版本 | 日期 | 变更 | 影响 |
|---|---|---|---|
| rev1 | 2026-10-23 | **首版**：模型 v1.0.0 落地（口径 1 项 + 21 项算子公式 + 填充并列报法 + 使用边界 + 可比性三元组 + 覆盖清单 21 覆盖 / 13 未覆盖 + G6 接入建议）；170 条锚点自动校验全部命中 | **不**使既有基线失效（`meta.regression_baseline = false`）⇒ **本项不重采基线** |
| rev1 | 2026-10-23 | 校验中发现 `include/XF/Linalg/Iter.h` 的引用行号错（131 → **132**），已改正；并发现 `Ordering.cpp` 含 `\x0b` ⇒ 校验器行号口径须与 `grep -n` 一致 | 引用修正 1 处；校验方法修正 1 处 |
| rev1 | 2026-10-23 | **第二轮**（补充锚点 + 全引用可解析性扫描）又查出 **3 处真引用错**并改正：`Precond.cpp:4374-4377 → :4395`（ILU 对称模式分流点）· `Solve.cpp:456 → :456-457` · `Iter.cpp:115 → :125` | 引用修正 3 处 |
| rev1 | 2026-10-23 | **口径修正 1 处**：`XF_PRECOND_ILUB` / `XF_PRECOND_HM_AMG` 的未实现原因，原写「落入施加接缝的 default 分支」，实为**构造期即拒绝**（`Precond.cpp:3672`）⇒ 已改正 | 覆盖清单表述修正 1 处（**不影响**公式） |
| rev2 | 2026-10-23 | ★ **返修轮**（首版验收 FAIL 后）：按 §9 对照表逐条改正 —— **公式 6 处**：PCG 每轮**常数项** 1 → 3（补两次标量除法）· GMRES 补第 2 次 `Norm2`（`n` 系数 `4k+8 → 4k+10`）· BiCGSTAB `27n+3 → 28n+8`（首轮 `+5`）且 `p` 更新 `3n → 4n` · AMG 平滑步 `4·nnz_L+6·n_L → 4·nnz_L+4·n_L`（对称层特化）· AMG `x[i] += r[i]` `2·n_L → n_L` · AMG 补**粗层校正前的残差 SpMV**（首版整块漏计） | **模型公式 6 处改动** ⇒ ⇒ FLOPs 口径变 ⇒ ⇒ **定版后基线必须重采**（本模型**尚未定版** ⇒ 尚未产生需作废的读数） |
| rev2 | 2026-10-23 | **引用修正 6 处**：`Precond.cpp:4374`（曾被当作 default 分支）→ 改指 `:3672`（构造期即拒）与 `:4404-4406`（真 default 分支）· **5 处裸文件名**（`DenseFactor` / `DenseQr` / `DenseTrans` / `EigenAsym` / `EigenGeneral`）补全为全路径 | 引用修正 6 处 |
| rev2 | 2026-10-23 | **口径修正 1 处**：§1.1 的 MUL 行补「嵌套表达式**也算**」、DIV 行补「**标量除法同样记 1**」，并新增「口径适用面」三点 | 口径表述**收紧**（**不放宽**判据） |
| rev2 | 2026-10-23 | ★ **结构性修正**：锚点清单**单一事实源**（清单只留 §6.2 内嵌一份，独立脚本改为**抽取后运行**）· 新增**引用覆盖不变式**检查 · 机器可读头新增 `model.status = draft`（表达**未定版**）· 全文读数**下沉到 §6.3 一处** · 新增 **§9** 验收对照表 | 消除「清单双份」「计数手写」「读数多处」三类漂移源 |
| rev3 | 2026-10-24 | ★ **本轮返修（一次独立核验的 5 条缺陷）**：① **IC 构造**（模型 §2.D5）由「每下三角项固定 7 flop」改为 **`4·nnzL_s + 3·T + n`**（`T` = 幸存三元组数，定义见模型 §0.1）—— 旧式假设「每项恰 1 个 `k` 且必幸存」**不成立** ⇒ 稀疏矩阵上**高估** / 稠密下三角上**低估** ⇒ **既非上界也非下界**（依据：`src/Linalg/Precond/Precond.cpp:976-988` 的 `continue` 模式过滤 + `:987`/`:992`/`:996`/`:1013`）；② **模型 §3.1 的 PCG 每轮成本**回灌为 `2·nnz_exp + 13n + 3`（与模型 §2.C1 自洽）；③ **§6.3 的读数按改完后的文件状态重跑并回填**（本轮漂移的根因 = §9.4 的 X3 同类）；④ **孤儿脚本** `%TEMP%/xf_flops_cite_check.py` **已废弃并删除**（它不在 §6.1 的调用链上） | ⚠ **模型 `model.version` 未递增**（模型仍 `draft` · **未定版** ⇒ 尚未由本模型产出过任何 FLOPs 读数 ⇒ **无可作废者** ⇒ **不触发重采**）；⚠ 本轮**未**改动 §4 的任何代入算例数字（§4 用的是 **IC 施加**（模型 §2.D2）· 公式未变） |

| rev4 | 2026-10-24 | ★ **本轮返修（负责人裁定后的第 2 轮）**：① **§9.1 的 F1 行「改前」列恢复逐字原文**（含作废字面量）—— §9.0 的「写法约定」相应改为「**逐字列优先** · 算术拆分另记注记」；② **§7.2 新增第 15 条存疑项**（`T` 未实测 + 不可由 `n` / `nnzL_s` 推出）；③ **模型 §7.1 的建议字段集新增 `T`**（建议面 · 不改 `tools/benchgate.py`） | ⚠ **本轮 §6.3 的读数已按改完后的文件状态重跑并回填**（**读数已变** ⇒ 见 §6.3）⇒ ⇒ 模型 `model.version` **仍未递增**（仍 `draft` ⇒ 无可作废读数 ⇒ **不重采**） |
| rev5 | 2026-10-24 | ★ **负责人补录**：§9.1 对照表新增 **F10**（独立核验发现的 **IC 构造公式**缺陷）——首轮验收意见（F1–F9）只覆盖 PCG / GMRES / BiCGSTAB / AMG 族，**未含 IC 构造** ⇒ ⇒ 改后态的「`4·nnzL_s + 3·T + n`」虽在模型 §2.D5 与本文件 §8 留痕，但**首版作废字面量 `flops = 7·nnzL_s + n` 全仓 0 命中**⇒ ⇒ 对照表**不可逐字比对** ⇒ ⇒ 按「逐字列优先」补 F10 行（**位置在证据面 ⇒ 不影响『模型 0 命中』判据**）| ⚠ 本行是**纯补录**（不改任何公式、不改 §6.3 读数口径） |
⇒ ⚠ **后续每次模型改动（公式变 / 口径变 / 覆盖范围变）** ⇒ ⇒
① （**定版后**）`model.version` 递增 ② 本文件的变更记录**新增一行**（历史行不改写）
③ **基线作废重采**（模型 §8 / §7.5）。
⇒ ⚠ **本模型当前 `model.status = draft`** ⇒ ⇒ **尚未定版** ⇒ ⇒
在复验通过并定版前，**不得**用本模型给套件报 FLOPs 读数、**不得**据此重采基线。

---

## 9. ★ 验收意见 → 修正 → 源码依据 对照表（v1.0.0 返修轮）

### 9.0 本表的取证口径

- 本表覆盖首版验收报告的**全部**意见（公式类 / 引用错类 / 自相矛盾类 / 不可复现类）。
- 「改前」列 = **首版提交件的逐字原文**；「改后」列 = 现稿 `docs/BENCH/flops-model.txt`。
- ⚠ **首版未入库**（本项按写面纪律**不执行** `git add` / `git commit`）⇒ ⇒
  **没有可 `git diff` 的首版** ⇒ ⇒ 故「改前」列在此**逐字引录**，使本表**自足**：
  复核者**只需**按「源码依据」列重新推导，**不必**依赖首版文件。
- 「源码依据」列的每一条都是**可 `grep -n` 复核**的 `路径:行` ⇒ ⇒
  判定**不依赖**本作者的自述。
- ★ **「改前」列 = 逐字原文**（**含已被更正取代的旧式公式字面量**）⇒ ⇒ 这正是**对照表的用途**：
  「改前 / 改后**逐字可比对**」⇒ ⇒ 本表是**取证对比表**，**不是判据** ⇒ ⇒ 表内出现作废字面量
  （例：PCG 的旧式系数）**属正常** ⇒ ⇒ 与「队列 notes 里保留缺陷记录原文」**同族** ⇒ ⇒
  **不得**为「全文清零」而改写本列 ⇒ ⇒ **逐字列优先**。
- ★ **旧式的算术拆分另记为注记**（见 §9.1 表后的注）⇒ ⇒ 逐字列与算术拆分**并存**：
  逐字列供**逐字比对**，算术拆分供**核对「究竟少了几 flop」** ⇒ ⇒ 两者**互不取代**。
- ★ 本表**不**复述 §6.3 的校验读数 ⇒ ⇒ 那些数字**只有 §6.3 一处**（见 §6.1 的总则）。

### 9.1 公式类意见（验收 §一）

| # | 验收意见 | 处置 | 改前（首版逐字） | 改后（现稿） | 源码依据（可 grep） |
|---|---|---|---|---|---|
| F1 | PCG 漏算两次标量除法 ⇒ `13n+1` 偏小 | **已改** | `⇒ 向量部分 12n + 1，加 SpMV 的 2·nnz_exp + n ⇒ 2·nnz_exp + 13n + 1`；总式 `flops_PCG = iters·(2·nnz_exp + 13n + 1) + …` | 单次迭代 `2·nnz_exp + 13n + 3`；总式同处替换 | `src/Linalg/Iter/Iter.cpp:565` `const double alpha = rhoOld / pq;`（1 DIV）· `src/Linalg/Iter/Iter.cpp:622` `const double beta = rhoNew / rhoOld;`（1 DIV） |
| F2 | GMRES 漏算第 2 次 `Norm2` | **已改** | `flops_arnoldi(k) = 2·nnz_exp + n + (2n + 1) + 4n·(k+1) + n + flops_givens(k) + flops_prec`（⇒ `n` 系数 `4k+8`） | `flops_arnoldi(k) = 2·nnz_exp + (4k + 10)·n + 6k + 9 + flops_prec`（⇒ `n` 系数 `4k+10`） | `src/Linalg/Iter/IterKrylov.cpp:397` `Norm2(w, n, &wnormBefore);`（`2n+1`）· `:415` `Norm2(w, n, &hnext);`（`2n+1`）⇒ **两次独立范数** |
| F3 | BiCGSTAB 的 `p` 更新少记 `1n` | **已改** | `p = r + β·(p − ω·v)`：`3n` —— `:628-629` | `p = r + β·(p − ω·v)`：**`4n`** | `src/Linalg/Iter/IterKrylov.cpp:628` `p[i] = r[i] + beta * (p[i] - omega * v[i]);` ⇒ 逐元素 4 次：`ω*v[i]` · `p[i]-(…)` · `β*(…)` · `r[i]+(…)` |
| F4 | BiCGSTAB 漏算三处标量除法 ⇒ `27n+3` 偏小 | **已改** | `flops_iter = 4·nnz_exp + 27·n + 3`；`⇒ n 系数 2 + 2·6 + 3 + 2 + 4 + 2 = 27` | 单次迭代 `4·nnz_exp + 28·n + 8`（`iter > 1`）/ `4·nnz_exp + 28·n + 5`（`iter = 1`）；`n` 系数 28、常数项 8（首轮 5） | `src/Linalg/Iter/IterKrylov.cpp:621` `beta = (rho / rhoPrev) * (alpha / omega);` ⇒ **3**（2 DIV + 1 MUL；**仅 `iter > 1`**，守卫在 `:617`）· `:662` `alpha = rho / rhv;` ⇒ 1 · `:730` `omega = ts / tt;` ⇒ 1 |
| F5 | AMG 平滑步的 `x[i] += r[i]` 被当成 axpy | **已改** | `+ 1 次累加（2·n_L —— src/Linalg/Precond/Precond.cpp:2906）` | `1 次累加 x[i] += r[i]`：**`n_L`**（1 ADD/元素） | `src/Linalg/Precond/Precond.cpp:2906` 与 `:2925` 字面均为 `x[i] += r[i];`（**无乘号**）⇒ 1 ADD |
| F6 | AMG 平滑步公式与其三分量之和不自洽 | **已改** | `⇒ 每平滑步 4·nnz_L + 6·n_L`（其三分量实和 = `(2nnz+3n)+(2(nnz−n)+2n)+2n` = **`4·nnz_L + 5·n_L`**） | 通用式 `2·nnz_L + 2·(SGS_L + SGS_U) + 6·n_L`；对称层特化 **`S_L = 4·nnz_L + 4·n_L`** | `SGS_L + SGS_U = nnz_L − n_L` **只在层矩阵对称时成立** ⇒ ⇒ 通用式保留两参数、特化式由通用式代入 ⇒ 两者不再互相矛盾 |
| F7 | AMG 漏算粗层校正前的残差 SpMV | **已改**（**首版自查未察觉，超出意见列表**） | `flops_amg_cycle(L) = (ν₁+ν₂)·(4·nnz_L + 6·n_L) + cyc·(4·P_L + flops_amg_cycle(L+1))` | `flops_amg_cycle(L) = (ν₁+ν₂)·S_L + cyc·(R_L + 4·P_L + flops_amg_cycle(L+1))`，`R_L = 2·nnz_L + 3·n_L` | `src/Linalg/Precond/Precond.cpp:2914` 残差 SpMV（`r = b − A·x`）；`:2915` 才是 `AmgCoarseCorrect` ⇒ 首版**整块漏掉** |
| F8 | `nnz_L` 以 `AmgLevel::nnz` 为代理不严谨 | **已改**（**既改定义，又加禁令**） | 记号表：`n_L / nnz_L` = AMG 某层的阶数 / 非零元数，证据 `src/Linalg/Precond/Precond.cpp:1375-1390` | `nnz_L` 定义为 **`rowPtr[n_L]`**（实际遍历项数）；并**明令禁止**用 `AmgLevel::nnz` 作代理 | `src/Linalg/Precond/Precond.cpp:1377` `int64_t nnz = 0; ///< 本层非零元数（**分配容量口径**）` ⇒ 容量 ≥ 实际 ⇒ 会**高估**；三处赋值点 `:3068` / `:3109` / `:2649` 当前恰等于 `rowPtr[n_L]` ⇒ **是实现事实，不是契约** |
| F9 | 计数口径未覆盖「标量除法」与「嵌套乘法」 | **已改**（口径层面） | §1.1 的 MUL 行无「嵌套」说明；DIV 行无「标量除法」说明 | §1.1 的 MUL 行加「**嵌在更大表达式里也一样只记 1**」；DIV 行加「**标量除法同样记 1**」；并新增「口径适用面」三点 | 与 F1 / F4 同源：`Iter.cpp:565`、`:622`、`IterKrylov.cpp:621`、`:662`、`:730` |
| F10 | **IC 构造公式的「每项恰 1 个 `k`」假设不成立**（独立核验发现 · 非首轮意见） | **已改** | `flops = 7·nnzL_s + n`（首版逐字：每下三角项固定 7 flop = 3 + 1 DIV + 3） | `flops = 4·nnzL_s + 3·T + n`（`T` = **幸存三元组数**，定义见模型 §0.1） | `src/Linalg/Precond/Precond.cpp:976`（内层循环扫 **row `j` 的整个严格下三角段** ⇒ 候选 `k` 个数**不是 1**）· `:984-986`（`continue` 模式过滤 ⇒ 只让**幸存三元组**执行 `s -=`）· `:987`（3 flops）· `:992`（1 DIV）· `:996`（3）· `:1013`（1）⇒ ⇒ **首版假设不成立** ⇒ 稀疏矩阵上**高估** / 稠密下三角上**低估** ⇒ **既非上界也非下界** |

> ★ **F1 的算术拆分注记**（**附加** · **不取代**上表的逐字「改前」列）：
> 首版每轮成本的算术拆分 = 向量部分 `12n + 1` ＋ SpMV 的 `2·nnz_exp + n`
> ⇒ ⇒ `2·nnz_exp + 13n + 1`（**每轮的常数项 = 1**）；总式 `flops_PCG = iters·(2·nnz_exp + 13n + 1) + …`
> ⇒ ⇒ **少的正是两次标量除法**（每轮 **2 flop** ⇒ 全式少 `2·iters`）
> ⇒ ⇒ 依据：`src/Linalg/Iter/Iter.cpp:565` 与 `:622` 各一次 DIV（§1.1「DIV = 1」）。

### 9.2 引用错类意见（验收 §二）

| # | 验收意见 | 处置 | 改前 | 改后 | 源码依据 |
|---|---|---|---|---|---|
| R1 | `Precond.cpp:4374` 被当作 default 分支引用 | **已改** | 覆盖表：`src/Linalg/Precond/Precond.cpp:4374`（default 在其后） | 覆盖表改为 `src/Linalg/Precond/Precond.cpp:3672`（**构造期即拒**）；§6.3 补充说明写明 default 分支 = `src/Linalg/Precond/Precond.cpp:4404-4406`，并**明写** `:4374` 是 `case XF_PRECOND_ILU0:` | `src/Linalg/Precond/Precond.cpp:4404-4406` 字面 `default:` → `return XF_NOT_IMPLEMENTED;` · `:3672-3674` 构造期拒绝 ILUB / HM_AMG |
| R2 | ILU 对称模式分流点引错 | **已改** | `（src/Linalg/Precond/Precond.cpp:4374-4377 的 p->symMode != 0 分支）` | `（src/Linalg/Precond/Precond.cpp:4395 的 p->symMode != 0 分支）` | `src/Linalg/Precond/Precond.cpp:4395` 字面 `if (p->symMode != 0) {` |
| R3 | 5 处裸文件名无法解析 | **已改** | `DenseFactor.cpp:184-435` · `DenseQr.cpp:260-627` · `DenseTrans.cpp:107-410` · `EigenAsym.cpp:1980` · `EigenGeneral.cpp:565-915` | 全部补全为 `src/Linalg/Dense/DenseFactor.cpp:184-435` · `src/Linalg/Dense/DenseQr.cpp:260-627` · `src/Linalg/Dense/DenseTrans.cpp:107-410` · `src/Linalg/Eigen/EigenAsym.cpp:1980` · `src/Linalg/Eigen/EigenGeneral.cpp:565-915`；模型头另加**裸文件名解析约定**声明 | 全仓 `文件:行` 一律写全路径 ⇒ 可直接 `grep -n` 复核（§6.1 第 ③ 项检查覆盖此不变量） |

### 9.3 自相矛盾类意见（验收 §三）

| # | 矛盾点 | 处置 | 改前 | 改后 | 关联 |
|---|---|---|---|---|---|
| C1 | AMG 平滑步「总量」与「三分量」互不相等 | **已改** | 总量写 `4·nnz_L + 6·n_L`，其三分量实和为 `4·nnz_L + 5·n_L` | 通用式 + 对称层特化式**分别写明前提**（特化式依赖「层矩阵对称」） | F6 |
| C2 | 同一行号 `4374` 被同时指认为「symMode 分支」与「default 在其后」 | **已改** | §2.D3 引 `:4374-4377`；§6.2 引 `:4374` 并注「default 在其后」 | §2.D3 引 `:4395`；§6.2 引 `:3672`；default 分支配 `:4404-4406`；并**显式警告** `:4374` 是 `case XF_PRECOND_ILU0:` | R1 / R2 |
| C3 | AMG 平滑步公式与 AMG 循环公式共用同一未经论证的常数（同一常数抄两处） | **已改** | `flops_amg_cycle(L) = (ν₁+ν₂)·(4·nnz_L + 6·n_L) + cyc·(4·P_L + …)` | 平滑步抽成具名参数 `S_L`；粗层块抽成 `R_L + 4·P_L` ⇒ ⇒ 两处不再各抄一份常数 | F7 |

### 9.4 不可复现类意见（验收 §四）

| # | 验收意见 | 处置 | 改前 | 改后 | 说明 |
|---|---|---|---|---|---|
| X1 | 内嵌脚本跑出 **174/174**，而文件里写 **175/175** ⇒ 数字自相矛盾且不可复现 | **已改（结构性根治）** | 首版：证据件内嵌一份 `CITES`，`%TEMP%` 里另存一份**独立**脚本，两份**手工同步** ⇒ ⇒ 实测**独立**脚本 = **174** 条（其中 `("src/Linalg/Precond/Precond.cpp", 451, 451, "SelectFills")` **重复登记了两次** ⇒ 实际唯一断言 174 条、条数却按 175 打印），而**内嵌**那份 = **174** 条 ⇒ ⇒ 文件里写的 175 与任一份脚本都对不上 | 锚点列表**只剩一份** —— 就是本文件 §6.2 内嵌的那段 `CITES`；独立校验脚本改为**从本文件抽取后运行**（§6.1 的抽取器）⇒ ⇒ 「内嵌 vs 独立」**结构上不可能**再漂移 | ★ 根因在**校验器自身**，不在引用：174/175 之差**全部**来自那一条重复登记 ⇒ ⇒ 首版**锚点内容无误**，错的是**条数口径**与**双份维护** |
| X2 | 首版 §6.3 的读数按命令复跑得不到同样输出 | **已改** | §6.3 写的是**首版当时**的输出，随返修改动后**未同步** | §6.3 **只保留一次真实运行的原始输出**；全文其它位置**只引用 §6.3、不另写数字**（§6.1 总则） | ★ 教训：「锚点条数」这类数字**必须与量具同源产出** ⇒ 本轮起条数**由脚本自己打印**，不再手写 |
| X3 | 首版正文多处复述校验读数 ⇒ 与 §6.3 重复 ⇒ 必然漂移 | **已改** | §6.3 正文复述了「175 条主锚点 + 41 条补充锚点」「153 处 `路径:行`」「103 处章节交叉引用」「17 个 key=value」 | 这些数字**全部**下沉到 §6.3 的原始输出块；§6.1 及各处改为**指向 §6.3** | 消除「一个数留多处」这一漂移源 |
| X4 | 机器可读头的行号无法复核 | **已改** | §6.3 写「header ends at line 43; 17 key=value entries」 | 头校验脚本改为**打印三个可复现行号**（最后一个 `key=value` 行、`# ---` 终止行、首个 `## ` 标题行），§6.3 只贴原始输出 | ⇒ 复核者按输出行号直接 `sed -n` 即可验证 |

### 9.5 对验收意见本身的订正（记录在案）

| # | 意见中的笔误 / 与验收口径冲突处 | 处置 | 证据 |
|---|---|---|---|
| V1 | BiCGSTAB 的 `p` 更新被写作 `Iter.cpp:628` | **按源码纠正**：BiCGSTAB 在 `IterKrylov.cpp` | `src/Linalg/Iter/IterKrylov.cpp:628` 字面 `p[i] = r[i] + beta * (p[i] - omega * v[i]);`；而 `src/Linalg/Iter/Iter.cpp:628` 是 PCG 的 `AxpyRaw` |
| V2 | 「模型是受管资产 ⇒ 改动必须递增 `model.version`」 | **部分采纳，但 `model.version` 保持 `1.0.0`** | 本模型**首版未入库**、本轮是**同一未发布版本**的返修 ⇒ ⇒ 递增会让版本号与「首个已发布版本」脱节 ⇒ ⇒ 改以头字段 `model.status = draft` 表达**未定版**状态（+ §8 变更记录新增行 + 头里的 `model.invalidation` 规则）⇒ ⇒ 待复验通过再**定版**并递增 |

### 9.6 本轮**未**采纳 / 保持不变的意见

| # | 意见 | 处置 | 理由（含源码依据） |
|---|---|---|---|
| N1 | 把稠密族（`XfDense_*`）纳入本模型 | **未采纳** | `17 篇 §4.6` 的标题与正文把本模型限定为「**稀疏** FLOPs 计数模型」⇒ ⇒ 稠密 / 特征值族在模型 §6.2 逐条列「未覆盖 + 原因」⇒ **明确不引用本模型** |
| N2 | 直接把 `AmgLevel::nnz` 当作 `nnz_L`（省一次定义） | **未采纳** | 该字段自注为「**分配容量口径**」（`src/Linalg/Precond/Precond.cpp:1377`）⇒ ⇒ 模型改用 `rowPtr[n_L]`，并**禁止**该代理（见 F8） |

### 9.7 本轮返修的文件级变更清单

| 文件 | 变更 | 状态 |
|---|---|---|
| `docs/BENCH/flops-model.txt` | §0.1 记号 · §1.1 口径 · §2.C1 / C2 / C3 · §2.D3 / D4 · §6.2 / §6.3 · 机器可读头 | **已改** |
| `docs/DEFECTS/evidence/flops_model_note.md` | §6.1 / §6.2 / §6.3 / §6.4 / §6.6 / §8 · **新增 §9** | **已改** |
| `tools/**`、`src/**`、`include/**`、`tests/**`、`txt/XF/**`、`docs/BENCH/current-bench.txt` | **未动** | 由 §6.6 的门禁复跑与 `git diff` 复核 |
