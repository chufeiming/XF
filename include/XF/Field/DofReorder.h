/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   DofReorder.h
 *  模块:   field（L4） / reorder（自由度重排与子集）
 *  职责:   自由度块级置换与逆置换、主/副自由度索引映射、场级子集提取与合并、
 *          线性无关自由度提取（`txt/XF/05_网格与离散化设计.md §6`、`22 篇` B-10）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头只忠实执行置换，不做任何排序决策**。顺序由 L2 的 ordering 结果
 *      （AMD/COLAMD/ND/RCM）给出，本头只把它变成索引结构并提供逆。理由：排序
 *      的质量决定填充因子与带宽，判定依据在 `04 篇 §5`；把排序搬进 L4 会让
 *      "重排"这个纯索引操作背上算法策略，也没法单独测试逆置换的正确性。
 *
 *      **逆置换必须可校验，且校验是可执行的**（写入后回读逐位比对）。置换是
 *      静默失效的重灾区：方向弄反（perm 当 permInv 用）后**不崩溃、不报错**，
 *      只是把结果场映射到错误的自由度上，表现为"云图有值但位置不对"。
 *      ⇒ 双射性在建表时一次验完（O(n) 计数），回读比对给出独立的第二证据。
 *
 *      **与 `XfFieldSpec.dofMap` 的一致性是本头最容易出事的地方**：重排/提子集
 *      之后 `dofMap` 若不同步更新，场与矩阵就会**错位**——矩阵的列号与场的
 *      下标来自两套编号，解会写进错误的自由度，且这一类错误没有任何运行期
 *      信号。故本头提供 `XfDofSubset_CheckSync` 把这条纪律变成可执行的检查。
 *
 *      **状态码（D6 已闭环）**：`XF_SEG_FIELD` 段的 6 个序号已由项目负责人按
 *      ADR-0018 **统一分配**并写入冻结的 `Core/Status.h`：`XF_FIELD_PERM_NOT_BIJECTIVE`
 *      =1、`XF_FIELD_PERM_VERIFY_FAILED`=2、`XF_FIELD_SUBSET_INVALID`=3、
 *      `XF_FIELD_RANK_MISMATCH`=4、`XF_FIELD_DOFMAP_STALE`=5、`XF_FIELD_WEIGHT_ROW`=6。
 *      本头直接引用这些码，**不再自行取号**（多方各自占号是静默撞号故障）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、core/entity、mesh/data、field/data
 *  导出:   XfDofPerm、XfDofSubset、XfDofSubsetKind、XfDofWeights、
 *          XF_FIELD_PERM_NOT_BIJECTIVE、XF_FIELD_PERM_VERIFY_FAILED、
 *          XF_FIELD_SUBSET_INVALID、XF_FIELD_RANK_MISMATCH、XF_FIELD_DOFMAP_STALE、
 *          XF_FIELD_WEIGHT_ROW、XfDofPerm_Build、XfDofPerm_Verify、XfDofPerm_Map、
 *          XfDofPerm_RemapList、XfDofPerm_Remap、XfDofMap_RemapAsk、
 *          XfDofSubset_Remap、XfDofSubset_Split、XfDofSubset_Independent、
 *          XfDofSubset_ExtractField、XfDofSubset_MergeField、XfDofSubset_Weights、
 *          XfDofSubset_CheckSync
 *  不变量: perm 与 permInv 互为逆映射（逐位可验证）；forward[sub_dof] == dof 且
 *          inverse[dof] == src；不在子集内的源号其 forward 恒为 −1；重排后
 *          dofMap 的自由度总数与节点内宽度均与源一致（只换号、不换结构）
 *  线程:   置换与子集 immutable（建好后只读，可并发共享）；场级提取/合并
 *          ctx-confined（源场只读、目标场独占写）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（批次 B14：自由度重排与子集，补 B-10）
 *      2026-10-12  rev2  落实裁定 3/6：引用 Status.h 统一分配的 6 个 FIELD 码；
 *                        新增 `XfDofPerm_Remap`/`XfDofSubset_Remap`/`XfDofMap_RemapAsk`
 *                        补齐"重排后重建 dofMap"，闭合 B-10；原批量换号入口更名
 *                        `XfDofPerm_RemapList`（C 无重载，避免与新签名撞名）
 *      2026-10-20  rev3  新建「失败矩阵」块（`00 篇 §1.3`；G14-B 批次 B5）：13 个
 *                        公共入口逐行列码，消 W002-19~24（6 个 FIELD 码）；
 *                        纯注释、ABI 中性，未改任何签名/字段/枚举/宏
 *                            （⚠ 改动记录里**不得**写出矩阵块的标题字面：门禁按
 *                              全文**首次出现**锚定矩阵块 ⇒ 会把块锚到文件头部，
 *                              本头被误判为「无矩阵块」，W002 全部回弹）
 *      2026-10-20  rev4  **失败矩阵块的码名统一为全名**（D-10 裁定 37 ①；纯注释，
 *                        ABI 中性）：码列的短名一律改写为**登记表全名**
 *                        （`BAD_PARAM` ⇒ `XF_BAD_PARAM`、`FIELD_WEIGHT_ROW` ⇒
 *                        `XF_FIELD_WEIGHT_ROW`）⇒ 与 `Core/Status.h` 逐字对得上，
 *                        读者不必自己补前缀。
 *                        **只改写法、不改内容**：每行的码集合与先后顺序逐条不变
 *                        （仅名字变全名）；码列变宽 ⇒ 该表的码列与分隔线同步重排。
 *      2026-10-20  rev5  **失败矩阵块的表内几何对齐**（D-10 裁定 169 ①「表内自洽」；
 *                        纯注释、纯空白 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① **出参列**：表头「出参」标签与数据行出参列同在第 100 列，而分
 *                           隔线第三组起点原在第 99 列 ⇒ 两条分隔线的第三组各右移 1 列
 *                           （组长与表宽不变）⇒ 三者齐平；② **码列本就齐平**（第 30 列：
 *                           表头标签 = 第二组起点 = 数据行首码列 = 续行首码列）⇒ 未动；
 *                        ③ **码集合与码文本一字未改**（本块 `425–443`）。
 *      2026-10-24  rev6  **本入口（`XfDofPerm_RemapList`）的 `@return` 与失败矩阵块同批
 *                        补 `XF_FIELD_PERM_VERIFY_FAILED`**（负责人裁定 · 队列项
 *                        `S2-FIELD-DOFREORDER-A` 批次 1/2）：同头的 `XfDofPerm_Map` 对
 *                        **同一前置条件**（`verified` 须为 1）已明文承诺该码 ⇒ 批量路径
 *                        若返 `XF_BAD_PARAM` ⇒ 同一条件、单号与批量两条路径返不同码 ⇒
 *                        API 不自洽 ⇒ 本次补齐（**纯注释 ⇒ ABI 中性**：结构体/枚举/宏与
 *                        签名一字未动；rev5 记的 `425–443` 是**当时**行区间，历史不改写，
 *                        本条新增后本块整体顺延）。
 *============================================================================*/
