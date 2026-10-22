/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Eval.h
 *  模块:   elem（L5） / eval（单元求值派发入口）
 *  职责:   `XfElemVtable` 的**调用侧派发入口**：编排期绑表、热路径无判空调用、
 *          分项派发与退化雅可比处置（`txt/XF/06_有限元离散与装配设计.md §9`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头只做派发，不含任何单元几何算法；且不提供「单元→节点」访问——
 *      该访问由 L7 `Form/Assembly.h` 统一搭桥**（裁定 1）。B-03 属 L3 拓扑细节
 *      （`Mesh/Topology.h`），而 `06 篇:1131` 的 G4 规则明文禁止 L5 include
 *      拓扑细节头。跨层的东西**必须有且只有一个搭桥点**，否则同一份拓扑访问会
 *      在多处重复实现；已冻结的 `XfAssembly_ElemNodes` / `XfAssembly_DomainElems`
 *      即该唯一搭桥点。本头做的是把 vtable 这份契约**变成可调用的东西**。
 *
 *      **编排期绑表、热路径零判空**（`06 篇 §9.4` 的兑现点）：族 vtable 的槽
 *      可空，而每单元每积分点一次间接调用加判空会吃掉 5–10% 吞吐。故协商结果
 *      被**一次性编译进 `XfElemPlan`**——一张已解析的函数指针表，绑定后热路径
 *      是直调，不再触碰 `NULL` 判断。
 *
 *      **`missing` 位须由上层转为诊断上报，否则该纪律落空**（裁定确认）：本头
 *      只置位、不调 `Core/Diag.h`（发诊断是 L8 编排职责，直接调用会给派发层
 *      引入副作用）。`06 篇 §9.4` ③ 的 NOTE 义务**显式交调用方兑现**。
 *
 *      **`XfElemKernel` 句柄保留但无产出入口**（裁定 4）：`Core/Entity.h:88`
 *      登记了该类型，但冻结头无函数返回它（注册与取表均以 `XfElemType` 为键），
 *      派发器因此以 `XfElemPlan*` 为第一形参。勿把它当作可用入口。
 *
 *      **退化雅可比一律报错，绝不静默回退**（不换差分梯度、不降阶求积、不置零
 *      继续）；派发器只负责把坏消息原样送到上层。本头在 `XF_SEG_ELEM` 段**提出过**
 *      1 码（序号 4；已归档进 `Core/Status.h`），**不需要** `XF_SEG_FIELD` 码（D6）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、mesh/data、elem/kernel
 *  导出:   XF_ELEM_GEOM_MISMATCH、XF_ELEM_JACOBIAN_TOL、XfEvalItem、
 *          XfElemPlan、XfEvalOut、XfElem_Resolve、XfElem_Evaluate、XfElem_Shape、
 *          XfElem_Stiffness、XfElem_InternalForce、XfElem_Mass、XfElem_Transport、
 *          XfElem_GaussCount、XfElem_GaussOutput、XfElem_NodalOutput
 *  不变量: plan->resolved 恒为 need 与 vtable 实有槽的交集；plan->structSize ==
 *          sizeof(XfElemPlan)；绑定后 resolved 含某位则该位对应函数指针非 NULL；
 *          雅可比拦截为逐单元一次性判定，不随积分点变化
 *  线程:   plan immutable（绑定后只读，可并发共享）；`XfEvalOut` 及其缓冲
 *          ctx-confined（每次调用独占写出）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（批次 B14：单元求值派发入口，补 B-14）
 *      2026-10-12  rev2  落实裁定 1/4：写死"单元→节点由 L7 Assembly.h 搭桥"、
 *                        标注 `XfElemKernel` 无产出入口、`missing` 的诊断义务
 *                            显式交上层
 *      2026-10-20  rev3  单元段状态码 4（`XF_ELEM_GEOM_MISMATCH`）**归档进
 *                        `Core/Status.h`**（码值逐字不变 ⇒ ABI 不变）⇒ 本头的
 *                        就地定义改为**条件编译守卫**的兼容副本（D-10 裁定 153 ④）
 *      2026-10-20  rev4  **新建失败矩阵块**（D-10 裁定 153 ④ 变体 A · 裁定 156 ①
 *                        全名码 · 裁定 158 ⑨ 归档前置已解除；纯注释，接口/字段/
 *                        枚举成员均未动 ⇒ ABI 快照零变化）：
 *                        ① **块体**：逐入口列出本头 10 个入口**实际可能返回**的
 *                           失败码（`XfElem_Resolve` / `XfElem_Evaluate` /
 *                           `XfElem_Shape` / `XfElem_Stiffness` /
 *                           `XfElem_InternalForce` / `XfElem_Mass` /
 *                           `XfElem_Transport` / `XfElem_GaussCount` /
 *                           `XfElem_GaussOutput` / `XfElem_NodalOutput`）；
 *                        ② **码列口径** = 各入口 `@return` 散文承诺的失败码，
 *                           **并**补本层当前恒返的 `XF_NOT_IMPLEMENTED`（生成桩
 *                           `src/Elem/Eval/Stub.cpp`）⇒ 每行都列该码；
 *                        ③ **列 `XF_ELEM_GEOM_MISMATCH`**（变体 A）：该码已归档
 *                           进 `Core/Status.h` 的单元段（段内序号 4）⇒ 不触发
 *                           「未归档码」告警；本头的兼容副本**原样保留**；
 *                        ④ **码名一律用全名**（带 `XF_` 前缀，裁定 156 ①）。
 *                        ⚠ **纯注释、ABI 中性**：接口、字段、枚举成员均未动。
 *============================================================================*/
