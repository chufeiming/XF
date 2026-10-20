# EIGEN-GENERAL-SEAM 核实报告（L2 层内三角解接缝的**最小形态**）

> **交付定位**：只出报告，**不代裁**。按裁定 117（`docs/DEFECTS/D-10-dense-rulings.md:2796-2826`）采纳的**路线 A**（Sparse 层新增层内接缝），本项只把「这条接缝的**精确形态**」定出来，供负责人据此派实现批次。
> **本项未改任何源文件 / 头文件 / 测试 / CMake / 队列 / 裁定文档**；唯一新增文件 = **本文件**；全部探针与脚本落 `build/eigseam/`（`build/` 已被 gitignore）。**未 git add / commit / push**。
> **事实 / 推断分标**：正文用 **【事实】**（可复现的源码行号 / 实测输出）与 **【推断】**（我的判断）标注。
> **本项的核心结论一句话**：**不需要暴露因子访问器** ⇒ 公共面零影响成立（不需要另行裁定）；接缝的形态是「**置换透明 + 折入 `D^{1/2}`** 的两个三角算子 + 一个正主元检查」，共 **2 个新符号**，落 `src/Linalg/Solve/Solve.cpp`、声明落 `src/Linalg/LinalgInternal.h`。

---

## 0. 结论摘要

| 判据 | 结论 | 依据 |
|---|---|---|
| **① 接缝的精确签名与落点** | **两条新接缝**：`XfCsr_LdltApplyRaw`（三角施加，**置换透明 + 折入 `D^{1/2}`**）+ `XfCsr_LdltCheckPositive`（正主元检查 ⇒ SPD 判定）。声明落 `src/Linalg/LinalgInternal.h`（新增一节），定义落 `src/Linalg/Solve/Solve.cpp`（与 `Factor` 结构体同 TU） | §1 |
| **① 与既有接缝同构** | **逐条列出 9 条可对照的既有接缝**（名字 / 签名 / 落点 / 谁调用 / 行号），全部**实测取自源码**，未凭印象 | §1.5 |
| **② 公共面零影响** | **成立，且已实测**：`abi.py --check` 在 **HEAD 基线树**（64 个已提交公共头）上 ⇒ `abi: 快照一致（版本 0.2.0，**2543 条**）` ⇒ **exit 0**。当前**全树**跑 exit 1，漂移项**全部**指向**其他组员在途的未跟踪公共头**（`FatigueCurve.h` / `CoupledFault.h` / `EigenGeneral.h`）⇒ **本任务零贡献** | §2 |
| **③ `cond₁` 估计器可实现性** | **可行**：Hager / Higham 1.5 走的**确实是三角解**（`A⁻¹x` 与 `Aᵀx`），**不需要因子条目访问** ⇒ 本接缝的两个算子**足够**。代价：时间 `O(k·nnz(L))`（k ≈ 2~5 轮，每轮 4 次三角解 ⇒ 一次求解的**常数倍**）、内存 `O(n)`。⚠ 但估计值是**下界** ⇒ **可能漏拒** | §3 |
| **④ 纪律相容性** | **五条全过**（禁裸 new/delete · 禁异常 · 禁 RTTI · 零共享可变状态 · 确定性），逐条给出落点与代价 | §4 |
| **⑤ 是否必须暴露因子访问器** | **不需要** ⇒ **公共面零影响成立**，无须另行裁定。⚠ 但「若改走『取 L·D』路线 ⇒ 裁定 117 明列的数学陷阱会被**引进**」⇒ 建议走本报告的形态 | §1.6 |
| **⑥ 「L 直接当 Cholesky」grep 结论** | **未有**。`src/Linalg/` 全树**没有一处**把 LDLᵀ 的 `L` 当 Cholesky 用；且该树**根本没有广义特征值归约代码** ⇒ 陷阱在本树**尚无落点**（是"将来的风险"，不是"既有的缺陷"） | §5 |

---

## 1. 接缝的精确签名与落点

### 1.1 结论（先给形态，再给论证）

**【事实】** 裁定 117 的路线 A 表（`D-10-dense-rulings.md:2813`）写的是「**Sparse 层新增层内接缝**（施加缓存因子 / 取 `L`·`D`）」⇒ 表里给了**两个候选动作**；同裁定 `:2817` 收敛为「**R1 归约 + 层内三角解接缝 + 显式 SPD 判据**」。
⇒ **本项的判断**：取「**施加缓存因子**」这一个动作，并把它做成**置换透明 + 折入 `D^{1/2}`** 的形态；**不**取「取 `L`·`D`」（理由见 §1.6）。因此：

- **新符号共 2 个**（不是 1 个，也不是 3 个）；
- **声明**：1 处头、1 个新节 ⇒ `src/Linalg/LinalgInternal.h`；
- **定义**：1 处 TU ⇒ `src/Linalg/Solve/Solve.cpp`（**必须**在这里：`Factor` 结构体是该 TU 的私有类型，`Solve.cpp:475-501`，别处拿不到）；
- **公共面**：**零新增**（不进 `include/`）。

### 1.2 精确签名（可直接抄进 `LinalgInternal.h` 的声明文本）