#ifndef XF_FIELD_DOFREORDER_H
#define XF_FIELD_DOFREORDER_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ───────────────────────────────────────────────────────────────────────────
 * `XF_SEG_FIELD` 段状态码（D6 已闭环：项目负责人按 ADR-0018 统一分配）
 *
 * 下列 6 码已在冻结的 `Core/Status.h` 中定义，**本头不重复定义、不得改序号**。
 * 本块只登记"哪条语义归哪个码"，供本头各入口的 `@return` 与实现方对齐：
 *
 *   XF_FIELD_PERM_NOT_BIJECTIVE (1)  置换非双射：存在重复号或漏号（L2 的 ordering
 *                                     结果不合法，或拷贝时被截断）
 *   XF_FIELD_PERM_VERIFY_FAILED  (2)  逆置换回读逐位比对不一致（建表后的自检失败；
 *                                     属内核一致性故障，不可继续计算）
 *   XF_FIELD_SUBSET_INVALID      (3)  子集定义非法：索引越界、非单调、自指或重名
 *   XF_FIELD_RANK_MISMATCH       (4)  提取后线性无关自由度计数与约束掩码推得的
 *                                     预期值不符（掩码与自由度总数不同源）
 *   XF_FIELD_DOFMAP_STALE        (5)  场规格的 dofMap 与置换/子集不同源；**此时场与
 *                                     矩阵已错位**
 *   XF_FIELD_WEIGHT_ROW          (6)  插值权重行和偏离 1 超过容差（分区重心坐标
 *                                     失配；overset 与耦合插值的正确性前提）
 *
 * ⚠ 纪律（ADR-0018）：本段序号**只能由项目负责人统一发出**。任何工作流
 *   **不得自行取号**、不得复用其它段的码冒充——复用会让诊断把"场侧问题"报成
 *   "通用数据损坏"，路由到错误的模块处理器（`Status.h` 分段编码的唯一目的就是
 *   按层路由）。本批次（B14）是该段的首批获号工作流。
 * ──────────────────────────────────────────────────────────────────────── */

