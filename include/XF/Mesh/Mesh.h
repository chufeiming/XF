/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Mesh.h
 *  模块:   mesh（L3） / data（网格数据模型）
 *  职责:   网格数据模型的**唯一跨模块契约**：节点、单元、边面、自由度映射
 *          （`txt/XF/05_网格与离散化设计.md`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是接口先行的首批冻结对象（批次 B2），也是 XF 最重要的接缝**：
 *      L3 以上的每一层——场与自由度（L4）、单元离散（L5）、本构（L6）、
 *      弱形式与装配（L7）、求解编排（L8）——都要经它取拓扑与编号。若此头
 *      事后改动，全套件的装配代码同时改写；故先冻结，且**只增不改**。
 *
 *      **结构数组（SoA）而非对象数组（AOS）**：`XfMesh` 全是扁平数组，
 *      没有一个 `class XfNode`。理由是性能形态——装配是
 *      "for each elem: for each node: gather" 的访存密集型，SoA 让节点坐标
 *      连续可向量化为 SIMD 寄存器流，AOS 则每次取坐标要跨 3 个 cache line。
 *      千万节点模型下这一条就是 10 倍量级差距，不是微优化。
 *
 *      **单元几何统一为"积分点 + 雅可比"，不暴露节点坐标**：
 *      L5 单元族只拿到积分点处的坐标与雅可比（`XfElemPoint`），拿不到单元
 *      节点表。好处是①同族不同阶可共享求值路径；②单元族实现无法偷偷访问
 *      拓扑（防止单元内核依赖网格内部布局）；③换网格格式不影响单元库。
 *      代价是壳单元的厚度方向等"单元级"信息须显式经属性通道给出——
 *      这是刻意的：壳属性属材料/截面语义，不属几何语义。
 *
 *      **自由度映射（`XfDofMap`）与网格解耦**：自由度编号的规则随分析类型
 *      变化（静力 3/节点 vs 瞬态模态 n×3 vs 流体 4/节点 vs 混合阶插值）。
 *      若把编号规则写进网格，DOF 映射就绑死在静力上。解耦后同一网格可被
 *      不同分析复用而无需重建——这是 Ansys/MPC 的做法，Fluent 也一致。
 *
 *      **坐标与单位的双重纪律**：XF 的浮点计算内部恒用 **SI 基本单位
 *      （m / kg / s / K / mol）**，调用方单位只经 `XfUnitSet` 在**边界**换算。
 *      后果是"单位搞错"类事故从运行期错误降为**建模型期错误**（可静态发现）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem
 *  导出:   XfUnitSet、XfElemType、XfElemFamily、XfElemInfo、XfElemBlock、XfElemPoint、XfMeshStat、
 *          XF_ELEM_MAX_NODE、XfElem_AskInfo、XfMesh_Create、XfMesh_AskGen、XfMesh_Stats、
 *          XfMesh_Bounds、XfMesh_DofMap、XfDofMap_Count、XfMesh_AskFaceAdjacency、XfMesh_Destroy
 *  不变量: 单元节点索引全部 < nodeNums；退化单元在建模期即被拒（XF_MESH_DEGENERATE）；
 *          XfMesh 一经 Create 拓扑结构只读（仅场量可变）；连接表长度恒等于各块声明长度之和；
 *          每块的 nodeNums / family 恒等于其 XfElemType 的静态描述与规范拓扑族
 *  线程:   XfMesh 拓扑 immutable；XfDofMap immutable；二者可被多线程并发读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B2：接缝契约冻结）
 *      2026-10-12  rev4  拓扑世代契约澄清：①`@warning` 改为"拓扑在单次分析步内 immutable，
 *                        重排/缝合/修复产出**新句柄**而非原地修改"（初版措辞与
 *                        `Renumber.h`/`Sew.h` 的建模期语义矛盾）；②新增 `XfMesh_AskGen`——
 *                        零拷贝视图若无失效判据，跨重排使用会**静默悬空**（`01 篇 §8`
 *                        明令禁止的失效形态）。补「导出」清单。
 *                        ⚠ 这是**契约澄清**而非能力变更：它不新增能力，只把
 *                          已经存在但未写明的失效规则写成可检测的形式。
 *      2026-10-11  rev2  **首次冻结前的缺陷修正**（ABI 快照尚未生成，成本最低）：
 *                        ① `XfElem_AskInfo` 的出参去掉 `const`——带 const 的出参
 *                           实现无法写入，调用方只会读到未初始化内存（编译级缺陷）；
 *                        ② 补 `XfMesh_Create` 声明——盒式头「导出」列出它但头内
 *                           无声明，属幽灵 API（无此入口则网格无法被创建）；
 *                        ③ `XfMesh_AskFaceAdjacency` 改为完整 CSR
 *                           （`rowPtr` + `faceElem` 两个数组）——只给一个数组时
 *                           有限体积法的面对邻接根本无法建立；
 *                        ④ 守卫名按路径派生改为 `XF_MESH_MESH_H`（原 `XF_MESH_DATA_H`
 *                           不符合 `01 篇 §11.1`，且会被门禁 L006 判红）；
 *                        ⑤ 新增 `XF_ELEM_MAX_NODE` 宏，`XfElemPoint` 的定长数组
 *                           维度绑定到它（消除字面量 24 这一"隐含契约"）；
 *                        ⑥ 「导出」清单与实际声明对齐（补 XfMeshStat、
 *                           XfMesh_AskFaceAdjacency）。
 *                        ⚠ 上述均为**修正**而非新增能力，故仍属 0.1.0 的
 *                          B2 批次，不触发 minor 递增。
 *      2026-10-24  rev5  **新建「失败矩阵」块**（`00 篇 §1.3`；G14 批次
 *                        `S2-FAILMATRIX-BATCH`）：8 个入口逐行列码（散文承诺 +
 *                        本层当前恒返的 `XF_NOT_IMPLEMENTED`）⇒ 纯注释 ⇒
 *                        接口/字段/枚举成员/宏均未动 ⇒ ABI 中性
 *      2026-10-25  rev6  **拓扑族语义 + 连接表长度入签名 + 多族模型**
 *                        （队列项 `ELEM-BEAM-CONTRACT-BATCH`；裁定 254 ③④⑤⑦）
 *                        ① `XF_ELEM_BEAM2 = 23`（**只追加**；`XF_ELEM_MAX_NODE`
 *                           **不提升** ⇒ 24 仍覆盖全部 24 族）；
 *                        ② `XF_ELEM_LINE` 尾注「梁」**同窗更正**（梁已另立族 ⇒
 *                           原尾注与正本冲突 ⇒ 违「诚实优先于体面」）；
 *                        ③ **另立拓扑族枚举** `XfElemFamily`（**不复用**
 *                           `XfElemType` ⇒ 不改既有成员语义）+ **单元块描述**
 *                           `XfElemBlock`（求值族 + 拓扑族 + 每单元节点数 +
 *                           块内单元数 + 连接表偏移）；
 *                        ④ `XfMesh_Create` 签名 **6 参 → 8 参**（**新增形参 3**：
 *                           块数 `blockNums` / 块数组 `blocks` / 显式连接表长度
 *                           `elemsLen`；**移除**原 `elemNums` ⇒ 单元数改由
 *                           `blocks[i].elemNums` 给出）⇒ 网格**不再是单族模型**；
 *                        ⑤ 失败矩阵补 `XF_OOM` / `XF_OVERFLOW`（此前散文承诺
 *                           与实现**两处落差**在此闭合 ⇒ 只**补承诺**、不放宽）。
 *============================================================================*/