```c
// ── 稀疏 LDLᵀ 因子的三角施加接缝（定义于 Solve/Solve.cpp）────────────────────
//
//  ⚠ **为什么走层内私有头（公共面零变化）**：广义特征值走 **R1 归约**（分解 B 后
//    化为标准问题）⇒ 必须能**对已分解的 B 施加三角算子**；而公共面的因子句柄是
//    **不透明**的（`include/XF/Linalg/Sparse.h:39-42` 的导出清单只有 8 个入口，
//    **无因子访问器**），`XfMat_Solve` 做的是**完整解**（`Solve.cpp:1179-1224`）⇒
//    公共面给不了三角解 ⇒ 接缝落**层内私有头** ⇒ 不进 `include/XF/` ⇒
//    **公共面零变化、ABI 快照零变化**。
//
//  ⚠ **两个设计决定（决定这条接缝为什么长这样）**：
//    ① **置换透明**：算子在**原序**上作用（内部完成 `P` / `Pᵀ` 置换）⇒ 调用方
//       **不需要知道因子里的置换**（置换是因子的私有状态：`Solve.cpp:636`
//       「`perm[new] = old`」）⇒ 调用方不必重建 `Ã = P·A·Pᵀ` ⇒ 少一处可写错的地方。
//    ② **折入 `D^{1/2}`**：算子是 `Lc⁻¹` / `Lc⁻ᵀ`（`Lc = L·D^{1/2}`，`B = Lc·Lcᵀ`）
//       ⇒ **调用方拿不到裸 `L`** ⇒ **「LDLᵀ 的 `L` 直接当 Cholesky 用」这个陷阱
//       （裁定 117：漏 `D` ⇒ 对应对束 (A,B²) ⇒ 谱错）在结构上无法发生**。
//
//  ⚠ **约定（契约的一部分）**：对称族的因子满足 **`P·A·Pᵀ = L·D·Lᵀ`**（`L` 单位
//    下三角、按列存；`D` 为对角、置换序）⇒ `B = Pᵀ·Lc·Lcᵀ·P`。
/// 三角施加：对**已分解**的 `XfMat` 施加缓存的 LDLᵀ 因子（**已折入 `D^{1/2}`**）。
///
/// @param[in]  mat  矩阵句柄（**已用 `XF_DIRECT_LDLT` 分解**；因子挂在矩阵上，
///                  经 `XfMat_Factorize` 产出）。因子是**上次分解时**的快照 ⇒
///                  数值改动后须**重新分解**，否则本入口作用的是**旧因子**。
/// @param[in]  op   运算对象（**原序**）：
///                  - `0` = `Lc⁻¹`（`Lc = L·D^{1/2}`，`B = Lc·Lcᵀ`）；
///                  - `1` = `Lc⁻ᵀ`。
/// @param[in]  x    输入向量（长度 `n`；只读；**原序**）。
/// @param[out] y    输出向量（长度 `n`；就地写；**原序**）。
/// @param[out] work 调用方提供的暂存缓冲（长度 `n`；失败时其内容不确定）。
///                  **不得**与 `x` / `y` 别名。
/// @param[in]  n    向量长度（须 == 矩阵阶数）。
/// @return XF_OK；参数非法（NULL / 负维数 / 未知 `op`）返回 XF_BAD_PARAM；
///         `n` 与阶数不符返回 XF_LINALG_SHAPE；矩阵**尚未分解**或**族不是 LDLT**
///         返回 XF_BAD_PARAM（调用方前置条件未满足）；**存在非正主元**（⇒ B 非 SPD）
///         返回 `XF_LINALG_ILL_COND`；输入或结果含非有限值返回 XF_OVERFLOW。
/// @note **失败时 `y` 保持调用方原值**（不清零；与 `Dense.h:43-44` 的失败纪律同款）。
/// @note **确定性**：前代按 `k` 升序、回代按 `k` 降序**串行**（与 `Solve.cpp:1189-1207`
///       的 `TriSolve` 逐位同序）⇒ 同一输入两次调用**逐位相同**；无 RNG、无并行归约。
/// @see XfCsr_LdltCheckPositive()
XfStatus XfCsr_LdltApplyRaw(XfMat mat, int32_t op, const double* x, double* y,
                            double* work, int64_t n);

/// 正主元检查（**SPD 判定**）：已分解的 LDLᵀ 因子的全部主元是否**严格为正**。
///
/// @param[in]  mat         矩阵句柄（已用 `XF_DIRECT_LDLT` 分解）。
/// @param[out] allPositive 1 = 全部主元 > 0（⇒ 被分解的**存储下半部**是 SPD）；
///                         0 = 存在非正主元（⇒ B 非 SPD）（**可空**）。
/// @param[out] minPivot    最小主元（**带符号**）（**可空**）。
/// @return XF_OK；参数非法 / 尚未分解 / 族不是 LDLT 返回 XF_BAD_PARAM。
/// @note **与 `XfCsr_LdltApplyRaw` 的关系**：`ApplyRaw` **本身也会拒绝非正主元**
///       （要取 `D^{1/2}` 就必须 `d > 0`）⇒ 本入口是**快速失败 + 诊断**通道，
///       **不是**安全网的唯一来源（不能只查不设防）。
/// @note ⚠ **「主元全正」只判**被分解的那一半**：XF 的对称存储只存**下三角**
///       （`Solve.cpp:750-753` 的 `symOp` 分支）⇒ 本入口判的是**下三角所定义的
///       对称矩阵**是否 SPD；**矩阵本身是否真对称**由调用方另行校验
///       （公共面 `include/XF/Linalg/Oper.h:253` 的 `XfMat_CheckSymmetry`）⇒
///       **不需要新接缝**。
/// @see XfCsr_LdltApplyRaw()
XfStatus XfCsr_LdltCheckPositive(XfMat mat, int32_t* allPositive, double* minPivot);
```

### 1.3 落点（精确到文件与位置）

| 项 | 落点 | 依据 / 约束 |
|---|---|---|
| **声明** | `src/Linalg/LinalgInternal.h` —— **新开一节**，建议置于既有「稠密族的取因子接缝」节（`:196-235`）**之后**、`}  // extern "C"`（`:237`）**之前** | 该头是「L2 层内接缝的唯一事实源」（`:6-7`）；公共面**绝不引用**本头（`:27-28`） |
| **定义** | `src/Linalg/Solve/Solve.cpp` —— 既有 `extern "C" { }` 块内，与 `XfMat_Factorize` / `XfMat_Solve` 同 TU | `Factor` 结构体（`:475-501`，含 `perm` / `lColPtr` / `lRowIdx` / `lVal` / `dVal`）是**该 TU 的私有类型**；接缝要取的就是这些字段 ⇒ **别处无法实现** |
| **调用方（未来）** | `src/Linalg/Eigen/EigenGeneral.cpp`（广义模块）—— 以 `#include "LinalgInternal.h"`（**裸文件名**）引入 | `Eigen.cpp:109` / `Iter.cpp:61` / `Precond.cpp:131` / `Solve.cpp:57` / `Oper.cpp:75` / `Ordering.cpp:216` / `Csr.cpp:58` / `DenseBlas.cpp:46` / `DenseFactor.cpp:51` / `DenseTrans.cpp:57` **全部 10 个 L2 TU 都这么引**（实测逐个确认）⇒ 新 TU 同款即可过 lint L001 的「层内私有头」分支（判据：引用者在 `src/` 下且该 basename 在 `src/` 下确实存在） |
| **公共面** | **零新增** | `LinalgInternal.h:11-13` 自述：「本头是私有头…**不入 `include/XF/`**，故不参与 ABI 快照（`tools/abi.py` 只扫 `include/XF/`）」 |

**【事实】顺带发现（须一并处理）**：`LinalgInternal.h:6` 的职责行写「`XfCsr_*` / `XfVec_*` / `XfOper_*` 共 **23 个符号**」⇒ **该计数已过期**：逐条数当前声明为 **28 个**（稀疏本体 12 + 稀疏数值内核 6 + 向量裸缓冲 3 + 句柄乘法 2 + 预条件器 2 + 稠密取因子 3）。加本报告的 2 个 ⇒ **30 个** ⇒ 头部的计数与「导出」清单（`:36-44`）都须一并更新（**纯注释，ABI 中性**）。