/**
 * @brief 主/副自由度的划分依据（**粒度只取调用方动作不同的四种**）。[STABLE]
 */
typedef enum XfDofSubsetKind : int {
    XF_DOF_SPLIT_ROW_OWNER  = 0,  ///< 按域归属切：并行直解的行归属（域连续性前提）
    XF_DOF_SPLIT_SCHEMA     = 1,  ///< 按物理块切：结构块为副、流体块为主（Schur 补）
    XF_DOF_SPLIT_CONSTRAINT = 2,  ///< 按约束切：被 SPC/MPC 固定者为副（Schur 补）
    XF_DOF_SPLIT_OVERSET    = 3   ///< 按插值子网格切：宿主为主、重叠为副
} XfDofSubsetKind;

/**
 * @brief 自由度置换（块级；**零拷贝只读视图**）。[STABLE]
 * @note 成员用 `///<` 尾随注释，故不逐字段写 `@param`——它是**出参**结构，
 *       语义由 `XfDofPerm_Build` 的契约说明界定。
 */
typedef struct XfDofPerm {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfDofPerm)**（属 ABI）
    int32_t  version;      ///< 契约版本（与 structSize 构成双版本门）
    int64_t  dofNums;      ///< 自由度总数（置换前后不变）
    int64_t  blockNums;    ///< 块数（COLAMD 块序；非块级置换时为 1）
    int32_t  verified;     ///< 1 = 逆置换已回读逐位比对通过；0 = 未校验
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
    const int64_t* perm;   ///< **旧号 → 新号**（零拷贝只读视图，长度 = dofNums）
    const int64_t* permInv;///< **新号 → 旧号**（零拷贝只读视图，长度 = dofNums）
} XfDofPerm;

/**
 * @brief 自由度子集（主/副划分、约束提取的统一描述）。[STABLE]
 * @note 成员用 `///<` 尾随注释。`forward` 用 −1 表示"不在本子集内"，而不是用
 *       另一张掩码位图：查一个号是否属于子集是热路径动作，省掉一次间接寻址。
 */
typedef struct XfDofSubset {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfDofSubset)**（属 ABI）
    int32_t  version;      ///< 契约版本（与 structSize 构成双版本门）
    int32_t  kind;         ///< XfDofSubsetKind（划分依据）
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
    int64_t  srcNums;      ///< 源（完整）自由度总数
    int64_t  dofNums;      ///< 本子集自由度总数
    const int64_t* forward;///< 源号 → 子集局部号（不在子集内恒为 −1）
    const int64_t* inverse;///< 子集局部号 → 源号（= forward 的逆）
} XfDofSubset;

/**
 * @brief 插值权重（CSR，只读视图；**分区重心坐标**）。[STABLE]
 * @note 成员用 `///<` 尾随注释。本结构**不是稀疏矩阵**，故不依赖 L2 的
 *       `XfMatDesc`：权重矩阵的稀疏模式由插值关系决定，在 L4 表达更直接。
 */
typedef struct XfDofWeights {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfDofWeights)**（属 ABI）
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
    int64_t  rowNums;      ///< 目标自由度个数（行数）
    const int64_t* rowPtr; ///< CSR 行指针（`rowNums + 1` 元素，升序，首项恒为 0）
    const int64_t* col;    ///< CSR 列索引（元素为**源**自由度号）
    const double*  val;    ///< 权重值（与 col 同长）
} XfDofWeights;

