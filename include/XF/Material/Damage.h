/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Damage.h
 *  模块:   material（L6） / damage（损伤与断裂本构）
 *  职责:   损伤变量族注册、有效应力退化、能量型损伤判据与损伤演化
 *          （`txt/XF/07_材料本构设计.md §7`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **损伤必须单调不回跳**：损伤变量 D 的物理意义是"已失效比例"，
 *      它只能增不能减。单调性违规在有限元里有一个特别恶劣的表现：负刚度
 *      软化段下，非单调损伤会让牛顿迭代沿着"损伤回退"的方向收敛，
 *      得到**能量凭空增加**的结果——载荷-位移曲线出现负功上升段。
 *
 *      **退化不归零**：D ∈ (0, 1]，取 D = 1 会让切线奇异、直解失败。
 *      XF 用 D_max = 1 − 1e−6 并把"接近完全失效"转成**单元失效**标记，
 *      由上层做删除而非由本构做除零。
 *
 *      **能量型损伤需要历史状态**：能量判据要累加历史耗散，故它是历史级；
 *      而名义应力型的损伤若用单调阈值形式则可退化为瞬态级（无状态）。
 *      这个区分直接决定状态内存（见 `MaterialModel.h` 文件头第一段）。
 *
 *      **内聚（cohesive）面损伤放在本层而不是另起一层**：它与体损伤共用
 *      退化代数与单调性校验，分开会得到两套不一致的损伤语义。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、material/model
 *  导出:   XfDamageKind、XfDamageDriveKind、XfDamageParams、XfDamageState、
 *          XfDamageDriveFn、XfDamageEvolveFn、XfDamage_Defaults、
 *          XfDamage_Drive、XfDamage_Evolve、XfDamage_Register、XfDamage_Ask
 *  不变量: 0 < D ≤ Xf_DAMAGE_D_MAX；单调不减；退化后刚度恒为正；
 *          耗散能恒 ≥ 0 且单调不减
 *  线程:   immutable（参数与注册表只读）；状态由求解编排独占写
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B5：本构契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `196–202`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_MATERIAL_DAMAGE_H
#define XF_MATERIAL_DAMAGE_H

#include "XF/Core/Status.h"
#include "XF/Material/MaterialModel.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 退化上限（**不得取 1**：否则切线奇异、直解失败）
#define XF_DAMAGE_D_MAX 0.999999

/// 损伤变量族（**注册表键**）
typedef enum XfDamageKind : int {
    XF_DAMAGE_SCALAR_ISOTROPIC = 0, ///< 各向同性标量损伤（最常用）
    XF_DAMAGE_TENSOR_KRON       = 1, ///< Kronecker 型张量损伤（主拉应变驱动）
    XF_DAMAGE_MULTIAXIAL         = 2,  ///< 多轴（等效拉应力 + 交互）
    XF_DAMAGE_J2_PLASTIC         = 3,  ///< 与塑性耦合（Gurson 型孔隙率）
    XF_DAMAGE_COHESIVE           = 4,  ///< 内聚面损伤（牵引-分离 law）
    XF_DAMAGE_USER               = 5   ///< 用户损伤（回调）
} XfDamageKind;

/// 损伤驱动量（**决定判据形式与历史需求**）
typedef enum XfDamageDriveKind : int {
    XF_DAMAGE_DRIVE_STRESS = 0,  ///< 名义/有效应力阈值（应力型；瞬态级）
    XF_DAMAGE_DRIVE_ENERGY = 1,  ///< 历史耗散能阈值（能量型；**历史级**）
    XF_DAMAGE_DRIVE_STRAIN = 2,  ///< 等效拉应变阈值（准脆；瞬态级）
    XF_DAMAGE_DRIVE_TRACTION = 3 ///< 界面牵引（内聚；瞬态级）
} XfDamageDriveKind;

/// 损伤参数
typedef struct XfDamageParams {
    int32_t           structSize;   ///< **首字段，必须 == sizeof(XfDamageParams)**
    XfDamageKind      kind;         ///< 损伤族
    XfDamageDriveKind drive;        ///< 驱动量类型
    double            threshold;    ///< 起裂阈值（按 drive 决定量纲）
    double            softening;    ///< 软化模量（SI Pa 或 J/m³；正数）
    double            fractureEn;   ///< 断裂能（SI J/m²；内聚必填）
    double            dMax;         ///< 退化上限（0 < dMax ≤ XF_DAMAGE_D_MAX）
    int32_t           _pad0;        ///< 显式填充至 8 字节对齐
} XfDamageParams;

/// 损伤状态（**按驱动量分持久化级别**，见文件头第三段）
typedef struct XfDamageState {
    double d;          ///< 损伤变量（0..dMax；单调不减）
    double wOut;       ///< 累计耗散（SI J/m³ 或 J/m²；单调不减）
    double dPrev;      ///< 上一增量末的损伤（回滚用）
    int32_t failed;    ///< 1 = 本点已达退化上限（上层可删除该单元）
    int32_t _pad0;     ///< 显式填充至 8 字节对齐
} XfDamageState;

