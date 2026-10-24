/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Repair.h
 *  模块:   mesh（L3） / repair（网格修复）
 *  职责:   重复节点合并、退化单元处置、自由边标记、连通域标记，
 *          并给出逐类计数与可审计的变换日志（`05 篇 §9`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **修复输出新网格，不就地改写**：源网格保持 `Mesh.h` rev4 的不变量
 *      （拓扑 immutable，重排/缝合/修复属建模期操作，产出新句柄），修复的
 *      产物是另建的一个 `XfMesh`。理由不是保守，而是那条不变量的直接推论：
 *      修复流水线步骤①改变节点集、步骤③改变单元集，二者都不是派生索引，
 *      无法在不动连接表的前提下表达。调用方持有源网格，出错时模型原样还在。
 *
 *      **只自动执行低风险动作**：翻转单元定向、合并重合节点属"按用户意图
 *      还原模型"；塌陷、删除、改单元族属"替用户做工程判断"。后者一律**只
 *      报告不执行**（`05 篇 §9.4`）——一次自动塌陷改掉 100 个单元，用户若
 *      只看到最终网格根本察觉不到，这正是变换日志必须可审计的原因（§9.6）。
 *
 *      **一轮不循环**：修复可能暴露新问题（合并节点后出现零体积单元），
 *      而循环的终止性无法证明，且会把"用户需要决定的拓扑变更"自动化。
 *      故流水线**只跑一轮**，剩余问题如实登记为待决项（§9.6 第 ② 条）。
 *
 *      **合并容差是绝对容差，且语义只有一条**：两节点合并当且仅当
 *      `|xa − xb| ≤ weldTol`。相对容差**不参与**——它依赖包围盒，随模型
 *      平移而改变，会让"同一几何、不同建模原点"得到不同的合并结果
 *      （ADR-05-6：分区与变换都不得改变任何容差或数值结果）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh、mesh/sew、core/status、core/entity、core/mem、math/value
 *  导出:   XfRepairStep、XfRepairAction、XfRepairOpts、XfRepairLog、
 *          XfRepairPending、XfRepairReport、XfRepair_Defaults、XfMesh_Repair、
 *          XfMesh_AskRepairLog、XfMesh_AskMergedNodes、XfMesh_AskNodeMap、
 *          XfMesh_AskPendingActions、XfMesh_AskDegenerateElems、
 *          XfMesh_AskRegionId
 *  不变量: 源网格在调用全程不被修改；输出网格的节点号 = 源节点号的代表元
 *          映射（代表元恒取簇内最小节点号）；日志条目按 (step, 实体号升序)
 *          排列且上限截断时 truncated 置 1；本头全部只读视图按**拓扑世代**有效，
 *          跨建模期操作后须比对 `XfMesh_AskGen`（`Mesh.h` rev4 的视图失效判据）
 *  线程:   ctx-confined（opts->arena 独占；同一源网格不得并发修复）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B11：L3 网格加工工具链——修复）
 *      2026-10-24  rev2  **新建「失败矩阵」块**（`00 篇 §1.3`；G14 批次
 *                        `S2-FAILMATRIX-BATCH`）：8 个入口逐行列码（散文承诺 +
 *                        本层当前恒返的 `XF_NOT_IMPLEMENTED`）⇒ 纯注释 ⇒
 *                        接口/字段/枚举成员/宏均未动 ⇒ ABI 中性
 *============================================================================*/
#ifndef XF_MESH_REPAIR_H
#define XF_MESH_REPAIR_H

#include "XF/Mesh/Mesh.h"
#include "XF/Mesh/Sew.h"     // 步骤②的缝合入口与破面清单（XF_MESH_NOT_SEWN）
#include "XF/Core/Status.h"
#include "XF/Core/Entity.h"
#include "XF/Core/Mem.h"     // XfArena：修复的临时表与输出网格都分配在其上
#include "XF/Math/Value.h"   // XfTolSet：合并容差的唯一来源

