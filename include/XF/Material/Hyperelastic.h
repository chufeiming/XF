/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Hyperelastic.h
 *  模块:   material（L6） / hyperelastic（超弹性本构）
 *  职责:   应变能族注册与求值、应力与切线输出、参数退化的可验证判据
 *          （`txt/XF/07_材料本构设计.md §5`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **超弹性必须是"能量 → 应力 → 切线"的一条派生链，不能各自独立算**：
 *      应力必须是能量的梯度、切线必须是应力的梯度。三者各写一套公式时，
 *      它们之间的微分关系会在高应变（大转动）下失效，表现为"能量平衡在
 *      小变形下过、超弹性单元在大变形下不过"。
 *
 *      **有限变形走 F 而不是小应变 ε**：超弹性的本构是客观的，其自然变量是
 *      右 Cauchy-Green 的函数。把小弹性张量直接喂给超弹性模型在数学上无意义
 *      （它丢掉了转动），在数值上表现为剪切刚度随转动下降。
 *
 *      **不可压不等于删自由度**：删掉压力自由度的等参单元会得到奇异切线，
 *      直解失败。XF 的做法是保留压力并用混合变分法（`ElemKernel.h` 的锁定
 *      消除槽），代价是一个单元内参数、零全局自由度代价。
 *
 *      ** Ogden 等高阶模型默认不开放**：其参数标定在工业界缺乏统一基准，
 *      默认开放会诱导用户拿拟合不出真实行为的参数做分析。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、material/model、math/value
 *  导出:   XfStrainEnergyKind、XfHyperParams、XfHyperState、XfHyperEnergyFn、
 *          XfHyperStressFn、XfHyper_Defaults、XfHyper_Energy、XfHyper_Stress、
 *          XfHyper_Register、XfHyper_Ask
 *  不变量: 应力恒为能量的梯度；切线恒为应力的梯度；不可压模型
 *          `det(F) > XF_MATL_UNIT_1` 才求值；能量对 F 的偏导与应力偏差
 *          不一致即为实现缺陷（由自检槽捕获）
 *  线程:   immutable（参数与注册表只读）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B5：本构契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `185–191`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_MATERIAL_HYPERELASTIC_H
#define XF_MATERIAL_HYPERELASTIC_H

#include "XF/Core/Status.h"
#include "XF/Material/MaterialModel.h"
#include "XF/Math/Value.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 应变能族（**注册表键**；枚举只追加）
typedef enum XfStrainEnergyKind : int {
    XF_HYPER_STVK       = 0,  ///< St. Venant-Kirchhoff（各向同性线性化超弹）
    XF_HYPER_MOONEY     = 1,  ///< Mooney-Rivlin（不可压橡胶首选）
    XF_HYPER_NEO_HOOKEAN = 2, ///< Neo-Hookean（不可压橡胶基线）
    XF_HYPER_ARRUDA     = 3,  ///< Arruda-Boyce（可拉伸 8 项，应变硬化更准）
    XF_HYPER_NEEL       = 4,  ///< Néel（超弹性 + 压敏性，生物软组织）
    XF_HYPER_USER       = 5   ///< 用户应变能（回调）
} XfStrainEnergyKind;

/// 超弹性参数
typedef struct XfHyperParams {
    int32_t             structSize;   ///< **首字段，== sizeof(XfHyperParams)**
    XfStrainEnergyKind  energy;       ///< 应变能族
    double              c1;           ///< 一阶系数（Pa 或无量纲）
    double              c2;           ///< 二阶系数（Pa 或无量纲）
    double              bulk;         ///< 体积模量（SI Pa；不可压时恒 0）
    double              muRed;        ///< 缩减阶数（Ogden 类用；默认 3）
    double              muVec[8];     ///< Ogden 阶次（1..8；非 Ogden 模型忽略）
    int32_t             _pad0;        ///< 显式填充至 8 字节对齐
} XfHyperParams;

/// 超弹性状态（瞬态级：**不存**，每次求值由 F 纯函数重算）
typedef struct XfHyperState {
    double j;              ///< 体积比 det(F)（–；不可压模型恒 ≈ 1）
    double meanLogJ;       ///< 平均对数体积比（数值诊断用）
    int32_t isIncompressible; ///< 1 = 不可压路径（内部加混合稳定项）
    int32_t _pad0;         ///< 显式填充至 8 字节对齐
} XfHyperState;

/**
 * @brief 应变能求值（单位体积能量，SI J/m³）。[STABLE]
 * @param[in]  p   超弹性参数。
 * @param[in]  f   变形梯度（行主序，3×3）。
 * @param[in]  st  超弹性状态（只读）。
 * @param[out] w   出参单位体积应变能。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 w；结果非有限返回
 *         XF_OVERFLOW。
 * @note 能量是本构的**唯一真源**：应力与切线都必须是它的导数。见文件头第一段。
 * @warning `f` 的行列式为负（单元翻折）时返回 XF_BAD_PARAM 而非继续算——
 *          继续算会得到"能量为正"的假结果，把翻折单元伪装成正常单元。
 * @see XfHyperStressFn()
 */
