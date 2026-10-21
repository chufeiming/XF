/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Topology.h
 *  模块:   mesh（L3） / topology（拓扑访问契约）
 *  职责:   单元→节点/面/边映射、按域取单元清单、面与边邻接、域→自由度区间
 *          （`txt/XF/05_网格与离散化设计.md §5 §6`、`txt/XF/22 篇` B-03/B-04）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **零拷贝只读视图是本头存在的理由**（B-03）。装配是 "for each elem: for each
 *      node: gather" 的访存密集型循环；若「单元→节点」每次拷一份节点表，千万级
 *      模型上会多出 GB 级分配与一次无谓遍历。⇒ 与已冻结的
 *      `XfMesh_AskFaceAdjacency` 同风格：暴露内部数组、调用方禁止改写。
 *
 *      **面与边的两个方向都给，因为"邻接"只有一个方向就不够**：已冻结的
 *      `XfMesh_AskFaceAdjacency` 是「面→单元」（A-108 修正后为完整 CSR），而面缝
 *      合与边界识别需要「单元→面」**与面自身的节点表**；缝合还要边表——接触与缝
 *      合都要问"这两片共享哪些边"。只补一半，上层就得为拿另一个方向去全网格扫描。
 *
 *      **域连续性是本头与 `XfField_DomainRange` 的共同地基**：自由度在域内必须连
 *      续（ADR-05-4 / ADR-06-3），否则并行装配无法无冲突直写私区（`05 篇 §4`、
 *      `06 篇 §7` ADR-06-4 升序折叠）。本头给出 `[begin, count)`，与冻结的
 *      `XfField_DomainRange` **同形**；两处语义一旦分叉，装配会写到错的位置——而
 *      那类错误不崩溃，只给出错误结果。
 *
 *      **视图有效期 = "直到本句柄的世代号变化"**（裁定 2）。`Mesh.h` 的"拓扑一经
 *      Create 即 immutable"与建模期重排/缝合原本矛盾，已发出的零拷贝视图会**静默
 *      悬空**。协议取"重排即重建"：重排产出**新的 `XfMesh` 句柄**而非原地改。⇒
 *      静默悬空变成**可检测失效**，这是唯一可接受的形式。
 *
 *      ⚠ **`XfMesh_AskGen` 由 `Mesh.h` rev4 声明，本头不重复声明**：它是网格数据
 *      模型自身的性质，两个头各写一份会重演 `Entity.h` 明令避免的"两个声明点"，
 *      且极易写成两套互相矛盾的语义（初值到底是 0 还是 1）。本头只引用不定义。
 *
 *      **状态码**：本头在 `XF_SEG_MESH` 段**提出过** 2 码（序号 5–6；现已归档进
 *      `Core/Status.h`，本头只留**兼容副本**）。本头**不需要** `XF_SEG_FIELD` 码（D6）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、core/entity、mesh/data
 *  导出:   XF_MESH_NOT_PARTITIONED、XF_MESH_DOF_MISMATCH、XfMesh_ElemNodes、
 *          XfMesh_ElemType、XfMesh_ElemFaces、XfMesh_FaceNodes、XfMesh_ElemEdges、
 *          XfMesh_EdgeNodes、XfMesh_AskEdgeAdjacency、XfMesh_DomainNums、
 *          XfMesh_DomainElems、XfMesh_DofRange
 *  不变量: 各视图元素升序；单元节点索引全部 < nodeNums；域内 DOF 连续且各域区间
 *          两两不交、并集恰为 [0, dofNums)；边邻接对称；同一世代号下视图地址恒定
 *  线程:   immutable（拓扑与世代号只增不减）；本头全部入口可多线程并发读，
 *          视图只读；重排/缝合由建模期独占写，不与并发读共存
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（批次 B14：拓扑访问契约，补 B-03/B-04/A-108）
 *      2026-10-12  rev2  落实裁定 2（视图世代号协议）：各视图 `@warning` 改为按
 *                        世代号判定失效
 *      2026-10-12  rev3  去除本头对 `XfMesh_AskGen` 的重复声明——该入口已由负责人
 *                        写入冻结的 `Mesh.h` rev4 且语义为准（初建为 1）；两处各写
 *                        一份声明是 `Entity.h` 明令避免的"两个声明点"
 *      2026-10-20  rev4  新建「失败矩阵」块（`00 篇 §1.3`；D-10 裁定 153 ⑦ · B1
 *                        批次）：10 个入口逐行列码（散文承诺 + 本层当前恒返的
 *                        `XF_NOT_IMPLEMENTED`），消 W002-16 / 25 / 26；另按裁定 153 ⑤
 *                        给本头的 2 个网格段状态码补**条件编译守卫**（与 `Sew.h` 同款，
 *                        宏名与宏值逐字不变）并订正其说明注释（5–6 两码已归档进
 *                        `Core/Status.h`，本头只是兼容副本）——纯注释 + 守卫，ABI 中性
 *      2026-10-20  rev5  **失败矩阵块的表内几何对齐**（D-10 裁定 169 ①「表内自洽」；
 *                        纯注释、纯空白 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① **出参列**：表头「出参」标签与数据行出参列同在第 90 列，而分隔
 *                           线第三组起点原在第 91 列 ⇒ 两条分隔线的第三组各左移 1 列
 *                           （组长与表宽不变）⇒ 三者齐平；② **码列本就齐平**（第 30 列：
 *                           表头标签 = 第二组起点 = 数据行首码列 = 续行首码列）⇒ 未动；
 *                        ③ **码集合与码文本一字未改**（本块 `297–309`）。
 *============================================================================*/