### 1.4 语义定义与正确性（为什么必须是「置换透明 + 折入 `D^{1/2}`」）

**【事实·因子约定（源码级）】**
- 对称族：`P·A·Pᵀ = L·D·Lᵀ`（`Solve.cpp:17` 文件头；`:636` 「`perm[new] = old`」；`:742-776` 的 `BuildInitial` 对称分支把 `A[i][j]` 映到置换后位置 `(max(invPerm[i],invPerm[j]), min(...))` ⇒ **对称置换**）。
- `L`：**单位下三角**、**按列存**（`lColPtr` / `lRowIdx` / `lVal`，`Solve.cpp:491-493`）；`D` = `dVal`（对角、置换序，`:494`）。
- 三角解的既有实现（**逐位可参照**）：`Solve.cpp:1189-1207`（前代 → 对角 `D` → 回代）、`DenseFactor.cpp:396-412`（前代 → 对角缩放 → 回代）。

**【推断·推导】** 记 `Lc = L·D^{1/2}` ⇒ `Lc·Lcᵀ = L·D·Lᵀ = P·A·Pᵀ` ⇒ `B = Pᵀ·Lc·Lcᵀ·P`。
本接缝的两个算子定义在**原序**上：

```
Op⁻¹ = Pᵀ·Lc⁻¹·P        Op⁻ᵀ = Pᵀ·Lc⁻ᵀ·P
```

⇒ **归约**：`C = Op⁻¹·A·Op⁻ᵀ = Pᵀ·(Lc⁻¹·Ã·Lc⁻ᵀ)·P`（`Ã = P·A·Pᵀ`）⇒ `C` 与 `Lc⁻¹·Ã·Lc⁻ᵀ` **相似** ⇒ **同谱** ✓。
⇒ **广义特征向量回代**：`x = Op⁻ᵀ·z`（`z` 是 `C` 的特征向量）。验算：
`A·x = Pᵀ·Ã·P·Pᵀ·Lc⁻ᵀ·P·z = Pᵀ·Ã·Lc⁻ᵀ·w = λ·Pᵀ·Lc·w`（`w = P·z`）⇒
`B·x = Pᵀ·Lc·Lcᵀ·P·Pᵀ·Lc⁻ᵀ·w = Pᵀ·Lc·w` ⇒ **`A·x = λ·B·x`** ✓。

**【推断·为什么"置换透明"是必须的（而不是便利）】**
R1 归约的两个矩阵乘法都能写成"**右乘**一个算子"的形式 ⇒ 只需要**向量级**的算子：
- `D₁ = A·Op⁻ᵀ`：`D₁[:,j] = A·(Op⁻ᵀ·e_j)` ⇒ n 次 `op=1` + n 次 SpMV ⇒ `D₁` **保持 A 的稀疏结构** ✓；
- `Cᵀ = D₁ᵀ·Op⁻ᵀ`（由 `(Op⁻¹ A Op⁻ᵀ)ᵀ = Op⁻¹ Aᵀ Op⁻ᵀ = D₁ᵀ Op⁻ᵀ`）：`Cᵀ[:,j] = D₁ᵀ·(Op⁻ᵀ·e_j)` ⇒ **同一个** `u_j` 可复用 ⇒ n 次 SpMV（`D₁ᵀ` 稀疏）✓；
- 回代：`x = Op⁻ᵀ·z` ⇒ 一次 `op=1` ✓。
⇒ **全程只需"向量左乘算子"**，不需要多右端三角解、不需要调用方重建 `Ã` ⇒ **置换透明是必需的形态，不是可选的美化**。

**【推断·内部实现要点（供实现批次）】** `op=0`（`Lc⁻¹ = D^{-1/2}·L⁻¹`）：置换入 → 前代 `L z̃ = x̃` → `z̃[k] /= √d[k]` → 置换出；`op=1`（`Lc⁻ᵀ = L⁻ᵀ·D^{-1/2}`）：置换入 → `z̃[k] = x̃[k]/√d[k]` → 回代 `Lᵀ ỹ = z̃` → 置换出。**前代 / 回代的遍历序必须与 `Solve.cpp:1189-1207` 逐位一致**（按 `k` 升序 / 降序串行）⇒ 确定性。

### 1.5 既有同构接缝对照表（**逐条实测取自源码**，未凭印象）

| # | 接缝（名字） | 签名 | 定义落点 | 谁调用（实测行号） | 与本接缝的**同构点** |
|---|---|---|---|---|---|
| 1 | `XfPrec_ApplyRaw` | `XfStatus (const XfPrecond* pre, const double* r, double* z, double* work, int64_t n)` | `src/Linalg/Precond/Precond.cpp:3891` | `src/Linalg/Iter/Iter.cpp:143` | **句柄 + 裸缓冲 + 调用方提供的 `work` + `n` 校验 + 失败不写出参** ⇒ 与 `XfCsr_LdltApplyRaw` **形态最接近的一条** |
| 2 | `XfPrec_Describe` | `XfStatus (const XfPrecond* pre, int32_t* kind, int64_t* n)` | `Precond.cpp:3953` | `Iter.cpp:388` | **句柄 + 出参查询 + `int32_t*` 出参当布尔** ⇒ 与 `XfCsr_LdltCheckPositive` 的 `allPositive` 同款 |
| 3 | `XfOper_SpMV` | `XfStatus (XfMat mat, const double* x, double* y, double alpha, double beta)` | `src/Linalg/Oper/Oper.cpp:375` | `Oper.cpp:471`（`XfMat_MulVec`） | **以 `XfMat` 为入参的句柄级入口 + 裸缓冲出参** |
| 4 | `XfCsr_AttachFactor` / `XfCsr_FactorBlock` | `XfStatus (XfMat mat, void* block)` / `void* (XfMat mat)` | `src/Linalg/Sparse/Csr.cpp:594` / `:605` | `Solve.cpp:1102` / `Solve.cpp:963` | **本接缝的"取因子"通道**：新接缝就在 `Solve.cpp` 内用同一个 `XfCsr_FactorBlock` 拿因子 ⇒ **不新增取因子通道** |
| 5 | `XfDense_LdltFactors` | `XfStatus (const void* ldlt, int64_t* n, const XfScalar** factors)` | `src/Linalg/Dense/DenseFactor.cpp:464` | 白盒判据用（层内） | **"因子白盒"接缝的既有形态** ⇒ 证明"层内私有头取因子"这条路**已获批准且不扩公共面**；本接缝是它的**施加**版（更收敛：不暴露条目） |
| 6 | `XfDense_LdltSolve` | `XfStatus (const XfDenseLdlt* ldlt, int64_t n, const double* b, double* x)` | `DenseFactor.cpp:374` | 公共面 `Dense.h:430` | **稠密版"LDLᵀ 三角解"**：同样按 L → D → Lᵀ 三段（`:396-412`）⇒ 本接缝的**数值骨架**有现成参照 |
| 7 | `XfCsr_ProbeSymmetry` | `XfStatus (XfMat mat, double tol, int32_t symMode, int32_t* declared, int32_t* observed, int32_t* agree, int32_t* sampleNums, double* asymRel, double* skewRel)` | `Sparse/Csr.cpp:708` | `Oper.cpp:267` / `:288` | **`int32_t` 模式选择子 + `int32_t*` 出参当布尔** ⇒ `op` 与 `allPositive` 的写法有现成同构 |
| 8 | `XfVec_DotRaw` | `XfStatus (const double* a, const double* b, int64_t n, double* value)` | `Sparse/Csr.cpp:1041` | `Oper.cpp:606` · `DenseBlas.cpp:139` · `DenseTrans.cpp:142/359/382` · `Iter.cpp:95/483/508` | **"按下标升序串行折叠"的归约纪律**（`:157-158` 头注）⇒ 本接缝的三角解**同款串行** |
| 9 | `XfCsr_SymbolicAnalyze` | `XfStatus (const int64_t* rowPtr, const int32_t* colIdx, int64_t n, const int32_t* p, int32_t symmetric, int32_t* etree, int32_t* colCount, int64_t* nnzL)` | `Sparse/Csr.cpp:1088` | `Solve.cpp:1028` · `Ordering.cpp:1912`（带宽） | **"层内私有头里放跨 TU 的数值/结构内核"**的既有形态 ⇒ 新接缝同款 |