/**
 * @brief 建置换表并**一次性验证双射**（O(n) 计数，非排序）。[STABLE]
 * @param[in]  arena   Arena 作用域（permInv 与本结构在其上分配）。
 * @param[in]  perm    L2 ordering 给出的置换（**旧号 → 新号**，长度 = `dofNums`）。
 * @param[in]  dofNums 自由度总数（≥1）。
 * @param[out] out     出参置换表（只读视图，内部数组在 `arena` 上）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；长度不符返回 XF_BAD_PARAM；
 *         置换非双射（重复号或漏号）返回 `XF_FIELD_PERM_NOT_BIJECTIVE`
 *         且不写出参；Arena 容量不足返回 XF_OOM。
 * @note **本入口不做任何排序决策**，只把 L2 的结果转成索引结构并验证。顺序质量
 *       由 L2 负责（`04 篇 §5.3`），本层无权改写。
 * @note 双射用**计数**验证而非排序验证：置位后查重是 O(n)，排序验证是
 *       O(n log n) 且要额外缓冲区。置换构建在编排期一次性发生，不在热路径。
 * @warning `perm` 的方向是**约定**：旧号 → 新号。把它当逆用不会报错，只会让
 *          结果场映射到错误自由度（云图有值但位置不对）。故 `verified` 位必须
 *          经 `XfDofPerm_Verify` 置位后才可依赖。
 * @see XfDofPerm_Verify()
 */
XfStatus XfDofPerm_Build(XfArena* arena, const int64_t* perm, int64_t dofNums,
                         XfDofPerm** out);

/**
 * @brief 逆置换回读逐位比对（**写入后立即自检**，置位 `verified`）。[STABLE]
 * @param[in,out] perm 置换表（校验通过后 `verified` 置 1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；比对不一致返回
 *         `XF_FIELD_PERM_VERIFY_FAILED`且 `verified` 保持 0。
 * @note 校验式为：对每个 `i`，`permInv[perm[i]] == i` 且 `perm[permInv[i]] == i`。
 *       两个方向都要查——只查一个方向会漏掉"逆表自身有重复"的情形。
 * @note 这是**独立于建表的第二份证据**：建表验证的是输入 `perm` 是双射，本
 *       校验的是写出的 `permInv` 真的与它互逆。二者查的是不同的错误。
 * @see XfDofPerm_Build()
 */
XfStatus XfDofPerm_Verify(XfDofPerm* perm);

/**
 * @brief 单个自由度换号（旧号 → 新号；热路径直查，零分配）。[STABLE]
 * @param[in]  perm   置换表（`verified` 须为 1）。
 * @param[in]  oldDof 源自由度号（0 .. dofNums−1）。
 * @param[out] newDof 出参新自由度号。
 * @return XF_OK；参数非法或越界返回 XF_BAD_PARAM 且不写出参；`verified` 为 0
 *         返回 `XF_FIELD_PERM_VERIFY_FAILED`。
 * @note 单号查询不设缓存也不做内联展开：调用方应在循环外取 `perm` 指针，
 *       内层直接索引，而不是每号调一次本函数（每次都要过判码）。
 * @see XfDofPerm_Remap()
 */
XfStatus XfDofPerm_Map(const XfDofPerm* perm, int64_t oldDof, int64_t* newDof);

/**
 * @brief 批量换号（`idx[i] → out[i] = perm[idx[i]]`；COLAMD 结果的应用路径）。[STABLE]
 * @param[in]  perm 置换表（`verified` 须为 1）。
 * @param[in]  idx  源自由度号数组（长度 = `n`）。
 * @param[in]  n    元素个数（≥1）。
 * @param[out] out  出参新号数组（长度 = `n`；可与 `idx` **不同对象**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；`idx` 含越界号返回 XF_BAD_PARAM；
 *         `verified` 为 0 返回 `XF_FIELD_PERM_VERIFY_FAILED` 且不写出参。
 * @warning `out` **不得**与 `idx` 重叠（同一指针）——本入口不保证同址时的读取
 *          顺序，误用会得到半新半旧的数组。
 * @note 本入口只换**号**，不碰场与矩阵；要把置换装回自由度映射请用
 *       `XfDofPerm_Remap`（裁定 3：B-10 的闭合点）。
 * @see XfDofPerm_Map()
 * @see XfDofPerm_Remap()
 */
XfStatus XfDofPerm_RemapList(const XfDofPerm* perm, const int64_t* idx, int64_t n,
                             int64_t* out);

/**
 * @brief 查询 `XfDofMap` 的编号宽度（重排的**前提**，否则无从构造目标映射）。[STABLE]
 * @param[in]  dofMap     自由度映射句柄。
 * @param[out] dofPerNode 出参节点内自由度宽度（结构位移=3；模态=n×3；流体=4）。
 * @param[out] nodeNums   出参与之对应的节点数（可空）。
 * @param[out] dofNums    出参自由度总数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 冻结头只有 `XfMesh_DofMap`（建）与 `XfDofMap_Count`（查总数），**没有**
 *       任何入口能读出节点内宽度。而重排映射必须**复刻源的宽度**：宽度不同就
 *       不是"同一批自由度的重排"，而是换了一族自由度，场与矩阵必然错位。
 * @note 本入口是纯查询、不分配，可安全放进编排期的任何位置。
 * @see XfDofPerm_Remap()
 * @see XfDofMap_Count()
 */
