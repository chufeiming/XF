# 稠密线代族实现设计（`include/XF/Linalg/Dense.h`）— DENSE-IMPL-DESIGN v1.1

> **性质**：**实现设计**（算法选型 + 接缝设计 + 落地顺序 + 风险清单）。
> **不是**契约判据、**不是**公共头、**不是**实现。判据的数值与阈值一律**不在本文重述**，
> 只在需要时**按编号引用** `dense_contract_cases_v1.md`。
> **作者**：XF 组员（Worker）｜**日期**：2026-10-20
> **所有权**：`docs/DEFECTS/evidence/dense_impl_design.md`（新建，唯一）
> **依据（按效力从高到低）**：
> ① `include/XF/Linalg/Dense.h` **rev1（已冻结，2026-10-20）** —— **公共面以它为准**；
> ② `docs/DEFECTS/D-10-dense-rulings.md`（裁定 39~50）；
> ③ `docs/DEFECTS/D-09-dense-contract-rulings.md`（裁定 27~38）；
> ④ `docs/DEFECTS/evidence/dense_contract_cases_v1.md`（判据 v1：62 公共面 + 8 白盒）。
> **只读范围**：`include/XF/Linalg/{Dense,Sparse,Oper,Ordering,Precond,Eigen,Backend,Iter}.h`、
> `include/XF/Core/{Status,Mem}.h`、`include/XF/Math/Value.h`、
> `src/Linalg/LinalgInternal.h`、`src/Linalg/Oper/Oper.cpp`、`src/Linalg/Solve/Solve.cpp`、
> `src/Linalg/Dense/Stub.cpp`、`tests/Unit/Linalg/TestSolve.cpp`、
> `txt/XF/04_线性代数与稀疏求解设计.md`、`docs/DEFECTS/README.md`
> ⚠ **未改任何** `src/**`、`include/**`、`tests/**`、`tools/**`、任何 `CMakeLists.txt`、
> `docs/DEFECTS/evidence/dense_contract_cases_v1.md`、任何 `D-*.md`、`txt/**`、队列文件
> ⚠ **未构建、未跑 ctest**：本族 19 个入口当前**全部是桩**（`src/Linalg/Dense/Stub.cpp`，
> 恒返 `XF_NOT_IMPLEMENTED`）⇒ **本文档没有一个数字是"XF 实现通过"的证据**
> ⚠ **未裁定任何契约缺口**：所有需要负责人拍板的语义选择一律进 §9，**组员无权自定**

---

## 0. 摘要与效力边界

### 0.1 一句话结论

**稠密族 19 个入口的实现路线**：BLAS-1 **直接公开化既有层内裸缓冲核**
（`XfVec_AxpyRaw/ScalRaw/DotRaw`）⇒ BLAS-2/3 **朴素三循环（求和序固定、下标升序）** ⇒
LU **部分选主元 Doolittle**、LDLᵀ **无 pivot Cholesky 变体**、QR **不压缩 Householder + R 对角非负规范化**；
**全部单线程、归约按下标升序串行折叠**（DC-62）⇒ **不引入任何并行归约树**。

### 0.2 ⚠ v1.1 的变更：本文档已**重新基线**到冻结后的公共面

> v1.0 写作时 `Dense.h` 尚不存在（本文以"签名草案"的形式给建议）。
> 写作期间负责人**冻结了** `Dense.h` rev1 并给出 D-10 裁定 39~50 ⇒ **本文按现行树重写**（裁定 38
> 的纪律："引用一律以现行树为准"）。**重写带来的实质变化**：

| 变化 | v1.0（草案） | v1.1（现行） | 依据 |
|---|---|---|---|
| 矩阵参数 | 只有 `n`/`m`/`k` | **多一个 `lda`/`ldb`/`ldc`/`ldx`**（行间距） | `Dense.h` rev1 |
| 转置 | 无 | **新增 `XfDenseTrans`**，挂在 `Trsv`/`Gemm`/`Syrk`/`Trsm` | D-10 裁定 45 ② |
| 接缝符号名 | 建议 `XfDense_Internal_*`（**待定名**） | **已定名**：`XfDense_LuFactors` / `_LdltFactors` / `_QrFactors` | D-10 裁定 44 |
| `Symv`/`LdltFactor` 读哪半 | 待裁定 | `Symv` **读全**；`LdltFactor` **只读下三角** | D-10 裁定 43 ①② |
| `tol <= 0` | 待裁定 | **取默认 2⁻²⁶**，**不**报 `BAD_PARAM` | D-10 裁定 41 ① |
| 跨族码义分叉 | 待裁定 | **分叉保留并登记** | D-10 裁定 42 |
| DCW 条数 | 待裁定 | **8 条** | D-10 裁定 40 |
| `Nrm2` 算法 | 待裁定 | **朴素平方和**（不做溢出缩放），溢出 ⇒ `XF_OVERFLOW` | `Dense.h` rev1 头注 |
| 未落地入口 | （未涉及） | 恒返 `XF_NOT_IMPLEMENTED`（MILD）且不出参 | D-10 裁定 47 |
| 判据准入 | （未涉及） | 涉 `trans`/`uplo` 的入口 **以 `DENSE-CASES-V2` 为准入条件** | D-10 裁定 45 ④ |

### 0.3 ⚠ 冻结头的 **3 处缺陷/偏差**（实现前必须知道；详见 §1.9）

| # | 位置 | 现象 | 影响 |
|---|---|---|---|
| **F1** | `XfDense_Trsm` 签名 | 头注与 DC-26 都要 **`X ← α·op(A)⁻¹·B`**，但**签名无 `alpha`** | **Trsm 无法按契约实现**；须修头 |
| **F2** | `XfDense_Trsm` 形状 | 头注写「`A` 为 n×n、`B`/`X` 为 m×n」，则 `op(A)⁻¹·B` 要求 `n == m` | `m ≠ n` 时形状不成立 |
| **F3** | `XfDense_Gemv` 签名 | 裁定 45 ② 说 `trans` 挂到 `Gemv`，冻结头**没有** | `Aᵀx` 由调用方自行转置 |

⚠ **F1/F2 是缺陷不是设计选择**：组员**不擅自改头**（`Dense.h` 已冻结且 ABI 已入库）⇒
列入 §9-1、§9-2 请负责人裁定；**Trsm 的实现批次在裁定前不得开工**（见 §4）。

### 0.4 本文对实现者的**约束力分级**

| 级别 | 含义 | 条款 |
|---|---|---|
| **MUST** | 违反即判据判红（判据 v1 已定死）或违反冻结头 | §2 全部算术语义、§3 布局约定、§8 清单 |
| **SHOULD** | 违反即设计回退/数值退化，但判据未必立刻红 | §2 算法选型、§4 批次切分 |
| **待裁定** | **组员无权自定**，实现前须负责人拍板 | §9 清单（8 条） |

### 0.5 本文引用的数字**全部有出处**

| 数字 | 出处 |
|---|---|
| `u = 1.1102230246251565e-16`、`ε = 2.220446049250313e-16`、`γ_k` | 判据 v1 §5 记号表 |
| `XF_MATH_NOISE_FLOOR = 1.4901161193847656e-8`（= 2⁻²⁶） | `include/XF/Math/Value.h:54`（D-10 裁定 41 ① 确认） |
| `rankTol = min(m,n)·ε·‖A‖max` | 判据 v1 §5 DC-45 行；`Dense.h` rev1 `QrFactor` 头注 |
| DS-5a `rankTol = 1.776357e-15` | 判据 v1 §5 / §6 DS-5a |
| DS-4 全局相对 `8.673617e-19`、DS-4b `5.000000e-01`、DS-4c `6.666667e-01` | 判据 v1 §6 |
| DS-8 1×1 QR：`R = 3`、`Q = −1`、`Q·R = −3` | 判据 v1 §6 DS-8；D-10 附录 A 同值 |
| DCW-07 清零前残差最大 `4.440892e-16` | 判据 v1 §4.3 DCW-07 行 |
| DS-6 正规方程误差 `4.441558210110941e-08`（负责人独立复现值） | D-10 裁定 49 / 附录 A |
| 派生量复核（秩阈值、对称性相对值、`-0.0` 位型、置换奇偶、QR 秩判据） | 本文档自测脚本（见 §0.6） |

### 0.6 本文档自测（唯一的"新算"）

| 项 | 值 |
|---|---|
| 脚本 1 | `build/dense_impl_design_check.py`（秩阈值 / 对称性 / `-0.0` / 置换奇偶） |
| 脚本 2 | `build/dense_impl_design_check2.py`（Householder QR：秩判据、Q 更新方向、残差） |
| 输出 | `build/dense_impl_design_check_output.txt`、`build/dense_impl_design_check2_output.txt` |
| 复现命令 | `wsl -d Ubuntu-26.04 -- sh -c "cd /mnt/e/MiniMax/XF && python3 build/dense_impl_design_check.py"`（脚本 2 同理换名） |
| 确定性 | 无 RNG、无第三方库（纯 Python 3.14.4，**无 numpy**）⇒ 同输入必得同输出 |
| 复核结论 1 | 与判据 v1 **逐项一致**（DS-5a `rankTol = 1.776357e-15`；DS-4/4b/4c 全局相对；2⁻²⁶ 过、2⁻²⁵ 不过；1×1 QR `R = 3`/`Q = −1`） |

> **复核结论 2**（脚本 2）：
> ① `min|R_ii|` 与 `σ_min` 两种秩判据在 **DS-5a/5b/5c 上结论一致**；
> ② **Gram 路线算 `σ_min` 不可用**（DS-5b 的 Gram 行列式只剩 `9.094947e-13`，
> 真值 `2⁻²⁰ = 9.536743e-07` ⇒ 抵消 5 个数量级）；
> ③ **Q 更新方向写反会被残差判据抓住**（修正前 DS-5b 残差 `8.000002`，修正后 `6.661338e-16`）。

---

## 1. 入口面清单（**以冻结的 `Dense.h` rev1 为准**）

### 1.0 公共约定（全部 19 个入口共用，**均已写进冻结头**）

| 项 | 约定 | 依据 |
|---|---|---|
| 前缀 | `XfDense_*`（**不与** `XfMat_*` / `XfVec_*` 混名） | 裁定 37；D-10 裁定 50；DC-58 |
| 标量 | `XfScalar`（= `double`） | `Math/Value.h:49` |
| 缓冲 | **裸 `XfScalar*`**，**不接 `XfField`** | 裁定 37 ②；D-10 裁定 50 |
| 维数 | **一律 `int64_t`** | D-10 裁定 50 |
| **矩阵布局** | **行主序**：`a[i*lda + j]` | D-10 裁定 50；`Value.h` `XfMat2` 同款 |
| **行间距** | **显式 `lda`/`ldb`/`ldc`/`ldx`**（元素数）；**下界逐入口写进头注**（如 `lda >= n`）⇒ 不足 ⇒ `XF_BAD_PARAM` | D-10 裁定 50 |
| 枚举 | `XfDenseUplo{LOWER=0, UPPER=1}`、`XfDenseTrans{N=0, T=1}`，**不留空洞** | 裁定 31；D-10 裁定 45 ⑤ |
| `uplo` 适用范围 | **只**出现在 `Trsv` / `Trsm`（三角矩阵） | D-10 裁定 46 |
| `trans` 适用范围 | `Trsv` / `Gemm` / `Syrk` / `Trsm`（**`Gemv` 没有** ⇒ 见 §0.3 F3） | `Dense.h` rev1 |
| 因子句柄 | 不透明 `struct` 指针，**住在调用方给的 `XfArena` 里** ⇒ **无 Destroy 入口** | D-10 裁定 50；`XfPrecond` 同款 |
| `arena == NULL` | ⇒ `XF_BAD_PARAM`（**与**配额不足 `XF_OOM` 可区分） | `Dense.h` rev1 头注 |
| 失败出参 | 除 `XF_OVERFLOW` 外**一切失败不写出参** | 冻结头不变量行；DC-60 |
| 期望码集合 | **封闭 6 码**（`OK`/`BAD_PARAM`/`SHAPE`/`SINGULAR`/`OVERFLOW`/`OOM`）+ 过渡期 `NOT_IMPLEMENTED` | 裁定 27；D-10 裁定 47 |