**【事实】头本身的接缝纪律（本接缝逐条遵守）**（`LinalgInternal.h:24-32`）：
① 符号一律取 **C ABI 链接形式**（否则同名重载在 C++ 侧无法跨 TU 稳定解析）⇒ 新符号用 `extern "C"` + 无重载 + `int32_t` 模式选择子（**不引入新枚举**，与该头既有做法一致：`symMode` 是裸 `int32_t`）；
② 本头**只声明不定义** ⇒ 定义放 `Solve.cpp`；
③ 公共面**绝不引用**本头 ⇒ 新符号**不进** `include/`；
④ 每条声明与定义处签名**逐字一致** ⇒ 实现时照抄 §1.2 的文本。

### 1.6 为什么不取「取 `L`·`D`」（裁定 117 表里的另一个候选动作）

**【推断】** 裁定 117 `:2813` 的表给了两个动作：「施加缓存因子 / 取 `L`·`D`」。**本项建议取前者**，理由三条：

1. **陷阱的结构性消除**：裁定 117 `:2818` 明列「**LDLᵀ 的 `L` 不能直接当 Cholesky 用**（漏掉 `D` 因子 ⇒ 谱错）」并要求**前置拦截**。若走「取 `L`·`D`」，这条陷阱就**原样交给调用方**（调用方须自己记得 `Lc = L·D^{1/2}`）；走「施加」形态 ⇒ **调用方拿不到裸 `L`** ⇒ 陷阱**写不出来**。
2. **接缝数不增**：折入 `D^{1/2}` 之后，**同一条**接缝同时服务 R1 归约与 `cond₁` 估计器（§3）⇒ 不需要「取 L」+「取 D」+「施加」三条。
3. **收敛性更好**：「取 L·D」会**扩大层内的暴露面**（因子条目进入调用方视野 ⇒ 布局约定变成跨模块契约）；「施加」只暴露**两个数学算子 + 一个主元符号**。

⚠ **代价（如实列出）**：① 接缝内部要多做 `O(n)` 的置换与缩放（相对 `O(nnz(L))` 的三角解可忽略）；② 调用方**失去**「直接读 `D` 的对角做诊断」的能力 ⇒ 用 `minPivot` 出参补上（`XfCsr_LdltCheckPositive` 已给）；③ 若将来有**别的**用途需要裸 `L`（例如白盒判据要检查 `L` 的结构），则**另开**一条「取因子」型接缝（形态照 `XfDense_LdltFactors`，§1.5 第 5 条），**不混进这一条**。

### 1.7 调用方的落地序列（本接缝要支撑的完整用法）

```
（1）XfMat_CheckSymmetry(B, tol)                    ← 公共面 Oper.h:253（对称性；失败码 ILL_COND）
（2）XfMat_Factorize(B, opts{kind=XF_DIRECT_LDLT})   ← 公共面 Sparse.h:460（因子挂上矩阵）
（3）XfCsr_LdltCheckPositive(B, &allPos, &minPivot)  ← 新接缝①：SPD 判定；!allPos ⇒ XF_LINALG_ILL_COND
（4）cond₁ 估计（§3）：k 轮 { y ← Lc⁻¹x ; z ← Lc⁻ᵀy ; x ← sign(z) }
    ⇒ cond1 = ‖B‖₁ · ‖y‖₁/‖x‖₁ ；cond1 > 1e6 ⇒ XF_LINALG_ILL_COND（裁定 117 的阈值）
（5）R1 归约：C = Op⁻¹·A·Op⁻ᵀ
    u_j ← Op⁻ᵀ·e_j（n 次 op=1）；D₁[:,j] ← A·u_j；Cᵀ[:,j] ← D₁ᵀ·u_j
（6）对 C（C 稠密 n×n）做对称特征分解 ⇒ λ, z
（7）回代：x ← Op⁻ᵀ·z（一次 op=1）⇒ 广义特征向量
```

**【推断·代价量级】**
- 归约：`O(n·(nnz(L) + nnz(A)))` 次浮点；`C` 稠密 ⇒ 内存 `8n²` 字节（`n` 很大时是**主成本**，比接缝本身贵）；
- 特征分解：稠密 `O(n³)`（**这是广义模块的成本大头，不是接缝的**）；
- 接缝单次调用：`O(nnz(L) + n)`。

---

## 2. 公共面零影响的**实测**证据

### 2.1 机制（为什么层内私有头必然零影响）