#ifndef XF_MESH_TOPOLOGY_H
#define XF_MESH_TOPOLOGY_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Mesh/Mesh.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ───────────────────────────────────────────────────────────────────────────
 * 网格段状态码 5–6 的**兼容副本**（登记处：`Core/Status.h` 的网格段）
 *
 * ⚠ 5–6 两码**已归档进 `Core/Status.h`**（该段合流时取走了本头提出的码）⇒ 此处
 *   只是**兼容副本**：以**条件编译守卫**先行给出，宏名与宏值与登记表**逐字一致**
 *   ⇒ 登记表在场时守卫自动失效，两处不会各定义一次（D-10 裁定 153 ⑤）。
 *
 * 粒度判据沿用数学段的三码判据「**调用方能采取的不同动作**」，而非穷举
 * 失败原因。XF_MESH_NOT_FOUND 与本段两码的分工：前者是"**实体**不存在"，
 * 后两者是"**本该有的结构**缺失或**对不上**"——三者的补救动作完全不同。
 * ──────────────────────────────────────────────────────────────────────── */
#ifndef XF_MESH_NOT_PARTITIONED
#define XF_MESH_NOT_PARTITIONED  XF_MAKE_STATUS(XF_SEG_MESH, 5)  ///< 网格未做域划分（调用方应改用单域或先划分）
#endif
#ifndef XF_MESH_DOF_MISMATCH
#define XF_MESH_DOF_MISMATCH     XF_MAKE_STATUS(XF_SEG_MESH, 6)  ///< DOF 布局与 dofMap 不同步（重排后未更新，须重建映射）
#endif

/**
 * @brief 取单元的节点表（**零拷贝只读视图**）。[STABLE]
 * @param[in]  mesh    网格句柄。
 * @param[in]  elemId  单元号（0 .. elemNums−1）。
 * @param[in]  arena   可选 Arena（可空）。零拷贝路径不分配；保留此形参是为了把
 *                     "物化副本"这条可能演进出的出口**现在就钉进签名**，避免
 *                     日后为它做一次破坏性签名变更（`22 篇 §2.1`）。传 NULL
 *                     即纯视图路径。
 * @param[out] out     出参节点表只读视图（长度 ≥ `*nodeNums`，元素为**节点号**）。
 * @param[out] nodeNums 出参节点数（等于 `XfElem_AskInfo(type).nodeNums`）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；单元号越界返回
 *         XF_MESH_NOT_FOUND；单元族登记缺失返回 XF_ELEM_TYPE_MISMATCH。
 * @note 这是 L5 装配的**硬阻断入口**（`22 篇` B-03）：单元矩阵散装到全局矩阵
 *       的第一步就是取节点号。视图元素**升序**——升序不是洁癖，它让"同一单元
 *       在不同线程/不同平台上散装顺序一致"，是确定性的前提之一。
 * @warning **暴露内部数组是刻意的取舍**，与已冻结的 `XfMesh_AskFaceAdjacency`
 *          同一立场：①零拷贝，代价是②调用方**禁止改写**（改写即静默破坏网格
 *          不变量，且 XF 拓扑 immutable 无任何修复路径）；③**有效期 = 直到本
 *          句柄的 `XfMesh_AskGen` 递增或网格销毁**——重排/缝合产出新句柄而非
 *          原地改，故"是否失效"是**可检测**的，调用方须在世代号变化后重取视图
 *          并重算已缓存的派生量。由单测"试图改写即崩"看守。依据：装配/约束/
 *          接触/流场四个热路径每步都要扫全拓扑。
 * @see XfMesh_AskGen()
 * @see XfMesh_ElemType()
 * @see XfMesh_ElemFaces()
 */