### 1.1 A 组 · BLAS-1（4 入口）

```c
XfStatus XfDense_Axpy(int64_t n, XfScalar alpha, const XfScalar* x, XfScalar* y);
XfStatus XfDense_Scal(int64_t n, XfScalar alpha, XfScalar* x);
XfStatus XfDense_Dot(int64_t n, const XfScalar* x, const XfScalar* y, XfScalar* out);
XfStatus XfDense_Nrm2(int64_t n, const XfScalar* x, XfScalar* out);
```

| 入口 | 语义 | 零维 | 备注 |
|---|---|---|---|
| `Axpy` | `y ← y + α·x` | `y` **逐位不变** | 允许 `x == y`（原地），且必须**逐元素**（读 `x[i]` 立刻写 `y[i]`）⇒ 与"先拷贝再算"逐位相同（DC-10） |
| `Scal` | `x ← α·x` | `x` **逐位不变** | `α == 0` **合法** ⇒ `x` 全为 **`+0.0`**（DC-06） |
| `Dot` | `out = Σ x[i]·y[i]`（**下标升序串行折叠**） | `out ← 0.0` | 归约顺序是**契约的一部分**（冻结头已写明） |
| `Nrm2` | `out = ‖x‖₂` | `out ← 0.0` | **朴素平方和**（不做溢出缩放）；平方和溢出 ⇒ `XF_OVERFLOW` 且不出参 |

### 1.2 B 组 · BLAS-2（3 入口）

```c
XfStatus XfDense_Gemv(int64_t m, int64_t n, XfScalar alpha, const XfScalar* a,
                      int64_t lda, const XfScalar* x, XfScalar beta, XfScalar* y);
XfStatus XfDense_Symv(int64_t n, XfScalar alpha, const XfScalar* a, int64_t lda,
                      const XfScalar* x, XfScalar beta, XfScalar* y);
XfStatus XfDense_Trsv(XfDenseUplo uplo, XfDenseTrans trans, int64_t n,
                      const XfScalar* a, int64_t lda, const XfScalar* b, XfScalar* x);
```

| 入口 | 语义 | 零维 | 备注 |
|---|---|---|---|
| `Gemv` | `y ← α·A·x + β·y`（`A` 为 m×n，`lda >= n`） | **内维 n = 0 ⇒ `y ← β·y`**；**外维 0 ⇒ 不写** | **无 `trans`**（§0.3 F3） |
| `Symv` | `y ← α·A·x + β·y`（`A` 为 n×n，**读全矩阵**） | 同 `Gemv` 的 β 缩放口径 | **不做对称性自动检查** |
| `Trsv` | **解 `op(A)·x = b`（无 `α`）** | `XF_OK`，解**逐位不变** | `op(A)`：`N` ⇒ A，`T` ⇒ Aᵀ；**无 `diag` 参数**（对角总是被读） |

### 1.3 C 组 · BLAS-3（3 入口）

```c
XfStatus XfDense_Gemm(XfDenseTrans transA, XfDenseTrans transB, int64_t m, int64_t n,
                      int64_t k, XfScalar alpha, const XfScalar* a, int64_t lda,
                      const XfScalar* b, int64_t ldb, XfScalar beta, XfScalar* c,
                      int64_t ldc);
XfStatus XfDense_Syrk(XfDenseTrans trans, int64_t n, int64_t k, XfScalar alpha,
                      const XfScalar* a, int64_t lda, XfScalar beta, XfScalar* c,
                      int64_t ldc);
XfStatus XfDense_Trsm(XfDenseUplo uplo, XfDenseTrans trans, int64_t m, int64_t n,
                      const XfScalar* a, int64_t lda, const XfScalar* b, int64_t ldb,
                      XfScalar* x, int64_t ldx);
```

| 入口 | 语义 | 零维 | 备注 |
|---|---|---|---|
| `Gemm` | `C ← α·op(A)·op(B) + β·C` | **内维 k = 0 ⇒ `C ← β·C`** | `lda`/`ldb`/`ldc` 的下界随 `trans` 变（头注逐条写明） |
| `Syrk` | `C ← α·op(A)·op(A)ᵀ + β·C`，**两三角写满** | **内维 k = 0 ⇒ `C ← β·C`** | `N` ⇒ `A` 为 n×k；`T` ⇒ `A` 为 k×n |
| `Trsm` | `X ← α·op(A)⁻¹·B` | `XF_OK`，`X` **逐位不变** | ⚠ **签名缺 `alpha` + 形状矛盾**（§0.3 F1/F2）⇒ **不得擅自实现** |

### 1.4 D 组 · LU（2 入口）

```c
XfStatus XfDense_LuFactor(XfArena* arena, int64_t n, const XfScalar* a, int64_t lda,
                          XfDenseLu** out);
XfStatus XfDense_LuSolve(const XfDenseLu* lu, int64_t n, const XfScalar* b, XfScalar* x);
```

- `a` = n×n 行主序（`lda >= n`），**只读** ⇒ **失败时输入缓冲逐位不变**（DC-33）。
- 失败时**因子句柄不产生**（`*out` 保持调用方原值 / NULL）⇒ DC-33。
- `n == 0` ⇒ `XF_OK` + 空因子（阶数 0）；DC-35。
- `LuSolve` 的 `n` 与因子阶数不符 ⇒ `XF_LINALG_SHAPE`（**稠密层少数可判定的 `SHAPE` 之一**）。

### 1.5 E 组 · LDLᵀ（2 入口）

```c
XfStatus XfDense_LdltFactor(XfArena* arena, int64_t n, const XfScalar* a, int64_t lda,
                            XfDenseLdlt** out);
XfStatus XfDense_LdltSolve(const XfDenseLdlt* ldlt, int64_t n, const XfScalar* b,
                           XfScalar* x);
```

- `a` = n×n 行主序（`lda >= n`）；**只读下三角（含对角），上三角不读**（D-10 裁定 43 ②）。
- **不做对称性自动检查**（裁定 28 ①；DC-41）⇒ 喂非对称矩阵**不报** `SHAPE`。
- 非正定（某个主元 ≤ 0）⇒ `XF_LINALG_SINGULAR`（DC-40）。

### 1.6 F 组 · QR（4 入口）

```c
XfStatus XfDense_QrFactor(XfArena* arena, int64_t m, int64_t n, const XfScalar* a,
                          int64_t lda, XfDenseQr** out);
XfStatus XfDense_QrSolve(const XfDenseQr* qr, int64_t n, const XfScalar* b, XfScalar* x);
XfStatus XfDense_QrApply(const XfDenseQr* qr, int64_t m, int64_t n, const XfScalar* x,
                         XfScalar* y);
XfStatus XfDense_QrApplyT(const XfDenseQr* qr, int64_t m, int64_t n, const XfScalar* x,
                          XfScalar* y);
```

- `a` = m×n 行主序（`lda >= n`）；**欠定（`m < n`）⇒ `XF_LINALG_SHAPE`**（**在 `QrFactor` 就报**，
  不是在 `QrSolve`）；DC-47。
- **秩亏 ⇒ `XF_LINALG_SINGULAR`**（不用出参表达秩、不装作成功）；DC-45。
- `QrApply`：`x` 长度 ≥ n → `y` 长度 ≥ m；`QrApplyT`：`x` 长度 ≥ m → `y` 长度 ≥ n。
- `m`/`n` 与因子不符 ⇒ `XF_LINALG_SHAPE`。

### 1.7 G 组 · 诊断（1 入口）

```c
XfStatus XfDense_CheckSymmetry(int64_t n, const XfScalar* a, int64_t lda, XfScalar tol);
```

- **显式入口**（裁定 28 ②）；判据 = **全局相对** `‖A−Aᵀ‖max / ‖A‖max ≤ tol`（DC-51~DC-56）。
- `tol > 0` 有效；`tol <= 0` ⇒ **取默认 `XF_MATH_NOISE_FLOOR`（2⁻²⁶）**，**不**报 `BAD_PARAM`
  （D-10 裁定 41 ①）。
- 非对称 ⇒ `XF_LINALG_SHAPE`（**不是** `ILL_COND`，裁定 27 / D-10 裁定 42）。
- **本入口不出参**（对称与否由返回码表达）；⚠ `‖A‖max == 0` 的口径**待裁定**（§9-4）。

### 1.8 入口失败矩阵（**已冻结在 `Dense.h` rev1**，实现须逐条对齐）

| 入口 | 失败状态码 | 出参 |
|---|---|---|
| `XfDense_Axpy` / `Scal` / `Dot` / `Nrm2` | `BAD_PARAM` / `OVERFLOW` | 保持原值 |
| `XfDense_Gemv` / `Symv` | `BAD_PARAM` / `OVERFLOW` | 保持原值 |
| `XfDense_Trsv` | `BAD_PARAM` / `SINGULAR` / `OVERFLOW` | 保持原值 |
| `XfDense_Gemm` / `Syrk` | `BAD_PARAM` / `OVERFLOW` | 保持原值 |
| `XfDense_Trsm` | `BAD_PARAM` / `SINGULAR` / `OVERFLOW` | 保持原值 |
| `XfDense_LuFactor` / `LdltFactor` | `BAD_PARAM` / `SINGULAR` / `OOM` / `OVERFLOW` | 不产生因子；`a` 逐位不变 |
| `XfDense_LuSolve` / `LdltSolve` | `BAD_PARAM` / `SHAPE` / `OVERFLOW` | `x` 保持原值 |
| `XfDense_QrFactor` | `BAD_PARAM` / `SHAPE` / `SINGULAR` / `OOM` / `OVERFLOW` | 不产生因子 |
| `XfDense_QrSolve` / `QrApply` / `QrApplyT` | `BAD_PARAM` / `SHAPE` / `OVERFLOW` | 保持原值 |
| `XfDense_CheckSymmetry` | `BAD_PARAM` / `SHAPE` / `OVERFLOW` | 本入口不出参 |

⚠ `SHAPE` 在稠密层**只**出现在三处可判定处：`LuSolve`/`LdltSolve`/`QrSolve` 的阶数不符、
`QrApply`/`QrApplyT` 的 `m`/`n` 不符、`QrFactor` 的欠定、`CheckSymmetry` 的非对称。
其余"长度错配"在裸指针层**查不出** ⇒ 长度责任在调用方（裁定 37 ④；DC-59）。