#ifndef XF_ELEM_EVAL_H
#define XF_ELEM_EVAL_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Elem/ElemKernel.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ───────────────────────────────────────────────────────────────────────────
 * 单元段状态码 4 的**兼容副本**（登记处：`Core/Status.h` 的单元段）
 *
 * ⚠ 该码**已归档进 `Core/Status.h`**（段内序号 4）⇒ 此处只是**兼容副本**：以
 *   **条件编译守卫**先行给出，宏名与宏值与登记表**逐字一致** ⇒ 登记表在场时
 *   守卫自动失效，两处不会各定义一次（D-10 裁定 153 ④）。
 * ──────────────────────────────────────────────────────────────────────── */
#ifndef XF_ELEM_GEOM_MISMATCH
#define XF_ELEM_GEOM_MISMATCH    XF_MAKE_STATUS(XF_SEG_ELEM, 4)    ///< 几何上下文与族静态契约不符（节点数/层数/GP 数对不上）
#endif

/// 近零雅可比的**相对**阈值：派发前以本单元全部积分点的 |jacobian| 最大者为尺度
/// ⚠ 阈值必须相对：`XfElemPoint.jacobian` 是"积分权重 × |det J|"，其绝对量纲
///   随单元尺度变化（mm 建模与 m 建模差 10⁹ 倍），用绝对阈值会让小模型全判退化
///   或大模型全判健康。1e-12 对应双精度 det J 的有效位数经约 1e4 条件数放大后
///   的保守下界——**宁可误报退化，不可放过近退化**：后者产出的是偏软的结果。
#define XF_ELEM_JACOBIAN_TOL 1e-12

/**
 * @brief 派发项（与 `XfElemVtable` 的槽位**一一对应**；枚举值即掩码位号）。[STABLE]
 * @note 序号是 ABI：新增项只能在**末尾**追加，中间插入会让已编译的派发表
 *       把 A 项读成 B 项——症状是"某些单元算出了别的单元的结果"。
 * @see XfElemPlan
 */
