/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Eigen.h
 *  模块:   linalg（L2） / eigen（大规模特征值求解）
 *  职责:   对称/非对称特征求解、谱区间与移位求逆、模态正交化与质量归一化、
 *          收敛与残差报告
 *          （`txt/XF/04_线性代数与稀疏求解设计.md §8`、`§15 G-04-8`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本层补的是"大规模"这一半**：L1 的 `Math/Tensor.h` 已有 3×3 稠密对称
 *      特征值（`XfEigen_Symmetric3`），但模态、屈曲、共振需要的是 10⁵–10⁷ 阶
 *      稀疏矩阵的若干阶特征对，密度法在这里不可用（O(n³)）。两者的前缀相同是
 *      有意的（L1 的稠密、L2 的稀疏），函数名不重叠，链接期无歧义。
 *
 *      **移位求逆不得有私有分解器**：`04 篇 §8.3` 的移位反迭代每次迭代都要解
 *      一个线性方程组，若本层自己持一套分解，就等于绕过 `XfMat_Factorize` 的
 *      符号/数值分离缓存（ADR-04-5）与降级路径（`Sparse.h` 的 `fallback` 位），
 *      在大模型上直接丢掉那个 3× 的单增量收益。故本头只提供
 *      `XfEigen_BuildShifted`（产出**普通** `XfMat`）与 `XfEigen_AttachFactor`
 *      （接收调用方已经 `XfMat_Factorize` 过的矩阵），**分解归本层之外的求解路径**。
 *
 *      **初值必须确定性**：移位反迭代的初值若用随机向量，特征向量的符号与相位
 *      随机，而 ± 是等价解没问题，**逐位不同的非等价小分量**会在模态叠加时被
 *      放大（`04 篇 §8.3`）。本头把初值固定为 `x₀ = D⁻¹·1`（归一到 2-范数 1），
 *      禁止 RNG——这是与排序同源的一条确定性纪律。
 *
 *      **报告面向调参而不是面向成功/失败**：收敛特征值数、残差、重正交次数、
 *      分解复用率四项缺一不可。只报"成功/失败"会让"收敛了 12 阶但残差 1e-6"
 *      这类半可用结果无法被发现——而它在模态分析里正是频率算错的起点。
 *
 *      **谱区间与移位是同一条路**：共振/临界转速要的是 σ 附近的一段谱
 *      （Krylov–Schur），静力屈曲要的也是 σ 附近（移位反迭代）。故本头把
 *      区间四元组放在选项里，由方法各自消费，而不是设两套入口。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、core/entity、math/value、linalg/sparse
 *  导出:   XF_LINALG_EIGEN_REALITY、XF_LINALG_EIGEN_BASIS、XfEigenKind、
 *          XF_EIGEN_WHICH_、XF_EIGEN_REORTH_、XfEigen、XfEigenOpts、XfEigenMode、
 *          XfEigenReport、XfEigen_Create、XfEigen_BuildShifted、
 *          XfEigen_AttachFactor、XfEigen_Solve、XfEigen_AskModes、
 *          XfEigen_AskVectors、XfEigen_AskReport
 *  不变量: 同一 (矩阵, 质量矩阵, opts) 的收敛特征对**逐位相同**且与线程数无关；
 *          每个返回特征对的相对残差 ≤ `opts.tol`；重正交后子空间正交性
 *          ≥ 1e-12；移位求逆的线性求解次数等于 `factorCalls`
 *  线程:   XfEigen 句柄 ctx-confined（内部持 Krylov 基与工作向量）；
 *          Ask* 为只读视图，可在求解完成后并发读取
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B3：补 G-04-8 大规模特征求解入口）
 *      2026-10-12  rev2  新增 L2 段状态码 `XF_LINALG_EIGEN_REALITY`(10)、
 *                        `XF_LINALG_EIGEN_BASIS`(11)
 *      2026-10-20  rev5  **失败矩阵补写**（纯文档，接口与 ABI 未动）：
 *                        ① 写明**未实现的能力恒返 `XF_NOT_IMPLEMENTED`**（四个非
 *                        LANCZOS_SYM 的 kind + 移位求逆族的两个入口）——原矩阵
 *                        漏写该状态码 ⇒ 调用方无从知道会收到什么（同 `Sparse.h`
 *                        rev4 的同族修正）；
 *                        ② **修正 `@param[out] realVec` 的索引公式**：
 *                        `vec[row + count*k]` → `vec[row + rows*k]`（原公式与其
 *                        自述的「长度 rows*count + 列主序」互相矛盾：列距取 count
 *                        时 rows > count（阶数 36、特征对 20）相邻两列**互相覆盖**
 *                        ⇒ 返回的特征向量矩阵数据不可用；列距取 rows 才是列主序的
 *                        唯一自洽布局）。
 *                        ⚠ 两者均为**契约兑现与自洽性修正**，非新增能力。
 *      2026-10-20  rev6  **历史条目未留存（此条按 `git show 5cd61ef` 的真实 diff
 *                        补记）**：随 `Eigen.cpp` rev6 落地移位求逆族
 *                        （`XfEigen_BuildShifted` / `XfEigen_AttachFactor`）——
 *                        **本头侧当时的实际改动** = 失败矩阵下方新增「未实现的能力
 *                        恒返 `XF_NOT_IMPLEMENTED`」清单（当时列
 *                        `XF_EIGEN_BLOCK_LANCZOS` / `XF_EIGEN_LOBPCG` /
 *                        `XF_EIGEN_ARNOLDI` / `XF_EIGEN_KRYLOV_SCHUR` 四个 kind
 *                        + 移位求逆族两个入口）。⚠ **该轮头侧仍把移位族列为未实现
 *                        ⇒ 头落后于实现**，直到 rev7 那轮才把已实现者移出清单。
 *      2026-10-20  rev7  **历史条目未留存（此条按 `git show 6519180` 的真实 diff
 *                        补记）**：随 `Eigen.cpp` rev7 落地块特征路径
 *                        （`XF_EIGEN_BLOCK_LANCZOS`）——**本头侧当时的实际改动**
 *                        = 未实现能力清单更新（已实现者移出，并补上 rev5 **漏列**的
 *                        `XF_EIGEN_INVERSE_ITER`；清单末尾标注「rev7 更新」）。
 *                        ⚠ **该轮变更表未加任何条目** ⇒ rev6/rev7 两条缺口即由此
 *                        产生，本条与上一条为 rev8 时的**事后补记**。
 *      2026-10-20  rev8  **`XfEigen_Create` 失败矩阵补写**（纯文档，接口与 ABI
 *                        未动；依据 ADR-0028：冻结头的失败矩阵必须与实现**实际
 *                        返回**的状态码逐条对账 ⇒ 矩阵漏写 = 调用方无从知道会
 *                        收到什么）：
 *                        ① **补 `XF_NOT_IMPLEMENTED`**：未实现的四个 kind
 *                           （`XF_EIGEN_LOBPCG` / `XF_EIGEN_ARNOLDI` /
 *                           `XF_EIGEN_KRYLOV_SCHUR` / `XF_EIGEN_INVERSE_ITER`）
 *                           在实现里**实际返回**该码（`Eigen.cpp:1664-1665`）
 *                           ——rev5 只在 @note 写了该行为，矩阵行只有
 *                           `BAD_PARAM / OOM` ⇒ **头内自相矛盾**；
 *                        ② **连带订正 `@retval XF_OOM`**：原句建议"改用 LOBPCG
 *                           以省内存"，而 LOBPCG **本身未实现**（照做只会拿到
 *                           `XF_NOT_IMPLEMENTED`）⇒ 改为指向已实现的族。
 *                        ⚠ 均为**契约兑现与自洽性修正**，非新增能力。
 *                        （⚠ 本变更表原有 rev6/rev7 两条**缺失**（那两轮变更表
 *                        未加条目）⇒ 已按 `git show` 的真实 diff **事后补记**于上，
 *                        补记内容以**头侧当时的实际改动**为准。）
 *      2026-10-20  rev9  **失败矩阵补写**（纯文档，接口与 ABI 未动）：按实现取数
 *                        路径的逐条实测，补三个入口的漏列码 ⇒ `XfEigen_BuildShifted`
 *                        与 `XfEigen_AttachFactor` 补 `XF_STALE_HANDLE`（矩阵句柄
 *                        悬空，助手原样透传，`Eigen.cpp:1471` / `:1750-1752`）；
 *                        `XfEigen_Solve` 补 `XF_NOT_IMPLEMENTED`（未实现 kind 的
 *                        防御分支 `:1779` 与**广义问题**（`mass != NULL`）路径
 *                        `:1787`）与 `XF_STALE_HANDLE`（`:1796`）。
 *                        ⚠ 均为**契约兑现与自洽性修正**，非新增能力。
 *      2026-10-20  rev10 **散文层补写**（纯文档，接口与 ABI 未动；G14-DOC-LAYER
 *                        批次）：按本头失败矩阵**逐入口**回填 `@return` 的漏列码
 *                        ⇒ `XfEigen_BuildShifted` / `XfEigen_AttachFactor` 补
 *                        `XF_STALE_HANDLE`；`XfEigen_Solve` 补
 *                        `XF_NOT_IMPLEMENTED` 与 `XF_STALE_HANDLE`。
 *                        ⚠ 矩阵层先于散文层落地（D-10 裁定 152 ③ 登记的落差）⇒
 *                        本条把两层拉齐：**矩阵块一字未动**，只改散文。
 *      2026-10-20  rev11 **归一化与广义问题的散文按实现事实订正**（D-10 裁定 155 ⑥；
 *                        纯文档，接口与 ABI 未动）：原 `@note` 写「**模态正交化与
 *                        质量归一化在此完成**：`normalize == 1` 时特征向量按 B-内积
 *                        正交归一…」，原 `@warning` 写「广义问题（B 非空）…本层
 *                        **不做 B 的正定性检查**，只把结果反映在 `massNorm` 上」
 *                        ——**两处均与实现不符**：
 *                        ① 实现**一律按欧氏 2-范数**单位化（`Eigen.cpp:996-1003`
 *                           的注释自述「归一（标准问题：欧氏 2-范数）」）⇒
 *                           `normalize` 选项**尚未被读取**（G10 死选项登记第 4 组）
 *                           ⇒ 头**不承诺**按 `normalize` 分支切换归一方式；
 *                        ② 广义问题（B 非空）**根本进不来**：`XfEigen_Solve` 对任何
 *                           非空 `mass` 返 `XF_NOT_IMPLEMENTED`（`Eigen.cpp:1784-1787`）
 *                           ⇒ 「B 须可逆且正定」的前提**当前无从检查**，也**无从**在
 *                           `massNorm` 上反映。
 *                        ⚠ **纯文档、ABI 中性**：接口、字段、枚举成员、矩阵块均未动。
 *      2026-10-20  rev12 **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `375–386`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `BAD_PARAM` / `EIGEN_BASIS` /
 *                        `LINALG_EIGEN_REALITY` …）⇒ 读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_BAD_PARAM` / `XF_EIGEN_BASIS` / `XF_LINALG_EIGEN_REALITY`
 *                        … …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev13 **行为变更（非 ABI 变更）：`howMany` 与 Krylov 维数**解耦**（D-10 裁定 116；
 *                        实现侧 `Eigen.cpp` rev8）——**接口 / 字段 / 枚举成员 / 宏一字未动**
 *                        （`abi.py` 快照零漂移），但**同一输入的 Ritz 值逐位会变**：
 *                        ① **预算与请求解耦**：Krylov 子空间的**预算上限**只由 `maxIter`
 *                           与 `n` 决定（`maxIter > 0` ⇒ `min(maxIter, n)`；`maxIter == 0`
 *                           ⇒ `min(3000, n)`），**不再**由 `howMany` 的 `2·howMany` /
 *                           `howMany+8` 决定 ⇒ **`howMany` 不再决定子空间维数**
 *                           （旧口径下「要 6 阶」必须写成「要 300 阶」，否则前 6 阶相对
 *                           误差达 1.707000e+01 且返 `XF_LINALG_NO_CONVERGE`）；
 *                        ② **按需增长 + 收敛驱动停止**：子空间**按需增长**（阶段规模
 *                           2 倍递增，上限 = 预算上限），**凑够 `howMany` 个已收敛特征
 *                           对**即停 ⇒ 宿主**按真实需要填 `howMany`** 即可；
 *                        ③ **停止判据是两道**：① 选中的特征对**全部**达 `tol`；
 *                           ② 谱序**已稳定**（子空间变大时前几阶取值不再移动）
 *                           ——⚠ **第二道不可省**：重数副本缺失会造成「位置错位」，而
 *                           错位时**逐对残差仍可全绿**（实测 k=24：子空间 128 维时
 *                           前 6 阶相对误差 6.845554e-01，而 6 个残差**全部** ≤ tol）
 *                           ⇒ 只看残差会交付错 17 倍的特征值；
 *                        ④ **调用点须复核**：旧口径的「用 `howMany` 扫 Krylov 维数」
 *                           写法**已失效**（维数改由 `maxIter` 与**收敛判据**决定）⇒
 *                           要扫维数请扫 `maxIter`；
 *                        ⑤ `report.converged` 的**字段语义不变**（「收敛的特征对数
 *                           （可能 < requested）」本就正确）；`report.requested` 与
 *                           `report.iterations` 的含义也不变（后者回显**实际**用的
 *                           Krylov 维数）。
 *      2026-10-23  rev14 **行为变更：非对称四族接进公共入口**（W35 批次 · 裁定 211）——
 *                        **接口 / 字段 / 枚举成员 / 失败矩阵的码列一字未动**
 *                        （`abi.py` 快照零漂移，实测 rc=0，2688 行 / 2213 条），
 *                        但**同一 kind 的 `Create` 返回码逐条改变**：
 *                        ① **落地**：`XF_EIGEN_LOBPCG` / `XF_EIGEN_ARNOLDI` /
 *                           `XF_EIGEN_KRYLOV_SCHUR` / `XF_EIGEN_INVERSE_ITER`
 *                           四族由层内接缝 `Linalg/Eigen/EigenAsym.cpp` 承担 ⇒
 *                           **六个 kind 全部落地**，`Create` **不再因 kind 拒绝**
 *                           它们（rev13 及更早「四族恒返 `XF_NOT_IMPLEMENTED`」的
 *                           约定**已作废**）；
 *                        ② **契约位保留**：`XF_NOT_IMPLEMENTED` **仍列在失败
 *                           矩阵的 `XfEigen_Create` 行** ⇒ 它是防御分支
 *                           `default:`（`Eigen.cpp:2168`）为**将来新增 kind** 保留的
 *                           契约位（**当前不可达**：kind 越界由前置枚举闸判
 *                           `XF_BAD_PARAM`）⇒ 将来新增 kind 时**必须**把它补回
 *                           矩阵（ADR-0024：矩阵漏写已存在的状态码 = 契约自相矛盾）；
 *                        ③ **散文按实现事实重锚**：`Create` / `Solve` 的 `@return`、
 *                           失败矩阵块的 ⚠ 说明、以及该块内 `XF_STALE_HANDLE` /
 *                           `XF_NOT_IMPLEMENTED` 的**行号引用**（W35 使 `Eigen.cpp`
 *                           整体下移 ⇒ rev9 记的 `:1471` / `:1750-1752` / `:1796` /
 *                           `:1779` / `:1787` 全部漂移 ⇒ rev14 重锚为 `:1904` /
 *                           `:2255` / `:2306` / `:2287` / `:2297` 与 `:2102`）；
 *                        ④ **历史条目不改写**：rev9 条目里的旧行号**保留原样**
 *                           （那是当时的记录）⇒ 本条的「重锚」说明即为其勘误。
 *============================================================================*/
#ifndef XF_LINALG_EIGEN_H
#define XF_LINALG_EIGEN_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"   // XfMat 句柄类型（L0 登记）
#include "XF/Math/Value.h"    // XfScalar（L1 标量别名）
#include "XF/Linalg/Sparse.h" // XfMat / XfSolverOpts（同层上游）

#ifdef __cplusplus
extern "C" {
#endif

/* ── L2 段新增状态码（序号自 4 起，永不复用；见 Oper.h 的同段说明）────── */
#define XF_LINALG_EIGEN_REALITY XF_MAKE_STATUS(XF_SEG_LINALG, 10)  ///< 实 Schur 未收敛出完整复共轭对，无法实化
#define XF_LINALG_EIGEN_BASIS   XF_MAKE_STATUS(XF_SEG_LINALG, 11)  ///< 子空间正交化失效：重正交后基向量仍近似相关

/// 特征求解算法族 [STABLE]
typedef enum XfEigenKind : int {
    XF_EIGEN_NONE          = 0,  ///< 不求解（占位；`opts.kind` 必填其余值）
    XF_EIGEN_LANCZOS_SYM   = 1,  ///< Lanczos + 三对角化：**对称默认**（结构/模态）
    XF_EIGEN_BLOCK_LANCZOS = 2,  ///< 块 Lanczos 子空间迭代：需要较多阶时
    XF_EIGEN_LOBPCG        = 3,  ///< LOBPCG：**无需分解**，内存受限时
    XF_EIGEN_ARNOLDI       = 4,  ///< Arnoldi + Hessenberg → 实 Schur（非对称）
    XF_EIGEN_INVERSE_ITER  = 5,  ///< 移位反迭代（谱变换；依赖外部移位分解）
    XF_EIGEN_KRYLOV_SCHUR  = 6   ///< Krylov–Schur：谱区间（共振/临界转速）
} XfEigenKind;

/// 取谱侧（对应 Lanczos/Arnoldi 中的 which，字符编码以便进元数据）[STABLE]
#define XF_EIGEN_WHICH_SMALL 'S'  ///< 取 σ 附近谱区间的**小端**（最小特征值侧）
#define XF_EIGEN_WHICH_LARGE 'L'  ///< 取 **L** 端（最大特征值侧，如屈曲）
#define XF_EIGEN_WHICH_ALL   'A'  ///< 取谱**区间内全部**（Krylov–Schur 的用法）

/// 重正交策略（Lanczos 伪迹修正的对症手段，`04 篇 §8.2`）[STABLE]
#define XF_EIGEN_REORTH_NONE 0  ///< 不重正交：m ≤ 32 且容差极紧时才可
#define XF_EIGEN_REORTH_FULL 1  ///< 完全重正交：m ≤ 200 的默认（代价 O(n·m²)）
#define XF_EIGEN_REORTH_PART 2  ///< 选择性重正交：厚重启时的默认

/// 特征求解器句柄（**不透明**：布局私有，只经 `XfEigen_*` 接口访问）[STABLE]
typedef struct XfEigen XfEigen;

/// 特征求解选项（版本化结构体，向前兼容的唯一形式）[STABLE]
typedef struct XfEigenOpts {
    int32_t       structSize;   ///< **首字段，必须 == sizeof(XfEigenOpts)**（属 ABI）
    XfEigenKind   kind;         ///< 算法族
    int32_t       howMany;      ///< 需要特征对个数（对称 = 最小阶数；非对称 = 每侧）
    int32_t       which;        ///< XF_EIGEN_WHICH_SMALL / _LARGE / _ALL
    int32_t       blockSize;    ///< 块宽（0 = 自动 b = max(8, ceil(k/8))）
    int32_t       reorth;       ///< XF_EIGEN_REORTH_*（0 = 由实现按 m 选）
    int32_t       thickRestart; ///< 1 = 厚重启 + 伪迹修正（m > 200 时必选）
    int32_t       maxIter;      ///< Krylov 最大迭代数（0 = 默认 3000）
    int32_t       normalize;    ///< 1 = 质量归一化（对 B 正交，模态分析默认）
    int32_t       shiftInvert;  ///< 1 = 移位求逆：每步经 `XfMat_Solve` 解 (A-σI)
    int32_t       _pad0;        ///< 显式填充至 8 字节对齐
    int32_t       _pad1;        ///< 显式填充至 8 字节对齐
    XfScalar      tol;          ///< 相对残差容差（默认 1e-10，§8.4 判据）
    XfScalar      sigmaRe;      ///< 移位 σ 实部（`shiftInvert` 或 Schur 用）
    XfScalar      sigmaIm;      ///< 移位 σ 虚部
    XfScalar      reLo;         ///< 谱区间实部下界
    XfScalar      reHi;         ///< 谱区间实部上界
    XfScalar      imLo;         ///< 谱区间虚部下界
    XfScalar      imHi;         ///< 谱区间虚部上界
} XfEigenOpts;

/// 单个特征对（**按谱序升序**，对称问题的 `im` 恒 0）[STABLE]
typedef struct XfEigenMode {
    int32_t  index;     ///< 谱序下标（0 起）
    int32_t  isComplex; ///< 1 = 复共轭对（`im != 0`）
    XfScalar re;        ///< 特征值实部
    XfScalar im;        ///< 特征值虚部（实问题恒 0）
    XfScalar residRel;  ///< 相对残差 ‖Ax − λx‖/(|λ|·‖x‖)（判据 ≤ `opts.tol`）
    XfScalar massNorm;  ///< 质量模态范数 xᵀBx（`normalize == 1` 时恒 1）
} XfEigenMode;

/// 特征求解报告（**面向调参**：四项指标缺一不可）[STABLE]
typedef struct XfEigenReport {
    int32_t  structSize;    ///< **首字段，必须 == sizeof(XfEigenReport)**（属 ABI）
    int32_t  requested;     ///< 请求的特征对数
    int32_t  converged;     ///< 收敛的特征对数（可能 < requested）
    int32_t  reorthCount;   ///< 触发重正交的次数（> 0 说明正交性已在丢失）
    int32_t  complexPairs;  ///< 实化的复共轭对数（非对称路径）
    int32_t  iterations;    ///< Krylov 迭代步数
    int32_t  _pad0;         ///< 显式填充至 8 字节对齐
    int32_t  _pad1;         ///< 显式填充至 8 字节对齐
    int64_t  factorCalls;   ///< 移位求解触发的 `XfMat_Solve` 次数
    int64_t  factorReuse;   ///< 其中复用既有符号分解的次数（**分解复用率的分母分子**）
    XfScalar residRel;      ///< 最差相对残差（全部特征对的最大值）
} XfEigenReport;

/**
 * @brief 创建特征求解器（**随 Arena 整体释放**）。[STABLE]
 * @param[in]  arena 作用域 Arena（步级 Arena ⇒ 步末自动失效）。
 * @param[in]  opts  求解选项（`structSize` 须 == sizeof(XfEigenOpts)）。
 * @param[out] eigen 出参求解器句柄。
 * @return XF_OK；参数非法（含 `kind` 为 `XF_EIGEN_NONE`、区间非法）返回
 *         XF_BAD_PARAM 且不写 eigen；Arena 不足返回 XF_OOM。⚠ **六个 kind 全部
 *         已落地**（rev14）：`XF_EIGEN_LANCZOS_SYM` / `XF_EIGEN_BLOCK_LANCZOS` /
 *         `XF_EIGEN_LOBPCG` / `XF_EIGEN_ARNOLDI` / `XF_EIGEN_KRYLOV_SCHUR` /
 *         `XF_EIGEN_INVERSE_ITER` ⇒ 本入口**不再因 kind 而拒绝**它们（后四族
 *         由层内接缝 `Linalg/Eigen/EigenAsym.cpp` 承担）⇒ rev13 及更早
 *         「四族恒返 `XF_NOT_IMPLEMENTED`」的约定**已作废**（文末失败矩阵块
 *         同步更新）。
 * @retval XF_NOT_IMPLEMENTED **契约位，当前无实际返回路径**：防御分支 `default:`
 *         （`XfEigen_Create` 的 kind 闸，`Eigen.cpp:2168`）为**将来新增而尚未
 *         落地的 kind** 保留该码 ⇒ **将来新增 kind 时必须把它补回文末失败矩阵
 *         的 `XfEigen_Create` 行**，否则调用方会漏处理该分支（ADR-0024：
 *         未实现的能力**不伪装成功、也不静默改跑别的算法**）。
 * @retval XF_OOM Krylov 基与工作向量超出 Arena 配额——**调 Arena 提示值**，
 *         而不是减 `howMany`：**`howMany` 已不决定子空间维数**（rev13）⇒ 减它
 *         省不下 Krylov 基，只会少拿几个特征对。
 * @note 选项里的 `which`/`sigma`/`区间` 只在**建求解器时**读取一次：Krylov
 *       迭代的中途改谱区间会让已展开的子空间失去意义，故本层不提供运行期改写。
 * @note `reorth == 0` 时由实现按 m 选：`m <= 200` 取完全重正交，更大取厚重启 +
 *       选择性重正交（`04 篇 §8.2`）。写死一种会在另一端明显吃亏：完全不重正交
 *       的 Lanczos 在 m 较大时会产生**伪迹特征值**——一个不存在的频率出现在谱里。
 * @see XfEigen_Solve()
 */
XfStatus XfEigen_Create(XfArena* arena, const XfEigenOpts* opts, XfEigen* eigen);

/**
 * @brief 构造移位矩阵 A − σI（**产出普通 `XfMat`，供调用方分解**）。[STABLE]
 * @param[in]  arena    作用域 Arena（随它整体释放 ⇒ 步级 Arena）。
 * @param[in]  mat      原矩阵句柄（模式与数值须已就绪）。
 * @param[in]  sigmaRe  σ 实部。
 * @param[in]  sigmaIm  σ 虚部（0 = 实移位）。
 * @param[out] shifted 出参移位矩阵（阶数、模式与原矩阵同构）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 shifted；分配失败返回 XF_OOM；
 *         **矩阵句柄悬空/失效返回 `XF_STALE_HANDLE`**（模式视图助手原样透传，
 *         不改写成 `XF_BAD_PARAM`——排查路径是「句柄生命周期」而非「参数值」）。
 * @note **这是本层唯一产生分解对象的入口，而它不分解**：产出的是普通稀疏矩阵，
 *       调用方随后经 `XfMat_Factorize` / `XfMat_Solve` 处理。这样做的收益是
 *       移位求逆与直解路径共用同一套符号分解缓存、降级策略与内存上限
 *       （ADR-04-5、§6.6），而不是在特征求解里藏一套不受管的分解器。
 * @note 实移位（`sigmaIm == 0`）时输出继承原矩阵的对称性声明；复移位时强制按
 *       **一般矩阵**建（复数的 (A-σI) 仍是实矩阵，但其共轭结构不再是普通对称性
 *       能表达的），否则 LDLᵀ 路径会给出错误的对称假设。
 * @note σ 落在谱附近时 `A − σI` 可能病态甚至奇异：奇异是**合法结果**，由
 *       `XfMat_Factorize` 报 `XF_LINALG_SINGULAR`，调用方据此调整 σ 后重试。
 * @see XfMat_Factorize(), XfEigen_AttachFactor()
 */
XfStatus XfEigen_BuildShifted(XfArena* arena, XfMat mat,
                              XfScalar sigmaRe, XfScalar sigmaIm,
                              XfMat* shifted);

/**
 * @brief 挂接已分解的移位矩阵（**本层不持有任何私有分解器**）。[STABLE]
 * @param[in] eigen   特征求解器句柄。
 * @param[in] shifted 已由 `XfMat_Factorize` 分解的移位矩阵（阶数须匹配）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；移位矩阵阶数不匹配返回
 *         XF_BAD_PARAM；`shiftInvert == 0` 时返回 XF_BAD_PARAM；**移位矩阵句柄
 *         悬空/失效返回 `XF_STALE_HANDLE`**（模式视图助手原样透传）。
 * @note **契约**：本层的每次移位求逆都经 `XfMat_Solve` 在**调用方给的矩阵**上
 *       进行，并据此累加报告里的 `factorCalls` / `factorReuse`。若实现绕过这条
 *       路径自行分解，分解复用率指标会恒为 0，而调用方以为自己在复用符号分解
 *       （这类"报告与实际不符"的缺陷只表现为性能回退，极难定位）。
 * @note 挂接的是**引用**：矩阵的分解有效期由调用方保证，销毁或重分解前不得
 *       让本层继续用它。
 * @see XfEigen_BuildShifted(), XfMat_Factorize()
 */
XfStatus XfEigen_AttachFactor(const XfEigen* eigen, XfMat shifted);

/**
 * @brief 求解特征对。[STABLE]
 * @param[in] a     问题矩阵 A（数值须已装配）。
 * @param[in] mass  质量/内积矩阵 B（**可空** = 标准特征问题 A x = λx）。
 * @param[in] eigen 特征求解器句柄。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；Krylov 未达容差返回
 *         `XF_LINALG_NO_CONVERGE`（**这是可诊断的数值结果，不是崩溃**）；实
 *         Schur 无法实化返回 `XF_LINALG_EIGEN_REALITY`；重正交后子空间仍近似
 *         相关返回 `XF_LINALG_EIGEN_BASIS`；移位分解奇异返回
 *         `XF_LINALG_SINGULAR`；**广义问题（`mass != NULL`）返回
 *         `XF_NOT_IMPLEMENTED`**（本层不分解 B ⇒ **不**退化成标准问题；对称
 *         路径 `Eigen.cpp:2297` 与非对称路径 `Eigen.cpp:2102` 同一口径；另有一
 *         条 `kind` 防御分支 `Eigen.cpp:2287`，当前**无实际返回路径**，见文末
 *         失败矩阵块）；**矩阵句柄悬空/失效返回
 *         `XF_STALE_HANDLE`**（模式视图助手原样透传）；非有限值返回 XF_OVERFLOW。
 * @retval XF_LINALG_EIGEN_BASIS 完全重正交后基向量仍近似相关——**调大块宽或
 *         换算法，而不是放宽容差**：这条失败意味着 Krylov 子空间本身已退化，
 *         后续得到的特征对全部不可信。
 * @note **不收敛时仍返回已收敛的那部分特征对**（`converged < requested`）：静力
 *       屈曲与共振分析里"算出 8 阶够用了"是常态，把已算出的结果丢掉才是浪费。
 *       调用方**必须**读 `XfEigen_AskReport` 的 `converged` 而不是只看返回码。
 * @note ⚠ **归一化按欧氏 2-范数**（实现事实）：特征向量一律按**欧氏范数**单位化
 *       （实现 `Eigen.cpp:996-1003`），并做符号规范化（首个最大分量为正 ⇒
 *       逐位可复现）；`massNorm` 回显 vᵀv（单位向量恒为 1）。
 * @note ⚠ **质量归一化（`normalize == 1` ⇒ 按 B-内积正交归一）当前未落地**：
 *       `XfEigenOpts.normalize` **尚未被实现读取**（G10 死选项登记第 4 组：
 *       `thickRestart` / `normalize` / `sigmaRe` / `sigmaIm`）⇒ 本头**不承诺**
 *       按 `normalize` 分支切换归一方式。
 * @warning ⚠ **广义问题（B 非空）当前未落地**：`XfEigen_Solve` 对任何非空 `mass`
 *          返回 `XF_NOT_IMPLEMENTED`（实现：对称路径 `Eigen.cpp:2297`、非对称路径
 *          `Eigen.cpp:2102`）——广义问题需要
 *          **B 的分解**与广义特征值算法，本层**当前没有**这条路径 ⇒ **不**退化成
 *          标准问题（那会给出错误的特征值）。故「B 须可逆且正定」这条前提
 *          **本层当前不检查**（也无从在 `massNorm` 上反映）。
 * @see XfEigen_AskModes(), XfEigen_AskVectors()
 */
XfStatus XfEigen_Solve(XfMat a, XfMat mass, const XfEigen* eigen);

/**
 * @brief 取特征值列表（**零拷贝只读视图**，按谱序升序）。[STABLE]
 * @param[in]  eigen 特征求解器句柄（已 `XfEigen_Solve`）。
 * @param[out] modes  出参特征对数组（**内核只读**；禁止改写；未求解时为 NULL）。
 * @param[out] count 出参个数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 modes；尚未求解时返回
 *         XF_BAD_PARAM 且不写 modes（**不是**空数组——两者语义不同）。
 * @note 视图随求解器释放而失效；调用方若要跨步持有须自行拷贝。
 * @see XfEigen_Solve(), XfEigen_AskReport()
 */
XfStatus XfEigen_AskModes(const XfEigen* eigen, const XfEigenMode** modes, int32_t* count);

/**
 * @brief 取特征向量矩阵（**零拷贝只读视图**，列主序）。[STABLE]
 * @param[in]  eigen   特征求解器句柄（已 `XfEigen_Solve`）。
 * @param[out] realVec 出参实部矩阵（长度 `rows * count`，**列主序**，即
 *                     `vec[row + rows*k]` = 第 k 个特征向量实部；可空）。
 * @param[out] imagVec 出参虚部矩阵（同布局；实问题恒全 0；可空）。
 * @param[out] rows    出参行数（= 矩阵阶数；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不出参；尚未求解时返回
 *         XF_BAD_PARAM 且不出参。
 * @note **列主序不是随意选的**：特征向量在块 Lanczos 中天然按列成组产生，列主序
 *       避免了转置拷贝，也与 `rows * count` 的连续布局配合 BLAS-3 的批量写出。
 * @note 复共轭对只返回**一半**（`realVec`/`imagVec` 的第 k 列，`isComplex == 1`），
 *       另一半由共轭关系隐含给出——存储两半会让内存与写出时间翻倍而无收益。
 * @see XfEigen_AskModes()
 */
XfStatus XfEigen_AskVectors(const XfEigen* eigen, const XfScalar** realVec,
                            const XfScalar** imagVec, int64_t* rows);

/**
 * @brief 取求解报告（收敛数、残差、重正交次数、分解复用率）。[STABLE]
 * @param[in]  eigen  特征求解器句柄。
 * @param[out] report 出参报告（`structSize` 须 == sizeof(XfEigenReport)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 report；尚未求解返回
 *         XF_BAD_PARAM 且不写 report。
 * @note **四项指标各有各的用处，缺一不可**：`converged` 判"够不够"；
 *       `residRel` 判"准不准"（> 1e-6 时频率已经不可信）；`reorthCount` 判
 *       "正交性是否在丢"（持续增长说明 m 或块宽该调了）；`factorReuse /
 *       factorCalls` 判"分解有没有真的复用"（比值 0 说明 §8.3 的复用链路断了）。
 * @note 报告在**每次 `XfEigen_Solve` 后覆盖**，不累加；需要多次运行的对比须由
 *       调用方自行保存。
 * @see XfEigen_Solve()
 */
XfStatus XfEigen_AskReport(const XfEigen* eigen, XfEigenReport* report);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`：除 XF_OVERFLOW 外，一切失败**不写出参**）
 *
 *   入口                        失败状态码                                             出参
 *   ------------------------- ------------------------------------------------- --------
 *   XfEigen_Create            XF_BAD_PARAM / XF_OOM / XF_NOT_IMPLEMENTED        保持原值
 *   XfEigen_BuildShifted      XF_BAD_PARAM / XF_OOM / XF_STALE_HANDLE           保持原值
 *   XfEigen_AttachFactor      XF_BAD_PARAM / XF_STALE_HANDLE                    挂接不变
 *   XfEigen_Solve             XF_BAD_PARAM / XF_LINALG_NO_CONVERGE /            保持原值
 *                             XF_LINALG_EIGEN_REALITY / XF_LINALG_EIGEN_BASIS /
 *                             XF_LINALG_SINGULAR / XF_NOT_IMPLEMENTED /
 *                             XF_STALE_HANDLE / XF_OVERFLOW
 *   XfEigen_AskModes          XF_BAD_PARAM                                      保持原值
 *   XfEigen_AskVectors        XF_BAD_PARAM                                      保持原值
 *   XfEigen_AskReport         XF_BAD_PARAM                                      保持原值
 *   ------------------------- ------------------------------------------------- --------
 *
 *   ⚠ **`XF_NOT_IMPLEMENTED` 的现状**（rev5 补写 · rev7 改清单 · **rev14 全面更新**）：
 *     **六个 kind 全部已落地** —— `XF_EIGEN_LANCZOS_SYM`（单向量 Lanczos）/
 *     `XF_EIGEN_BLOCK_LANCZOS`（块 Lanczos）/ `XF_EIGEN_LOBPCG` / `XF_EIGEN_ARNOLDI` /
 *     `XF_EIGEN_KRYLOV_SCHUR` / `XF_EIGEN_INVERSE_ITER`（后四族由层内接缝
 *     `Linalg/Eigen/EigenAsym.cpp` 承担）⇒ **rev13 及更早「四族恒返
 *     `XF_NOT_IMPLEMENTED`」的清单已作废**；移位求逆族的 `XfEigen_BuildShifted` /
 *     `XfEigen_AttachFactor` 亦已实现。
 *     ⇒ 该码在本层**当前只剩一条实际返回路径**：`XfEigen_Solve` 的**广义问题**
 *     （`mass != NULL`；本层不分解 B ⇒ **不**退化成标准问题）。
 *     ⇒ **矩阵的 `XfEigen_Create` 行仍列该码**：它是防御分支 `default:`
 *     （`Eigen.cpp:2168`）的**契约位**，为**将来新增而尚未落地的 kind** 保留
 *     （该分支当前**不可达**：kind 越界由前置的枚举闸判 `XF_BAD_PARAM`）⇒
 *     **将来新增 kind 时必须把它补回矩阵**，否则调用方漏处理（ADR-0024：未实现
 *     的能力**不伪装成功、也不静默改跑别的算法**；矩阵漏写已存在的状态码 =
 *     契约自相矛盾）。
 *
 *  ⚠ **rev9 补写的两个码**（补写依据 = 实现取数路径的逐条实测，**非**按惯例推断；
 *    **行号已随 W35 批次漂移，rev14 重新锚定**）：
 *  · `XF_STALE_HANDLE` —— **矩阵句柄悬空/失效**。`XfEigen_BuildShifted` /
 *    `XfEigen_AttachFactor` / `XfEigen_Solve` 都经 `XfCsr_PatternView` 取模式
 *    视图，该助手对悬空句柄**原样透传** `XF_STALE_HANDLE`（`Eigen.cpp:1904` /
 *    `:2255` / `:2306`）⇒ 按本表写 `switch` 的调用方必须留这一支（ADR-0028）。
 *  · `XF_NOT_IMPLEMENTED` —— `XfEigen_Solve` 的**两条**路径：①**未落地 kind** 的
 *    防御分支（`Eigen.cpp:2287`；`Create` 已在建求解器时拒之，此处是第二道闸；
 *    **rev14 起该分支已无实际返回路径**，见上块）；②**广义问题**（`mass != NULL`）
 *    —— 本层不分解 B，故不代为求解（对称路径 `Eigen.cpp:2297` 与非对称路径
 *    `Eigen.cpp:2102`，两者同一口径）。
 *
 *  共同纪律：`XF_LINALG_NO_CONVERGE` 是**可诊断的数值结果**（`Sparse.h` 的
 *  @return 已冻结该措辞），不是崩溃——但它仍**不写出参**：已收敛的特征对通过
 *  `XfEigen_AskModes` + 报告里的 `converged` 读取，而不是从失败的求解里取。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_EIGEN_H */