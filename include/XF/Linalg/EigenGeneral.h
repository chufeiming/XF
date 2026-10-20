/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   EigenGeneral.h
 *  模块:   linalg（L2） / eigen-general（对称广义特征值求解）
 *  职责:   对称广义特征对求解（A x = λ B x）：B 的正定闸门、Cholesky 归约、
 *          广义特征值/特征向量与广义残差报告
 *          （`docs/DEFECTS/D-10-dense-rulings.md` 裁定 82 / 裁定 117）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是广义特征问题的入口**（A x = λ B x，B = 质量矩阵）：`Eigen.h` 的
 *      `XfEigen_Solve` 对非空 `mass` **显式拒绝**——那是防「静默退化」的护栏
 *      （实测退化 ⇒ 相对误差 100.0%）⇒ **该拒绝行为一字不改**，广义走本头的新入口；
 *      新旧两头的**失败矩阵块承诺各自独立**、互不覆盖。
 *
 *      **B 只支持 SPD（对称正定）**：半正定与不定**明确不支持**。SPD 前提由本
 *      路径**显式判定**（正主元检查），**不依赖 LDLT 的失败行为**——实测 LDLT
 *      对**不定**矩阵静默通过（返 `XF_OK`）⇒ 失败语义不能由它承担。
 *
 *      **失败语义单一：B 非 SPD 或病态 ⇒ `XF_LINALG_ILL_COND`**（语义「病态：条件数超
 *      阈值，解已不可信（FATAL）」）。⚠ 本头**不**使用 `XF_LINALG_SINGULAR`（那是线性
 *      求解主元语义的码，用在此处会误导处置）⇒ B 分解途中的零/近零主元**一律翻译**为
 *      `XF_LINALG_ILL_COND`；⚠ 该码是 **FATAL** ⇒ **丢弃重建，不得同一对象重试**。
 *
 *      **病态闸门：`cond₁(B)` 的**估计值** > 1e6 ⇒ 拒绝**。⚠ 该估计是**下界** ⇒ **可能漏拒**
 *      真正病态的 `B` ⇒ **精度保证归「逐对广义相对残差 ≤ `opts.tol`」**（`residRel`），闸门
 *      只是**廉价的前置拒绝**。来源：对称定束的 Cholesky 归约后向稳定 ⇒ `β ≲ c·eps·cond(B)`；
 *      接 `Eigen.h` 的默认 `tol = 1e-10` ⇒ 理论界 `cond(B) ≲ tol/eps = 4.5036e5` ⇒ 落
 *      **1e6**（×~2.2 裕度，吸收常数 `c` 与束缩放因子 `S` 的未知）。⚠ XF 自身的隐含硬拒线
 *      是 **1e14**（`src/Linalg/Solve/Solve.cpp:960`）⇒ 本阈值比它**严 8 个数量级** ⇒ **两
 *      个数不可混用**（一个是理论界，一个是实现上限）。
 *
 *      **归约必须用 `Lc = L·D^{1/2}`**（`B = Lc·Lcᵀ`）后 `C = Op⁻¹·A·Op⁻ᵀ`（=
 *      `Pᵀ·Lc⁻¹·(P·A·Pᵀ)·Lc⁻ᵀ·P`，层内接缝**置换透明**）⇒ `C` 与 `Lc⁻¹ALc⁻ᵀ` **相似
 *      ⇒ 同谱**：⚠ LDLᵀ 的 `L` **不能**直接当 Cholesky 用（漏掉 `D` ⇒ 束 (A, B²) ⇒
 *      **谱不同**）。**公共面不暴露分解器/因子/接缝**（层内私有 ⇒ 零 ABI 影响）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、core/entity、math/value、linalg/sparse
 *  导出:   XfEigenGeneral、XfEigenGeneralOpts、XfEigenGeneralMode、XfEigenGeneralReport、
 *          XfEigenGeneral_Create、XfEigenGeneral_Solve、XfEigenGeneral_AskModes、
 *          XfEigenGeneral_AskVectors、XfEigenGeneral_AskReport
 *  不变量: 同一 (A, B, opts) 的广义特征对**逐位相同**且与线程数无关；每个返回特征对的
 *          广义相对残差 ≤ `opts.tol`；`normalize == 1` 时每个特征向量满足 xᵀBx = 1
 *  线程:   XfEigenGeneral 句柄 ctx-confined（内部持归约矩阵与特征向量）；
 *          Ask* 为只读视图，可在求解完成后并发读取
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  **初版**（EIGEN-GENERAL 起草头；依据 D-10 裁定 82 /
 *                        裁定 117）：① **新入口**：广义问题只走本头，
 *                        `Eigen.h` 的**显式拒绝一字不改**，新旧两头的**失败
 *                        矩阵块承诺各自独立**（`Eigen.h` 的 `XfEigen_Solve` 仍
 *                        对非空 `mass` **显式拒绝**）；② **B 只支持 SPD**（半正定与
 *                        不定明确不支持），SPD 前提由本路径**显式判定**（正
 *                        主元检查），**不依赖 LDLT 的失败行为**（实测 LDLT 对
 *                        不定矩阵静默通过）；③ **失败语义单一**：B 非 SPD 或
 *                        病态 ⇒ `XF_LINALG_ILL_COND`（**FATAL** ⇒ 丢弃重建、
 *                        不得同一对象重试），本头**不**使用
 *                        `XF_LINALG_SINGULAR`；④ **病态闸门：`cond₁(B)` 的**估计值**
 *                        > 1e6 ⇒ 拒绝**（**下界** ⇒ 可能漏拒 ⇒ 精度保证归
 *                        `residRel`；来源 = 理论界 `tol/eps = 4.5036e5` ×~2.2
 *                        裕度；与 XF 自身的 1e14 硬拒线不可混用）；
 *                        ⑤ **归约必须用 `Lc = L·D^{1/2}`**（LDLᵀ 的 `L` 不能
 *                        直接当 Cholesky 用 ⇒ 否则对应束 (A, B²)、谱不同）；
 *                        ⑥ **公共面不暴露分解器/因子/接缝**（层内私有 ⇒ 零
 *                        ABI 影响）；⑦ 新头**自带失败矩阵块**。
 *      2026-10-21  rev2  **冻结后缺陷订正**（D-10 裁定 128；**纯散文** ⇒ 接口/
 *                        字段/枚举/宏**一字未动** ⇒ ABI 条目逐字不动）：①
 *                        **消一处自相矛盾**：共同纪律的「码列口径」原写标准问题段
 *                        「由与 `Eigen.h` 相同的对称 Krylov 路径承担」，与同头
 *                        `Create` 的「本头**不**依赖 `Eigen.h`」**互相打架** ⇒
 *                        订正为「由**本头自带的稠密对称特征分解**（循环 Jacobi，
 *                        **不调用 `Eigen.h`**）承担」（与实现事实一致）；②
 *                        **A 的对称性声明**：原 `@param` 只写「对称」未写**须以
 *                        `XF_MAT_SYMMETRIC` 声明** ⇒ 补明，并写明「A 未按对称存储
 *                        声明 ⇒ `XF_LINALG_SHAPE`」（**调用方前提不满足** ⇒ 改
 *                        声明即可继续 ⇒ **不是** FATAL 的 `XF_LINALG_ILL_COND`）；
 *                        ③ `normalize` 的字段注补「0 = 欧氏 2-范数；**其它值非法
 *                        ⇒ `XF_BAD_PARAM`**」（原注只写 1 ⇒ 0 的含义与非法值处置
 *                        都不明）。
 *============================================================================*/