#ifdef __cplusplus
extern "C" {
#endif

/// 修复流水线的步骤（**顺序不可交换**，§9.1）[STABLE]
typedef enum XfRepairStep : int {
    XF_REPAIR_STEP_NONE      = 0,  ///< 无步骤（占位值；0 不参与流水线）
    XF_REPAIR_STEP_WELD      = 1,  ///< ①重复节点合并（**改变节点集**）
    XF_REPAIR_STEP_SEW       = 2,  ///< ②自由边/重复面检测与缝合（**改变面表**）
    XF_REPAIR_STEP_DEGEN     = 3,  ///< ③退化单元处置（**改变单元集**）
    XF_REPAIR_STEP_ORIENT    = 4,  ///< ④面定向传播（**改变定向记录**）
    XF_REPAIR_STEP_REGION    = 5,  ///< ⑤连通域分析（**只产生标记**）
    XF_REPAIR_STEP_QUALITY   = 6   ///< ⑥质量重算与分级（**只产生分级**）
} XfRepairStep;

/// 单个修复动作的处置方式（**报告与执行的分离在此成码**）[STABLE]
typedef enum XfRepairAction : int {
    XF_REPAIR_ACT_NONE       = 0,  ///< 无动作
    XF_REPAIR_ACT_AUTO       = 1,  ///< **已自动执行**（低风险：翻转、节点合并）
    XF_REPAIR_ACT_REPORT     = 2,  ///< **只报告未执行**（高风险：塌陷/删除/改族）
    XF_REPAIR_ACT_REJECTED   = 3   ///< 已拒绝执行（opts->autoLowRisk 为 0 时的低风险动作）
} XfRepairAction;

/// 修复选项（**structSize 门**：未知尾字段按本结构长度截断）[STABLE]
typedef struct XfRepairOpts {
    int32_t  structSize;    ///< **首字段，必须 == sizeof(XfRepairOpts)**
    XfArena* arena;         ///< 建模期 Arena（临时表与输出网格都分配在其上，**不得用步级 Arena**）
    double   weldTol;       ///< 节点合并**绝对**容差 [m]；语义见 `XfMesh_Repair` 的 @note
    int32_t  runWeld;       ///< 1 = 执行步骤①；0 = 跳过
    int32_t  runSew;        ///< 1 = 执行步骤②；0 = 跳过
    int32_t  runDegenerate; ///< 1 = 执行步骤③（仅低风险动作自动执行）
    int32_t  runRegions;    ///< 1 = 执行步骤⑤连通域标记；0 = 跳过
    int32_t  autoLowRisk;   ///< 1 = 自动执行低风险动作；0 = 一律只报告
    int32_t  maxLogNums;    ///< 变换日志条目上限（0 = 内核默认 256；<0 非法）
} XfRepairOpts;

/// 变换日志条目（**可审计**：用户据此逐条核对模型被改了哪里，§9.6）[STABLE]
typedef struct XfRepairLog {
    int32_t step;           ///< XfRepairStep：发生在哪一步
    int32_t action;         ///< XfRepairAction：执行了还是只报告了
    int32_t targetNums;     ///< 本条涉及的实体数
    int32_t _pad0;          ///< 显式填充，保证 measuredDelta 8 字节对齐
    double  measuredDelta;  ///< 实测变化量（长度型给节点合并的最大位移 [m]；否则给 0）
} XfRepairLog;

/// 待用户决定的修复项（**"只报告不执行"的清单**，§9.4/§9.7）[STABLE]
typedef struct XfRepairPending {
    int64_t elemId;    ///< 单元号（退化类）/ 边首节点号（短边类）
    int32_t step;      ///< XfRepairStep：建议在哪一步处置
    int32_t kind;      ///< 退化类型：0=零体积 1=负雅可比 2=扁平 3=SLIVER 4=短边 5=零长边
    int32_t metric;    ///< 触发判据的指标序号（0=skew 1=J_ratio 2=aspect 3=|det J|）
    double  value;     ///< 实测值（长度类给边长 [m]；其余无量纲）
} XfRepairPending;

/// 修复报告（**逐类计数**：每一类都能与日志条目数对上）[STABLE]
typedef struct XfRepairReport {
    int32_t logTruncated;      ///< 1 = 日志条目超出 maxLogNums 被截断
    int32_t pendingUserAction; ///< 1 = 存在"只报告未执行"的高风险项
    int64_t srcNodeNums;       ///< 源节点数
    int64_t srcElemNums;       ///< 源单元数
    int64_t outNodeNums;       ///< 输出节点数（= srcNodeNums − mergedNodeNums）
    int64_t mergedNodeNums;    ///< 被合并掉的节点数（映射到代表元的节点）
    int64_t mergedPairNums;    ///< 参与合并判定的节点对数
    int64_t flippedElemNums;   ///< 已自动翻转定向的单元数
    int64_t freeEdgeNums;      ///< 自由边数（**开边界是正常的**，非错误）
    int64_t zeroEdgeNums;      ///< 零长边数（退化，须用户决定）
    int64_t shortEdgeNums;     ///< 短边数（建议塌陷，默认不执行）
    int64_t degenerateElemNums;///< 剩余退化单元数（>0 即 XF_MESH_DEGENERATE）
    int64_t pendingElemNums;   ///< 待用户决定的实体总数（清单在输出网格上）
    int64_t regionNums;        ///< 连通域数（步骤⑤；1 表示整体连通）
    int64_t logNums;           ///< 已记录日志条目数（受 maxLogNums 限制）
} XfRepairReport;

/**
 * @brief 填充修复选项默认值（合并容差取自 `XfTol_Defaults` 的 `pos` 档）。[STABLE]
 * @param[out] opts 出参选项。
 * @return XF_OK；opts 为 NULL 返回 XF_BAD_PARAM 且**不写**出参。
 * @note 六步流水线全部开启、低风险动作自动执行、合并容差 = `tol.pos`
 *       （默认 1e-10 m，约 0.1 nm）。
 * @warning `opts->arena` **不会被本函数填**（XF 不持有全局状态，没有"当前
 *          Arena"可言）：调用方必须自己填，且该 Arena 的寿命须长于输出网格。
 * @see XfMesh_Repair()
 */
XfStatus XfRepair_Defaults(XfRepairOpts* opts);

/**
 * @brief 执行一轮修复流水线并**另建**修复后的网格。[STABLE]
 * @param[in]  src      源网格（**全程不被修改**）。
 * @param[in]  opts     修复选项（NULL = 取 `XfRepair_Defaults` 后由调用方补 arena）。
 * @param[out] repaired 出参修复后网格的句柄。
 * @param[out] report   出参报告（可空）。
 * @return XF_OK；参数非法（含 arena 为 NULL、weldTol 非有限或为负）返回
 *         XF_BAD_PARAM；仍有退化单元返回 XF_MESH_DEGENERATE；步骤②检出非流形
 *         返回 XF_MESH_NON_MANIFOLD；Arena 不足返回 XF_OOM。
 * @note **weldTol 的完整语义**：两节点合并当且仅当欧氏距离 ≤ weldTol，
 *       该值应取自 `XfTolSet.pos`；**相对容差不参与**。体素分桶只是候选筛选，
 *       落在同一桶内但距离超容差的节点**不合并**（§9.2 第 ③ 条），且代表元
 *       恒取簇内**节点号最小**者——不是坐标最靠原点者、也不是哈希桶首位者。
 * @note **失败时一律不写出参**（`00 篇 §1.3`）：`XF_MESH_DEGENERATE` 意味着
 *       修复后的网格仍含零体积/负雅可比单元，按 `Mesh.h` 的不变量它连创建
 *       都不允许。调用方据此改用 `XfMesh_AskDegenerateElems` 在**源网格**上
 *       定位问题单元（退化检测是纯查询，不需要修复产物）。
 * @warning 塌陷、删除、改单元族**永不自动执行**（§9.4）：它们的正确性依赖
 *          工程判断。此类项进入 `XfMesh_AskPendingActions` 清单交用户决定。
 * @warning 源网格仍须完成 `XfMesh_Sew`，否则步骤②无从判重复面；未缝合时
 *          返回 XF_MESH_NOT_SEWN。
 * @see XfMesh_AskRepairLog(), XfMesh_AskPendingActions()
 */
XfStatus XfMesh_Repair(XfMesh src, const XfRepairOpts* opts, XfMesh* repaired,
                       XfRepairReport* report);

/**
 * @brief 查询修复变换日志的只读视图（**审计入口**）。[STABLE]
 * @param[in]  mesh      网格句柄（未由修复产生的网格返回空清单）。
 * @param[out] entries   出参视图（按 (step, 实体号升序) 排列）。
 * @param[out] entryNums 出参条目数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 日志随输出网格存放于其 Arena：**Arena 复位后视图失效**，故视图随网格
 *       销毁而失效、随 Arena 复用而覆写，调用方须在复位前拷走需要留存的条目。
 * @note 被截断时 `XfRepairReport.logTruncated` 为 1——截断可见是硬要求，
 *       否则用户会把"日志里没有"误读成"没改过"。
 * @see XfMesh_Repair()
 */
XfStatus XfMesh_AskRepairLog(XfMesh mesh, const XfRepairLog** entries,
                             int64_t* entryNums);

/**
 * @brief 查询被合并的节点对（`旧节点号 → 代表元`）的只读视图。[STABLE]
 * @param[in]  mesh      网格句柄（未合并过节点时返回空清单）。
 * @param[out] pairs     出参视图（每对 2 个元素：fromId、toId；**按 fromId 升序**）。
 * @param[out] pairNums  出参对数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note **为什么必须列出**：合并 = 断言"两个节点是同一个物理点"。若用户实际
 *       建模了两条重合的薄片，合并会改变模型（§9.2 末尾）。本清单让用户能
 *       逐对核对；某节点对涉及的单元号可经单元→节点连接表反查。
 * @see XfMesh_Repair()
 */
XfStatus XfMesh_AskMergedNodes(XfMesh mesh, const int64_t** pairs,
                               int64_t* pairNums);

/**
 * @brief 查询"只报告不执行"的待决修复项清单的只读视图。[STABLE]
 * @param[in]  mesh      网格句柄。
 * @param[out] items     出参视图（按 (step, elemId) 升序）。
 * @param[out] itemNums  出参条数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 清单涵盖：短边、零长边、扁平六面体、SLIVER 四面体，以及 `opts` 关掉
 *       自动执行时连低风险动作（翻转）也降级入清单。
 * @warning 清单非空意味着"当前网格**能算但结果存疑**"：用户未处理之前，
 *          这些单元应视为 Q2/Q3（§8.2），求解入口有权拒绝。
 * @see XfMesh_Repair()
 */
XfStatus XfMesh_AskPendingActions(XfMesh mesh, const XfRepairPending** items,
                                  int64_t* itemNums);

/**
 * @brief 分页定位退化单元（**纯查询**：对任何网格可用，无需先修复）。[STABLE]
 * @param[in]  mesh      网格句柄。
 * @param[in]  firstElem 起始单元号（升序游标；0 从头开始）。
 * @param[in]  cap       本次最多取回条数（>0）。
 * @param[out] out       出参缓冲（长度 = cap）。
 * @param[out] got       出参实际取回条数。
 * @return XF_OK；参数非法（out/got 为 NULL 或 cap ≤0）返回 XF_BAD_PARAM。
 * @note 结果按 elemId 升序，`firstElem` 作为游标可反复调用直至 `got == 0`。
 *       代价是每页重扫一次全网格：退化判定 O(Σ n_e)，可接受；换成内部游标
 *       状态则会把纯查询变成有状态接口，破坏"可并发读"的性质。
 * @note 判据：零体积/负雅可比用 `XfTolSet.jacobian` 口径的**绝对量级**
 *       （§8.1⑤：SLIVER 单元长宽比与扭曲度都正常，只有 |det J| 的绝对量级
 *       能可靠检出），而非比值——比值对 SLIVER 完全无感。
 * @see XfMesh_AskPendingActions()
 */
XfStatus XfMesh_AskDegenerateElems(XfMesh mesh, int64_t firstElem, int64_t cap,
                                    XfRepairPending* out, int64_t* got);

/**
 * @brief 查询节点号映射（旧号 → 代表元，及逆）的只读视图。[STABLE]
 * @param[in]  mesh      网格句柄（未合并过节点时为恒等映射）。
 * @param[out] oldToNew  出参视图（元素为新号，长度 = `nums`）。
 * @param[out] newToOld  出参视图（元素为旧号，长度 = `nums`；代表元处为簇内最小旧号）。
 * @param[out] nums      出参元素数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note **为什么必须交付**：用户已有的节点集、载荷、约束、边界条件引的都是
 *       **源网格的旧节点号**。合并节点后若不按本映射重映射，这些引用会静默
 *       指到别的点上——载荷施加在错误位置**不报任何错**。故本视图是修复之后
 *       上层重映射的唯一依据（§6.3 同源的"置换必须应用到所有表"）。
 * @note `newToOld` 的元素数等于**输出网格**的节点数（旧号数可能更大），
 *       两个视图长度不同这一点是契约的一部分，勿按等长处理。
 * @warning 视图只读，随网格销毁失效；**跨建模期操作后同样失效**，用
 *          `XfMesh_AskGen` 判定；节点数变化后需重新取得。
 * @see XfMesh_AskMergedNodes(), XfMesh_Repair()
 */
XfStatus XfMesh_AskNodeMap(XfMesh mesh, const int64_t** oldToNew,
                           const int64_t** newToOld, int64_t* nums);

/**
 * @brief 查询单元连通域标记的只读视图。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[out] regionIds 出参视图（元素为域号，**与单元表同序**，值升序分配）。
 * @param[out] elemNums 出参元素数（= 单元数）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 并查集**按单元号升序**调用（§9.5）：路径压缩的结果依赖 union 调用序，
 *       不固定调用序就会让同一网格在不同构建下给出不同的域号。
 * @note 多连通域**不自动建立接触**（§9.5）：两个独立部件是否接触属用户声明，
 *       内核不得替用户判定（用户声明了 Tie 而实际不相邻时由上层报
 *       XF_MESH_NOT_FOUND）。
 * @see XfMesh_Repair()
 */
XfStatus XfMesh_AskRegionId(XfMesh mesh, const int32_t** regionIds,
                            int64_t* elemNums);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；G14 批次 `S2-FAILMATRIX-BATCH` 新建块）
 *
 *   入口                         失败状态码                                                       出参
 *   -------------------------- ----------------------------------------------------------- ---------
 *   XfRepair_Defaults          XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_Repair              XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DEGENERATE /    保持原值
 *                              XF_MESH_NON_MANIFOLD / XF_OOM
 *   XfMesh_AskRepairLog        XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_AskMergedNodes      XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_AskPendingActions   XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_AskDegenerateElems  XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_AskNodeMap          XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_AskRegionId         XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   -------------------------- ----------------------------------------------------------- ---------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：
 *    本头各入口的失败路径**一律不写出参**（`XfMesh_Repair` 失败时 `repaired` 保持
 *    原值；退化单元改由 `XfMesh_AskDegenerateElems` 在**源网格**上定位）。
 *  · **码列口径** = 各入口 `@return` 散文**明文承诺**的失败码，**并**补 `XF_NOT_IMPLEMENTED`
 *    ⇒ 散文 / 矩阵 / 实现三层一致（逐行对齐口径，同 `Solver/Fatigue.h`）。
 *  · ⚠ **`XF_NOT_IMPLEMENTED` 是本头当前的事实**：本头 8 个入口中**仅
 *    `XfRepair_Defaults` 已有真实实现**（`src/Mesh/Repair/RepairDefaults.cpp`），其余
 *    7 个仍是生成桩（`src/Mesh/Repair/Stub.cpp`，恒返该码）⇒ 表中列它是**面向未来的
 *    正确写法**（桩换成真实实现后该码即退场，**不删码**——删属改契约）。
 *  · `XF_MESH_DEGENERATE` = 修复后**仍有退化单元**（零体积/负雅可比 ⇒ 按 `Mesh.h` 的
 *    不变量连创建都不允许）；`XF_MESH_NON_MANIFOLD` = 步骤②检出非流形；`XF_OOM` =
 *    Arena 配额不足；`XF_BAD_PARAM` = 参数本身非法（`arena` 为 NULL、`weldTol` 非有限
 *    或为负、出参为 NULL、`cap ≤ 0`）。
 *  · ⚠ **`XF_MESH_NOT_SEWN` 未列入本表**：它只出现在 `XfMesh_Repair` 的 `@warning`
 *    （「源网格仍须完成 `XfMesh_Sew`……未缝合时返回 XF_MESH_NOT_SEWN」），**不在
 *    `@return` 里** ⇒ 按「**只有 `@return` 散文算承诺**」的口径不列 ⇒ **提请负责人把
 *    该承诺补进 `@return`**（本批**不改散文**）。
 *  · 本表**不列** `XF_OK`（失败矩阵只列失败码）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MESH_REPAIR_H */