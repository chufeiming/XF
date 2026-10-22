/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Boundary.h
 *  模块:   field（L4） / boundary（边界条件与场交换）
 *  职责:   Neumann/Dirichlet/Robin/周期对称/远场的定义与施加
 *          （`txt/XF/05_网格与离散化设计.md §6`、`txt/XF/11_热传导与流体求解设计.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **边界条件在模式建立前施加，而不是求解前**：自由度映射与矩阵模式都要
 *      知道哪些自由度被消去。求解前再删行会让已建立的排序与符号分解作废，
 *      这是"第一次求解快、第二次慢一个数量级"的常见原因。
 *
 *      **Dirichlet 的值可以来自另一个场（耦合）**：这让"热-结构"的温度边界
 *      直接复用上一场的解，而不必先物化成文件。
 *
 *      **周期/对称不是一类边界而是一类约束变换**：它建立两个面集之间的
 *      自由度映射，落在 `Form/Constraint.h` 的 MPC 族。本头给出的是**变换
 *      描述**，具体施加经约束层——两处各做一半会让对称条件被施加两次。
 *
 *      **Robin 条件必须给出对流系数而不是只给通量**：只给通量时传热系数
 *       的物理含义被跳过，用户无从判断这个边界代表对流还是辐射。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、mesh/data,
 *          field/data
 *  导出:   XfBoundaryKind、XfBoundarySymKind、XfBoundaryFieldRef、
 *          XfBoundarySpec、XfBoundary_Create、XfBoundary_Add、
 *          XfBoundary_AskSpec、XfBoundary_Symmetry、XfBoundary_Destroy
 *  不变量: 同一自由度不得被两个 Dirichlet 条目同时约束；对称变换的映射是
 *          双射（否则矩阵少秩）；Robin 的传热系数为正
 *  线程:   边界集 immutable（建立后只读）；施加在编排期单线程完成
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：场与边界契约）
 *      2026-10-20  rev2  G15 契约对账（裁定 165 批 1D）：失败矩阵块补列散文已
 *                          承诺的码（`XfBoundary_Create` 补 `XF_OOM`）
 *                          · 码列随补列变宽并按样板重排（表头/分隔线/数据行/续行四者齐平）
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `171–176`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_FIELD_BOUNDARY_H
#define XF_FIELD_BOUNDARY_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 边界条件类别
typedef enum XfBoundaryKind : int {
    XF_BC_DIRICHLET = 0,  ///< 给定值（位移/温度/压力/浓度）
    XF_BC_NEUMANN  = 1,  ///< 给定通量/牵引（自然边界）
    XF_BC_ROBIN    = 2,  ///< 对流条件（传热系数 + 环境温度/速度）
    XF_BC_SYMMETRY = 3,  ///< 对称面（零通量，等价 Neumann 但须显式声明）
    XF_BC_ANTI     = 4,  ///< 反对称（法向 Dirichlet、其余 Neumann）
    XF_BC_RADIATE  = 5,  ///< 辐射（角依赖，见 `Solver/Heat.h`）
    XF_BC_FARFIELD = 6   ///< 远场（特征/阻抗条件，供声学与 CFD 外边界）
} XfBoundaryKind;

/// 周期/对称变换类别
typedef enum XfBoundarySymKind : int {
    XF_SYM_PERIODIC    = 0,  ///< 周期（平移/旋转）
    XF_SYM_MIRROR      = 1,  ///< 镜像（对称面）
    XF_SYM_ANTIMIRROR  = 2,  ///< 反镜像（反对称）
    XF_SYM_CYCLIC_AXIS = 3   ///< 轴循环（旋转机械）
} XfBoundarySymKind;

/// 边界条件的值来源（**耦合时直接引用另一个场**）
typedef struct XfBoundaryFieldRef {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfBoundaryFieldRef)**
    int32_t  useField;     ///< 1 = 值来自场（否则用 `value`）
    int32_t  dofId;        ///< 参考场中的自由度号
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
    double   value;        ///< 常值（`useField`=0 时）
    XfField  field;        ///< 参考场（`useField`=1 时；只读）
} XfBoundaryFieldRef;

/// 边界条件项描述
typedef struct XfBoundarySpec {
    int32_t               structSize; ///< **首字段，== sizeof(XfBoundarySpec)**
    XfBoundaryKind        kind;       ///< 边界条件类别
    int32_t               dofMask;    ///< 自由度位掩码（1=x,2=y,4=z,8=rx,16=ry,32=rz）
    const int64_t*        ids;        ///< 实体号数组（**须升序**；长度 ≤ 64）
    int32_t               count;      ///< 实体数（≥1）
    int32_t               _pad0;      ///< 显式填充至 8 字节对齐
    XfBoundaryFieldRef    dir;        ///< 法向给定值（Dirichlet/Neumann）
    XfBoundaryFieldRef    side;       ///< 切向给定值（斜面边界；可空）
    double                hCoef;      ///< Robin 传热系数（SI W/(m²·K)；>0）
} XfBoundarySpec;

/**
 * @brief 创建边界条件集。**[INTERNAL]**
 * @param[in]  arena 作用域（边界数据在此）。
 * @param[in]  dofMap 关联自由度映射（用于合法性校验）。
 * @param[out] bset   出参边界集。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；内存不足返回 XF_OOM。
 * @note **边界集必须在模式建立前创建**：自由度映射与矩阵模式都要知道被消去
 *       的自由度（见文件头第一段）。
 * @see XfBoundary_Add()
 */
XfStatus XfBoundary_Create(XfArena* arena, XfDofMap dofMap,
                           XfBoundarySet* bset);

/**
 * @brief 追加边界条件项。**[INTERNAL]**
 * @param[in] bset 边界集。
 * @param[in] spec 边界条件项（structSize 须等于 sizeof(XfBoundarySpec)）。
 * @return XF_OK；参数非法或 ids 非升序返回 XF_BAD_PARAM；实体越界返回
 *         `XF_MESH_NOT_FOUND`；自由度被两个 Dirichlet 重复约束返回
 *         XF_BAD_PARAM；Robin 传热系数非正返回 XF_BAD_PARAM。
 * @note 重复 Dirichlet **被拒而非覆盖**：同一个自由度两个不同目标值是模型
 *       错误，静默取后者会让"我明明固定成 0"的困惑无从排查。
 * @see XfBoundarySpec
 */
XfStatus XfBoundary_Add(XfBoundarySet bset, const XfBoundarySpec* spec);

/**
 * @brief 取边界条件项。**[INTERNAL]**
 * @param[in]  bset  边界集。
 * @param[in]  index 项序号（0 起）。
 * @param[out] spec  出参项（**值拷贝**，但 `ids` 指向内核只读数组）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；序号越界返回 XF_BAD_PARAM。
 * @warning `spec.ids` 是**内核只读视图**，调用方禁止改写。
 * @see XfBoundary_Add()
 */
XfStatus XfBoundary_AskSpec(XfBoundarySet bset, int64_t index,
                            XfBoundarySpec* spec);

/**
 * @brief 建立周期/对称变换（**映射由约束层施加**）。**[INTERNAL]**
 * @param[in]  bset   边界集。
 * @param[in]  kind   变换类别。
 * @param[in]  srcIds 源实体号数组（**须升序**；长度 ≤ 64）。
 * @param[in]  dstIds 目标实体号数组（与源**一一对应且等长**）。
 * @param[in]  count  实体数（≥1）。
 * @param[in]  axis   变换轴/方向（3 元素；周期平移方向或对称面法向）。
 * @param[out] pairNums 出参建立的自由度映射对数（可空）。
 * @return XF_OK；参数非法或数组非升序/长度不等返回 XF_BAD_PARAM；
 *         实体越界返回 `XF_MESH_NOT_FOUND`；**映射非双射返回
 *         XF_BAD_PARAM**（否则矩阵少秩，直解奇异）。
 * @note 本入口**只建立变换描述**，实际施加经 `Form/Constraint.h` 的 MPC 族。
 *       两处各做一半会让对称条件被施加两次。
 * @see XfBoundarySymKind
 */
XfStatus XfBoundary_Symmetry(XfBoundarySet bset, XfBoundarySymKind kind,
                             const int64_t* srcIds, const int64_t* dstIds,
                             int32_t count, const double axis[3],
                             int64_t* pairNums);

/**
 * @brief 销毁边界条件集。**[INTERNAL]**
 * @param[in] bset 边界集；NULL 为无操作。
 * @see XfBoundary_Create()
 */
void XfBoundary_Destroy(XfBoundarySet* bset);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                       失败状态码                                                               出参
 *   ------------------------ ------------------------------------------------------------------- --------
 *   XfBoundary_Create        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_OOM            保持原值
 *   XfBoundary_Add           XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND 保持原值
 *   XfBoundary_AskSpec       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfBoundary_Symmetry      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND 保持原值
 *   ------------------------ ------------------------------------------------------------------- --------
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

#endif /* XF_FIELD_BOUNDARY_H */