**【事实】** `src/Linalg/LinalgInternal.h:11-13` 逐字：「**本头是私有头（层内接缝），刻意不进公共面**：头落在 `src/Linalg/` 下，**不入 `include/XF/`**，故**不参与 ABI 快照**（`tools/abi.py` 只扫 `include/XF/`）」。
⇒ 本报告的 2 个新符号落该头 ⇒ **不进 ABI 快照** ⇒ **公共面零影响**（机械成立）。

### 2.2 实测：`abi.py --check`

**⚠ 先说清楚一件必须如实报告的事**：**当前工作树里 `abi.py --check` 是 exit 1**，但**漂移项全部不是本任务造成的** —— 本任务**未新增、未修改任何 `include/` 下的文件**（唯一新增文件在 `docs/DEFECTS/evidence/` 下）。

**【实测·全树】**（`wsl -d Ubuntu-26.04`，`python3 tools/abi.py --check --root .`）：

```
abi: 公共头契约漂移。变更须走「提升 minor + 接口评审」。
  + 新增：# include/XF/Linalg/EigenGeneral.h          ← 其他组员在途（负责人起草的公共头）
  + 新增：# include/XF/Solver/CoupledFault.h          ← 其他组员在途
  + 新增：# include/XF/Solver/FatigueCurve.h          ← 其他组员在途
  + 新增：FL condB                                   ← 上面那个头的字段
  + 新增：FL subProblemId
  + 新增：FN XfStatus XfEigenGeneral_AskModes(...)
  + 新增：FN XfStatus XfEigenGeneral_AskReport(...)
  + 新增：FN XfStatus XfEigenGeneral_AskVectors(...)
  + 新增：FN XfStatus XfEigenGeneral_Create(...)
  + 新增：FN XfStatus XfEigenGeneral_Solve(XfMat a, XfMat b, const XfEigenGeneral* eigen);
  + 新增：FN XfStatus XfFatigueCurve_Ask(...)
  + 新增：FN XfStatus XfFatigueCurve_Register(...)
  + 新增：FN XfStatus XfCoupled_AskFaultReport(...)
  + 新增：FN XfStatus XfCoupled_SolveFault(...)
  + 新增：FN typedef XfStatus (*XfCoupledBlockFn)(...)
FULL_ABI_EXITCODE=1
```

**【实测·HEAD 基线树（排除全部未跟踪的公共头）】** ⇒ **这就是「2543 条 / exit 0」的实测证据**：

```
$ git archive HEAD include | tar -x -C /tmp/xf_abi_head     # 只导出已提交的公共头（64 个）
$ cp docs/ABI/* /tmp/xf_abi_head/docs/ABI/
$ python3 tools/abi.py --check --root /tmp/xf_abi_head
abi: 快照一致（版本 0.2.0，2543 条）
HEAD_ABI_EXITCODE=0
$ wc -l docs/ABI/XF_0.2.0-abi.txt
2543 docs/ABI/XF_0.2.0-abi.txt
```

⇒ **已提交基线 = 2543 条 / exit 0**（与派工单要求逐字相符）；**当前 exit 1 的唯一原因是三名其他组员在途的未跟踪公共头**。

**【实测·本任务的贡献量】** `git status --porcelain` 在本任务全程只有 `docs/DEFECTS/evidence/eigen_general_seam.md`（本报告）一个新增文件落在**受跟踪范围内的新增**；**`include/` 下零改动** ⇒ **本任务对 ABI 的贡献 = 0 条**。

**【事实·附带观察（对负责人有用，不是我要裁的）】** 从上面的 ABI diff 里能看到在途的 `include/XF/Linalg/EigenGeneral.h` 的入口形态：`XfEigenGeneral_Solve(XfMat a, XfMat b, const XfEigenGeneral* eigen)` ⇒ **B 是 `XfMat` 句柄** ⇒ 与本报告的接缝形态（**对 `XfMat` 句柄施加**）**兼容** ✓；报告结构里有 `FL condB` ⇒ 与 §3 的 `cond₁` 估计器**对得上** ✓。（以上只依据 ABI diff 输出，**我未读**该头文件本身——它不在我的读范围内。）

### 2.3 实测：`prose_matrix_check.py`（派工单的验收命令）

```
$ python3 tools/prose_matrix_check.py --root .
prose_matrix_check: 扫描 67 个公共头（47 个含失败矩阵块 / 20 个无块，本门禁不覆盖） / 对账 297 个入口 / 状态码登记表 62 码
prose_matrix_check: 发现 312 处差异（PM001 2、PM002 12、PM003 1、PM004 297）
prose_matrix_check: 逐码分布 `XF_NOT_IMPLEMENTED` 163、`XF_OVERFLOW` 134、`XF_BAD_PARAM` 11、`XF_LINALG_NO_CONVERGE` 1、`XF_MATH_NO_CONVERGE` 1、`XF_MESH_NOT_FOUND` 1
prose_matrix_check: PM001 逐码分布 `XF_LINALG_NO_CONVERGE` 1、`XF_MATH_NO_CONVERGE` 1
prose_matrix_check: PM002 逐码分布 `XF_BAD_PARAM` 11、`XF_MESH_NOT_FOUND` 1
prose_matrix_check: PM004 逐码分布 `XF_NOT_IMPLEMENTED` 163、`XF_OVERFLOW` 134
prose_matrix_check: 「共同纪律」段解析到声明的头 45 个（逐头判定 ⇒ 不用全局硬编码码集合）
prose_matrix_check: 散文里的**非承诺提及** 6 处（否定式 1 / 历史引述·对比性 5）
PROSE_EXITCODE=0
```

⇒ **exit 0** ✓（派工单的验收命令达标）。

**⚠ 如实报告两处与基线的差异（都不是本任务造成的）**：
1. **PM001 = 2**（基线为 0）：两处**全部**落在 **`include/XF/Solver/CoupledFault.h:97-98`**（其他组员在途的公共头）——
   `PM001: 入口 XfStatus 的 @return 承诺 XF_LINALG_NO_CONVERGE，但失败矩阵块里没有该入口的行`
   `PM001: 入口 XfStatus 的 @return 承诺 XF_MATH_NO_CONVERGE，但失败矩阵块里没有该入口的行`
   ⇒ **与本任务无关**；但**该头目前确实有两处 PM001**，建议转告其所有者（这是"失败矩阵块缺该入口行"的自查项）。
2. **计数整体上移**（64→67 个公共头、289→298 个入口、309→312 处差异）：同样是那三个**在途公共头**带来的（`FatigueCurve.h` / `CoupledFault.h` / `EigenGeneral.h`）⇒ 不是本任务造成。
   ⚠ **计数在本任务期间仍在漂**（入口数 289 → 297 → 298，同一小时内两次变化）⇒ 因为**其他组员正在并发写公共头** ⇒ 本节数字是**快照**，不是稳定基线；**判读时须按"当前工作树"取样**。

