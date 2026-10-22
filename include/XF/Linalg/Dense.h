/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Dense.h
 *  模块:   linalg（L2） / dense（稠密线代）
 *  职责:   稠密线代族入口面：BLAS-1/2/3、LU、LDLᵀ、QR、对称性诊断
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是稠密族的独立入口面**（D-09 裁定 27~38、D-10 裁定 39~5x）：
 *      稀疏族走 `XfMat` + `XfField` 通道，稠密族走**裸 `XfScalar*`** 通道 ⇒
 *      两者形态不同、命名必须分界（`XfDense_*` vs `XfMat_*` / `XfVec_*`）。
 *      公共结构的字段与枚举成员都进 ABI 快照 ⇒ 给既有公共结构追加字段或枚举
 *      成员即为破坏性变更 ⇒ 本族的一切都放在**新头**里，**既有公共面零变化**。
 *
 *      **0.1.0 的能力边界**：本族入口按批次落地；**未落地的入口恒返
 *      `XF_NOT_IMPLEMENTED`（MILD）**，绝不静默做近似或退回别族。
 *
 *      **码义分叉（已登记）**：稠密 LU 用**部分选主元** ⇒ `XF_LINALG_SINGULAR`
 *      意味**真奇异**；稀疏 `XfMat_Solve` **无 pivot** ⇒ 同一码意味**遇零主元**
 *      （未必真奇异）。稠密侧**不**继承稀疏侧的宽松含义。
 *
 *      **对称性不自动检查**：对称性由**入口选择**承担（`LdltFactor` 假定对称、
 *      `LuFactor`/`QrFactor` 不假定）；要校验请显式调 `XfDense_CheckSymmetry` ⇒
 *      喂非对称矩阵给 `LdltFactor` **不报** `XF_LINALG_SHAPE`。
 *
 *      **稠密对称矩阵必须整填且逐元素对称** —— **与稀疏的"只存下三角"相反**；
 *      按稀疏习惯只填下三角 ⇒ 对称性判据**必然报** `XF_LINALG_SHAPE`。
 *
 *      **长度责任在调用方**：裸指针入口**查不出长度** ⇒ 越界读的后果由调用方
 *      承担；本层只拦"参数自身非法"（NULL / 负维数 / 枚举越界 / lda 不足）。
 *      **维数上界**：维数不得超过 `INT32_MAX`（置换数组用 `int32_t`）⇒ 越界返
 *      `XF_BAD_PARAM`（**不**静默截断）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、math/value
 *  导出:   XfDenseUplo、XfDenseTrans、XfDenseLu、XfDenseLdlt、XfDenseQr、
 *          XfDense_Axpy、XfDense_Scal、XfDense_Dot、XfDense_Nrm2、
 *          XfDense_Gemv、XfDense_Symv、XfDense_Trsv、XfDense_Gemm、
 *          XfDense_Syrk、XfDense_Trsm、XfDense_LuFactor、XfDense_LuSolve、
 *          XfDense_LdltFactor、XfDense_LdltSolve、XfDense_QrFactor、
 *          XfDense_QrSolve、XfDense_QrApply、XfDense_QrApplyT、
 *          XfDense_CheckSymmetry
 *  不变量: 失败时除 XF_OVERFLOW 外不出参；因子类入口的输入缓冲逐位不变；
 *          求解类入口的解向量保持调用方原值
 *  线程:   入口不持有跨调用状态（可并发调用；同一 Arena 不可并发）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-09 裁定 27~38 + D-10 裁定 39~5x；19 入口）
 *      2026-10-20  rev2  **落地前的缺陷订正**（D-10 裁定 51~56）。⚠ 本次订正
 *                        **不是**对外 ABI 破坏：**稠密族尚无任何实现、无外部调用方**，
 *                        且既有 2495 条 ABI 条目**逐字不动**（只改本族自己的条目）。
 *                        ① `Trsm` **补 `alpha`**：rev1 的头注与判据 DC-26 都要 α，
 *                        而签名漏了该参数 ⇒ rev1 的 `Trsm` **无法按契约实现**；
 *                        ② `Trsm` **形状订正**为 BLAS 口径「**A 为 m×m**、B/X 为
 *                        m×n」（rev1 写「A 为 n×n、B/X 为 m×n」⇒ m≠n 时形状不成立）；
 *                        ③ `Gemv` **补 `trans`**（D-10 裁定 45 ② 要求挂到 Gemv，
 *                        rev1 漏了 ⇒ Aᵀx 只能由调用方自行转置）；
 *                        ④ `CheckSymmetry` 写明**全零矩阵**（‖A‖max == 0）返回
 *                        `XF_OK`（**不得**算成 0/0 = NaN 而误判不对称）；
 *                        ⑤ `QrFactor` 的秩判据口径订正为 **`min_i |R_ii| ≤ rankTol`**
 *                        （**不**做 SVD、**不**用 Gram —— AᵀA 的条件数是 κ² ⇒
 *                        灾难性抵消 ⇒ σ_min 不可由 Gram 可靠求得）；
 *                        ⑥ 写明**维数上界 `INT32_MAX`**（越界 `XF_BAD_PARAM`）。
 *      2026-10-20  rev3  **契约缺口补写**（D-10 裁定 59 / 62；纯注释、**ABI 中性**、
 *                        **零外部调用方** —— 涉改的两个入口 `XfDense_Gemv` /
 *                        `XfDense_Trsm` 至今仍是桩 ⇒ 属落地前订正，与 rev1→rev2
 *                        同款）：
 *                        ① **补 `Trsm` 的 `n == 0` 零维语义**（rev2 只写了
 *                           `m == 0` ⇒ 契约缺口）：`n == 0` ⇒ 返回 `XF_OK`，
 *                           X 与 B **均逐位不变**；
 *                        ② **精确化 `Gemv` 的零维语义表述**：「内维」随 `trans`
 *                           换角色（`N` ⇒ `n`；`T` ⇒ `m`）⇒ 改成分 `trans` 两行，
 *                           **语义与 rev2 逐字一致**（只改表述，不改语义）。
 *      2026-10-20  rev4  **契约下界订正 + 分叉登记**（D-10 裁定 35 / 裁定 41；
 *                        纯注释 + 实现同步；**ABI 中性**）：
 *                        ① **`Trsm` 的 `ldb` / `ldx` 下界由 `>= m` 改为 `>= n`** ——
 *                           B / X 是 m×n 行主序，元素 (i,j) 在 `b[i*ldb + j]`，
 *                           i<m、j<n ⇒ `ldb < n` 时第 0 行的第 n−1 列会**落到
 *                           第 1 行** ⇒ 逻辑块与存储块**跨行重叠** ⇒ 数据被
 *                           **静默覆盖**（**不是越界**）⇒ 原下界**过松**，调用方
 *                           按契约分配缓冲即踩。⚠ 这是**收紧**（判据只许变严）。
 *                        ② **补写裁定 41 的跨族分叉登记**：稠密侧 `tol <= 0` 取
 *                           默认 **2⁻²⁶**，而**稀疏侧仍拒**（`Sparse.h` /
 *                           `Oper.h` / `Precond.h` 口径**不变**）⇒ 两族的默认
 *                           口径不同，**登记在案**（本轮不改既有头）。
 *      2026-10-20  rev5  **零维语义补写**（D-10 裁定 34 ①；纯注释、**ABI 中性**）：
 *                        5 个**已实现**入口的零维行为此前**契约缺口**（头未写、
 *                        实现有）⇒ 本次**先实测后写契约**（探针实测 12 组组合），
 *                        逐入口补写：
 *                        ① `LuSolve` / `LdltSolve` / `QrSolve`：`n == 0` ⇒ `XF_OK`
 *                           且 **`x` 逐位不变**（没有元素可写，**不是**"写 0"）；
 *                           `n` 与因子阶数不符 ⇒ `XF_LINALG_SHAPE`；
 *                        ② `QrSolve` **有限性预检先于零维短路**：`b` 含非有限值时
 *                           **即便 `n == 0` 也返回 `XF_OVERFLOW`**；
 *                        ③ `QrApply`：`m == 0` ⇒ `XF_OK` 且 **`y` 不写**；
 *                           **`n == 0`（内维为 0）⇒ `y ← +0.0`**（写零向量）——
 *                           本入口**无 β**、是纯线性映射 ⇒ `x = 0` 时必须给 `y = 0`；
 *                        ④ `QrApplyT`：`m == 0` ⇒ `XF_OK` 且 **`y` 不写**；
 *                           **内维为 0 在公共面不可达**（`QrFactor(0,n)` 欠定 ⇒
 *                           `XF_LINALG_SHAPE`、因子为 `NULL`）。
 *                        ⚠ **实测与裁定 34 ② 一致**（`QrApply` 内维 0 ⇒ `y ← 0`）。
 *      2026-10-20  rev6  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `548–569`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `BAD_PARAM` / `OOM` / `OVERFLOW` …）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156① 整表归一为**全名**（`XF_BAD_PARAM` /
 *                        `XF_OOM` / `XF_OVERFLOW` … …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_LINALG_DENSE_H
