/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Field.h
 *  模块:   field（L4） / data（场量与自由度映射）
 *  职责:   场量描述、自由度映射契约与并行 halo 交换
 *          （`txt/XF/05_网格与离散化设计.md §6`、`txt/XF/23_确定性与并行模型.md §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **场是 XF 的"一等公民"，一切求解状态都是场**：自由度值、单元求值量、
 *      材料状态、载荷、结果，全部挂在 XfField 上。理由：①它让"解"与"矩阵"
 *      解耦——稀疏求解器只认向量不认识 FEM；②它让并行成为纯数据布局问题
 *      （域=场分片，halo=交换模板）；③它让增量求解、亚步循环、映射插值
 *      （co-simulation）都变成"场的运算"而非特殊分支。
 *      **三种位置（Location）**——本头最重要的分类决策：
 *      · NODE  节点插值（位移、温度、速度）：场向量按节点自由度编号
 *      · GP    积分点（应力、应变、塑性应变率）：**不在场向量里**，而是在
 *               单元求值时临时还原（理由见下）
 *      · CENT 单元中心（CFD 单元量：压力中心值、消化率）：每单元 1 个或 k 个
 *      把 GP 排除在场向量之外是关键决策：千万单元 × 8 积分点 × 12 应力分量
 *      的双精度是 **7.7 GB**，而瞬态动力学要存**每一输出步**的历史应力
 *      （Bauschinger 效应必需）。若 GP 进场向量，历史量与工作集的内存同阶，
 *      且每次增量的读写带宽会把求解器拖垮。改法：GP 只在**当前步**驻留于
 *      单元求值缓存，需要历史时才由后处理按需提取。
 *      **场向量是一段裸数据 + 一张表（table-driven）**：dtype、元素数、
 *      分片偏移、halo 索引全在一张 `XfFieldSpec` 里。这样 L2 稀疏求解器
 *      只认 `XfField` 的数据段，**不认 FEM 的任何概念**，从而彻底解耦。
 *      **确定性保证的落点**：halo 交换在**每个时间步/增量的固定位置**发生，
 *      且交换内容是**打包后的定长记录**（而非指针），交换顺序按域号升序。
 *      ⇒ 同一个输入 + 任意域数 ⇒ 逐位相同。设计理由见 `23 篇 §3`。
 *
 *      **取数能力已下移 L0（ADR-0025）**：`XfField` 的句柄类型与「句柄 → 裸数据段」
 *      的解析能力已下移到 `XF/Core/Field.h`（L0）——L2 的**冻结**入口以 `XfField`
 *      为参数，取数器若只在 L4 则 L2 拿不到裸缓冲（依赖向上，depscan D001）。
 *      ⇒ 本头**保留全部业务语义**，`XfField_Data` 改为**转发**到 L0 的只读视图；
 *      可写通道（`XfField_ViewMut`）只在 L0 且只授予「写自己负责的行区间」。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、core/field、mesh/data
 *  导出:   XfFieldSpec、XfFieldLoc、XfField_Create、
 *          XfField_Data、XfField_AskSpec、XfField_DomainRange、
 *          XfField_HaloExchange、XfField_Clone、XfField_Norm、XfField_Destroy
 *  不变量: 场向量长度恒等于 DofMap 自由度总数；halo 交换后重叠区逐位一致
 *  线程:   拓扑与分片 immutable；数据段由所属域独占写，相邻域可并发读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B2：接缝契约冻结）
 *      2026-10-11  rev2  **首次冻结前的缺陷修正**：①「导出」清单原列有
 *                        `XfField_Scalar` / `XfField_Pack` 两个**从未声明**的
 *                        符号（幽灵 API），改为实际存在的 `XfField_AskSpec` /
 *                        `XfField_DomainRange`；②守卫名按路径派生改为
 *                        `XF_FIELD_FIELD_H`（原 `XF_FIELD_DATA_H` 不符合
 *                        `01 篇 §11.1`，会被门禁 L006 判红）。
 *                        ⚠ 均为**修正**而非新增能力，仍属 0.1.0 的 B2 批次。
 *      2026-10-19  rev3  **转发化**（实施 ADR-0025）：①新增依赖 `core/field`；
 *                        ②`XfField_Data` 改为转发 L0 的 `XfField_View`，
 *                        实现移入 `src/Field/Field/FieldCore.cpp`（真实实现，
 *                        不再是桩）；③**未新增、未删除任何入口**，
 *                        既有签名逐字未动（ADR-0016：已冻结头只增不改）。
 *      2026-10-24  rev4  **新建「失败矩阵」块**（`00 篇 §1.3`；G14 批次
 *                        `S2-FAILMATRIX-BATCH`）：7 个入口逐行列码（散文承诺 +
 *                        本层当前恒返的 `XF_NOT_IMPLEMENTED`）⇒ 纯注释 ⇒
 *                        接口/字段/枚举成员/宏均未动 ⇒ ABI 中性；另订正 rev3
 *                        的实现路径字面（原路径**不存在**）⇒ **行数未变**
 *============================================================================*/
#ifndef XF_FIELD_FIELD_H
#define XF_FIELD_FIELD_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Core/Field.h"   // XfField_View：句柄 → 数据段的解析（ADR-0025）
#include "XF/Mesh/Mesh.h"

#ifdef __cplusplus
extern "C" {
#endif

// `XfField` 的类型声明在 XF/Core/Entity.h（L0 登记），此处不重复

/// 场的数据类型 = L0 的 `XfValueKind`（存储概念，L0 登记，见 `Core/Entity.h`）

/// 场量的挂载位置 [STABLE]
typedef enum XfFieldLoc : int {
    XF_LOC_NODE = 0,  ///< 节点插值（位移/温度/速度）：按节点自由度编号
    XF_LOC_CENT = 1,  ///< 单元中心（CFD 混合未知量）：每单元若干分量
    XF_LOC_GP   = 2   ///< 积分点（应力/应变）：**不常驻场向量**，见文件头说明
} XfFieldLoc;

/// 场描述（建场契约，table-driven）[STABLE]
typedef struct XfFieldSpec {
    int32_t     structSize;    ///< **首字段，必须 == sizeof(XfFieldSpec)**（属 ABI）
    XfFieldLoc  loc;           ///< 挂载位置
    XfValueKind kind;          ///< 数据类型
    int32_t     components;    ///< 每自由度分量数（标量场=1；速度=3；应力=6）
    int64_t     dofNums;       ///< 自由度总数（= XfDofMap_Count 的输出）
    int32_t     domainNums;    ///< 域数（并行分片数）
    int32_t     haloWidth;     ///< halo 宽度（重入次数，通常 0 或 1）
    int32_t     _pad0;         ///< 显式填充至 8 字节对齐
    XfDofMap    dofMap;        ///< 关联自由度映射（须与 dofNums 一致）
} XfFieldSpec;

/**
 * @brief 创建场（按规格分配分片数据段）。[STABLE]
 * @param[in]  arena Arena 作用域（场随分析步分配则用步级 Arena）。
 * @param[in]  spec  场规格（structSize 须等于 sizeof(XfFieldSpec)）。
 * @param[out] field 出参场句柄。
 * @return XF_OK；arena/field 为 NULL 或 spec 非法返回 XF_BAD_PARAM；
 *         内存不足返回 XF_OOM。
 * @note **场随 Arena 走**：整个分析步内的临时场用步级 Arena 一次性回收；
 *       需跨步存活的场（历史结果）由 Result 层用独立 Arena 持有。
 */
XfStatus XfField_Create(XfArena* arena, const XfFieldSpec* spec,
                        XfField* field);

/**
 * @brief 取场的数据段（**零拷贝只读视图**）。[STABLE]
 * @param[in]  field 场句柄。
 * @param[out] data  出参数据指针（元素按 `kind` 解释）。
 * @return XF_OK；field/data 为 NULL 返回 XF_BAD_PARAM；
 *         句柄未绑定数据段返回 XF_STALE_HANDLE。
 * @note 视图随场销毁而失效。求解热路径大量经此取数，**不得**在循环内反复
 *       调用（每次都要过判码）——正确用法是循环外取一次指针。
 * @note **转发实现**（ADR-0025）：本入口的数据段解析能力已下移 L0，
 *       本函数转发 `XF/Core/Field.h` 的 `XfField_View`（只读通道）。
 *       需要**长度**或**值类型**时用 L0 的 `XfField_View`；
 *       需要**可写**视图时用 L0 的 `XfField_ViewMut`（计算通道）。
 * @see XfField_View(), XfField_ViewMut()
 */
XfStatus XfField_Data(XfField field, const void** data);

/**
 * @brief 取场的规格副本。[STABLE]
 * @param[in]  field 场句柄。
 * @param[out] spec  出参规格。
 * @return XF_OK；field/spec 为 NULL 返回 XF_BAD_PARAM。
 */
XfStatus XfField_AskSpec(XfField field, XfFieldSpec* spec);

/**
 * @brief 场域（仅本域持有的连续片段，**可写**）。[STABLE]
 * @param[in]  field   场句柄。
 * @param[in]  domainId 域号（0 .. domainNums-1）。
 * @param[out] begin   出参起始自由度下标（可空）。
 * @param[out] count   出参分量个数（可空）。
 * @return XF_OK；域号越界返回 XF_BAD_PARAM。
 * @note [begin, begin+count) 是该域的**独占写**区；halo 宽度的重叠区在
 *       此段**之外**，只能经 XfField_HaloExchange 更新。
 */
XfStatus XfField_DomainRange(XfField field, int32_t domainId, int64_t* begin,
                             int64_t* count);

/**
 * @brief halo 交换（打包→邻域通信→解包，**顺序按域号升序以保确定性**）。[STABLE]
 * @param[in] field   场句柄。
 * @param[in] comm    通信器（NULL 表示单域无操作）。
 * @param[in] execFn  执行器（与 comm 二选一；两者皆 NULL 视作单域）。
 * @return XF_OK；通信未完成返回 XF_INVALID_DATA（**这会破坏确定性**，属错误）。
 * @note 交换内容是**定长记录**（每个重入自由度的固定分量数），故交换顺序
 *       不影响结果——这是"确定性"能够在通信存在时仍然成立的前提。
 *       详见 `23 篇 §3.2`。
 */
XfStatus XfField_HaloExchange(XfField field, void* comm, void* execFn);

/**
 * @brief 场克隆（同规格新分配，内容复制）。[STABLE]
 * @param[in]  arena 目标 Arena。
 * @param[in]  src   源场。
 * @param[out] dst   出参新场。
 * @return XF_OK；arena/dst 为 NULL 或 src 非法返回 XF_BAD_PARAM。
 * @note 增量求解的"上一个收敛解"即用本入口产生——它必须是**显式克隆**
 *       而非视图，否则下一步会覆盖掉回滚所需的基线。
 */
XfStatus XfField_Clone(XfArena* arena, XfField src, XfField* dst);

/**
 * @brief 场范数（**按固定分块顺序归约**，保证跨线程一致）。[STABLE]
 * @param[in]  field 场句柄。
 * @param[in]  order 范数类型（0 = L1；1 = L2）。
 * @param[out] value 出参范数值。
 * @return XF_OK；field/value 为 NULL 或 order 越界返回 XF_BAD_PARAM。
 * @note L2 归约按域号升序、分片内按自由度升序，**不使用并行归约树**——
 *       归约树随线程数改变加法次序，结果就不确定了。代价是本函数串行化，
 *       故调用点应在热路径之外（收敛判据等）。
 */
XfStatus XfField_Norm(XfField field, int32_t order, double* value);

/**
 * @brief 销毁场句柄（引用计数归零时释放数据段）。[STABLE]
 * @param[in] field 场句柄；空句柄为无操作。
 */
void XfField_Destroy(XfField field);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；G14 批次 `S2-FAILMATRIX-BATCH` 新建块）
 *
 *   入口                    失败状态码                                                       出参
 *   --------------------- ----------------------------------------------------------- ---------
 *   XfField_Create        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OOM                  保持原值
 *   XfField_Data          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_STALE_HANDLE         保持原值
 *   XfField_AskSpec       XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfField_DomainRange   XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfField_HaloExchange  XF_NOT_IMPLEMENTED / XF_INVALID_DATA                        本入口不出参
 *   XfField_Clone         XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfField_Norm          XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   --------------------- ----------------------------------------------------------- ---------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：
 *    本头各入口的失败路径**一律不写出参**（`XfField_Create` 失败时 `field` 保持
 *    调用方原值；`XfField_Data` 失败时 `data` 保持原值）。
 *  · **码列口径** = 各入口 `@return` 散文**明文承诺**的失败码，**并**补 `XF_NOT_IMPLEMENTED`
 *    ⇒ 散文 / 矩阵 / 实现三层一致（逐行对齐口径，同 `Solver/Fatigue.h`）。
 *  · ⚠ **`XF_NOT_IMPLEMENTED` 是本头当前的事实**：本头 8 个入口中**仅 `XfField_Data`
 *    已有真实实现**（`src/Field/Field/FieldCore.cpp`，转发 L0 的 `XfField_View`），其余
 *    7 个仍是生成桩（`src/Field/Field/Stub.cpp`，恒返该码）⇒ 表中列它是**面向未来的
 *    正确写法**（桩换成真实实现后该码即退场，**不删码**——删属改契约）。
 *  · `XF_STALE_HANDLE` = 场句柄**未绑定数据段**（`XfField_Data`）；`XF_OOM` = 内存不足
 *    （`XfField_Create`）；`XF_INVALID_DATA` = 通信未完成（`XfField_HaloExchange`）——
 *    **这会破坏确定性**，属错误（数值失败 ≠ 内核失败）；`XF_BAD_PARAM` = 参数本身非法
 *    （`arena`/`field`/`dst` 为 NULL、`spec` 非法、`order` 越界、域号越界）。
 *  · ⚠ **`XfField_HaloExchange` 不列 `XF_BAD_PARAM`**：其 `@return` **只承诺**
 *    `XF_INVALID_DATA`（散文未提该码）⇒ 按「**只有 `@return` 散文算承诺**」的口径不列
 *    ⇒ **提请负责人确认是否补写**（本批**不改散文**）。
 *  · `XfField_HaloExchange` **没有出参** ⇒ 该行出参列记「本入口不出参」；
 *    `XfField_Destroy` 是 **`void` 入口**：**没有失败码**（空句柄 = 无操作）⇒
 *    **不进本表**（`Linalg/Sparse.h` 的 `XfMat_Destroy` 同款处置：void 入口一律不入
 *    失败矩阵）。
 *  · 本表**不列** `XF_OK`（失败矩阵只列失败码）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_FIELD_FIELD_H */