### 1.9 ⚠ 冻结头的 3 处缺陷/偏差（**实现前必读**）

**F1 · `Trsm` 缺 `alpha`**

- 冻结头 `@brief` 写「`X ← α·op(A)⁻¹·B`」、`@note` 写「**求值顺序**：先算 `α·B`，再解
  `op(A)·X = α·B`（BLAS 同款）」，判据 DC-26 写「`X == α·A⁻¹·B`」⇒ **三处都要 `α`**；
- 但 `XfStatus XfDense_Trsm(XfDenseUplo, XfDenseTrans, int64_t m, int64_t n, const XfScalar* a,
  int64_t lda, const XfScalar* b, int64_t ldb, XfScalar* x, int64_t ldx)` **没有 `alpha`**。
- ⇒ **Trsm 的判据 DC-26 当前无法执行**；修法与代价见 §9-1。

**F2 · `Trsm` 的 `m`/`n` 角色矛盾**

- 冻结头：`@param m` = "B / X 的行数"、`@param n` = "B / X 的列数（**亦为 A 的阶数**）"、
  `@brief` = "`A` 为 n×n 三角，`B` 与 `X` 为 m×n"。
- ⇒ `op(A)⁻¹` 是 n×n，`B` 是 m×n ⇒ **`m ≠ n` 时乘法形状不成立**。
- BLAS 口径应是「`A` 为 **m×m**、`B`/`X` 为 **m×n**」⇒ `lda >= m`、`ldb/ldx >= m`。
- ⇒ 修法与代价见 §9-2。

**F3 · `Gemv` 无 `trans`**

- D-10 裁定 45 ② 写「引入 `XfDenseTrans` 并挂到 `Gemv` / `Gemm` / `Syrk` / `Trsv` / `Trsm`」；
- 冻结头 `XfDense_Gemv` **没有** `trans` 参数 ⇒ `Aᵀx` 只能由调用方自行转置缓冲。
- ⇒ 实现**照冻结头执行**（不擅自加参数）；差异登记见 §9-3。

---

## 2. 逐入口的算法选择与参考语义

### 2.0 XF 口味（与 BLAS/LAPACK 的**系统性差异**，全部入口适用）

| # | XF 口味 | 后果 |
|---|---|---|
| F1 | **零第三方依赖**（BLAS/LAPACK 自研） | 不调用 `dgemm_`、不引用 LAPACK 语义常量 |
| F2 | **禁异常** | 一切失败走 `XfStatus`；不得用异常表达"奇异" |
| F3 | **禁裸 `new`/`delete`** | 因子内存一律走 `XfArena`；工作缓冲走 `XfMem_Alloc` |
| F4 | **禁文件作用域静态可变状态** | 不得用全局 scratch 缓冲 ⇒ 归约顺序不得依赖"上一次调用留下的状态" |
| F5 | **确定性优先于峰值并行效率** | **归约按下标升序串行折叠；禁并行归约树**（DC-62） |
| F6 | **单线程** | 线程数不参与任何数值分支（DC-62） |
| F7 | **行主序 + 显式 `lda`** | 与 BLAS/LAPACK 的列主序相反 ⇒ 移植代码时**必须**转置 |
| F8 | **失败不写出参**（`XF_OVERFLOW` 除外） | 求解失败**绝不清零**解向量（ADR-04-10） |
| F9 | **显式行间距 ⇒ 越界读可拦** | `lda < n` 这类**下界不足**在入口即可判 ⇒ `XF_BAD_PARAM`（BLAS 也有 `lda`，但 BLAS 不查） |

### 2.1 `XfDense_Axpy` / `XfDense_Scal` / `XfDense_Dot`

- **算法**：逐元素串行；`Dot` 为**下标升序串行折叠**。
- **为什么**：`src/Linalg/LinalgInternal.h` 已有裸缓冲核 `XfVec_AxpyRaw` / `XfVec_ScalRaw` / `XfVec_DotRaw`
  ⇒ **直接转发**，**不重写第二份算术** ⇒ 稠密场版本与稀疏场版本**逐位同源**。
- **后向稳定性**：逐元素 1 次乘 + 1 次加 ⇒ 相对误差 ≤ `u`（判据 v1 §5 DC-01/DC-02 行）；
  `Dot` 为 `γ_{2n−1}`（判据 v1 §5 DC-03 行）。
- **数值风险**：`Dot` 的求和序直接决定结果位模式 ⇒ **不得**改写成任何分块/向量化归约
  （DS-10 实测升序 vs 降序差 `2.914335e-16`，相对 `2.380041e-15`；判据 v1 §6 DS-10）。
  ⚠ `Axpy` 的原地别名**要求逐元素**（读 `x[i]` 立刻写 `y[i]`）⇒ 禁止"先读完全部 x 再写 y"。
- **与 BLAS 的差异**：BLAS 允许**步长**与**原地**；XF **不暴露步长**；
  OpenBLAS 的向量化点积用多路累加 + 水平求和 ⇒ 位模式与 XF 的升序折叠不同。

### 2.2 `XfDense_Nrm2`

- **算法**：**朴素平方和 + `sqrt`**（下标升序）——**已由冻结头定死**（"不做溢出缩放"）。
- **为什么**：与判据 v1 的独立 oracle 同序 ⇒ 可逐位对拍；判据 v1 §5 DC-04 的容差
  `γ_{2n−1} + u/2` 正是**朴素式**的误差阶。
- **后向稳定性**：朴素式相对误差 `O(n·u)`，**无溢出保护**。
- **数值风险**：`|x_i|` 极大时平方和溢出为 `Inf` ⇒ 冻结头规定此时返回 `XF_OVERFLOW`
  **且不出参** ⇒ 实现须在写出 `out` **之前**判有限性。
- **与 BLAS 的差异**：BLAS `dnrm2` 用**缩放**避免上溢/下溢 ⇒ XF 朴素式在极端量级下更脆弱
  （冻结头已明写"需要抗溢出的调用方请自行预缩放"）。

### 2.3 `XfDense_Gemv` / `XfDense_Symv`

- **算法**：**朴素双循环**，对每个 `i` 按 `j` 升序累加内积 `s_i`，
  然后 `y[i] = α·s_i + β·y_old[i]`（**两段式**）。
- **为什么**：与判据 v1 的 O-1 oracle 同形 ⇒ 逐位可对拍；XF 的 `gemv` 规模小（超节点宽度量级）。
- **后向稳定性**：内积 `γ_{n+1}` + `α·` 1 次 + `β·` 1 次 ⇒ `γ_{n+2}`（判据 v1 §5 DC-12/DC-15 行）。
- **数值风险**：
  ① **求和序**是唯一的位模式来源 ⇒ 必须 `j` 升序；
  ② **两段式 vs 融合式**：`y[i] = α*(Σ...) + β*y` 与 `y[i] += α*A[i][j]*x[j]` 的舍入不同 ⇒
  **冻结为两段式**（与 `Gemm`/`Syrk` 同一口径：α 是**归约之外**的后置标量）；
  ③ `α = 0` 仍须走完整计算（不短路）——否则 NaN 输入会被 `0 * NaN` 掩盖；
  ④ **`lda` 不足 ⇒ `XF_BAD_PARAM`**（入口拦；`lda >= n`）。
- **与 BLAS 的差异**：BLAS `dgemv` 列主序 + 分块 + 融合累加 ⇒ 位模式不同；BLAS 不查 `lda`。

### 2.4 `XfDense_Trsv`（三角求解）

- **算法**：前代（`uplo = LOWER`）/ 回代（`uplo = UPPER`），**下标升序**逐个消元；
  `trans = T` ⇒ 求解 `Aᵀx = b`（此时"存储半区"与"运算对象"分离，**只读 `uplo` 指定的那一半**）。
- **为什么**：三角求解无归约并行空间；升序 ⇒ 逐位可复现。
- **后向稳定性**：后向误差 ≤ `γ_n`；前向误差 `≤ κ_tri·γ_n`（判据 v1 §5 DC-16 行：`c₁₆·n·u·κ_tri`）。
- **数值风险**：
  ① **对角元为 0 ⇒ `XF_LINALG_SINGULAR`**（DC-17）；**不做"近零"判定**（只判**精确 0**）⇒
  避免在良态矩阵上假报奇异（稀疏层 `Solve.cpp` 用**相对阈值** `pivotTol` ⇒ **两族口径不同**，§7.3）；
  ② **无 `diag` 参数** ⇒ 对角**总是**被存储和读取（否则"对角元为 0 ⇒ 奇异"不可判定）；
  ③ `trans = T` + `uplo = LOWER` ⇒ 解的是**上三角**系统 ⇒ 消元方向与 `uplo` 相反
  （**极易写反** ⇒ §8 清单项）。
- **与 BLAS 的差异**：BLAS `dtrsv` 有 `trans`/`diag`（`diag` 可让对角不读）⇒ XF **不暴露 `diag`**。

### 2.5 `XfDense_Gemm` / `XfDense_Syrk` / `XfDense_Trsm`

- **算法**：
  - `Gemm`：朴素三循环，对每个 `(i,j)` 按 `p` 升序累加 `s_ij`，再 `C[i][j] = α·s_ij + β·C_old[i][j]`。
  - `Syrk`：`s_ij = Σ_p A[i][p]·A[j][p]`（`p` 升序），
    `C[i][j] = α·s_ij + β·C_old[i][j]`，**两个三角各自独立计算**（不镜像 `C_old`）。
  - `Trsm`：**不得实现**（F1/F2）⇒ 待负责人修头后再定。
- **为什么**：与判据 v1 的 O-1/O-9 oracle 同形 ⇒ 逐位可对拍；
  `04 篇` §2.4 指出 XF 的 `gemm` 面向**小 k**（超节点宽度 30–100）⇒ 分块收益有限。
- **后向稳定性**：`γ_{k+2}`（判据 v1 §5 DC-21/DC-24/DC-30 行）；
  DS-10 实测顺序差绝对 `8.881784e-16`、相对 `2.133370e-16`（判据 v1 §3 C 组 DC-21 行）。
- **数值风险**：
  ① **求和序**：`p` 升序；任何"分块 / 向量化 / 融合累加"都会改位模式
  （`04 篇` ADR-04-6 已冻结"域内 BLAS-3 单线程"）；
  ② **`Syrk` 的两三角**：若 `C_old` **不对称**，独立计算 ⇒ 两三角**不同**；
  DC-24 要求"两个三角逐元素相同"⇒ **调用方必须给对称的 `C_old`**（头注 `@warning`）；
  镜像写法（只算上三角再镜像）会**丢掉** `C_old` 下三角的信息 ⇒ **不采用**；
  ③ **`Syrk` 的 `trans = T`** ⇒ `C = α·Aᵀ·A`（`A` 为 k×n）⇒ 内积长度变成 `k`（不是 `n`）⇒
  容差里的 `γ_{k+2}` 的 `k` 随之改变（**该路径当前无判据覆盖**，见 §6 R12）；
  ④ **别名**：`C` 与 `A`/`B` 重叠、`X` 与 `B` 重叠 ⇒ **UB**（头注 `@warning`），不作断言（DC-29）。