#define XF_LINALG_DENSE_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Math/Value.h"     // XfScalar（= double）

#ifdef __cplusplus
extern "C" {
#endif

/// 三角矩阵的存储半区（**不留空洞**；D-09 裁定 31）[STABLE]
typedef enum XfDenseUplo : int {
    XF_DENSE_UPLO_LOWER = 0,  ///< 下三角（含对角线）
    XF_DENSE_UPLO_UPPER = 1   ///< 上三角（含对角线）
} XfDenseUplo;

/// 运算对象的转置标志（**不留空洞**；D-09 裁定 31）[STABLE]
typedef enum XfDenseTrans : int {
    XF_DENSE_TRANS_N = 0,  ///< 不转置
    XF_DENSE_TRANS_T = 1   ///< 转置
} XfDenseTrans;

/// 稠密 LU 因子（**不透明**；布局私有，只经本族入口访问）[STABLE]
typedef struct XfDenseLu XfDenseLu;

/// 稠密 LDLᵀ 因子（**不透明**；布局私有，只经本族入口访问）[STABLE]
typedef struct XfDenseLdlt XfDenseLdlt;

/// 稠密 QR 因子（**不透明**；布局私有，只经本族入口访问）[STABLE]
typedef struct XfDenseQr XfDenseQr;

/**
 * @brief 向量自累加：y ← y + α·x（**原地别名允许**）。[STABLE]
 * @param[in]  n     向量长度（>= 0）。
 * @param[in]  alpha 标量因子（`alpha == 0` 是**合法输入**）。
 * @param[in]  x     源向量（长度须 >= n；**只读**）。
 * @param[out] y     目标向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；输入或结果含非有限值
 *         返回 XF_OVERFLOW。
 * @note **原地别名（`x == y`）允许**，且结果与"先拷贝再算"**逐位相同**——前提是
 *       实现逐元素处理（读 x[i] 后立刻写 y[i]），不做"先读完全部 x 再写 y"的
 *       分块累加（DC-10）。
 * @note **零维（n == 0）**：`y` **逐位不变**（没有元素可写）；不是"写 0"。
 * @note **确定性**：逐元素处理，与线程数无关；同一输入两次调用**逐位相同**。
 * @see XfDense_Scal(), XfDense_Dot()
 */
XfStatus XfDense_Axpy(int64_t n, XfScalar alpha, const XfScalar* x, XfScalar* y);

/**
 * @brief 向量缩放：x ← α·x。[STABLE]
 * @param[in]     n     向量长度（>= 0）。
 * @param[in]     alpha 标量因子（`alpha == 0` 是**合法输入**）。
 * @param[in,out] x     向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；输入或结果含非有限值
 *         返回 XF_OVERFLOW。
 * @note `alpha == 0` ⇒ `x` 的每个元素被写成 **`+0.0`**（IEEE 语义），
 *       **不是**保持原值（DC-06）。
 * @note **零维（n == 0）**：`x` **逐位不变**。
 * @see XfDense_Axpy()
 */
XfStatus XfDense_Scal(int64_t n, XfScalar alpha, XfScalar* x);

/**
 * @brief 向量点积：out ← Σ x[i]·y[i]（**按下标升序串行折叠**）。[STABLE]
 * @param[in]  n    向量长度（>= 0）。
 * @param[in]  x    左向量（长度须 >= n；**只读**）。
 * @param[in]  y    右向量（长度须 >= n；**只读**）。
 * @param[out] out  点积（标量）。
 * @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；输入或结果含非有限值
 *         返回 XF_OVERFLOW。
 * @note **归约顺序是契约的一部分**：按下标**升序串行**折叠，**不得**用并行归约树
 *       ——归约树的折叠顺序随线程调度变化 ⇒ 结果逐位不同 ⇒ G8 确定性门禁判红
 *       （与 `XfVec_Dot` 同款纪律，DC-62）。
 * @note **零维（n == 0）**：出参写 **0.0**（空和 = 0）。
 * @see XfDense_Nrm2()
 */
XfStatus XfDense_Dot(int64_t n, const XfScalar* x, const XfScalar* y, XfScalar* out);

/**
 * @brief 向量 2-范数：out ← ‖x‖₂。[STABLE]
 * @param[in]  n    向量长度（>= 0）。
 * @param[in]  x    向量（长度须 >= n；**只读**）。
 * @param[out] out  2-范数（标量，非负）。
 * @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；输入或结果含非有限值
 *         返回 XF_OVERFLOW。
 * @note **零维（n == 0）**：出参写 **0.0**（空向量范数 = 0）。
 * @warning 本入口用**朴素平方和**实现（与判据 oracle 同口径），**不做溢出缩放**
 *          ⇒ 分量极大时平方和可能溢出为 Inf，此时返回 XF_OVERFLOW 且**不出参**。
 *          需要抗溢出的调用方请自行预缩放。
 * @see XfDense_Dot()
 */
XfStatus XfDense_Nrm2(int64_t n, const XfScalar* x, XfScalar* out);

/**
 * @brief 矩阵-向量乘：y ← α·op(A)·x + β·y（A 为 m×n 行主序）。[STABLE]
 * @param[in]  trans A 的转置标志（`N` ⇒ 用 A；`T` ⇒ 用 Aᵀ）。
 * @param[in]  m     A 的行数（>= 0）。
 * @param[in]  n     A 的列数（>= 0）。
 * @param[in]  alpha op(A)·x 的系数。
 * @param[in]  a     A 的元素（行主序；元素 (i,j) 在 `a[i*lda + j]`；`N` ⇒ lda >= n；
 *                   `T` ⇒ lda >= m）。
 * @param[in]  lda   A 的行间距（元素数）。
 * @param[in]  x     向量（`N` ⇒ 长度须 >= n；`T` ⇒ 长度须 >= m；**只读**）。
 * @param[in]  beta  原有 y 的系数。
 * @param[out] y     目标向量（`N` ⇒ 长度须 >= m；`T` ⇒ 长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数 / 枚举越界 / lda 不足）返回 XF_BAD_PARAM；
 *         输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **零维语义**（rev3 **表述精确化**：「内维」随 `trans` 换角色，语义与
 *       rev2 **逐字一致**）：`trans == N` ⇒ 内维 = `n`、`trans == T` ⇒ 内维 = `m`。
 *       **内维为 0** ⇒ `y ← β·y`（**按 β 缩放**，不是"不写"）；
 *       **外维为 0**（`N` ⇒ `m == 0`；`T` ⇒ `n == 0`）⇒ 没有元素可写，`y` **不写**
 *       （DC-13 / DC-14）。
 * @note **转置时 y 与 x 的长度对调**：`trans == T` 时 `op(A)` 是 n×m ⇒ `x` 长 m、`y` 长 n。
 * @note **确定性**：内积按下标升序串行折叠（DC-62）。
 * @see XfDense_Symv(), XfDense_Gemm()
 */
XfStatus XfDense_Gemv(XfDenseTrans trans, int64_t m, int64_t n, XfScalar alpha,
                      const XfScalar* a, int64_t lda, const XfScalar* x, XfScalar beta,
                      XfScalar* y);

/**
 * @brief 对称矩阵-向量乘：y ← α·A·x + β·y（A 为 n×n 行主序、**整填且逐元素对称**）。[STABLE]
 * @param[in]  n     A 的阶数（>= 0）。
 * @param[in]  alpha A·x 的系数。
 * @param[in]  a     A 的元素（行主序；lda >= n；**读全矩阵**）。
 * @param[in]  lda   A 的行间距（元素数；>= n）。
 * @param[in]  x     向量（长度须 >= n；**只读**）。
 * @param[in]  beta  原有 y 的系数。
 * @param[out] y     目标向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数 / lda 不足）返回 XF_BAD_PARAM；输入或结果
 *         含非有限值返回 XF_OVERFLOW。
 * @note **本入口读全矩阵**（不只读一半）⇒ 上三角的垃圾值**会进入结果**。
 *       稠密对称矩阵必须**整填且逐元素对称**（与稀疏的"只存下三角"相反）。
 * @note **不做对称性自动检查**：喂非对称矩阵**不报** `XF_LINALG_SHAPE`；要校验请显式
 *       调 `XfDense_CheckSymmetry`。
 * @note **零维语义**：`n == 0` ⇒ `y ← β·y`。
 * @see XfDense_Gemv(), XfDense_CheckSymmetry()
 */
XfStatus XfDense_Symv(int64_t n, XfScalar alpha, const XfScalar* a, int64_t lda,
                      const XfScalar* x, XfScalar beta, XfScalar* y);

/**
 * @brief 三角求解：解 op(A)·x = b（**无 α**；对角元始终**存储且被读取**）。[STABLE]
 * @param[in]  uplo A 的存储半区（`XF_DENSE_UPLO_LOWER` / `XF_DENSE_UPLO_UPPER`）。
 * @param[in]  trans 运算对象（`N` ⇒ A；`T` ⇒ Aᵀ）。
 * @param[in]  n     A 的阶数（>= 0）。
 * @param[in]  a     A 的元素（行主序；lda >= n；**只读 uplo 指定的那一半**）。
 * @param[in]  lda   A 的行间距（元素数；>= n）。
 * @param[in]  b     右端向量（长度须 >= n；**只读**）。
 * @param[out] x     解向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数 / 枚举越界 / lda 不足）返回 XF_BAD_PARAM；
 *         A 奇异（对角元为 0）返回 `XF_LINALG_SINGULAR`；输入或结果含非有限值返回
 *         XF_OVERFLOW。
 * @note **没有 α 参数**：本入口只解 `A x = b`。要算 `α·A⁻¹·b`，调用方自己缩放 b
 *       （DC-16）。
 * @note **没有 `diag` 参数**：对角元**总是被存储和读取**（否则"对角元为 0 ⇒ 奇异"
 *       这条判据无法判定）。
 * @note **零维（n == 0）**：返回 XF_OK，解向量**逐位不变**（0 阶系统无解也无约束）。
 * @see XfDense_Trsm(), XfDense_LuSolve()
 */
XfStatus XfDense_Trsv(XfDenseUplo uplo, XfDenseTrans trans, int64_t n,
                      const XfScalar* a, int64_t lda, const XfScalar* b, XfScalar* x);

/**
 * @brief 矩阵-矩阵乘：C ← α·op(A)·op(B) + β·C。[STABLE]
 * @param[in]  transA A 的转置标志。
 * @param[in]  transB B 的转置标志。
 * @param[in]  m     C 的行数（>= 0）。
 * @param[in]  n     C 的列数（>= 0）。
 * @param[in]  k     内维长度（>= 0）。
 * @param[in]  alpha 乘积的系数。
 * @param[in]  a     A 的元素（行主序；`N` ⇒ A 为 m×k（lda >= k）；`T` ⇒ A 为 k×m
 *                   （lda >= m））。
 * @param[in]  lda   A 的行间距（元素数）。
 * @param[in]  b     B 的元素（行主序；`N` ⇒ B 为 k×n（ldb >= n）；`T` ⇒ B 为 n×k
 *                   （ldb >= k））。
 * @param[in]  ldb   B 的行间距（元素数）。
 * @param[in]  beta  原有 C 的系数。
 * @param[out] c     C 的元素（行主序；ldc >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数 / 枚举越界 / lda·ldb·ldc 不足）返回
 *         XF_BAD_PARAM；输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **零维语义**：`k == 0`（内维为 0）⇒ `C ← β·C`（**按 β 缩放**，不是"不写"）；
 *       `m == 0` 或 `n == 0` ⇒ C 没有元素可写（DC-23）。
 * @note **确定性**：内积按下标升序串行折叠（DC-62）。
 * @see XfDense_Gemv(), XfDense_Syrk()
 */
XfStatus XfDense_Gemm(XfDenseTrans transA, XfDenseTrans transB, int64_t m, int64_t n,
                      int64_t k, XfScalar alpha, const XfScalar* a, int64_t lda,
                      const XfScalar* b, int64_t ldb, XfScalar beta, XfScalar* c,
                      int64_t ldc);

/**
 * @brief 对称秩-k 更新：C ← α·op(A)·op(A)ᵀ + β·C（C 为 n×n 行主序、**写满**）。[STABLE]
 * @param[in]  trans A 的转置标志（`N` ⇒ C = α·A·Aᵀ，A 为 n×k；`T` ⇒ C = α·Aᵀ·A，
 *                   A 为 k×n）。
 * @param[in]  n     C 的阶数（>= 0）。
 * @param[in]  k     另一维长度（>= 0）。
 * @param[in]  alpha 乘积的系数。
 * @param[in]  a     A 的元素（行主序；`N` ⇒ lda >= n；`T` ⇒ lda >= k）。
 * @param[in]  lda   A 的行间距（元素数）。
 * @param[in]  beta  原有 C 的系数。
 * @param[out] c     C 的元素（行主序；ldc >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数 / 枚举越界 / lda·ldc 不足）返回
 *         XF_BAD_PARAM；输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **C 的两个三角逐元素相同（写满）**：本入口**不**只写一半——这是稠密对称矩阵
 *       "整填"纪律的一部分（与稀疏相反，DC-24）。
 * @note **零维语义**：`k == 0` ⇒ `C ← β·C`（按 β 缩放）。
 * @see XfDense_Gemm()
 */
XfStatus XfDense_Syrk(XfDenseTrans trans, int64_t n, int64_t k, XfScalar alpha,
                      const XfScalar* a, int64_t lda, XfScalar beta, XfScalar* c,
                      int64_t ldc);

/**
 * @brief 三角矩阵求解组：X ← α·op(A)⁻¹·B（**左侧求解**；A 为 m×m 三角，B 与 X 为 m×n）。[STABLE]
 * @param[in]  uplo A 的存储半区。
 * @param[in]  trans 运算对象（`N` ⇒ A；`T` ⇒ Aᵀ）。
 * @param[in]  m     A 的阶数（>= 0；亦为 B / X 的行数）。
 * @param[in]  n     B / X 的列数（>= 0）。
 * @param[in]  alpha 乘积的系数。
 * @param[in]  a     A 的元素（行主序；m×m；lda >= m；**只读 uplo 指定的那一半**）。
 * @param[in]  lda   A 的行间距（元素数；>= m）。
 * @param[in]  b     B 的元素（行主序；m×n；**ldb >= n**；**只读**）。
 * @param[in]  ldb   B 的行间距（元素数；**>= n** —— 行主序的**行间距下界是列数**
 *                    不是行数：`ldb < n` 时逻辑块与存储块**跨行重叠** ⇒ 静默错误）。
 * @param[out] x     X 的元素（行主序；m×n；**ldx >= n**；**就地写**）。
 * @param[in]  ldx   X 的行间距（元素数；**>= n** —— 同 `ldb`）。
 * @return XF_OK；参数非法（NULL / 负维数 / 枚举越界 / lda·ldb·ldx 不足）返回
 *         XF_BAD_PARAM；A 奇异（对角元为 0）返回 `XF_LINALG_SINGULAR`；输入或结果
 *         含非有限值返回 XF_OVERFLOW。
 * @note **左侧求解**：本入口解 `op(A)·X = α·B`（A 乘在 B 的左边）⇒ **A 是 m×m**。
 *       **右侧求解**（`X·op(A) = B`）**不在本入口**——调用方可自行转置后逐列用
 *       `XfDense_Trsv`；**不**引入 `side` 参数（避免枚举与形状的组合爆炸）。
 * @note **求值顺序**：先算 `α·B`，再解 `op(A)·X = α·B`（BLAS 同款）。
 * @note **零维**：`m == 0` ⇒ 返回 XF_OK，X **逐位不变**（没有行可写）；
 *       `n == 0` ⇒ 返回 XF_OK，X 与 B **均逐位不变**（没有列可写 —— `n == 0` 时
 *       右端是 0 列矩阵，解唯一为空矩阵）—— **rev3 补写**（D-10 裁定 59，
 *       原 rev2 只写了 `m == 0` ⇒ 契约缺口）。
 * @see XfDense_Trsv()
 */
XfStatus XfDense_Trsm(XfDenseUplo uplo, XfDenseTrans trans, int64_t m, int64_t n,
                      XfScalar alpha, const XfScalar* a, int64_t lda, const XfScalar* b,
                      int64_t ldb, XfScalar* x, int64_t ldx);

/**
 * @brief 稠密 LU 分解（**部分选主元 Doolittle**；因子不透明）。[STABLE]
 * @param[in]  arena 工作缓冲作用域（**不可为 NULL**：因子住在 arena 里；配额不足
 *                    返回 XF_OOM）。
 * @param[in]  n     矩阵阶数（>= 0）。
 * @param[in]  a     矩阵元素（行主序；n×n；lda >= n；**只读**）。
 * @param[in]  lda   行间距（元素数；>= n）。
 * @param[out] out   因子句柄（**不透明**；成功时非 NULL）。
 * @return XF_OK；参数非法（NULL / 负维数 / lda 不足）返回 XF_BAD_PARAM；矩阵**真奇异**
 *         （部分选主元后仍遇零主元 ⇒ 行列式真为 0）返回 `XF_LINALG_SINGULAR`；
 *         Arena 配额不足返回 XF_OOM；输入含非有限值返回 XF_OVERFLOW。
 * @note **输入缓冲 `a` 逐位不变**：本入口**不**就地分解（因子是 arena 里的副本）⇒
 *       失败时 `a` 逐位不变（DC-33）。
 * @note **`XF_LINALG_SINGULAR` 在稠密层意味"真奇异"**：部分选主元 Doolittle 下，
 *       报奇异 ⇒ 行列式真为 0。**与稀疏层的同名码含义不同**（稀疏无 pivot ⇒ 遇零主元
 *       未必真奇异），分叉已登记。
 * @note **零维（n == 0）**：返回 XF_OK，因子句柄表示**空因子**（阶数 0）。
 * @note **确定性**：选主元用**同规则的最大绝对值优先**（并列时取**行号最小**）⇒
 *       同一输入两次分解**逐位相同**（DC-38）。
 * @see XfDense_LuSolve(), XfDense_LdltFactor()
 */
XfStatus XfDense_LuFactor(XfArena* arena, int64_t n, const XfScalar* a, int64_t lda,
                          XfDenseLu** out);

/**
 * @brief 用 LU 因子求解：解 A x = b。[STABLE]
 * @param[in]  lu  LU 因子句柄（**只读**；由 `XfDense_LuFactor` 产出）。
 * @param[in]  n   阶数（须与因子阶数一致，否则返回 `XF_LINALG_SHAPE`）。
 * @param[in]  b   右端向量（长度须 >= n；**只读**）。
 * @param[out] x   解向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；`n` 与因子阶数不符返回
 *         `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **失败时 `x` 保持调用方原值**（不清零）——"求解失败绝不清零解向量"是 XF 硬
 *       纪律（半解比不解更坏）（DC-34）。
 * @note **零维语义（rev5 补写）**：`n == 0` ⇒ 返回 `XF_OK`，**`x` 逐位不变**
 *       （没有元素可写，**不是**"写 0"）；`n` 与因子阶数不符 ⇒ `XF_LINALG_SHAPE`。
 * @see XfDense_LuFactor()
 */
XfStatus XfDense_LuSolve(const XfDenseLu* lu, int64_t n, const XfScalar* b, XfScalar* x);

/**
 * @brief 稠密 LDLᵀ 分解（**无 pivot**；因子不透明；**只读下三角**）。[STABLE]
 * @param[in]  arena 工作缓冲作用域（**不可为 NULL**；配额不足返回 XF_OOM）。
 * @param[in]  n     矩阵阶数（>= 0）。
 * @param[in]  a     矩阵元素（行主序；n×n；lda >= n；**只读下三角**（含对角），
 *                    **上三角不读**）。
 * @param[in]  lda   行间距（元素数；>= n）。
 * @param[out] out   因子句柄（**不透明**；成功时非 NULL）。
 * @return XF_OK；参数非法（NULL / 负维数 / lda 不足）返回 XF_BAD_PARAM；矩阵**非正定**
 *         （某个主元 <= 0）返回 `XF_LINALG_SINGULAR`；Arena 配额不足返回 XF_OOM；
 *         输入含非有限值返回 XF_OVERFLOW。
 * @note **只读下三角**：LDLᵀ 数学上只需下三角 ⇒ 本入口**不读上三角**（喂非对称矩阵
 *       时结果由下三角决定）。
 * @note **不做对称性自动检查**：喂非对称矩阵**不报** `XF_LINALG_SHAPE`（对称性由
 *       入口选择承担；要校验请显式调 `XfDense_CheckSymmetry`）（DC-41）。
 * @note **输入缓冲 `a` 逐位不变**（失败时同样不变，DC-43）。
 * @note **零维（n == 0）**：返回 XF_OK，因子句柄表示空因子；**一维（n == 1）**：
 *       `d = a[0][0]`、行列式 = `a[0][0]`（DC-42）。
 * @see XfDense_LdltSolve(), XfDense_CheckSymmetry()
 */
XfStatus XfDense_LdltFactor(XfArena* arena, int64_t n, const XfScalar* a, int64_t lda,
                            XfDenseLdlt** out);

/**
 * @brief 用 LDLᵀ 因子求解：解 A x = b。[STABLE]
 * @param[in]  ldlt LDLᵀ 因子句柄（**只读**）。
 * @param[in]  n    阶数（须与因子阶数一致，否则返回 `XF_LINALG_SHAPE`）。
 * @param[in]  b    右端向量（长度须 >= n；**只读**）。
 * @param[out] x    解向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；`n` 与因子阶数不符返回
 *         `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **失败时 `x` 保持调用方原值**（不清零，DC-34 同款纪律）。
 * @note **零维语义（rev5 补写）**：`n == 0` ⇒ 返回 `XF_OK`，**`x` 逐位不变**
 *       （没有元素可写）；`n` 与因子阶数不符 ⇒ `XF_LINALG_SHAPE`。
 * @see XfDense_LdltFactor()
 */
XfStatus XfDense_LdltSolve(const XfDenseLdlt* ldlt, int64_t n, const XfScalar* b,
                           XfScalar* x);

/**
 * @brief 稠密 QR 分解（**Householder**；因子不透明；R 对角非负）。[STABLE]
 * @param[in]  arena 工作缓冲作用域（**不可为 NULL**；配额不足返回 XF_OOM）。
 * @param[in]  m     矩阵行数（>= 0）。
 * @param[in]  n     矩阵列数（>= 0；须 <= m，否则欠定 ⇒ `XF_LINALG_SHAPE`）。
 * @param[in]  a     矩阵元素（行主序；m×n；lda >= n；**只读**）。
 * @param[in]  lda   行间距（元素数；>= n）。
 * @param[out] out   因子句柄（**不透明**；成功时非 NULL）。
 * @return XF_OK；参数非法（NULL / 负维数 / lda 不足）返回 XF_BAD_PARAM；**欠定**
 *         （m < n）返回 `XF_LINALG_SHAPE`；**秩亏**返回 `XF_LINALG_SINGULAR`；Arena
 *         配额不足返回 XF_OOM；输入含非有限值返回 XF_OVERFLOW。
 * @note **秩亏 ⇒ `XF_LINALG_SINGULAR`**（不假装成功、**不**用出参表达秩）：判据是
 *       **`min_i |R_ii| ≤ rankTol`**，其中 `rankTol = min(m,n)·ε·‖A‖max`（ε = 2⁻⁵²）。
 *       ⚠ **不**用 SVD、**不**用 Gram 矩阵（`AᵀA` 的条件数是 κ² ⇒ 灾难性抵消 ⇒
 *       `σ_min` 不能由 Gram 可靠求得；实测该口径在秩亏/不亏两侧的判定与 `σ_min` 口径一致）。
 *       ⚠ 秩是**阈值秩**、精确秩是 ℚ 秩 ⇒ 两者只在**有谱间隔证明**时相等；
 *       调用方若需要"精确秩"，必须自己给出间隔证明（DC-45）。
 * @note **符号约定**：R 的对角线**非负**（规范化后分解唯一）；R 的**严格下三角显式
 *       写 `0.0`**（不是"很小"）——否则后续的三角求解会读到垃圾。
 * @note **零维**：m == 0 或 n == 0 ⇒ 返回 XF_OK（空因子）。
 * @note **确定性**：Householder 向量的符号取**同规则**（首个非零分量为正）⇒ 同一输入
 *       两次分解**逐位相同**（DC-50）。
 * @see XfDense_QrSolve(), XfDense_QrApply()
 */
XfStatus XfDense_QrFactor(XfArena* arena, int64_t m, int64_t n, const XfScalar* a,
                          int64_t lda, XfDenseQr** out);

/**
 * @brief 用 QR 因子求**最小二乘**解：min ‖x‖ s.t. 最小化 ‖op(A)·x − b‖₂。[STABLE]
 * @param[in]  qr QR 因子句柄（**只读**）。
 * @param[in]  n  未知数个数（须与因子列数一致，否则返回 `XF_LINALG_SHAPE`）。
 * @param[in]  b  右端向量（长度须 >= m；**只读**）。
 * @param[out] x  解向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；`n` 与因子列数不符返回
 *         `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **超定（m > n）**：返回最小二乘解（不检查残差是否够小——**是否可接受由调用方
 *       用残差自判**）。
 * @note **失败时 `x` 保持调用方原值**（不清零）。
 * @note **零维语义（rev5 补写）**：`n == 0` ⇒ 返回 `XF_OK`，**`x` 逐位不变**；
 *       `n` 与因子列数不符 ⇒ `XF_LINALG_SHAPE`。⚠ **有限性预检先于零维短路**：
 *       `b` 含非有限值时**即便 `n == 0` 也返回 `XF_OVERFLOW`**（不写出参）——
 *       有限性是**输入前提**，不是"没元素就不看"。
 * @see XfDense_QrFactor()
 */
XfStatus XfDense_QrSolve(const XfDenseQr* qr, int64_t n, const XfScalar* b, XfScalar* x);

/**
 * @brief 正交施加上行：y ← Q·x（Q 为 m×n 瘦形正交阵）。[STABLE]
 * @param[in]  qr QR 因子句柄（**只读**）。
 * @param[in]  m  行数（须与因子一致，否则返回 `XF_LINALG_SHAPE`）。
 * @param[in]  n  列数（须与因子一致，否则返回 `XF_LINALG_SHAPE`）。
 * @param[in]  x  输入向量（长度须 >= n；**只读**）。
 * @param[out] y  输出向量（长度须 >= m；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；`m`/`n` 与因子不符返回
 *         `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **公共面能观测到的最强正交性检查**是代理量 `‖Qᵀ(Q·x) − x‖∞`（Q 不可见 ⇒
 *       公共面拿不到 Q）——调用方可用本入口 + `XfDense_QrApplyT` 构造该代理。
 * @note **零维语义（rev5 补写，D-10 裁定 34 ②）**：`m == 0`（**外维**为 0）⇒
 *       返回 `XF_OK`，**`y` 不写**（没有元素可写）；**`n == 0`（内维为 0）⇒
 *       返回 `XF_OK` 且 `y ← +0.0`（**写零向量**）** —— 本入口**无 β**、是纯线性
 *       映射 `y = Q·x` ⇒ `x = 0` 时**必须**给 `y = 0`，否则**违反线性性**。
 *       ⚠ 这与 `XfDense_Gemv` 的差异**不是分叉**：`Gemv` **有 β** ⇒ 内维为 0 时
 *       `y ← β·y`（按 β 缩放）；差异来自**有无缩放项**。
 * @see XfDense_QrApplyT()
 */
XfStatus XfDense_QrApply(const XfDenseQr* qr, int64_t m, int64_t n, const XfScalar* x,
                         XfScalar* y);

/**
 * @brief 正交施加下行：y ← Qᵀ·x（Q 为 m×n 瘦形正交阵）。[STABLE]
 * @param[in]  qr QR 因子句柄（**只读**）。
 * @param[in]  m  行数（须与因子一致，否则返回 `XF_LINALG_SHAPE`）。
 * @param[in]  n  列数（须与因子一致，否则返回 `XF_LINALG_SHAPE`）。
 * @param[in]  x  输入向量（长度须 >= m；**只读**）。
 * @param[out] y  输出向量（长度须 >= n；**就地写**）。
 * @return XF_OK；参数非法（NULL / 负维数）返回 XF_BAD_PARAM；`m`/`n` 与因子不符返回
 *         `XF_LINALG_SHAPE`；输入或结果含非有限值返回 XF_OVERFLOW。
 * @note **零维语义（rev5 补写）**：`m == 0`（**外维**为 0）⇒ 返回 `XF_OK`，
 *       **`y` 不写**。⚠ **内维为 0（`m == 0 && n > 0`）在公共面不可达** ——
 *       `XfDense_QrFactor(0, n)` 是**欠定** ⇒ 返回 `XF_LINALG_SHAPE` 且因子为
 *       `NULL` ⇒ 调用方拿不到可施加的因子 ⇒ 该情形**不会出现**。
 * @see XfDense_QrApply()
 */
XfStatus XfDense_QrApplyT(const XfDenseQr* qr, int64_t m, int64_t n, const XfScalar* x,
                          XfScalar* y);

/**
 * @brief 稠密矩阵对称性校验（**显式入口**；全局相对判据）。[STABLE]
 * @param[in] n   矩阵阶数（>= 0）。
 * @param[in] a   矩阵元素（行主序；n×n；lda >= n；**只读**）。
 * @param[in] lda 行间距（元素数；>= n）。
 * @param[in] tol 判定容差（**相对不对称度上限**；`tol > 0` 有效；`tol <= 0` 取默认
 *                `XF_MATH_NOISE_FLOOR` = 2⁻²⁶ = 1.4901161193847656e-08）。
 * @return XF_OK（对称）；**非对称返回 `XF_LINALG_SHAPE`**；参数非法（NULL / 负维数 /
 *         lda 不足）返回 XF_BAD_PARAM；输入含非有限值返回 XF_OVERFLOW。
 * @note **本入口不出参**：对称与否由**返回码**表达（`XF_OK` = 对称，
 *       `XF_LINALG_SHAPE` = 不对称）——与 `XfMat_CheckSymmetry` 同款"把查询与校验拆成
 *       两个入口"的做法（要数值细节请自己算）。
 * @note **判据是全局相对量**：`‖A − Aᵀ‖max / ‖A‖max <= tol`。
 *       ⚠ **不得用逐元素相对判据**：那样会在标度差异大的矩阵上**假报不对称**
 *       （例如 `A = [[1, 2⁻⁶⁰],[0, 1]]`：全局相对 = 8.67e-19 ⇒ 判对称；
 *       逐元素相对 = 1.0 ⇒ 假报）。全局相对量不随元素量级漂移。
 * @note **边界取 `<=`**：全局相对恰等于 `tol` ⇒ **判对称**（通过）。
 * @note **全零矩阵**（`‖A‖max == 0`）平凡对称 ⇒ 返回 `XF_OK`（实现里**特判**，
 *       **不得**算成 `0/0 = NaN` 而误判为不对称）。
 * @note **与稀疏层同名判据的码义分叉已登记**：稀疏 `XfMat_CheckSymmetry` 不符返回
 *       `XF_LINALG_ILL_COND`（FATAL），本入口返回 `XF_LINALG_SHAPE`（SERIOUS）——
 *       "矩阵不对称"是**调用方输入错**（改输入即可）⇒ 惩罚不该是 FATAL。
 * @see XfDense_Symv(), XfDense_LdltFactor()
 */
XfStatus XfDense_CheckSymmetry(int64_t n, const XfScalar* a, int64_t lda, XfScalar tol);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 39~5x）
 *
 *   入口                    失败状态码                                                          出参
 *   --------------------- -------------------------------------------------------------- ----------------
 *   XfDense_Axpy          XF_BAD_PARAM / XF_OVERFLOW                                     保持原值
 *   XfDense_Scal          XF_BAD_PARAM / XF_OVERFLOW                                     保持原值
 *   XfDense_Dot           XF_BAD_PARAM / XF_OVERFLOW                                     保持原值
 *   XfDense_Nrm2          XF_BAD_PARAM / XF_OVERFLOW                                     保持原值
 *   XfDense_Gemv          XF_BAD_PARAM / XF_OVERFLOW                                     保持原值
 *   XfDense_Symv          XF_BAD_PARAM / XF_OVERFLOW                                     保持原值
 *   XfDense_Trsv          XF_BAD_PARAM / XF_LINALG_SINGULAR / XF_OVERFLOW                保持原值
 *   XfDense_Gemm          XF_BAD_PARAM / XF_OVERFLOW                                     保持原值
 *   XfDense_Syrk          XF_BAD_PARAM / XF_OVERFLOW                                     保持原值
 *   XfDense_Trsm          XF_BAD_PARAM / XF_LINALG_SINGULAR / XF_OVERFLOW                保持原值
 *   XfDense_LuFactor      XF_BAD_PARAM / XF_LINALG_SINGULAR / XF_OOM / XF_OVERFLOW       不产生因子
 *   XfDense_LuSolve       XF_BAD_PARAM / XF_LINALG_SHAPE / XF_OVERFLOW                   x 保持原值
 *   XfDense_LdltFactor    XF_BAD_PARAM / XF_LINALG_SINGULAR / XF_OOM / XF_OVERFLOW       不产生因子
 *   XfDense_LdltSolve     XF_BAD_PARAM / XF_LINALG_SHAPE / XF_OVERFLOW                   x 保持原值
 *   XfDense_QrFactor      XF_BAD_PARAM / XF_LINALG_SHAPE / XF_LINALG_SINGULAR / XF_OOM / 不产生因子
 *                         XF_OVERFLOW
 *   XfDense_QrSolve       XF_BAD_PARAM / XF_LINALG_SHAPE / XF_OVERFLOW                   x 保持原值
 *   XfDense_QrApply       XF_BAD_PARAM / XF_LINALG_SHAPE / XF_OVERFLOW                   保持原值
 *   XfDense_QrApplyT      XF_BAD_PARAM / XF_LINALG_SHAPE / XF_OVERFLOW                   保持原值
 *   XfDense_CheckSymmetry XF_BAD_PARAM / XF_LINALG_SHAPE / XF_OVERFLOW                   本入口不出参
 *
 *  共同纪律：除 `XF_OVERFLOW` 外，**一切失败不写出参**（"求解失败绝不清零解向量"
 *  是 XF 硬纪律）；本族**无报告出参**，故不存在"报告回填 status"的例外。
 *
 *  状态码严重级（`Core/Status.h` + `src/Core/Service/Status.cpp` 逐码登记）：
 *  · `XF_NOT_IMPLEMENTED` = **MILD**（仅出现在**入口尚未落地**的过渡期）
 *  · `XF_LINALG_SHAPE` / `XF_LINALG_SINGULAR` = **SERIOUS**（操作失败、内核状态完好）
 *  · `XF_OOM` / `XF_LINALG_ILL_COND` = **FATAL**
 *  ⇒ **本族不使用 `XF_LINALG_ILL_COND`**：矩阵不对称是**调用方输入错**（改输入即可）
 *    ⇒ 用 `XF_LINALG_SHAPE`，否则调用方会丢弃整个 Analysis，而那不是本族错误该有的
 *    代价（D-09 裁定 27）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_DENSE_H */
