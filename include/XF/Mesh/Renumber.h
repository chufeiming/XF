/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Renumber.h
 *  模块:   mesh（L3） / renumber（编号重排与填充缩减排序）
 *  职责:   节点/单元/DOF 重编号、AMD·COLAMD·RCM·ND 填充缩减排序、
 *          带宽与 profile 报告（`txt/XF/05_网格与离散化设计.md §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **四个重排目标不可混为一谈**（§6.1）：带宽最小化（Cuthill–McKee 系）
 *      优化的是带状存储的时间/内存；填充最小化（AMD/COLAMD/ND）优化的是
 *      直解因子的大小与时间；二者由不同算法、不同判据决定。把它们合成一个
 *      "排序"参数，是本层最容易犯的接口错误——调用方以为自己要了带宽优化，
 *      实际拿到的是填充优化。
 *
 *      **XF 只提供填充缩减排序，不提供带宽优化**：XF 的求解后端
 *      （`Sparse.h` 的 `XfSolverKind`）全部是稀疏格式，带状存储对 3D CAE
 *      的问题规模不适用（§6.1）。RCM 保留在枚举里是因其为规则网格提供
 *      快速路径与诊断对照，**不作为默认**——把它设为默认等于宣传一个 XF
 *      用不上的收益。
 *
 *      **确定性写进契约而非靠运气**：重排单线程（§14 表），且所有排序的
 *      打破平局规则显式给出（`04 篇 §5.4` 同源纪律：任何排序都必须有全序
 *      打破规则）。本头提供 `orderSignature`（置换向量的纯函数签名）让调用
 *      方**可断言**逐位一致，而不是"相信它是确定的"。
 *
 *      **重排输出新网格**：与修复同因——`Mesh.h` rev4 的口径是拓扑 immutable、
 *      重排属建模期操作并产出新句柄，而
 *      §6.3 第 ⑥ 条要求"重建所有 CSR 邻接与 DOF 映射"。置换必须在**所有**
 *      表上同时应用，只改其中一张是小网格上不易察觉的经典 bug（表现为
 *      "单元与节点编号对不上"）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh、core/status、core/entity、core/mem
 *  导出:   XfOrderMethod、XfRenumberTarget、XfRenumberOpts、XfRenumberReport、
 *          XfRenumber_Defaults、XfMesh_Renumber、XfMesh_RenumberDof、
 *          XfDofMap_AskPermutation、XfDofMap_AskDomainRange、XfDofMap_AskProfile、
 *          XfMesh_AskPermutation、XfMesh_AskProfile
 *  不变量: perm 与 permInv 互为双射（perm[permInv[k]] == k）；域连续化时每域
 *          占一个连续区间（ADR-05-4）；同一输入的 orderSignature 恒相同；
 *          全部只读视图按**拓扑世代**有效，跨建模期操作后须比对 `XfMesh_AskGen`
 *  线程:   ctx-confined（重排单线程且独占 opts->arena；完成后置换视图可并发读）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B11：L3 网格加工工具链——重排）
 *      2026-10-24  rev2  **新建「失败矩阵」块**（`00 篇 §1.3`；G14 批次
 *                        `S2-FAILMATRIX-BATCH`）：8 个入口逐行列码（散文承诺 +
 *                        本层当前恒返的 `XF_NOT_IMPLEMENTED`）⇒ 纯注释 ⇒
 *                        接口/字段/枚举成员/宏均未动 ⇒ ABI 中性
 *============================================================================*/
#ifndef XF_MESH_RENUMBER_H
#define XF_MESH_RENUMBER_H

#include "XF/Mesh/Mesh.h"
#include "XF/Core/Status.h"
#include "XF/Core/Entity.h"   // XfDofMap（自由度的所有权仍属 Mesh.h，此处只取名字）
#include "XF/Core/Mem.h"      // XfArena

#ifdef __cplusplus
extern "C" {
#endif

/// 排序方法（**默认用 AUTO**：按维数与域数选，§6.3 步 2）[STABLE]
typedef enum XfOrderMethod : int {
    XF_ORDER_NATURAL = 0,  ///< 保持导入序（退化兜底/一次性检查，不优化任何目标）
    XF_ORDER_AMD     = 1,  ///< 近似最小度（**对称模式主路径**，3D 默认）
    XF_ORDER_COLAMD  = 2,  ///< 列近似最小度（非对称模式）
    XF_ORDER_RCM     = 3,  ///< 反向 Cuthill–McKee（**优化带宽**；规则网格快速路径）
    XF_ORDER_ND      = 4,  ///< 嵌套剖分（二维网格主路径，同时供分区粗分）
    XF_ORDER_AUTO    = 5   ///< 自动：二维→ND；三维→AMD（多域时先用 ND 粗分区）
} XfOrderMethod;

/// 重排对象（**三种对象、三个图**，不可混用）[STABLE]
typedef enum XfRenumberTarget : int {
    XF_RENUM_NONE = 0,  ///< 不重排（仅统计 profile）
    XF_RENUM_NODE = 1,  ///< 节点重编号（图 = 单元邻接的节点投影）
    XF_RENUM_ELEM = 2,  ///< 单元重编号（图 = 共面/共边的单元邻接）
    XF_RENUM_DOF  = 3   ///< 自由度重编号（图 = 稀疏模式的对称模式）
} XfRenumberTarget;

/// 重排选项（**structSize 门**：未知尾字段按本结构长度截断）[STABLE]
typedef struct XfRenumberOpts {
    int32_t  structSize;       ///< **首字段，必须 == sizeof(XfRenumberOpts)**
    XfArena* arena;            ///< 建模期 Arena（置换表与输出网格分配在其上）
    int32_t  method;           ///< XfOrderMethod 取值
    int32_t  target;           ///< XfRenumberTarget 取值（XF_RENUM_DOF 时本字段被忽略）
    int32_t  domainNums;       ///< 域数（1 = 单域；>1 时按 ADR-05-4 做域连续化）
    int32_t  domainContiguous; ///< 1 = 每域占一个连续 DOF 区间（ADR-05-4，默认 1）
    int32_t  bandLimit;        ///< RCM 专用：目标带宽上限（0 = 不限，仅影响 RCM）
    int32_t  _pad0;            ///< 显式填充至 8 字节对齐
} XfRenumberOpts;

/// 重排报告（**重排前后对照**，供基准与验收引用）[STABLE]
typedef struct XfRenumberReport {
    int32_t method;            ///< 实际采用的 XfOrderMethod（AUTO 时为展开后的方法）
    int32_t domainNums;        ///< 实际域数
    int64_t itemNums;          ///< 被重排的实体数（节点/单元/DOF）
    int64_t movedItems;        ///< 编号发生变化的实体数（置换非恒等时的个数）
    int64_t bandwidthBefore;   ///< 重排前带宽 `max|i−j|`（按定义即 profile 的峰）
    int64_t bandwidthAfter;    ///< 重排后带宽
    int64_t profileBefore;     ///< 重排前 profile（各行 max|i−j| 之和）
    int64_t profileAfter;      ///< 重排后 profile
    double  bandwidthRatio;    ///< 带宽缩减比 = before/after（>1 表示改善；无改善时 1）
    int64_t fillBefore;        ///< 重排前填充预估（按图度数和的 1/2 上界估，单位 nnz）
    int64_t fillAfter;         ///< 重排后填充预估
    uint64_t orderSignature;   ///< 置换向量的 FNV-1a 64 签名（**确定性断言用**）
} XfRenumberReport;

/**
 * @brief 填充重排选项默认值（`XF_ORDER_AUTO` + 域连续化开启）。[STABLE]
 * @param[out] opts 出参选项。
 * @return XF_OK；opts 为 NULL 返回 XF_BAD_PARAM 且**不写**出参。
 * @note `opts->arena` **不会被本函数填**（XF 无全局状态，没有"当前 Arena"）：
 *       调用方必须自己填，且其寿命须长于输出网格与置换视图。
 * @see XfMesh_Renumber()
 */
XfStatus XfRenumber_Defaults(XfRenumberOpts* opts);

/**
 * @brief 节点/单元重编号（**另建**重排后的网格）。[STABLE]
 * @param[in]  src    源网格（**全程不被修改**）。
 * @param[in]  opts   重排选项（NULL 视为 `XF_RENUM_NONE`，即只统计不重排）。
 * @param[out] out    出参重排后网格句柄。
 * @param[out] report 出参报告（可空）。
 * @return XF_OK；参数非法（arena 为 NULL、method/target 越界）返回
 *         XF_BAD_PARAM；`opts->target == XF_RENUM_DOF` 返回 XF_BAD_PARAM
 *         （DOF 重排请用 `XfMesh_RenumberDof`，其图不是本入口的图）；
 *         Arena 不足返回 XF_OOM。
 * @note **置换在所有表上同时应用**（§6.3）：单元→节点、面→单元、面→节点、
 *       边表、节点/单元属性表一律重建。这是"另建网格"而非"改一张表"的
 *       根本原因——漏改任一张的典型症状是小网格上一切正常、大网格上
 *       单元与节点编号对不上。
 * @note **确定性**：本入口单线程，且契约要求所有排序的打破平局规则显式化。
 *       同一输入多次运行给出逐位相同的置换，可用 `report->orderSignature`
 *       断言（§16 的 TBD-05-11 即以比对该签名为准）。
 * @warning **不得宣称"置换与输入编号无关"**：把结构化 HEX8 的编号打乱后
 *          （基准 GM-02），AMD 的消除树随之改变，给出的置换**向量**必然不同，
 *          收敛的是 fill/profile 的**量级**。把它写成"与输入顺序无关"会诱使
 *          实现者去做一次没有收益的规范化预处理。
 * @see XfMesh_AskPermutation(), XfRenumber_Defaults()
 */
XfStatus XfMesh_Renumber(XfMesh src, const XfRenumberOpts* opts, XfMesh* out,
                         XfRenumberReport* report);

/**
 * @brief 自由度编号重排（fill-reducing ordering 的**主用途**）。[STABLE]
 * @param[in]  src    源 DOF 映射（**不被修改**；immutable 语义）。
 * @param[in]  opts   重排选项（`target` 字段被忽略，一律按 DOF 图处理）。
 * @param[out] out    出参重排后的 DOF 映射句柄。
 * @param[out] report 出参报告（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；method 为 XF_ORDER_NATURAL 时
 *         返回 XF_NOT_IMPLEMENTED（**MILD**：不做优化的恒等置换没有意义，
 *         宁可不产出，也不让调用方误以为拿到了优化结果）；Arena 不足返回 XF_OOM。
 * @note 对称模式用 AMD、非对称模式用 COLAMD（§6.2）：COLAMD 假定矩阵的
 *       每一列独立，故对非对称系统给出更少的填充，代价是对对称系统会明显
 *       变差——用错模式是本层最常见的效果损失来源。
 * @note 域连续化（ADR-05-4）是本入口的**硬约束**：`Field.h` 的
 *       `XfField_DomainRange` 要求每域一个独占的连续写区，若 DOF 交错编排，
 *       halo 与域内私写全部失效。故 `opts->domainNums > 1` 时按域切段，
 *       **段内**保持 AMD 的局部最优（跨域重排会破坏域内填充优势）。
 * @warning 重排后旧 DOF 映射的编号**全部失效**：结果场必须经
 *          `XfDofMap_AskPermutation` 的反向置换回映射，否则结果会张冠李戴
 *          且不报任何错。
 * @see XfDofMap_AskPermutation()
 */
XfStatus XfMesh_RenumberDof(XfDofMap src, const XfRenumberOpts* opts,
                            XfDofMap* out, XfRenumberReport* report);

/**
 * @brief 查询网格置换向量的只读视图（旧号→新号与其逆）。[STABLE]
 * @param[in]  mesh     网格句柄（从未重排过时返回恒等置换视图）。
 * @param[out] perm     出参视图（元素为新号，`perm[oldId] = newId`；长度 = `nums`）。
 * @param[out] permInv  出参视图（元素为旧号，`permInv[newId] = oldId`）。
 * @param[out] nums     出参元素数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 两个视图**互为双射**，且 `perm[permInv[k]] == k` 恒成立；反向置换是
 *       结果场回映射的唯一依据（§6.3 第 ⑤ 条），故必须与正向一起交付——
 *       只给一个方向就是让调用方自己实现一次可能出错的双射求逆。
 * @warning 视图指向网格内部存储，禁止改写，随 `XfMesh_Destroy` 失效；
 *          **跨建模期操作后同样失效**（用 `XfMesh_AskGen` 判定）。
 * @see XfMesh_Renumber()
 */
XfStatus XfMesh_AskPermutation(XfMesh mesh, const int64_t** perm,
                               const int64_t** permInv, int64_t* nums);

/**
 * @brief 查询 DOF 置换向量的只读视图（旧号→新号与其逆）。[STABLE]
 * @param[in]  dofMap   DOF 映射句柄。
 * @param[out] perm     出参视图（长度 = `nums`）。
 * @param[out] permInv  出参视图（长度 = `nums`）。
 * @param[out] nums     出参元素数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note DOF 置换随 `XfDofMap` 销毁而失效；重排后的 DOF 映射持有新置换，
 *         旧映射的置换视图**不可**再用于回映射。结果场回映射（`15 篇`）是它的
 *       主用途，序列化落盘亦用它（XCM 的 `PERM` 块，见 §11.1）。
 * @warning 视图只读；**不得**据它推断节点号——DOF 号与节点号只在节点式
 *         场族下同序，单元式/混合式场族下二者无固定关系。
 * @see XfMesh_RenumberDof()
 */
XfStatus XfDofMap_AskPermutation(XfDofMap dofMap, const int64_t** perm,
                                 const int64_t** permInv, int64_t* nums);

/**
 * @brief 查询网格当前编号下的带宽与 profile（**不重排，纯查询**）。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[out] bandwidth 出参带宽 `max_{非零 (i,j)} |i−j|`（可空）。
 * @param[out] profile   出参 profile `Σ_i max_j |i−j|`（各行带宽之和，可空）。
 * @return XF_OK；参数非法（mesh 为空句柄或两个出参均为 NULL）返回 XF_BAD_PARAM。
 * @note 两个出参均为空指针时视为无意义调用，返回 XF_BAD_PARAM 且不写出参。
 * @note 图的定义随 `opts->target`：DOF 图取稀疏模式的对称模式，单元图取
 *       共面邻接，节点图取单元邻接的节点投影。本入口默认按**单元图**统计，
 *       因为它是唯一不依赖 DOF 映射、不受分析类型影响的图——这也是它能当
 *       基准量的原因。
 * @warning profile 与 bandwidth 是**结构量**：它们与矩阵数值无关，故对同一
 *          编号在任何分析类型下都相同；若某次重排"改善了"它，说明改的是编号
 *          而不是求解器。
 * @see XfMesh_Renumber()
 */
XfStatus XfMesh_AskProfile(XfMesh mesh, int64_t* bandwidth, int64_t* profile);

/**
 * @brief 查询 DOF 的域连续区间（**ADR-05-4 的落地点**）。[STABLE]
 * @param[in]  dofMap   DOF 映射句柄。
 * @param[in]  domainId 域号（0 起；须 < 该映射的域数）。
 * @param[out] begin    出参该域的起始 DOF 号（含）。
 * @param[out] count    出参该域的 DOF 数。
 * @return XF_OK；参数非法（dofMap 为空句柄、出参为 NULL、域号越界）返回
 *         XF_BAD_PARAM。
 * @note **这组区间必须逐字交给 L4 的域范围**：每域一个**连续**区间是该域的
 *       独占写区（`Field.h` 的 `XfField_DomainRange`）。DOF 一旦交错编排，
 *       halo 重叠区与域内私写**全部失效**——且失效方式是静默的数据竞争。
 * @note 域内 DOF 序由填充缩减排序给出（`05 篇 §5.3` 第 ③ 步），故区间内部
 *       仍保持 AMD 的局部最优，跨域不做重排。
 * @warning 单域模型（`domainNums == 1`）返回 `[0, dofNums)`；调用方**不要**
 *          为单域特判——那会让"后来加了并行域"的版本在旧调用方处崩掉。
 * @see XfMesh_RenumberDof()
 */
XfStatus XfDofMap_AskDomainRange(XfDofMap dofMap, int32_t domainId,
                                 int64_t* begin, int64_t* count);

/**
 * @brief 查询 DOF 编号下的带宽与 profile（**不重排，纯查询**）。[STABLE]
 * @param[in]  dofMap    DOF 映射句柄。
 * @param[out] bandwidth 出参带宽 `max_{非零 (i,j)} |i−j|`（可空）。
 * @param[out] profile   出参 profile `Σ_i max_j |i−j|`（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 与 `XfMesh_AskProfile` 的区别是**图不同**：本入口取稀疏模式的对称模式
 *       （自由度图），而后者取单元图。填充/带宽的故事讲的是自由度图，
 *       故重排效果的验收应以本入口为准——单元图的 profile 只是为了在没有
 *       DOF 映射时也能取一个与场族无关的基线。
 * @note 本入口是**比较两次重排**的标准量：同一模型两次重排的 profile 之比
 *       即填充缩减收益，而与模型单位、域划分均无关。
 * @see XfMesh_AskProfile()
 */
XfStatus XfDofMap_AskProfile(XfDofMap dofMap, int64_t* bandwidth,
                             int64_t* profile);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；G14 批次 `S2-FAILMATRIX-BATCH` 新建块）
 *
 *   入口                       失败状态码                                                       出参
 *   ------------------------ ----------------------------------------------------------- ---------
 *   XfRenumber_Defaults      XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_Renumber          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OOM                  保持原值
 *   XfMesh_RenumberDof       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OOM                  保持原值
 *   XfMesh_AskPermutation    XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfDofMap_AskPermutation  XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_AskProfile        XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfDofMap_AskDomainRange  XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfDofMap_AskProfile      XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   ------------------------ ----------------------------------------------------------- ---------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：
 *    本头各入口的失败路径**一律不写出参**（`XfMesh_Renumber` 失败时 `out` 保持
 *    原值；置换视图改由 `XfMesh_AskPermutation` 等只读入口事后查询）。
 *  · **码列口径** = 各入口 `@return` 散文**明文承诺**的失败码，**并**补 `XF_NOT_IMPLEMENTED`
 *    ⇒ 散文 / 矩阵 / 实现三层一致（逐行对齐口径，同 `Solver/Fatigue.h`）。
 *  · ⚠ **`XF_NOT_IMPLEMENTED` 是本头当前的事实**：本头 8 个入口中**仅
 *    `XfRenumber_Defaults` 已有真实实现**（`src/Mesh/Renumber/RenumberDefaults.cpp`），
 *    其余 7 个仍是生成桩（`src/Mesh/Renumber/Stub.cpp`，恒返该码）⇒ 表中列它是**面向
 *    未来的正确写法**（桩换成真实实现后该码即退场，**不删码**——删属改契约）。
 *  · `XF_OOM` = Arena 配额不足（重排在建模期 Arena 上分配置换表与输出网格）；
 *    `XF_NOT_IMPLEMENTED` = **MILD**：`XF_RENUM_DOF` 目标请改用 `XfMesh_RenumberDof`，
 *    `method == XF_ORDER_NATURAL` 时**不产出**不做优化的恒等置换（宁可不产出，也不让
 *    调用方误以为拿到了优化结果）；`XF_BAD_PARAM` = 参数本身非法（`arena` 为 NULL、
 *    `method`/`target` 越界、两个出参均为 NULL、域号越界）。
 *  · 本表**不列** `XF_OK`（失败矩阵只列失败码）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MESH_RENUMBER_H */