XfStatus XfDofMap_RemapAsk(XfDofMap dofMap, int32_t* dofPerNode,
                           int32_t* nodeNums, int64_t* dofNums);

/**
 * @brief 把置换后的编号**装回一个真正的 `XfDofMap`**（裁定 3：闭合 B-10）。[STABLE]
 * @param[in]  arena Arena 作用域（目标映射的内部表在其上分配）。
 * @param[in]  perm  置换表（`verified` 须为 1）。
 * @param[in]  src   源自由度映射（宽度与总数由 `XfDofMap_RemapAsk` 复刻）。
 * @param[out] out   出参重排后的自由度映射。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；`perm` 与 `src` 的自由度
 *         总数不符返回 XF_FIELD_PERM_NOT_BIJECTIVE；`verified` 为 0 返回
 *         XF_FIELD_PERM_VERIFY_FAILED；Arena 不足返回 XF_OOM。
 * @note **只换号、不换结构**：输出的 `dofNums`、`dofPerNode`、`nodeNums` 与
 *       `src` 完全一致，只有"哪个节点占哪几个号"变了。这是重排的语义——若连
 *       宽度都变了，那就不是重排而是重建族。
 * @note 这是 B-10 的闭合点：此前重排后的映射只能"记在调用方自己手里"，那是约定
 *       不是契约。有了本入口，`XfFieldSpec.dofMap` 才能被真正地同步更新。
 * @note ⚠ 重排会**破坏域连续性**的原有排布，除非 `perm` 本身是按域分段构造的
 *       （`05 篇 §6` 要求把 perm 拆成连续段）。用破坏连续性的置换后仍按域直写，
 *       并行装配的无冲突前提即失效——见 `Mesh/Topology.h` 的 `XfMesh_DofRange`。
 * @see XfDofPerm_RemapList()
 * @see XfDofMap_RemapAsk()
 */
XfStatus XfDofPerm_Remap(XfArena* arena, const XfDofPerm* perm, XfDofMap src,
                         XfDofMap* out);

/**
 * @brief 把子集编号**装回一个真正的 `XfDofMap`**（约束提取后的重编号）。[STABLE]
 * @param[in]  arena Arena 作用域（目标映射的内部表在其上分配）。
 * @param[in]  sub   自由度子集（`dofNums` 即重编号后的阶数）。
 * @param[in]  src   源自由度映射（提供节点内宽度）。
 * @param[out] out   出参子集自由度映射。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；子集定义非法返回
 *         XF_FIELD_SUBSET_INVALID；`sub->srcNums` 与 `src` 的总数不符返回
 *         XF_FIELD_DOFMAP_STALE；Arena 不足返回 XF_OOM。
 * @note 与 `XfDofPerm_Remap` 的区别：**置换保总数、只换号；子集减总数、连号一起
 *       重编**。施加 SPC 后的重编号属于后者——被约束的号不再出现在映射里。
 * @note 有了本入口，`XfDofSubset_ExtractField` 取出的子集场可以配一个**同源**
 *       的 `dofMap`，从而让 `XfFieldSpec.dofMap` 与场布局重新一致。
 * @see XfDofSubset_Independent()
 * @see XfDofSubset_ExtractField()
 */
XfStatus XfDofSubset_Remap(XfArena* arena, const XfDofSubset* sub, XfDofMap src,
                           XfDofMap* out);

/**
 * @brief 主/副自由度切分（并行直解的行归属、Schur 补的块划分）。[STABLE]
 * @param[in]  arena      Arena 作用域（两组 forward/inverse 在其上分配）。
 * @param[in]  dofMap     源自由度映射（给出 srcNums）。
 * @param[in]  kind       划分依据（XfDofSubsetKind）。
 * @param[in]  flags      按 kind 解释的标志掩码（元素 = int32，每位 1 = 归副集）。
 * @param[out] primary    出参主集（元素归属 0 = 主）。
 * @param[out] secondary  出参副集（可空；元素归属 1 = 副）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；子集定义非法返回
 *         `XF_FIELD_SUBSET_INVALID`；Arena 不足返回 XF_OOM。
 * @note 两集**并集恒等于全集且互不相交**（由构造保证，不需调用方校验）。
 *       `XF_DOF_SPLIT_ROW_OWNER` 的主集即并行装配的行归属区——若用了非域连续
 *       的编号，主集会碎成多段，此时无锁装配的冲突面会扩大 5–20×（ADR-06-3）。
 * @note 两集的 `forward` 都覆盖**全集**（不在本集内为 −1），故同一张表可双向
 *       查归属，不必再维护一张掩码。
 * @see XfDofSubset_Independent()
 */