XfStatus XfMesh_ElemNodes(XfMesh mesh, int64_t elemId, XfArena* arena,
                          const int32_t** out, int32_t* nodeNums);

/**
 * @brief 取单元所属的单元族（装配时选派发表的唯一依据）。[STABLE]
 * @param[in]  mesh    网格句柄。
 * @param[in]  elemId  单元号。
 * @param[out] type    出参单元族。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；单元号越界返回
 *         XF_MESH_NOT_FOUND。
 * @note ADR-05-7 规定同类单元在连接表中**相邻存储**，故按族分组遍历本域清单
 *       时族号在一段内不变，派发表可在段外取一次、段内复用——这是本入口存在的
 *       直接理由：没有它，L5 只能逐单元查表，热路径上多一次间接调用。
 * @see XfMesh_DomainElems()
 * @see XfMesh_ElemNodes()
 */
XfStatus XfMesh_ElemType(XfMesh mesh, int64_t elemId, XfElemType* type);

/**
 * @brief 取单元的面表（**单元 → 面**方向，只读视图）。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[in]  elemId   单元号。
 * @param[out] faces    出参面号只读视图（长度 ≥ `*faceNums`，元素为**面号**）。
 * @param[out] faceNums 出参面数（体单元 = 4/5/6；面单元 = 1；线/点单元 = 0）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；单元号越界返回
 *         XF_MESH_NOT_FOUND。
 * @note **与已冻结的 `XfMesh_AskFaceAdjacency` 方向相反**：后者是「面→单元」，
 *       本入口是「单元→面」。二者缺一不可——`Mesh.h` 的 `@note` 已登记"面缝合、
 *       边界识别所需「单元→面」方向须另立入口"（`22 篇` A-108）。
 * @warning 视图只读；有效期 = 直到本句柄的 `XfMesh_AskGen` 递增或网格销毁
 *          （同 `XfMesh_ElemNodes` 的取舍）。世代号变了必须重取。
 * @see XfMesh_AskFaceAdjacency()
 */
XfStatus XfMesh_ElemFaces(XfMesh mesh, int64_t elemId, const int64_t** faces,
                          int32_t* faceNums);

/**
 * @brief 取面的节点表（**零拷贝只读视图**）。[STABLE]
 * @param[in]  mesh    网格句柄。
 * @param[in]  faceId  面号（0 .. faceNums−1）。
 * @param[out] nodes   出参节点号只读视图（长度 ≥ `*nodeNums`）。
 * @param[out] nodeNums 出参节点数（体面 = 3/4；边界面 = 3/4；线/点面 = 2/1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；面号越界返回
 *         XF_MESH_NOT_FOUND。
 * @note 面缝合（`05 篇 §3`）与接触从面选取都必须问"这个面由哪些节点构成"：
 *       `XfMesh_AskFaceAdjacency` 只给邻接单元数，**不给出面自身的顶点**——
 *       没有本入口，缝合就只剩"猜"。
 * @warning 视图只读；有效期 = 直到本句柄的 `XfMesh_AskGen` 递增或网格销毁
 *          （同 `XfMesh_ElemNodes` 的取舍）。世代号变了必须重取。
 * @see XfMesh_AskFaceAdjacency()
 */
XfStatus XfMesh_FaceNodes(XfMesh mesh, int64_t faceId, const int32_t** nodes,
                          int32_t* nodeNums);

/**
 * @brief 取单元的边表（**单元 → 边**方向，只读视图）。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[in]  elemId   单元号。
 * @param[out] edges    出参边号只读视图（长度 ≥ `*edgeNums`，元素为**边号**）。
 * @param[out] edgeNums 出参边数（体单元 = 12；面单元 = 4；线单元 = 1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；单元号越界返回
 *         XF_MESH_NOT_FOUND。
 * @note 边表与面表是**独立两张表**（`05 篇` XCMT-2/XCMT-3）：3D 网格的边由面
 *       导出，但 1D 单元（杆/梁/桁架）与二次单元的中节点推导必须直接给边表。
 * @warning 视图只读；有效期 = 直到本句柄的 `XfMesh_AskGen` 递增或网格销毁
 *          （同 `XfMesh_ElemNodes` 的取舍）。世代号变了必须重取。
 * @see XfMesh_AskEdgeAdjacency()
 */
XfStatus XfMesh_ElemEdges(XfMesh mesh, int64_t elemId, const int64_t** edges,
                          int32_t* edgeNums);