---

## 3. `cond₁` 估计器的可实现性（判据 ③）

### 3.1 前提核实：**Hager / Higham 1.5 走的确实是三角解**（不是因子访问）

**【推断·核实结论】** **前提成立**。论证：

- **Hager 算法（1-范数条件数估计的标准做法）**：维护一个 `±1` 向量 `x`，迭代
  `y = A⁻¹·x`（一次求解）→ `z = Aᵀ·y`（一次**带转置**的求解）→ `x = sign(z)`；
  收敛后 `‖A⁻¹‖₁ ≈ ‖y‖₁ / ‖x‖₁`，再乘 `‖A‖₁`（**精确**，列和直接算）。
  ⇒ **两次求解 + 一次精确范数** ⇒ **只要有分解因子，全程只需三角解**（`A⁻¹x` = 前代 + 回代；`Aᵀy` = 反向的两段）。
- **Higham 的 1.5 变体**：把起点固定为 `e₁`（**无随机向量**）⇒ **确定性** ✓（XF 的确定性纪律禁 RNG；经典的 Hager 形式用随机向量 ⇒ **不可用**，必须用 1.5 变体或固定向量版）。
- **对 `B = Lc·Lcᵀ`**：
  `B⁻¹ = Pᵀ·Lc⁻ᵀ·Lc⁻¹·P` ⇒ `B⁻¹·v = Op⁻ᵀ·(Op⁻¹·v)`；
  `Bᵀ = B` ⇒ `Bᵀ·v = Op⁻¹·(Op⁻ᵀ·v)`；
  ⇒ **两个算子各一次即足** ⇒ **本报告的 `op=0` / `op=1` 完全够用** ⇒ **不需要因子条目访问器**。

⇒ **判据 ⑤ 的担心不成立**：**不必**暴露因子访问器 ⇒ **公共面零影响**成立。

**【事实·为什么公共面也做不到（说明这条接缝不是"锦上添花"）】** 公共面的 `XfMat_Solve` 只给**完整解**（`Solve.cpp:1179-1224`）⇒ 只能算 `B⁻¹v`，**给不了 `Bᵀv`** ⇒ Hager 迭代的**第二步无法完成** ⇒ **必须**有层内接缝。

### 3.2 代价（量级）

| 项 | 量级 | 说明 |
|---|---|---|
| **时间** | `O(k·nnz(L))`，`k` = 迭代轮数（1.5 版典型 2~5），每轮 **4 次三角解**（`A⁻¹x` 两次、`Aᵀx` 两次）⇒ **一次求解的常数倍**（不是阶数倍） | 每次三角解 `O(nnz(L) + n)` |
| **内存** | `O(n)` × 2~3 个向量（`x` / `y` / `z`） | 调用方复用同一个 `work` 缓冲即可 ⇒ 净增 `O(n)` |
| **`‖B‖₁`** | `O(nnz(B))` | ⚠ **对称矩阵只存下三角** ⇒ 列和须按**对称补全**算；否则 `‖B‖₁` 偏小 ⇒ `cond₁` 偏小 ⇒ **闸门被放宽** ⇒ **必须写进实现批次的验收清单** |
| **与 R1 归约的关系** | 共用同一份因子 ⇒ 归约的 `O(n·(nnz(L)+nnz(A)))` 之外，估计器只加**常数倍** | 分解**只做一次**（`XfMat_Factorize`） |

### 3.3 ⚠ 必须随实现批次一起交付的性质说明（**不是**接缝能力问题，是估计器性质）

**【推断】** 1-范数估计器给出的是 **`‖A⁻¹e₁‖₁`（单列）⇒ 是 `‖A⁻¹‖₁` 的下界** ⇒ 估计值**偏小** ⇒ `cond₁` 估计**偏小** ⇒ **可能漏拒**真正病态的 `B` ⇒ **闸门不是密闭的**。
⇒ 建议（**供裁定，不代裁**）：把闸门写成「**估计值 × 裕度 > 1e6**」或「**估计值 + 已知误差界 > 1e6**」（Higham 的 1.5 变体自带误差界）⇒ 方向是**收紧**（与裁定 117 `:2804`「判据只许变严」一致）✓。
⇒ ⚠ 这**不影响**接缝的形态（本接缝已给出足够的算子），属实现批次的**判据口径**项。

---

## 4. 既有 L2 层内私有纪律的逐条核对（判据 ④）

| # | 纪律 | 本接缝的相容性 | 落点 / 代价 |
|---|---|---|---|
| 1 | **禁裸 `new`/`delete`（一律 `XfMem` / `XfArena`）** | ✅ **接缝零分配**：全部暂存走**调用方提供的 `work`**（形态照 `XfPrec_ApplyRaw`，`Precond.cpp:3891`）⇒ **接缝内一行分配都没有** ⇒ 天然合规。若实现时改走内部分配，**只能**用 `XfMem_Alloc`/`XfMem_Free`（`Solve.cpp:70-79` 的 `AllocT` 薄壳）或 `XfArena_*`（因子就住在矩阵的 Arena 上，`Solve.cpp:546-632`） | 定义处；代价：无 |
| 2 | **禁异常** | ✅ C ABI（`extern "C"`）+ 纯算术 ⇒ 无 `throw`、无 `try/catch`、无 `std::vector` 等抛异常的容器 ⇒ 错误**一律经返回码**表达 | 全函数 |
| 3 | **禁 RTTI** | ✅ 不涉及多态 / `typeid` / `dynamic_cast`；因子识别用**魔数** `kFactorMagic`（`Solve.cpp:469`，与 `Solve.cpp:963` 的既有消费路径同款）⇒ **非 RTTI 的身份校验** | 定义处 |
| 4 | **零共享可变状态** | ✅ 接缝**只读**因子（`const Factor*`）：不写因子、不写矩阵、不写任何静态量；只写调用方的 `y` 与 `work` ⇒ **可并发**。<br>⚠ **反面教材（须避开）**：`XfDense_LdltSolve` 把暂存挂在因子上（`DenseFactor.cpp:69` 的 `work` 字段、`:390` 取 `ldlt->work` 后在 `:399`/`:404`/`:411` 直接写它）⇒ 那会**写因子内部** ⇒ 破坏"因子只读"与"同一因子可并发求解"⇒ **本接缝不得照抄这一点**（这正是选"调用方提供 `work`"的第二个理由） | 定义处；代价：无 |
| 5 | **确定性（归约按下标升序串行）** | ✅ 前代按 `k` **升序**、回代按 `k` **降序**、**串行**（与 `Solve.cpp:1189-1207` 的 `TriSolve` **逐位同序**）⇒ 同一输入两次调用**逐位相同**；置换是**双射且确定**（`Ordering.cpp:1885-1894` 的双射校验、`invPerm[perm[k]] == k` 不变量）；**无 RNG**、无并行归约、无哈希序 ⇒ 满足 G8 确定性门禁 | 定义处 |
| 6 | 线程 | ✅ 无共享可变状态 ⇒ 可并发调用（同一矩阵的**分解**仍 ctx-confined，与 `Sparse.h:43` 的线程条一致） | — |
| 7 | 失败纪律 | ✅ 除 `XF_OVERFLOW` 外**一切失败不写出参**（`y` 保持调用方原值；`work` 失败时内容不确定）——与 `Dense.h:43-44`、`XfPrec_ApplyRaw` 同款 ⇒ 符合「求解失败绝不清零解向量」硬纪律 | 全函数 |