- **与 BLAS 的差异**：BLAS-3 全部列主序 + 打包 + 分块 + 微核 ⇒ 位模式完全不同；
  XF **不暴露**打包后的 `lda`（打包是实现私事），但**暴露**用户的 `lda`（行主序子视图）。

### 2.6 `XfDense_LuFactor` / `XfDense_LuSolve`

- **算法**：**部分选主元 Doolittle**（`04 篇` §3.1 冻结），**行主序**就地分解于 arena 里的因子副本。
  选主元：取 `|lu[i][k]|` **最大**者，**并列时取行号最小**者（**冻结头已写明同款规则** ⇒ DC-38）。
  消元：`f = lu[i][k] / lu[k][k]`；`lu[i][k] = f`；`lu[i][j] -= f·lu[k][j]`（`i`、`j` 均升序）。
- **为什么**：部分选主元 ⇒ 增长因子受控（后向稳定）。
- **后向稳定性**：GEPP 后向误差 ≤ `γ_n`；前向误差 `≤ κ·γ_n`（判据 v1 §5 DC-31 行：`c₁₆·n·u·κ`，
  **κ = `cond∞` 上界**）。
- **数值风险**：
  ① **增长因子** `growth = max|u_ij| / max|a_ij|`：判据 v1 实测 DS-1 `growth = 1.000000e+00`；
  **若实现改成"取第一个非零"而非"取最大绝对值"**，`growth` 可暴涨 ⇒ 代码走查项；
  ② **零主元 ⇒ 真奇异**（裁定 30）：部分选主元后仍遇 `|u_kk| == 0` ⇒ `XF_LINALG_SINGULAR`；
  ③ **不就地分解**（因子是 arena 里的副本）⇒ 失败时 `a` 逐位不变（DC-33）；
  ④ **求解失败不清零 `x`**（DC-34；ADR-04-10）。
- **与 LAPACK 的差异**：`dgetrf` 用**块分解 + 延迟选主 + 块回代** ⇒ 因子**位模式**与 XF 的朴素
  Doolittle 不同；XF 的 `piv` 语义也不同（LAPACK `ipiv` 是"第 k 步交换的列号"，
  XF 是"**最终置换**：第 i 行对应的原行号"，D-10 裁定 44 ①）。

### 2.7 `XfDense_LdltFactor` / `XfDense_LdltSolve`

- **算法**：**无 pivot 的 Cholesky 变体**（`04 篇` §3.1 冻结）：
  `s_j = a_jj − Σ_{k<j} L_jk·D_k·L_jk`（`k` 升序）；`s_j > 0` 否则 `SINGULAR`；
  `D_j = s_j`；`L_ij = (a_ij − Σ_{k<j} L_ik·D_k·L_jk) / D_j`。
- **为什么**：`04 篇` §3.1 冻结口径；无 pivot ⇒ **增长因子 = 1**（判据 v1 §5 DCW-03 行）。
- **后向稳定性**：后向误差 ≤ `γ_n`；前向误差 `≤ κ·γ_n`（DC-39）。
- **数值风险**：
  ① **主元 ≤ 0 ⇒ `SINGULAR`**（DC-40）：判据是**严格 `s > 0`**，**不得**加相对容差；
  ② **正定但接近奇异**时 `s_j` 可能是极小的正数 ⇒ 继续分解（**不**报奇异）⇒ 前向误差由 `κ` 项承担；
  ③ **只读下三角**（D-10 裁定 43 ②）⇒ 喂非对称矩阵时结果由下三角决定 ⇒ **必须写进头注**
  （冻结头已写）⇒ 实现**不得**读上三角（读它会引入垃圾值）；
  ④ **对称性不自动检查**（DC-41）⇒ 喂非对称矩阵**不报** `SHAPE`。
- **与 LAPACK 的差异**：`dsytrf` 读**上三角**、做**块** Cholesky；XF 读**下三角**、逐元素做
  ⇒ 非对称输入下**两者的因子不同**（对称输入下相同）。

### 2.8 `XfDense_QrFactor` / `XfDense_QrSolve` / `XfDense_QrApply` / `XfDense_QrApplyT`

- **算法**：**Householder**（`04 篇` §3.1 冻结），因子内**显式存瘦形 Q（m×n）+ R（n×n）**
  （理由见 §3.2；使接缝成为纯指针取值）。
  分解后做 **R 对角符号规范化**：`R_ii < 0` ⇒ **R 的第 i 整行**与 **Q 的第 i 列**同时乘 `−1`。
  Householder 向量的符号规则：**首个非零分量为正**（冻结头已写明 ⇒ DC-50 的确定性来源）。
- **为什么**：Householder 后向稳定（判据 v1 §5 DCW-05/DCW-06 行：残差 `γ_m`、正交性 `2c·m·u+(c·m·u)²`）。
- **后向稳定性**：`‖Â − QR‖ ≤ γ_m·‖A‖`；`‖Q̂ᵀQ̂ − I‖ ≤ 2c·m·u + (c·m·u)²`。
- **数值风险**（**本族最密集的一处**）：
  ① **R 对角符号规范化必须"整行一起翻"**：只翻对角元 ⇒ `Q·R ≠ A` ⇒ DCW-05 立刻红；
  ② **零对角的符号**：`R_ii == 0.0` 时须显式写 `+0.0`（`-0.0` 的位型 `0x8000000000000000`，
  自测 `trap.neg_zero_bits`）⇒ DCW-08 的"零则取 `+0.0`"是**位级**要求；
  ③ **R 严格下三角必须显式写 `+0.0`**（不是"很小"）——判据 v1 实测清零前残差最大
  `4.440892e-16`（DCW-07）⇒ **顺序必须是"先翻符号、后清零"**（否则清零写成 `−0.0`）；
  ④ **Q 的更新方向**：`A_final = H_{k-1}···H_0·A = R` ⇒ **`Q = H_0···H_{k-1}`** ⇒
  累积量只能**左乘**再**转置**（`Q = Zᵀ`，`Z = H_{k-1}···H_0`）⇒ **写反会得到反序的 Q**。
  ⚠ **这是已实证的 bug 源**：D-10 附录 A 记载负责人第一版"把 Q 更新方向写反"，
  本文档自测脚本**第一版也踩了同一个坑**（修正前 DS-5b 残差 `8.000002`，修正后 `6.661338e-16`）
  ⇒ §8 清单项；⚠ **2×2 且 `R_11 == 0` 的退化数据会掩盖该 bug**（只有一个反射子）⇒
  **DCW-05/06 必须在多反射子数据集（DS-1 8×8 / DS-2 12×12）上跑**；
  ⑤ **秩亏判定**：`rankTol = min(m,n)·ε·‖A‖max`（判据 v1 §5 DC-45 行；自测复核 DS-5a
  `rankTol = 1.776357e-15`）⇒ 冻结头写的是"`σ_min < rankTol`"，而**可实施的等价口径**是
  `min_i |R_ii| ≤ rankTol`（**不做 SVD**）⇒ 两者在 DS-5a/5b/5c 上**结论一致**（自测
  `decisions_agree = True`）⇒ **实现口径待负责人确认**（§9-5）；
  ⚠ **不得用 Gram 矩阵算 `σ_min`**：`σ_min(A) = √λ_min(AᵀA)` 会把条件数**平方** ⇒
  自测 DS-5b 的 Gram 行列式只剩 `9.094947e-13`（真值 `2⁻²⁰ = 9.536743e-07`）⇒ 抵消 5 个数量级；
  ⑥ **1×1 边界**：`a = −3` ⇒ 列下方为空 ⇒ 反射子为恒等 ⇒ `R = −3` ⇒ 规范化后
  `R = +3`、`Q = −1`、`Q·R = −3`（判据 v1 §6 DS-8；自测 `qr1x1.*` 复现同值）；
  ⑦ **欠定**（`m < n`）：**在 `QrFactor` 就报 `XF_LINALG_SHAPE`**（冻结头；DC-47）。
- **与 LAPACK 的差异**：`dgeqrf` **不**规范 R 的对角符号 ⇒ 同一矩阵有 2ⁿ 种等价形式 ⇒
  **无法写独立 oracle**；XF 规范为 `R_ii ≥ 0` ⇒ 分解唯一 ⇒ 可跨实现对拍（裁定 29 的直接推论）。

### 2.9 `XfDense_CheckSymmetry`

- **算法**：**精确全量比较**（O(n²)）：`diff = max_ij |a_ij − a_ji|`、`amax = max_ij |a_ij|`，
  判据 `diff / amax ≤ tol`。
- **为什么**：稠密层能全量比较（稀疏层只能抽样，`04 篇` ADR-04-2 已记录稀疏层"没有精确对称性判定"）。
- **后向稳定性**：不适用（判定，不计算）。
- **数值风险**：
  ① **必须用全局相对**，逐元素相对会**假报**（DS-4：全局 `8.673617e-19` ⇒ 判对称；
  逐元素 `1.000000e+00` ⇒ 假报不对称；判据 v1 §6 DS-4 / §3 DC-53 行）；
  ② **`amax == 0`** ⇒ `0/0` = NaN ⇒ `NaN <= tol` 为**假** ⇒ **全零矩阵会被误判为不对称**
  ⇒ 必须特判（口径**待裁定**，§9-4；本文建议 `XF_OK`）；
  ③ **边界取 `≤`**：全局相对**恰等于** `tol` ⇒ 通过（DC-55；2⁻²⁶ 过、2⁻²⁷ 过、2⁻²⁵ 不过）。
- **与既有 `XfMat_CheckSymmetry` 的差异**：稀疏侧不符 ⇒ `XF_LINALG_ILL_COND`（**FATAL**），
  稠密侧 ⇒ `XF_LINALG_SHAPE`（**SERIOUS**）⇒ **同名判据、两个码**（D-10 裁定 42：**分叉保留并登记**）。

---

## 3. 层内接缝设计（白盒判据的落地前提）

### 3.1 背景与纪律

- 判据 v1 §4.2：`LinalgInternal.h` 当前**只有**裸缓冲核 ⇒ **DCW-01~08 的落地前提是新增 3 个层内取因子符号**。
- D-10 裁定 44：**符号已由负责人定名**（本文不再"建议命名"）：
  `XfDense_LuFactors` / `XfDense_LdltFactors` / `XfDense_QrFactors`，
  声明进 `src/Linalg/LinalgInternal.h`（**层内私有头**，不进公共面、不进 ABI 快照）。
- ⚠ **裁定 44 只定名与布局，不要求立刻存在**："接缝声明与实现**随稠密族实现批次一并落地**
  （此刻只有桩 ⇒ 链接期无符号）"⇒ **DCW-01~08 在接缝落地前不可执行**（§4 批次已按此编排）。
- 取因子通道：沿用 `tests/Unit/Linalg/TestSolve.cpp:58-62` 的先例
  —— 测试用 `extern "C"` **直声明层内符号**，不经公共面。
- ⚠ **命名风险（登记，不重开裁定）**：接缝符号与公共面同用 `XfDense_` 前缀 ⇒
  将来若要在公共面加同名的"取因子"入口，会与之**撞名** ⇒ 建议在**公共面**永远不出现
  `XfDense_*Factors` 形态的入口（公共面的因子**不透明**，这已是 rev1 的设计）。

### 3.2 建议签名（**D-10 裁定 44 已定名，此处逐字照录**）