/**
 * @brief 取边的节点表（**零拷贝只读视图**）。[STABLE]
 * @param[in]  mesh    网格句柄。
 * @param[in]  edgeId  边号（0 .. edgeNums−1）。
 * @param[out] nodes   出参节点号只读视图（长度 ≥ `*nodeNums`）。
 * @param[out] nodeNums 出参节点数（2；含二次中节点时为 3）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；边号越界返回
 *         XF_MESH_NOT_FOUND。
 * @note 边缝合与接触线/边接触的候选对生成都以"两片共享哪些边、这些边由哪些
 *       节点构成"为输入；只给边号不给节点号时，上层必须回查两个单元再比对。
 * @warning 视图只读；有效期 = 直到本句柄的 `XfMesh_AskGen` 递增或网格销毁
 *          （同 `XfMesh_ElemNodes` 的取舍）。世代号变了必须重取。
 * @see XfMesh_AskEdgeAdjacency()
 */
XfStatus XfMesh_EdgeNodes(XfMesh mesh, int64_t edgeId, const int32_t** nodes,
                          int32_t* nodeNums);

/**
 * @brief 查询边—单元邻接（CSR 压缩格式的**只读视图**，与面邻接同风格）。[STABLE]
 * @param[in]  mesh      网格句柄。
 * @param[out] rowPtr    出参 CSR 行指针（`edgeElemNums + 1` 个元素，升序，首项恒
 *                       为 0；元素为**相邻单元号**）。
 * @param[out] edgeElem  出参 CSR 列索引（元素为**边号**）。
 * @param[out] edgeElemNums 出参边数（`rowPtr` 长度 = 本值 + 1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note **方向与面邻接严格一致**：「边 → 与该边相邻的单元」。面邻接已冻结为这个
 *       方向（A-108），若边邻接取相反方向，两张表会一反一正地混在同一段代码里，
 *       边界识别的正负判定会**静默反号**——症状是接触只在"应该不接触"的一侧激活。
 * @note 边界边的邻接单元数为 1，非流形边 > 2（后者网格创建期已被
 *       XF_MESH_NON_MANIFOLD 拒），故本视图天然区分边界与内部。
 * @warning 视图只读；有效期 = 直到本句柄的 `XfMesh_AskGen` 递增或网格销毁
 *          （同 `XfMesh_ElemNodes` 的取舍）。世代号变了必须重取。
 * @see XfMesh_AskFaceAdjacency()
 */
XfStatus XfMesh_AskEdgeAdjacency(XfMesh mesh, const int64_t** rowPtr,
                                  const int64_t** edgeElem, int64_t* edgeElemNums);

/**
 * @brief 取域数（**分区由 L3 产出**，未划分时恒为 1）。[STABLE]
 * @param[in]  mesh       网格句柄。
 * @param[out] domainNums 出参域数（≥1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 调用方**必须**先问域数再循环 `XfMesh_DomainElems`——域数由划分结果决定，
 *       不是输入参数，硬编码域数是并行装配最常见的越界来源。
 * @see XfMesh_DomainElems()
 */
XfStatus XfMesh_DomainNums(XfMesh mesh, int32_t* domainNums);

/**
 * @brief 取本域的单元清单（**零拷贝只读视图**，并行装配的元素来源）。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[in]  domainId 域号（0 .. domainNums−1）。
 * @param[out] elems    出参单元号只读视图（长度 ≥ `*elemNums`，**升序**）。
 * @param[out] elemNums 出参本域单元数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；域号越界返回
 *         XF_BAD_PARAM；网格未划分且 `domainId` 非 0 返回
 *         XF_MESH_NOT_PARTITIONED。
 * @note 这是 `22 篇` B-04 的硬阻断入口：并行装配需要**本域元素**才能起任务，
 *       而"全网格清单 + 本域号过滤"会把 O(N) 扫描放进每个任务的开销。
 * @note 清单**按单元号升序**且**按族分组**（ADR-05-7）：组内族号不变，故派发表
 *       在组外取一次即可。这两条顺序纪律同时是确定性的保证——`05 篇 §7.1` 要求
 *       域划分对同一输入恒定，升序输出让"同一份划分"在两次运行中给出同一串任务。
 * @warning 视图只读；有效期 = 直到本句柄的 `XfMesh_AskGen` 递增或网格销毁
 *          （同 `XfMesh_ElemNodes` 的取舍）。世代号变了必须重取。
 * @see XfMesh_DomainNums()
 * @see XfMesh_DofRange()
 */