#ifndef XF_LINALG_EIGENGENERAL_H
#define XF_LINALG_EIGENGENERAL_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"   // XfMat 句柄类型（L0 登记）
#include "XF/Math/Value.h"    // XfScalar（L1 标量别名）
#include "XF/Linalg/Sparse.h" // XfMat / XF_MAT_SYMMETRIC（同层上游）

#ifdef __cplusplus
extern "C" {
#endif

/// 广义特征求解器句柄（**不透明**：布局私有，只经 `XfEigenGeneral_*` 接口访问）[STABLE]
typedef struct XfEigenGeneral XfEigenGeneral;

/// 广义特征求解选项（版本化结构体，向前兼容的唯一形式）[STABLE]
typedef struct XfEigenGeneralOpts {
    int32_t  structSize;  ///< **首字段，必须 == sizeof(XfEigenGeneralOpts)**（属 ABI）
    int32_t  howMany;     ///< 需要广义特征对个数（对称 = 最小阶数）
    int32_t  normalize;   ///< 0 = 欧氏 2-范数归一化；1 = 质量归一化（对 B 正交，模态分析默认）；**其它值非法 ⇒ `XF_BAD_PARAM`**
    int32_t  _pad0;       ///< 显式填充至 8 字节对齐
    XfScalar tol;         ///< 广义相对残差容差（默认 1e-10；口径见 `XfEigenGeneralMode.residRel`）
} XfEigenGeneralOpts;

/// 单个广义特征对（**按谱序升序**；本头只做对称 ⇒ 特征值恒实数）[STABLE]
typedef struct XfEigenGeneralMode {
    int32_t  index;      ///< 谱序下标（0 起）
    int32_t  _pad0;      ///< 显式填充至 8 字节对齐
    XfScalar re;         ///< 广义特征值（实数）
    XfScalar residRel;   ///< 广义相对残差 ‖Ax − λBx‖₂/(|λ|·‖Bx‖₂)（判据 ≤ `opts.tol`）
    XfScalar massNorm;   ///< 质量模态范数 xᵀBx（`normalize == 1` 时恒 1）
} XfEigenGeneralMode;

/// 广义特征求解报告（**面向调参**：三项指标缺一不可）[STABLE]
typedef struct XfEigenGeneralReport {
    int32_t  structSize;  ///< **首字段，必须 == sizeof(XfEigenGeneralReport)**（属 ABI）
    int32_t  requested;   ///< 请求的广义特征对数
    int32_t  converged;   ///< 收敛的广义特征对数（可能 < requested）
    int32_t  _pad0;       ///< 显式填充至 8 字节对齐
    XfScalar condB;       ///< B 的 1-范数条件数的**下界估计**（闸门判据量；**估计值** > 1e6 ⇒ 拒）
    XfScalar residRel;    ///< 最差广义相对残差（全部特征对的最大值）
} XfEigenGeneralReport;

/**
 * @brief 创建广义特征求解器（**随 Arena 整体释放**）。[STABLE]
 * @param[in]  arena 作用域 Arena（步级 Arena ⇒ 步末自动失效）。
 * @param[in]  opts  求解选项（`structSize` 须 == sizeof(XfEigenGeneralOpts)）。
 * @param[out] eigen 出参求解器句柄。
 * @return XF_OK；参数非法（`opts`/`eigen` 为 NULL、`structSize` 不符、
 *         `howMany` ≤ 0）返回 XF_BAD_PARAM 且不写 eigen；Arena 不足返回
 *         XF_OOM。
 * @note 本入口**只建求解器、不取数也不分解任何矩阵**：`A` 与 `B` 在
 *       `XfEigenGeneral_Solve` 时才被取数与分解 ⇒ 建求解器**不可能**返回
 *       `XF_LINALG_ILL_COND`（B 的正定闸门在求解期才生效）。
 * @note 本头**不**依赖 `Eigen.h`（两头的承诺各自独立 ⇒ 零头间耦合、零 ABI
 *       影响）。
 * @see XfEigenGeneral_Solve()
 */
XfStatus XfEigenGeneral_Create(XfArena* arena, const XfEigenGeneralOpts* opts,
                               XfEigenGeneral** eigen);

/**
 * @brief 求解广义特征对 A x = λ B x（**B 不可空**：本头只承担广义问题）。[STABLE]
 * @param[in] a     问题矩阵 A（对称；**须以 `XF_MAT_SYMMETRIC` 声明**；数值须已装配）。
 * @param[in] b     质量/内积矩阵 B（**不可空**；须以 `XF_MAT_SYMMETRIC` 声明）。
 * @param[in] eigen 广义特征求解器句柄。
 * @return XF_OK；参数非法（`a`/`b`/`eigen` 为 NULL）返回 XF_BAD_PARAM；
 *         **A 与 B 的阶数/形状不匹配返回 `XF_LINALG_SHAPE`**；**A 未按对称存储声明
 *         也返回 `XF_LINALG_SHAPE`**（调用方**前提不满足** ⇒ 改成对称声明即可继续
 *         ⇒ **不是** FATAL 的 `XF_LINALG_ILL_COND`）；矩阵句柄
 *         悬空/失效返回 `XF_STALE_HANDLE`；**B 非 SPD 或病态
 *         （`cond₁(B)` 的**估计值** > 1e6）返回 `XF_LINALG_ILL_COND`**；归约后的标准问题
 *         未达容差返回 `XF_LINALG_NO_CONVERGE`；其子空间重正交后仍近似相关
 *         返回 `XF_LINALG_EIGEN_BASIS`；内存不足返回 XF_OOM。
 * @retval XF_LINALG_ILL_COND **FATAL**：B 的正定前提无从确立（B 未按对称
 *         存储声明 / 主元非全正 / `cond₁(B)` 的**估计值** > 1e6）⇒ **解已不可信** ⇒ 调用方
 *         须**丢弃该 Analysis 重建**，**不得**同一对象重试（重试只会重复同一条
 *         错误路径：B 病态或非 SPD 不是调用方能就地修好的参数问题）。
 * @note **B 只支持 SPD**：半正定（需伪逆/正则化 ⇒ 引入不可判定的正则化强度）
 *       与不定**明确不支持**。**SPD 前提由本路径显式判定**（正主元检查：主元
 *       全正方为 SPD），**不依赖 LDLT 的失败行为**——实测 LDLT 对**不定**矩阵
 *       静默通过（返 `XF_OK`、不报不定）⇒ 失败语义不能由它承担。
 * @note ⚠ **B 的对称性由调用方声明，本层不推断、不抽查**（沿用 `Sparse.h` 的
 *       同层纪律：显式校验归 `Oper.h` 的 `XfMat_CheckSymmetry`）：**声明成对称
 *       但实际不对称**的 B 会**静默给出物理上全错**的结果 ⇒ 调用方须自行保证
 *       声明与实际一致（是否在本头强制一次显式校验 ⇒ 登记待裁）。
 * @note **归约必须用 `Lc = L·D^{1/2}`**（`B = Lc·Lcᵀ`）后 `C = Op⁻¹·A·Op⁻ᵀ`
 *       （= `Pᵀ·Lc⁻¹·(P·A·Pᵀ)·Lc⁻ᵀ·P`，层内接缝**置换透明**）⇒ `C` 与
 *       `Lc⁻¹ALc⁻ᵀ` **相似 ⇒ 同谱**：⚠ LDLᵀ 的 `L` **不能**直接当 Cholesky 用
 *       （漏掉 `D` ⇒ 归约对应束 **(A, B²)** ⇒ **谱不同**）——「能跑但谱错」的
 *       实现就是这样来的。
 * @note ⚠ **病态闸门：`cond₁(B)` 的**估计值** > 1e6 ⇒ 拒绝**（`XF_LINALG_ILL_COND`）。
 *       来源：对称定束的 Cholesky 归约**后向稳定** ⇒ 束后向误差 `β ≲ c·eps·cond(B)`；
 *       接 `Eigen.h` 的默认 `tol = 1e-10` ⇒ 理论界 `cond(B) ≲ tol/eps =
 *       4.5036e5` ⇒ 落 **1e6**（×~2.2 裕度，吸收后向误差常数 `c` 与束缩放
 *       因子 `S` 的未知）。⚠ XF 自身的隐含硬拒线是 **1e14**
 *       （`src/Linalg/Solve/Solve.cpp:960`）⇒ 本阈值比它**严 8 个数量级** ⇒
 *       **两个数不可混用**（一个是理论界，一个是实现上限）。
 * @note ⚠⚠ **该估计值是 `cond₁(B)` 的下界 ⇒ 可能漏拒**：闸门是「**不误拒地拒绝**」
 *       而非「**不漏拒地接受**」⇒ 真正病态的 `B`（真值 `cond₁` 远超 1e6）**可能
 *       越过闸门** ⇒ ⇒ **精度保证不归这个闸门**，归**逐对广义相对残差 ≤
 *       `opts.tol`**（`residRel`）⇒ 闸门只是**廉价的前置拒绝**（省掉一次注定不
 *       达标的全流程）⇒ 本头**只承诺**「**估计值** > 1e6 ⇒ 拒绝」，**不承诺**
 *       「`cond₁(B)` 已验证 ≤ 1e6」。
 * @note ⚠ **闸门固定为 `1e6`，不随 `opts.tol` 缩放**：`tol` 放宽不会放宽闸门
 *       （判据只许变严）；`tol` 收紧时理论界 `tol/eps` 同比收紧，调用方自行
 *       承担该差额的风险。
 * @note **归一口径用 `normalize`**（与 `Eigen.h` 现有措辞一致 ⇒ **不新增**
 *       `XfMassNorm`）：`normalize == 1` ⇒ 特征向量按 **B-内积**正交归一
 *       （xᵀBx = 1 ⇒ `massNorm` 恒 1）；`normalize == 0` ⇒ 按**欧氏 2-范数**
 *       归一（‖x‖₂ = 1）⇒ `massNorm` 回显实测的 xᵀBx（一般 ≠ 1）。
 * @note ⚠ **本头自有 `normalize` 的承诺**：`Eigen.h` 的 `normalize` 当前**未被
 *       实现读取**（该头已自述为死选项，其实现一律按欧氏 2-范数归一）⇒ 两头
 *       的 `normalize` 是**各自独立的承诺**，不可互相援引：本头承诺归一方式
 *       **由** `normalize` **真的切换**（`massNorm` 的**口径**则继承 `Eigen.h`
 *       现有定义 = xᵀBx）。
 * @note **非对称广义不纳入本轮**（登记待裁）⇒ 特征值恒实数、特征向量恒实。
 * @note **不收敛时仍返回已收敛的那部分特征对**（`converged < requested`）⇒
 *       调用方**必须**读 `XfEigenGeneral_AskReport` 的 `converged`，不能只看
 *       返回码。
 * @see XfEigenGeneral_AskModes(), XfEigenGeneral_AskVectors()
 */
XfStatus XfEigenGeneral_Solve(XfMat a, XfMat b, const XfEigenGeneral* eigen);

/**
 * @brief 取广义特征值列表（**零拷贝只读视图**，按谱序升序）。[STABLE]
 * @param[in]  eigen 广义特征求解器句柄（已 `XfEigenGeneral_Solve`）。
 * @param[out] modes 出参广义特征对数组（**内核只读**；禁止改写；未求解时为 NULL）。
 * @param[out] count 出参个数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 modes；尚未求解时返回
 *         XF_BAD_PARAM 且不写 modes（**不是**空数组——两者语义不同）。
 * @note 视图随求解器释放而失效；调用方若要跨步持有须自行拷贝。
 * @see XfEigenGeneral_Solve(), XfEigenGeneral_AskReport()
 */
XfStatus XfEigenGeneral_AskModes(const XfEigenGeneral* eigen,
                                  const XfEigenGeneralMode** modes, int32_t* count);

/**
 * @brief 取广义特征向量矩阵（**零拷贝只读视图**，列主序）。[STABLE]
 * @param[in]  eigen   广义特征求解器句柄（已 `XfEigenGeneral_Solve`）。
 * @param[out] realVec 出参特征向量矩阵（长度 `rows * count`，**列主序**，即
 *                     `vec[row + rows*k]` = 第 k 个广义特征向量；可空）。
 * @param[out] rows    出参行数（= 矩阵阶数；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不出参；尚未求解返回
 *         XF_BAD_PARAM 且不出参。
 * @note **列主序不是随意选的**：与 `Eigen.h` 同款——列距取 `rows` 才是列主序的
 *       唯一自洽布局（取 `count` 会让相邻两列互相覆盖）。
 * @note 本头只做对称 ⇒ 特征向量恒实 ⇒ **不提供虚部视图**（非对称广义登记
 *       待裁；届时本入口须追加虚部参数 ⇒ 走 minor 提升 + 接口评审）。
 * @see XfEigenGeneral_AskModes()
 */
XfStatus XfEigenGeneral_AskVectors(const XfEigenGeneral* eigen,
                                   const XfScalar** realVec, int64_t* rows);

/**
 * @brief 取求解报告（收敛数、广义残差、B 的条件数估计）。[STABLE]
 * @param[in]  eigen  广义特征求解器句柄。
 * @param[out] report 出参报告（`structSize` 须 == sizeof(XfEigenGeneralReport)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 report；尚未求解返回
 *         XF_BAD_PARAM 且不写 report。
 * @note **三项指标各有各的用处，缺一不可**：`converged` 判"够不够"；
 *       `residRel` 判"准不准"；`condB` 判"B 离闸门有多近"（闸门 = 1e6 ⇒
 *       `condB` 逼近 1e6 时该改质量矩阵的缩放，而不是等它越界）。
 * @note ⚠ **`condB` 是 1-范数条件数的**估计值**（标准做法：用 Cholesky 因子做
 *       Hager/Higham 1.5 估计）⇒ ① 它**不是**精确值（估计本身有误差，闸门边界
 *       上该按"量级"读）；② 它是**下界** ⇒ **可能漏拒**真正病态的 `B`（精度保证
 *       归 `residRel`，闸门只是**廉价的前置拒绝**）；③ **XF 全树无任何条件数估计器**
 *       ⇒ 该估计器是**新增能力**，其代价与误差区间属实现批次的成本项。
 * @note 报告在**每次 `XfEigenGeneral_Solve` 后覆盖**，不累加；需要多次运行的
 *       对比须由调用方自行保存。
 * @see XfEigenGeneral_Solve()
 */
XfStatus XfEigenGeneral_AskReport(const XfEigenGeneral* eigen,
                                  XfEigenGeneralReport* report);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`：除 XF_OVERFLOW 外，一切失败**不写出参**）
 *
 *   入口                        失败状态码                                                  出参
 *   ------------------------- ------------------------------------------------------ --------
 *   XfEigenGeneral_Create     XF_BAD_PARAM / XF_OOM                                  保持原值
 *   XfEigenGeneral_Solve      XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /     保持原值
 *                             XF_LINALG_ILL_COND / XF_LINALG_NO_CONVERGE /           保持原值
 *                             XF_LINALG_EIGEN_BASIS / XF_OOM                         保持原值
 *   XfEigenGeneral_AskModes   XF_BAD_PARAM                                           保持原值
 *   XfEigenGeneral_AskVectors XF_BAD_PARAM                                           保持原值
 *   XfEigenGeneral_AskReport  XF_BAD_PARAM                                           保持原值
 *   ------------------------- ------------------------------------------------------ --------
 *
 *   共同纪律：
 *   · **本表无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：
 *     失败时不写出参、不写"半结果"（报告同样保持原值）。
 *   · ⚠ **本表不含 `XF_LINALG_SINGULAR`**：那是线性求解主元语义的码（零/近零
 *     主元），用在本路径会误导调用方的处置（它暗示"换个主元再试"，而本路径
 *     的触发条件是"B 的正定前提不成立"）⇒ B 分解途中的零/近零主元在本路径
 *     **一律翻译**为 `XF_LINALG_ILL_COND`。
 *   · ⚠ **`XF_LINALG_ILL_COND` 是 FATAL** ⇒ 处置语义 = **丢弃重建，不得同一
 *     对象重试**。
 *   · **码列口径** = 各入口 `@return` 承诺的失败码：`XF_LINALG_NO_CONVERGE` 与
 *     `XF_LINALG_EIGEN_BASIS` 属**归约后的标准问题**段（该段由**本头自带的稠密
 *     对称特征分解**承担 —— 循环 Jacobi，**不调用 `Eigen.h`** ⇒ 与本头「不依赖
 *     `Eigen.h`」的承诺一致；⚠ 裁定 128 订正：原文写「与 `Eigen.h` 相同的对称
 *     Krylov 路径」与同头 `Create` 的「本头不依赖 `Eigen.h`」**自相矛盾**），
 *     其余五码是本头**自有**的承诺。
 *   · ⚠ **本头与 `Eigen.h` 的失败矩阵块承诺各自独立、互不覆盖**：`Eigen.h` 的
 *     `XfEigen_Solve` 对非空 `mass` 仍**显式拒绝**、**一字不改**（那是防
 *     「静默退化」的护栏：实测退化 ⇒ 相对误差 100.0%）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_EIGENGENERAL_H */
