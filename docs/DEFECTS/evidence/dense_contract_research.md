# 稠密契约调研与用例设计（DENSE-CONTRACT）

> **交付定位**：供项目负责人**直接起草**冻结头 `include/XF/Linalg/Dense.h` 的调研报告 + 用例设计。
> **本报告不含公共头草稿**——按 ADR-0016（`txt/XF/21 篇:27`），冻结头是负责人的职责（接口先行），组员只出调研与用例设计。
> **本文件是本项唯一产出**（`docs/BACKLOG/queue.json:250-273` 的 DENSE-CONTRACT 条目把 `include/XF/Linalg/Dense.h` 与 `docs/ABI/XF_0.1.0-abi.txt` 划给负责人，本报告落在 `docs/DEFECTS/evidence/` 下，是该条目的**前置调研附件**）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向 DENSE-CONTRACT 队列条目，至 HEAD 该行号已落在「{」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。
> **只读依据**：`include/XF/Linalg/{Sparse,Oper,Precond,Backend}.h`、`include/XF/Math/Value.h`、`include/XF/Core/{Status,Mem,Field,Entity}.h`、`txt/XF/{04,19,21} 篇`、`docs/DEFECTS/README.md`、`tools/{plancheck,abi}.py`、`tests/Framework/{Assert,Numeric}.h`、`docs/BACKLOG/queue.json`。
> **未改任何公共头 / src / tests / tools / CMakeLists**。

---

## 0. 结论摘要（先行）

| 项 | 结论 | 依据 |
|---|---|---|
| **推荐入口数** | **19 个**（BLAS-1: 4 / BLAS-2: 3 / BLAS-3: 3 / LU: 2 / LDLᵀ: 2 / QR: 4 / 诊断: 1），另有 **4 个延后**（Swap / Rot / Ger / Syr2k）⇒ 上限 23 | §2；延后理由见 §2.8 |
| **切分方案** | **混合式**：BLAS 1/2/3 = 纯函数（调用方自持连续缓冲，零分配零状态）；LU/LDLᵀ/QR = **不透明因子句柄**（Arena 作用域） | §3；被否方案见 §3.1 |
| **存储布局** | **行主序、连续、无 `lda`/步长**；列主序只作实现内部打包 | `Value.h:69,74,81,94`；§3.4 |
| **通道（ADR-0026）** | Dense.h **不出现 `XfField` 参数** ⇒ 通道划分在稠密层**不适用**；调用方按通道取视图（输入 `XfField_View` / 输出 `XfField_ViewMut`） | `Core/Field.h:29-34,79,99`；§2.9 |
| **状态码** | **不新增任何状态码**：奇异→`XF_LINALG_SINGULAR`、形状→`XF_LINALG_SHAPE`、非有限→`XF_OVERFLOW`、病态/非对称→`XF_LINALG_ILL_COND` | `Status.h:123-125,149-156`；§5 冲突 1  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向`XF_LINALG_ILL_COND` 的定义行，至 HEAD 该行号已落在「/* ────────────────────────────────────────…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XF_LINALG_ILL_COND` 核对**。|
| **秩亏** | **不是失败，是被观测的结果**：因子成功 + 报告秩；唯一性不成立时求解入口报 `XF_LINALG_SINGULAR` | `Status.h:24-30`；`Oper.h:18-22` 的 probe/check 分工 |
| **判据条数** | **99 条**（19 入口 × 3 基线 = 57 + 边界/族特有 42） | §4.1 |
| **独立 oracle** | **9 类**（朴素循环 / 残差 / 正交性 / 已知解 / 行列式 / 精确秩 / 逐位确定性 / 固定数据生成 / 解析闭式） | §4.2 |
| **与既有契约冲突** | **11 处**（其中 **3 处需负责人裁定**：秩亏是否独立码、析构入口、稠密对称性检查是否自动做；**2 处需负责人改文档**） | §5 |
| **ABI 影响** | 新增头 ⇒ ABI 快照自动多一个 `# include/XF/Linalg/Dense.h` 块（19 条 `FN` + 枚举 + 类型行）；冻结后**只增不改** | `tools/abi.py:32-40,51-70`；§6 |

---

## 1. 契约现状取证

### 1.1 缺口是真的

- S1 退出条件 1.2 = 「稠密 BLAS 1/2/3 与 LU/LDLT/QR 可用」，验证方式 = 「**逐层验证算法**：GEMM 与解析对照、线性方程组与已知解」（`txt/XF/19 篇:36`）。
- `include/XF/Linalg/` 现有 6 个头：`Backend.h / Eigen.h / Oper.h / Ordering.h / Precond.h / Sparse.h` —— **没有稠密头**。⇒ 1.2 当前**无契约可依**（`queue.json:273` 的原话）。
- `04 篇` 确实有稠密设计（§2 三级分层、§2.2 微核、§2.3 打包、§3.1 分解算法表），但那是**设计意图**，不是可编译的契约。
- ⚠ **取证时点声明（重要）**：本报告写作期间 `include/XF/Linalg/Sparse.h` 被他人改到 **rev4（2026-10-20）**，其中与稠密层直接相关的三条是：①**删除**了「Solve 前做 1e-3 随机向量对称性抽查」（`Sparse.h:24-32`：理由是抽样违反确定性纪律、且与「只由调用方声明」自相矛盾、且每次求解加 O(nnz) 开销），显式校验改由 `Oper.h` 的 `XfMat_CheckSymmetry` 承担；②**补齐**了 `XfMat_Solve`/`XfMat_Factorize` 的失败矩阵（`Sparse.h:239-245`、`:266-269`），其中明确 `SINGULAR`(1)、`ILL_COND`(3)、`FILL_EXCEED`(6)、`NO_BACKEND`(8)、`BACKEND_CAP`(9) **早已存在**于 `Status.h`；③**分解入口不降级**（`Sparse.h:270-273`：降级只归 `XfMat_Solve`）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；（`Sparse.h` 的行号）成稿时该行号指向入口 `XfMat_Factorize` 的声明，至 HEAD 该行号已落在「* `XfCsr_LdltApplyRaw`）——那不是公共面入口。」一行，该断言内容在 HEAD **唯一命中**；（`Sparse.h` 的行号）成稿时该行号指向入口 `XfMat_Solve` 的声明，至 HEAD 该行号已落在「XF_ITER_BICGSTAB = 4, ///< 预条件双共轭稳定法（流固弱耦合常…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfMat_Factorize` / `XfMat_Solve` 核对**。
  ⇒ 本报告的全部行号与语义**以 rev4 为准**；§2 的状态码映射、§5 冲突 3/11、§2.5 的对称性检查论证均已按 rev4 重写。**注意 `Sparse.h:106` 的枚举注释是 rev4 的 stale 遗留**（§5 冲突 11）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 rev4 为准；成稿时该行号指向枚举 `XfMatSymmetry` 的注释行（原文「（由**调用方**声明，本层只做**抽样**校验）」），至 HEAD 该行号已落在文件头『变更』段 rev5 说明中部，而该枚举注释**已被 rev9 订正**为「本层**不推断、不抽查**、显式校验归 `Oper.h` 的 `XfMat_CheckSymmetry`」⇒ **本文 §5 冲突 11 所指的 stale 注释在 HEAD 已不存在（两处表述不再矛盾），请按枚举名 `XfMatSymmetry` 核对**。

### 1.2 既有契约给出的五条硬约束（起草时必须遵守）

| # | 约束 | 出处 |
|---|---|---|
| C1 | 公共面统一 `XfStatus` 返回 + 出参后置；**除 `XF_OVERFLOW` 外一切失败不写出参** | `Oper.h:317-341`；`Sparse.h:251-253`；`00 篇 §1.3` 转述  ⚠ **HEAD 现状（2026-10-25 复核于 HEAD `d613a05`）**：本文行号以 rev4 为准；成稿时该行号指向「求解失败绝不清零解向量」纪律句，至 HEAD 该行号已落在「#endif」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。|
| C2 | 数值"算不出来"**不是**状态码，走 report/outcome | `Status.h:24-30`；`Oper.h:339-340` |
| C3 | 选项/配置结构体一律 `structSize` **首字段**且 `== sizeof(X)`（不是 `>=`） | `Sparse.h:126,195`；`Precond.h:87`；`Backend.h:114,127`  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；（`Sparse.h` 的行号）成稿时该行号指向`structSize` 首字段声明，至 HEAD 该行号已落在「* 必须同码（D-06 裁定 4『以冻结头为准』+ D-08 裁定 16」一行，该断言内容在 HEAD 命中 **2** 处（**非唯一**）；（`Precond.h` 的行号）成稿时该行号指向`structSize` 首字段声明，至 HEAD 该行号已落在「* `XF_BAD_PARAM`（理由写的是『头文件冻结，只列」一行，该断言内容在 HEAD 命中 **4** 处（**非唯一**） ⇒ **本行结论不变，请按符号名 `structSize` 核对**。|
| C4 | 内存只经 `XfMem_*` / `XfArena_*`；**Arena 只支持整体释放**，不混用两套纪律 | `Mem.h:24-27,29-30` |
| C5 | 盒式头八字段齐全；「导出」清单与实际声明**双向一致**（P005/P006） | `plancheck.py:38,145-169` |

**C3 的重要推论（常被误读）**：`structSize` 在 XF 里**不是**向前兼容机制，而是**响亮的破坏探测器**——`Sparse.h:64-66` 明写「按旧头编译的调用方在入口即被 `XF_BAD_PARAM` 大声拒绝，而不是带着错位的描述符继续算」。所以**任何结构体增长都是破坏性变更**（`Sparse.h:57-70` 的 rev3 追加是**下一次 ABI 快照生成前**的特例，不是通例）。⇒ 冻结头的扩展位**不能**押在"以后往 opts 结构体里加字段"上（§6.3）。

### 1.3 既有 L2 状态码全景（稠密层可复用的全部资源）

`Status.h:123-125,149-156`：

| 码 | 语义（头注原文） | 稠密层用途 |
|---|---|---|
| `XF_LINALG_SINGULAR`（L2-1） | 直解遇零/近零主元，LU 分解失败 | **LU 零主元**、**LDLᵀ 非正主元**（`04 篇:144` 明写）、**QR 秩亏下的唯一性不成立** |
| `XF_LINALG_NO_CONVERGE`（L2-2） | Krylov/AMG 迭代未达容差 | 稠密层不用 |
| `XF_LINALG_ILL_COND`（L2-3） | 病态：条件数超阈值，解已不可信（**FATAL**） | 对称性不符（精确检查）；矩阵条件数超阈 |
| `XF_LINALG_SHAPE`（L2-4） | 矩阵形状/行归属不满足调用方前提 | **非方阵喂给 LU/LDLᵀ**、**GEMM 的 k 不一致** |
| `XF_LINALG_ORDER_REJECT`（L2-5） | 排序结果不满足前置条件（非方阵/空模式） | 属 `Ordering.h`，稠密层不用 |
| `XF_LINALG_PRECOND_APPLIC`（L2-7） | 预条件器不适用 | 不用 |
| `XF_LINALG_NO_BACKEND`（8）/ `BACKEND_CAP`（9） | 后端相关 | 不用 |
| `XF_LINALG_EIGEN_REALITY`（10）/ `EIGEN_BASIS`（11） | 特征相关 | 不用 |
| `XF_OVERFLOW`（Core-6） | 容量或数值溢出（含非有限值出现） | **输入含 NaN/Inf**（`Oper.h:88,109,125,145,163,200,275,289,304` 全部用它）  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向`XF_OVERFLOW` 的失败码用法，至 HEAD 该行号已落在「#ifndef XF_LINALG_OPER_H」一行，该断言内容在 HEAD 命中 **7** 处（**非唯一**） ⇒ **本行结论不变，请按符号名 `XF_OVERFLOW` 核对**。|
| `XF_BAD_PARAM`（Core-1） | 参数非法（含空指针/越界/非法枚举） | NULL 指针、负维数、非法枚举 |

**L2 段 1–11 已占满** ⇒ 稠密层若要新语义，**必须**占用 12 号，且 `Status.h` 已冻结（不可改）。这正是 §5 冲突 1 的由来。

---

## 2. 入口清单建议（核心）

### 2.0 总览

| 族 | 入口数 | 职责 | 形态 | 存储布局 | 是否需可写数据段 |
|---|---|---|---|---|---|
| **A · BLAS-1** | 4 | 向量级：axpy / scal / dot / nrm2 | 纯函数 | 连续行主序向量 | 输出段（调用方缓冲） |
| **B · BLAS-2** | 3 | 矩阵-向量：gemv / symv / trsv | 纯函数 | 连续行主序矩阵 + 向量 | 输出段 |
| **C · BLAS-3** | 3 | 矩阵-矩阵：gemm / syrk / trsm | 纯函数 | 连续行主序矩阵 | 输出段（C） |
| **D · LU** | 2 | 分解 + 求解 | 句柄 + 纯函数求解 | 输入连续 n×n；因子布局私有 | 输出段（解 x） |
| **E · LDLᵀ** | 2 | 分解 + 求解 | 句柄 + 纯函数求解 | 输入连续 n×n（下三角） | 输出段（解 x） |
| **F · QR** | 4 | 分解 + 最小二乘 + 施加 Q/Qᵀ | 句柄 + 纯函数 | 输入连续 m×n；Q/R 布局私有 | 输出段 |
| **G · 诊断** | 1 | 精确对称性检查 | 纯函数 | 连续 n×n | 无出参 |
| **合计** | **19** | | | | |

**统一前缀**：`XfDense_`（与任务书给定的 `XfDense_Gemv` / `XfDense_LuFactor` 一致；与 `Sparse.h` 的 `XfMat_` / `Oper.h` 的 `XfMat_`/`XfVec_` 同构——`Xf<层><模块>_<动作>`，模块名取 `Dense`）。

**不透明类型（3 个）**：

```c
typedef struct XfDenseLu   XfDenseLu;    /* LU 因子（部分选主元） */
typedef struct XfDenseLdlt XfDenseLdlt;  /* LDLᵀ 因子（无 pivot） */
typedef struct XfDenseQr   XfDenseQr;    /* QR 因子（Householder，R 对角非负） */
```

**枚举（1 个）**：

```c
typedef enum XfDenseUplo {
    XF_DENSE_LOWER = 0,   ///< 只用下三角（与 Sparse.h 的对称存储契约同侧） */
    XF_DENSE_UPPER = 1    ///< 只用上三角 */
} XfDenseUplo;
```

> **为什么需要 `XfDenseUplo`**：`Trsv` / `Trsm` 必须同时支持上/下三角（LU 的回代用 U、LDLᵀ 的前代用 L）。XF 的既有做法是**拆入口而非加 flag**——`Oper.h:101` 的 `XfMat_SpMV` 与 `Oper.h:172` 的 `XfMat_SpMVTranspose` 是两个独立入口，不是同一个入口加布尔参数。**只有"同一数学对象的不同三角"这一族**才用枚举（对照 `Backend.h:73-79` 的 `XfBackendKind` 枚举风格）。取值 2..7 留空，**追加即 ABI 安全**（`Status.h:273` 的"段内序号只追加"同理，枚举值追加不改既有值）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；（`Oper.h` 的行号）成稿时该行号指向入口 `XfMat_SpMV` 的声明，至 HEAD 该行号已落在「/* ── L2 段状态码 `XF_LINALG_SHAPE`（序号 4，永不复用）─…」一行，该断言内容在 HEAD **唯一命中**；（`Oper.h` 的行号）成稿时该行号指向入口 `XfMat_SpMVTranspose` 的声明，至 HEAD 该行号已落在「注释块收尾行（`*/`）」一行，该断言内容在 HEAD **唯一命中**；（`Backend.h` 的行号）成稿时该行号指向枚举 `XfBackendKind` 的定义，至 HEAD 该行号已落在「* `NOT_IMPLEMENTED` …）⇒ 读者须自己补前缀才能与 `Core/S…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfMat_SpMV` / `XfMat_SpMVTranspose` / `XfBackendKind` 核对**。

### 2.1 族 A · BLAS-1（4 入口）

```c
XfStatus XfDense_Axpy(int64_t n, XfScalar alpha, const XfScalar* x, XfScalar* y);
XfStatus XfDense_Scal(int64_t n, XfScalar alpha, XfScalar* x);
XfStatus XfDense_Dot(int64_t n, const XfScalar* x, const XfScalar* y, XfScalar* out);
XfStatus XfDense_Nrm2(int64_t n, const XfScalar* x, XfScalar* out);
```

| 入口 | 语义 | 正路径 | 负路径 | 布局 | 通道 |
|---|---|---|---|---|---|
| `Axpy` | y ← y + α·x | n ≥ 0，α 任意（**α == 0 是合法输入**，同 `Oper.h:290-291`） | n < 0 / x,y 为 NULL → `XF_BAD_PARAM`；含非有限值 → `XF_OVERFLOW` | 连续 | y 可写 |
| `Scal` | x ← α·x | 同上 | 同上 | 连续 | x 可写 |
| `Dot` | out = x·y | n ≥ 0；n == 0 ⇒ out = 0.0 | 同上 | 连续 | out 可写 |
| `Nrm2` | out = ‖x‖₂ | n ≥ 0；n == 0 ⇒ out = 0.0 | 同上 | 连续 | out 可写 |

**参数顺序依据**：`alpha`/`beta` 放最后（`Oper.h:101-102` 的 `XfMat_SpMV(mat, x, y, alpha, beta)` 同一形态）。`incx/incy`（BLAS 步长）**不暴露**——XF 全内核**没有**带步长的视图概念（`Core/Field.h:79-80` 的 `XfField_View` 给的是**扁平连续**缓冲，`Sparse.h` 的 CSR 值数组也是连续），引入步长会成为 XF 唯一的例外形态。扩展路径见 §6.3。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfMat_SpMV` 的参数顺序，至 HEAD 该行号已落在「/* ── L2 段状态码 `XF_LINALG_SHAPE`（序号 4，永不复用）─…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfMat_SpMV` 核对**。

**归约的确定性**：`Dot` / `Nrm2` 的求和顺序**固定为下标升序、串行**，不得用并行归约树——`Oper.h:305-310` 写明「点积是典型的可并行归约算子，而并行归约树的折叠顺序随线程调度变化 ⇒ 结果逐位不同 ⇒ G8 门禁红」，XF 的做法是单线程按序串行折叠。`04 篇:51`（ADR-04-6）进一步要求**域内 BLAS-3 与 frontal 分解单线程**。

### 2.2 族 B · BLAS-2（3 入口）

```c
XfStatus XfDense_Gemv(int64_t m, int64_t n, const XfScalar* a, const XfScalar* x,
                      XfScalar* y, XfScalar alpha, XfScalar beta);
XfStatus XfDense_Symv(int64_t n, const XfScalar* a, const XfScalar* x,
                      XfScalar* y, XfScalar alpha, XfScalar beta);
XfStatus XfDense_Trsv(int64_t n, const XfScalar* a, const XfScalar* b,
                      XfScalar* x, XfDenseUplo uplo);
```

| 入口 | 语义 | 正路径 | 负路径 | 布局 |
|---|---|---|---|---|
| `Gemv` | y ← α·A·x + β·y，A 为 **m×n 行主序** | m,n ≥ 0；m == 0 或 n == 0 ⇒ 合法空操作（不写 y） | m/n < 0、指针 NULL → `XF_BAD_PARAM`；**x 的长度须 == n**（调用方保证，因 x 是裸指针无长度）⇒ 长度由契约而非运行时检查；非有限 → `XF_OVERFLOW` | A 行主序连续 |
| `Symv` | y ← α·A·x + β·y，A 对称，**只读下三角** | 同上 | 同上 | A 行主序连续（下三角） |
| `Trsv` | 解 A x = α·b，A 为 n×n 三角 | n ≥ 0；**无 α 参数**（求解不是"乘"，BLAS 的 `trsv` 亦无 α） | A 奇异/近奇异（对角元为 0）→ `XF_LINALG_SINGULAR`；uplo 枚举越界 → `XF_BAD_PARAM` | A 行主序连续 |

> **为什么 `Symv` 只读下三角**：`Sparse.h:109` 的对称存储契约是「对称正定（结构刚度）——直解只存下三角，内存/时间近半」，`Oper.h:94-98` 进一步警告「对称矩阵的上三角**被静默忽略**」。稠密层沿用同侧（**下三角权威**），避免同一内核里出现"稠密读上三角、稀疏读下三角"的对立约定。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；（`Sparse.h` 的行号）成稿时该行号指向对称存储契约「只存下三角」，至 HEAD 该行号已落在「* ④ **连带订正 @warning**：本层**无后端注册表** ⇒ 超限**不降…」一行，该断言内容在 HEAD **唯一命中**；（`Oper.h` 的行号）成稿时该行号指向对称存储告警「上三角被静默忽略」，至 HEAD 该行号已落在「#include "XF/Math/Value.h" // XfScalar（L1 标…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XF_MAT_SYMMETRIC` 核对**。
> **为什么不给 `Symv` 配精确对称性检查**：检查是 O(n²)，而 `Symv` 本身也是 O(n²) ⇒ 检查会让热路径成本翻倍。精确检查放在**两个不敏感的地方**：`XfDense_LdltFactor`（O(n³) 分解，O(n²) 检查可忽略）与独立诊断入口 `XfDense_CheckSymmetry`（§2.7）。

### 2.3 族 C · BLAS-3（3 入口）

```c
XfStatus XfDense_Gemm(int64_t m, int64_t n, int64_t k, const XfScalar* a,
                      const XfScalar* b, XfScalar* c, XfScalar alpha, XfScalar beta);
XfStatus XfDense_Syrk(int64_t n, int64_t k, const XfScalar* a, XfScalar* c,
                      XfScalar alpha, XfScalar beta);
XfStatus XfDense_Trsm(int64_t m, int64_t n, const XfScalar* a, const XfScalar* b,
                      XfScalar* x, XfScalar alpha, XfDenseUplo uplo);
```

| 入口 | 语义 | 形状 | 负路径 |
|---|---|---|---|
| `Gemm` | C ← α·A·B + β·C；A 为 **m×k**，B 为 **k×n**，C 为 **m×n**（均行主序连续） | m,n,k ≥ 0 | 负维数/NULL → `XF_BAD_PARAM`；**k 不一致（A 的列数 ≠ B 的行数）→ `XF_LINALG_SHAPE`**；非有限 → `XF_OVERFLOW`；**C 不得与 A/B 重叠**（`@warning`，同 `Oper.h:129-130` 的别名告警）  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向别名（重叠）告警，至 HEAD 该行号已落在「* @param[out] y 输出/累加向量场（`beta == 0` 时覆写，否则…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。|
| `Syrk` | C ← α·A·Aᵀ + β·C；A 为 **n×k**，C 为 **n×n** | n,k ≥ 0 | 同上；**C 的两个三角都被写成相同值**（不做"只写一半"的未定义区，见下） |
| `Trsm` | X ← α·A⁻¹·B；A 为 **n×n 三角**，B 为 **n×m**，X 为 **n×m** | n,m ≥ 0 | A 奇异 → `XF_LINALG_SINGULAR`；uplo 越界 → `XF_BAD_PARAM`；B/X 别名 → UB（`@warning`） |

> **`Syrk` 写满两个三角的理由**：稀疏层因内存紧张只存一半，稠密层没有这个约束；写满两个三角**消灭了"未定义区"**——若只写下三角，调用方若随后拿 C 去做 `Gemm` 就会读到上三角的垃圾，而契约还得专门写一句"上三角内容未定义"。稠密多写 n²/2 个 double 的代价可忽略（对比 `04 篇:104-108` 讲打包省的是 cache 访存，不是元素个数）。
> **打包是实现内部的事**：`04 篇:104-108` 论证「Level-3 若直接按行主序从原矩阵取 B 片段，算术强度从 O(1) 塌到 O(1/lda)」⇒ 实现**必须**在内部打包（列优先打包块），但**公共面不暴露 `lda`**——打包后的缓冲区是实现私有的（§3.4）。
> **XF 自研 `gemm` 面向小 k**：`04 篇:130-133` 指出「稀疏求解器里 `gemm` 的规模由超节点宽度决定（k = 30–100，远小于 BLAS 调优阈值 n ≥ 200）⇒ XF 自研的 `gemm` 面向小 k，微核内不做 k 方向展开而全部展开进寄存器累加」。⇒ 公共面**不暴露**微核尺寸/ISA 选择（`04 篇:98-102`：编译期 `#if` 分发，**运行时按 CPUID 选择会让同一二进制在不同机器上走不同代码路径**）。

### 2.4 族 D · LU（2 入口）

```c
XfStatus XfDense_LuFactor(XfArena* arena, const XfScalar* a, int64_t n,
                          XfDenseLu* out);
XfStatus XfDense_LuSolve(const XfDenseLu* lu, const XfScalar* b, XfScalar* x);
```

- **算法冻结**：部分选主元 Doolittle（`04 篇:143`「LU（一般方阵）| 部分选主元 Doolittle | 2/3 n³ | 稳定（增长因子受控）| 超节点内部」）。选主元策略**不作为参数暴露**——同 `Precond.h:18-21` 的理由：「把算法冻结在契约里，换来的是『同一矩阵在任何调用方手里构出同一层次』」。
- **形状**：n×n 行主序连续。**非方阵无法表达**（矩阵就是一个 n×n 缓冲）⇒ 契约层面用"非方阵 ⇒ `XF_LINALG_SHAPE`"表述（见 §2.9 的统一规则：调用方若拿 m×n 的缓冲来喂，形状不符按 `XF_LINALG_SHAPE` 拒；实现若接受显式 m,n 两参数则非方阵直接被拒）。
- **正路径**：n ≥ 1，A 可逆 ⇒ XF_OK，因子句柄有效。
- **负路径**：
  - A 奇异（零主元或近零主元）⇒ **`XF_LINALG_SINGULAR`**（`Status.h:123` 原文即「直解遇零/近零主元，LU 分解失败」）；**因子句柄不产生**（`out` 保持原值/NULL）⇒ 调用的输入缓冲**完好无损**（这正是选句柄式而非就地式的关键理由，§3.1）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向`XF_LINALG_SINGULAR` 的定义行，至 HEAD 该行号已落在「/* ────────────────────────────────────────…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XF_LINALG_SINGULAR` 核对**。
  - n == 0 ⇒ XF_OK，因子句柄为空（阶数 0），`LuSolve` 对空 rhs 保持 x 原值。
  - `arena`/`a`/`out` 为 NULL，或 n < 0 ⇒ `XF_BAD_PARAM`。
  - A 含 NaN/Inf ⇒ `XF_OVERFLOW`。
  - Arena 分配失败 ⇒ `XF_OOM`（`Mem.h:142`；`Sparse.h:266` 同款：「内存超限返回 XF_OOM（**不静默降级**）」）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfMat_Factorize` 的 `@return` 行（「内存超限返回 XF_OOM（**不静默降级**，由调用方决定）」），至 HEAD 该行号已落在枚举 `XfSolverKind` 的首个成员（`XF_DIRECT_LU`）一行，而该 `@return` 句仍在 `XfMat_Factorize` 的 `@return` 段内（**不静默降级** 一语未变）⇒ **本行结论不变，请按符号名 `XfMat_Factorize` 核对**。
- **求解**：`LuSolve(lu, b, x)` 解 A x = b。**失败绝不清零 x**（`Sparse.h:251-253` / ADR-04-10「求解失败绝不清零解向量」的同款纪律：上层若误用"半解"继续非线性迭代，表现为"收敛到错误答案"）。x 与 b 别名（原地）是否允许 ⇒ 建议**允许**（同 `Oper.h:279-280` 的 `XfVec_Axpy`），但契约要写明"逐元素处理 ⇒ 与先复制再算逐位相同"。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向「求解失败绝不清零解向量」纪律句，至 HEAD 该行号已落在「#endif」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。

### 2.5 族 E · LDLᵀ（2 入口）

```c
XfStatus XfDense_LdltFactor(XfArena* arena, const XfScalar* a, int64_t n,
                             XfDenseLdlt* out);
XfStatus XfDense_LdltSolve(const XfDenseLdlt* ldlt, const XfScalar* b, XfScalar* x);
```

- **算法冻结**：无 pivot 的 Cholesky 变体（`04 篇:144`），**要求 A 严格 SPD**。
- **对称性检查（稠密层独有的能力）**：`LdltFactor` 在分解前做 **O(n²) 精确对称性检查**（相对 O(n³) 分解可忽略），发现 A ≠ Aᵀ ⇒ **`XF_LINALG_ILL_COND`**（与 `Oper.h:211` 的 `XfMat_CheckSymmetry` 及 `Sparse.h:245` 的失败矩阵**同一码**，理由见 §5 冲突 3）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfMat_Solve` 的 `@return` 失败矩阵末行（「对称性声明与矩阵结构矛盾返回 `XF_LINALG_ILL_COND`」），至 HEAD 该行号已落在 include 守卫块内（`#include "XF/Core/Handle.h"` 一行），而该条**仍在** `XfMat_Solve` 的 `@return` 段内（**但码已由 rev12 订正为 `XF_LINALG_SHAPE`**，原写的 `XF_LINALG_ILL_COND` 在该头中已被标为**旧事实**）⇒ **本行所据的「同一码」口径在 HEAD 已不成立，请按 rev 标识与码名 `XF_LINALG_SHAPE` 核对**。
  ⚠ **这条与 `Sparse.h` rev4 的"本层不推断、不抽查"是否冲突？——不冲突，但必须写清理由**：`Sparse.h:24-32` 删除的是**随机抽样**（三条理由：抽样点随调用变 ⇒ 违反确定性；抽样本身是推断；每次求解加 O(nnz) 开销）。稠密层的**精确全量比较**三条都不占：①全量比较是确定性的（同一输入恒同结论）；②它不是"从样本推断"，而是**直接验证调用方声明的前置条件**；③O(n²) 相对 O(n³) 分解可忽略。⇒ **建议保留自动精确检查**，但头注必须写明它与 rev4 的关系；若负责人要求"稠密层也不自动做"，则降级为"仅提供显式入口 `XfDense_CheckSymmetry` + 头注警告"（§7 裁定点 8）。
- **负路径**：
  - A 非正定（主元 ≤ 0）或奇异 ⇒ **`XF_LINALG_SINGULAR`**（`04 篇:144` 原文：「需矩阵**严格** SPD；否则 XF_LINALG_SINGULAR」）。
  - A 非对称 ⇒ `XF_LINALG_ILL_COND`（上条）。
  - n == 0 ⇒ XF_OK，空因子。
  - NULL / n < 0 ⇒ `XF_BAD_PARAM`；含非有限值 ⇒ `XF_OVERFLOW`；Arena 不足 ⇒ `XF_OOM`。
- **边界提醒（必须写进头注）**：`04 篇:151-154` 指出「对称不定矩阵纯 LDLᵀ 在此时给出『雅可比半正定』的错误诊断」⇒ 契约须明写「**对称不定矩阵应改用 `XfDense_LuFactor`**」。Bunch–Kaufman 本次**不入 0.1.0**（§5 冲突 8、§7 裁定点 6）。

### 2.6 族 F · QR（4 入口）

```c
XfStatus XfDense_QrFactor(XfArena* arena, const XfScalar* a, int64_t m, int64_t n,
                           XfScalar rankTol, XfDenseQr* out, int64_t* rankOut);
XfStatus XfDense_QrSolve(const XfDenseQr* qr, const XfScalar* b, XfScalar* x);
XfStatus XfDense_QrApply(const XfDenseQr* qr, const XfScalar* x, XfScalar* y);
XfStatus XfDense_QrApplyT(const XfDenseQr* qr, const XfScalar* x, XfScalar* y);
```

- **算法冻结**：Householder（`04 篇:146`），XF 用途 = 「最小二乘（模态的 Galerkin 正交化）」。
- **R 的对角符号约定（必须冻结）**：**`R_ii ≥ 0`**（零则取 `+0.0`）。理由三条：
  1. LAPACK 的 `dgeqrf` **不**规范 R 的对角符号 ⇒ 若沿用"任意符号"，同一矩阵的分解结果有 2ⁿ 种等价形式，**无法写独立 oracle**（§4.2 的秩/正交性判据会失去唯一参照）。
  2. 规定非负后 QR 分解**唯一**（给定 A 与正对角约定），输出是**规范化**的 ⇒ 可逐位复现、可跨实现对拍。
  3. 实现侧成本极低：发现 `R_ii < 0` 时把 R 第 i 行与 Q 第 i 列同乘 −1。
- **`rankTol` 语义**：`rankTol == 0` ⇒ 默认 `min(m,n) · eps_mach · ‖A‖_max`（标准秩判据）。**不得**在公共头 include `<float.h>` 取 `DBL_EPSILON`——XF 的既有做法是**写死常量**（`Value.h:51-54` 的 `XF_MATH_NOISE_FLOOR 1.4901161193847656e-8` 就是这么写的）。建议 `Dense.h` 自带一个 `XF_DENSE_EPS_MACH`（或直接复用 `XF_MATH_NOISE_FLOOR`）。
- **秩亏的处理（关键设计决定）**：
  - `QrFactor` 对秩亏矩阵**成功**（`XF_OK`），并通过 `rankOut`（可空出参，同 `Sparse.h:258` 的 `XfSolveReport* report` 可空风格）报告估计秩 `< min(m,n)`。
  - **理由**：`Status.h:24-30` 要求把"数值失败"与"状态码"严格分离；秩亏是**矩阵的性质**（数据事实），不是内核失败。而 `Oper.h:18-22` 明确给出了 XF 处理这类"数据事实但需要被看见"情形的范式：**拆成 probe（查，恒成功，填出参）与 check（校，不符即报错）两个入口**。秩亏用"成功 + 出参"表达，正是 probe 侧语义。
  - `QrSolve` 在秩亏因子上的行为 ⇒ **`XF_LINALG_SINGULAR`**（最小二乘解不唯一，调用方必须自己决定：拒绝 / 取最小范数解）。
- **`QrApply` / `QrApplyT` 为何是两个入口而非一个带 flag 的入口**：同 `Oper.h:172` 的 `XfMat_SpMVTranspose` 独立入口先例；且 `04 篇:168-170` 强调方向写错的后果是「收敛因子看起来正常，但网格迭代不收敛」——把方向做成显式入口名，可读性上杜绝误用。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfMat_SpMVTranspose` 的声明，至 HEAD 该行号已落在「注释块收尾行（`*/`）」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfMat_SpMVTranspose` 核对**。
- **`QrApply` 能否由调用方用 `Gemv` 代劳？不能**：Q 存在**不透明句柄**内，布局是实现私有的（否则等于在公共契约里冻结第二套矩阵布局）。故提供施加入口，与 `Precond.h:205` 的 `XfPrecond_Apply`（"施加"是 XF 的一等动词）同构。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfPrecond_Apply` 的声明，至 HEAD 该行号已落在「* M⁻¹ 对称性相反：**对称一致模式**（对称**声明**的矩阵上」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfPrecond_Apply` 核对**。
- **负路径**：
  - m < 1 或 n < 1 ⇒ `XF_BAD_PARAM`；m/n 的其它负值同理。
  - **`m < n`（欠定）**：`QrFactor` **允许**（正交化一个冗余基是真实需求，如 §2.6 的 Galerkin 正交化）；但 `QrSolve` 在 m < n 时 ⇒ **`XF_LINALG_SHAPE`**（解不唯一，与秩亏不同类：欠定是**形状**问题，秩亏是**数值**问题）。
  - 含非有限值 ⇒ `XF_OVERFLOW`；Arena 不足 ⇒ `XF_OOM`；NULL 指针 ⇒ `XF_BAD_PARAM`。

### 2.7 族 G · 诊断（1 入口）

```c
XfStatus XfDense_CheckSymmetry(int64_t n, const XfScalar* a, XfScalar tol);
```

- 精确检查（O(n²)）：`|a_ij − a_ji| ≤ tol · max(|a_ij|, |a_ji|)`，`tol == 0` ⇒ 默认 `XF_MATH_NOISE_FLOOR`。
- 语义对齐 `Oper.h:211` 的 `XfMat_CheckSymmetry`（**不出参**，不符即报错）**且返回码相同**（`XF_LINALG_ILL_COND`）——理由见 §5 冲突 3。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfMat_CheckSymmetry` 的声明，至 HEAD 该行号已落在「* @note **每列仍是独立 SpMV**，列间不共享累加器：AMG 粗层求解要把…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfMat_CheckSymmetry` 核对**。
- 为什么需要独立入口：稀疏层的对称性校验是**显式、按需调用**的（`Sparse.h:24-32` 的 rev4 已把"自动抽样"删掉，改由 `Oper.h` 的 `XfMat_CheckSymmetry` 承担；`Oper.h:176-211` 把它拆成 probe/check 两入口）；而稀疏层**只能抽样**（O(nnz) 等价代价），稠密层能做**精确**判定 ⇒ 这是稠密层**多出来的一项能力**，也是"稠密矩阵不该走稀疏路径"的一个实证。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfMat_CheckSymmetry` 的声明，至 HEAD 该行号已落在「* @brief 多右端块乘 Y ← A·X（逐列独立，Y 的列序与 X 的列序一一对…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfMat_CheckSymmetry` 核对**。

### 2.8 延后清单（4 个，不进 0.1.0）

`04 篇:72-76` 的三级分层表列了完整算子集。下列 4 个**建议延后**（理由逐条给出，不写空话）：

| 延后入口 | 04 篇 出处 | 延后理由 |
|---|---|---|
| `XfDense_Swap` | `04 篇:74` Level-1 列表 | XF 内部无调用方；交换只在 QR 的列交换策略里出现，而 04 篇 的 QR 已定 Householder（`04 篇:146`）⇒ 内部量，不入公共面 |
| `XfDense_Rot` | `04 篇:74` Level-1 列表 | 同上：Givens 旋转只在 Givens-QR 内部出现，而 QR 已定 Householder ⇒ 内部量 |
| `XfDense_Ger` | `04 篇:75` Level-2 列表 | rank-1 更新只服务于 QR/迭代精修的**内部**路径；XF 现有调用方无一处需要对外的 GER |
| `XfDense_Syr2k` | `04 篇:76` Level-3 列表 | C ← α(ABᵀ+BAᵀ)+βC 可由两次 `Syrk` 组合表达（n 个 syrk 的组合）；XF 无直接调用方 |

**若负责人把 19 篇 1.2 读作"必须覆盖 04 篇 §2.1 全表"**：追加这 4 个 ⇒ 入口数 23。**追加位置放在各族块尾**，布局与 ABI 影响不变（`tools/abi.py:51-70` 只是按头文件顺序追加 `FN` 行）。这 4 个是**纯增量**，将来补进来**不改动**已冻结入口的语义 ⇒ 现在延后的代价接近零。

### 2.9 统一规则（逐入口适用，起草时直接抄进头注）

**R1 · 维数 0 = 合法空操作**。`n/m/k == 0` ⇒ `XF_OK` 且**不写任何元素**；有标量出参者（`Dot`/`Nrm2`）写 `0.0`。
　依据：`Mem.h:86`（`size == 0` 返回 NULL **且 st 为 XF_OK**，"合法的空块"）、`Oper.h:290-291`（`alpha == 0` 是合法输入，"把它当参数错误拦掉会在残差清零这类路径上制造假失败"）。XF 的取向是**不把退化输入当错误**。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向「`alpha == 0` 是合法输入」的 `@note`，至 HEAD 该行号已落在「* @param[in] domainNums 域数（须与建模式时声明的 `XfMat…」一行，该断言内容在 HEAD 命中 **2** 处（**非唯一**） ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。

**R2 · 维数 1 = 必须正确，不是特例分支**。所有 1×1 路径都要有专门判据（1×1 LU：L = [1]、U = [a₀₀]；1×1 LDLᵀ：d = a₀₀；1×1 QR：R = |a₀₀|、Q = sign(a₀₀) ⇒ 这条判据同时**钉死了 R 的符号约定**）。

**R3 · 负维数 / NULL ⇒ `XF_BAD_PARAM`**。

**R4 · 形状不符 ⇒ `XF_LINALG_SHAPE`**（非方阵喂 LU/LDLᵀ、GEMM 的 k 不一致、QR 欠定求解）。依据 `Status.h:149`「矩阵形状/行归属不满足调用方前提」。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向`XF_LINALG_SHAPE` 的定义行，至 HEAD 该行号已落在「* 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XF_LINALG_SHAPE` 核对**。

**R5 · 非有限值 ⇒ `XF_OVERFLOW`**（输入含 NaN/Inf）。`XF_OVERFLOW` 是**唯一**允许写出部分结果的码（`Oper.h:337-338`「它允许写出已算出的部分结果，因为溢出后部分结果比原值更有诊断价值」）；其余一切失败**保持出参原值**。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向「允许写出已算出的部分结果」的 `@note`，至 HEAD 该行号已落在「* `XfMat_RowOwner` 逐行判定，而不是改写归属数组。」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。

**R6 · 失败不写出参**（C1）。**因子类入口的入参是 `const XfScalar*`** ⇒ 失败时调用方的输入缓冲**逐位不变**，这是"失败不写出参"在稠密层的落地方式（§3.1 的决定性论据）。

**R7 · 求解失败不清零解向量**（`Sparse.h:251-253`）。`LuSolve`/`LdltSolve`/`QrSolve` 失败时 `x` 保持调用方原值。 ⚠ **HEAD 现状（2026-10-25 复核于 HEAD `d613a05`）**：本文行号以 rev4 为准；成稿时该行号指向「求解失败绝不清零解向量」纪律句，至 HEAD 该行号已落在「#endif」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。

**R8 · 别名规则必须逐入口写明**：`Gemm` 的 C 不得与 A/B 重叠；`Trsm` 的 X 不得与 B 重叠；`Axpy`/`Scal` 允许 x == y（原地）；`LuSolve` 等允许 x == b。

**R9 · 长度责任**：裸指针入口**无法**在运行时校验 x 的长度（只知道 n）⇒ 契约须写明"调用方保证 x 至少含 n 个元素"，并在 `@warning` 里说明越界读的后果（`Oper.h:89-90` 对 `XF_LINALG_SHAPE` 的说明同款：长度错配"在超大模型上表现为越界读，必须在入口拦"——但裸指针入口**拦不了**，只能靠契约与调用方自觉，这条局限要在头注里说破）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向「在超大模型上表现为越界读，必须在入口拦」的 `@warning`，至 HEAD 该行号已落在「#define XF_LINALG_OPER_H」一行，该断言内容在 HEAD **无对应**（已消失或已改写） ⇒ 本行所引的散文在 HEAD 该头**已无对应** ⇒ **该「同款」对照口径在 HEAD 已不可复核** ⇒ 请按符号名 `XF_LINALG_SHAPE` 核对。

**R10 · 线程与确定性**：本层全部入口**单线程**，线程数不参与任何数值分支（`04 篇:64` D4：「线程数**不得**出现在任何数值公式的分支里」）；归约按下标升序串行折叠（`Oper.h:305-310`）。

### 2.10 建议的「导出」清单字符串（可直接粘贴进盒式头）

```
 *  导出:   XfDenseUplo、XfDenseLu、XfDenseLdlt、XfDenseQr、
 *          XfDense_Axpy、XfDense_Scal、XfDense_Dot、XfDense_Nrm2、
 *          XfDense_Gemv、XfDense_Symv、XfDense_Trsv、
 *          XfDense_Gemm、XfDense_Syrk、XfDense_Trsm、
 *          XfDense_LuFactor、XfDense_LuSolve、
 *          XfDense_LdltFactor、XfDense_LdltSolve、
 *          XfDense_QrFactor、XfDense_QrSolve、XfDense_QrApply、XfDense_QrApplyT、
 *          XfDense_CheckSymmetry
```

**为什么这份清单能过 P005/P006**：`plancheck.py:150` 用 `\b(Xf[A-Za-z0-9_]+)\b` 抽取清单里的符号，`:154-164` 收集已声明符号（函数声明、`typedef` 名、枚举名、带体结构体名、函数指针 typedef、`#define Xf*`）。本清单**恰好**等于 `Dense.h` 将要声明的全部 `Xf*` 符号，且： ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向抽取 `Xf*` 符号的正则，至 HEAD 该行号已落在「"""P005/P006：『导出』清单与实际声明双向一致（幽灵 API 的静态前置检查）」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。
- 枚举**值** `XF_DENSE_LOWER/UPPER` 以 `XF_` 开头，**不匹配** `\bXf[A-Za-z0-9_]+\b`（第二个字符大小写不符）⇒ **不需要**进清单（对照：`Oper.h:65` 的 `XF_LINALG_SHAPE` 同样不在其「导出」清单里）。
- `XF_MAKE_STATUS` 若被用到也不必进清单（首字母大写 `XF_`）。
- 盒式头八字段（`文件/模块/职责/版权/依赖/导出/不变量/线程`）缺一即 P004 判红（`plancheck.py:38`）。

**建议的头 include 集（最小依赖）**：`XF/Core/Status.h`（状态码）、`XF/Core/Mem.h`（`XfArena`）、`XF/Math/Value.h`（`XfScalar`）、`XF/Core/Entity.h`（若需要 `XfValueKind`；不需要则省）。
**⚠ 建议 `Dense.h` **不** include `XF/Linalg/Sparse.h`**：稠密层对稀疏层**零依赖**——`XfMatSymmetry` 的用途（对称性声明）在稠密层由**入口选择**承担（`Symv` vs `Gemv`、`LdltFactor` vs `LuFactor`），不需要引入稀疏存储契约；好处是稠密头不因稀疏头变化而变动，且 depscan 看到的是干净 DAG。

---

## 3. 为什么这样切分（方案对比与推荐）

### 3.1 三个候选方案

| | **方案 A（推荐）· 混合式** | 方案 B · 全部句柄式 | 方案 C · 全部纯函数式 |
|---|---|---|---|
| BLAS 1/2/3 | 纯函数，调用方自持连续缓冲 | 句柄（`XfDense` 矩阵对象） | 纯函数 |
| LU/LDLᵀ/QR | 不透明因子句柄（Arena 作用域） | 同一矩阵句柄内做分解 | 调用方自持因子缓冲（LU 覆盖 A、LDLᵀ 写 D、QR 写 Q/R） |

### 3.2 逐维对比

| 维度 | 方案 A | 方案 B | 方案 C |
|---|---|---|---|
| **热路径代价** | BLAS 零间接、零分配；分解只付一次因子存储 | 每个 BLAS 调用多一次句柄解析 + 可能的打包/解包拷贝 | 同 A |
| **打包收益**（`04 篇:104-108` 论证 BLAS-3 打包快 3–5×） | **保住**：实现从调用方的行主序缓冲直接打包，不要求调用方先转置 | **受损**：调用方得把行主序数据搬进句柄，多一次拷贝 ⇒ 抵消打包收益 | 保住 |
| **符号/数值分离复用**（ADR-04-5，`Sparse.h:274-276`「单增量成本降至约 1/3」） | **部分保住**：稠密分解的符号工作极小（稠密⇒模式即全），真正的复用收益在稀疏层 ⇒ 稠密层不需要 | 保住 | **丢掉**：每次求解都要重新分解（调用方自己管因子）  ⚠ **HEAD 现状（2026-10-25 复核于 HEAD `d613a05`）**：本文行号以 rev4 为准；成稿时该行号指向「单增量成本降至约 1/3」性能杠杆句，至 HEAD 该行号已落在「/// 稀疏矩阵描述（建模式契约）[STABLE]」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。|
| **失败不写出参**（C1） | **完全保住**：因子入口入参 `const` ⇒ 失败时输入缓冲逐位不变 | 保住 | **破**：就地式分解失败时调用方的 A 已被部分覆盖 ⇒ 契约必须写"失败时缓冲内容未定义"，直接违反 C1 的精神 |
| **存储契约冻结风险** | 低：因子布局私有（不透明句柄） | 低 | **高**：调用方要自己决定"LU 覆盖 A 还是 L/U 分开？置换放哪？QR 的 Q 是 m×n 还是 Householder 向量？"——这正是 `XfMat_CreatePattern` 为稀疏矩阵解决的问题（`Sparse.h:17-22`：两遍装配把"模式"与"数值"分离） |
| **API 面大小** | 19 入口 + 3 不透明类型 + 1 枚举 | 入口更少（可合并 Solve）但类型更多 | 入口数相近 |
| **与既有范式同构度** | BLAS 部分=纯函数（同 `Oper.h` 的 `XfMat_SpMV`）；分解部分=句柄（同 `Precond.h:181` 的 `XfPrecond_Create(arena, ..., pre)`） | 与 `Sparse.h` 的 `XfMat` 范式同构 | 与 `Oper.h` 的 `XfVec_*` 范式同构  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfPrecond_Create` 的声明，至 HEAD 该行号已落在「* 落在 `Linalg/PrecondRaw.h`（ITER-VTABLE2 新头）⇒」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfPrecond_Create` 核对**。|

### 3.3 推荐：**方案 A（混合式）**

**决定性论据（三条）**：

1. **"失败不写出参"在稠密层只有句柄式能守住**（C1）。就地式分解（方案 C）在第 k 步发现零主元时，调用方的输入缓冲已被部分覆盖——契约只能写"失败后缓冲内容未定义"，这与 XF「绝不返回伪成功、绝不带病下钻」（`docs/DEFECTS/README.md:8` 引 `00 篇 §8`）的取向相反。句柄式让因子入口的入参是 `const XfScalar*`，失败时句柄不产生、输入逐位不变 ⇒ **"失败不写出参"在稠密层得到与稀疏层同等的保证**。
2. **BLAS 1/2/3 没有可缓存的状态**。`XfMat` 句柄存在的理由是**两遍装配的模式**（`Sparse.h:17-22`）与**符号分解缓存**（`Sparse.h:274-276`）——稠密矩阵两者皆无（模式就是全部）。给一个无状态运算套句柄，是纯间接税 + 纯拷贝。 ⚠ **HEAD 现状（2026-10-25 复核于 HEAD `d613a05`）**：本文行号以 rev4 为准；（`Sparse.h` 的行号）成稿时该行号指向「两遍装配是唯一合法的矩阵构造路径」段，至 HEAD 该行号**仍在原行**（指针未漂）；（`Sparse.h` 的行号）成稿时该行号指向「单增量成本降至约 1/3」性能杠杆句，至 HEAD 该行号已落在「/// 稀疏矩阵描述（建模式契约）[STABLE]」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。
3. **打包收益只在"调用方缓冲不被搬运"时成立**（`04 篇:104-108`）。方案 B 的句柄式会把调用方的行主序数据搬进句柄，抵消 3–5× 的打包收益。

**方案 B（全部句柄式）否掉的依据**：第 2、3 条——BLAS 1/2/3 无状态可缓存，句柄带来的是热路径间接与拷贝，收益为零而代价为正。
**方案 C（全部纯函数式）否掉的依据**：第 1、3 条——就地式分解破坏"失败不写出参"（C1），且把因子存储布局推给调用方决定，等于在公共契约里冻结一套 XF 内部无权决定的东西（与 `Sparse.h` 用 `XfMat_CreatePattern` 把"模式"收归本层的做法相反）。

**与 `Sparse.h` 的 `XfMat` 句柄范式是否适用？** ⇒ **不适用于 BLAS 1/2/3，适用（简化版）于分解族**。理由即上述第 2 条。`XfMat` 的"两遍装配"对稠密无意义（稠密矩阵没有"只算索引不放数值"的阶段），"域归属"对稠密无意义（稠密块不按域切分），"行→域归属"更无意义 ⇒ **照搬 `XfMat` 会带进三个无用的概念**。

**分解句柄要不要提供 `XfDense_*_Destroy`？** ⇒ **不提供**。依据：`Precond.h:32-34`「**生命周期归 Arena**：预条件器随分析步整体释放，本层**不提供单独析构**。理由是 Arena 只支持整体释放（`Mem.h` 文件头），跨步存活的预条件器走显式分配 + 显式释放，两套纪律不混用」。`Sparse.h:285` 的 `XfMat_Destroy` 是**反例**（它同时给了 Arena 作用域与显式析构）⇒ 既有头自身不自洽（§5 冲突 2）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfMat_Destroy` 的声明，至 HEAD 该行号已落在「const int32_t* rowOwner; ///< 行→域归属（可空；长度 =…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfMat_Destroy` 核对**。

### 3.4 布局与 `lda` 的取舍（三个选项）

| 选项 | 评价 |
|---|---|
| **暴露 `lda`/`ldb`/`ldc`（BLAS 风格）** | 否。XF 的内存模型里**没有带步长的缓冲**：`Core/Field.h:79-80` 给扁平连续段、`Sparse.h` 的 CSR 值数组连续、`Mem.h:145` 的 Arena 分配给整块。引入 `lda` 会让每个调用方都要维护"矩阵本体 + 步长"两个量，而 XF 的典型调用方（单元矩阵、模态子空间）拿到的本来就是自己刚填好的连续块。 |
| **暴露布局枚举（行/列主序可切）** | 否。**布局语义一旦冻结就不能改**（ABI 只增不改）⇒ 现在暴露一个"两值枚举"等于承诺两种布局都要长期正确，代价是每个实现都要写两套内核；而列主序在 XF 里只是**打包中间态**（`04 篇:104-108`）。 |
| **行主序连续、不暴露 `lda`（推荐）** | ✅ 与 `Value.h:69,74,81,94` 的既有小矩阵约定（`XfMat2/XfMat3/XfMat6/XfRot3` 全是行主序）、与 CSR 的行主序语义、与 `Oper.h` 的按行累加一致。列主序需求在**实现内部**用打包满足；将来若真需要列主序的**公共**入口，走**新入口**（§6.3）。 |

**明确指出一处易被误读的不一致**：`04 篇:161` 的超节点 L 因子是**列优先**（left-looking）——那是**稀疏直解器的内部超节点布局**（§3.2 标题即"块 LDLᵀ 的超节点存储（本层性能的核心）"），**不是**公共稠密契约的布局。两者不冲突，但头注里要写清"列优先仅存在于实现内部"。

### 3.5 命名前缀

- 用 `XfDense_`（任务书给定，且与 `XfMat_`/`XfVec_`/`XfPrecond_`/`XfBackend_`/`XfEigen_` 同构）。
- **不要**用 `XfBlas_`：04 篇 规划的 `Blas.h` + `Dense.h` 两头已被 backlog 的单头授权取代（§5 冲突 7），若用 `XfBlas_` 前缀而文件叫 `Dense.h`，前缀与模块名脱节。
- ⚠ **既有重叠**：`Oper.h:315` 已有 `XfVec_Dot`（**场**向量点积），本头新增 `XfDense_Dot`（**裸缓冲**点积）。二者对象不同、符号不冲突，但需在两处 `@see` 交叉引用并在 Dense.h 文件头写明"本头的向量级入口作用于稠密缓冲，**不是** `XfField`"（§5 冲突 4）。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfVec_Dot` 的声明，至 HEAD 该行号已落在「* @param[out] domain 出参归属域号（0 .. domainNums…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfVec_Dot` 核对**。

---

## 4. 用例设计（可直接落成 `tests/Unit/Linalg/TestDense.cpp`）

### 4.1 判据总表（**99 条** = 基线 57 + 边界/族特有 42）

| 族 | 入口 | 基线（每入口 3 条） | 边界与族特有 | 小计 |
|---|---|---|---|---|
| A · BLAS-1 | 4 | 12 | 8（维数 0 / 维数 1，各 4） | 20 |
| B · BLAS-2 | 3 | 9 | 7（维数 0 / 维数 1，各 3；`Symv` 只读下三角 1） | 16 |
| C · BLAS-3 | 3 | 9 | 8（维数 0 / 维数 1，各 3；`Gemm` k 不符→SHAPE 1；`Syrk` 两三角一致 1） | 17 |
| D · LU | 2 | 6 | 5（残差 / 行列式 / 已知解 / 奇异→SINGULAR / 非方阵→SHAPE） | 11 |
| E · LDLᵀ | 2 | 6 | 5（残差 / 行列式 / 已知解 / 非正定→SINGULAR / 非对称→ILL_COND） | 11 |
| F · QR | 4 | 12 | 6（正交性 / R 严格下三角为 0 / R 对角非负 / 秩亏 / 最小二乘残差 / 欠定求解→SHAPE） | 18 |
| G · 诊断 | 1 | 3 | 3（对称通过 / 非对称→ILL_COND / 容差边界） | 6 |
| **合计** | **19** | **57** | **42** | **99** |

> 「基线 3 条」的含义：①**数值对拍**（与独立 oracle 比，容差见 §4.3）；②**负路径返回码**（按 §2.9 的 R1–R5 逐条断言状态码 + 出参不变）；③**确定性逐位**（同输入两次跑 ⇒ `memcmp` 相同）。
> 计数口径：按 `tests/Framework/Assert.h:17-21` 的 XF 口径 = **套件级宏调用次数之和**（子用例展开不重复计入）。落地时以 `XfTest::Report("Linalg/Dense")` 打印的 `asserts=` 为准。

### 4.2 独立 oracle 清单（9 类，**均不使用被测实现的中间量**）

> **纪律**：`docs/DEFECTS/README.md:31-37`（经验 2「自己写的探针会替自己的 bug 作证」）的正面表述——**探针必须显式覆盖缺陷的触发条件**；`README.md:86-87` 进一步要求「判定『数据退化』时要**独立于实现**算一遍，否则就是拿被测实现给被测实现作证」。
> ⇒ 下列 oracle **全部在测试文件内独立实现**，不调用 `Dense.h` 的任何入口、不读句柄内部、不引用实现内部的 L/U/D/Q/R 中间量。

| # | oracle | 实现方式 | 适用 | 独立性论证 |
|---|---|---|---|---|
| **O1** | 朴素循环 | 测试内自写 `naive_gemm` / `naive_gemv` / `naive_symv` / `naive_dot` / `naive_nrm2` / `naive_syrk` / `naive_trsm`（三重/四重循环，不分块、不向量化） | BLAS 1/2/3 | 与被测实现**无任何共享代码**；朴素实现只能慢不能错 |
| **O2** | 残差 | ‖PAQ − LU‖/‖A‖、‖A − LDLᵀ‖/‖A‖、‖A − QR‖/‖A‖、‖A x̂ − b‖/‖b‖ —— 全部由**契约规定的输出**（因子/解）与**输入**独立重算 | LU/LDLT/QR | 只用公共输出，不碰实现内部量 |
| **O3** | 正交性 | ‖QᵀQ − I‖_max（由输出的 Q 重算） | QR | 同上 |
| **O4** | 已知解 | 构造 A、b 使**精确解 x\*** 已知（x\* 取整型/二幂 ⇒ 精确表示；A = I + 严格下三角 ⇒ 精确可解） | LU/LDLT/QR 求解 | 19 篇:36 明确要求「线性方程组与**已知解**」 |
| **O5** | 行列式 | n ≤ 4 的**余子式展开**（naive，独立于实现的消元）+ 与 `det = ±∏u_ii` / `∏d_i` 对拍（含**符号**，验证置换的奇偶性） | LU/LDLT | 符号对拍能抓出"置换用错"这一类最常见缺陷 |
| **O6** | 精确秩 | **整数算术**的高斯消元（小规模，n ≤ 6），或枚举 k×k 子式；秩亏测试矩阵用**可精确判定**的构造（如 `[[1,2],[2,4]]` 的 det 恒等于 0，整数算术可证） | QR 秩亏 | `README.md:70-87`（经验 5）：秩必须**精确**判定，不能靠容差"看着像 0"；同时避免"数据退化"（如随机矩阵几乎不可能恰好奇异） |
| **O7** | 逐位确定性 | `XfNum::bitwiseEqual(a, b, n)`（`tests/Framework/Numeric.h:145-153`）对两次独立运行的输出缓冲逐位比较 | 全部 19 入口 | `Numeric.h:22-25`：「逐位比较与容差比较是两个函数，不合并」——确定性断言要的是"同一个比特" |
| **O8** | 固定数据生成 | **无 RNG** 的整数公式（如 `a[i][j] = ((i*7 + j*13) % 17 - 8) / 4.0`），分母取 2 的幂 ⇒ **精确二进制表示** | 全部 | `Oper.h:182-185`：「刻意**不用 RNG**：RNG 的种子与调用次序会成为新的不可复现来源」；`04 篇:62`（D2）禁哈希序依赖 |
| **O9** | 解析闭式 | GEMM 的**解析对照**（19 篇:36 明确要求）：A = 2I、B = 3I ⇒ C = 6I；秩一特例 A = a bᵀ、B = c dᵀ ⇒ AB = (bᵀc)·a dᵀ | GEMM | 闭式解不依赖任何数值路径 ⇒ 区分"实现错"与"浮点舍入" |

**关键区分**：**O1/O2/O3 是"数值接近"判据（带容差）**；**O7 是"逐位相同"判据（无容差）**。二者绝不可合并（`Numeric.h:22-25` 明令：合并后调用方写确定性断言时会顺手传一个容差，于是**确定性门禁被静默降级成数值断言**）。
**另一条关键区分**：**O1 与被测实现之间允许存在 O(k·eps) 的舍入差**（朴素循环与分块/向量化实现的求和顺序不同）⇒ **绝不可要求与 O1 逐位相同**；逐位要求只施加于"被测实现 vs 被测实现"（O7）。

### 4.3 容差来源（按 `16 篇 §3.5` 的类型强制：容差必须带来源字符串）

用 `tests/Framework/Numeric.h` 的 `XfNum::Tolerance` / `roundoff` / `roundoffRel`——**裸 double 传不进 `checkNear`/`checkRelative`**，来源缺失即判 `Degenerate`（`Numeric.h:199-208`）。

| 判据 | 容差式 | 来源（T0–T5） | 建议值（小规模 n ≤ 64） |
|---|---|---|---|
| GEMM vs O1 | `k·eps·(k+1)·max(1,‖A‖max·‖B‖max)` | **T2 舍入**（`Numeric.h:110` 的 `roundoff` 与 `Numeric.h:128` 的 `roundoffRel(k, amp)`，amp = k+1 为求和长度） | `roundoffRel(8, k+1)` |
| GEMV/SYMV vs O1 | `k·eps·(n+1)·‖A‖max` | T2，amp = n+1 | `roundoffRel(8, n+1)` |
| LU 残差 | `‖PAQ − LU‖_F/‖A‖_F ≤ c·n·eps` | T2，amp = n | `roundoffRel(16, n)` |
| LDLᵀ 残差 | `‖A − LDLᵀ‖_F/‖A‖_F ≤ c·n·eps` | T2，amp = n | `roundoffRel(16, n)` |
| QR 残差 | `‖A − QR‖_F/‖A‖_F ≤ c·n·eps` | T2，amp = n | `roundoffRel(16, n)` |
| Q 正交性 | `‖QᵀQ − I‖_max ≤ c·n·eps` | T2，amp = n | `roundoffRel(16, n)` |
| 行列式对拍 | `\|det_ref − det_impl\|/\|det_ref\| ≤ c·n·eps` | T2（**行列式对条件数敏感 ⇒ 系数取大**，如 c = 64） | `roundoffRel(64, n)` |
| 已知解 | `‖x − x*‖_∞ ≤ c·eps·κ(A)·‖x*‖` | T2，amp = κ(A)·‖x*‖（**条件数进入容差，不是拍脑袋**） | `roundoffRel(32, kappa)` |
| **最小二乘解** | `‖x̂ − x̂_ref‖/‖x̂_ref‖ ≤ c·eps·κ(A)²` | T2，**amp = κ²** | `roundoffRel(64, kappa*kappa)` —— ⚠ 正规方程把条件数**平方**，故最小二乘的容差必须比直接解**更宽**，否则会得到"红但实现没错"的假失败（这是本设计最容易踩的坑） |
| 秩 | **精确相等** | **T0 精确**（O6 整数算术） | 无容差，`XF_ASSERT_EQ` |
| R 严格下三角 | **精确为 0** | T0 精确（实现须显式写零，契约强制） | `XF_ASSERT_EQ(r[i], 0.0)` |
| R 对角符号 | **精确非负** | T0 精确 | `XF_ASSERT_GE(r[i], 0.0)` |
| 对称性判定 | `tol` 参数（0 ⇒ `XF_MATH_NOISE_FLOOR`） | T0（精确比较，稠密可精确判定） | `XF_MATH_NOISE_FLOOR` |

**用现成的度量而非自己写**：`XfNum::relativeL2` / `relativeLinf`（`Numeric.h:225,249`）已做**非有限值前置检查**（`Numeric.h:244-248` 明写：L∞ 由比较选出最大值，**NaN 会被静默吞掉**）⇒ 直接用，别自己写裸循环比较。

### 4.4 确定性判据（**必须覆盖**，`19 篇:41` 退出条件 1.7）

| # | 判据 | 实现 | 依据 |
|---|---|---|---|
| D1 | 同一输入**两次运行** ⇒ 输出缓冲**逐位相同**（`memcmp`） | `XfNum::bitwiseEqual(buf1, buf2, n)` | `19 篇:41`「1/2/4/8 线程结果逐位一致」 |
| D2 | 两个**不同 Arena 实例**中跑同一输入 ⇒ 逐位相同 | 同上，换 Arena 重跑 | 抓"结果依赖分配地址"的缺陷 |
| D3 | 结果**不依赖线程数** | 稠密入口契约上单线程 ⇒ 断言"单线程路径无并行归约"（代码走查 + 归约顺序固定为下标升序） | `04 篇:51,64`（ADR-04-6、D4） |
| D4 | 归约类入口（`Dot`/`Nrm2`）的求和顺序**固定** | 审查实现：按 i 升序累加，**无并行归约树** | `Oper.h:305-310`；`04 篇:63`（D3） |
| D5 | 无 RNG、无哈希序遍历 | 代码走查 + 数据生成器用固定整数公式 | `04 篇:62`（D2）；`Oper.h:182-185` |

### 4.5 测试数据纪律（防"数据退化"，`README.md:70-87` 经验 5）

1. **一切输入用固定整数公式生成**，分母取 2 的幂（`/4.0`）⇒ **精确二进制**，无数据退化。
2. **秩亏矩阵必须"精确可证"**：用整数矩阵（如 `[[1,2],[2,4]]`、`[[1,2,3],[2,4,6],[0,1,1]]`），其 det 用**整数算术**恒等于 0 ⇒ 秩亏不是"容差看着像 0"。
3. **已知解用例的 A 必须是精确可解的**：取单位阵 + 严格下三角 ⇒ `x*` 可精确反解，不引入条件数放大。
4. **必须先回答"期望的定义前提自洽吗"**（`README.md:81-85` 的三问）：例如 1×1 QR 的期望是 `Q = sign(a₀₀)`、`R = |a₀₀|` ⇒ 先验算 `Q·R = a₀₀` 成立，再写断言。
5. **禁止"放宽判据求绿"**：容差一律由 §4.3 的式子给出，且**来源字符串**写进 `Tolerance::source`（`Numeric.h:105` 强制）。

### 4.6 `tests/Unit/Linalg/TestDense.cpp` 骨架

```cpp
/* tests/Unit/Linalg/TestDense.cpp — 稠密契约用例（骨架） */
#include "tests/Framework/Assert.h"
#include "tests/Framework/Numeric.h"
#include "XF/Linalg/Dense.h"          // 冻结后接入
#include <cmath>
#include <cstring>
#include <cstdint>
#include <vector>

namespace {

// ── O8：固定数据生成（无 RNG；分母为 2 的幂 ⇒ 精确二进制）────────────
void fill_dense(int64_t rows, int64_t cols, int64_t seed, double* a)
{
    for (int64_t i = 0; i < rows; ++i) {
        for (int64_t j = 0; j < cols; ++j) {
            const int64_t k = (i * 7 + j * 13 + seed * 5) % 17 - 8;   // ∈ [-8, 8]
            a[i * cols + j] = static_cast<double>(k) / 4.0;            // 精确二进制
        }
    }
}

// ── O1：朴素 oracle（自写，不调用被测实现）─────────────────────────
void naive_gemv(int64_t m, int64_t n, const double* a, const double* x,
                double* y, double alpha, double beta)
{
    for (int64_t i = 0; i < m; ++i) {
        double s = 0.0;                                  // 升序累加（确定性）
        for (int64_t j = 0; j < n; ++j) { s += a[i * n + j] * x[j]; }
        y[i] = alpha * s + beta * y[i];
    }
}
void naive_gemm(int64_t m, int64_t n, int64_t k, const double* a,
                const double* b, double* c, double alpha, double beta)
{
    for (int64_t i = 0; i < m; ++i)
        for (int64_t j = 0; j < n; ++j) {
            double s = 0.0;
            for (int64_t p = 0; p < k; ++p) { s += a[i * k + p] * b[p * n + j]; }
            c[i * n + j] = alpha * s + beta * c[i * n + j];
        }
}
double naive_dot(int64_t n, const double* x, const double* y)
{ double s = 0.0; for (int64_t i = 0; i < n; ++i) { s += x[i] * y[i]; } return s; }
double naive_nrm2(int64_t n, const double* x)
{ double s = 0.0; for (int64_t i = 0; i < n; ++i) { s += x[i] * x[i]; } return std::sqrt(s); }

// ── O5：naive 行列式（余子式展开；n ≤ 4）────────────────────────────
double naive_det3(const double* a, int64_t n);   // n ∈ {1,2,3}

// ── O6：精确秩（整数算术；小规模）──────────────────────────────────
int64_t exact_rank_i32(int64_t n, const int32_t* a);   // 整数消元，不含浮点

}  // namespace

// ── 族 A：BLAS-1 ────────────────────────────────────────────────────
static void test_blas1()
{
    constexpr int64_t n = 8;
    std::vector<double> x(n), y(n), y2(n);
    fill_dense(1, n, 1, x.data());
    fill_dense(1, n, 2, y.data());
    y2 = y;

    // ① oracle 对拍（容差带来源）
    const XfScalar alpha = 0.5;
    XF_ASSERT_OK(XfDense_Axpy(n, alpha, x.data(), y.data()));
    for (int64_t i = 0; i < n; ++i) { y2[i] += alpha * x[i]; }
    const auto tol = XfNum::roundoffRel(8, static_cast<double>(n) + 1.0);
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_TRUE(XfNum::checkRelative(y[i], y2[i], tol.value, 1.0) ==
                       XfNum::Verdict::Ok);
    }

    // ② 负路径：NULL / 负维数
    XF_ASSERT_ST(XfDense_Axpy(n, alpha, nullptr, y.data()), XF_BAD_PARAM);
    XF_ASSERT_ST(XfDense_Axpy(-1, alpha, x.data(), y.data()), XF_BAD_PARAM);
    // 维数 0 = 合法空操作（R1）
    XF_ASSERT_OK(XfDense_Axpy(0, alpha, x.data(), y.data()));

    // ③ 确定性：两次跑逐位相同（O7）
    std::vector<double> r1(n), r2(n);
    XfDense_Dot(n, x.data(), y.data(), &r1[0]);
    XfDense_Dot(n, x.data(), y.data(), &r2[0]);
    XF_ASSERT_TRUE(XfNum::bitwiseEqual(r1.data(), r2.data(), 1));
}

// ── 族 D：LU ───────────────────────────────────────────────────────
static void test_lu()
{
    constexpr int64_t n = 6;
    std::vector<double> a(n * n);
    fill_dense(n, n, 3, a.data());                 // 一般矩阵
    XfArena* arena = nullptr;
    XF_ASSERT_OK(XfArena_Create(1u << 16, &arena));
    XfDenseLu* lu = nullptr;
    XF_ASSERT_OK(XfDense_LuFactor(arena, a.data(), n, &lu));

    // 已知解（O4）：A = I + 严格下三角 ⇒ 精确可解
    // 残差（O2）：‖PAQ − LU‖/‖A‖
    // 行列式（O5）：det(A) vs ±∏u_ii（含符号）
    // 负路径：奇异矩阵 → XF_LINALG_SINGULAR；非方阵 → XF_LINALG_SHAPE
    XfArena_Destroy(arena);
}
```

**落地要点**：
- 断言用 `tests/Framework/Assert.h` 的 `XF_ASSERT_OK` / `XF_ASSERT_ST` / `XF_ASSERT_EQ` / `XF_ASSERT_TRUE`，**不要**裸 `assert`（禁异常、禁第三方）。
- 浮点比较一律走 `XfNum`（`Numeric.h:185-221` 的 `checkNear`/`checkRelative` **强制非有限值检查** ⇒ 堵死"实现返回 NaN 而测试全绿"的假通过，`Numeric.h:27-29`）。
- 每个族末尾调 `XfTest::Report("Linalg/Dense")` 打印 `asserts=`。
- 失败时用 `XfNum::firstNonfinite`（`Numeric.h:88-96`）指出**是哪一点**坏了。

---

## 5. 与既有契约的冲突点清单（11 处）

> 原则：**只列冲突 + 给出建议，不改任何公共头**（硬约束）。

| # | 冲突 | 证据 | 建议 | 是否需裁定 |
|---|---|---|---|---|
| **1** | **秩亏无既有状态码**：`Status.h` 的 L2 段 1–11 已占满（`:123-125,149-156`），"秩亏"既不是 `SINGULAR` 的字面义（"直解遇零/近零主元"），也不是 `ILL_COND`（"条件数超阈值"） | `Status.h:123-125` | **不新增码**：秩亏用**成功路径出参**（`QrFactor` 的 `rankOut`）表达；唯一性不成立时由 `QrSolve` 报**复用** `XF_LINALG_SINGULAR`。这样 `Status.h`（已冻结）**零改动** | ✅ 需裁定（是否接受 SINGULAR 承载"秩亏"）  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向`XF_LINALG_ILL_COND` 的定义行，至 HEAD 该行号已落在「/* ────────────────────────────────────────…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XF_LINALG_ILL_COND` 核对**。|
| **2** | **析构入口自相矛盾**：`Sparse.h:285` 有 `XfMat_Destroy`（矩阵由 Arena 创建），`Precond.h:32-34` 明确"不提供单独析构" | 两者并存 | Dense.h **不提供** `Destroy`（跟 `Precond.h` + `Mem.h:24-27`） | ✅ 需裁定（若负责人偏好跟 `Sparse.h` 一致，则加 3 个 Destroy 入口，入口数 19→22）  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；（`Sparse.h` 的行号）成稿时该行号指向入口 `XfMat_Destroy` 的声明，至 HEAD 该行号已落在「const int32_t* rowOwner; ///< 行→域归属（可空；长度 =…」一行，该断言内容在 HEAD **唯一命中**；（`Precond.h` 的行号）成稿时该行号指向「不提供单独析构」的生命周期说明，至 HEAD 该行号已落在「* 决策表靠因子字节判断直解是否可行），故 `XfPrecond_EstimateMe…」一行，该断言内容在 HEAD 命中 **2** 处（**非唯一**） ⇒ **本行结论不变，请按符号名 `XfMat_Destroy` 核对**。|
| **3** | **对称性检查的返回码**：既有约定已经统一到 `XF_LINALG_ILL_COND`——`Oper.h:211` 的 `XfMat_CheckSymmetry` 不符即报 `ILL_COND`（`Oper.h:200`），`Sparse.h:245` 的 `XfMat_Solve` 失败矩阵也把"对称性声明与矩阵结构矛盾"归到 `XF_LINALG_ILL_COND`。但 `ILL_COND` 是 **FATAL** 级（`Status.h:125`）⇒ 一次误标对称会让上层丢弃整个 Analysis ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfMat_Solve` 的 `@return` 失败矩阵末行（「对称性声明与矩阵结构矛盾返回 `XF_LINALG_ILL_COND`」），至 HEAD 该行号已落在 include 守卫块内（`#include "XF/Core/Handle.h"` 一行），而该条**仍在** `XfMat_Solve` 的 `@return` 段内（**但码已由 rev12 订正为 `XF_LINALG_SHAPE`**，原写的 `XF_LINALG_ILL_COND` 在该头中已被标为**旧事实**）⇒ **本行所据的「同一码」口径在 HEAD 已不成立，请按 rev 标识与码名 `XF_LINALG_SHAPE` 核对**。 | `Oper.h:195-211`；`Sparse.h:239-245` | 稠密**沿用 `XF_LINALG_ILL_COND`**（不新造码、不偏离既有约定）。⚠ 稠密的检查是**精确**的（无误报），比稀疏的抽样**更可信**，故 FATAL 的代价在稠密场景下更可接受 | ⚠ 半裁（返回码沿用，但"是否自动检查"另裁，见 §7 裁定点 8） |
| **4** | **`XfVec_Dot` 与 `XfDense_Dot` 语义相邻** | `Oper.h:315` | 并存 + 两处 `@see` 交叉引用 + Dense.h 文件头写明"本头向量级入口作用于**稠密缓冲**，不是 `XfField`" | ❌（按此执行即可）  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfVec_Dot` 的声明，至 HEAD 该行号已落在「* @param[out] domain 出参归属域号（0 .. domainNums…」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfVec_Dot` 核对**。|
| **5** | **范数归属**：`Oper.h:311-312` 明确"本层**不复用** L4 的 `XfField_Norm`…范数类需求由 L4 承担" | `Oper.h:311-312` | `XfDense_Nrm2` 作用于稠密缓冲/矩阵列，**不**作用于 `XfField` ⇒ 不违反该条；但头注必须写明"场范数仍归 L4 `XfField_Norm`" | ❌  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向「本层不复用 L4 的 `XfField_Norm`」的 `@note`，至 HEAD 该行号已落在「/**」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按该断言文本在 HEAD 的命中处核对**。|
| **6** | **行主序 vs 列主序**：`Value.h:69,74,81,94` 全行主序；经典 BLAS/LAPACK 列主序；`04 篇:161` 超节点因子列优先 | — | 公共面**行主序连续**；列主序只作实现内部打包；将来需要列主序公共入口 ⇒ **新入口** | ❌ |
| **7** | **04 篇 的目录树与 backlog 授权不符**：`04 篇:865-866` 规划 `Blas.h` + `Dense.h` 两头；backlog 只授权 `include/XF/Linalg/Dense.h` 一个文件（`queue.json:256-258`）。且 `04 篇:867-869` 的 `Order.h/Direct.h/Iter.h` 与实际的 `Ordering.h/Oper.h/Sparse.h` 全不符 | `04 篇:863-869` | 本次把 BLAS 1/2/3 + 分解**合并进一个 `Dense.h`**（受 owns 约束），并由负责人**回写 04 篇 §目录树**登记合并事实 | ⚠ 需负责人改文档 |
| **8** | **对称不定无入口**：`04 篇:145` 要求对称不定走 Bunch–Kaufman，但本次 0.1.0 只有 LU/LDLᵀ/QR | `04 篇:151-154` | 0.1.0 **不加** Bunch–Kaufman；在 `XfDense_LdltFactor` 头注写明"对称不定矩阵应改用 `XfDense_LuFactor`"，并把 Bunch–Kaufman 登记为未来扩展（走新入口） | ⚠ 需裁定（是否 0.1.0 就补） |
| **9** | **F32 场喂不进稠密入口**：`Value.h:49`「全内核内部恒为双精度」+ `Entity.h:63-68` 的 `XF_VALUE_F32` 存在 ⇒ `XfField_View` 可能给出 F32 数据段，而稠密入口只吃 `XfScalar*`（F64） | `Value.h:49`、`Entity.h:65` | Dense.h 声明 **F64 only**；转换缺口登记给 L4/L8，**不**为此新增入口 | ❌  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向标量类型 `XfScalar` 的说明，至 HEAD 该行号已落在「typedef double XfScalar;」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfScalar` 核对**。|
| **10** | **既有三个头无守卫地重复定义已归档的状态码**：`Oper.h:65`(`SHAPE`)、`Precond.h:66`(`PRECOND_APPLIC`)、`Backend.h:70`(`NO_BACKEND`/`BACKEND_CAP`) 与 `Status.h:149,152,153,154` **同名重复定义**（替换列表相同 ⇒ C 的 benign redefinition，不报错），而 `Status.h:145-147` 描述的"条件编译守卫"惯例**并未在这些头里落实** | 实测 grep：`Oper.h` 内无 `#ifndef XF_LINALG_SHAPE`/`#ifdef XF_LINALG` | Dense.h 若**不**新占号（建议 1）⇒ 本冲突不触及；但**若**决定新占 12 号，**必须**带 `#if !defined(XF_LINALG_xxx)` 守卫，否则日后归档到 `Status.h` 时会出现同名不同替换列表的**硬报错** | ❌（按建议 1 则不触及；附此告警）  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；（`Precond.h` 的行号）成稿时该行号指向`XF_LINALG_PRECOND_APPLIC` 的重复定义，至 HEAD 该行号已落在「* 裁定 16『同层同错两码』）：L2 层同一类错误此前有」一行，该断言内容在 HEAD **无对应**（已消失或已改写）；（`Backend.h` 的行号）成稿时该行号指向`XF_LINALG_NO_BACKEND` 的重复定义，至 HEAD 该行号已落在「* 本条把两层拉齐：**矩阵块一字未动**，只改散文。」一行，该断言内容在 HEAD **唯一命中**；（`Status.h` 的行号）成稿时该行号指向`XF_LINALG_BACKEND_CAP` 的定义行，至 HEAD 该行号已落在「* 序号 1–3 为 B2 冻结内容。4–11 为 B13 线代补全批次补入。」一行，该断言内容在 HEAD **唯一命中**；（`Status.h` 的行号）成稿时该行号指向「条件编译守卫」惯例的说明，至 HEAD 该行号已落在「（空行）」一行，该断言内容在 HEAD 命中 **3** 处（**非唯一**） ⇒ `Precond.h` 在 HEAD **已无** `#define XF_LINALG_PRECOND_APPLIC`（该码在本头只剩散文提及）⇒ **本行所据的「同名重复定义」口径在 HEAD 已不成立** ⇒ 请按符号名 `XF_LINALG_PRECOND_APPLIC` / `XF_LINALG_NO_BACKEND` / `XF_LINALG_BACKEND_CAP` 核对。|
| **11** | **`Sparse.h` 内部两处对对称性校验的表述自相矛盾**（rev4 遗留）：文件头 `Sparse.h:24-32` 已改口为「本层不推断、**不抽查**」，但同一头 `Sparse.h:106` 的 `XfMatSymmetry` 枚举注释仍写「（由**调用方**声明，本层只做**抽样**校验）」 | `Sparse.h:24-32` vs `Sparse.h:106` ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 rev4 为准；成稿时该行号指向枚举 `XfMatSymmetry` 的注释行（原文「（由**调用方**声明，本层只做**抽样**校验）」），至 HEAD 该行号已落在文件头『变更』段 rev5 说明中部，而该枚举注释**已被 rev9 订正**为「本层**不推断、不抽查**、显式校验归 `Oper.h` 的 `XfMat_CheckSymmetry`」⇒ **本文 §5 冲突 11 所指的 stale 注释在 HEAD 已不存在（两处表述不再矛盾），请按枚举名 `XfMatSymmetry` 核对**。 | **不属我的文件，不改**；仅报告：DENSE 起草人若引用 `XfMatSymmetry` 的语义，**以文件头 rev4 段为准**（枚举注释是 stale）。建议负责人顺手把 `Sparse.h:106` 改成「（由**调用方**声明，本层不推断；显式校验走 `Oper.h` 的 `XfMat_CheckSymmetry`）」——这是一处**纯文档**修正，不动 ABI | ⚠ 建议负责人修（纯文档） |

**冲突点分布**：需负责人裁定 **3 处**（#1 秩亏码、#2 析构入口、#3 的"是否自动检查"半裁）+ 需负责人改文档 **2 处**（#7 目录树、#11 `Sparse.h:106` stale 注释）+ 其余 6 处按建议执行即可。 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 rev4 为准；成稿时该行号指向枚举 `XfMatSymmetry` 的注释行（原文「（由**调用方**声明，本层只做**抽样**校验）」），至 HEAD 该行号已落在文件头『变更』段 rev5 说明中部，而该枚举注释**已被 rev9 订正**为「本层**不推断、不抽查**、显式校验归 `Oper.h` 的 `XfMat_CheckSymmetry`」⇒ **本文 §5 冲突 11 所指的 stale 注释在 HEAD 已不存在（两处表述不再矛盾），请按枚举名 `XfMatSymmetry` 核对**。

---

## 6. ABI 影响与未来扩展位

### 6.1 快照机制（`tools/abi.py`）

- `public_headers()`（`:38-40`）= `include/XF/**/*.h` 的**全量 rglob** ⇒ **新建 `Dense.h` 会自动进快照**，无需手工登记。
- `SIG_RE`（`:32`）= `^[A-Za-z_][\w \t\*]*\bXf[A-Za-z0-9_]+\s*\([^;{]*\)\s*;` ⇒ 每个入口在快照里落 **1 行 `FN ...`**；参数列表内**不得**含 `;` 或 `{`（本设计的签名无此类字符 ✔）；**跨行签名可匹配**（`[^;{]*` 含换行）✔。
- `FIELD_RE`（`:34-35`）的类型白名单 = `int32_t|int64_t|uint32_t|uint64_t|double|float|char|size_t|Xf\w+|const \w+\*?` ⇒ ⚠ **不含 `void`**：若 Dense.h 的结构体含 `void*` 字段，该字段**不会进快照** ⇒ **Dense.h 的结构体避免 `void*` 字段**（本设计用不透明句柄，天然规避）。
- `ENUM_RE`（`:33`）= `typedef enum X {…} X;` ⇒ `XfDenseUplo` 的 2 个取值各落 1 行 `EN`。
- `snapshot()`（`:51-70`）按**头文件路径排序**输出 ⇒ `Dense.h` 的块落在 `Backend.h` 与 `Eigen.h` 之间（`rglob` 的字典序：`Backend.h` < `Dense.h` < `Eigen.h`）。

**快照增量（19 入口版）**：`# include/XF/Linalg/Dense.h` × 1 + `FN` × 19 + `EN XfDenseUplo.*` × 2 + （不透明类型无 `FL` 行，因 `typedef struct XfDenseLu XfDenseLu;` 无带体结构体 ⇒ `FIELD_RE` 不匹配 ⇒ **不产生 FL 行**）。

### 6.2 冻结后的代价

`abi.py` 的文件头说明：「**任何签名或结构体布局的迁移都会让 G5 判红**，变更者须走『提升 minor + 重新评审』的显式流程」。⇒ 冻结后：
- **可加**：新入口、新结构体类型、枚举尾部追加（既有值不变）。
- **不可改**：任何入口的签名、任何带体结构体的字段集、任何既有枚举的取值。
- ⇒ **"先冻结一个宽接口再慢慢填"在 XF 是不可行的**：宽接口一旦冻结，宽出来的部分就是永久的 ABI 负担（只能靠新入口并行补，不能改）。这直接支持 §2.8 的"宁少勿多、缺的以后用新入口补"。

### 6.3 未来扩展位（**具体建议**）

| 扩展方向 | 手段 | 依据 |
|---|---|---|
| **新算子**（列主序变体、Batched GEMM、SVD、特征、Bunch–Kaufman、秩判定查询、迭代精修） | **新入口**（`XfDense_Xxx`），不动既有入口 | ABI 只增不改；§6.2 |
| **新策略**（换主元策略、换 QR 正交化方式） | **新入口**（如 `XfDense_LuFactorPivot`）——⚠ **不要**做成既有入口的 flag | `Oper.h:172` 的 `XfMat_SpMVTranspose` 独立入口先例；`Backend.h:216-218,277`「同名拒绝覆盖」的同源思路：**能变成新入口就别变成参数**  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；（`Oper.h` 的行号）成稿时该行号指向入口 `XfMat_SpMVTranspose` 的声明，至 HEAD 该行号已落在「注释块收尾行（`*/`）」一行，该断言内容在 HEAD **唯一命中**；（`Backend.h` 的行号）成稿时该行号指向「同名拒绝覆盖」的 `@note`，至 HEAD 该行号已落在「const char* provider; ///< 提供方标识（"builtin" …」一行，该断言内容在 HEAD **唯一命中** ⇒ **本行结论不变，请按符号名 `XfMat_SpMVTranspose` 核对**。|
| **枚举扩展** | `XfDenseUplo` **尾部追加**（既有值不变 ⇒ ABI 安全）；⚠ **不做空洞预留**——XF 既有枚举（`Sparse.h:107-112`、`Precond.h:69-80`、`Backend.h:73-79`）全是连续列举、无 reserved 值 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 rev4 为准；成稿时该行号区间指向枚举 `XfMatSymmetry` 的整块定义（`typedef enum` 至闭合花括号，含 4 个成员），至 HEAD 该区间已落在文件头『变更』段 rev5 说明中部，而该枚举仍在文件更靠后处（`typedef enum XfMatSymmetry : int {` 起，成员与取值未变）⇒ **本行结论不变，请按符号名 `XfMatSymmetry` 核对**。 | 枚举值追加不改既有值 |
| **结构体扩展** | ⚠ **不可依赖**：`structSize` 在 XF 是**响亮的破坏探测器**而非向前兼容机制（`Sparse.h:64-66`）；`structSize` 必须 `== sizeof(X)` ⇒ **增长即破坏性变更** | `Sparse.h:126,195`；`Precond.h:87`  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；（`Sparse.h` 的行号）成稿时该行号指向`structSize` 首字段声明，至 HEAD 该行号已落在「* 必须同码（D-06 裁定 4『以冻结头为准』+ D-08 裁定 16」一行，该断言内容在 HEAD 命中 **2** 处（**非唯一**）；（`Precond.h` 的行号）成稿时该行号指向`structSize` 首字段声明，至 HEAD 该行号已落在「* `XF_BAD_PARAM`（理由写的是『头文件冻结，只列」一行，该断言内容在 HEAD 命中 **4** 处（**非唯一**） ⇒ **本行结论不变，请按符号名 `structSize` 核对**。|
| **参数槽预留** | **不建议预留**"以后再说"的参数：冻结契约里的**语义空洞**比缺一个入口更糟（`Precond.h:18-21`「把算法冻结在契约里，换来的是同一矩阵在任何调用方手里构出同一层次」）⇒ 缺的能力**以后用新入口补** | `Precond.h:18-21` |
| **布局扩展** | 列主序公共入口 ⇒ **新入口**（既有入口的"行主序"语义不可更改） | §3.4 |
| **整族新能力**（如 PCG 那样另起一族） | **新头**（如 `Linalg/Iter.h`）——与 `Sparse.h:246-250` 的 rev4 裁定同构：「本入口的**冻结签名**里没有预条件器通道 ⇒ PCG 另立新头 `Linalg/Iter.h`（`XfIter_Solve`，待建）」 | `Sparse.h:246-250`；ADR-0016  ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `ef6a7e1`）**：本文行号以 rev4 为准；成稿时该行号指向新头 `Linalg/Iter.h` 的 `XfIter_Solve` 裁定，至 HEAD 该行号已落在「#include "XF/Core/Mem.h"」一行，该断言内容在 HEAD 命中 **2** 处（**非唯一**） ⇒ **本行结论不变，请按符号名 `XfIter_Solve` 核对**。|

**净结论**：XF 的扩展机制是"**入口只增不改**"，因此"未来扩展位"的正确形态**不是预留槽位，而是"新入口成本极低"**。⇒ 0.1.0 应**冻结最小可用面（19）**，把 04 篇 §2.1 的其余 4 个算子与全部未来能力留给新入口。**唯一的"预留"是 `XfDenseUplo` 的尾部追加位。**

---

## 7. 留给负责人裁定的 8 个问题（逐条，含本报告的倾向）

| # | 问题 | 本报告倾向 | 不裁定的后果 |
|---|---|---|---|
| 1 | **秩亏是否独立状态码**（新占 L2-12）？ | **不新占**：秩走成功路径出参，唯一性不成立时复用 `XF_LINALG_SINGULAR` | 冻结后再想加码 = 破坏性变更（`Status.h` 已冻结且 L2 段已占满） |
| 2 | **因子句柄是否提供 `Destroy`**？ | **不提供**（跟 `Precond.h`，走 Arena 生命周期） | 冻结后再加 = 3 个新入口 + 与 `Mem.h:24-27` 的"两套纪律"矛盾 |
| 3 | **稠密对称性检查的返回码**（`XF_BAD_PARAM` vs `XF_LINALG_ILL_COND`）？ | **`XF_LINALG_ILL_COND`**——既有约定已统一到它（`Oper.h:200`、`Sparse.h:245`）；稠密是**精确**检查（无误报），FATAL 级的代价在稠密场景更可接受 ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以 rev4 为准；成稿时该行号指向入口 `XfMat_Solve` 的 `@return` 失败矩阵末行（「对称性声明与矩阵结构矛盾返回 `XF_LINALG_ILL_COND`」），至 HEAD 该行号已落在 include 守卫块内（`#include "XF/Core/Handle.h"` 一行），而该条**仍在** `XfMat_Solve` 的 `@return` 段内（**但码已由 rev12 订正为 `XF_LINALG_SHAPE`**，原写的 `XF_LINALG_ILL_COND` 在该头中已被标为**旧事实**）⇒ **本行所据的「同一码」口径在 HEAD 已不成立，请按 rev 标识与码名 `XF_LINALG_SHAPE` 核对**。 | 冻结后改码 = 破坏性变更 |
| 4 | **19 篇 1.2 是否要求覆盖 04 篇 §2.1 全表**（即补 `Swap`/`Rot`/`Ger`/`Syr2k` ⇒ 23 入口）？ | **按 19 冻结**，4 个延后（内部量，无 XF 调用方） | 影响 ABI 快照规模与验收口径；补是纯增量，成本接近零 |
| 5 | **`n == 0` 是 `XF_OK` 还是 `XF_BAD_PARAM`**？ | **`XF_OK` + 空操作**（`Mem.h:86`、`Oper.h:290-291` 的取向） | 冻结后改 = 破坏性变更；且两种取向对上层残差清零路径影响相反 |
| 6 | **0.1.0 是否补对称不定（Bunch–Kaufman）入口**？ | **不补**（`04 篇:145` 是 1.2 之后的规划）；在 `LdltFactor` 头注写明"对称不定改用 LU" | 补 = 1~2 入口 + 一个新的失败码语义（不定 ⇒ 非 SINGULAR） |
| 7 | **`04 篇` §目录树（`Blas.h` + `Dense.h`）与 backlog 单头授权的偏差如何收口**？ | 合并为单头 `Dense.h`（受 owns 约束），由负责人**回写 04 篇** | 设计与实现文档不一致 ⇒ 后续实现者会去找不存在的 `Blas.h` |
| 8 | **`XfDense_LdltFactor` 是否自动做对称性检查**（vs 只提供显式 `XfDense_CheckSymmetry`）？ | **做**（精确全量比较：确定性、不是推断、O(n²) 相对 O(n³) 可忽略 ⇒ 不触 rev4 的三条删除理由）；若负责人要求"与稀疏层同款不自动做"，则降级为"仅显式入口 + 头注警告" | 冻结后改 = 语义变更（破坏性）；且决定"上三角被忽略"时是否被当场发现 |

---

## 附录 A · 出处索引（本报告引用的全部落点）

**公共头**：`include/XF/Linalg/Sparse.h:17-22,24-32,34-36,57-70,64-66,71-90,106,107-112,109,126,151-152,166,176,183,191,194-203,217-230,239-245,251-253,258-259,266,274-276,278-279,285`；
`include/XF/Linalg/Oper.h:18-22,60-65,68-78,89-90,94-98,101-102,116,129-130,133-134,152-153,172-173,182-185,193,204-206,211,279-280,283,290-293,296,305-312,315,317-341,337-338,339-340`；
`include/XF/Linalg/Precond.h:18-21,32-34,66,82-83,86-101,147-158,181-182,205,295-314`；
`include/XF/Linalg/Backend.h:73-79,114,127,216-218,277`；
`include/XF/Math/Value.h:49,51-54,69,74,81,94,108-117,141`；
`include/XF/Core/Status.h:24-30,93-94,99-107,116-118,123-125,145-147,149-156,258,279-287`；
`include/XF/Core/Mem.h:24-27,29-30,53,86,109,145,154,164`；
`include/XF/Core/Field.h:29-34,79-80,99-100`；
`include/XF/Core/Entity.h:37,63-68,78,84`。

**设计文档**：`txt/XF/04_线性代数与稀疏求解设计.md:46-55,62-64,68-80,82-102,104-108,130-133,137-149,151-154,156-170,863-869`；
`txt/XF/19_开发路线图与里程碑.md:36,41`；
`txt/XF/21_架构决策记录.md:27,37,1011-1012,1033-1039,1119-1126`。

**工程纪律**：`docs/DEFECTS/README.md:8,31-37,47-68,70-87`；
`docs/BACKLOG/queue.json:250-273`；
`tools/plancheck.py:38,145-169,156,159,164`；`tools/abi.py:32,33,34-35,38-40,51-70`。

**测试底座**：`tests/Framework/Assert.h:17-21,82-157`；`tests/Framework/Numeric.h:22-29,63-67,103-131,136-153,185-221,225-248`（`roundoff`:110、`roundoffRel`:128、`checkNear`:199、`relativeL2`:225、`relativeLInf`:249）。

---

*（本报告由 DENSE-CONTRACT 组员产出；未改任何公共头、`src/**`、`tests/**`、`tools/**` 或 CMakeLists。公共头 `include/XF/Linalg/Dense.h` 的起草与冻结由项目负责人执行。）*
