/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Viscoelastic.h
 *  模块:   material（L6） / viscoelastic（粘弹性本构）
 *  职责:   粘弹模型族注册、内部变量推进、储能/耗能分离与长期模量
 *          （`txt/XF/07_材料本构设计.md §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **粘弹性必须是历史级状态**（`MaterialModel.h` 的持久化第三级）：
 *      Maxwell 臂的内部变量要跨分析步存活，统一按步级存会在步末被复位，
 *      结果是"每步都像新橡胶"——蠕变完全失效而计算不报任何错。
 *
 *      **Prony 级数固定为 8 项**：标定数据通常给到 5–8 项，再多是过拟合。
 *      固定级数让状态布局在编译期确定（状态平面数组可静态分配），
 *      也让"两套结果的内部变量可逐位比较"成为可能。
 *
 *      **长期模量必须与实测对账**：粘弹最常见的验收口径是"储能模量曲线
 *      与 DMA 数据对比"。故本层把长期/短期模量作为一等出参，而不是让调用方
 *      从参数里自己反推。
 *
 *      **蠕变（时间硬化）与松弛（时间无关的粘弹）分开建模**：把两者塞进
 *      同一模型会让"等时"与"等应变率"两条试验互相矛盾。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、material/model
 *  导出:   XfViscoKind、XfViscoTerm、XfViscoParams、XfViscoState、
 *          XfViscoUpdateFn、XfVisco_Defaults、XfVisco_Update、XfVisco_Modulus、
 *          XfVisco_Register、XfVisco_Ask
 *  不变量: Prony 权重之和恒为 1（完全松弛路径）；各松弛时间单调递增；
 *          内部变量在等时保持路径下单调不减；储能模量随频率非减
 *  线程:   immutable（参数与注册表只读）；历史状态由求解编排独占写
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B5：本构契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `171–177`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_MATERIAL_VISCOELASTIC_H
#define XF_MATERIAL_VISCOELASTIC_H

#include "XF/Core/Status.h"
#include "XF/Material/MaterialModel.h"

#ifdef __cplusplus
extern "C" {
#endif

/// Prony 级数（**固定 8 项**：标定数据通常到 5–8 项，再多是过拟合）
#define XF_VISCO_PRONY_MAX 8

/// 粘弹模型族（**注册表键**）
typedef enum XfViscoKind : int {
    XF_VISCO_MAXWELL    = 0,  ///< 单臂 Maxwell（最简；可用性差但可解析验证）
    XF_VISCO_GN         = 1,  ///< 广义 Maxwell（Prony 系；**默认**）
    XF_VISCO_PRONY_SERIES = 2, ///< Prony 级数（与 GN 同构，显式写出）
    XF_VISCO_BURGERS    = 3,  ///< 弹簧 + Kelvin 体（蠕变有瞬时弹性 + 延迟）
    XF_VISCO_POTTS      = 4,  ///< 分数导（Poynting-Thomson；宽频标定）
    XF_VISCO_USER       = 5   ///< 用户粘弹（回调）
} XfViscoKind;

/// 单个 Prony 臂（**两参数模型**：松弛时间 + 权重）
typedef struct XfViscoTerm {
    double tau;    ///< 松弛时间（SI s；**必须严格递增**）
    double weight; ///< 归一化权重（无量纲；各项之和 = 1）
} XfViscoTerm;

/// 粘弹性参数
typedef struct XfViscoParams {
    int32_t     structSize;   ///< **首字段，必须 == sizeof(XfViscoParams)**
    XfViscoKind kind;         ///< 模型族
    double      eInf;         ///< 长期模量（SI Pa；蠕变终值）
    double      e0;           ///< 瞬时模量（SI Pa；t=0⁻ 刚度）
    int32_t     termNums;     ///< 有效臂数（1..XF_VISCO_PRONY_MAX）
    int32_t     _pad0;        ///< 显式填充至 8 字节对齐
    XfViscoTerm term[XF_VISCO_PRONY_MAX]; ///< 各臂参数
} XfViscoParams;

/// 粘弹性内部变量（**历史级**：跨分析步存活，见文件头第一段）
typedef struct XfViscoState {
    double q[XF_VISCO_PRONY_MAX]; ///< 各臂内部变量（应力贡献，SI Pa）
    int32_t aged;                 ///< 已老化步数（诊断用）
    int32_t _pad0;                ///< 显式填充至 8 字节对齐
} XfViscoState;

/**
 * @brief 内部变量推进（**每个时间增量调用一次**）。[STABLE]
 * @param[in]  p    粘弹参数。
 * @param[in]  rate 应变率（Voigt 6 分量，1/s；**必须与求值同源**）。
 * @param[in]  dt   时间增量（SI s；> 0）。
 * @param[in,out] st 内部变量（就地推进）。
 * @param[out] sigV 出参粘弹应力贡献（Voigt 6 分量，SI Pa）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参、不改状态；时间增量
 *         非正返回 XF_BAD_PARAM。
 * @note **推进与应力必须同源**：分开算会让粘弹应力不再是有界记忆核，
 *       表现为"高频下刚度无限大"的非物理结果。
 * @warning 增量过大会让一阶指数积分**隐式地变粗**：XF 用解析指数更新
 *          （`q ← q·e^(−dt/τ) + …`），步长敏感性低于显式欧拉但非零。
 * @see XfVisco_Update()
 */
typedef int32_t (*XfViscoUpdateFn)(const XfViscoParams* p, const double rate[6],
                                   double dt, XfViscoState* st,
                                   double sigV[6]);

/**
 * @brief 填充粘弹性参数默认值。[STABLE]
 * @param[out] p 出参参数（structSize 须等于 sizeof(XfViscoParams)）。
 * @return XF_OK；p 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取广义 Maxwell、单臂（τ = 1 s、权重 = 0.5），因为它有解析对照解，
 *       可用于验证整个粘弹装配路径。
 * @see XfVisco_Update()
 */
XfStatus XfVisco_Defaults(XfViscoParams* p);

/**
 * @brief 推进内部变量并取粘弹应力（按名分发）。[STABLE]
 * @param[in]  p    粘弹参数。
 * @param[in]  rate 应变率（Voigt 6 分量，1/s）。
 * @param[in]  dt   时间增量（SI s；> 0）。
 * @param[in,out] st 内部变量（就地推进）。
 * @param[out] sigV 出参粘弹应力贡献（Voigt 6 分量，SI Pa）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参、不改状态；未注册返回
 *         XF_NOT_IMPLEMENTED（MILD）。
 * @see XfVisco_Ask()
 */
XfStatus XfVisco_Update(const XfViscoParams* p, const double rate[6], double dt,
                        XfViscoState* st, double sigV[6]);

/**
 * @brief 取模量谱（**与 DMA 实测对账的入口**）。[STABLE]
 * @param[in]  p     粘弹参数。
 * @param[in]  freq  频率（Hz；> 0）。
 * @param[out] eStore 出参储能模量（SI Pa）。
 * @param[out] eLoss  出参损耗模量（SI Pa）。
 * @return XF_OK；参数非法或频率非正返回 XF_BAD_PARAM 且不写出参。
 * @note 这是**验收口径而非求解入口**：用户拿它与动态力学分析仪的数据逐点
 *       对比，才能确认 Prony 级数标定可信。
 * @see XfVisco_Defaults()
 */
XfStatus XfVisco_Modulus(const XfViscoParams* p, double freq, double* eStore,
                         double* eLoss);

/**
 * @brief 注册粘弹模型族（进程级，一次性）。[STABLE]
 * @param[in] kind   模型族。
 * @param[in] update 内部变量推进函数（**必填**）。
 * @return XF_OK；参数非法或同族重复注册返回 XF_BAD_PARAM。
 * @note 必须在求解开始前完成。同族重复被拒而非覆盖（理由同
 *       `XfMatl_Register`）。
 * @see XfVisco_Ask()
 */
XfStatus XfVisco_Register(XfViscoKind kind, XfViscoUpdateFn update);

/**
 * @brief 取粘弹模型族实现（**只读视图**）。[STABLE]
 * @param[in]  kind   模型族。
 * @param[out] update 出参推进函数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；未注册返回 XF_NOT_IMPLEMENTED
 *         （MILD）且不写 update。
 * @see XfVisco_Register()
 */
XfStatus XfVisco_Ask(XfViscoKind kind, XfViscoUpdateFn* update);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                           出参
 *   ------------------ ----------------------------------------------- --------------------
   XfVisco_Defaults     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfVisco_Update       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfVisco_Modulus      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfVisco_Register     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfVisco_Ask          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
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

#endif /* XF_MATERIAL_VISCOELASTIC_H */