/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Plasticity.h
 *  模块:   material（L6） / plasticity（屈服面·流动法则·硬化·返回映射）
 *  职责:   屈服面族注册与求值、流动法则、硬化模型、返回映射算法的选择契约
 *          （`txt/XF/07_材料本构设计.md §3 §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **屈服面与流动法则分表而不是合成一族**：J2 的等向硬化、Hill48 的
 *      各向异性硬化、Gurson 的孔隙率演化共用同一套返回映射骨架，只有"标量
 *      等效量怎么来"不同。合成一族会让每个新屈服面都复制一遍返回映射，
 *      而复制出来的版本必然各自漂移。
 *
 *      **返回映射默认隐式（Backward Euler）而不是显式**：显式返回映射在
 *      塑性硬化显著时**不等价于任何一致的率积分**——它的结果依赖切分步长。
 *      但显式路径在**软化/损伤**段是唯一可用的（隐式在负刚度上无解），
 *      故本层把它保留为显式选项并要求调用方显式选择。
 *
 *      **硬化变量必须单调**：等向硬化变量减小、损伤变量回升在物理上无意义，
 *      会在重载路径上产生"载荷-位移曲线出现负刚度却仍有能量"的假失稳。
 *      本层在校验入口把该性质做成可验证谓词（`XF_MATL_STATE_INVALID`）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、material/model
 *  导出:   XfYieldKind、XfFlowRule、XfHardeningKind、XfReturnKind、
 *          XfPlasticParams、XfPlasticState、XfPlasticYieldFn、
 *          XfPlasticFlowFn、XfPlasticHardenFn、XfPlastic_Defaults、
 *          XfPlastic_Yield、XfPlastic_ReturnMap、XfPlastic_Register、
 *          XfPlastic_Ask
 *  不变量: 屈服函数在弹性域恒 ≤ 0；塑性应变累计量单调不减；返回映射后
 *          屈服函数值 ≤ 数值容差；硬化变量单调不减
 *  线程:   immutable（参数与注册表只读）；求值无共享状态
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B5：本构契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `239–245`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_MATERIAL_PLASTICITY_H
#define XF_MATERIAL_PLASTICITY_H

#include "XF/Core/Status.h"
#include "XF/Material/MaterialModel.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 屈服面族（**注册表键**；枚举只追加，不改值）
typedef enum XfYieldKind : int {
    XF_YIELD_J2         = 0,  ///< von Mises（各向同性，σ_eq 比屈服应力）
    XF_YIELD_TRESCA     = 1,  ///< 最大剪应力（主应力排序，角点 ⇒ 不光滑）
    XF_YIELD_HILL48     = 2,  ///< Hill48（各向异性二次型）
    XF_YIELD_HILL49     = 3,  ///< Hill49（含压力敏感项，适合岩土）
    XF_YIELD_MOHRCOLUMB = 4,  ///< Mohr-Coulomb（摩擦型，锥面 + 张拉截断）
    XF_YIELD_DRUCKER_PRAGER = 5, ///< 广义剪切强度（岩土常用，Hill49 退化形）
    XF_YIELD_GURSON      = 6,  ///< Gurson（孔隙率，延性断裂）
    XF_YIELD_JOHNSON_COOK = 7, ///< Johnson-Cook（率相关 + 热软化，显式冲击）
    XF_YIELD_USER        = 8   ///< 用户屈服面（vtable 回调）
} XfYieldKind;

/// 流动法则（关联 / 非关联；岩土与摩擦几乎都用非关联）
typedef enum XfFlowRule : int {
    XF_FLOW_ASSOCIATED   = 0,  ///< 关联流动（塑性位能一致 ⇒ 数值更稳）
    XF_FLOW_NONASSOC     = 1,  ///< 非关联（带剪胀角；岩土必需）
    XF_FLOW_USER         = 2   ///< 用户流动法则（回调）
} XfFlowRule;

/// 硬化模型
typedef enum XfHardeningKind : int {
    XF_HARD_NONE       = 0,  ///< 理想塑性（屈服面不移动）
    XF_HARD_ISOTROPIC  = 1,  ///< 各向同性硬化（屈服面等向膨胀）
    XF_HARD_KINEMATIC  = 2,  ///< 运动硬化（背应力；Bauschinger 效应）
    XF_HARD_COMBINED   = 3   ///< 随动 + 各向同性（工业塑性默认）
} XfHardeningKind;

/// 返回映射算法（**显式只在软化/损伤段可用**，见文件头第二段）
typedef enum XfReturnKind : int {
    XF_RETURN_BACKWARD_EULER = 0, ///< 隐式（**默认**；率无关，一致）
    XF_RETURN_FORWARD_EXPLICIT = 1, ///< 显式（软化/损伤段唯一可用；步长相关）
    XF_RETURN_USER              = 2  ///< 用户返回映射（回调）
} XfReturnKind;

/// 塑性参数（**宿主填入的结构化参数**）
typedef struct XfPlasticParams {
    int32_t        structSize;      ///< **首字段，必须 == sizeof(XfPlasticParams)**
    XfYieldKind    yield;           ///< 屈服面族
    XfFlowRule     flow;            ///< 流动法则
    XfHardeningKind hardening;      ///< 硬化模型
    XfReturnKind   ret;             ///< 返回映射算法
    double         sigmaY;          ///< 初始屈服应力（SI Pa）
    double         kHard;           ///< 各向同性硬化模量（SI Pa）
    double         gammaHard;       ///< 指数硬化系数（–）
    double         betaBack;        ///< 背应力比例因子（0..1；0 = 纯随动）
    double         nHard;           ///< 应变率敏感指数（–；0 = 率无关）
    double         dotRefStrain;    ///< 参考应变率 1/s（率相关用）
    double         meltTemp;        ///< 参考温度（SI K；热软化用）
    double         _pad0;           ///< 显式填充至 8 字节对齐
} XfPlasticParams;

/// 塑性状态（**步级**；分量顺序与材料卡一致，改动即破坏历史结果可比性）
typedef struct XfPlasticState {
    double eqPlasticStrain;   ///< 等效塑性应变（–；单调不减）
    double backStress[6];     ///< 背应力（Voigt 6 分量，SI Pa）
    double hardeningStress;   ///< 当前屈服应力（SI Pa；单调不减）
    double damageLike;        ///< 退化/软化程度（0..1；仅软化模型使用）
} XfPlasticState;

/**
 * @brief 屈服面求值（返回**屈服函数值**，单位 SI Pa）。[STABLE]
 * @param[in]  p    塑性参数。
 * @param[in]  sig  试探应力（Voigt 6 分量，SI Pa）。
 * @param[in]  st   塑性状态（只读）。
 * @param[out] fy   出参屈服函数值（≤0 表示在屈服面内/上）。
 * @param[out] grad 出参屈服函数梯度（对 6 个应力分量的偏导，长度 ≥ 6）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note **正值表示已屈服**，符号约定是流动法则与返回映射的前提，
 *       错号会让"塑性"变成"卸载"。
 * @warning 角点型屈服面（Tresca/Mohr-Coulomb）不光滑，梯度在角点不唯一；
 *          实现须返回锥形域内的任意一个合法梯度并在文档中说明取值规则。
 * @see XfPlasticFlowFn()
 */
typedef int32_t (*XfPlasticYieldFn)(const XfPlasticParams* p,
                                    const double sig[6],
                                    const XfPlasticState* st, double* fy,
                                    double grad[6]);

/**
 * @brief 流动法则（塑性流动方向）。[STABLE]
 * @param[in]  p     塑性参数。
 * @param[in]  sig   试探应力（Voigt 6 分量，SI Pa）。
 * @param[in]  st    塑性状态（只读）。
 * @param[in]  grad  屈服梯度（屈服面求值给出）。
 * @param[out] dfdy  出参流动方向（Voigt 6 分量，无量纲）。
 * @param[in,out] stio 出参状态（就地推进硬化变量；失败时不得改动）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note **状态推进必须是"要么全成功要么不动"**：部分推进会让牛顿回滚后
 *       硬化变量残留，表现为"同一模型重跑结果不同"的确定性破坏。
 * @see XfPlasticYieldFn()
 */
typedef int32_t (*XfPlasticFlowFn)(const XfPlasticParams* p, const double sig[6],
                                   const XfPlasticState* st,
                                   const double grad[6], double dfdy[6],
                                   XfPlasticState* stio);

/**
 * @brief 硬化律（屈服面/背应力随塑性应变推进）。[STABLE]
 * @param[in]  p      塑性参数。
 * @param[in]  dEq    本增量等效塑性应变增量（–；≥0）。
 * @param[in,out] st  状态（就地推进；单调性由本层校验）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；硬化量将下降返回
 *         `XF_MATL_STATE_INVALID` 且不改状态。
 * @note 单调性校验是本层的**可验证不变量**：违反即报数据不变量破坏，
 *       而不是继续算出一个"有塑性耗散却卸下屈服面"的假结果。
 * @see XfPlastic_Flow()
 */
typedef int32_t (*XfPlasticHardenFn)(const XfPlasticParams* p, double dEq,
                                     XfPlasticState* st);

/**
 * @brief 填充塑性参数默认值。[STABLE]
 * @param[out] p 出参参数（structSize 须等于 sizeof(XfPlasticParams)）。
 * @return XF_OK；p 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取 von Mises + 关联流动 + 随动/各向同性混合硬化 + 隐式返回映射。
 *       这组默认是**工业塑性分析的主流**，不是"最简单"的选择。
 * @see XfPlastic_Yield()
 */
XfStatus XfPlastic_Defaults(XfPlasticParams* p);

/**
 * @brief 屈服面求值（**按名分发到已注册屈服面**）。[STABLE]
 * @param[in]  p    塑性参数。
 * @param[in]  sig  试探应力（Voigt 6 分量，SI Pa）。
 * @param[in]  st   塑性状态（只读）。
 * @param[out] fy   出参屈服函数值（SI Pa）。
 * @param[out] grad 出参屈服梯度（长度 ≥ 6，可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；屈服面未注册返回
 *         XF_NOT_IMPLEMENTED（MILD，可换屈服面重试）。
 * @see XfPlastic_Ask()
 */
XfStatus XfPlastic_Yield(const XfPlasticParams* p, const double sig[6],
                         const XfPlasticState* st, double* fy, double grad[6]);

/**
 * @brief 塑性返回映射（试探应力 → 弹塑性一致应力 + 新状态）。[STABLE]
 * @param[in]  p       塑性参数。
 * @param[in]  sigTr   试探应力（Voigt 6 分量，SI Pa，只读）。
 * @param[in]  cElastic 弹性切线（Voigt 6×6，SI Pa，只读；显式路径需要它反算塑性）。
 * @param[in,out] st  塑性状态（失败时**不得改动**）。
 * @param[out] sigOut 出参一致应力（Voigt 6 分量，SI Pa）。
 * @param[out] cTangent 出参一致切线（Voigt 6×6，SI Pa；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；返回映射不收敛返回
 *         XF_MATL_YIELD；状态将非单调返回 XF_MATL_STATE_INVALID。
 * @note **失败时状态与出参一律不动**：牛顿法靠"什么都没变"来回滚整个增量。
 * @warning 显式返回映射的结果**依赖载荷切分**，用它做静力分析会让同一模型
 *          在不同增量划分下给出不同结果。
 * @see XfPlastic_Defaults()
 */
XfStatus XfPlastic_ReturnMap(const XfPlasticParams* p, const double sigTr[6],
                             const double cElastic[6][6],
                             XfPlasticState* st, double sigOut[6],
                             double cTangent[6][6]);

/**
 * @brief 注册屈服面族（进程级，一次性）。[STABLE]
 * @param[in] kind   屈服面族。
 * @param[in] yield 屈服面求值函数。
 * @param[in] flow  流动法则（可空 ⇒ 统一用关联流动）。
 * @param[in] harden 硬化律（可空 ⇒ 各向同性线性硬化）。
 * @return XF_OK；参数非法或同族重复注册返回 XF_BAD_PARAM。
 * @note 必须在求解开始前完成。同族重复被拒而非覆盖，理由同
 *       `XfMatl_Register`。
 * @see XfPlastic_Ask()
 */
XfStatus XfPlastic_Register(XfYieldKind kind, XfPlasticYieldFn yield,
                            XfPlasticFlowFn flow, XfPlasticHardenFn harden);

/**
 * @brief 取屈服面族实现（**只读视图**）。[STABLE]
 * @param[in]  kind  屈服面族。
 * @param[out] yield 出参屈服面求值函数。
 * @param[out] flow  出参流动法则（可空；未提供时为 NULL）。
 * @param[out] harden 出参硬化律（可空；未提供时为 NULL）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；未注册返回 XF_NOT_IMPLEMENTED
 *         （MILD）且不写出参。
 * @see XfPlastic_Register()
 */
XfStatus XfPlastic_Ask(XfYieldKind kind, XfPlasticYieldFn* yield,
                       XfPlasticFlowFn* flow, XfPlasticHardenFn* harden);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                                                                   出参
 *   ------------------ --------------------------------------------------------------------------------------- --------
   XfPlastic_Defaults   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                         保持原值
   XfPlastic_Yield      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                         保持原值
   XfPlastic_ReturnMap  XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATL_STATE_INVALID / XF_MATL_YIELD 保持原值
   XfPlastic_Register   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                         保持原值
   XfPlastic_Ask        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                         保持原值
 *   ------------------ --------------------------------------------------------------------------------------- --------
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

#endif /* XF_MATERIAL_PLASTICITY_H */