---

## 5. ⚠ 判据 ⑥：「LDLᵀ 的 `L` 直接当 Cholesky 用」的 grep 结论

### 5.1 结论：**未有**（且该树根本没有广义特征值归约代码）

**【事实】** 在 `src/Linalg/` **全树** grep（`lVal[` / `dVal[` / `p->diag[` / `chol` / `Lc` / `invL` 等），把**每一条 LDLᵀ 族的因子使用点**逐个核过：

| 使用点 | 是否施加了 `D` | 结论 |
|---|---|---|
| `src/Linalg/Solve/Solve.cpp:1179-1224`（`TriSolve`，稀疏 LDLᵀ 求解） | ✅ 前代 `L y = ỹ`（`:1189-1194`）→ **对角 `D z = y`**（`:1197-1199`）→ 回代 `Lᵀ x = z`（`:1200-1207`） | **正确**（`D` 被施加） |
| `src/Linalg/Dense/DenseFactor.cpp:374-422`（`XfDense_LdltSolve`，稠密 LDLᵀ 求解） | ✅ 前代（`:396-402`）→ **对角缩放 `w = D⁻¹z`**（`:403-405`）→ 回代（`:406-412`） | **正确** |
| `src/Linalg/Precond/Precond.cpp:593-663`（IC，**LDLᵀ 变体**的不完全分解） | ✅ 递推显式含 `d_k`（`:628`、`:637`） | **正确** |
| `src/Linalg/Precond/Precond.cpp:666-725`（IC 的施加段） | ✅ 前代（`:705-708`）→ **显式 `y[i] /= p->diag[i]`**（`:711-714`）→ 回代（`:719-724`） | **正确** |
| `src/Linalg/Dense/DenseFactor.cpp:141-162`（`LdltFactorize`，稠密分解本身） | ✅ `d > 0` 才继续（`:148-150`）⇒ 产出的是**真 LDLᵀ**（`A = L·D·Lᵀ`） | **正确**（且**非正定会失败**） |
| `src/Linalg/Precond/Precond.cpp:2359-2386`（`DenseCholesky`） | —— | **不是本陷阱**：这是**真 Cholesky**（`A = L·Lᵀ`，对角取 `sqrt`，`:2383`）⇒ 与「把 LDLᵀ 的 `L` 当 Cholesky」无关 |

⇒ **穷举结论**：`src/Linalg/` 里**所有** LDLᵀ 族的因子使用点**都施加了 `D`** ⇒ **「漏 `D`」的陷阱在树里没有落点**。

**【事实】更强的一条**：`src/Linalg/` 全树**没有任何广义特征值归约代码**（`Eigen.cpp` 在 `mass != NULL` 时**显式拒绝** ⇒ 裁定 82 D8 登记的现状）⇒ 该陷阱在 XF 里**目前是"将来的风险"，不是"既有的缺陷"**。

### 5.2 但裁定 117 的"前置拦截"仍然有效 —— 正是本报告形态的由来

**【推断】** 正因为**将来**要做 R1 归约，陷阱**会被引进**的机会才存在 ⇒ 裁定 117 `:2818` 要求前置拦截是对的。
⇒ **本报告的形态（折入 `D^{1/2}`）就是把拦截做进接缝里**：调用方**拿不到裸 `L`** ⇒ **「漏 `D` ⇒ 对应对束 (A,B²) ⇒ 谱错」这条错法在结构上写不出来**。
⇒ ⚠ **同时要拦的第二条错法**：「**解 B 两次**得 `B⁻¹AB⁻¹`」⇒ 对应对束 **(A,B²)** ⇒ 谱不同（裁定 117 `:2818`）⇒ **接缝的形态天然挡住它**：本接缝只提供 `Lc⁻¹` / `Lc⁻ᵀ`（**含 `D^{1/2}`**）⇒ 归约必须写成 `C = Op⁻¹·A·Op⁻ᵀ` ⇒ **写不出 `B⁻¹AB⁻¹`** ✓。

---

## 6. 待负责人裁定 / 确认的点（**我不代裁**）

| # | 待裁点 | 我的建议（仅供裁定） | 性质 |
|---|---|---|---|
| 1 | **符号前缀**：本报告用 `XfCsr_*`（与「因子块」族 `XfCsr_AttachFactor`/`XfCsr_FactorBlock` 同族，且避免与公共面的 `XfMat_Solve` 混淆）；备选 `XfSolve_*`（与「按定义 TU 分族」的惯例更整齐，但会多一个族） | 建议 `XfCsr_*`（同族、免增族）；该节的「定义于」注释须写「`Sparse/Csr.cpp` 与 `Solve/Solve.cpp`」 | 命名（低风险） |
| 2 | **未分解 / 族不是 LDLT 的码**：本报告用 `XF_BAD_PARAM`（当"调用方前置条件未满足"） | 建议 `XF_BAD_PARAM`，并在 `@return` 里逐字写明「调用方前置条件未满足」；**若**负责人认为该语义应归 `XF_LINALG_SHAPE`（同层同错同码，D-06 裁定 4），则**须一并核 `XfPrec_ApplyRaw` 等既有接缝**是否同码 ⇒ 可能是**跨接缝的一致性修订**，不是本项能单方面定的 | **码义（需裁定）** |
| 3 | **`cond₁` 闸门的裕度写法**（§3.3）：估计值是**下界** ⇒ 会**漏拒** | 建议写成「估计值 × 裕度 > 1e6」或「估计值 + 误差界 > 1e6」⇒ 方向是**收紧**（与裁定 117「判据只许变严」一致） | 判据口径（需裁定） |
| 4 | **`‖B‖₁` 的对称补全口径**（§3.2） | 建议**写进实现批次的验收清单**（对称矩阵只存下三角 ⇒ 列和须补全 ⇒ 否则闸门被放宽） | 实现细节（建议采纳） |
| 5 | **头内符号计数过期**：`LinalgInternal.h:6` 写「23 个符号」，实际 **28 个** ⇒ 加本报告 2 个 ⇒ **30 个** | 建议在实现批次里**一并订正**该计数与「导出」清单（`:36-44`）⇒ 纯注释、ABI 中性 | 文档订正（建议采纳） |
| 6 | **写冲突风险**：当前**另一名组员正在改 `src/Linalg/Eigen/Eigen.cpp`** 并新建 `include/XF/Linalg/EigenGeneral.h` | 建议：`src/Linalg/LinalgInternal.h` 的**写入权只派一人**；实现批次开工前先确认在途的 `EigenGeneral` 草稿**是否已自带同族接缝**（若有 ⇒ 命名须对齐，避免两条同义接缝） | 调度（需负责人定） |