typedef enum XfEvalItem : int {
    XF_EVAL_ITEM_SHAPE     = 0,  ///< 形函数值 + 梯度（shapeEval/shapeGrad，**必填**）
    XF_EVAL_ITEM_STIFF     = 1,  ///< 刚度矩阵（stiffness，**必填**）
    XF_EVAL_ITEM_INT_FORCE = 2,  ///< 内力向量（internalForce，**必填**）
    XF_EVAL_ITEM_MASS      = 3,  ///< 质量矩阵（mass，可空）
    XF_EVAL_ITEM_DAMPING   = 4,  ///< 阻尼矩阵（damping，可空）
    XF_EVAL_ITEM_TRANSPORT = 5,  ///< 输运项（transport，可空）
    XF_EVAL_ITEM_MIDSURF   = 6,  ///< 厚壳中面与厚度方向（midSurface，可空）
    XF_EVAL_ITEM_HOURGLASS = 7,  ///< 沙漏稳定化（hourglass，可空）
    XF_EVAL_ITEM_LOCKING   = 8,  ///< 锁定消除（lockingElim，可空）
    XF_EVAL_ITEM_LAYER     = 9,  ///< 层内分解（layerDecomp，可空）
    XF_EVAL_ITEM_GAUSS_OUT = 10, ///< 积分点输出（gaussOutput，可空）
    XF_EVAL_ITEM_NODAL_OUT = 11  ///< 节点级输出（nodalOutput，可空）
} XfEvalItem;

/* ── 派发项位掩码（位号严格等于 XfEvalItem 的枚举值）───────────────────────── */
#define XF_EVAL_BIT_SHAPE      0x00000001u  ///< 位 0：形函数值 + 梯度
#define XF_EVAL_BIT_STIFF      0x00000002u  ///< 位 1：刚度矩阵
#define XF_EVAL_BIT_INT_FORCE  0x00000004u  ///< 位 2：内力向量
#define XF_EVAL_BIT_MASS       0x00000008u  ///< 位 3：质量矩阵
#define XF_EVAL_BIT_DAMPING    0x00000010u  ///< 位 4：阻尼矩阵
#define XF_EVAL_BIT_TRANSPORT  0x00000020u  ///< 位 5：输运项
#define XF_EVAL_BIT_MIDSURF    0x00000040u  ///< 位 6：中面与厚度方向
#define XF_EVAL_BIT_HOURGLASS  0x00000080u  ///< 位 7：沙漏稳定化
#define XF_EVAL_BIT_LOCKING    0x00000100u  ///< 位 8：锁定消除
#define XF_EVAL_BIT_LAYER      0x00000200u  ///< 位 9：层内分解
#define XF_EVAL_BIT_GAUSS_OUT  0x00000400u  ///< 位 10：积分点输出
#define XF_EVAL_BIT_NODAL_OUT  0x00000800u  ///< 位 11：节点级输出
#define XF_EVAL_BIT_ALL        0x00000FFFu  ///< 全部 12 项

/**
 * @brief 编排期派发表（**已解析的函数指针**，热路径直调、无判空）。[STABLE]
 * @note 成员用 `///<` 尾随注释，故不逐字段写 `@param`——它是**出参**结构，语义
 *       由 `XfElem_Resolve` 与各派发入口的契约说明共同界定。
 * @warning **ABI：只在末尾追加**，并同时递增 `version`。追加纪律三条硬规则同
 *          `XfElemVtable`（`06 篇 §9.3` R1/R2/R3）：只末尾追加、不改已有签名、
 *          删除须"先置 NULL 再递增 major"两步走。
 */
