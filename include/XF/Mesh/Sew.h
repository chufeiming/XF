/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Sew.h
 *  模块:   mesh（L3） / sew（面缝合与定向传播）
 *  职责:   由单元表派生面表/边表、判定边界·内部·非流形、传播面定向，
 *          并给出可定位的破面清单（`txt/XF/05_网格与离散化设计.md §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **缝合是派生索引，不是拓扑编辑**：本头不改任何节点号、单元号与
 *      连接关系，只在网格内部建立"面表/边表/定向表"三张派生索引。这与
 *      `Mesh.h` rev4 的口径一致——拓扑 immutable，重排/缝合/修复属**建模期**
 *      操作且产出新句柄；05 篇 §13.1 "拓扑缝合在创建后由各自入口完成"亦然。
 *      ⚠ §4.2 第 6 步的"翻转面局部序"因此翻的是**定向记录**，不是连接表；
 *      真正改连接关系的翻转属修复（§9.4），在那里以重建网格的方式发生。
 *
 *      **排序而非哈希表（ADR-05-5）**：哈希桶的遍历顺序取决于内存地址与
 *      插入历史，而缝合结果决定面号，面号又决定装配顺序 ⇒ 哈希序会直接
 *      变成数值结果的非确定性。本头因此把"同一输入 ⇒ 逐位相同的面表"写进
 *      契约：键排序用 8 路基数（64 位 FNV-1a 哈希**只用于分路**，路内仍按
 *      键内容精确比较），同键记录天然按 elemId 升序相邻，定向传播的 BFS
 *      也从最小 elemId 起队。
 *
 *      **缝合容差与单元几何容差必须分层**：面对角点一致性用 `tol.face`
 *      [m]、面法向夹角用 `tol.angle` [rad]，而 `tol.jacobian` 是**无量纲**
 *      的单元有效性容差（1e-12）。二者差 12 个数量级，把 jacobian 当缝合
 *      容差传入会让每一对相邻面都被判成"不重合"，网格随即碎成百万个自由面。
 *      本头以 `XfSewOpts` 显式承载这两档并给出 `XfSew_Defaults`，让调用方
 *      无从误用。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh、core/status、core/entity、math/value
 *  导出:   XF_MESH_NOT_SEWN、XF_MESH_NOT_CONFORMING、XF_MESH_BAD_ORIENTATION、
 *          XfSewBreakReason、XfFaceBreak、XfSewOpts、XfSewReport、
 *          XfSew_Defaults、XfMesh_Sew、XfMesh_AskSewReport、
 *          XfMesh_AskBoundaryFaces、XfMesh_AskFreeEdges、
 *          XfMesh_AskFaceOrientation、XfMesh_AskBrokenFaces
 *  不变量: 同一网格 + 同一 opts ⇒ 面表逐位相同；面计数只可能为 1（边界）、
 *          2（内部）或 >2（非流形，判 XF_MESH_NON_MANIFOLD）；
 *          破面清单按 faceId 升序且截断时 truncated 置 1；本头全部只读视图按
 *          **拓扑世代**有效——跨建模期操作后须比对 `XfMesh_AskGen`（`Mesh.h` rev4：
 *          重排/缝合/修复产出新句柄，旧视图即失效，**静默悬空是禁止的失效形态**）
 *  线程:   首次缝合为 ctx-confined（同一网格不得并发缝合）；缝合完成后
 *          全部查询为 immutable（视图可被多线程并发读）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B11：L3 网格加工工具链——缝合）
 *      2026-10-20  rev2  **新建失败矩阵块**（D-10 裁定 37 ⑤ S-4；纯注释，接口/
 *                        结构体字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① **块体**：逐入口列出本头 7 个公共入口的失败码（码列取
 *                           自各入口 `@return` 散文，**并**补 `XF_NOT_IMPLEMENTED`
 *                           ——本头全部入口当前为生成桩，恒返该码）；
 *                        ② **补登记三个 MESH 段码**（`XF_MESH_NOT_SEWN` /
 *                           `XF_MESH_NOT_CONFORMING` / `XF_MESH_BAD_ORIENTATION`）
 *                           ⇒ 门禁 G14 的 W002（段内码未被任何矩阵引用）消 3 条；
 *                        ③ **短码名写法**（去 `XF_` 前缀、保留段名）⇒ 与
 *                           `Linalg/Sparse.h` 的矩阵块同款；
 *                        ④ **只新增、不改既有内容**：本 rev 未改任何既有
 *                           `@return` 正文（矩阵与散文逐条一致 ⇒ 无需双层补写）。
 *      2026-10-20  rev3  **失败矩阵块的码名统一为全名**（D-10 裁定 37 ①；纯注释，
 *                        接口/结构体字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① **rev2 ③ 的「短码名写法」作废**：该口径出自误写的
 *                           派工 brief（负责人已认账，登记为 D-10 裁定 156）⇒
 *                           码列一律改用**登记表全名**（`BAD_PARAM` ⇒
 *                           `XF_BAD_PARAM`、`MESH_NOT_SEWN` ⇒
 *                           `XF_MESH_NOT_SEWN`），与 `Core/Status.h` 逐字对得上；
 *                        ② **只改写法、不改内容**：每行的码集合与先后顺序逐条
 *                           不变（仅名字变全名）；
 *                        ③ 码列变宽 ⇒ 该表的码列与分隔线同步重排（宽度可变，
 *                           表边界仍由全 `-` 的分隔线标识）。
 *      2026-10-20  rev4  **共同纪律段的码名全名化 + 失败矩阵块的表内几何对齐**
 *                        （D-10 裁定 173 边界制度 ②③ + 裁定 169 ①「表内自洽」；纯注释、
 *                        纯空白 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① **共同纪律段**：8 个裸短码（`MESH_NOT_SEWN` / `MESH_NOT_FOUND`
 *                           / `MESH_NON_MANIFOLD` / `MESH_NOT_CONFORMING` /
 *                           `MESH_BAD_ORIENTATION` / `MESH_DEGENERATE` / `OOM` /
 *                           `STALE_HANDLE`）共 11 处改为**登记表全名**——逐个查
 *                           `Core/Status.h` 登记表取唯一全名（如 `MESH_NOT_SEWN` ⇒
 *                           `XF_MESH_NOT_SEWN`、`OOM` ⇒ `XF_OOM`）⇒ **未机械加 `XF_` 前缀**
 *                           （机械加会造出登记表里不存在的码 ⇒ 门禁 F001 判红）；
 *                        ② **表内几何对齐**：出参列的表头标签与数据行同在第 91 列，而分隔
 *                           线第三组起点原在第 90 列 ⇒ 两条分隔线的第三组各右移 1 列
 *                           （组长与表宽不变）；码列本就齐平（第 31 列）⇒ 未动；
 *                        ③ **码集合与码文本一字未改**（本块 `296–306`）。
 *============================================================================*/
#ifndef XF_MESH_SEW_H
#define XF_MESH_SEW_H

#include "XF/Mesh/Mesh.h"
#include "XF/Core/Status.h"   // XF_MAKE_STATUS / XF_SEG_MESH：新增码在此组装
#include "XF/Core/Entity.h"
#include "XF/Math/Value.h"    // XfTolSet：缝合容差的唯一来源

#ifdef __cplusplus
extern "C" {
#endif

/* ── 新增网格段状态码（XF_SEG_MESH，序号 7–9，永不复用）──────────────────
 *
 * ⚠ **它们本应追加在 `XF/Core/Status.h` 的 `XF_MESH_*` 段末尾**（该头冻结
 *   不可改）。此处以**包含守卫**先行给出，语义与落在 Status.h 完全一致；
 *   上游一旦合流，本处的守卫定义自动失效，不产生重定义冲突。
 *
 * ⚠ **序号 1–4 已由 Status.h 占用，5–6 已由 `Mesh/Topology.h` 占用**
 *   （XF_MESH_NOT_PARTITIONED / XF_MESH_DOF_MISMATCH）。本文件独占 **7–9**，
 *   另取他码必须先查本段——段内序号复用会让两个不同语义共享同一数值，
 *   调用方的错误判定会静默走错分支（Status.h 文件头：编号永不复用）。
 * ------------------------------------------------------------------------ */

/** 面未缝合即请求缝合结果（边界面/自由边/定向/破面清单）。[STABLE]
 *  ⚠ 独立成码而非复用 XF_MESH_NOT_FOUND：此时实体**确实存在**，只是派生索引
 *    尚未建立；报"未找到"会让调用方误以为网格缺面（05 篇 §4.2 的分组结果）。
 */
#ifndef XF_MESH_NOT_SEWN
#define XF_MESH_NOT_SEWN XF_MAKE_STATUS(XF_SEG_MESH, 7)
#endif

/** 非协调网格：相邻单元共面但节点集不一致（悬挂节点）。[STABLE]
 *  ⚠ 与 XF_MESH_NON_MANIFOLD 分开：非流形是"边被 >2 单元共享"的**错误**，
 *    而悬挂节点是"面共用但节点不闭合"的过渡区形态，其处置是加约束而非修网格
 *    （05 篇 §1.1：面细化留组件，因其属悬挂节点约束求解的独立问题域）。
 */
#ifndef XF_MESH_NOT_CONFORMING
#define XF_MESH_NOT_CONFORMING XF_MAKE_STATUS(XF_SEG_MESH, 8)
#endif

/** 定向自相矛盾：同向相邻的面构成无法一致定向的奇环。[STABLE]
 *  ⚠ 05 篇 §4.1 要求"反向次数为奇数必须被检出"——正常闭合流形上不存在这种
 *    环，它只出现在定向记录被外部改坏或单元族模板不一致时。这类损坏**静默**
 *    表现为壳单元弯曲应力符号反转且不报任何错，故必须显式成码。
 */
#ifndef XF_MESH_BAD_ORIENTATION
#define XF_MESH_BAD_ORIENTATION XF_MAKE_STATUS(XF_SEG_MESH, 9)
#endif

/// 破面原因（`XfFaceBreak.reason`；**由轻到重**，前四项均不阻止求解）[STABLE]
typedef enum XfSewBreakReason : int {
    XF_SEW_BREAK_NONE          = 0,  ///< 无破面（清单为空时的占位值）
    XF_SEW_BREAK_NOT_CONFORM   = 1,  ///< 非协调：共面而节点集不一致（悬挂节点）
    XF_SEW_BREAK_CRACK         = 2,  ///< 缝隙：拓扑缝合成功但几何校验失败（§4.3）
    XF_SEW_BREAK_DUPLICATE     = 3,  ///< 重复面：同键反向出现两次（几何重合未共享节点）
    XF_SEW_BREAK_ORIENTATION   = 4,  ///< 定向冲突：奇环导致定向传播无法闭合（§4.4）
    XF_SEW_BREAK_NON_MANIFOLD  = 5   ///< 非流形：同键出现 >2 次（**硬错误**，§4.2 步 5）
} XfSewBreakReason;

/// 一条破面记录（**可定位**：给出面号、两个相邻单元及其局部面号）[STABLE]
typedef struct XfFaceBreak {
    int64_t faceId;      ///< 面号（派生面表中的行号）
    int64_t elemA;       ///< 较小 elemId 的相邻单元（无邻面单元时为 -1）
    int64_t elemB;       ///< 较大 elemId 的相邻单元（边界情形为 -1）
    int32_t reason;      ///< XfSewBreakReason 取值
    int32_t elemFaceA;   ///< elemA 的局部面号（面模板序）
    int32_t elemFaceB;   ///< elemB 的局部面号
    int32_t _pad0;       ///< 显式填充，保证偏差量 8 字节对齐
    double  deviation;   ///< 几何偏差实测值 [m]（法向夹角项为 cos 差，无量纲）
} XfFaceBreak;

/// 缝合选项（**structSize 门**：未知尾字段按本结构长度截断）[STABLE]
typedef struct XfSewOpts {
    int32_t structSize;             ///< **首字段，必须 == sizeof(XfSewOpts)**
    int32_t geometryCheck;          ///< 1 = 执行对角点/法向几何校验（§4.3）；0 = 只缝合拓扑
    int32_t propagateOrientation;   ///< 1 = 执行定向传播（§4.4）；0 = 只建面表不定向
    double  faceTol;                ///< 面对角点重合容差 [m]；**只能取自 tol.face**
    double  angleTol;               ///< 面法向夹角容差 [rad]；**只能取自 tol.angle**
    int32_t maxBreakNums;           ///< 破面清单记录上限（0 = 取内核默认 1024；<0 非法）
} XfSewOpts;

/// 缝合报告（**逐位可复现**：相同输入 ⇒ 相同计数）[STABLE]
typedef struct XfSewReport {
    int32_t sewn;                  ///< 1 = 面表已建立且全部检查通过；0 = 未缝合/上次失败
    int32_t orientationComplete;   ///< 1 = 定向传播闭合；0 = 存在未定向或定向冲突
    int32_t breakTruncated;        ///< 1 = 破面数超出 maxBreakNums，清单被截断
    int64_t faceNums;              ///< 派生面总数
    int64_t interiorFaceNums;      ///< 内部面数（缝合成功、被 2 个单元共享）
    int64_t boundaryFaceNums;      ///< 边界面数（自由面：只被 1 个单元使用）
    int64_t freeEdgeNums;          ///< 自由边数（该边只被 1 个面使用）
    int64_t breakNums;             ///< **已记录**的破面数（受 maxBreakNums 限制）
    int64_t breakTotalNums;        ///< 破面**实际**总数（不受截断影响）
    int64_t flippedElemNums;       ///< 定向传播中被翻转定向的单元数（§4.2 步 6）
    int64_t unorientedElemNums;    ///< 未能定向的单元数（自由面所在单元，正常非 0）
} XfSewReport;

/**
 * @brief 填充缝合选项默认值（容差取自 `XfTol_Defaults` 的 face/angle 两档）。[STABLE]
 * @param[out] opts 出参选项。
 * @return XF_OK；opts 为 NULL 返回 XF_BAD_PARAM 且**不写**出参。
 * @note 这里**刻意不**把 `tol.jacobian` 写进任何字段：该容差是无量纲的单元
 *       有效性判据（默认 1e-12），当作缝合容差会使相邻面两两不重合。
 * @warning 调用方可改 `faceTol`/`angleTol`，但改后必须确认二者仍来自
 *          `XfTolSet` 的对应字段——自造量纲不同的数值是本层最易犯的错。
 * @see XfMesh_Sew()
 */
XfStatus XfSew_Defaults(XfSewOpts* opts);

/**
 * @brief 建立面表/边表并判定边界·内部·非流形（缝合主入口）。[STABLE]
 * @param[in]  mesh   网格句柄。
 * @param[in]  opts   缝合选项（NULL = 取 `XfSew_Defaults` 的默认值）。
 * @param[out] report 出参缝合报告（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；面计数 >2 返回
 *         XF_MESH_NON_MANIFOLD；非协调面返回 XF_MESH_NOT_CONFORMING；
 *         定向奇环返回 XF_MESH_BAD_ORIENTATION；几何校验失败返回
 *         XF_MESH_DEGENERATE；Arena 不足返回 XF_OOM。
 * @note **确定性**：面键用 8 路基数排序（哈希只分路、路内精确比较），同键
 *       记录按 elemId 升序相邻 ⇒ 同一输入多次运行给出逐位相同的面表
 *       （`05 篇 §4.2`）。故本入口**不接受**任何影响遍历顺序的种子参数。
 * @note 失败时**不写** report（`00 篇 §1.3`）：破面清单改由
 *       `XfMesh_AskBrokenFaces` 事后查询——用户需要知道"**改哪一个**"才能
 *       修网格，而不是只知道"缝合失败了"。
 * @warning 本入口**不改拓扑**（见文件头）：单元连接关系与节点号原样保留，
 *          只建立派生索引。需要真正改变拓扑的修复见 `XF/Mesh/Repair.h`。
 * @see XfMesh_AskSewReport(), XfMesh_AskBrokenFaces()
 */
XfStatus XfMesh_Sew(XfMesh mesh, const XfSewOpts* opts, XfSewReport* report);

/**
 * @brief 查询当前缝合报告（不触发缝合）。[STABLE]
 * @param[in]  mesh   网格句柄。
 * @param[out] report 出参报告。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；从未缝合返回 **XF_MESH_NOT_SEWN**
 *         且**不写**出参（此时调用方应先调 `XfMesh_Sew`）。
 * @note 缝合失败后本入口仍可查——破面清单与计数已随失败一同落在网格的派生
 *       索引中，这是"失败也要可诊断"的落点。
 * @see XfMesh_Sew()
 */
XfStatus XfMesh_AskSewReport(XfMesh mesh, XfSewReport* report);

/**
 * @brief 查询边界面（自由面）编号的只读视图。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[out] faces    出参视图（元素为面号，**升序**）。
 * @param[out] faceNums 出参面数（可空）。
 * @return XF_OK；未缝合返回 XF_MESH_NOT_SEWN；参数非法返回 XF_BAD_PARAM。
 * @note **开边界是正常情形而非错误**（`05 篇 §9.3`）：自由面经
 *       `XF_DIAG_INFO` 报告，不计入破面、不返回错误码。
 * @warning 视图指向网格内部存储，调用方**禁止改写**，且随 `XfMesh_Destroy`
 *          失效（取舍理由同 `XfMesh_AskFaceAdjacency`：装配/接触/流场三条热
 *          路径每步都要扫全邻接，拷贝会引入 GB 级额外内存）。
 * @see XfMesh_AskFreeEdges()
 */
XfStatus XfMesh_AskBoundaryFaces(XfMesh mesh, const int64_t** faces,
                                  int64_t* faceNums);

/**
 * @brief 查询自由边（只被一个面使用的边）节点对的只读视图。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[out] edges    出参视图（元素为节点号，每条边 2 个：先小后大；
 *                      共 `2 * edgeNums` 个元素）。
 * @param[out] edgeNums 出参边数（可空）。
 * @return XF_OK；未缝合返回 XF_MESH_NOT_SEWN；参数非法返回 XF_BAD_PARAM。
 * @note 自由边**只报告不修复**：补边等于凭空造几何，XF 明确不做
 *       （`05 篇 §9.7` 的五项"不做"之一）。
 * @see XfMesh_AskBoundaryFaces()
 */
XfStatus XfMesh_AskFreeEdges(XfMesh mesh, const int64_t** edges,
                             int64_t* edgeNums);

/**
 * @brief 查询面定向记录（每个「单元 × 局部面」一条）的只读视图。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[out] flags    出参视图（元素为 int32 定向位：1 = 已定向为外法向，
 *                      0 = 自由面或传播未覆盖）。
 * @param[out] flagNums 出参元素数（= Σ 各单元的局部面数）。
 * @return XF_OK；未缝合或 `opts->propagateOrientation` 为 0 时返回
 *         XF_MESH_NOT_SEWN；参数非法返回 XF_BAD_PARAM。
 * @note 布局按 **elemId 升序、单元内按面模板序**，故该视图与单元表同序，
 *       装配热路径可直接按下标遍历而无需建映射。
 * @warning 定向不是可选信息：壳单元的面法向决定弯曲方向符号，定向错误会让
 *          正反面应力互换且**不报任何错**（`05 篇 §4.4`）。
 * @see XfMesh_Sew()
 */
XfStatus XfMesh_AskFaceOrientation(XfMesh mesh, const int32_t** flags,
                                    int64_t* flagNums);

/**
 * @brief 查询破面清单（非协调/缝隙/重复/定向冲突/非流形）的只读视图。[STABLE]
 * @param[in]  mesh      网格句柄。
 * @param[out] breaks    出参视图（元素为 `XfFaceBreak`，**按 faceId 升序**；
 *                       长度 = `XfSewReport.breakNums`，不是 breakTotalNums）。
 * @param[out] breakNums 出参已记录条数（可空）。
 * @return XF_OK；未缝合返回 XF_MESH_NOT_SEWN；参数非法返回 XF_BAD_PARAM。
 * @note 清单被 `opts->maxBreakNums` 截断时，`XfSewReport.breakTruncated` 置 1
 *       而 `breakTotalNums` 仍给真实总数——**截断必须是可见的**，否则用户会
 *       把"清单里没有"误读成"没有问题"。
 * @warning 视图只读且随网格销毁失效；**跨建模期操作（重排/缝合/修复产出新句柄）
 *          后同样失效**，用 `XfMesh_AskGen` 判定；XF_MESH_NON_MANIFOLD 的严重级为
 *          SERIOUS 而非 FATAL，网格其余部分仍可检查，不必整体丢弃。
 * @see XfMesh_Sew(), XfFaceBreak
 */
XfStatus XfMesh_AskBrokenFaces(XfMesh mesh, const XfFaceBreak** breaks,
                               int64_t* breakNums);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 37 ⑤ S-4 新建块）
 *
 *   入口                        失败状态码                                                       出参
 *   ------------------------- ----------------------------------------------------------- -------
 *   XfSew_Defaults            XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_Sew                XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NON_MANIFOLD /  保持原值
 *                             XF_MESH_NOT_CONFORMING / XF_MESH_BAD_ORIENTATION /
 *                             XF_MESH_DEGENERATE / XF_OOM
 *   XfMesh_AskSewReport       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_SEWN        保持原值
 *   XfMesh_AskBoundaryFaces   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_SEWN        保持原值
 *   XfMesh_AskFreeEdges       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_SEWN        保持原值
 *   XfMesh_AskFaceOrientation XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_SEWN        保持原值
 *   XfMesh_AskBrokenFaces     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_SEWN        保持原值
 *   ------------------------- ----------------------------------------------------------- -------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：本头
 *    各入口的失败分支都**不写**出参（`XfMesh_Sew` 失败时 report 保持原值，破面
 *    清单改由 `XfMesh_AskBrokenFaces` 事后查询——见该入口 `@note`）。
 *  · **本头全部入口当前是生成桩** ⇒ 恒返 `XF_NOT_IMPLEMENTED`（**MILD 失败码**，
 *    不是成功）：本表列的是**契约**（入口落地后可能返回的码）⇒ 桩换成真实实现
 *    时按本表逐条对账（门禁 G14 的 W003 规则）。
 *  · **码列口径** = 各入口 `@return` 承诺的失败码，**并**补 `XF_NOT_IMPLEMENTED`
 *    （桩恒返它；不列它 ⇒ 门禁会把桩的返回值判成「实现与矩阵有落差」）。
 *  · `XF_MESH_NOT_SEWN` = 面未缝合即请求派生索引（**实体在、索引未建**）⇒ 与
 *    `XF_MESH_NOT_FOUND`（实体缺失）分开；`XF_MESH_NON_MANIFOLD` = 同一面被 >2 单元
 *    共享（**硬错误**，严重级 SERIOUS）；`XF_MESH_NOT_CONFORMING` = 共面而节点集不
 *    一致（悬挂节点）；`XF_MESH_BAD_ORIENTATION` = 定向传播遇奇环（法向不可全局一
 *    致，静默翻转应力符号）；`XF_MESH_DEGENERATE` = 几何校验失败；`XF_OOM` = 内存上限
 *    或分配失败。
 *  · ⚠ **本表不列 `XF_STALE_HANDLE`**：本头各入口 `@return` **未承诺**该码 ⇒ 视图
 *    失效按**拓扑世代**判定（跨建模期操作后比对 `XfMesh_AskGen`，见文件头『不变
 *    量』）⇒ 失效视图是**静默悬空**，不是状态码。
 *  · 本头文件头就地给出的三个新码（`XF_MESH_NOT_SEWN` / `XF_MESH_NOT_CONFORMING` /
 *    `XF_MESH_BAD_ORIENTATION`）与 `Core/Status.h` 的 MESH 段（序号 7–9）**同码**，
 *    本头的同名宏带**包含守卫**（上游合流后自动失效）⇒ 不是两个语义。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MESH_SEW_H */