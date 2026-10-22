/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Entity.h
 *  模块:   core（L0 底座） / entity（实体句柄类型登记）
 *  职责:   全套件实体句柄类型（网格/场/矩阵/约束/接触/材料/步/结果）的**唯一**声明处
 *          （`txt/XF/02_分层架构与数据流.md §3`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **实体句柄的类型声明属于 L0，不属于"拥有"该实体的层。**
 *
 *      这条纪律是被 `tools/depscan.py` 逼出来的（2026-10-11）：
 *      `Linalg/Sparse.h`（L2）原本 include 了 `Field/Field.h`（L4）以便拿到
 *      `XfField`，构成**依赖向上**（D001）。
 *      表面上的三种绕法都不可取：
 *        ① 删掉 `XfField` 参数、用 `void*`  → 丢失类型安全，接口质量倒退；
 *        ② 在 Sparse.h 里再写一遍 `XfField` 的不透明别名 → 能编过，但
 *           **同一个类型有两个声明点**，将来改定义必然漏改一处；
 *        ③ 把 Sparse.h 升到 L4 → 打乱层序，L2 失去"不认识 FEM"这一性质。
 *      ⇒ 正确的解法是引入本头：所有实体句柄的**不透明类型别名**集中在 L0，
 *        各层头只 include 它，**不互相 include**。
 *
 *      **每个类型仍只有一个拥有层**——本头只提供"名字"，不提供"能力"：
 *      能力（创建/查询/销毁）仍由各自的层通过 `Xf*_*` 入口提供。
 *      这与"实体行为分散在层里、名字集中在 L0"是同一件事的两面。
 *
 *      **本头不分配、不持有、不解释任何东西**，故它依赖 L0 的 `Handle.h` 即可。
 *      加入新实体类型时：①在此加一行别名；②在拥有层的头里写能力契约；
 *      ③**不要**在拥有层里再写第二个别名（depscan/plancheck 会查重）。
 *------------------------------------------------------------------------------
 *  依赖:   core/handle
 *  导出:   XfMesh、XfDofMap、XfField、XfBoundarySet、XfMat、XfConstraint、
 *          XfContact、XfMatl、XfAssembly、XfLoad、XfStep、XfAnalysis、XfSolver、
 *          XfOverset、XfCosiLink、XfResult、XfDerived、XfSession、XfJob、
 *          XfCheckpoint、XfStreamHandle、XfElemKernel、XfValueKind
 *  不变量: 每个类型在本头**恰好声明一次**；全部为 `uint64_t` 句柄，无布局
 *  线程:   immutable（纯类型声明）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（由 depscan D001 逼出：解 L2→L4 的依赖向上）
 *============================================================================*/
#ifndef XF_CORE_ENTITY_H
#define XF_CORE_ENTITY_H

#include "XF/Core/Handle.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ── 存储值类型（L0 登记，因为它是**存储**概念，不属于任何"拥有它的层"）── */

/**
 * @brief 数值存储类型 [STABLE]
 *
 * ⚠ **为什么它住在 L0 而不是 L4（Field）**：`Linalg/Sparse.h`（L2）声明的
 *   `XfMatDesc.valueKind` 需要这个枚举，而 L2 不能依赖 L4。原先它住在
 *   `Field/Field.h`，导致 depscan 报 D001（依赖向上）。
 *   它描述的是"一段数据以何种类型存放"，与"场"无关——
 *   矩阵的数值、结果的场、材料的状态都用它 ⇒ 它是**存储**概念，归 L0。
 */
typedef enum XfValueKind : int {
    XF_VALUE_F64  = 0,  ///< 双精度（结构/热的主力）
    XF_VALUE_F32  = 1,  ///< 单精度（显式大网格主路径：2× 带宽与缓存优势）
    XF_VALUE_I32  = 2,  ///< 32 位整型（连接/编号/状态量）
    XF_VALUE_BOOL = 3   ///< 布尔（接触激活掩码/单元失效掩码）
} XfValueKind;