typedef struct XfElemPlan {
    int32_t           structSize;     ///< **首字段，必须 == sizeof(XfElemPlan)**（属 ABI）
    int32_t           version;        ///< 契约版本（与 structSize 构成双版本门）
    int32_t           nodeNums;       ///< 族静态节点数（拷贝自 info->nodeNums）
    int32_t           layerNums;      ///< 族静态层数（非层状族为 1）
    int32_t           _pad0;          ///< 显式填充至 8 字节对齐
    uint32_t          resolved;       ///< 已绑定的派发项位集（热路径据此免判空）
    uint32_t          missing;        ///< 需求中未被绑定的项位集（可降级缺失 ≠ 失败）
    const XfElemVtable* vt;           ///< 族能力表只读视图（指向注册表，恒非 NULL）
    XfElemShapeEvalFn shapeEval;      ///< 已解析；SHAPE 必填 ⇒ 恒非 NULL
    XfElemShapeGradFn shapeGrad;      ///< 已解析；SHAPE 必填 ⇒ 恒非 NULL
    XfElemStiffnessFn stiffness;      ///< 已解析；resolved 含 STIFF 时恒非 NULL
    XfElemInternalForceFn internalForce; ///< 已解析；resolved 含 INT_FORCE 时恒非 NULL
    XfElemMassFn      mass;           ///< 可为 NULL（族未提供）
    XfElemDampingFn   damping;        ///< 可为 NULL（族未提供）
    XfElemTransportFn transport;      ///< 可为 NULL（族未提供）
    XfElemGaussOutputFn gaussOutput;  ///< 可为 NULL（族未提供）
    XfElemNodalOutputFn nodalOutput;  ///< 可为 NULL（族未提供）
    XfElemHourglassFn hourglass;      ///< 可为 NULL（族未提供）
    XfElemLockingElimFn lockingElim;  ///< 可为 NULL（族未提供）
    XfElemMidSurfaceFn midSurface;    ///< 可为 NULL（族未提供）
    XfElemLayerDecompFn layerDecomp;  ///< 可为 NULL（族未提供）
} XfElemPlan;

/**
 * @brief 派发请求与响应（**入参 + 出参合一**；缓冲由调用方持有）。[STABLE]
 * @note 成员用 `///<` 尾随注释。合一而非拆成请求/响应两个结构，是因为派发
 *       在热路径上：拆开就多一次构造与一次间接，且两者总是一对一出现。
 */
typedef struct XfEvalOut {
    int32_t      structSize;   ///< **首字段，必须 == sizeof(XfEvalOut)**（属 ABI）
    int32_t      items;        ///< [in] 请求的派发项位集（XF_EVAL_BIT_* 或组合）
    int32_t      produced;     ///< [out] 实际执行的项位集（= items & resolved；可空）
    int32_t      gpIndex;      ///< [in] 本次积分点序号（-1 = 用 g->gp[0]；仅 SHAPE 用）
    int32_t      layer;        ///< [in] 层号（仅 LAYER 项读；否则忽略）
    int32_t      _pad0;        ///< 显式填充至 8 字节对齐
    int64_t      itemNums;     ///< [in] 输出缓冲的标量个数（GAUSS_OUT/NODAL_OUT 用）
    const void*  matCtx;       ///< [in] 材料上下文（本层不解释其布局）
    const void*  state;        ///< [in] 材料状态（可空；无状态本构忽略）
    const void*  field;        ///< [in] 输运场（可空；仅 TRANSPORT 项读）
    double       rho;          ///< [in] 材料密度（SI kg/m³；仅 MASS 项读）
    double*      shape;        ///< [out] 形函数值缓冲（长度 ≥ XF_ELEM_MAX_NODE）
    double*      grad;         ///< [out] 形函数梯度缓冲（长度 ≥ 3×XF_ELEM_MAX_NODE）
    double*      mat;          ///< [out] 矩阵/向量结果缓冲（行主序；长度按 item 定）
    double*      thickOut;     ///< [out] 节点厚度缓冲（长度 ≥ nodeNums；仅 MIDSURF 用）
    void*        gpOut;        ///< [out] 积分点输出缓冲（族自有布局；仅 GAUSS_OUT 用）
    void*        nodal;        ///< [out] 节点级输出缓冲（仅 NODAL_OUT 用）
} XfEvalOut;