---

## 7. 探针与复现命令（全部在 `build/eigseam/`，已被 gitignore）

| 文件 | 内容 |
|---|---|
| `build/eigseam/accept.sh` | 验收：`abi.py --check` + `prose_matrix_check.py`（各留日志与退出码） |
| `build/eigseam/accept2.sh` | 同上（第二次跑，留 `prose_check2.log`） |
| `build/eigseam/abi_probe.sh` | `abi.py --help` + `docs/ABI/` 快照清单与行数 |
| `build/eigseam/abi_baseline.sh` | 在**排除**未跟踪 `FatigueCurve.h` 的副本树上跑 `--check`（用于定位漂移来源） |
| `build/eigseam/abi_head.sh` | 在 **HEAD 基线树**（`git archive HEAD include`）上跑 `--check` ⇒ **2543 条 / exit 0** 的证据 |

复现（WSL 侧）：

```
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && bash build/eigseam/abi_head.sh"
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && bash build/eigseam/accept2.sh"
```

---

## 8. 读范围声明（**如实列出超出派工单清单的部分**）

派工单给的清单：`src/Linalg/LinalgInternal.h` · `src/Linalg/Solve/Solve.cpp` · `src/Linalg/Dense/DenseFactor.cpp` · `include/XF/Linalg/Sparse.h` · `include/XF/Linalg/Dense.h` · `docs/DEFECTS/evidence/eigen_general_precheck.md` · `docs/DEFECTS/D-10-dense-rulings.md` 裁定 82 / 117 段。

**本项实际额外触及的内容（全部为 grep 级，未通读）**：

| # | 文件 / 范围 | 触及方式与用途 |
|---|---|---|
| 1 | `include/XF/Linalg/Oper.h` | **grep**（2 处命中）：确认公共面有 `XfMat_CheckSymmetry`（`:253`）与其失败矩阵行（`:388`）⇒ §1.2 里"对称性校验**不需要新接缝**"的依据。**未通读** |
| 2 | `src/Linalg/Sparse/Csr.cpp` | **grep -C 4**（`XfCsr_AttachFactor` / `XfCsr_FactorBlock`，各 4 行上下文）⇒ 确认"因子块挂在矩阵上"的语义（§1.5 第 4 条）。**未通读** |
| 3 | `src/Linalg/Precond/Precond.cpp` | **grep -C 6**（`p->diag[`，约 40 行上下文）⇒ 判据 ⑥ 所需的 IC（LDLᵀ 变体）是否施加 `D`。**未通读** |
| 4 | `src/Linalg/` **全树**（`Oper.cpp` / `Iter.cpp` / `Ordering.cpp` / `Eigen.cpp` / `DenseQr.cpp` / `DenseBlas.cpp` / `DenseTrans.cpp` / `Backend/Stub.cpp`） | **grep 级**，用途：① 判据 ⑥（陷阱模式）；② 填 §1.5 的"谁调用"列。**未通读任何一个** |
| 5 | `src/Linalg/Eigen/EigenGeneral.cpp` | **不存在**（尚未创建）⇒ 本项**未预读**任何在途的广义实现 |
| 6 | `include/XF/Linalg/EigenGeneral.h`（在途） | **未读**。§2.2 末尾对其入口形态的观察**仅来自 `abi.py` 的 diff 输出** |
| 7 | `tools/abi.py` / `tools/prose_matrix_check.py` | **未读源码**；只用 `--help` 与运行结果 |

⇒ **未读任何 `txt/XF/` 文档、未读 README、未读未列出的源文件全文。**

---

## 9. 诚实报告（没做到的 / 有保留的）

1. **未做**：**接缝的实现与实测**（本项只出形态报告，**未写任何实现代码**）⇒ §1.4 的正确性推导是**纸面推导**，**尚未用代码验证**。⇒ 建议实现批次把「`C` 与 `Lc⁻¹ÃLc⁻ᵀ` 谱相同、`A·x = λ·B·x` 成立」写成**独立断言**（用构造性 oracle），而不是只做残差抽查。
2. **未做**：`cond₁` 估计器的**数值实测**（§3 是可行性与代价的论证，**没有跑数字**）⇒ 「下界 ⇒ 漏拒」的风险幅度**未量化**（需在实现批次用构造性 `B`（已知 `cond₁`）实测估计值与真值的比值）。
3. **未做**：**§1.4 的置换透明性**与 XF 既有 `TriSolve` 的**逐位一致性验证**（两者作用的是不同的算子，**不要求逐位相同**，但要求"同一因子、同一输入 ⇒ 确定性"）。
4. **未做**：**未核**在途的 `EigenGeneral.h` 草稿是否已自带同族接缝（不在读范围）⇒ §6 第 6 条的**写冲突风险**须由负责人裁决后再派实现批次。
5. **未做**：`abi.py --check` 在**当前全树**上不是 exit 0（是 exit 1）⇒ 我**没有**放宽判据来制造绿灯；改为**给出 HEAD 基线树的 exit 0 / 2543 条实测**，并**逐条列出**漂移来源（三个其他组员在途的公共头）。
6. **未做**：**未核** `prose_matrix_check` 的 PM001 判定是否"判红"——工具输出里 PM001 与 PM004 一同打印但整体 **exit 0**；我只如实报告了「PM001 = 2，来源是 `CoupledFault.h:97-98`」。
7. **未代裁**：符号前缀（§6-1）、未分解的码（§6-2）、`cond₁` 裕度写法（§6-3）、写冲突的调度（§6-6）**一律留给负责人**。
