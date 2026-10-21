/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Oper.h
 *  模块:   linalg（L2） / oper（矩阵与向量运算 · SpMV）
 *  职责:   稀疏矩阵-向量乘、多右端块乘、向量级运算、对称性抽样校验、
 *          行→域归属的设置与查询
 *          （`txt/XF/04_线性代数与稀疏求解设计.md §7`、`§9.3`、`§11.2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **SpMV 是本层被依赖最多的入口，也是只补一个 SpMV 最危险的地方**：AMG
 *      平滑与粗层耦合、ILU 应用、能量平衡、特征残差四条路径全部经它。一旦归约
 *      顺序错了，四条路径会**同时**给出看似合理但逐位不可复现的结果——而这类
 *      缺陷只在跨机器/跨线程比对时才暴露。故本头把行内按列索引升序累加、跨域
 *      按域号升序折叠写进契约（`04 篇 §1.4 D1/D3`、`§9.3`），不留给实现。
 *
 *      **对称性校验做成可调用入口，而非 `XfMat_Solve` 的隐式步骤**：`Sparse.h`
 *      文件头承诺求解前抽样校验却无入口；隐式的真问题是**调用方无法在装配后
 *      单独问一次**，而那正是发现非对称矩阵被声明成对称最省事的时刻。故拆成
 *      `XfMat_ProbeSymmetry`（查询，合法输入恒成功）与 `XfMat_CheckSymmetry`
 *      （校验，不符即 `XF_LINALG_ILL_COND` 且不出参），合起来守住失败契约。
 *
 *      **行→域归属是独立入口，而非 `XfMatDesc` 的必填字段**：装配次序是先建模式、
 *      后填归属，而归属在运行时才确定（并行度是运行期决策）；只做字段等于要求
 *      调用方在建模式前就知道划分，把并行决策硬编进单线程流程。
 *
 *      **多右端用句柄数组，而非大场的步长视图**：后者要求本层知道 L4 的数据段
 *      布局（场家族、分区切片），那是依赖向上的形态（`Entity.h` 的真实教训）；
 *      句柄数组让本层只认一串向量这件事本身（`04 篇 §1.1`）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、core/entity、math/value、linalg/sparse
 *  导出:   XF_LINALG_SHAPE、XfSymmetryProbe、XfMat_SpMV、XfMat_MulVec、
 *          XfMat_MulVecBlock、XfMat_SpMVBlock、XfMat_SpMVTranspose、
 *          XfMat_ProbeSymmetry、XfMat_CheckSymmetry、XfMat_SetRowOwner、
 *          XfMat_RowOwner、XfMat_AskDomainRange、XfVec_Axpy、XfVec_Scal、XfVec_Dot
 *  不变量: SpMV 每行累加严格按 colIdx 升序；块乘结果与逐个 SpMV 逐位相同；
 *          归约类入口结果与线程数无关；未设归属时行归属视为单域 0
 *  线程:   矩阵 ctx-confined（Sparse.h 纪律）；只读入口可并发；XfVec_Dot
 *          归约按域号升序串行，故 thread-safe 且结果确定
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B2.1：补 G-04-7 SpMV、G-04-9 行归属，
 *                        并把 `Sparse.h` 文件头承诺的对称性校验做成入口）
 *      2026-10-12  rev2  新增 L2 段状态码 `XF_LINALG_SHAPE`（序号 4）
 *      2026-10-20  rev3  **失败矩阵按实现事实补齐**（D-08 裁定 30）：13 个入口的
 *                        逐入口 `@return` 与本文件的汇总矩阵**双层**补写
 *                        `XF_STALE_HANDLE`（句柄失效 / 场未绑定数据段）与
 *                        `XF_NOT_IMPLEMENTED`（场值型非 F64）。⚠ **纯注释订正**
 *                        （接口、字段、枚举成员均未动 ⇒ ABI 快照零变化）：此前
 *                        逐入口 `@return` 与汇总矩阵**都**漏了这两个码，而实现
 *                        实际会返回它们 ⇒ 调用方读头文件无法得知会收到什么
 *                        （ADR-0028）。补写依据是**实现取数路径的逐条实测**
 *                        （`Oper.cpp` 的 `AcquireMatView` / `AcquireVecView` /
 *                        `AcquireVecViewMut` / `CheckBlock` 与 `Csr.cpp` 的
 *                        `XfCsr_DomainNums` / `RowOwnerOf` / `DomainRange`），
 *                        **不是**按惯例推断。
 *      2026-10-20  rev4  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `369–392`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `BAD_PARAM` / `LINALG_ILL_COND` /
 *                        `LINALG_SHAPE` …）⇒ 读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_BAD_PARAM` / `XF_LINALG_ILL_COND` / `XF_LINALG_SHAPE` …
 *                        …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-21  rev10  **移除 `XF_LINALG_SHAPE` 的带守卫兼容副本**（D-10 裁定 139 ⑦）——
 *                        **纯注释级 + 删一处本地宏定义** ⇒ 宏的**名字 / 值 / 段内序号 4**
 *                        一字未动 ⇒ **宏展开值逐字不变**（`Core/Status.h` 已由本头开头
 *                        的 include 引入 ⇒ 任何使用方都拿得到该定义）⇒ **ABI 快照零变化**：
 *                        ① 该副本是**第二真源** ⇒ 两处释义注释会各自漂移（同
 *                           `Linalg/Precond.h` rev9 刚消除的那类漂移面）；② 其注释所述
 *                           「上游一旦合流」的前提**早已不成立**（权威定义就在
 *                           `Core/Status.h`）⇒ 守卫失去存在理由；③ 口径与 `Precond.h`
 *                           rev9 **一致** ⇒ 全仓该码的**定义处只剩 `Status.h` 一处**。
 *      2026-10-21  rev10  **值型错配码统一**（D-10 裁定 145 · `OPER-VTABLE2` 批次）——
 *                        **纯注释 / 纯空白级 ⇒ 接口、字段、枚举成员、宏一字未动
 *                        ⇒ ABI 快照零变化**（`abi.py --check` 仍 2626 条一致）：
 *                        ① **失败矩阵块**：`AcquireMatView` / `AcquireVecView` /
 *                           `AcquireVecViewMut` 三处**值型错配**的码由
 *                           `XF_NOT_IMPLEMENTED` 改为 `XF_LINALG_SHAPE`（**变严**：
 *                           MILD「可忽略的降级」→「SERIOUS」）⇒ `XfVec_Scal` 行**补**
 *                           `XF_LINALG_SHAPE`（它原本没有）⇒ **出参列 8 行一律
 *                           `保持原值`（不变）** ⇒ **块标题一字未动**（改标题 ⇒ 门禁对
 *                           三块表失明）；
 *                        ② **共同纪律散文**同步（原 `XF_NOT_IMPLEMENTED` 那条 ⇒
 *                           `XF_LINALG_SHAPE`，并写明「值型错配与**长度错配同码**」）；
 *                        ③ **长度错配的 5 条路径未动**（`Oper.cpp` 的 5 处仍是原码）。
 *============================================================================*/