/* ── L3 Mesh ────────────────────────────────────────────────────────────── */
/// 网格句柄（**不透明**：布局私有，只经 `XfMesh_*` 接口访问；创建于 `Mesh/Mesh.h`）
typedef XfHandle XfMesh;
/// 自由度映射句柄（**不透明**：创建于 `Mesh/Mesh.h`）
typedef XfHandle XfDofMap;

/* ── L4 Field ───────────────────────────────────────────────────────────── */
/// 场句柄（**不透明**：创建于 `Field/Field.h`）
typedef XfHandle XfField;
/// 边界条件集句柄（**不透明**：创建于 `Field/Boundary.h`）
typedef XfHandle XfBoundarySet;

/* ── L2 Linalg ─────────────────────────────────────────────────────────── */
/// 稀疏矩阵句柄（**不透明**：创建于 `Linalg/Sparse.h`）
typedef XfHandle XfMat;

/* ── L5 Elem ───────────────────────────────────────────────────────────── */
/// 单元族 vtable 实例句柄（**不透明**：注册于 `Elem/ElemKernel.h`）
typedef XfHandle XfElemKernel;

/* ── L6 Material ────────────────────────────────────────────────────────── */
/// 材料本构句柄（**不透明**：创建于 `Material/MaterialModel.h`）
typedef XfHandle XfMatl;

/* ── L7 Form ────────────────────────────────────────────────────────────── */
/// 约束（集）句柄（**不透明**：创建于 `Form/Constraint.h`）
typedef XfHandle XfConstraint;
/// 接触对句柄（**不透明**：创建于 `Form/Contact.h`）
typedef XfHandle XfContact;
/// 装配器句柄（**不透明**：创建于 `Form/Assembly.h`）
typedef XfHandle XfAssembly;
/// 载荷集句柄（**不透明**：创建于 `Form/Load.h`）
typedef XfHandle XfLoad;

/* ── L8 Solver ─────────────────────────────────────────────────────────── */
/// 分析步句柄（**不透明**：创建于 `Solver/Analysis.h`）
typedef XfHandle XfStep;
/// 整场分析句柄（**不透明**：创建于 `Solver/Analysis.h`）
typedef XfHandle XfAnalysis;

/// 求解后端句柄（**不透明**：注册于 `Solver/`；用于替换直解/迭代实现）
/// ⚠ **勿与 `Solver/LayerCtx.h` 的 `XfSolverCtx` 混用**：那是**层内上下文**
///   （每分析一个、由 `XfAnalysis` 持有），本句柄是**可插拔求解后端**的注册句柄
///   ⇒ 二者语义无关（`D-10` 裁定 172 的命名规定）。
typedef XfHandle XfSolver;
/// 重叠网格域句柄（**不透明**：创建于 `Solver/Coupled.h`）
typedef XfHandle XfOverset;
/// 共仿真链路句柄（**不透明**：创建于 `Solver/Coupled.h`；对应 FMI 2.0 连接）
typedef XfHandle XfCosiLink;

/* ── L9 Post ───────────────────────────────────────────────────────────── */
/// 结果集句柄（**不透明**：创建于 `Post/Result.h`）
typedef XfHandle XfResult;
/// 派生量定义句柄（**不透明**：创建于 `Post/Derived.h`）
typedef XfHandle XfDerived;

/* ── L11 Runtime ────────────────────────────────────────────────────────── */
/// 会话句柄（**不透明**：创建于 `Runtime/Session.h`）
typedef XfHandle XfSession;
/// 作业句柄（**不透明**：创建于 `Runtime/Session.h`）
typedef XfHandle XfJob;
/// 检查点句柄（**不透明**：创建于 `Runtime/Session.h`）
typedef XfHandle XfCheckpoint;

/* ── L12 IO ─────────────────────────────────────────────────────────────── */
/// 流句柄（**不透明**：创建于 `IO/Stream.h`；实际 I/O 由宿主回调承担）
typedef XfHandle XfStreamHandle;

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_CORE_ENTITY_H */