XfStatus XfMesh_DomainElems(XfMesh mesh, int32_t domainId,
                            const int64_t** elems, int64_t* elemNums);

/**
 * @brief 取域的自由度区间（**域内连续**，与 `XfField_DomainRange` 同形）。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[in]  dofMap   自由度映射（须由**本网格**经 `XfMesh_DofMap` 建立）。
 * @param[in]  domainId 域号（0 .. domainNums−1）。
 * @param[out] begin    出参起始自由度下标（可空）。
 * @param[out] count    出参本域自由度个数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；域号越界返回
 *         XF_BAD_PARAM；`dofMap` 与本网格的域划分不同步（例如重排后未重建映射）
 *         返回 XF_MESH_DOF_MISMATCH。
 * @note **自由度在域内必须连续**（ADR-05-4 / ADR-06-3）：否则并行装配的元素贡献
 *       会散落到多个域的私有区，冲突面扩大 5–20×，且必须上锁或原子加——而浮点
 *       原子加的加法次序不可控，**直接破坏确定性**（ADR-06-4 故用升序折叠）。
 * @note 与 `Field/Field.h` 冻结的 `XfField_DomainRange` 语义**必须一致**：场侧从
 *       `XfFieldSpec.dofMap` 取映射，本入口由调用方显式传入，两者给出同一区间。
 *       分叉的后果不是崩溃，而是装配写到了别的位置——只有结果对比能发现。
 * @note ⚠ 本入口**必须**带 `dofMap` 形参：ADR-05-3 规定同一网格可建多个 DOF
 *       映射（静力 3/节点、瞬态模态 n×3、流体 4/节点各有编号规则），离开
 *       `dofMap` 就无法知道每节点几个自由度，也就没有唯一答案。
 * @warning 返回值是**独占写区**（对齐场侧 `XfField_DomainRange` 的语义）：
 *         halo 重叠区在此段**之外**，只能经 halo 交换更新。
 * @see XfMesh_DomainElems()
 * @see XfDofMap_Count()
 */
XfStatus XfMesh_DofRange(XfMesh mesh, XfDofMap dofMap, int32_t domainId,
                         int64_t* begin, int64_t* count);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 153 ⑦ · B1 批次新建块）
 *
 *   入口                       失败状态码                                                       出参
 *   ------------------------ ----------------------------------------------------------- ---------
 *   XfMesh_ElemNodes         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_FOUND /     保持原值
 *                            XF_ELEM_TYPE_MISMATCH
 *   XfMesh_ElemType          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_FOUND       保持原值
 *   XfMesh_ElemFaces         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_FOUND       保持原值
 *   XfMesh_FaceNodes         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_FOUND       保持原值
 *   XfMesh_ElemEdges         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_FOUND       保持原值
 *   XfMesh_EdgeNodes         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_FOUND       保持原值
 *   XfMesh_AskEdgeAdjacency  XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_DomainNums        XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_DomainElems       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_PARTITIONED 保持原值
 *   XfMesh_DofRange          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DOF_MISMATCH    保持原值
 *   ------------------------ ----------------------------------------------------------- ---------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：失败时
 *    不写出参（节点表 / 面表 / 边表 / 域清单 / 自由度区间等一律保持调用前的值）。
 *  · **码列口径** = 各入口 `@return` 散文承诺的失败码，**并**补上「本层当前恒返」的
 *    `XF_NOT_IMPLEMENTED` ⇒ 散文 / 矩阵 / 实现三层一致。
 *  · ⚠ **`XF_NOT_IMPLEMENTED` 是本头当前的事实**：本头 10 个入口的实现均为
 *    `tools/gen_stub.py` 生成的桩（`src/Mesh/Topology/Stub.cpp`），恒返该码 ⇒ 表中
 *    列它是**面向未来的正确写法**（桩换成真实实现后该码即退场，**不删码**）。
 *  · `XF_MESH_NOT_FOUND` = **实体不存在**（节点/单元/面/边号越界）；
 *    `XF_MESH_NOT_PARTITIONED` = 网格未做域划分（补救：改用单域或先划分）；
 *    `XF_MESH_DOF_MISMATCH` = DOF 布局与 `dofMap` 不同步（补救：重排后重建映射）；
 *    `XF_ELEM_TYPE_MISMATCH` = 单元族登记缺失。
 *  · 本头**不承诺** `XF_STALE_HANDLE` / `XF_OVERFLOW` / `XF_OOM` ⇒ 句柄失效判定、
 *    容量溢出与内存不足**尚未在本层落地**（**不凭空承诺**；落地后须同步补本表与散文）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MESH_TOPOLOGY_H */