#ifndef XF_LINALG_OPER_H
#define XF_LINALG_OPER_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"   // XfField / XfMat 句柄类型（L0 登记）
#include "XF/Math/Value.h"    // XfScalar（L1 标量别名；公共签名禁裸 double）
#include "XF/Linalg/Sparse.h" // XfMatSymmetry、XfMat（同层上游）

#ifdef __cplusplus
extern "C" {
#endif

/* ── L2 段状态码 `XF_LINALG_SHAPE`（序号 4，永不复用）────────────────────
 * ⚠ **单一定义源在 `XF/Core/Status.h`**（该头 L2 段序号 4，替换列表**逐字
 *   相同**：`XF_MAKE_STATUS(XF_SEG_LINALG, 4)`）⇒ 本头**不再保留带守卫的
 *   兼容副本**（D-10 裁定 139 ①）⇒ **宏展开值逐字不变**（`Status.h` 已由本头
 *   开头的 include 引入 ⇒ 本头的任何使用方都拿得到该定义 ⇒ 零编译影响）。
 *   理由：守卫副本是**第二真源** ⇒ 两处的释义注释会各自漂移（同
 *   `Linalg/Precond.h` rev9 刚消除的那类漂移面）；且原注释所述「上游一旦
 *   合流」的前提**早已不成立**（上游早已合流，本码的权威定义就在
 *   `Status.h`）⇒ 守卫失去存在理由。XF 的编号纪律是段内序号单调递增且
 *   永不复用；本码**不自行改号**。码的权威释义以 `Core/Status.h` 为准。 */

/// 对称性抽样诊断（**出参**，恒由 `XfMat_ProbeSymmetry` 填满）[STABLE]
typedef struct XfSymmetryProbe {
    int32_t       structSize;   ///< **首字段，必须 == sizeof(XfSymmetryProbe)**（属 ABI）
    XfMatSymmetry declared;     ///< 建模式时声明的对称性
    XfMatSymmetry observed;     ///< 抽样观测到的对称性分类
    int32_t       agree;        ///< 1 = 观测与声明一致（在 `tol` 内）
    int32_t       sampleNums;   ///< 实际抽样元素数（≥1）
    int32_t       _pad0;        ///< 显式填充至 8 字节对齐
    int32_t       _pad1;        ///< 显式填充至 8 字节对齐
    XfScalar      asymRel;      ///< 相对不对称度 ‖vᵀAv − vᵀAᵀv‖ / |vᵀAv|（0 = 完全对称）
    XfScalar      skewRel;      ///< 相对反对称度 ‖vᵀAv + vᵀAᵀv‖ / |vᵀAv|（0 = 完全反对称）
} XfSymmetryProbe;

/**
 * @brief 稀疏矩阵-向量乘 y ← α·A·x + β·y。[STABLE]
 * @param[in]  mat   矩阵句柄（数值须已装配完成；模式不变）。
 * @param[in]  x     输入向量场（长度须等于矩阵阶数）。
 * @param[out] y     输出/累加向量场（`beta == 0` 时覆写，否则累加）。
 * @param[in]  alpha 标量因子（`beta == 0` 时忽略）。
 * @param[in]  beta  标量因子（0 = 覆写，1 = 累加）。
 * @return XF_OK；句柄或向量为空返回 XF_BAD_PARAM；**矩阵句柄失效**或**场未绑定
 *         数据段**返回 `XF_STALE_HANDLE`；**矩阵或场的数据段值型非 F64** 返回
 *         `XF_LINALG_SHAPE`；x/y 长度与阶数不符返回 `XF_LINALG_SHAPE`；出现
 *         非有限值返回 XF_OVERFLOW。
 * @retval XF_STALE_HANDLE 矩阵句柄悬空/失效，或 x/y 场**从未绑定或已注销**数据段
 *         （不是伪成功、也不清零 y —— 调用方该查的是绑定生命周期，不是参数值）。
 * @retval XF_LINALG_SHAPE **两类「调用方前提不满足」同码**：① x/y 长度不等于
 *         矩阵阶数（长度错配是本层最常见的调用错误，且在超大模型上表现为越界
 *         读，必须在入口拦）；② **矩阵或场的数据段值型不是 F64**（把 F32 段当
 *         `double` 读会得到**静默错误**的乘积 —— 比报错糟得多 ⇒ 本层不代为
 *         转换）。⚠ 值型错配**原口径**报 `XF_NOT_IMPLEMENTED`（**MILD** = 可忽略
 *         的降级）⇒ 语义与实情不符（能力并非未实现，是调用方传错了值型）⇒
 *         与长度错配同码 = **变严**（`XF_LINALG_SHAPE` = **SERIOUS**）。
 * @note **确定性契约**：每行累加严格按 `colIdx` 升序串行执行，**无并行归约
 *       树**；跨域部分按域号升序折叠（`04 篇 §9.3`）。线程数不参与任何分支，
 *       故结果与线程数无关（门禁 G8）。
 * @note 对称矩阵按**存储的一半**参与计算（本层不镜像上三角），这是
 *       `XfMat_CreatePattern` 已冻结的存储契约：装配上三角不会生效。
 * @warning 对称矩阵的上三角**被静默忽略**：把非对称矩阵声明成
 *          `XF_MAT_SYMMETRIC` 会得到看似合理但错误的结果。请用
 *          `XfMat_CheckSymmetry` 在求解前确认声明。
 * @see XfMat_MulVec(), XfMat_SpMVBlock(), XfMat_CheckSymmetry()
 */
XfStatus XfMat_SpMV(XfMat mat, XfField x, XfField y,
                    XfScalar alpha, XfScalar beta);

/**
 * @brief 矩阵-向量乘 y = A·x（`XfMat_SpMV` 的 β=0、α=1 快路径）。[STABLE]
 * @param[in]  mat 矩阵句柄。
 * @param[in]  x   输入向量场（长度 == 矩阵阶数）。
 * @param[out] y   输出向量场（**覆写**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；**矩阵句柄失效**或**场未绑定数据段**
 *         返回 `XF_STALE_HANDLE`；**矩阵或场的数据段值型非 F64** 返回
 *         `XF_LINALG_SHAPE`；长度错配返回 `XF_LINALG_SHAPE`；非有限值返回
 *         XF_OVERFLOW。
 * @note 本入口是 `XfMat_SpMV` 的转发 ⇒ 失败码集合与它**逐条相同**。
 * @note 单右端热路径（GMRES 每个基向量、AMG 每次平滑都走这里）不应再带两个
 *       标量走通用分支：小 n 时分支预测成本占比不可忽略。
 * @warning 本入口**覆写** y；需要累加时用 `XfMat_SpMV` 并传 `beta = 1`。
 * @see XfMat_SpMV()
 */
XfStatus XfMat_MulVec(XfMat mat, XfField x, XfField y);

/**
 * @brief 多右端块乘 Y ← A·X（逐列独立，Y 的列序与 X 的列序一一对应）。[STABLE]
 * @param[in]  mat       矩阵句柄。
 * @param[in]  xBlock    输入向量场数组（长度 ≥ `blockNums`）。
 * @param[in]  blockNums 右端个数（≥1）。
 * @param[out] yBlock    输出向量场数组（长度 ≥ `blockNums`，逐个覆写）。
 * @return XF_OK；数组为空或 `blockNums <= 0` 返回 XF_BAD_PARAM；**矩阵句柄失效**
 *         或**任一场未绑定数据段**返回 `XF_STALE_HANDLE`；**矩阵或场的数据段
 *         值型非 F64** 返回 `XF_LINALG_SHAPE`；任一向量长度错配返回
 *         `XF_LINALG_SHAPE`；
 *         **`xBlock[k]` 与 `yBlock[k]` 指向同一场（别名）返回 XF_BAD_PARAM**
 *         （rev4 补写）；非有限值返回 XF_OVERFLOW。
 * @note **结果与逐个调用 `XfMat_MulVec` 逐位相同**：块乘只是把同一循环按列
 *       重排以改善寄存器复用，**不引入跨列累加**。若实现改成分块部分和再合并，
 *       这一等式立即失效——门禁以本等式为准。
 * @warning `xBlock` 与 `yBlock` 的元素**不得**是同一个场（别名）：否则第 k 列
 *          会覆盖第 k+1 列的输入。⚠ **别名返回 `XF_BAD_PARAM`**（rev4 补写）：
 *          别名是**静默的错误结果**（不是崩溃、不是报错），只靠 @warning 拦不住
 *          ⇒ 本层在入口拦（rev4 前该行为未定义）。
 * @see XfMat_SpMVBlock(), XfMat_MulVec()
 */
XfStatus XfMat_MulVecBlock(XfMat mat, const XfField* xBlock, int32_t blockNums,
                           XfField* yBlock);

/**
 * @brief 分块 SpMV：Y ← α·A·X + β·Y（供 AMG 与显式推进的并行路径）。[STABLE]
 * @param[in]  mat       矩阵句柄。
 * @param[in]  xBlock    输入向量场数组（长度 ≥ `blockNums`）。
 * @param[in]  blockNums 右端个数（≥1）。
 * @param[out] yBlock    输出向量场数组（长度 ≥ `blockNums`）。
 * @param[in]  alpha     标量因子（`beta == 0` 时忽略）。
 * @param[in]  beta      标量因子（0 = 覆写，1 = 累加）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；**矩阵句柄失效**或**任一场未绑定
 *         数据段**返回 `XF_STALE_HANDLE`；**矩阵或场的数据段值型非 F64** 返回
 *         `XF_LINALG_SHAPE`；长度错配返回 `XF_LINALG_SHAPE`；非有限值返回
 *         XF_OVERFLOW。
 * @note **每列仍是独立 SpMV**，列间不共享累加器：AMG 粗层求解要把多右端摊到
 *       超节点面板上（BLAS-3 路径），而确定性要求列内顺序不变。真正的跨列
 *       BLAS-3 打包在**因子侧**做，不在本入口。
 * @warning 同 `XfMat_MulVecBlock`：`xBlock` 与 `yBlock` 元素不得别名
 *          （别名返回 `XF_BAD_PARAM`，rev4 补写）。
 * @see XfMat_MulVecBlock(), XfMat_SpMV()
 */
XfStatus XfMat_SpMVBlock(XfMat mat, const XfField* xBlock, int32_t blockNums,
                         XfField* yBlock, XfScalar alpha, XfScalar beta);

/**
 * @brief 转置矩阵-向量乘 y ← α·Aᵀ·x + β·y（AMG 限制算子 Pᵀr 的底座）。[STABLE]
 * @param[in]  mat   矩阵句柄。
 * @param[in]  x     输入向量场（长度 == 矩阵阶数）。
 * @param[out] y     输出/累加向量场。
 * @param[in]  alpha 标量因子（`beta == 0` 时忽略）。
 * @param[in]  beta  标量因子（0 = 覆写，1 = 累加）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；**矩阵句柄失效**或**场未绑定数据段**
 *         返回 `XF_STALE_HANDLE`；**矩阵或场的数据段值型非 F64** 返回
 *         `XF_LINALG_SHAPE`；长度错配返回 `XF_LINALG_SHAPE`；非有限值返回
 *         XF_OVERFLOW。
 * @note 实现须走**转置访问**（按列扫行），**不得**显式构造 Aᵀ 再乘：后者在
 *       3D 规模上多占一份矩阵本体（`Mem.h` 的 17 GB 量级），并让模式与数值
 *       出现第二份真相。
 * @note 归约顺序与 `XfMat_SpMV` 同契约：按列索引升序累加，线程数无关。
 * @warning 对称矩阵下本入口等于 `XfMat_SpMV`；非对称矩阵下二者**不可互换**：
 *          AMG 的限制步写错方向时收敛因子看起来正常，但网格迭代不收敛。
 * @see XfMat_SpMV()
 */
XfStatus XfMat_SpMVTranspose(XfMat mat, XfField x, XfField y,
                             XfScalar alpha, XfScalar beta);

/**
 * @brief 对称性抽样查询（合法输入恒成功，不一致也照样填满出参）。[STABLE]
 * @param[in]  mat   矩阵句柄（数值须已装配）。
 * @param[in]  tol   判定容差（相对不对称度上限；须 > 0）。
 * @param[out] probe 出参诊断（`structSize` 须 == sizeof(XfSymmetryProbe)）。
 * @return XF_OK；参数非法（含 `tol <= 0`、`structSize` 不符）返回 XF_BAD_PARAM 且
 *         不写 probe；**矩阵句柄失效**返回 `XF_STALE_HANDLE` 且不写 probe；
 *         抽样中出现非有限值返回 XF_OVERFLOW 且不写 probe。
 * @note 本入口**不检查矩阵的数值值型**（只抽样比对称性）⇒ 不返
 *       `XF_LINALG_SHAPE`（值型错配码）；值型受限的是走数值通道的入口
 *       （`XfMat_SpMV` 等）。
 * @note **抽样向量按行号的固定散列生成**（无状态、逐位可复现），刻意**不用
 *       RNG**：RNG 的种子与调用次序会成为新的不可复现来源。散列只用于决定取样
 *       哪些元素，不用于定序——后者才是确定性风险所在（`04 篇 §5.4` 禁的是
 *       **排序键**依赖哈希序，不是禁止一切散列）。
 * @note 观测判据：`asymRel <= tol` 记为对称；`skewRel <= tol` 记为反对称；否则
 *       记为一般。与声明的差异**只填进出参、不改返回码**——这是本入口与
 *       `XfMat_CheckSymmetry` 分工的全部理由。
 * @warning 抽样是 O(nnz) 的等价代价，而非 O(n²) 的精确判定：存在抽样通过但
 *          实际不对称的矩阵（对抗性构造）。它是显式防御，不是证明。
 * @see XfMat_CheckSymmetry()
 */
XfStatus XfMat_ProbeSymmetry(XfMat mat, XfScalar tol, XfSymmetryProbe* probe);

/**
 * @brief 对称性抽样强制校验（`Sparse.h` 文件头承诺能力的正式入口）。[STABLE]
 * @param[in] mat 矩阵句柄（数值须已装配）。
 * @param[in] tol 判定容差（相对不对称度上限；须 > 0）。
 * @return XF_OK 观测与声明一致；参数非法返回 XF_BAD_PARAM；**矩阵句柄失效**返回
 *         `XF_STALE_HANDLE`；观测与声明不符返回 `XF_LINALG_ILL_COND`；出现非有限值
 *         返回 XF_OVERFLOW。
 * @retval XF_LINALG_ILL_COND 声明的对称性与抽样观测不符——**调用方应改声明
 *         或查装配**，不是调容差（`Sparse.h` 文件头：声明错会得到看似合理但
 *         错误的结果，故本层做一次代价可忽略的抽查）。
 * @note 本入口**不出参**（`00 篇 §1.3`）；要拿数值细节请再调
 *       `XfMat_ProbeSymmetry`。这是把查询与校验拆成两个入口的直接收益：故障
 *       路径上不会留下半填的报告。
 * @warning 声明为 `XF_MAT_SYMMETRIC` 时只校验存储的那一半；上三角装配了错误值
 *          也不会被本入口发现（它不在存储里）。
 * @see XfMat_ProbeSymmetry(), XfMat_Solve()
 */
XfStatus XfMat_CheckSymmetry(XfMat mat, XfScalar tol);

/**
 * @brief 设置行→域归属（装配的**并行纪律底座**）。[STABLE]
 * @param[in] mat        矩阵句柄（模式须已建立；本入口**不改变模式**）。
 * @param[in] owner      行归属域号数组（长度 == 阶数，取值 ∈ [0, domainNums)）。
 * @param[in] domainNums 域数（须与建模式时声明的 `XfMatDesc.domainNums` 一致）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；**矩阵句柄失效**返回
 *         `XF_STALE_HANDLE`；`domainNums` 与建模式时声明不符
 *         返回 XF_BAD_PARAM；`owner` 为 NULL 时按全部属域 0 处理。
 * @retval XF_BAD_PARAM 归属数组含越界域号，或 `domainNums` 与建模式时声明不符
 *         ——**两者都不改矩阵**：装配到一半才发现归属非法的代价远高于入口拦住。
 * @note **本层只做两件事：校验与拷贝**。归属规则由调用方给出，本层**不推断**
 *       （分布式场景的最小域号邻居规则 `ADR-04-7` 是上层拓扑的产物，本层
 *       看不到邻居，只能看到行与列）。
 * @note 为什么是独立入口而不是 `XfMatDesc` 的字段：装配次序是先建模式、后填
 *       归属，而域划分在并行运行时才确定。要求调用方在建模式前就知道划分，
 *       等于把并行决策硬编进单线程流程。
 * @note **本层拷贝归属数组**：调用方栈上的临时数组在返回后即失效，保留它会
 *       得到跑一次对、跑两次崩的装配热路径缺陷（与 `XfMat_CreatePattern`
 *       拷贝 `rowPtr`/`colIdx` 同理）。
 * @warning 归属错配的代价是**静默的数据竞争**：域 d 写了 `owner != d` 的行时
 *          本层拦不住，只能靠 TSan 门禁检出。请在装配前核对本入口。
 * @see XfMat_RowOwner(), XfMat_AskDomainRange()
 */
XfStatus XfMat_SetRowOwner(XfMat mat, const int32_t* owner, int32_t domainNums);

/**
 * @brief 查询单行的归属域号。[STABLE]
 * @param[in]  mat    矩阵句柄。
 * @param[in]  row    行号（0 ≤ row < 阶数）。
 * @param[out] domain 出参归属域号（0 .. domainNums-1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；**矩阵句柄失效**返回
 *         `XF_STALE_HANDLE`；行号越界返回 XF_BAD_PARAM。
 * @note 未设置归属时按**单域 0** 返回（等价于"没并行"的退化情形），而不是
 *       报错——装配顺序里本入口可以先于 `XfMat_SetRowOwner` 调用。
 * @warning 逐行查询不是热路径设计（O(1) 但常数不小），它服务于装配前核对与
 *          诊断；热路径用 `XfMat_AskDomainRange`。
 * @see XfMat_SetRowOwner()
 */
XfStatus XfMat_RowOwner(XfMat mat, int64_t row, int32_t* domain);

/**
 * @brief 查询某域的**连续**行区间（并行 SpMV 的行块边界）。[STABLE]
 * @param[in]  mat    矩阵句柄。
 * @param[in]  domain 域号（0 .. domainNums-1）。
 * @param[out] begin  出参区间起始行（含）。
 * @param[out] end    出参区间结束行（不含）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；**矩阵句柄失效**返回
 *         `XF_STALE_HANDLE`；该域行不构成单一连续区间时返回
 *         `XF_LINALG_SHAPE` 且不写 begin/end。
 * @retval XF_LINALG_SHAPE 非连续归属（**非错误数据**，只是不满足本入口的连续性
 *         前提）。节点式分区就会出现这种归属，此时调用方应退化为
 *         `XfMat_RowOwner` 逐行判定，而不是改写归属数组。
 * @note 连续性是**性能前提而非数据约束**：分块 SpMV 靠它把行切成连续块（域内
 *       私写、无归约）；不连续时块内会出现跨域行，必须加归约，而并行归约树会
 *       破坏确定性（`04 篇 §9.3`）。
 * @see XfMat_SetRowOwner(), XfMat_SpMVBlock()
 */
XfStatus XfMat_AskDomainRange(XfMat mat, int32_t domain, int64_t* begin, int64_t* end);

/**
 * @brief 向量 axpy：y ← y + α·x。[STABLE]
 * @param[in]     alpha 标量因子。
 * @param[in,out] y     累加向量场。
 * @param[in]     x     输入向量场（长度须与 y 一致）。
 * @return XF_OK；参数为空返回 XF_BAD_PARAM；**场未绑定数据段**返回
 *         `XF_STALE_HANDLE`；**场值型非 F64** 返回 `XF_LINALG_SHAPE`；长度不等
 *         返回 `XF_LINALG_SHAPE`；出现非有限值返回 XF_OVERFLOW。
 * @note 逐元素串行累加，**无归约**故与线程数无关。直解的行更新（frontal 内的
 *       Schur 补回写）走同一循环，故本入口也承载稀疏直解的行更新不并行归约
 *       这条硬纪律（`04 篇 §1.4 D3`）。
 * @warning 允许 x 与 y 是同一场（自累加），但逐位结果与先复制再累加相同的前提
 *          是实现逐元素处理而非分块累加。
 * @see XfMat_SpMV()
 */
XfStatus XfVec_Axpy(XfScalar alpha, XfField y, XfField x);

/**
 * @brief 向量缩放：x ← α·x。[STABLE]
 * @param[in,out] x     向量场（原地缩放）。
 * @param[in]     alpha 标量因子。
 * @return XF_OK；参数为空返回 XF_BAD_PARAM；**场未绑定数据段**返回
 *         `XF_STALE_HANDLE`；**场值型非 F64** 返回 `XF_LINALG_SHAPE`；出现非有限值
 *         返回 XF_OVERFLOW。
 * @note `alpha == 0` 是**合法输入**（把向量清零）且必须成功——把它当参数错误
 *       拦掉会在残差清零这类路径上制造假失败。
 * @warning `alpha == 0` 且 x 含非有限值时结果仍是非有限值（IEEE 语义），
 *          本层不代为过滤。
 * @see XfVec_Axpy()
 */
XfStatus XfVec_Scal(XfField x, XfScalar alpha);

/**
 * @brief 向量点积（**归约按域号升序串行**）。[STABLE]
 * @param[in]  a     左向量场。
 * @param[in]  b     右向量场（长度须与 a 一致）。
 * @param[out] value 出参点积（标量）。
 * @return XF_OK；参数为空返回 XF_BAD_PARAM；**场未绑定数据段**返回
 *         `XF_STALE_HANDLE`；**场值型非 F64** 返回 `XF_LINALG_SHAPE`；长度不等
 *         返回 `XF_LINALG_SHAPE`；出现非有限值返回 XF_OVERFLOW。
 * @note **确定性是本入口存在的理由**：点积是典型的可并行归约算子，而并行归约树
 *       的折叠顺序随线程调度变化 ⇒ 结果逐位不同 ⇒ G8 门禁红。XF 的做法是
 *       单线程、按域号升序、域内按行号升序串行折叠，代价是长向量的带宽受限，
 *       换来 100% 可复现（`04 篇 §1.4 D3`）。
 * @note 调用方若在大向量上需要吞吐，正确做法是**调用方自己分块**并按块序号
 *       升序累加，而不是要求本层开并行归约。
 * @warning 本层**不复用** L4 的 `XfField_Norm`：本头 include 它会构成依赖向上
 *          （`Entity.h` 文件头记录的真实教训），故范数类需求由 L4 承担。
 * @see XfVec_Axpy(), XfVec_Scal()
 */
XfStatus XfVec_Dot(XfField a, XfField b, XfScalar* value);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`：除 XF_OVERFLOW 外，一切失败**不写出参**）
 *
 *   入口                      失败状态码                                                 出参
 *   ----------------------- ----------------------------------------------------- --------
 *   XfMat_SpMV              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVec            XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVecBlock       XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVBlock         XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVTranspose     XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Axpy              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Scal              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *                           XF_LINALG_SHAPE
 *   XfVec_Dot               XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMV              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVec            XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVecBlock       XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVBlock         XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVTranspose     XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Axpy              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Scal              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *                           XF_LINALG_SHAPE
 *   XfVec_Dot               XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMV              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVec            XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVecBlock       XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVBlock         XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVTranspose     XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Axpy              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Scal              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *                           XF_LINALG_SHAPE
 *   XfVec_Dot               XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMV              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVec            XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVecBlock       XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVBlock         XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVTranspose     XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Axpy              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Scal              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *                           XF_LINALG_SHAPE
 *   XfVec_Dot               XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMV              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVec            XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVecBlock       XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVBlock         XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVTranspose     XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Axpy              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Scal              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *                           XF_LINALG_SHAPE
 *   XfVec_Dot               XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMV              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVec            XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVecBlock       XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVBlock         XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVTranspose     XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Axpy              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Scal              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *                           XF_LINALG_SHAPE
 *   XfVec_Dot               XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMV              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVec            XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVecBlock       XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVBlock         XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVTranspose     XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Axpy              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Scal              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *                           XF_LINALG_SHAPE
 *   XfVec_Dot               XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMV              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVec            XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_MulVecBlock       XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVBlock         XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_SpMVTranspose     XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Axpy              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfVec_Scal              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *                           XF_LINALG_SHAPE
 *   XfVec_Dot               XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /    保持原值
 *                           XF_OVERFLOW
 *   XfMat_ProbeSymmetry     XF_BAD_PARAM / XF_STALE_HANDLE / XF_OVERFLOW          保持原值
 *   XfMat_CheckSymmetry     XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_ILL_COND / 无出参
 *                           XF_OVERFLOW
 *   XfMat_SetRowOwner       XF_BAD_PARAM / XF_STALE_HANDLE                        归属保持原值
 *   XfMat_RowOwner          XF_BAD_PARAM / XF_STALE_HANDLE                        保持原值
 *   XfMat_AskDomainRange    XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE      保持原值
 *   ----------------------- ----------------------------------------------------- --------
 *
 *  ⚠ **两个特别说明的码**（依据 = 实现取数路径的逐条实测，**非**按惯例推断）：
 *  · `XF_STALE_HANDLE` —— **句柄失效 / 场未绑定数据段**。这不是「参数值非法」：
 *    调用方该查的是**绑定生命周期**（场建了没？绑了没？注销了没？），而不是
 *    「参数传错了」⇒ 与 `XF_BAD_PARAM` 分开，排查路径完全不同。
 *  · `XF_LINALG_SHAPE` —— **场的数据段值型不是 F64**（与**长度错配同码**：同属
 *    「形状/前提不符」⇒ 调用方查的是「场的形状对不对」）。本层数值内核是
 *    `double`，把 F32 段当 `double` 读会得到**静默错误**的乘积（比报错糟得多）
 *    ⇒ 本层不代为转换，明确报「形状/前提不符」。
 *    ⚠ **口径变更（裁定 145）**：此码原先是 `XF_NOT_IMPLEMENTED`（**MILD**「可忽略的
 *    降级」）⇒ 用它报「值型错配」是**误用**（值型错配是**前提不满足**，不是可忽略的
 *    降级）⇒ ⇒ 统一为 `XF_LINALG_SHAPE`（**SERIOUS**）⇒ **变严** ⇒ 调用方须更重视。
 *  ⚠ 对称性查询/校验两个入口**不**检查数值值型（只抽样比对称性）⇒ 不返
 *    `XF_NOT_IMPLEMENTED`；它们只经矩阵句柄路径拿 `XF_STALE_HANDLE`。
 *
 *  共同纪律：`XF_OVERFLOW`（含非有限值）是唯一被豁免的码——它允许写出已算出的
 *  部分结果，因为溢出后部分结果比原值更有诊断价值；其余一律保持出参原值。
 *  数值上算不出来（不收敛）不是本层的状态码：它走 `XfSolveReport` 与 Solver
 *  层的 `XfStepOutcome`（`09 篇 §7`）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_OPER_H */