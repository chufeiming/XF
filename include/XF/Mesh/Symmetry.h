/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Symmetry.h
 *  模块:   mesh（L3） / symmetry（对称性探测与全链路校验）
 *  职责:   探测候选对称变换（镜像/旋转/旋转+镜像）、校验五项链路
 *          （载荷/约束/材料/接触/后验）并给出破坏实体清单
 *          （`txt/XF/05_网格与离散化设计.md §10`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **只探测不建议（ADR-05-8）**：自动应用对称性在 90% 的工程模型上是错的
 *      ——真实模型的"近似对称"（倒角、螺栓孔、单侧加强筋）匹配率常落在
 *      0.85–0.98，与阈值 0.98 咬得很近。自动应用会给出一个**看起来合理但
 *      错误**的答案，且这种错误要到看到应力分布才发现。故本层不提供任何
 *      "施加对称边界"的入口：它只给候选与破坏清单，决定权在使用者。
 *
 *      **五项校验的归属必须切开**（§10.3）：载荷（L7）、约束（L7）、接触
 *      （L7）、材料/截面（L6）都属**上层**，L3 引用它们即构成依赖向上，
 *      `depscan` D001 会判红。因此本层承担的是**几何/拓扑侧**的对称性判定
 *      （节点集、单元集、面定向关于变换的镜像关系），四个语义侧的校验由各自
 *      的拥有层经 `XfSymmVtable` 回调完成，第五项（后验）由求解/后处理层在
 *      求解后回填。两层各判自己看得见的那一半，**没有一层能独自宣布对称成立**。
 *
 *      **生效比例如实报告**：对称—反对称模态分解的杠杆只在谱按奇偶分离时
 *      成立——工程结构的对称与反对称模态通常在频率上交错，此时 2× 收益根本
 *      不存在（§10.4）。故本层的 `parityState` **只能**取
 *      `XF_SYMM_PARITY_UNVERIFIED`：奇偶是否分离是求解后的事实，L3 无从知晓，
 *      写一个"预计 2× 加速"就是宣称一个做不到的加速比。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh、core/status、core/entity、math/value
 *  导出:   XfSymmKind、XfSymmCheckItem、XfSymmParity、XfSymmTransform、
 *          XfSymmCand、XfSymmProbeOpts、XfSymmBreak、XfSymmCheckFn、
 *          XfSymmVtable、XfSymmVerifyReport、XfSymm_Defaults、
 *          XfMesh_ProbeSymmetry、XfMesh_VerifySymmetry、XfMesh_AskSymmetryBreaks
 *  不变量: 候选按 (matchRate 降序, kind 升序, order 升序) 定序，无并列歧义；
 *          XfSymmTransform.dir 恒为单位向量；`parityState` 由 L3 产出时恒为
 *          XF_SYMM_PARITY_UNVERIFIED；候选视图按**拓扑世代**有效，跨建模期
 *          操作后须比对 `XfMesh_AskGen`（本层不产生新句柄，但别人的重排会）
 *  线程:   immutable（纯探测与校验，回调由宿主保证并发安全；候选视图只读）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B11：L3 网格加工工具链——对称性）
 *      2026-10-24  rev2  **新建「失败矩阵」块**（`00 篇 §1.3`；G14 批次
 *                        `S2-FAILMATRIX-BATCH`）：4 个入口逐行列码（散文承诺 +
 *                        本层当前恒返的 `XF_NOT_IMPLEMENTED`）⇒ 纯注释 ⇒
 *                        接口/字段/枚举成员/宏均未动 ⇒ ABI 中性
 *============================================================================*/
#ifndef XF_MESH_SYMMETRY_H
#define XF_MESH_SYMMETRY_H

#include "XF/Mesh/Mesh.h"
#include "XF/Core/Status.h"
#include "XF/Core/Entity.h"   // 句柄类型取自 L0 登记，本层不给上层造实体
#include "XF/Math/Value.h"    // XfTolSet：匹配偏差容差 tol.face 的来源