/**
 * @brief 损伤驱动量求值。**[STABLE]**
 * @param[in]  p  损伤参数。
 * @param[in]  pt 求值点。
 * @param[in]  sig 应力（Voigt 6 分量，SI Pa）。
 * @param[in]  st  损伤状态（只读）。
 * @param[out] drive 出参驱动量（量纲按 `p->drive`；**不做任何演化**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 drive。
 * @note 与演化分离，使"驱动量公式"可单独被单测覆盖（这是损伤里最容易写错
 *       的一步：把等效应力和等效应变混用会让结果偏保守或偏危险）。
 * @see XfDamageEvolveFn()
 */
typedef int32_t (*XfDamageDriveFn)(const XfDamageParams* p,
                                   const XfMatlPoint* pt, const double sig[6],
                                   const XfDamageState* st, double* drive);

/**
 * @brief 损伤演化（**必须单调不减**）。**[STABLE]**
 * @param[in]     p     损伤参数。
 * @param[in]     drive 驱动量（由驱动量求值给出）。
 * @param[in]     dt    时间增量（SI s；能量型必填，其余可忽略）。
 * @param[in,out] st    损伤状态（就地演化）。
 * @param[out]    eff   出参退化系数（刚度缩放：1 − d；恒 ∈ [1−dMax, 1]）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参、不改状态；
 *         演化将使损伤下降返回 `XF_MATL_STATE_INVALID` 且不改状态。
 * @note 单调性是本层的**硬失败条件**而不是警告：违反它的结果会出现能量
 *       凭空增加，事后无法从结果文件里看出来。
 * @see XfDamage_Evolve()
 */
typedef int32_t (*XfDamageEvolveFn)(const XfDamageParams* p, double drive,
                                    double dt, XfDamageState* st, double* eff);

/**
 * @brief 填充损伤参数默认值。[STABLE]
 * @param[out] p 出参参数（structSize 须等于 sizeof(XfDamageParams)）。
 * @return XF_OK；p 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取各向同性标量 + 能量驱动（历史级），因为它对金属与复合材料的
 *       适用面最广。
 * @see XfDamage_Drive()
 */
XfStatus XfDamage_Defaults(XfDamageParams* p);

/**
 * @brief 损伤驱动量求值（按名分发）。[STABLE]
 * @param[in]  p     损伤参数。
 * @param[in]  pt    求值点。
 * @param[in]  sig   应力（Voigt 6 分量，SI Pa）。
 * @param[in]  st    损伤状态（只读）。
 * @param[out] drive 出参驱动量。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 drive；未注册返回
 *         XF_NOT_IMPLEMENTED（MILD）。
 * @see XfDamage_Ask()
 */
XfStatus XfDamage_Drive(const XfDamageParams* p, const XfMatlPoint* pt,
                        const double sig[6], const XfDamageState* st,
                        double* drive);

/**
 * @brief 损伤演化（按名分发）。[STABLE]
 * @param[in]     p     损伤参数。
 * @param[in]     drive 驱动量。
 * @param[in]     dt    时间增量（SI s；能量驱动必填）。
 * @param[in,out] st    损伤状态（就地演化）。
 * @param[out]    eff   出参退化系数（1 − d）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参、不改状态；
 *         单调性违规返回 `XF_MATL_STATE_INVALID`。
 * @note 单元层在求应力**之后**调用本入口：本构用未退化刚度求应力，
 *       再按损伤退化后续步——顺序反过来会得到"损伤先发生、应力后算"，
 *       能量平衡随即失衡。
 * @see XfDamage_Drive()
 */
XfStatus XfDamage_Evolve(const XfDamageParams* p, double drive, double dt,
                         XfDamageState* st, double* eff);

/**
 * @brief 注册损伤族（进程级，一次性）。[STABLE]
 * @param[in] kind  损伤族。
 * @param[in] drive 驱动量求值（**必填**）。
 * @param[in] evolve 损伤演化（可空 ⇒ 由默认单调阈值形式给出）。
 * @return XF_OK；参数非法或同族重复注册返回 XF_BAD_PARAM。
 * @see XfDamage_Ask()
 */
XfStatus XfDamage_Register(XfDamageKind kind, XfDamageDriveFn drive,
                           XfDamageEvolveFn evolve);

/**
 * @brief 取损伤族实现（**只读视图**）。[STABLE]
 * @param[in]  kind   损伤族。
 * @param[out] drive  出参驱动量求值函数。
 * @param[out] evolve 出参演化函数（可空；未提供时为 NULL）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；未注册返回 XF_NOT_IMPLEMENTED
 *         （MILD）且不写出参。
 * @see XfDamage_Register()
 */
XfStatus XfDamage_Ask(XfDamageKind kind, XfDamageDriveFn* drive,
                      XfDamageEvolveFn* evolve);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                                                   出参
 *   ------------------ ----------------------------------------------------------------------- --------------------
   XfDamage_Defaults    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                         保持原值
   XfDamage_Drive       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                         保持原值
   XfDamage_Evolve      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATL_STATE_INVALID 保持原值
   XfDamage_Register    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                         保持原值
   XfDamage_Ask         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                         保持原值
 *   ------------------ ----------------------------------------------------------------------- --------------------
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

#endif /* XF_MATERIAL_DAMAGE_H */