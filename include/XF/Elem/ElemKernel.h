/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   ElemKernel.h
 *  模块:   elem（L5） / kernel（单元族能力契约）
 *  职责:   单元族 vtable（形函数/刚度/内力/质量/阻尼/输运/输出/厚壳/分层）
 *          与能力协商（`txt/XF/06_有限元离散与装配设计.md §9`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **vtable + slot 可空 + 末尾只追加**（ADR-06-1）：24 个单元族是 24 个可
 *      独立编译、独立测试、独立发布的组件（★ `XF_ELEM_BEAM2` 已追加（0.3.0）⇒
 *      **族数 24**；★ 但它**尚无 vtable** ⇒ **还不是插件** ⇒ **可解面未闭合**）。
 *      编译期 switch（对 23 族 × 7 种积分方案 = 161 分支 —— ★ **决策当时**的估算，
 *      族数现为 24）被否决的三个理由：编译器无法优化、新增族必须改上层
 *      代码（违反"组件化即架构"）、任一族缺失会走不可达分支而静默漂移。
 *
 *      **能力缺失用空槽表达，不用错误码**：壳族没有沙漏槽是**正常的**，不是错误。
 *      上层在**编排期**扫一遍能力位，缺的当场报出来（"模型用了某族，但本分析
 *      需要阶跃瞬态的输运项，而该族未提供"），而不是在求解中途崩。
 *
 *      **热路径绝不判空槽**：每单元每积分点一次间接调用 + 判空会吃掉 5–10%
 *      吞吐。正确做法是编排期把能力协商结果编译进一次性的派发表。
 *
 *      **槽返回 int32_t 而非 XfStatus**：二者是同一类型（`Status.h` 声明
 *      `XfStatus` 即 int32）。vtable 是跨插件 ABI 面，用基础整型可让非 C++
 *      绑定层不必了解 XF 类型体系即可实现槽；返回值的语义不变（仍是状态码）。
 *
 *      **单元内核拿不到节点表**（ADR-05-2）：只拿积分点处的坐标与雅可比，
 *      从结构上杜绝单元族偷偷依赖网格内部布局。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data
 *  导出:   XfElemGeom、XfElemCaps、XfElemVtable、XfElemShapeEvalFn、
 *          XfElemShapeGradFn、XfElemStiffnessFn、XfElemInternalForceFn、
 *          XfElemMassFn、XfElemDampingFn、XfElemTransportFn、XfElemGaussOutputFn、
 *          XfElemNodalOutputFn、XfElemHourglassFn、XfElemLockingElimFn、
 *          XfElemMidSurfaceFn、XfElemLayerDecompFn、XfElem_Register、
 *          XfElem_AskVtable、XfElem_CheckCaps
 *  不变量: vtable->structSize ≤ sizeof(XfElemVtable)（**短表按自带长度截断**、
 *          长表拒绝）；旧插件短表按 structSize 截断后只读到其自带长度；
 *          族私有上下文一经注册不可改
 *  线程:   vtable immutable（注册后只读）；族私有上下文由派发层独占写
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B4：单元族 vtable 契约）
 *      2026-10-20  rev2  **新建失败矩阵块**（D-10 裁定 153 ④ 变体 A · 裁定 156 ①
 *                        全名码；纯注释，接口/字段/枚举成员均未动 ⇒ ABI 快照零
 *                        变化）：
 *                        ① **块体**：逐入口列出本头 3 个入口**实际可能返回**的失
 *                           败码（`XfElem_Register` / `XfElem_AskVtable` /
 *                           `XfElem_CheckCaps`）；
 *                        ② **码列口径** = 各入口 `@return` 散文承诺的失败码，
 *                           **并**补本层当前恒返的 `XF_NOT_IMPLEMENTED`（生成桩
 *                           `src/Elem/ElemKernel/Stub.cpp`）⇒ 每行都列该码；
 *                        ③ **码名一律用全名**（带 `XF_` 前缀，裁定 156 ①）。
 *                        ⚠ **纯注释、ABI 中性**：接口、字段、枚举成员均未动。
 *      2026-10-25  rev3  **截面通道 + structSize 向前兼容**（队列项
 *                        `ELEM-BEAM-CONTRACT-BATCH`）：
 *                        ① `XfElemGeom` **末尾追加** `section`（截面属性指针）⇒
 *                           **既有 8 个成员的偏移一个不变** ⇒ 旧族插件照常工作；
 *                           类型取 `const void*`（L5 核心头**不引入同层新头
 *                           依赖** ⇒ 同层互不依赖）⇒ 解释约定见 `Elem/Beam.h`；
 *                        ② `XfElem_Register` 的 `structSize` 判据改为**向前
 *                           兼容**：`< sizeof` ⇒ 按自带长度截断（不读越界）；
 *                           `> sizeof` ⇒ `XF_BAD_PARAM`；**必填槽仍逐槽校验**。
 *                        ⚠ **纯注释、ABI 中性**：接口、字段、枚举成员均未动。
 *============================================================================*/