```c
/* ① 稠密 LU 因子（部分选主元 Doolittle）：取置换 + 合并阵 */
XfStatus XfDense_LuFactors (const void* lu,   int64_t* n,
                            const int32_t** piv, const XfScalar** factors);
/* ② 稠密 LDLᵀ 因子（无 pivot）：取 L/D */
XfStatus XfDense_LdltFactors(const void* ldlt, int64_t* n,
                            const XfScalar** factors);
/* ③ 稠密 QR 因子（Householder）：取 Q/R */
XfStatus XfDense_QrFactors (const void* qr,   int64_t* m, int64_t* n,
                            const XfScalar** q, const XfScalar** r);
```

| 项 | 约定 | 备注 |
|---|---|---|
| 首参类型 | `const void*`（裁定 44 定） | 与"层内符号不引用公共不透明类型"解耦 |
| 置换数组元素类型 | `int32_t`（裁定 44 定） | 连带约束 `n ≤ INT32_MAX`（**待裁定**，§9-6） |
| 出参可空 | `n` / `m` **可空**；`piv` / `factors` / `q` / `r` **不可空** | 便于只取其中一个 |
| 生命周期 | 返回指针**指向因子内部缓冲**，**随 Arena 整体释放**；**不转移所有权**、调用方不得释放 | 与 `XfCsr_*View` 同款（只读视图语义） |
| QR 的 Q 存法 | 因子内**显式存瘦形 Q（m×n）+ R（n×n）** | 令接缝成为**纯指针取值**（无临时缓冲 ⇒ 无所有权歧义）；代价 O(mn) 内存；**变体**（存反射子）见 §9-7 |

### 3.3 布局约定（**D-10 裁定 44 逐条照录 + 本文的实现补充**）

**① LU**（`piv` + `factors`）

- `factors` = **n×n 行主序合并阵**（`a[i*n + j]`）。
- `i > j` ⇒ **L 的第 j 列**元素 `L_ij`（**单位对角**：L 的对角恒为 1，**不**存进合并阵）。
- `i <= j` ⇒ **U** 的元素 `U_ij`（**对角 = 主元 `u_kk`**）。
- `piv[i]` = **置换后第 i 行对应的原行号** ⇒ `A[piv[i]][j] == (L·U)[i][j]`（即 `PA = LU`）。
- ⚠ `piv` 是**最终置换**语义，**不是** LAPACK `ipiv` 的"逐步交换"语义。
- ⚠ **置换奇偶必须按循环分解算**：`det(A)` 的符号 = `(−1)^{n − 循环数} · sign(∏ u_ii)`。
  自测 `perm.swaps3.*` 证明"数不在位个数"与"循环分解"**会不一致**（4-循环：不在位 4（偶）vs
  循环分解 3（奇））⇒ **禁止**用"不在位个数"判奇偶。

**② LDLᵀ**（`factors`）

- `factors` = **n×n 行主序合并阵**。
- `i > j` ⇒ `L_ij`（**单位对角**，对角恒 1，不存）；`i == j` ⇒ `D_i`；`i < j` ⇒ **显式 `+0.0`**。
- 语义：`A == L·D·Lᵀ`（在 `A` 对称的前提下；本入口只读下三角 ⇒ 该式对下三角成立）。

**③ QR**（`q` + `r`）

- `q` = **m×n 瘦形 Q**（行主序）：`A == Q·R`。
- `r` = **n×n 上三角 R**（行主序）：
  `i < j` ⇒ `R_ij`；`i == j` ⇒ `R_ii ≥ 0`（零则 **`+0.0`**）；`i > j` ⇒ **显式 `+0.0`**。
- ⚠ **严格下三角必须是 `+0.0` 而不是"很小"**（DCW-07；清零前残差最大 `4.440892e-16`）。

### 3.4 测试如何取到它们（**沿用 `TestSolve.cpp` 的 `extern "C"` 直声明先例**）

```cpp
// tests/Unit/Linalg/TestDense.cpp 顶部（**不 include 私有头**）
// ⚠ 与 TestSolve.cpp:58-62 同款做法：测试直接声明层内符号，不经公共面。
extern "C" {
XfStatus XfDense_LuFactors (const void* lu,   int64_t* n,
                            const int32_t** piv, const XfScalar** factors);
XfStatus XfDense_LdltFactors(const void* ldlt, int64_t* n,
                            const XfScalar** factors);
XfStatus XfDense_QrFactors (const void* qr,   int64_t* m, int64_t* n,
                            const XfScalar** q, const XfScalar** r);
}
```

- ⚠ **不 include `LinalgInternal.h`**：lint L001 的"层内私有头"分支只放行**引用者在 `src/` 下**的引用
  ⇒ 测试直声明即可（`TestSolve.cpp` 先例）。
- ⚠ 声明与定义**必须逐字一致** ⇒ 私有头是唯一事实源；测试那份是"影子声明"，
  签名漂移时**链接期**才暴露 ⇒ 测试的影子声明**逐字复制**私有头那份。
- ⚠ **接缝未落地时，测试文件里的 `extern "C"` 声明会链接失败** ⇒
  **DCW 用例必须与接缝同批落地**（§4 的 B3/B4/B5）。

---

## 4. 实现顺序（tracer bullets）

> 每批 = **一个可独立验证的闭环**（实现 + 单测 + ctest 绿）。批次之间**无前置的实现依赖**，
> 只有"公共面已冻结、桩逐个摘除"的依赖。**负责人集成**负责 CMake 接线与 ABI 快照维护。

⚠ **两条硬约束**（来自 D-10）：

1. **摘桩**：19 个入口当前全部由 `src/Linalg/Dense/Stub.cpp`（生成器产出）承担
   ⇒ 每落地一个入口，**必须摘掉对应桩**（生成器拒绝覆盖手写实现文件）。
2. **判据准入**：D-10 裁定 45 ④ —— **涉及 `trans`/`uplo` 的入口以 `DENSE-CASES-V2` 为准入条件**；
   不涉及的入口（`Axpy`/`Scal`/`Dot`/`Nrm2`/`Symv`/`LuFactor`/`LuSolve`/`LdltFactor`/`LdltSolve`/
   `QrFactor`/`QrSolve`/`QrApply`/`QrApplyT`/`CheckSymmetry`）**不受阻塞，可先行实现**。

**B1 · 最小端到端闭环**（可最先做，无依赖）

- **做什么**：`src/Linalg/Dense/Dense.cpp` 落地 `XfDense_Axpy/Scal/Dot/Nrm2`
  （前三个**转发**既有层内核 `XfVec_AxpyRaw/ScalRaw/DotRaw`；`Nrm2` 新写，朴素平方和）；
  `tests/Unit/Linalg/TestDense.cpp` 骨架与测试框架接线
- **验证**：**DC-01~DC-11**（A 组 11 条）
- **依赖**：无

**B2 · BLAS-2 的对称支 + 诊断**（不受 `DENSE-CASES-V2` 阻塞）

- **做什么**：`XfDense_Symv`（读全矩阵）+ `XfDense_CheckSymmetry`（全局相对）
- **验证**：**DC-15**（Symv）、**DC-51~DC-57**（G 组 7 条）
- **依赖**：B1

**B3 · LU + 接缝 ①**

- **做什么**：`XfDense_LuFactor` / `LuSolve` + `XfDense_LuFactors`（层内私有头声明 + 实现）
- **验证**：**DC-31~DC-38**（D 组 8 条）、**DCW-01~DCW-02**
- **依赖**：B1

**B4 · LDLᵀ + 接缝 ②**

- **做什么**：`XfDense_LdltFactor` / `LdltSolve` + `XfDense_LdltFactors`
- **验证**：**DC-39~DC-43**（E 组 5 条）、**DCW-03~DCW-04**
- **依赖**：B1

**B5 · QR + 接缝 ③**

- **做什么**：`XfDense_QrFactor` / `QrSolve` / `QrApply` / `QrApplyT` + `XfDense_QrFactors`
- **验证**：**DC-44~DC-50**（F 组 7 条）、**DCW-05~DCW-08**
- **依赖**：B1（**B5 单独跑不通 DCW-05/06**：必须同时有 DS-1/DS-2 这样的多反射子数据集）

**B6 · 三角族 + BLAS-3**（**准入前置：`DENSE-CASES-V2` 落地 + F1/F2 裁定**）

- **做什么**：`XfDense_Trsv` / `Gemm` / `Syrk` / `Trsm`
- **验证**：**DC-16~DC-20**（B 组余下）、**DC-21~DC-30**（C 组 10 条）
- **依赖**：**`DENSE-CASES-V2`**（把判据扩到 `trans ∈ {N,T} × uplo ∈ {LOWER,UPPER}` 全矩阵，
  并补 `DC-01`~`DC-62` 未覆盖的负路径分支）+ **F1/F2 的裁定**（`Trsm` 的 `alpha` 与形状）
- ⚠ **建议拆成 B6a（`Trsv`）/ B6b（`Gemm`/`Syrk`）/ B6c（`Trsm`）**：`Trsm` 被 F1/F2 卡住 ⇒
  **不与前两者同批**，避免整批被一个头的缺陷拖住

**批次纪律**

1. **B1 必须是端到端跑通的最小闭环**（实现 + 单测 + ctest 注册）⇒ 后续批次照此复制。
2. 每批**自带**独立 oracle（ADR-0024：oracle 与被测实现**不共享代码路径、不共享中间量**）
   ⇒ 测试内**自写**朴素循环（**不得**调用实现的内部核）。
3. 每批**自带**病态防线（先算 κ 再定容差，裁定 35）：`cond∞ < 1e3` 先断言，再断言精度。
4. 每批的**失败矩阵**用例必须**先写**（负路径与正路径同批，不许"补"）。
5. 每批落地后**摘掉对应桩**，并确认 `tools/gen_stub.py --check` 仍 0 处。

---

## 5. 测试落地计划

### 5.1 文件与用例组

**建议单文件**：`tests/Unit/Linalg/TestDense.cpp`（新增）
（`tests/CMakeLists.txt` 需新增 `xf_tests_linalg_dense` 目标 + `add_test(NAME unit_linalg_dense …)`
—— **由实现方/负责人改，本文档不碰**）。

| 用例组 | 判据 | 建议用例函数名 | 核心手法 |
|---|---|---|---|
| A · BLAS-1 | DC-01~DC-11 | `CaseBlas1Basics` / `CaseBlas1Edge` | 朴素 oracle；哨兵保持 |
| B · BLAS-2 | DC-12~DC-20 | `CaseBlas2` / `CaseBlas2Edge` | 朴素 oracle；零维 β 缩放逐位判 |
| C · BLAS-3 | DC-21~DC-30 | `CaseBlas3` / `CaseBlas3Edge` | 朴素 oracle；解析闭式（`2I·3I = 6I`） |
| D · LU | DC-31~DC-38 | `CaseLu` / `CaseLuNegative` / `CaseLuEdge` | 独立稠密 oracle（自带部分选主元） |
| E · LDLᵀ | DC-39~DC-43 | `CaseLdlt` / `CaseLdltNegative` / `CaseLdltEdge` | 独立 LDLᵀ oracle（读下三角） |
| F · QR | DC-44~DC-50 | `CaseQr` / `CaseQrNegative` / `CaseQrEdge` | **精确有理数**最小二乘参考解（O-10） |
| G · 诊断 | DC-51~DC-57 | `CaseSymmetry` | 全局相对 + 边界 `≤` |
| H · 族级 | DC-58~DC-62 | `CaseFamilyDiscipline` | 头注文本检查 + 码集合扫描 + 逐位复现 |
| **W · 白盒** | **DCW-01~DCW-08** | `CaseWhiteboxFactors` | **层内接缝**取因子（`extern "C"` 直声明） |