#ifdef __cplusplus
extern "C" {
#endif

/// 对称变换类型（**只探测不施加**，ADR-05-8）[STABLE]
typedef enum XfSymmKind : int {
    XF_SYMM_NONE         = 0,  ///< 无（占位值；不是合法候选）
    XF_SYMM_MIRROR       = 1,  ///< 镜像（平面反射）：群阶 2，保留比例 1/2
    XF_SYMM_ROT          = 2,  ///< 旋转：绕轴转 `2π/order`，群阶 order
    XF_SYMM_ROT_MIRROR   = 3   ///< 旋转+镜像（二面体群 D_order）：群阶 2·order
} XfSymmKind;

/// 全链路校验项（§10.3 的五项，**缺一不可**）[STABLE]
typedef enum XfSymmCheckItem : int {
    XF_SYMCHK_NONE       = 0, ///< 无（占位值）
    XF_SYMCHK_LOAD       = 1, ///< ①载荷对称性（镜像载荷 = 法向反号、切向不变）
    XF_SYMCHK_CONSTRAINT = 2, ///< ②约束对称性（SPC 须成对镜像）
    XF_SYMCHK_MATERIAL   = 3, ///< ③材料/截面对称性（各向异性取向、层合板铺层）
    XF_SYMCHK_CONTACT    = 4, ///< ④接触对称性（螺接/过盈装配几乎总不对称）
    XF_SYMCHK_POST       = 5, ///< ⑤求解后验证（把 1/2 解镜像回全模型比对残差）
    XF_SYMCHK_COUNT      = 6 ///< 校验项总数（数组尺寸上限，不是合法项）
} XfSymmCheckItem;

/// 谱奇偶分离状态（**只有 L8/L9 能在求解后回填**，§10.4）[STABLE]
typedef enum XfSymmParity : int {
    XF_SYMM_PARITY_UNVERIFIED = 0, ///< 未验证（L3 唯一可给出的值）
    XF_SYMM_PARITY_EVEN        = 1, ///< 谱按奇偶分离 → 对称性杠杆成立
    XF_SYMM_PARITY_ODD         = 2, ///< 谱按奇偶分离（反对称侧主导）
    XF_SYMM_PARITY_MIXED       = 3  ///< 交错 → **杠杆不成立**，不得宣称加速比
} XfSymmParity;

/// 候选对称变换（**给足参数即可自行复算**，便于调用方复核）[STABLE]
typedef struct XfSymmTransform {
    int32_t kind;      ///< XfSymmKind 取值
    int32_t order;     ///< 群阶（镜像恒为 2；旋转为 n；旋转+镜像为 2n）
    double  point[3];  ///< 不变点：镜像面上一点 / 旋转轴上一点（SI 米）
    double  dir[3];    ///< 镜像面法向 / 旋转轴方向（**恒为单位向量**）
    double  planeD;    ///< 镜像面方程 `dir·x = planeD`（SI 米；旋转时为 0）
    int32_t _pad0;     ///< 显式填充至 8 字节对齐
} XfSymmTransform;

/// 一个候选及其对称度（**分数是证据，不是判决**，§10.2）[STABLE]
typedef struct XfSymmCand {
    XfSymmTransform xf;    ///< 候选变换
    double  matchRate;     ///< 匹配率 = 匹配点对数 / 总节点数（候选阈默认 0.98）
    double  maxDev;        ///< 匹配点对中的最大偏差 [m]
    int64_t matchedPairs;  ///< 匹配成功的点对数
    int64_t totalNodes;    ///< 参与统计的节点总数
    int64_t brokenNodes;   ///< 破坏对称的节点数（0 才是完美对称）
    int32_t _pad0;         ///< 显式填充至 8 字节对齐
} XfSymmCand;

/// 探测选项（**structSize 门**；默认值见 `XfSymm_Defaults`，§10.2）[STABLE]
typedef struct XfSymmProbeOpts {
    int32_t structSize;      ///< **首字段，必须 == sizeof(XfSymmProbeOpts)**
    double  matchRateMin;    ///< 候选匹配率下限（默认 0.98；假阳性常落在 0.85–0.98）
    double  maxDevTol;       ///< 匹配点对最大容许偏差 [m]；**只能取自 tol.face**
    int32_t maxCandidateNums;///< 最多返回的候选数（0 = 内核默认 16；<0 非法）
    int32_t includeRot;      ///< 1 = 枚举旋转轴候选（2/3/4/6 阶）；0 = 只探测镜像
    int32_t includeComp;     ///< 1 = 枚举旋转+镜像复合（二面体群）；0 = 不枚举
    int32_t _pad0;           ///< 显式填充至 8 字节对齐
} XfSymmProbeOpts;

/// 破坏对称的实体（**给实体号与偏差量，让用户知道改哪一个**，§10.3）[STABLE]
typedef struct XfSymmBreak {
    int64_t entityId;   ///< 实体号（节点/单元号；上层实体的句柄槽号亦填此处）
    int32_t item;       ///< XfSymmCheckItem：是哪一项校验发现的
    int32_t kind;       ///< 实体类别：0=节点 1=单元 2=面 3=上层实体（由回调填）
    int32_t _pad0;      ///< 显式填充至 8 字节对齐
    double  deviation;  ///< 偏差量：长度类 [m]、角度类 [rad]、比值类无量纲
} XfSymmBreak;

/// 单项对称性校验回调（**由拥有该语义的层实现**：L7 载荷/约束/接触、L6 材料）[STABLE]
/// @param[in]  ctx    回调上下文（`XfSymmVtable.ctx`）。
/// @param[in]  xf     待校验的对称变换。
/// @param[in]  item   XfSymmCheckItem 取值（本回调只处理该语义）。
/// @param[out] breaks 破面清单缓冲（长度 = cap，升序，无并列）。
/// @param[in]  cap    缓冲容量（元素个数）。
/// @param[out] got    出参实际写入条数；容量不足时**必须**写入所需条数。
/// @param[out] status 出参状态码（恒写）：XF_OK = 该项校验已完成（通过与否看
///                     `*got` 是否为 0）；XF_OVERFLOW = 条目数超容量（此时
///                     `got` 已写所需条数，`00 篇 §1.3` 的唯一豁免）。
/// @note 该回调**由宿主在同线程同步调用**，实现不得抛出、不得长期持有
///       `breaks` 指针（XF 禁异常、禁裸分配）。
///
/// ⚠ **状态走出参而不是返回值**，两条理由：
///   ① XF 的失败契约要求状态与数据分离——`status` 恒写，而 `breaks` 只在
///      成功或 XF_OVERFLOW 时写，实现无从"顺手写半个缓冲"；
///   ② 返回类型为 `XfStatus` 的函数指针 typedef 会被门禁的函数识别正则
///      取成"紧邻 `(` 之前的最后一个 `Xf*` 记号"，从而把 `XfStatus` 判成
///      本头声明的符号，`plancheck` P006 遂要求把外来类型写进「导出」清单
///      （本仓库既有回调 `Domain.h` 的 `XfCommPostFn` 返回 `int32_t`，同一
///      原因）。这里选"出参"而非 `int32_t`，是为了不牺牲状态码的类型安全。
typedef void (*XfSymmCheckFn)(void* ctx, const XfSymmTransform* xf, int32_t item,
                              XfSymmBreak* breaks, int64_t cap, int64_t* got,
                              XfStatus* status);

/// 五项校验的能力表（**ABI：只在末尾追加**；宿主按项注册，未注册项记 -1）[STABLE]
typedef struct XfSymmVtable {
    int32_t        structSize;      ///< **首字段，必须 == sizeof(XfSymmVtable)**
    void*          ctx;             ///< 回调上下文（宿主私有，回调期有效）
    XfSymmCheckFn  checkLoad;       ///< ①载荷（L7 实现；NULL = 未注册）
    XfSymmCheckFn  checkConstraint; ///< ②约束（L7 实现；NULL = 未注册）
    XfSymmCheckFn  checkMaterial;   ///< ③材料/截面（L6 实现；NULL = 未注册）
    XfSymmCheckFn  checkContact;    ///< ④接触（L7 实现；NULL = 未注册）
    XfSymmCheckFn  checkPost;       ///< ⑤求解后验证（L8/L9 实现；NULL = 未注册）
} XfSymmVtable;

/// 对称性校验报告（**逐项结果 + 生效比例**，§10.3/§10.4）[STABLE]
typedef struct XfSymmVerifyReport {
    int32_t structSize;       ///< **首字段，必须 == sizeof(XfSymmVerifyReport)**
    int32_t geometryPass;     ///< 1 = 几何/拓扑侧对称（L3 自查）；0 = 网格本身不对称
    int32_t itemPass[XF_SYMCHK_COUNT];  ///< 逐项结果：1=通过 0=不过 −1=未注册
    int32_t keepPermille;     ///< 保留比例（千分数）：500=1/2、250=1/4、125=1/8
    int32_t parityState;      ///< XfSymmParity；**L3 产出时恒为 UNVERIFIED**
    int64_t itemBreakNums[XF_SYMCHK_COUNT]; ///< 各项破坏实体数
    int64_t totalBreakNums;   ///< 破坏实体总数
    int64_t writtenBreakNums; ///< 本次实际写入调用方缓冲的条目数（受 cap 限制）
} XfSymmVerifyReport;

/**
 * @brief 填充对称性探测选项默认值（匹配率 0.98、偏差容差取自 `tol.face`）。[STABLE]
 * @param[out] opts 出参选项。
 * @return XF_OK；opts 为 NULL 返回 XF_BAD_PARAM 且**不写**出参。
 * @note 0.98 这个阈值不是拍脑袋：真实工程模型的近似对称（倒角、螺孔）匹配率
 *       常在 0.85–0.98 区间贴着阈值走，所以本层**必须同时报告匹配率与最大
 *       偏差**，只报一个分数等于让用户去猜。
 * @warning `maxDevTol` 的量纲是 **m**，只能取自 `XfTolSet.face`；误取无量纲的
 *          `tol.jacobian` 会使候选数爆炸（每个点都"匹配"）。
 * @see XfMesh_ProbeSymmetry()
 */
XfStatus XfSymm_Defaults(XfSymmProbeOpts* opts);

/**
 * @brief 探测候选对称变换（**只探测，绝不施加**）。[STABLE]
 * @param[in]  mesh    网格句柄。
 * @param[in]  opts    探测选项（NULL = 取 `XfSymm_Defaults`）。
 * @param[out] cands   出参候选视图（**按 matchRate 降序**，并列按 (kind, order) 升序）。
 * @param[out] candNums 出参候选数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；网格无节点返回 XF_MESH_DEGENERATE
 *         且**不写**出参。
 * @note 假阳性是**常态而非例外**（§10.2）：0 个候选同样是有价值的信息
 *       （模型确实不对称），因此"探测不到"**不是**错误。
 * @note 确定性：候选平面取自包围盒面与主平面（由坐标 min/max 与候选集决定，
 *       纯函数、不含随机），匹配按节点号升序统计 ⇒ 同一网格多次探测给出
 *       逐位相同的候选表。
 * @warning 视图只读、随网格销毁失效（**跨建模期操作后同样失效**，用
 *          `XfMesh_AskGen` 判定）；候选数受 `opts->maxCandidateNums` 限制，
 *          被限流时以匹配率降序保留靠前者——**截断的是最不像的那几个**。
 * @see XfSymmCand, XfMesh_VerifySymmetry()
 */
XfStatus XfMesh_ProbeSymmetry(XfMesh mesh, const XfSymmProbeOpts* opts,
                              const XfSymmCand** cands, int64_t* candNums);

/**
 * @brief 全链路校验一个候选对称变换（五项：载荷/约束/材料/接触/后验）。[STABLE]
 * @param[in]  mesh    网格句柄。
 * @param[in]  cand    待校验候选（须来自 `XfMesh_ProbeSymmetry`，不得自造）。
 * @param[in]  vt      四项语义校验的能力表（可空 = 全部记 −1 未注册）。
 * @param[out] breaks  破坏实体清单缓冲（长度 = cap；调用方持有，函数不分配）。
 * @param[in]  cap     清单缓冲容量（元素个数）。
 * @param[out] report  出参报告（可空）。
 * @return XF_OK；参数非法（cand 为 NULL 或 report/breaks 组合无法给出结论）
 *         返回 XF_BAD_PARAM；破坏条目超容量返回 XF_OVERFLOW 且**仍写出参**。
 * @note **五项校验的结论是"结果"不是"失败"**：某一项不过时本入口仍返回
 *       XF_OK，结论在 `report->itemPass[]` 与破坏清单里。理由很实际——
 *       按 `00 篇 §1.3`，失败不写出参，而校验不过时用户唯一需要的就是那份
 *       清单。XF_OVERFLOW 是唯一允许"失败仍写出参"的码（容量不足属调用方
 *       可自行处置的情形）。
 * @note **几何侧由本层自查**：节点集、单元集与面定向是否关于该变换成镜像，
 *       结果在 `report->geometryPass`；语义侧（载荷/约束/材料/接触/后验）由
 *       `vt` 中相应回调给出。`geometryPass == 0` 时后续四项无意义——网格本身
 *       不对称，加多少校验都不会让它对称。
 * @note **生效比例如实给**：`keepPermille` 是自由度与装配时间的**精确**比例
 *       （线性，§10.5）；直解因子的削减是 `n^{4/3}` 下的**估算**，且若切分把
 *       网格切成细长条，实际削减会低于该估算，故本头不提供因子预测字段。
 * @warning `vt` 中未注册的项记 −1（未注册）而非 1（通过）——把"没人检查"
 *       报成"检查通过"是本类接口最危险的失真。
 * @see XfMesh_ProbeSymmetry(), XfSymmVtable
 */
XfStatus XfMesh_VerifySymmetry(XfMesh mesh, const XfSymmCand* cand,
                               const XfSymmVtable* vt, XfSymmBreak* breaks,
                               int64_t cap, XfSymmVerifyReport* report);

/**
 * @brief 查询最近一次校验中某一项的破坏实体清单（**只读视图**）。[STABLE]
 * @param[in]  mesh   网格句柄。
 * @param[in]  item   XfSymmCheckItem：取哪一项（几何侧固定传 XF_SYMCHK_NONE）。
 * @param[out] breaks 出参视图（按 entityId 升序）。
 * @param[out] nums   出参条数（可空）。
 * @return XF_OK；参数非法（item 越界）返回 XF_BAD_PARAM；**尚未校验**返回
 *         XF_MESH_NOT_FOUND 且**不写**出参（此时无任何清单可给）。
 * @note 视图保存的是**最近一次** `XfMesh_VerifySymmetry` 的结果；下一次校验
 *       会覆盖它。要长期留存请在调用方缓冲中拷走（校验入口的缓冲归调用方）。
 * @warning 只读且随网格销毁失效（**跨建模期操作后同样失效**）；清单条数以
 *          report 为准，本视图可能因
 *          校验时的 cap 限制而不完整。
 * @see XfMesh_VerifySymmetry()
 */
XfStatus XfMesh_AskSymmetryBreaks(XfMesh mesh, int32_t item,
                                  const XfSymmBreak** breaks, int64_t* nums);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；G14 批次 `S2-FAILMATRIX-BATCH` 新建块）
 *
 *   入口                        失败状态码                                                       出参
 *   ------------------------- ----------------------------------------------------------- ---------
 *   XfSymm_Defaults           XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_ProbeSymmetry      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DEGENERATE      保持原值
 *   XfMesh_VerifySymmetry     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW             保持原值（`XF_OVERFLOW` 除外）
 *   XfMesh_AskSymmetryBreaks  XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_FOUND       保持原值
 *   ------------------------- ----------------------------------------------------------- ---------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**含 `XF_OVERFLOW`** ⇒ 它是 `00 篇 §1.3` 的**唯一豁免**（破坏条目超容量属
 *    调用方**可自行处置**的情形）⇒ **除 `XF_OVERFLOW` 外**，一切失败**保持出参原值**
 *    （`XfMesh_VerifySymmetry` 返 `XF_OVERFLOW` 时**仍写出参**：`got` 给所需条数）。
 *  · **码列口径** = 各入口 `@return` 散文**明文承诺**的失败码，**并**补 `XF_NOT_IMPLEMENTED`
 *    ⇒ 散文 / 矩阵 / 实现三层一致（逐行对齐口径，同 `Solver/Fatigue.h`）。
 *  · ⚠ **`XF_NOT_IMPLEMENTED` 在本头是**契约槽位**而非当前事实**：本头 4 个入口**全部
 *    是真实实现**（`src/Mesh/Symmetry/SymmetryApi.cpp`，**无生成桩**）⇒ 当前**没有任何
 *    入口恒返**它；按裁定 156 ⑥「矩阵块每行前瞻性列该码」本表**每行仍列** ⇒ 契约槽位
 *    **只增不删**（桩换成真实实现后该码退场，**不删**）。
 *  · `XF_MESH_DEGENERATE` = 网格无节点（探测不到任何候选）；`XF_MESH_NOT_FOUND` =
 *    **尚未校验**即查询破坏清单（实体在、清单未建）；`XF_BAD_PARAM` = 参数本身非法
 *    （`cand` 为 NULL、`item` 越界、`report`/`breaks` 组合无法给出结论）。
 *  · ⚠ **实现与散文的一处已知落差**（本表**列**该码 ⇒ `switch` 不会落进 `default`，
 *    但实现当前**从不返回**它 ⇒ **提请负责人对齐实现**；本批**不改散文**）：
 *    `XfMesh_ProbeSymmetry` 的 `@return` 承诺「网格无节点返回 `XF_MESH_DEGENERATE`」，
 *    而**当前实现只返 `XF_BAD_PARAM`**（无节点时的退化判定尚未落地）。
 *  · ⚠ **`XF_MESH_SYMMETRY_BROKEN`（MESH 段序号 10）本表不列**：五项校验的结论是
 *    **「结果」不是「失败」**——某一项不过时本入口仍返 `XF_OK`，结论在
 *    `report->itemPass[]` 与破坏清单里（见 `XfMesh_VerifySymmetry` 的 `@note`）⇒
 *    **提请负责人裁定该码的归属**（当前**无入口返回它**）。
 *  · 本表**不列** `XF_OK`（失败矩阵只列失败码）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MESH_SYMMETRY_H */