XfStatus XfDofSubset_Split(XfArena* arena, XfDofMap dofMap, int32_t kind,
                           const int32_t* flags, XfDofSubset* primary,
                           XfDofSubset* secondary);

/**
 * @brief 提取线性无关自由度并**连续重编号**（施加 SPC 后的重编号）。[STABLE]
 * @param[in]  arena      Arena 作用域。
 * @param[in]  dofMap     源自由度映射（给出 srcNums）。
 * @param[in]  constrained 掩码（长度 = srcNums；元素非 0 = 该 DOF 被约束）。
 * @param[out] out        出参子集（`forward` 对被约束号恒为 −1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；掩码长度不符返回
 *         XF_BAD_PARAM；计数与掩码推得的预期不符返回
 *         `XF_FIELD_RANK_MISMATCH`。
 * @note 本入口**只重编号，不删行**：全局矩阵的行列仍按原始 DOF 号布局，被约束
 *       的行/列在约束施加阶段置单位阵或消元（`06 篇 §10`）。把"删行"混进重排
 *       会让矩阵模式与编号规则两件事纠缠在一起，而模式必须按约束**后**的矩阵
 *       建立（两遍装配的第一遍）。
 * @note 约束掩码须与自由度**同源**（同一 `dofMap` 的编号规则下生成）。长度相同
 *       但编号规则不同的两个掩码在这里无法被察觉，故以计数校验兜底。
 * @see XfDofSubset_Split()
 */
XfStatus XfDofSubset_Independent(XfArena* arena, XfDofMap dofMap,
                                 const int32_t* constrained, XfDofSubset* out);

/**
 * @brief 按子集提取场（子集视图下的场，耦合块与 overset 插值的输入）。[STABLE]
 * @param[in]  arena 目标 Arena（新场在其上分配）。
 * @param[in]  src   源场（**只读**，布局须与 `sub->srcNums` 一致）。
 * @param[in]  sub   源自由度子集。
 * @param[out] dst   出参新场（同规格、`dofNums` = `sub->dofNums`）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；`src` 与 `sub` 不同源
 *         返回 `XF_FIELD_DOFMAP_STALE`；Arena 不足返回 XF_OOM。
 * @note 本入口是**按自由度号 gather**（不是按域截取）：分量数、值类型全部取自
 *       源场规格，故提取前后类型一致，不需要调用方做转换。
 * @note 目标场的 `XfFieldSpec.dofMap` **不会**由本入口自动改写。调用方须用
 *       `XfDofSubset_Remap` 显式造一个与本子集**同源**的映射，再交给
 *       `XfField_Create` 或自行装入规格——否则后续 `XfDofSubset_MergeField`
 *       会按错误映射回写。裁定 3 补齐 `XfDofSubset_Remap` 正是为了消掉这个
 *       "记在调用方自己手里"的约定。
 * @see XfDofSubset_Remap()
 * @see XfDofSubset_MergeField()
 */
XfStatus XfDofSubset_ExtractField(XfArena* arena, XfField src,
                                  const XfDofSubset* sub, XfField* dst);

/**
 * @brief 把副集场按主集布局合并（Schur 回代、overset 插值回写）。[STABLE]
 * @param[in]  arena    目标 Arena。
 * @param[in]  primary  主集场（作为基底，`out` 的初始值来源）。
 * @param[in]  sub      副集所依据的子集（须与 `primary` 同源同划分）。
 * @param[in]  secondary 副集场（**只读**）。
 * @param[out] dst      出参合并场（完整自由度布局）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；两者不同源返回
 *         `XF_FIELD_DOFMAP_STALE`；Arena 不足返回 XF_OOM。
 * @note **重名自由度不覆盖**：副集元素若映射到主集已占的号，返回
 *         `XF_FIELD_SUBSET_INVALID`而不是静默覆盖。Schur 回代
 *         里同一号被写两次，意味着划分假设已破，此时静默取后者会让结果依赖
 *         遍历顺序——**破坏确定性**。
 * @note `dst` 的数据段全部由本入口写入，**不读** `primary` 的数值内容
 *       （基底字段只提供布局）；需要叠加请由调用方在返回后显式相加。
 * @see XfDofSubset_ExtractField()
 */