### 5.2 判据 → 用例组 → 落点（**62 条公共面 + 8 条白盒，逐条可勾销**）

> 「落点」列是**判据的一句话**（判据 v1 §3/§4 的原文压缩），**不是**新阈值；
> 容差一律回到判据 v1 §5 取用，**本文不改任何阈值**。

| 判据 | 组 | 用例 | 落点（一句） |
|---|---|---|---|
| DC-01 | A | `CaseBlas1Basics` | `Axpy`：逐元素 `y[i] == y0[i] + α·x[i]` |
| DC-02 | A | `CaseBlas1Basics` | `Scal`：逐元素 `x[i] == α·x0[i]` |
| DC-03 | A | `CaseBlas1Basics` | `Dot`：**升序串行**折叠 `Σ x[i]·y[i]` |
| DC-04 | A | `CaseBlas1Basics` | `Nrm2`：`out == ‖x‖₂` |
| DC-05 | A | `CaseBlas1Edge` | 零维：`Axpy`/`Scal` 逐位不变；`Dot`/`Nrm2` 出参 `0.0` |
| DC-06 | A | `CaseBlas1Edge` | `α = 0` 合法：`Axpy` ⇒ `y` 不变；`Scal` ⇒ `x` 全 `+0.0` |
| DC-07 | A | `CaseBlas1Edge` | 负维数 ⇒ `XF_BAD_PARAM` |
| DC-08 | A | `CaseBlas1Edge` | NULL 指针 ⇒ `XF_BAD_PARAM` |
| DC-09 | A | `CaseBlas1Edge` | 输入含 NaN/Inf ⇒ `XF_OVERFLOW` |
| DC-10 | A | `CaseBlas1Edge` | 原地别名 `x == y` ⇒ 与"先拷贝再算"**逐位**相同 |
| DC-11 | A | `CaseBlas1Edge` | 确定性：同输入两次调用**逐位**相同 |
| DC-12 | B | `CaseBlas2` | `Gemv`：`y[i] == α·Σ_j A[i][j]·x[j] + β·y0[i]` |
| DC-13 | B | `CaseBlas2Edge` | 内维 `n = 0` ⇒ **`y ← β·y`**（不是"不写"） |
| DC-14 | B | `CaseBlas2Edge` | 外维 `m = 0` ⇒ `y` **不写** |
| DC-15 | B | `CaseBlas2` | `Symv`：`A` **整填且逐元素对称** ⇒ 同 `Gemv` 形 |
| DC-16 | B | `CaseBlas2` | `Trsv` 解 **`op(A)·x = b`**（**无 `α`**） |
| DC-17 | B | `CaseBlas2Edge` | `Trsv`：对角元为 0 ⇒ `XF_LINALG_SINGULAR` |
| DC-18 | B | `CaseBlas2Edge` | `uplo` 越界 ⇒ `XF_BAD_PARAM` |
| DC-19 | B | `CaseBlas2Edge` | 维数 1：`x[0] == b[0]/a[0]`（**不设特例分支**） |
| DC-20 | B | `CaseBlas2Edge` | `Gemv`/`Symv` 含 NaN/Inf ⇒ `XF_OVERFLOW` |
| DC-21 | C | `CaseBlas3` | `Gemm`：`C[i][j] == α·Σ_p A[i][p]·B[p][j] + β·C0[i][j]` |
| DC-22 | C | `CaseBlas3` | 解析闭式：`A = 2I`、`B = 3I` ⇒ `C = 6I`（**逐位**） |
| DC-23 | C | `CaseBlas3Edge` | 内维 `k = 0` ⇒ **`C ← β·C`** |
| DC-24 | C | `CaseBlas3` | `Syrk`：`C == α·A·Aᵀ + β·C0`，**两三角逐元素相同** |
| DC-25 | C | `CaseBlas3Edge` | `Syrk` 内维 `k = 0` ⇒ **`C ← β·C`** |
| DC-26 | C | `CaseBlas3` | `Trsm`：`X == α·A⁻¹·B`（⚠ 头缺陷 F1/F2 ⇒ 暂不可执行） |
| DC-27 | C | `CaseBlas3Edge` | `Trsm`：`A` 奇异 ⇒ `XF_LINALG_SINGULAR` |
| DC-28 | C | `CaseBlas3Edge` | `uplo` 越界 ⇒ `XF_BAD_PARAM` |
| DC-29 | C | `CaseBlas3Edge` | **文档项**：别名 ⇒ UB，头注 `@warning`，**不作断言** |
| DC-30 | C | `CaseBlas3Edge` | 维数 1：`Gemm`/`Syrk`/`Trsm` 结果正确 |
| DC-31 | D | `CaseLu` | LU 解残差 ≤ tol；**先**断言 `cond∞ < 1e3` |
| DC-32 | D | `CaseLuNegative` | 真奇异 ⇒ `SINGULAR`；`[[0,1],[1,0]]` **不**报 |
| DC-33 | D | `CaseLuNegative` | 失败：因子句柄**不产生**、`a` **逐位**不变 |
| DC-34 | D | `CaseLuNegative` | `LuSolve` 失败 ⇒ `x` 保持原值（**不清零**） |
| DC-35 | D | `CaseLuEdge` | 维数 0 ⇒ `XF_OK` + 空因子 |
| DC-36 | D | `CaseLuEdge` | 维数 1 ⇒ `L = [1]`、`U = [a₀₀]`（**逐位**） |
| DC-37 | D | `CaseLuNegative` | NULL / 负维数 ⇒ `XF_BAD_PARAM` |
| DC-38 | D | `CaseLu` | 确定性：两次分解+求解 ⇒ `x` **逐位**相同 |
| DC-39 | E | `CaseLdlt` | LDLᵀ 解残差 ≤ tol；**先**断言 `cond∞ < 1e3` |
| DC-40 | E | `CaseLdltNegative` | 非正定（主元 ≤ 0）⇒ `XF_LINALG_SINGULAR` |
| DC-41 | E | `CaseLdlt` | 对称性**不自动检查** ⇒ 喂非对称**仍** `XF_OK` |
| DC-42 | E | `CaseLdltEdge` | 维数 0 ⇒ `XF_OK`；维数 1 ⇒ `d = a₀₀`（**逐位**） |
| DC-43 | E | `CaseLdltNegative` | 失败：`a` **逐位**不变、因子句柄不产生 |
| DC-44 | F | `CaseQr` | 最小二乘误差 ≤ `32·ε·κ₂`（基准 = **精确有理数**参考解） |
| DC-45 | F | `CaseQrNegative` | 秩亏 ⇒ `SINGULAR`（**无 `rankOut`**、不装作成功） |
| DC-46 | F | `CaseQr` | 正交性代理 `‖QrApplyT(QrApply(x)) − x‖∞` ≤ tol |
| DC-47 | F | `CaseQrNegative` | 欠定 `m < n` ⇒ `XF_LINALG_SHAPE`（**在 `QrFactor` 就报**） |
| DC-48 | F | `CaseQr` | **反面**：正规方程解必须**超**同一容差（量级判据，裁定 49） |
| DC-49 | F | `CaseQrEdge` | 维数 0/1 ⇒ `XF_OK` 且结果正确（1×1 钉死 R 符号） |
| DC-50 | F | `CaseQr` | 确定性：两次分解+求解 ⇒ `x` **逐位**相同 |
| DC-51 | G | `CaseSymmetry` | 对称矩阵 ⇒ `XF_OK`（全局相对） |
| DC-52 | G | `CaseSymmetry` | 非对称 ⇒ `XF_LINALG_SHAPE`（**不是** `ILL_COND`） |
| DC-53 | G | `CaseSymmetry` | 标度陷阱：必须**全局相对**（DS-4 ⇒ 判对称） |
| DC-54 | G | `CaseSymmetry` | `tol > 0` 有效；`tol <= 0` ⇒ 取默认（**不**报 `BAD_PARAM`） |
| DC-55 | G | `CaseSymmetry` | 边界：全局相对**恰等于** `tol` ⇒ **通过**（取 `≤`） |
| DC-56 | G | `CaseSymmetry` | 只填下三角 ⇒ **必报** `XF_LINALG_SHAPE` |
| DC-57 | G | `CaseSymmetry` | 含 NaN/Inf ⇒ `XF_OVERFLOW` |
| DC-58 | H | `CaseFamilyDiscipline` | **文档项**：命名分界（代码走查 + 头注） |
| DC-59 | H | `CaseFamilyDiscipline` | **文档项**：长度责任在调用方（头注 `@warning`） |
| DC-60 | H | `CaseFamilyDiscipline` | 失败不写出参 ⇒ 出参**逐位**保持哨兵 |
| DC-61 | H | `CaseFamilyDiscipline` | 期望码集合封闭 ⇒ 头文件扫描**无** `ILL_COND` |
| DC-62 | H | `CaseFamilyDiscipline` | 确定性纪律：逐位复现 + 代码走查（**无**并行归约） |
| DCW-01 | W | `CaseWhiteboxFactors` | LU 残差 `‖A_piv − L·U‖max / ‖A‖max` |
| DCW-02 | W | `CaseWhiteboxFactors` | LU 行列式：值 + **符号逐字相等** |
| DCW-03 | W | `CaseWhiteboxFactors` | LDLᵀ 残差 `‖A − L·D·Lᵀ‖max / ‖A‖max` |
| DCW-04 | W | `CaseWhiteboxFactors` | LDLᵀ 行列式 `∏ d_i` vs 精确 det（值 + 符号） |
| DCW-05 | W | `CaseWhiteboxFactors` | QR 残差 `‖A − Q·R‖max / ‖A‖max`（**用 DS-1 / DS-2**） |
| DCW-06 | W | `CaseWhiteboxFactors` | QR 正交性 `‖QᵀQ − I‖max`（**用 DS-1 / DS-2**） |
| DCW-07 | W | `CaseWhiteboxFactors` | R 严格下三角**逐位 `0.0`**（含符号位检查） |
| DCW-08 | W | `CaseWhiteboxFactors` | R 对角 `R_ii ≥ 0.0`（零则 `+0.0`） |

### 5.3 数据集复用

- 直接复用判据 v1 §6 的 **DS-1 ~ DS-10**（**闭式可复现**）⇒ 第三方可重建。
  ⚠ 构造式用 `mod 17` / `mod 19` 之类的**整数公式**（**无 RNG**）⇒ 测试**不得**引入 RNG。
- ⚠ **D-10 裁定 48 的两条补写**（数据集必须写明"比较对象"）：
  ① **DS-10**：点积比较对象 = **A 的第 0 行 · B 的第 0 列**；GEMM 顺序差 = **2×2 分块求和 vs 朴素
  p 升序**（仅把 p 升序↔降序**取不到**那个数）；
  ② **DS-7a**：右端 **b = `[1,2]`**（否则复现不出 `x = [2;1]`）。