/**
 * @brief 编排期绑表：把族 vtable 解析成一次性派发表（**热路径零判空的来源**）。[STABLE]
 * @param[in]  type  单元族。
 * @param[in]  need  本次分析所需的派发项位集（XF_EVAL_BIT_* 或组合；0 = 仅必填项）。
 * @param[in]  arena Arena 作用域（派发表在其上分配；可空 ⇒ 本次仅校验不建表）。
 * @param[out] plan  出参派发表（可空 ⇒ 只校验能力、不建表）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；族未注册返回
 *         XF_BAD_PARAM；**不可降级**能力缺失（SHAPE/STIFF/INT_FORCE 之外按需）
 *         返回 XF_ELEM_NOT_SUPPORTED（MILD）。
 * @note **可降级能力缺失不失败**：`missing` 置位即已足够，上层应发诊断 NOTE 后
 *       继续（`06 篇 §9.4` ③）。这与 `XfElem_CheckCaps` 的语义一致——本头是它
 *       的**落地形态**，把"知道缺什么"变成"热路径不必再问"。
 * @note 本函数**遍历族表并做位运算**，绝不可放进装配循环（每单元调一次的开销
 *       高于它节省的判空开销）。正确用法：编排期按族调用一次，全分析步复用。
 * @see XfElem_CheckCaps()
 * @see XfElemPlan
 */
XfStatus XfElem_Resolve(XfElemType type, uint32_t need, XfArena* arena,
                        XfElemPlan** plan);

/**
 * @brief 通用派发器（按 `items` 位集驱动；矩阵类项经本入口批量求值）。[STABLE]
 * @param[in] plan  派发表（`XfElem_Resolve` 产出）。
 * @param[in] g     几何上下文（`gp` 长度须 = gpNums × layerNums）。
 * @param[in] pt    本次积分点；**矩阵类项必须传 NULL**（见下方 `@warning`）。
 * @param[in] arena 可选 Arena（可空）：族内临时量的暂存区；传 NULL 表示要求族
 *                  **不得**依赖 Arena 暂存（无分配模式，便于测试与嵌入宿主）。
 * @param[in,out] out 请求与响应（缓冲由调用方持有；`produced` 会被写入）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；请求项未绑定返回
 *         XF_ELEM_NOT_SUPPORTED；几何上下文与族契约不符返回
 *         XF_ELEM_GEOM_MISMATCH；雅可比退化或近零返回 XF_ELEM_JACOBIAN。
 * @note **派发前必做的两道检查**（这是本头唯一的"算法"）：①`g->nodeNums`/
 *       `g->layerNums` 与 plan 的族静态值不符 ⇒ XF_ELEM_GEOM_MISMATCH——否则
 *       族会按自己的节点数写进调用方按几何给的缓冲，越界发生在热路径上；
 *       ②按 `XF_ELEM_JACOBIAN_TOL` 扫描全部积分点判退化——**逐单元一次**，
 *       不是逐点一次。
 * @warning **矩阵类项（STIFF/INT_FORCE/MASS/DAMPING/TRANSPORT/HOURGLASS/
 *          LOCKING/MIDSURF）始终对 `g->gp` 全数组求值**，因此 `pt` 对它们
 *          必须为 NULL，传非 NULL 一律返回 XF_BAD_PARAM。理由：族实现拿到的是
 *          整个 `XfElemGeom`，无法只算一个点；若默默接受一个 `pt` 却仍算全阵，
 *          调用方会得到"以为只算了一个点、实际算了整个单元"的结果——这种错不
 *          崩溃，只污染一行数据。逐点需求请用 `XfElem_Shape`。
 * @warning 退化雅可比**不做任何静默回退**（不换差分梯度、不降阶求积、不置零继续）。
 * @see XfElem_Shape()
 * @see XfElem_Resolve()
 */
XfStatus XfElem_Evaluate(const XfElemPlan* plan, const XfElemGeom* g,
                         const XfElemPoint* pt, XfArena* arena,
                         XfEvalOut* out);