typedef int32_t (*XfHyperEnergyFn)(const XfHyperParams* p, const double f[3][3],
                                   const XfHyperState* st, double* w);

/**
 * @brief 应力与切线求值（**必须与能量同源**）。[STABLE]
 * @param[in]  p      超弹性参数。
 * @param[in]  f      变形梯度（行主序，3×3）。
 * @param[in]  st     超弹性状态（只读）。
 * @param[out] pk1    出参第一 Piola-Kirchhoff 应力（SI Pa；**空间**形式）。
 * @param[out] cmat   出参材料切线 dσ/dε（Voigt 6×6，SI Pa；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 pk1；退化返回 XF_BAD_PARAM。
 * @note 取 PK1 而不是 Cauchy 应力：装配用的是**空间**梯度下的 PK1，
 *       取 Cauchy 应力会在转动项上漏掉 F 的贡献（大变形下偏差可达数十个百分点）。
 * @see XfHyperEnergyFn()
 */
typedef int32_t (*XfHyperStressFn)(const XfHyperParams* p, const double f[3][3],
                                   const XfHyperState* st, double pk1[3][3],
                                   double cmat[6][6]);

/**
 * @brief 填充超弹性参数默认值。[STABLE]
 * @param[out] p 出参参数（structSize 须等于 sizeof(XfHyperParams)）。
 * @return XF_OK；p 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取 St. Venant-Kirchhoff（`c2 = 0`、`bulk` 由 `c1` 推得），
 *       因为它是唯一有解析对照解的可验证基线。
 * @see XfHyper_Energy()
 */
XfStatus XfHyper_Defaults(XfHyperParams* p);

/**
 * @brief 应变能求值（按名分发）。[STABLE]
 * @param[in]  p  超弹性参数。
 * @param[in]  f  变形梯度（行主序，3×3）。
 * @param[in]  st 超弹性状态（可空；内部按 F 现构造）。
 * @param[out] w  出参单位体积应变能（SI J/m³）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 w；未注册返回
 *         XF_NOT_IMPLEMENTED（MILD，可换能族重试）。
 * @see XfHyper_Ask()
 */
XfStatus XfHyper_Energy(const XfHyperParams* p, const double f[3][3],
                        const XfHyperState* st, double* w);

/**
 * @brief 应力与切线求值（按名分发）。[STABLE]
 * @param[in]  p    超弹性参数。
 * @param[in]  f    变形梯度（行主序，3×3）。
 * @param[in]  st   超弹性状态（可空）。
 * @param[out] pk1  出参 PK1 应力（SI Pa）。
 * @param[out] cmat 出参材料切线（Voigt 6×6，SI Pa；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 pk1；未注册返回
 *         XF_NOT_IMPLEMENTED（MILD）。
 * @note 单元层调用它而不是分别调能量与应力：一次调用内三者同源，杜绝漂移。
 * @see XfHyper_Stress()
 */
XfStatus XfHyper_Stress(const XfHyperParams* p, const double f[3][3],
                        const XfHyperState* st, double pk1[3][3],
                        double cmat[6][6]);

/**
 * @brief 注册应变能族（进程级，一次性）。[STABLE]
 * @param[in] kind   应变能族。
 * @param[in] energy 能量求值（**必填**）。
 * @param[in] stress 应力与切线（可空 ⇒ 内部按能量数值微分）。
 * @return XF_OK；参数非法或同族重复注册返回 XF_BAD_PARAM。
 * @note 省略应力槽时走数值微分，切线精度约 1e-6 —— 可用于探索，
 *       **不可用于生产分析**。
 * @see XfHyper_Ask()
 */
XfStatus XfHyper_Register(XfStrainEnergyKind kind, XfHyperEnergyFn energy,
                          XfHyperStressFn stress);

/**
 * @brief 取应变能族实现（**只读视图**）。[STABLE]
 * @param[in]  kind   应变能族。
 * @param[out] energy 出参能量求值函数。
 * @param[out] stress 出参应力求值函数（可空；未提供时为 NULL）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；未注册返回 XF_NOT_IMPLEMENTED
 *         （MILD）且不写出参。
 * @see XfHyper_Register()
 */
XfStatus XfHyper_Ask(XfStrainEnergyKind kind, XfHyperEnergyFn* energy,
                     XfHyperStressFn* stress);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                           出参
 *   ------------------ ----------------------------------------------- --------------------
   XfHyper_Defaults     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfHyper_Energy       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfHyper_Stress       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfHyper_Register     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfHyper_Ask          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
 *   ------------------ ----------------------------------------------- --------------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
 *     XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MATERIAL_HYPERELASTIC_H */