XfStatus XfDofSubset_MergeField(XfArena* arena, XfField primary,
                                const XfDofSubset* sub, XfField secondary,
                                XfField* dst);

/**
 * @brief 校验收敛的插值权重 CSR（**权重由几何/overset 层给出，本层只校验与托管**）。[STABLE]
 * @param[in] arena  Arena 作用域（`XfDofWeights` 本体在其上分配；三个数组只读引用）。
 * @param[in] target 目标（宿主）自由度子集——权重矩阵的**行**取自它。
 * @param[in] source 源（子网格）自由度子集——权重矩阵的**列**取自它。
 * @param[in] nnz    非零权元素个数（= `rowPtr[target->dofNums]`）。
 * @param[in] rowPtr CSR 行指针（长度 = `target->dofNums + 1`）。
 * @param[in] col    CSR 列索引（元素为 `source` 的**局部号**，长度 = `nnz`）。
 * @param[in] val    权重值（长度 = `nnz`）。
 * @param[out] out   出参权重表（只读视图）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；行结构不符（长度、首项、
 *         升序）返回 `XF_FIELD_SUBSET_INVALID`；列号越出 source
 *         返回 XF_BAD_PARAM；**任一行权重和偏离 1 超过容差**返回
 *         `XF_FIELD_WEIGHT_ROW`；Arena 不足返回 XF_OOM。
 * @note 这是 B-10 所指"耦合插值权重"契约的落点。**权重的几何计算不在本头**：
 *       找出子网格节点落在宿主单元何处属于网格/几何职责，本层不反向依赖它。
 *       本入口负责的是**纯索引层的正确性**——行结构、列域、行内升序、行和为 1。
 * @note **行和为 1 是守恒的前提**：常值场插值后必须仍是该常值，否则每个时间步
 *       都在向系统注入或抽取能量，其表现是远场位移缓慢漂移，而单步残差看不出
 *       任何问题。故行和在**建表时**一次验完，不留到求解循环里逐行检查。
 * @note 行内权重**必须按源局部号升序**：顺序固定 ⇒ 求和顺序固定 ⇒ 结果逐位可
 *       复现；顺序不定则浮点加法次序不定，**破坏确定性**（`23 篇 §2`）。
 * @see XfDofSubset_ExtractField()
 */
XfStatus XfDofSubset_Weights(XfArena* arena, const XfDofSubset* target,
                             const XfDofSubset* source, int64_t nnz,
                             const int64_t* rowPtr, const int64_t* col,
                             const double* val, XfDofWeights* out);

/**
 * @brief 校验场规格与子集**是否同源**（把"场与矩阵错位"变成可执行检查）。[STABLE]
 * @param[in] spec 场规格（读 `dofNums` 与 `dofMap`）。
 * @param[in] sub  自由度子集（或置换）。
 * @return XF_OK；规格与子集一致；不一致（自由度总数对不上或来源不同）返回
 *         `XF_FIELD_DOFMAP_STALE`。
 * @note **这是本头最重要的一条纪律的落地**：重排或提子集之后，若 `dofMap`
 *       没有同步更新，场下标与矩阵列号就来自两套编号，解会写进错误的自由度。
 *       这类错误**没有任何运行期信号**——矩阵合法、场合法、残差也收敛，只是
 *       结果错了。故把它做成一次显式检查并放在装配入口处调用。
 * @note **检测不能替代修正，但修正已在本头就位**（裁定 3）：`XfDofPerm_Remap` 与
 *       `XfDofSubset_Remap` 负责造出正确的映射，本入口负责在装配入口处**挡住**
 *       没同步的规格。二者缺一不可——只有修正会漏检，只有检测无处可修。
 * @see XfDofPerm_Remap()
 * @see XfDofSubset_Remap()
 * @see XfField_AskSpec()
 */