/**
 * @brief 派发形函数值与梯度（**最热的分项**，ADR-05-2 的唯一数据来源）。[STABLE]
 * @param[in]  plan  派发表。
 * @param[in]  g     几何上下文。
 * @param[in]  pt    求值点（可空 ⇒ 取 `g->gp[0]`）。
 * @param[in]  arena 可选 Arena（可空）；本项无临时量，恒不分配。
 * @param[out] out   出参：`shape` 与 `grad` 两缓冲必填，`items` 忽略。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；缓冲为 NULL 返回
 *         XF_BAD_PARAM；几何契约不符返回 XF_ELEM_GEOM_MISMATCH。
 * @note 本项在 `XfElem_Resolve` 中恒被绑定（shapeEval/shapeGrad 是 vtable 的
 *       **必填**槽），故派发时无判空。梯度**必须解析求导**——差分梯度在近退化
 *       单元上误差会被雅可比放大（`ElemKernel.h` 同款约束）。
 * @note 这是 L5 单元族拿几何的唯一通道：**它拿不到单元节点表**，只有积分点
 *       处的坐标与雅可比（ADR-05-2）。单元族想看拓扑就没有接口可用。
 * @see XfElem_Evaluate()
 */
XfStatus XfElem_Shape(const XfElemPlan* plan, const XfElemGeom* g,
                      const XfElemPoint* pt, XfArena* arena, XfEvalOut* out);

/**
 * @brief 派发刚度矩阵（对称，装配后只存下三角）。[STABLE]
 * @param[in]  plan  派发表（`resolved` 必含 XF_EVAL_BIT_STIFF）。
 * @param[in]  g     几何上下文。
 * @param[in]  arena 可选 Arena（可空）。
 * @param[in,out] out 请求与响应：`out->mat` 长度 = (nodeNums·dofPerNode)² 行主序。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；未绑定返回
 *         XF_ELEM_NOT_SUPPORTED；几何不符返回 XF_ELEM_GEOM_MISMATCH；
 *         雅可比退化返回 XF_ELEM_JACOBIAN。
 * @note **对称性由族负责**：全局矩阵只存下三角，族若产出非对称 K 会被静默丢掉
 *       一半。单测判据 `‖K − Kᵀ‖/‖K‖ < 1e-12`。
 * @note 与 `XfElem_InternalForce` 共用同一条求值路径是**族的义务**而非本层的
 *       检查项：分开实现会出现"内力含某项而刚度不含"的非保守残差。
 * @see XfElem_InternalForce()
 */
XfStatus XfElem_Stiffness(const XfElemPlan* plan, const XfElemGeom* g,
                          XfArena* arena, XfEvalOut* out);

/**
 * @brief 派发内力向量（残差贡献）。[STABLE]
 * @param[in]  plan  派发表（`resolved` 必含 XF_EVAL_BIT_INT_FORCE）。
 * @param[in]  g     几何上下文。
 * @param[in]  arena 可选 Arena（可空）。
 * @param[in,out] out 请求与响应：`out->mat` 长度 = nodeNums·dofPerNode。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；未绑定返回
 *         XF_ELEM_NOT_SUPPORTED；几何不符返回 XF_ELEM_GEOM_MISMATCH。
 * @note 装配的两遍（`06 篇 §6`）在**本项之后**才进入第二遍填充；本入口只负责
 *       产出单元级贡献，不做任何全局散装——散装需要 L7 的无冲突写入策略。
 * @see XfElem_Stiffness()
 */
XfStatus XfElem_InternalForce(const XfElemPlan* plan, const XfElemGeom* g,
                              XfArena* arena, XfEvalOut* out);

/**
 * @brief 派发质量矩阵（一致质量；未绑定则上层走集中质量）。[STABLE]
 * @param[in]  plan  派发表（`resolved` 含 XF_EVAL_BIT_MASS）。
 * @param[in]  g     几何上下文。
 * @param[in]  arena 可选 Arena（可空）。
 * @param[in,out] out 请求与响应：`out->rho` 为密度，`out->mat` 长度 = (nodeNums·dofPerNode)²。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；未绑定返回
 *         XF_ELEM_NOT_SUPPORTED；几何不符返回 XF_ELEM_GEOM_MISMATCH。
 * @note **旋转自由度（梁/壳）必须给旋转惯量项**：漏掉它的症状是瞬态响应
 *       "平动对、转动不对"，而静力分析完全看不出问题。
 * @see XfElem_Stiffness()
 */