#ifndef XF_MESH_MESH_H
#define XF_MESH_MESH_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"    // XfArena（网格元数据在其上分配）——盒式头「依赖」写了，
                            // 这里就**必须**真的 include；否则 `XfMesh_Create` 的
                            // 声明处报「XfArena was not declared」，而错误行号指向
                            // 形参表，离真正的成因隔着一个 #include。

#ifdef __cplusplus
extern "C" {
#endif

// `XfMesh` / `XfDofMap` 的类型声明在 `XF/Core/Entity.h`（L0 登记），此处不重复

/// 单位制（内部计算恒为 SI；本枚举只描述**输入数据**的声明单位）[STABLE]
typedef enum XfUnitSet : int {
    XF_UNIT_SI       = 0,  ///< m kg s K（XF 内部原生单位）
    XF_UNIT_MM_MKG_S = 1,  ///< mm kg s K（机械 CAE 事实标准）
    XF_UNIT_M_KG_MS  = 2,  ///< m  kg  ms K（显式动力学常用）
    XF_UNIT_INCH_LBF = 3   ///< in lbf s F（英制）
} XfUnitSet;

/// 单元几何族（**族**而非具体形状：同族共享求值/积分路径）[STABLE]
typedef enum XfElemType : int {
    XF_ELEM_POINT     = 0,  ///< 点（质量点/热容节点）
    XF_ELEM_LINE      = 1,  ///< 杆/桁架（二节点，1D）
    XF_ELEM_TRI2      = 2,  ///< 二节点三角形（常用于接触面/流体面）
    XF_ELEM_TRI3      = 3,  ///< 三节点三角形
    XF_ELEM_QUAD4     = 4,  ///< 四节点四边形
    XF_ELEM_QUAD8     = 5,  ///< 八节点二次四边形
    XF_ELEM_TET4      = 6,  ///< 四节点四面体
    XF_ELEM_TET10     = 7,  ///< 十节点二次四面体
    XF_ELEM_HEX8      = 8,  ///< 八节点六面体
    XF_ELEM_HEX20     = 9,  ///< 二十节点二次六面体
    XF_ELEM_PENTA6    = 10, ///< 六节点五面体
    XF_ELEM_PENTA15   = 11, ///< 十五节点二次五面体
    XF_ELEM_PYRAM5    = 12, ///< 五节点金字塔
    XF_ELEM_WEDGE6    = 13, ///< 六节点楔形
    XF_ELEM_WEDGE15   = 14, ///< 十五节点二次楔形
    XF_ELEM_SHELL3    = 15, ///< 三节点壳/膜（1D 厚度离散）
    XF_ELEM_SHELL4    = 16, ///< 四节点壳/膜
    XF_ELEM_SHELL6    = 17, ///< 六节点二次壳
    XF_ELEM_SHELL8    = 18, ///< 八节点二次壳
    XF_ELEM_VOICE8    = 19, ///< 八节点六面体声单元（声固耦合）
    XF_ELEM_LAYER4    = 20, ///< 四节点叠层单元（复合壳/超单元）
    XF_ELEM_PENTA6L   = 21, ///< 六节点楔形，**层状**（层间可分裂）
    XF_ELEM_HEX8L     = 22, ///< 八节点六面体，**层状**（层间可分裂）
    XF_ELEM_BEAM2     = 23  ///< 二节点 3D 梁（6 DOF/节点：3 平移 + 3 转角）
} XfElemType;

/**
 * @brief 单元的**拓扑族**（按连通性/节点拓扑分类）。[STABLE]
 * @note ★ **与 `XfElemType` 正交，且二者不可互推**：`XfElemType` 描述**求值**
 *       语义（形函数/积分路径/DOF 宽度），`XfElemFamily` 描述**拓扑**语义
 *       （连通性模板与退化判据）。
 *       ⇒ 24 个求值族中 **20 个**与别的族**节点数相同**（2:LINE+TRI2+BEAM2 ·
 *       3:TRI3+SHELL3 · 4:QUAD4+TET4+SHELL4+LAYER4 · 6:PENTA6+WEDGE6+SHELL6+
 *       PENTA6L · 8:QUAD8+HEX8+SHELL8+VOICE8+HEX8L · 15:PENTA15+WEDGE15）
 *       ⇒ **单靠节点数不可反推拓扑族** ⇒ 必须**显式携带**两个量。
 * @note **取值域随枚举扩张**：新增族**只追加**成员，现值一律不动
 *       （编号永不复用 · `00 篇` 不变式 1）。
 * @note **几何/语义分叉族**：`XF_FAMILY_VOICE` 几何 ≡ HEX 而语义为声单元；
 *       `XF_FAMILY_PENTA` 与 `XF_FAMILY_WEDGE` 几何同形同节点数 ⇒ 二者
 *       **须由调用方按实际建模意图择一**（本枚举表达**拓扑模板**，
 *       `XfElemType` 表达**求值语义** ⇒ 二者并存即可消歧）。
 */
typedef enum XfElemFamily : int {
    XF_FAMILY_POINT   = 0,  ///< 点拓扑（1 节点 · 0 边）
    XF_FAMILY_LINE    = 1,  ///< 线拓扑（2 节点 · 1 边）
    XF_FAMILY_TRI     = 2,  ///< 三角形面拓扑（3 节点 · 3 边）
    XF_FAMILY_QUAD    = 3,  ///< 四边形面拓扑（4 节点 · 4 边）
    XF_FAMILY_TET     = 4,  ///< 四面体拓扑（4 节点 · 6 边 · 4 面）
    XF_FAMILY_HEX     = 5,  ///< 六面体拓扑（8 节点 · 12 边 · 6 面）
    XF_FAMILY_PENTA   = 6,  ///< 五面体拓扑（几何同 WEDGE）
    XF_FAMILY_PYRAMID = 7,  ///< 金字塔拓扑（5 节点 · 8 边 · 5 面）
    XF_FAMILY_WEDGE   = 8,  ///< 楔形拓扑（6 节点 · 9 边 · 5 面）
    XF_FAMILY_SHELL   = 9,  ///< 壳/膜面拓扑（面模板 · 厚度方向另给）
    XF_FAMILY_VOICE   = 10, ///< 声单元拓扑（几何同 HEX8 · 求值族不同）
    XF_FAMILY_LAYER   = 11  ///< 叠层拓扑（几何归属未定 · 4 节点）
} XfElemFamily;

/**
 * @brief 单元族的静态描述（与具体网格实例无关，可全局缓存）[STABLE]
 * @note 成员用 `///<` 尾随注释，故此处不逐字段写 `@param`——它经
 *       `XfElem_AskInfo` 作为**出参**交付，语义由该函数的契约说明。
 */
typedef struct XfElemInfo {
    int32_t     elemType;    ///< XfElemType 取值
    int32_t     nodeNums;    ///< 每单元节点数
    int32_t     dim;         ///< 族的几何维数（0/1/2/3：点/线/面/体；族静态常量）
    int32_t     isSolid;     ///< 1 = 体单元；0 = 面/线/点单元
    int32_t     isLayered;   ///< 1 = 层状（可分裂层）；0 = 非层状
    int32_t     isShell;     ///< 1 = 壳/膜（需厚度方向）；0 = 否
    int32_t     order;       ///< 阶次（1 = 线性；2 = 二次）
    int32_t     gpNums;      ///< 默认求积点数
    const char* name;        ///< 稳定名（如 "HEX20"），恒非 NULL，不释放
} XfElemInfo;

/**
 * @brief 单元块描述（网格**多族**模型的一族）。[STABLE]
 * @note 成员用 `///<` 尾随注释，故此处不逐字段写 `@param`——它是**入参结构**，
 *       语义由 `XfMesh_Create` 的契约说明界定。
 * @note ★ **为什么需要块（rev6）**：网格**不再是单族模型** ⇒ 一个网格可由
 *       **若干族**的单元构成 ⇒ 每族须自带「求值族 / 拓扑族 / 每单元节点数 /
 *       单元数」⇒ 校验与退化判据**按块**进行（不同拓扑模板的退化判据不同）。
 * @note ★ **`nodeNums` 与 `family` 是**可交叉校验的**冗余量**：二者都由
 *       `type` 唯一决定 ⇒ 实现侧**双向对账**（不符即 `XF_BAD_PARAM`）
 *       ⇒ 冗余不是「可以填错」⇒ 填错当场被拒，不进网格。
 */
typedef struct XfElemBlock {
    XfElemType   type;      ///< 求值族（决定形函数/积分路径/DOF 宽度）
    XfElemFamily family;    ///< 拓扑族（决定连通性模板与退化判据）
    int32_t      nodeNums;  ///< 每单元节点数（须 == 该 type 静态描述的 nodeNums）
    int64_t      elemNums;  ///< 本块的单元数（≥1）
    int64_t      offset;    ///< 本块在连接表中的起始单元下标（= 前面各块 elemNums 之和）
} XfElemBlock;

/**
 * @brief 查询单元族静态描述。[STABLE]
 * @param[in]  type 单元族。
 * @param[out] info 出参描述（**出参不得带 const**——否则实现无法写入，
 *              调用方只会读到未初始化内存）。
 * @return XF_OK；type 越界或 info 为 NULL 返回 XF_BAD_PARAM。
 * @note 返回的内容是**只读值拷贝**，不是内部静态表的指针——调用方可以自由
 *       改写自己的副本，不会影响内核。代价是一次 40 字节拷贝，可忽略。
 */
XfStatus XfElem_AskInfo(XfElemType type, XfElemInfo* info);

/// 单元族单单元最大节点数（**属 ABI**：`XfElemPoint` 的定长数组维度绑定到它）
/// ⚠ 这个宏不是"随便给的上限"：它直接决定 `XfElemPoint` 的栈/缓存占用。
///   24 覆盖当前全部 24 个单元族（含二次二十节点体；梁为 2 节点）。若将来引入
///   27 节点超二次体或 20 节点楔形二次体，**必须先提升本宏**，
///   否则形函数梯度数组溢出——且溢出发生在热路径上，不会在编译期报错。
///   提升本宏会改变 `XfElemPoint` 的尺寸（**破坏性变更**，见 `22 篇 §2.1`）。
#define XF_ELEM_MAX_NODE 24

/**
 * @brief 单元求值点：积分点处的坐标与雅可比（**单元内核的输入契约**）[STABLE]
 * @note 结构体成员用 `///<` 尾随注释，故此处不逐字段写 `@param`——它是
 *       单元内核的**输入契约**，语义由 L5 的单元族 vtable 契约说明。
 */
typedef struct XfElemPoint {
    double    xi[3];                            ///< 自然坐标（三节点以上单元用前二维；第三维为 0）
    double    x[3];                             ///< 物理坐标（SI，米）
    double    jacobian;                         ///< 积分权重 × |det J|（乘好了，单位 m^dim）
    double    dNdx[3][XF_ELEM_MAX_NODE];        ///< 形函数梯度 ∂N_a/∂x_b（**行主序**，a=节点，b=方向）
    double    N[XF_ELEM_MAX_NODE];              ///< 形函数值 N_a
} XfElemPoint;

/// 网格统计（性能归因与规模对标的入口）[STABLE]
typedef struct XfMeshStat {
    int64_t nodeNums;       ///< 节点数
    int64_t elemNums;       ///< 单元数
    int64_t faceNums;       ///< 内部面数（已缝合）
    int64_t edgeNums;       ///< 边数（已缝合）
    int64_t dofNums;        ///< 约束前的自由度总数
    int64_t fixedDofNums;   ///< 被 SPC 固定的自由度（预估）
    int64_t linalgNums;     ///< 线性无关自由度（矩阵实际阶数）
} XfMeshStat;

/**
 * @brief 由调用方提供的节点/单元数组创建网格。[STABLE]
 * @param[in]  arena    Arena 作用域（网格元数据在其上分配）。
 * @param[in]  nodeNums 节点数（≥1）。
 * @param[in]  coords   节点坐标数组（`3 * nodeNums` 个 double，SI 米，**行主序
 *                      x0,y0,z0, x1,y1,z1, …**）。
 * @param[in]  blockNums 单元块个数（≥1）。
 * @param[in]  blocks   单元块描述数组（长度 ≥ `blockNums`；**每块一族**）。
 * @param[in]  elemsLen 连接表长度（int32 元素个数；须恒等于各块声明长度之和）。
 * @param[in]  elems    单元连接数组（`elemsLen` 个 int32；块内按该块的
 *                      `nodeNums` 排列，块间按 `blocks` 顺序首尾相接）。
 * @param[out] mesh     出参网格句柄。
 * @return XF_OK；参数非法（含长度不符、索引越界、重合节点、族与节点数不自洽）
 *         返回 XF_BAD_PARAM；退化单元返回 XF_MESH_DEGENERATE；非流形返回
 *         XF_MESH_NON_MANIFOLD；内存不足返回 XF_OOM；数值溢出返回 XF_OVERFLOW。
 * @note **XF 不生成网格，只接收网格**。本入口是"网格从哪里来"的唯一答案：
 *       IO 读自有 XCM / 第三方网格文件，或测试/上层构造，都走这里。
 *       拓扑缝合、编号重排、分区在创建后由各自入口完成。
 * @note ★ **多族模型（rev6）**：网格**不再**假定单一单元族 ⇒ `blocks` 逐块给出
 *       「求值族 + 拓扑族 + 每单元节点数 + 块内单元数 + 连接表偏移」⇒ 四项校验
 *       （长度不符 / 索引越界 / 退化 / 非流形）**按块**进行（各块拓扑模板不同 ⇒
 *       退化判据不同）。
 * @note ★ **非流形判据的可判定范围（rev6 · 诚实边界）**：非流形 = **同一条拓扑边
 *       被多于两个单元共享** ⇒ 判据需要「边模板」⇒ **边模板只对拓扑模板可判定的
 *       族成立**（LINE / TRI / TET / QUAD / SHELL 的线性阶形态）⇒ 其余族（如 HEX /
 *       PENTA / WEDGE / PYRAMID 的高阶形态）的**边模板尚无冻结契约** ⇒ 本窗**不可
 *       判定** ⇒ 兑现依赖缝合批（`S2-MESH-SEW`）的边/面拓扑 ⇒ **不承诺**。
 * @warning ⚠ **本窗不承诺混合族网格的「可解」**（缺口 **C**，裁定 251 ②）：同一
 *          网格内若同时存在要求**不同节点自由度宽度**的族（如 3/节点的实体族与
 *          6/节点的梁族）⇒ **自由度映射无定义**（`XfMesh_DofMap` 的宽度是
 *          **每网格一个**）⇒ ⇒ 混合族网格**拓扑面成立、可解面不成立**。
 * @warning **拓扑在单次分析步内 immutable**；重排/缝合/修复属**建模期**操作，
 *          产出**新的 `XfMesh` 句柄**，而非原地修改。
 *          ⚠ 2026-10-12 rev4 澄清（此前措辞与 `Renumber.h`/`Sew.h` 矛盾）：
 *            初版写的是"拓扑一经 Create 即 immutable，任何改拓扑的意图必须重建
 *            网格"——字面上没错，但**没有说清"重建"产出的新句柄与旧视图的关系**，
 *            导致零拷贝视图可能跨重排**静默悬空**。
 *            现补足：①重排/缝合/修复一律产出新句柄；②用 `XfMesh_AskGen` 的世代号
 *            判定视图是否失效。**静默悬空是本项目明令禁止的失效形态**
 *            （见 `01 篇 §8`），故必须可检测。
 */
XfStatus XfMesh_Create(XfArena* arena, int64_t nodeNums, const double* coords,
                       int64_t blockNums, const XfElemBlock* blocks,
                       int64_t elemsLen, const int32_t* elems, XfMesh* mesh);

/**
 * @brief 查询网格的**拓扑世代号**（零拷贝视图的有效期判据）。[STABLE]
 * @param[in]  mesh 网格句柄。
 * @param[out] gen  出参世代号（初建为 1，每次重排/缝合/修复产出新句柄后递增）。
 * @return XF_OK；mesh/gen 为 NULL 返回 XF_BAD_PARAM。
 * @note **为什么需要它**：`XfMesh_AskFaceAdjacency`、`XfMesh_ElemNodes` 等返回的是
 *       内部数组的**零拷贝只读视图**。若调用方跨一次建模期操作（重排/缝合）继续
 *       使用旧视图，而那些操作重建了内部数组，则视图**静默悬空**——
 *       读到的是已释放或已改写的内存，且没有任何错误码。
 *       ⇒ 本入口把这种失效变成**可检测**的：调用方记录 `gen`，
 *       使用视图前比对，不一致即重取。
 * @warning 本入口**只覆盖拓扑世代**。场的分片边界由域划分决定，
 *          其失效判据是 `XfField_DomainRange` 的域号，不是本世代号。
 */
XfStatus XfMesh_AskGen(XfMesh mesh, uint32_t* gen);

/**
 * @brief 查询网格规模统计。[STABLE]
 * @param[in]  mesh 网格句柄。
 * @param[out] stat 出参统计。
 * @return XF_OK；mesh/stat 为 NULL 或句柄非法返回 XF_BAD_PARAM。
 */
XfStatus XfMesh_Stats(XfMesh mesh, XfMeshStat* stat);

/**
 * @brief 查询网格包围盒。[STABLE]
 * @param[in]  mesh 网格句柄。
 * @param[out] min  包围盒最小角（可空）。
 * @param[out] max  包围盒最大角（可空）。
 * @return XF_OK；mesh 为 NULL 句柄返回 XF_BAD_PARAM。
 * @note 退化网格（无单元）返回 XF_MESH_DEGENERATE 且**不写**出参。
 */
XfStatus XfMesh_Bounds(XfMesh mesh, double min[3], double max[3]);

/**
 * @brief 为网格建立自由度映射（按分析类型的编号规则）。[STABLE]
 * @param[in]  mesh     网格句柄。
 * @param[in]  fieldSet 场族选择（结构位移/温度/流体压力速度/热流…）。
 * @param[out] dofMap   出参 DOF 映射句柄。
 * @return XF_OK；mesh/dofMap 为 NULL 返回 XF_BAD_PARAM；场族未支持返回
 *         XF_NOT_IMPLEMENTED（**MILD，可换场族重试**）。
 * @note **同一个网格可建立多个 DOF 映射**（结构 3/节点 + 温度 1/节点 两条
 *       独立映射，耦合在 L7 层用 block Jacobian 连接），这正是多物理场的
 *       自由度管理方式——见 `txt/XF/12_耦合与多物理场设计.md §2`。
 */
XfStatus XfMesh_DofMap(XfMesh mesh, int32_t fieldSet, XfDofMap* dofMap);

/**
 * @brief 查询自由度映射的规模。[STABLE]
 * @param[in]  dofMap DOF 映射句柄。
 * @param[out] n      出参自由度总数（约束前）。
 * @return XF_OK；dofMap 为 NULL 句柄或 n 为 NULL 返回 XF_BAD_PARAM。
 */
XfStatus XfDofMap_Count(XfDofMap dofMap, int64_t* n);

/**
 * @brief 销毁网格（引用计数归零时真正释放）。[STABLE]
 * @param[in] mesh 网格句柄；空句柄为无操作。
 * @note 网格拓扑 immutable，销毁前无待决操作；场量随 Analysis 一并释放。
 */
void XfMesh_Destroy(XfMesh mesh);

/**
 * @brief 查询面—单元邻接（CSR 压缩格式的**只读视图**）。[STABLE]
 * @param[in]  mesh       网格句柄。
 * @param[out] rowPtr     出参 CSR 行指针（`faceElemNums + 1` 个元素，升序，
 *                        首项恒为 0；元素为**单元号**）。
 * @param[out] faceElem   出参 CSR 列索引（元素为**面号**）。
 * @param[out] faceElemNums 出参面数（`rowPtr` 长度 = 本值 + 1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note **方向**：本接口是「面 → 该面相邻的单元」，故行索引是**面号**、
 *       列索引是**单元号**。若需要「单元 → 面」方向（面缝合、
 *       边界识别所需），须另立 `XfElemFace` 入口（登记于 `22 篇 §5`）。
 * @note **返回的是内核内部数组的只读视图**，不分配、不拷贝、零成本。
 *       调用方**禁止**改写；视图随网格销毁而失效，须在 XfMesh_Destroy 前用完。
 *       ⚠ 完整的 CSR 需要**两个数组**（行指针 + 列索引）。初版曾只给一个，
 *         那样连有限体积法的面对邻接都无法建立——见 `22 篇 §5` A-108。
 * @warning 暴露内部数组是刻意的取舍：它在"零拷贝"与"封装"之间选了前者。
 *         依据是装配/约束/接触/流场四个热路径每步都要扫全邻接，拷贝会引入
 *         GB 级额外内存与一次无谓遍历。约束由门禁 L015（视图类型只读）
 *         与单测（试图改写即崩）双重看守。
 */
XfStatus XfMesh_AskFaceAdjacency(XfMesh mesh, const int64_t** rowPtr,
                                 const int64_t** faceElem, int64_t* faceElemNums);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；G14 批次 `S2-FAILMATRIX-BATCH` 新建块）
 *
 *   入口                       失败状态码                                                       出参
 *   ------------------------ ----------------------------------------------------------- ---------
 *   XfElem_AskInfo           XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_Create            XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DEGENERATE /    保持原值
 *                            XF_MESH_NON_MANIFOLD / XF_OOM / XF_OVERFLOW
 *   XfMesh_AskGen            XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_Stats             XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_Bounds            XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DEGENERATE      保持原值
 *   XfMesh_DofMap            XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfDofMap_Count           XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_AskFaceAdjacency  XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   ------------------------ ----------------------------------------------------------- ---------
 *
 *  共同纪律（对全表成立）：
 *  · ★ **rev6 起本表列 `XF_OVERFLOW`（仅 `XfMesh_Create` 一行）**：通用通则是
 *    「**除 `XF_OVERFLOW` 外**，一切失败不写出参」（`00 篇 §1.3`）⇒ `XF_OVERFLOW`
 *    是**允许**写出参的例外，**不是**「必须写出参」⇒ 本入口的 `XF_OVERFLOW`
 *    **同样不写出参** ⇒ ⇒ **一切失败保持出参原值**（`XfMesh_Create` 失败时 `*mesh`
 *    保持调用方原值；`XfMesh_Bounds` 失败时包围盒保持原值；`XfMesh_AskGen` 失败时
 *    `*gen` 保持原值）。
 *  · **码列口径** = 各入口 `@return` 散文**明文承诺**的失败码，**并**补 `XF_NOT_IMPLEMENTED`
 *    ⇒ 散文 / 矩阵 / 实现三层一致（逐行对齐口径，同 `Solver/Fatigue.h`）。
 *  · ⚠ **`XF_NOT_IMPLEMENTED` 是本头当前的事实**：本头 9 个入口中**仅
 *    `XfMesh_AskFaceAdjacency` 仍是生成桩**（`src/Mesh/Mesh/Stub.cpp`，恒返该码）；
 *    其余 8 个入口已落地 ⇒ 表中仍列该码是**契约槽位**（**只增不删**：桩换成真实实现
 *    后该码即退场，**不删**——删属改契约）。
 *  · `XF_MESH_DEGENERATE` = 退化单元（零体积/负雅可比）；`XF_MESH_NON_MANIFOLD` =
 *    非流形（边被超过两个单元共享）；`XF_BAD_PARAM` = 参数本身非法（空指针/越界/
 *    非法枚举/长度不符/重合节点）——**重合节点走 `XF_BAD_PARAM`**（本头未承诺
 *    `XF_MESH_DUPLICATE`）。
 *  · `XfMesh_Destroy` 是 **`void` 入口**：**没有失败码**（空句柄/重复销毁 = 无操作）⇒
 *    **不进本表**（`Linalg/Sparse.h` 的 `XfMat_Destroy` 同款处置：void 入口一律不入
 *    失败矩阵）。
 *  · ✅ **rev6 已闭合 `XfMesh_Create` 的两处落差**（此前「散文承诺了但实现从不返回」
 *    与「实现返回了但散文没承诺」各一处）：① `XF_OOM`（Arena 配额不足/槽位耗尽）与
 *    `XF_OVERFLOW`（节点数超 `UINT32_MAX`、坐标含非有限值）**已写入该入口的
 *    `@return`**；② `XF_MESH_DEGENERATE` / `XF_MESH_NON_MANIFOLD` **已由实现兑现**
 *    （连接表长度不符 / 索引越界 / 退化单元三项随族参数与显式长度入签名而落地；
 *    非流形的**可判定范围**见该入口 `@note`「非流形判据的可判定范围」）。
 *  · ⚠ **`XfMesh_Bounds` 的 `XF_MESH_DEGENERATE` 承诺写在 `@note`**（不在 `@return`）
 *    ⇒ 按「**只有 `@return` 散文算承诺**」的机器口径它会被记成 PM002（只告警）⇒
 *    **提请负责人把该承诺移进 `@return`**（本批**不改散文**）；本表**列**它，因为实现
 *    确实会返回它（漏列会让调用方的 `switch` 落进 `default`）。
 *  · 本表**不列** `XF_OK`（失败矩阵只列失败码）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MESH_MESH_H */