- `x*` 统一构造（判据 v1 §6 末）：`x*_i = (((3i+1) mod 7) − 3)/4`（**二进制精确**）。
- **容差标定另用 DS-10**（分母 7 ⇒ 非二进制精确 ⇒ 舍入差异可见；G-6）。
- ⚠ **D-10 裁定 49 的通则**：凡**依赖求和/消元顺序**的量（归约、范数、迭代解、条件数估计），
  **不得**写成"逐位基线断言" ⇒ 要么给**区间 + 判据级（量级/倍数）**，要么钉死**唯一确定的求和序**
  并把该序写进契约（`Dot`/`Gemv`/`Gemm` 的契约里已写"按下标升序串行折叠" ⇒ 走后者）。

### 5.4 「失败时出参逐位保持哨兵」的实现方式（**DC-60 / DC-33 / DC-34 / DC-43**）

```cpp
// 哨兵用 -1.0e30，**不用 NaN**：NaN != NaN ⇒ "逐位相同"的比较失去意义。
constexpr double kSentinel = -1.0e30;

std::vector<double> y(n, kSentinel);
const XfStatus st = XfDense_Gemv(m, n, 1.0, a, lda, x, 1.0, y.data());
if (st != XF_OK) {
    // 逐位比较（不是 == 比较）：哨兵数组与出参缓冲必须**逐位**相同
    XF_ASSERT_TRUE(std::memcmp(y.data(), sentinel.data(), n * sizeof(double)) == 0);
}
```

| 要求 | 实现要点 |
|---|---|
| 哨兵值 | **`-1.0e30`**（**不用 NaN**、不用 0）——NaN 让"逐位相同"失去意义（判据 v1 §3 通用约定） |
| 比较方式 | **`memcmp`**（逐位）⇒ 能抓住"写了 `−0.0`"这类 `==` 看不出的差异 |
| 覆盖范围 | **每个出参**（向量缓冲、标量出参、因子句柄指针）都要预置并比对 |
| 因子入口 | 失败时 `*out` 仍为 `NULL`（**句柄不产生**）⇒ 断言 `out == nullptr` |
| 因子入口的输入 | `a` 也要比对（DC-33/DC-43：**输入缓冲逐位不变**）⇒ 预先留一份副本 `memcmp` |
| 求解入口 | `x` 保持原值（**不清零**）⇒ 哨兵 `memcmp` |
| `XF_OVERFLOW` | **唯一豁免**：允许写出部分结果 ⇒ 该码**不**做哨兵断言（只断言返回码） |

### 5.5 白盒 8 条的落点（**方法细节**；对应 §5.2 的 W 组 8 行）

| 判据 | 落点（`CaseWhiteboxFactors` 内） | 取因子通道 | 关键手法 |
|---|---|---|---|
| DCW-01 LU 残差 | `‖A_piv − L·U‖max / ‖A‖max ≤ tol` | 接缝 ① | `A_piv[i][j] = A[piv[i]][j]`；容差 `16·n·u` |
| DCW-02 LU 行列式 | 值 + **符号逐字相等** | 接缝 ① | 符号 = `(−1)^{循环分解奇偶} · sign(∏ u_ii)`（**不是**"数不在位个数"） |
| DCW-03 LDLᵀ 残差 | `‖A − L·D·Lᵀ‖max / ‖A‖max` | 接缝 ② | 重建 `L·D·Lᵀ` |
| DCW-04 LDLᵀ 行列式 | `∏ d_i` vs 精确 det（值 + 符号） | 接缝 ② | 精确 det 用 `Fraction` 提升 |
| DCW-05 QR 残差 | `‖A − Q·R‖max / ‖A‖max` | 接缝 ③ | **必须用 DS-1（8×8）/ DS-2（12×12）**（多反射子路径） |
| DCW-06 QR 正交性 | `‖QᵀQ − I‖max` | 接缝 ③ | 同上；`m ≥ n` 时 `QᵀQ` 是 n×n |
| DCW-07 R 三角性 | 严格下三角**逐位 `0.0`** | 接缝 ③ | `memcmp` 或 `== 0.0` + **符号位**检查（防 `−0.0`） |
| DCW-08 R 对角符号 | `R_ii ≥ 0.0`（零则 `+0.0`） | 接缝 ③ | 逐位比较符号位 |

⚠ **DCW-07 的 `-0.0` 陷阱**：`−0.0 == 0.0` 在 IEEE 下为**真** ⇒ 只用 `==` 断言**抓不到** `−0.0`
⇒ 断言须查**符号位**（自测 `trap.neg_zero_bits = 0x8000000000000000`），
或用 `memcmp` 与一份"全 `+0.0`"的期望缓冲比对。

⚠ **DCW-05/06 的数据集纪律**：`R_11 == 0` 恰好的 2×2 退化数据（DS-5a/5c）**只用一个反射子**
⇒ **会掩盖 Q 更新方向写反的 bug**（自测实证：修正前 DS-5b 残差 `8.000002`、DS-5a 仅 `2.220446e-16`）
⇒ **DCW-05/06 必须在多反射子数据集（DS-1/DS-2）上执行**，DS-5a 只用于 DC-45 的秩亏检出。

---

## 6. 数值风险清单

**R1 · 部分选主元的增长因子** — DCW-01；`04 篇` §3.1

- **触发**：实现误用"取第一个非零"而非"取最大绝对值"
- **处置**：选主元取 `|lu[i][k]|` 最大、**并列取行号最小**（冻结头已写明同款规则）；增长因子异常
  按 `04 篇` 的 `1e8` 阈值发 `XF_DIAG_NOTE`（**不阻断**）

**R2 · LDLᵀ 主元 ≤ 0 的判据** — DC-40

- **触发**：`s_j <= 0`
- **处置**：严格 `s_j > 0` 才继续；**不加**相对容差

**R3 · QR 的 R 对角符号规范化** — DCW-05 / DCW-08

- **触发**：`R_ii < 0`
- **处置**：**R 的整行 + Q 的对应列同时翻**（只翻对角元 ⇒ `Q·R ≠ A`）

**R4 · R 的零对角符号** — DCW-08

- **触发**：`R_ii == 0.0`
- **处置**：显式写 **`+0.0`**（`-0.0` 的位型是 `0x8000000000000000`）

**R5 · R 严格下三角显式清零** — DCW-07

- **触发**：反射子作用后残留 `≤ 4.440892e-16`
- **处置**：**先翻符号、后清零**，写 **`+0.0`**

**R6 · 零维边界** — DC-05 / DC-13 / DC-14 / DC-23 / DC-25 / DC-35

- **触发**：任一维数为 0
- **处置**：归约 ⇒ 出参 `0.0`；`y ← α·(...) + β·y` ⇒ **按 β 缩放**（`y ← β·y`）；
  外维 0 ⇒ `y` 不写；分解 ⇒ `XF_OK` + 空因子；三角求解 ⇒ 解逐位不变

**R7 · 1×1 边界** — DC-19 / DC-36 / DC-42 / DC-49

- **触发**：`n = 1`
- **处置**：LU：`L = [1]`、`U = [a₀₀]`；LDLᵀ：`d = a₀₀`；QR：`R = |a|`、`Q = sign(a)`
  ⇒ `a = −3` 时 `R = 3`、`Q = −1`

**R8 · β 缩放在内维为 0 时** — DC-13 / DC-23 / DC-25

- **触发**：`n = 0`（`Gemv`/`Symv`）或 `k = 0`（`Gemm`/`Syrk`）
- **处置**：**按 β 缩放**（不是"不写"）——判据 v1 用 `[1;2;3]`、`β = 0.5`
  ⇒ 期望 `[0.5;1;1.5]`，正是用来**区分**两种实现的

**R9 · NaN/Inf 的检测位置** — DC-09 / DC-20 / DC-57

- **触发**：输入含非有限值；或（`Nrm2`）平方和溢出
- **处置**：**入口前置扫描**输入（不写任何输出即返回 `XF_OVERFLOW`）；结果算完后**再判一次有限性**
  ⇒ 冻结头要求"输入**或结果**含非有限值返回 `XF_OVERFLOW`"

**R10 · 结果溢出（输入有限但结果非有限）** — 冻结头已定

- **触发**：`Nrm2` 的平方溢出、`Gemm` 的乘积溢出
- **处置**：结果非有限 ⇒ `XF_OVERFLOW`（且**不出参**）⇒ **须在写出出参之前判定**
  （`Nrm2` 头注明写"溢出为 Inf，此时返回 XF_OVERFLOW 且**不出参**"）

**R11 · 容差里 κ 的取法** — DC-31 / DC-39 / DC-44 / DC-48

- **触发**：全部精度判据
- **处置**：**两族用不同的 κ** ——
  直接解（LU/LDLᵀ）用 **`cond∞` 上界**（`TestSolve.cpp:165-195` 的 `CondInfBound` 口径）
  ⇒ 容差 `c₁₆·n·u·κ`；最小二乘用 **`κ₂`** ⇒ 容差 `32·ε·κ₂`（**不得用 κ²**，裁定 34）
- **注意**：κ₂ 只在**谱**意义下可得 ⇒ 测试侧须用独立的 SVD / 特征值 oracle

**R12 · `trans = T` 与 `uplo = UPPER` 路径无判据覆盖** — D-10 裁定 45 ③

- **触发**：调用方用 `trans = T` / `uplo = UPPER`
- **处置**：这几条入口**以 `DENSE-CASES-V2` 为准入条件**（D-10 裁定 45 ④）⇒ **先不实现**；
  `Syrk` 的 `trans = T` 还会把内积长度从 `n` 变成 `k` ⇒ 容差里的 `γ_{k+2}` 随之改变

**R13 · 求和序漂移** — DC-03 / DC-11 / DC-38 / DC-50 / DC-62

- **触发**：任何"分块 / 向量化 / 融合累加"改写
- **处置**：归约**下标升序串行**；禁并行归约树（DC-62）；`Dot` 直接复用 `XfVec_DotRaw`

**R14 · 两段式 vs 融合式的舍入差** — DC-12 / DC-21 / DC-24

- **触发**：`Gemv`/`Gemm`/`Syrk` 的 α 位置
- **处置**：统一"**α 是归约之外的后置标量**"：`C = α·s + β·C_old`
  （**不是** `C += α·A[i][p]·B[p][j]`）

**R15 · `Syrk` 的 `C_old` 不对称** — DC-24

- **触发**：调用方给了不对称的 `C_old`
- **处置**：两三角**各自独立计算** ⇒ 两三角不同 ⇒ 调用方前提（`C_old` 对称）写进 `@warning`

**R16 · 别名** — DC-10 / DC-29

- **触发**：`C` 与 `A`/`B` 重叠、`X` 与 `B` 重叠
- **处置**：**UB**（头注 `@warning`），**不作断言**（DC-29）；
  `Axpy` 的 `x == y` **允许**且须与"先拷贝再算"逐位相同（DC-10）

**R17 · `lda` 下界不足** — 冻结头（**无判据覆盖**）