XfStatus XfElem_Mass(const XfElemPlan* plan, const XfElemGeom* g,
                     XfArena* arena, XfEvalOut* out);

/**
 * @brief 派发输运项（对流/扩散；同一槽服务热/流/组分）。[STABLE]
 * @param[in]  plan  派发表（`resolved` 含 XF_EVAL_BIT_TRANSPORT）。
 * @param[in]  g     几何上下文。
 * @param[in]  arena 可选 Arena（可空）。
 * @param[in,out] out 请求与响应：`out->field` 为输运场，`out->mat` 长度 = (nodeNums·dofPerNode)²。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；未绑定返回
 *         XF_ELEM_NOT_SUPPORTED；几何不符返回 XF_ELEM_GEOM_MISMATCH。
 * @note **靠材料上下文区分物理而非靠槽**：增槽的 ABI 代价远大于在材料侧加字段。
 * @see XfElem_Mass()
 */
XfStatus XfElem_Transport(const XfElemPlan* plan, const XfElemGeom* g,
                          XfArena* arena, XfEvalOut* out);

/**
 * @brief 枚举积分点总数（调用方据此分配输出缓冲）。[STABLE]
 * @param[in]  g       几何上下文。
 * @param[out] itemNums 出参积分点总数（= gpNums × layerNums）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note **层数必须计入**：层状族（LAYER4/PENTA6L/HEX8L）的积分点是
 *       `gpNums × layerNums`，漏乘层数会让输出缓冲只有 1/layerNums 大小——
 *       后处理的应力分量随之错位，且不崩溃。
 * @note `g->gp` 本身不含长度信息，故本入口是调用方**唯一**能安全算出缓冲长度
 *       的途径；不要用 `info->gpNums` 代替（那是"每层"点数）。
 * @see XfElem_GaussOutput()
 */
XfStatus XfElem_GaussCount(const XfElemGeom* g, int64_t* itemNums);

/**
 * @brief 派发积分点级输出（应力/应变/塑性应变率等**原始量**）。[STABLE]
 * @param[in]  plan  派发表（`resolved` 含 XF_EVAL_BIT_GAUSS_OUT）。
 * @param[in]  g     几何上下文。
 * @param[in]  arena 可选 Arena（可空）。
 * @param[in,out] out 请求与响应：`itemNums` 为标量个数，`gpOut` 长度 =
 *                    `XfElem_GaussCount` × `itemNums`。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；未绑定返回
 *         XF_ELEM_NOT_SUPPORTED；几何不符返回 XF_ELEM_GEOM_MISMATCH。
 * @note 这是后处理派生量的**唯一数据来源**：口径（插值/平均/厚度方向）在
 *       `Post/Derived.h` 定义，但原始量在这里产生。本头**不做**外插平均——
 *       ADR-06-8 规定实体量只在后处理层做，否则会阻塞并行并污染求解内核。
 * @see XfElem_NodalOutput()
 * @see XfElem_GaussCount()
 */
XfStatus XfElem_GaussOutput(const XfElemPlan* plan, const XfElemGeom* g,
                            XfArena* arena, XfEvalOut* out);

/**
 * @brief 派发节点级输出（外插后的平均量）。[STABLE]
 * @param[in]  plan  派发表（`resolved` 含 XF_EVAL_BIT_NODAL_OUT）。
 * @param[in]  g     几何上下文。
 * @param[in]  arena 可选 Arena（可空）。
 * @param[in,out] out 请求与响应：`gpOut` 取自上一槽，`nodal` 长度 ≥ nodeNums × `itemNums`。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；未绑定返回
 *         XF_ELEM_NOT_SUPPORTED；几何不符返回 XF_ELEM_GEOM_MISMATCH。
 * @warning **外插不是平均**：二次单元的外插会引入超调，节点应力可高于真实
 *          峰值。峰值评估须另走极值搜索（`15 篇 §4.1`），不得用本项结果。
 * @see XfElem_GaussOutput()
 */