XfStatus XfDofSubset_CheckSync(const XfFieldSpec* spec, const XfDofSubset* sub);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；G14-B 批次 B5 新建块）
 *
 *   入口                       失败状态码                                                                 出参
 *   ------------------------ --------------------------------------------------------------------- -------
 *   XfDofPerm_Build          XF_BAD_PARAM / XF_NOT_IMPLEMENTED /                                   保持原值
 *                            XF_FIELD_PERM_NOT_BIJECTIVE / XF_OOM
 *   XfDofPerm_Verify         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_PERM_VERIFY_FAILED       保持原值
 *   XfDofPerm_Map            XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_PERM_VERIFY_FAILED       保持原值
 *   XfDofPerm_RemapList      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_PERM_VERIFY_FAILED       保持原值
 *   XfDofMap_RemapAsk        XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                     保持原值
 *   XfDofPerm_Remap          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_PERM_NOT_BIJECTIVE /     保持原值
 *                            XF_FIELD_PERM_VERIFY_FAILED / XF_OOM
 *   XfDofSubset_Remap        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_SUBSET_INVALID /         保持原值
 *                            XF_FIELD_DOFMAP_STALE / XF_OOM
 *   XfDofSubset_Split        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_SUBSET_INVALID / XF_OOM  保持原值
 *   XfDofSubset_Independent  XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_RANK_MISMATCH            保持原值
 *   XfDofSubset_ExtractField XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_DOFMAP_STALE / XF_OOM    保持原值
 *   XfDofSubset_MergeField   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_DOFMAP_STALE / XF_OOM    保持原值
 *   XfDofSubset_Weights      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_SUBSET_INVALID /         保持原值
 *                            XF_FIELD_WEIGHT_ROW / XF_OOM
 *   XfDofSubset_CheckSync    XF_NOT_IMPLEMENTED / XF_FIELD_DOFMAP_STALE                            保持原值
 *   ------------------------ --------------------------------------------------------------------- -------
 *
 *  共同纪律（对全表成立）：
 *  · **码列口径** = 本头各入口 `@return` **明文承诺**的失败码 ∪ `XF_NOT_IMPLEMENTED`
 *    （本头实现当前是生成桩，恒返 `XF_NOT_IMPLEMENTED` ⇒ 该码是**当前实际返回**；
 *    列进去是面向未来的正确写法，桩换成真实实现后契约依然成立）。
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：本头
 *    全部入口的 `@return` 都写明「不写出参」⇒ 出参一律**保持原值**。
 *  · **不同源一律 `XF_FIELD_DOFMAP_STALE`**：场规格的 `dofMap` 与置换/子集不同源
 *    时（场与矩阵已错位）返它；`XF_BAD_PARAM` 只留给**参数本身非法**（NULL 出参、
 *    越界号、掩码长度不符、置换长度不符）。
 *  · 六个 FIELD 码的语义：`XF_FIELD_PERM_NOT_BIJECTIVE` = 置换非双射（重复号或
 *    漏号）；`XF_FIELD_PERM_VERIFY_FAILED` = 逆置换回读逐位比对不一致（此时
 *    `verified` 保持 0）；`XF_FIELD_SUBSET_INVALID` = 子集定义非法（索引越界、
 *    非单调、自指或重名）；`XF_FIELD_RANK_MISMATCH` = 提取后线性无关自由度计数与
 *    约束掩码推得的预期值不符；`XF_FIELD_DOFMAP_STALE` = 场规格与置换/子集不同源；
 *    `XF_FIELD_WEIGHT_ROW` = 插值权重行和偏离 1 超过容差。
 *  · ⚠ **`XfDofSubset_MergeField` 不列 `XF_FIELD_SUBSET_INVALID`**：该码只出现在
 *    该入口的 `@note`（`:348-349`）**不是 `@return`** ⇒ 按「**只有 `@return`
 *    散文才算承诺**」的口径不列（该码由 `_Remap` / `_Split` / `_Weights` 三行承诺）。
 *  · ⚠ **`XfDofSubset_CheckSync` 不列 `XF_BAD_PARAM`**：其 `@return` 未承诺该码
 *    （只承诺 `XF_FIELD_DOFMAP_STALE`）⇒ 矩阵**追平散文**，不追平模板。
 *  · 六个 FIELD 码的**序号**由项目负责人按 ADR-0018 统一分配（见本头
 *    「`XF_SEG_FIELD` 段状态码」块）；本表只登记**语义归属**，**不得改序号**、
 *    不得复用别段的码冒充。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_FIELD_DOFREORDER_H */