- **触发**：`lda < n`（或 `ldb`/`ldc`/`ldx` 不足）
- **处置**：入口即判 ⇒ `XF_BAD_PARAM`（**不出参**）⇒ 该负路径**当前无判据覆盖**
  ⇒ 应归入 `DENSE-CASES-V2` 的补测范围（§9-8）

**R18 · QR 的 Q 更新方向** — DCW-05 / DCW-06

- **触发**：把 `Q = H_0···H_{k-1}` 写成左乘累积（得到**反序**的 Q）
- **处置**：累积量 `Z ← H_k·Z`（左乘）后 **Q = Zᵀ**；白盒残差判据必须用**多反射子**数据集
  （DS-1/DS-2）⇒ 2×2 退化数据**掩盖**该 bug（自测实证：修正前 DS-5b 残差 `8.000002`）

**R19 · 用 Gram 矩阵算 `σ_min`** — DC-45

- **触发**：按冻结头字面实现"`σ_min < rankTol`"时试图用 `σ_min = √λ_min(AᵀA)`
- **处置**：**不可行**（条件数平方 ⇒ 灾难性抵消；自测 DS-5b 的 Gram 行列式只剩 `9.094947e-13`，
  真值 `2⁻²⁰ = 9.536743e-07`）⇒ 用 **`min_i |R_ii| ≤ rankTol`**（不做 SVD）；
  该口径与 `σ_min` 口径在 DS-5a/5b/5c 上**结论一致**（自测 `decisions_agree = True`）
  ⇒ **实现口径待负责人确认**（§9-5）

---

## 7. 与既有公共面的关系

### 7.1 形态分界（裁定 37 / D-10 裁定 50；DC-58）

| 形态 | 矩阵 | 向量 | 入口族 | 存储 |
|---|---|---|---|---|
| **稀疏** | `XfMat` 句柄（CSR） | `XfField` 场 | `XfMat_SpMV` / `XfMat_Solve` … | 只存下三角（对称）/ 全存储（一般） |
| **场版本向量** | — | `XfField` 场 | `XfVec_Axpy` / `XfVec_Scal` / `XfVec_Dot`（`Oper.h:287/300/319`） | 场数据段 |
| **稠密** | **裸 `XfScalar*` 连续缓冲** | **裸 `XfScalar*` 连续缓冲** | `XfDense_*` | **行主序 + 显式 `lda`**；**对称矩阵整填且逐元素对称** |

- `XfDense_*` **一律裸 `XfScalar*`，不接 `XfField`**（裁定 37 ② / D-10 裁定 50）
  ⇒ ADR-0026 的场通道纪律**不适用**于稠密层。
- **命名不得与 `XfVec_*` 混**：既有 `XfVec_Axpy/Scal/Dot` 是**场**版本；
  裸缓冲核 `XfVec_AxpyRaw/ScalRaw/DotRaw` 在层内私有头 ⇒ 稠密公共入口是
  **"把既有内部核公开化"** ⇒ 公共面用 `XfDense_` 前缀**天然不冲突**（DC-58 的代码走查项）。
- ⚠ **对称矩阵的存储约定与稀疏相反**：稀疏只存下三角；稠密**必须整填且逐元素对称**
  ⇒ 调用方按稀疏习惯只填下三角 ⇒ `CheckSymmetry` **必然**报 `SHAPE`（DC-56，**这是契约要求，不是缺陷**）。
- ⚠ **长度责任在调用方**：裸指针查不出长度 ⇒ `SHAPE` 在稠密层近乎无用（裁定 37 ④；DC-59）⇒
  头注必须写明"调用方保证缓冲至少含 n 个元素"；**唯一**例外是 `lda` 下界（可判 ⇒ `BAD_PARAM`）。

### 7.2 与层内裸缓冲核的关系（**复用，不重写**）

- `src/Linalg/LinalgInternal.h` 已有 `XfVec_AxpyRaw` / `XfVec_ScalRaw` / `XfVec_DotRaw`
  （**定义于** `Sparse/Csr.cpp`）⇒ `XfDense_Axpy/Scal/Dot` **转发**这三个核
  ⇒ 稠密侧与稀疏侧**同源同位**，且**不产生第二份算术**（第二份算术 = 第二份漂移源）。
- ⚠ `Nrm2` **没有**对应既有核 ⇒ 新写（建议留在 Dense 实现 TU 内，**不扩**接缝面）。

### 7.3 `XF_LINALG_SINGULAR` 的**两义**（裁定 30）—— 落到注释与失败码

| 层 | 分解策略 | `SINGULAR` 的含义 | 落地位置 |
|---|---|---|---|
| **稠密** `XfDense_LuFactor` | **部分选主元** Doolittle | **真奇异**（选主元后仍遇零主元 ⇒ 行列式真为 0） | `Dense.h` 头注（**已写**）+ 各入口 `@retval` |
| **稀疏** `XfMat_Solve` | **无 pivot** | **遇零主元**（可能只是排列未选到好主元 ⇒ 未必真奇异） | 既有 `Sparse.h` 冻结头（**不改**） |

**实现层的落地要求**

1. `Dense.h` 头注**已写明**这两义（裁定 30 明文要求）⇒ 实现**不要改动**，只在实现里对齐。
2. **稠密层内 `SINGULAR` 还有 3 个同码不同义的位置**，各入口 `@retval` **已逐条列明**：
   ① `Trsv` / `Trsm`：**对角元为 0**；② `LdltFactor`：**非正定**（主元 ≤ 0，DC-40）；
   ③ `QrFactor`：**秩亏**（`|R_ii| ≤ rankTol`，DC-45，裁定 29）。
   ⇒ 同码的**共同上位语义**："**本次分解/求解无法给出唯一解**"（= `Status.h` 的"内核没干完"）。
3. **代码走查项**：稠密层**不得**出现 `XF_LINALG_ILL_COND`（裁定 27；DC-61）⇒ 头文件里
   `ILL_COND` 只允许出现在"**为什么不用它**"的说明里（冻结头已如此）。
4. ⚠ **失败码不新增**：`Status.h` **零改动**（裁定 29 / D-10 裁定 50：ABI 纯新增 26 条）。

### 7.4 过渡期的 `XF_NOT_IMPLEMENTED`（D-10 裁定 47）

- 本族按批次落地；**尚未落地的入口恒返 `XF_NOT_IMPLEMENTED`（MILD）且不出参**
  （与 `Iter.h`「未实现的 Krylov kind ⇒ `XF_NOT_IMPLEMENTED`」同款）。
- ⇒ 判据 v1 的"封闭码集"**只针对已落地入口**；落地并通过判据后，该入口的期望码集合恢复为 6 码。
- ⇒ **实现纪律**：每落地一个入口，**必须摘掉 `src/Linalg/Dense/Stub.cpp` 里的对应桩**
  （生成器拒绝覆盖手写实现文件）；否则会出现"桩盖住真实现"的假绿。

---

## 8. 「实现者须知」清单（12 条，每条一行 + 判据编号）

1. **R 的严格下三角必须显式写 `+0.0`**（不是"很小"、不是 `−0.0`）——DCW-07。
2. **R 的对角符号规范化必须整行一起翻**（R 的第 i 行 + Q 的第 i 列同时乘 `−1`）——DCW-05 / DCW-08。
3. **清零必须排在翻符号之后**（否则清零写成 `−0.0`，位型 `0x8000000000000000`）——DCW-07 / DCW-08。
4. **Q 的累积方向是 `Z ← H_k·Z` 后 `Q = Zᵀ`**（写反 ⇒ 反序的 Q ⇒ 残差判据炸）——DCW-05 / DCW-06。
5. **内维为 0 时 `y ← β·y`**（不是"不写"；`[1;2;3]`、`β=0.5` ⇒ `[0.5;1;1.5]`）——DC-13 / DC-23 / DC-25。
6. **失败时出参逐位保持哨兵 `-1.0e30`**（**不用 NaN**；用 `memcmp` 比，不用 `==`）——DC-60。
7. **求解失败绝不清零解向量**（`x` 保持调用方原值）——DC-34（ADR-04-10）。
8. **归约按下标升序串行折叠，禁并行归约树**；线程数不参与任何数值分支——DC-62 / DC-11 / DC-38。
9. **选主元取最大绝对值，并列取行号最小**（否则与 oracle 不逐位）——DCW-01。
10. **LDLᵀ 主元判据是严格 `> 0`**，不加相对容差——DC-40。
11. **秩亏判据用 `min·ε·‖A‖max` 与 `min|R_ii|`（不做 SVD）**，秩亏 ⇒ `SINGULAR`——DC-45（口径待确认，§9-5）。
12. **对称矩阵必须整填且逐元素对称**（`Symv`/`LdltFactor` **不带** `uplo`；只填下三角 ⇒ `CheckSymmetry` 必报 `SHAPE`）——DC-56 / DC-15。

---

## 9. 「待负责人裁定」清单（8 条，组员**无权自定**）

| # | 事项 | 本文档的建议 | 不裁定的后果 |
|---|---|---|---|
| 1 | **F1：`Trsm` 缺 `alpha`**（头注与 DC-26 都要 `α`） | 加 `XfScalar alpha`（rev2，ABI 同步再生成） | **DC-26 不可执行**；`Trsm` 无契约可实现 |
| 2 | **F2：`Trsm` 的 `m`/`n` 角色矛盾** | 改 BLAS 口径：`A` 为 **m×m**、`B`/`X` 为 m×n | `m ≠ n` 时形状不成立 ⇒ 两种解读 |
| 3 | **F3：`Gemv` 无 `trans`**（裁定 45 ② 说要挂） | **照冻结头执行**；差异登记在案 | 实现者自行加参数 ⇒ 破坏已冻结的 ABI |
| 4 | `CheckSymmetry` 在 `‖A‖max == 0`（全零矩阵）时返回什么 | `XF_OK`（平凡对称）⇒ 实现里特判 `amax == 0` | `0/0` = NaN ⇒ **全零矩阵被误判为不对称** |
| 5 | **QR 秩判据的可实施口径**（头写 `σ_min < rankTol`） | 用 **`min_i abs(R_ii) ≤ rankTol`**（不做 SVD） | 要么算 SVD（重），要么按字面算 Gram（错） |
| 6 | 维数上界（`n ≤ INT32_MAX`？）与越界时的返回码 | 限制 `INT32_MAX`；越界 ⇒ `XF_BAD_PARAM` | `piv` 用 `int32_t` ⇒ 超限即静默截断 |
| 7 | QR 因子**存瘦形 Q** 还是**存 Householder 反射子** | 存瘦形 Q（接缝成纯指针取值） | 接缝返回临时缓冲 ⇒ 所有权歧义 |
| 8 | `DENSE-CASES-V2` 的范围（含 `lda` 不足等新负路径） | 至少含 `trans×uplo` 全矩阵、每入口 `lda` 不足分支 | 涉 `trans`/`uplo` 的入口无判据覆盖（裁定 45 ④） |

---

*（本设计由 DENSE-IMPL 组员产出；未改任何公共头、`src/**`、`tests/**`、`tools/**` 或 CMakeLists，
未改任何 `D-*.md`、判据文档、`txt/**`、队列文件。临时脚本在 `build/`（已 gitignored），
**仓库根无残留**。`include/XF/Linalg/Dense.h` rev1 已由项目负责人冻结；本文档是对该冻结头的
实现落地指南，**不构成任何契约变更**。）*