XfStatus XfElem_NodalOutput(const XfElemPlan* plan, const XfElemGeom* g,
                            XfArena* arena, XfEvalOut* out);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 153 ④ 变体 A）
 *
 *   入口                     失败状态码                                                           出参
 *   ---------------------- --------------------------------------------------------------- ---------
 *   XfElem_Resolve         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED       保持原值
 *   XfElem_Evaluate        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED /     保持原值
 *                          XF_ELEM_GEOM_MISMATCH / XF_ELEM_JACOBIAN
 *   XfElem_Shape           XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_GEOM_MISMATCH       保持原值
 *   XfElem_Stiffness       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED /     保持原值
 *                          XF_ELEM_GEOM_MISMATCH / XF_ELEM_JACOBIAN
 *   XfElem_InternalForce   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED /     保持原值
 *                          XF_ELEM_GEOM_MISMATCH
 *   XfElem_Mass            XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED /     保持原值
 *                          XF_ELEM_GEOM_MISMATCH
 *   XfElem_Transport       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED /     保持原值
 *                          XF_ELEM_GEOM_MISMATCH
 *   XfElem_GaussCount      XF_BAD_PARAM / XF_NOT_IMPLEMENTED                               保持原值
 *   XfElem_GaussOutput     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED /     保持原值
 *                          XF_ELEM_GEOM_MISMATCH
 *   XfElem_NodalOutput     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED /     保持原值
 *                          XF_ELEM_GEOM_MISMATCH
 *   ---------------------- --------------------------------------------------------------- ---------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：
 *    本头各入口的失败路径**一律不写出参**（出参列恒为「保持原值」）。
 *  · **码列口径** = 各入口 `@return` 散文承诺的失败码，**并**补本层当前
 *    **恒返**的 `XF_NOT_IMPLEMENTED`（实现是生成桩 `src/Elem/Eval/Stub.cpp`）
 *    ⇒ **每行都列该码**。⚠ 该码是**进度事实**（入口尚未落地），不是契约破缺；
 *    实现落地后若不再返回它，须回头改本表。
 *  · **`XF_ELEM_NOT_SUPPORTED`** = 不可降级能力缺失（族未提供该能力），严重级
 *    MILD；**可降级**能力缺失只置 `missing` 位、**不失败**。
 *  · **`XF_ELEM_GEOM_MISMATCH`** = 几何上下文（节点数/层数/GP 数）与族静态契约
 *    不符；该码**已归档**进 `Core/Status.h` 的单元段（段内序号 4）⇒ 本头保留
 *    **带条件编译守卫的兼容副本**（宏名与宏值与登记表逐字一致 ⇒ 登记表在场时
 *    守卫自动失效，两处不会各定义一次）。
 *  · **`XF_ELEM_JACOBIAN`** = 雅可比退化或近零（相对阈值 `XF_ELEM_JACOBIAN_TOL`）；
 *    判据为**逐单元一次性**、不随积分点变化；退化**绝不静默回退**。
 *  · ⚠ **本层当前不可达**的三码：`XF_ELEM_NOT_SUPPORTED` /
 *    `XF_ELEM_GEOM_MISMATCH` / `XF_ELEM_JACOBIAN`（实现是生成桩，恒返
 *    `XF_NOT_IMPLEMENTED`）⇒ **保留**以备实现落地后的语义（**不删**：删属改契约）。
 *  · **码名一律用全名**（带 `XF_` 前缀，裁定 156 ①）⇒ 与 `Core/Status.h` 的
 *    段内码表**逐字对得上**，调用方可直接照此写 `switch`（落不进 `default`）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_ELEM_EVAL_H */