#ifndef XF_ELEM_ELEMKERNEL_H
#define XF_ELEM_ELEMKERNEL_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Mesh/Mesh.h"

#ifdef __cplusplus
extern "C" {
#endif

/// vtable 契约版本（每次在末尾追加能力时递增，与 structSize 构成双版本门）
#define XF_ELEM_VTABLE_VERSION 1

/* ---- 能力位（只增不减；位号即 ABI，新能力只能取下一个空位） ---- */
#define XF_ELEM_CAP_STIFFNESS   0x0001u  ///< 提供刚度矩阵（缺失 ⇒ 该族不可用于结构）
#define XF_ELEM_CAP_MASS        0x0002u  ///< 提供一致/集中质量矩阵
#define XF_ELEM_CAP_DAMPING     0x0004u  ///< 提供阻尼矩阵（Rayleigh 粘性分量）
#define XF_ELEM_CAP_INTERNAL    0x0008u  ///< 提供内力向量（残差贡献）
#define XF_ELEM_CAP_TRANSPORT   0x0010u  ///< 提供输运项（对流/扩散）
#define XF_ELEM_CAP_NODAL_OUT   0x0020u  ///< 提供节点级输出（外插平均）
#define XF_ELEM_CAP_GAUSS_OUT   0x0040u  ///< 提供积分点级输出（应力/应变）
#define XF_ELEM_CAP_HOURGLASS   0x0080u  ///< 提供沙漏稳定化（减缩积分族）
#define XF_ELEM_CAP_LOCKING     0x0100u  ///< 提供锁定消除（B-bar/混合/减缩）
#define XF_ELEM_CAP_MIDSURFACE  0x0200u  ///< 提供厚壳中面与厚度方向
#define XF_ELEM_CAP_LAYER       0x0400u  ///< 支持层内分解（层状族）

/**
 * @brief 单元几何上下文（由 L3 按单元提供；**不含节点表**）。[STABLE]
 * @note 成员用 `///<` 尾随注释，故不逐字段写 `@param`——它是**出参**结构，
 *       语义由填充它的装配层与各槽的 `@param[in] g` 说明共同界定。
 */
typedef struct XfElemGeom {
    int32_t          nodeNums;     ///< 该单元节点数（族常量）
    int32_t          dofPerNode;   ///< 每节点自由度（3 位移 / 6 壳（厚度向）/ 6 位移+转角（梁）/ 4 声固 / 模态 n×3）
    int32_t          dim;          ///< 族的几何维数（0/1/2/3：点/线/面/体；族静态常量）
    int32_t          layerNums;    ///< 层数（层状族 > 1；其余为 1）
    int32_t          _pad0;        ///< 显式填充至 8 字节对齐
    const XfElemPoint* gp;         ///< 积分点数组（长度 = gpNums × layerNums）
    const double*    thick;        ///< 层厚数组（SI 米；层状/壳族；否则 NULL）
    const double*    dir;          ///< 厚度方向单位向量（3 元素；壳族；否则 NULL）
    const void*      section;      ///< 截面属性指针（梁族：指向 XfBeamSection；其余族为 NULL）
} XfElemGeom;

/// 单元族能力位集（**用于编排期快速过滤，避免逐槽判空**）
typedef struct XfElemCaps {
    uint32_t bits;   ///< XF_ELEM_CAP_* 位或组合
} XfElemCaps;

/**
 * @brief 形函数求值槽（**解析式，不允许用差分近似**）。[STABLE]
 * @param[in]  ctx 族私有上下文。
 * @param[in]  xi  自然坐标（3 元素；面/线单元第三位为 0）。
 * @param[out] n   出参形函数值（长度 ≥ XF_ELEM_MAX_NODE；写前 `nodeNums` 位）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 n。
 * @note 分片值之和恒为 1 是族实现的义务，由单元级单测校验。
 * @see XfElemShapeGradFn()
 */
typedef int32_t (*XfElemShapeEvalFn)(void* ctx, const double xi[3], double* n);

/**
 * @brief 形函数梯度槽（∂N_a/∂ξ_b，行主序：a 节点 × b 方向）。[STABLE]
 * @param[in]  ctx 族私有上下文。
 * @param[in]  xi  自然坐标（3 元素）。
 * @param[out] dn 出参梯度（长度 ≥ 3×XF_ELEM_MAX_NODE）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 dn。
 * @warning **必须解析求导**：差分梯度在近退化单元上误差会被雅可比放大，
 *          表现为"某些单元刚度偏大"的幽灵缺陷。
 * @see XfElemShapeEvalFn()
 */
typedef int32_t (*XfElemShapeGradFn)(void* ctx, const double xi[3], double* dn);

/**
 * @brief 刚度矩阵槽（**缺失即该族不可用于结构分析**）。[STABLE]
 * @param[in]  ctx    族私有上下文。
 * @param[in]  g      几何上下文。
 * @param[in]  matCtx 材料上下文（L6；本层不解释其布局）。
 * @param[in]  state  材料状态（可空；本构为无状态型时忽略）。
 * @param[out] ke     出参刚度（行主序；长度 = dofNums²，dofNums = nodeNums·dofPerNode）。
 * @param[in]  dofNums 单元自由度总数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 ke；材料返回映射失败
 *         返回 `XF_MATL_YIELD`。
 * @note 必须**对称**：装配后的全局矩阵只存下三角，族若产出非对称 K 会被静默
 *       丢一半——单测 `‖K − Kᵀ‖/‖K‖ < 1e-12` 是检出点。
 * @see XfElemInternalForceFn()
 */
typedef int32_t (*XfElemStiffnessFn)(void* ctx, const XfElemGeom* g,
                                     const void* matCtx, const void* state,
                                     double* ke, int32_t dofNums);

/**
 * @brief 内力向量槽（残差贡献）。[STABLE]
 * @param[in]  ctx    族私有上下文。
 * @param[in]  g      几何上下文。
 * @param[in]  matCtx 材料上下文。
 * @param[in]  state  材料状态（可空）。
 * @param[out] fe     出参内力（长度 = dofNums）。
 * @param[in]  dofNums 单元自由度总数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 fe。
 * @note 内力与刚度**必须来自同一求值路径**：分开实现会出现"内力含某项而刚度
 *       不含"的非保守残差，表现为外力为零时仍有位移漂移。
 * @see XfElemStiffnessFn()
 */
typedef int32_t (*XfElemInternalForceFn)(void* ctx, const XfElemGeom* g,
                                          const void* matCtx, const void* state,
                                          double* fe, int32_t dofNums);

/**
 * @brief 质量矩阵槽（可空：空表示该族不提供，走集中质量或缺失）。[STABLE]
 * @param[in]  ctx     族私有上下文。
 * @param[in]  g       几何上下文。
 * @param[in]  rho     材料密度（SI kg/m³）。
 * @param[out] me      出参质量矩阵（行主序；长度 = dofNums²）。
 * @param[in]  dofNums 单元自由度总数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 me。
 * @note **旋转自由度（梁/壳）必须给旋转惯量项**：漏掉它会得到"平动对、
 *       转动不对"的错误瞬态响应，且静力分析完全看不出问题。
 * @see XfElemDampingFn()
 */
typedef int32_t (*XfElemMassFn)(void* ctx, const XfElemGeom* g, double rho,
                                double* me, int32_t dofNums);

/**
 * @brief 阻尼矩阵槽（可空：Rayleigh 粘性分量）。[STABLE]
 * @param[in]  ctx    族私有上下文。
 * @param[in]  g      几何上下文。
 * @param[in]  matCtx 材料上下文（供粘弹性族读内部变量）。
 * @param[out] ce     出参阻尼矩阵（行主序；长度 = dofNums²）。
 * @param[in]  dofNums 单元自由度总数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 ce。
 * @see XfElemMassFn()
 */
typedef int32_t (*XfElemDampingFn)(void* ctx, const XfElemGeom* g,
                                   const void* matCtx, double* ce,
                                   int32_t dofNums);

/**
 * @brief 输运项槽（对流/扩散；可空：空表示该族不支持瞬态输运）。[STABLE]
 * @param[in]  ctx    族私有上下文。
 * @param[in]  g      几何上下文。
 * @param[in]  matCtx 材料上下文（输运系数在此）。
 * @param[in]  field  输运场（温度/浓度/速度；只读）。
 * @param[out] te     出参输运矩阵（行主序；长度 = dofNums²）。
 * @param[in]  dofNums 单元自由度总数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 te。
 * @note 同一个槽服务多种物理（热/流/组分），**靠材料上下文区分**而非靠槽——
 *      增槽的 ABI 代价远大于在材料侧加字段。
 * @see XfElemStiffnessFn()
 */
typedef int32_t (*XfElemTransportFn)(void* ctx, const XfElemGeom* g,
                                     const void* matCtx, const void* field,
                                     double* te, int32_t dofNums);

/**
 * @brief 积分点输出槽（应力/应变/塑性应变率等原始量）。[STABLE]
 * @param[in]  ctx    族私有上下文。
 * @param[in]  g      几何上下文。
 * @param[in]  matCtx 材料上下文。
 * @param[in]  state  材料状态。
 * @param[out] out    出参积分点缓冲（长度 = gpNums × layerNums × itemNums）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 out。
 * @note 这是后处理派生量的**唯一数据来源**：口径（插值/平均/厚度方向）在
 *       `Post/Derived.h` 定义，但原始量在这里产生。
 * @see XfElemNodalOutputFn()
 */
typedef int32_t (*XfElemGaussOutputFn)(void* ctx, const XfElemGeom* g,
                                       const void* matCtx, const void* state,
                                       void* out);

/**
 * @brief 节点输出槽（外插后的平均量）。[STABLE]
 * @param[in]  ctx    族私有上下文。
 * @param[in]  g      几何上下文。
 * @param[in]  out    积分点输出（来自本族上一槽的缓冲）。
 * @param[out] nodal  出参节点级量（长度 ≥ nodeNums × itemNums）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 nodal。
 * @warning **外插不是平均**：二次单元的外插会引入超调，使节点应力高于真实
 *          峰值。峰值评估须另走极值搜索（`15 篇 §4.1`），不得用本槽结果。
 * @see XfElemGaussOutputFn()
 */
typedef int32_t (*XfElemNodalOutputFn)(void* ctx, const XfElemGeom* g,
                                       const void* out, double* nodal);

/**
 * @brief 沙漏稳定化矩阵槽（可空：空表示该族用不到或未实现）。[STABLE]
 * @param[in]  ctx    族私有上下文。
 * @param[in]  g      几何上下文。
 * @param[in]  matCtx 材料上下文。
 * @param[out] kh     出参稳定化矩阵（行主序；长度 = dofNums²）。
 * @param[in]  dofNums 单元自由度总数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 kh。
 * @note 与减缩积分配套：1 点积分的 8 节点六面体有 9 个零能模态，不稳定化会
 *       得到"棋盘"零能解。⚠ 稳定化系数过大 ⇒ 人工能占比升高 ⇒ 临界时间步
 *       骤降，族实现须报告实际系数以便调参（`10 篇` 能量平衡）。
 * @see XfElemLockingElimFn()
 */
typedef int32_t (*XfElemHourglassFn)(void* ctx, const XfElemGeom* g,
                                     const void* matCtx, double* kh,
                                     int32_t dofNums);

/**
 * @brief 锁定消除槽（B-bar/混合/选择性减缩；可空：空表示无此能力）。[STABLE]
 * @param[in]  ctx    族私有上下文。
 * @param[in]  g      几何上下文。
 * @param[in]  matCtx 材料上下文。
 * @param[in,out] state 单元内参数存放区（混合法的 γ_k；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 二次全积分实体单元在弯曲工况下会**锁死**（表现得像很硬）。本槽把
 *       参数在单元内凝聚，**零自由度代价**——这是它优于换单元的关键。
 * @see XfElemHourglassFn()
 */
typedef int32_t (*XfElemLockingElimFn)(void* ctx, const XfElemGeom* g,
                                       const void* matCtx, void* state);

/**
 * @brief 厚壳中面与厚度方向槽（可空：空表示该族不处理厚度）。[STABLE]
 * @param[in]  ctx      族私有上下文。
 * @param[in]  g        几何上下文。
 * @param[out] mid      出参中面坐标（长度 ≥ 3×nodeNums，SI 米）。
 * @param[out] normal   出参厚度方向（长度 ≥ 3×nodeNums，单位向量）。
 * @param[out] thickOut 出参各节点厚度（SI 米；长度 ≥ nodeNums）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 厚度方向是壳计算里**最容易出错的一项**：方向翻转会让弯曲应力符号
 *       整体反号（表现为"结果看起来很合理但符号相反"），故必须由族实现
 *       依节点法向的一致化规则给出，且随形变更新。
 * @see XfElemLayerDecompFn()
 */
typedef int32_t (*XfElemMidSurfaceFn)(void* ctx, const XfElemGeom* g,
                                      double* mid, double* normal,
                                      double* thickOut);

/**
 * @brief 层内分解槽（层状族逐层求值；可空：空表示非层状族）。[STABLE]
 * @param[in]  ctx      族私有上下文。
 * @param[in]  g        几何上下文（`layerNums` 与 `thick` 恒有效）。
 * @param[in]  layer    层序号（0 .. layerNums−1）。
 * @param[in]  matCtx   材料上下文（**可按层不同**：复合壳各层材料不同）。
 * @param[out] gpLocal  出参该层局部积分点缓冲（长度 ≥ gpNums）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 gpLocal；层号越界返回
 *         XF_BAD_PARAM。
 * @note 复合材料层合分析的正确性全靠本槽：各层刚度必须**先按层求逆再组装**
 *       （Reissner 混合变分），直接平均材料矩阵是错的（会低估弯曲刚度）。
 * @see XfElemMidSurfaceFn()
 */
typedef int32_t (*XfElemLayerDecompFn)(void* ctx, const XfElemGeom* g,
                                       int32_t layer, const void* matCtx,
                                       void* gpLocal);

/**
 * @brief 单元族能力契约（**ABI：只在末尾追加**）。[STABLE]
 * @note 成员用 `///<` 尾随注释。追加纪律见文件头：① 在末尾加成员；
 *       ② 递增 `version`；③ 加一个能力位；④ 在本处写明追加原因。
 *       **严禁**删除、重排或修改已有成员的签名（连参数语义都不改）。
 */
typedef struct XfElemVtable {
    int32_t           structSize;   ///< **首字段，必须 == sizeof(XfElemVtable)**
    XfElemType        type;         ///< 本表服务的单元族（注册表键）
    int32_t           version;      ///< 契约版本（与 structSize 构成双版本门）
    int32_t           _pad0;        ///< 显式填充至 8 字节对齐
    const XfElemInfo* info;         ///< 静态描述（指向只读静态表，恒非 NULL）
    const XfElemCaps* caps;         ///< 能力位（编排期过滤用，恒非 NULL）
    void*             ctx;          ///< 族私有上下文（静态数据指针）
    XfElemShapeEvalFn      shapeEval;       ///< 形函数求值（**必填**）
    XfElemShapeGradFn      shapeGrad;       ///< 形函数梯度（**必填**）
    XfElemStiffnessFn      stiffness;       ///< 刚度（**必填**）
    XfElemInternalForceFn  internalForce;   ///< 内力（**必填**）
    XfElemMassFn           mass;            ///< 质量（可空）
    XfElemDampingFn        damping;         ///< 阻尼（可空）
    XfElemTransportFn      transport;       ///< 输运项（可空）
    XfElemGaussOutputFn    gaussOutput;     ///< 积分点输出（可空）
    XfElemNodalOutputFn    nodalOutput;     ///< 节点输出（可空）
    XfElemHourglassFn      hourglass;       ///< 沙漏稳定化（可空）
    XfElemLockingElimFn    lockingElim;     ///< 锁定消除（可空）
    XfElemMidSurfaceFn     midSurface;      ///< 厚壳中面/厚度方向（可空）
    XfElemLayerDecompFn    layerDecomp;     ///< 层内分解（可空）
} XfElemVtable;

/**
 * @brief 注册单元族能力表（进程级，一次性）。[STABLE]
 * @param[in] vt 单元族能力表（**structSize 须 ≤ sizeof(XfElemVtable)**：短表按自带长度截断，长表拒绝）。
 * @return XF_OK；vt 为 NULL 或必需槽（shapeEval/shapeGrad/stiffness/
 *         internalForce）缺失返回 XF_BAD_PARAM；structSize > sizeof(XfElemVtable)
 *         返回 XF_BAD_PARAM；同族重复注册返回 XF_BAD_PARAM；
 *         vtable 自称能力位与实有槽不符返回 XF_BAD_PARAM。
 * @note **同族重复注册被拒**而非覆盖：覆盖会让"两个单元库都注册了 HEX8"的
 *       情形变成静默取后者，而用户以为自己覆盖了前者。
 * @note 注册必须在求解开始前完成（多线程注册无序）。
 * @see XfElem_AskVtable()
 */
XfStatus XfElem_Register(const XfElemVtable* vt);

/**
 * @brief 取单元族能力表（**只读视图**，零拷贝）。[STABLE]
 * @param[in]  type 单元族。
 * @param[out] vt   出参能力表指针（指向内核内只读表，**调用方禁止改写**）。
 * @return XF_OK；type 越界或未注册返回 XF_BAD_PARAM 且不写 vt。
 * @note 视图随注册表生命周期有效（进程级），注册表不再变动时恒有效。
 * @see XfElem_Register()
 */
XfStatus XfElem_AskVtable(XfElemType type, const XfElemVtable** vt);

/**
 * @brief 能力协商（**编排期一次，热路径零次**）。[STABLE]
 * @param[in]  types  本次分析用到的单元族数组（长度 ≥ `typeNums`）。
 * @param[in]  typeNums 单元族个数（≥1）。
 * @param[in]  need   需求能力位（XF_ELEM_CAP_* 或组合）。
 * @param[out] missing 出参缺失能力位（按位或；**必填**，即使为 0）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 missing；存在不可降级
 *         能力缺失返回 `XF_ELEM_NOT_SUPPORTED`（MILD）。
 * @note 可降级能力（沙漏/锁定消除/厚度方向）缺失时**不报错**但应发诊断
 *       NOTE；不可降级能力（刚度/质量/内力）缺失才报错。
 * @warning 调用方**不得**把本函数放进装配循环：它遍历族表并做位运算，
 *          每单元调用一次的开销高于它节省的判空开销。
 * @see XfElem_AskVtable()
 */
XfStatus XfElem_CheckCaps(const XfElemType* types, int32_t typeNums,
                          uint32_t need, uint32_t* missing);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 153 ④ 变体 A）
 *
 *   入口                     失败状态码                                                           出参
 *   ---------------------- --------------------------------------------------------------- ---------
 *   XfElem_Register        XF_BAD_PARAM / XF_NOT_IMPLEMENTED                               保持原值
 *   XfElem_AskVtable       XF_BAD_PARAM / XF_NOT_IMPLEMENTED                               保持原值
 *   XfElem_CheckCaps       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED       保持原值
 *   ---------------------- --------------------------------------------------------------- ---------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：
 *    本头各入口的失败路径**一律不写出参**（出参列恒为「保持原值」）。
 *  · **码列口径** = 各入口 `@return` 散文承诺的失败码，**并**补本层当前
 *    **恒返**的 `XF_NOT_IMPLEMENTED`（实现是生成桩
 *    `src/Elem/ElemKernel/Stub.cpp`）⇒ **每行都列该码**。⚠ 该码是**进度事实**
 *    （入口尚未落地），不是契约破缺；实现落地后若不再返回它，须回头改本表。
 *  · **`XF_ELEM_NOT_SUPPORTED`** = 不可降级能力缺失（族未提供该能力），严重级
 *    MILD；**可降级**能力（沙漏/锁定消除/厚度方向）缺失只置位、**不失败**。
 *  · ⚠ **本层当前不可达**：`XF_ELEM_NOT_SUPPORTED`（实现是生成桩，恒返
 *    `XF_NOT_IMPLEMENTED`）⇒ **保留**以备实现落地后的语义（**不删**：删属改契约）。
 *  · **码名一律用全名**（带 `XF_` 前缀，裁定 156 ①）⇒ 与 `Core/Status.h` 的
 *    段内码表**逐字对得上**，调用方可直接照此写 `switch`（落不进 `default`）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_ELEM_ELEMKERNEL_H */