/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Quality.h
 *  模块:   mesh（L3） / quality（网格质量度量）
 *  职责:   六类质量度量、分级判定、分布直方图、不合格单元掩码与
 *          负雅可比单元定位（`txt/XF/05_网格与离散化设计.md §8`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **度量一律用"量纲归一的比值"而非绝对量**，因为绝对量随模型的单位
 *      与缩放改变：mm 建模的 HEX8 与 m 建模的同一网格，若用边长判长宽比，
 *      两者会得到不同结论。skew 归一到 [0,1]、J_ratio 归一到 (0,1] 后**跨族
 *      可比**，这正是通用定义优于各族解析式的唯一理由（代价是每单元一次
 *      小规模最小二乘拟合，约 500 flop）。
 *
 *      **唯一例外是 SLIVER 单元，只能用 |det J| 的绝对量级检出**（§8.1⑤）：
 *      薄片四面体的长宽比正常、扭曲度正常、J_ratio 为正——比值类判据对它
 *      全部无感。故本头在逐单元结果里同时给出 `minDetAbs` 与 `maxDetAbs`，
 *      并把它单列为 SLIVER 判据。任何"用比值兜住一切"的实现都会漏掉最难的
 *      一类坏单元。
 *
 *      **阈值是可调参数而不是硬编码常量**：阈值定得过严会拒绝大量工业可
 *      接受的网格（倒角过渡区的六面体本来就 skew 偏高），用户转而关闭检查，
 *      检查即失去意义（§8.2）。故阈值集中在一个带 structSize 的结构里，
 *      默认值由 `XfQuality_Defaults` 给出，用户可在合理范围内放宽。
 *
 *      **查询永不因个别坏单元而失败**：分级是**数据**不是错误——一批单元里
 *      有一个 Q4，若整体返回错误码，按"失败不写出参"的契约，调用方连其余
 *      单元的质量值都拿不到。拒绝发生在真正建网格与求解的入口（那里才有
 *      "这个模型能不能算"的完整上下文），本层只如实报告。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh、core/status、core/entity、math/value
 *  导出:   XF_QUALITY_HIST_BINS、XfQualityMetric、XfQualityGrade、
 *          XfQualityThresholds、XfElemQuality、XfQualityStat、XfQualityHist、
 *          XfQualityMask、XfBadJacobian、XfQuality_Defaults、XfMesh_ElemQuality、
 *          XfMesh_QualityStats、XfMesh_QualityHistogram、XfMesh_QualityMask、
 *          XfMesh_AskNegativeJacobian
 *  不变量: skew ∈ [0,1]（1 ⟺ 退化）；J_ratio ∈ (0,1]（1 ⟺ 等容映射）；
 *          grade 单调随质量下降（Q0 最好、Q4 最差）；分页结果按 elemId 升序；
 *          掩码视图按**拓扑世代**有效，跨建模期操作后须比对 `XfMesh_AskGen`
 *  线程:   immutable（纯查询，可被多线程并发读；直方图为定长故无需归约）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B11：L3 网格加工工具链——质量）
 *      2026-10-24  rev2  **新建「失败矩阵」块**（`00 篇 §1.3`；G14 批次
 *                        `S2-FAILMATRIX-BATCH`）：6 个入口逐行列码（散文承诺 +
 *                        本层当前恒返的 `XF_NOT_IMPLEMENTED`）⇒ 纯注释 ⇒
 *                        接口/字段/枚举成员/宏均未动 ⇒ ABI 中性
 *============================================================================*/
#ifndef XF_MESH_QUALITY_H
#define XF_MESH_QUALITY_H

#include "XF/Mesh/Mesh.h"
#include "XF/Core/Status.h"
#include "XF/Core/Entity.h"
#include "XF/Math/Value.h"    // XfTolSet：雅可比容差口径的来源

#ifdef __cplusplus
extern "C" {
#endif

/// 直方图桶数（**属 ABI**：`XfQualityHist.counts` 的定长数组维度绑定到它）
/// ⚠ 定长而非变长：直方图在自适应与报告路径上被高频构造，变长会让内存
///   画像随输入变化，也会让"两次直方图可否直接比较"变成实现细节。
#define XF_QUALITY_HIST_BINS 32

/// 质量指标族（**六个度量互不可替代**，§8.1）[STABLE]
typedef enum XfQualityMetric : int {
    XF_METRIC_ASPECT      = 0,  ///< ①长宽比：理想 1.0，越大越差（族相关定义，见 §8.1①）
    XF_METRIC_SKEW        = 1,  ///< ②扭曲度 [0,1]：0 = 理想形状，1 = 退化
    XF_METRIC_WARP        = 2,  ///< ③翘曲度（四点不共面度；QUAD4 对它极敏感）
    XF_METRIC_JACOBIAN_RATIO = 3,///< ④雅可比比：1 = 等容映射，越小越接近退化
    XF_METRIC_RADIUS_RATIO   = 4,///< ⑤半径比 r_in/r_circ：1 = 球，越小越差（SLIVER 敏感）
    XF_METRIC_THICKNESS      = 5,///< ⑥厚度/最短边（壳膜）或长径比（梁）
    XF_METRIC_COUNT          = 6 ///< 指标总数（数组尺寸上限，不是合法指标值）
} XfQualityMetric;

/// 质量分级（**Q3 拒绝求解、Q4 连建网格都不允许**，§8.2）[STABLE]
typedef enum XfQualityGrade : int {
    XF_QG_Q0     = 0,  ///< 好：正常求解
    XF_QG_Q1     = 1,  ///< 可接受：正常求解 + XF_DIAG_NOTE
    XF_QG_Q2     = 2,  ///< 差：XF_DIAG_WARNING（结果可信但精度存疑）
    XF_QG_Q3     = 3,  ///< 危险：XF_DIAG_ERROR，**拒绝求解**，须先修复
    XF_QG_Q4     = 4,  ///< 退化：零体积/负雅可比/节点重合，建网格期即被拒
    XF_QG_COUNT  = 5   ///< 分级总数（数组尺寸上限，不是合法等级）
} XfQualityGrade;

/// 质量阈值（**structSize 门**；默认值见 `XfQuality_Defaults`，逐项对应 §8.2 表）[STABLE]
typedef struct XfQualityThresholds {
    int32_t structSize;      ///< **首字段，必须 == sizeof(XfQualityThresholds)**
    double  skewGood;        ///< Q0 上限：skew ≤ 此值为 Q0（默认 0.5）
    double  skewAccept;      ///< Q1 上限：skew ≤ 此值为 Q1（默认 0.85）
    double  skewPoor;        ///< Q2 上限：skew > 此值落入 Q3（默认 0.95）
    double  jacGood;         ///< Q0 下限：J_ratio ≥ 此值为 Q0（默认 0.5）
    double  jacAccept;       ///< Q1 下限：J_ratio ≥ 此值为 Q1（默认 0.2）
    double  jacPoor;         ///< Q2 下限：J_ratio ≥ 此值为 Q2（默认 0.02）
    double  warpLimit;       ///< 翘曲度上限（默认 0.1；超过即 Q2 及以上）
    double  aspectGood;      ///< 长宽比上限（默认 3.0；超过即 Q2 及以上）
    double  aspectAbort;     ///< 长宽比拒绝阈（默认 100；超过即 Q3）
    double  detAbsFloor;     ///< |det J| 绝对量级下限 [–]（SLIVER 判据，默认 1e-12）
    double  radiusRatioMin;  ///< 半径比下限（默认 0.05；低于此值提示 SLIVER）
} XfQualityThresholds;

/// 单单元质量结果（**六个度量一次算全**，避免多次遍历连接表）[STABLE]
typedef struct XfElemQuality {
    double  aspect;          ///< 长宽比（理想 1.0）
    double  skew;            ///< 扭曲度 [0,1]
    double  warp;            ///< 翘曲度（无量纲；无定义的族给 0）
    double  jacobianRatio;   ///< 雅可比比 = min|det J| / max|det J|
    double  minDetAbs;       ///< 各积分点 |det J| 的最小值（**SLIVER 判据**）
    double  maxDetAbs;       ///< 各积分点 |det J| 的最大值
    double  radiusRatio;     ///< 半径比 r_in/r_circ（无内切球的族给 1）
    double  x[3];            ///< 单元重心（SI 米，便于报告定位）
    int32_t grade;           ///< XfQualityGrade 取值
    int32_t _pad0;           ///< 显式填充至 8 字节对齐
} XfElemQuality;

/// 全网格质量统计（**归约按 elemId 升序**，保证逐位可复现）[STABLE]
typedef struct XfQualityStat {
    int64_t elemNums;                  ///< 参与统计的单元数
    int64_t gradeNums[XF_QG_COUNT];    ///< 各分级单元数（下标 = XfQualityGrade）
    int64_t negativeJacNums;           ///< 存在 det J ≤ 0 积分点的单元数
    int64_t sliverNums;                ///< 被 |det J| 绝对量级判出的 SLIVER 单元数
    double  meanSkew;                  ///< skew 的单元均值（按单元号升序折叠）
    double  maxAspect;                 ///< 最大长宽比
} XfQualityStat;

/// 单指标分布直方图（**定长桶**，区间为 [lo, hi] 的等宽划分）[STABLE]
typedef struct XfQualityHist {
    int32_t metric;                    ///< XfQualityMetric：本直方图对应的指标
    int32_t binNums;                   ///< 实际使用的桶数（≤ XF_QUALITY_HIST_BINS）
    int32_t belowLoNums;               ///< 落在 [lo, hi) 之外的**低端**单元数
    int32_t aboveHiNums;               ///< 落在 [lo, hi) 之外的**高端**单元数
    double  lo;                        ///< 桶下界（含）
    double  hi;                        ///< 桶上界（不含；落在 hi 的计入 aboveHi）
    double  mean;                      ///< 该指标均值
    double  minVal;                    ///< 该指标最小值（空网格给 0）
    double  maxVal;                    ///< 该指标最大值
    int64_t counts[XF_QUALITY_HIST_BINS]; ///< 各桶计数（下标 0 为 [lo, lo+w)）
} XfQualityHist;

/// 不合格单元掩码（**供写入布尔场**：位图由本层算好，写入由 L4 完成）[STABLE]
typedef struct XfQualityMask {
    int32_t       structSize;  ///< **首字段，必须 == sizeof(XfQualityMask)**
    int32_t       metric;      ///< XfQualityMetric：按哪个指标判不合格
    int32_t       grade;       ///< XfQualityGrade：低于该等级即置位（Q3 = 标出 Q3+Q4）
    int32_t       _pad0;       ///< 显式填充
    int64_t       elemNums;    ///< 掩码覆盖的单元数（位总数）
    int64_t       setNums;     ///< 置位（不合格）的单元数
    const uint8_t* bits;       ///< 位图只读视图：第 i 位 = 单元 i 是否不合格
} XfQualityMask;

/// 负雅可比单元定位（**给位置而非只给编号**，§8.1④）[STABLE]
typedef struct XfBadJacobian {
    int64_t elemId;    ///< 单元号
    int32_t _pad0;     ///< 显式填充至 8 字节对齐
    double  xi[3];     ///< 出现 det J ≤ 0 的自然坐标位置（SI 无量纲）
    double  detAbs;    ///< 该点的 |det J|（0 表示精确退化）
} XfBadJacobian;

/**
 * @brief 填充质量阈值默认值（逐项对应 `05 篇 §8.2` 的 Q0–Q3 判据表）。[STABLE]
 * @param[out] th 出参阈值。
 * @return XF_OK；th 为 NULL 返回 XF_BAD_PARAM 且**不写**出参。
 * @note 默认值取自 §8.2 的分级表：Q0 `skew ≤ 0.5 / J_ratio ≥ 0.5 / warp ≤ 0.1
 *       / aspect ≤ 3`；Q3 为 `skew > 0.95 或 J_ratio < 0.02 或 aspect > 100`。
 * @warning 阈值**可以放宽，不建议收紧**：过严会拒绝大量工业可接受网格，
 *          用户随后关闭检查，检查即失去意义（§8.2 的明文告诫）。
 * @see XfMesh_ElemQuality()
 */
XfStatus XfQuality_Defaults(XfQualityThresholds* th);

/**
 * @brief 计算一批单元的质量度量（**分批取用**，域内私写、完美并行）。[STABLE]
 * @param[in]  mesh      网格句柄。
 * @param[in]  th        阈值（NULL = 取 `XfQuality_Defaults`）。
 * @param[in]  firstElem 起始单元号（升序游标；0 从头开始）。
 * @param[in]  cap       本批最多计算单元数（>0）。
 * @param[out] out       出参缓冲（长度 = cap）。
 * @param[out] got       出参实际写入条数。
 * @return XF_OK；参数非法（out/got 为 NULL 或 cap ≤ 0）返回 XF_BAD_PARAM。
 * @note 分批而非一次算完：单单元度量 O(n_e²)，全网格 O(Σ n_e²) 且**每单元
 *       独立**，故在并行域内天然私写、无归约（§8.3）。分批接口让调用方
 *       按域分发，同时保持零共享状态。
 * @note 单元族无定义的指标给 0（翘曲度对 TRI3 无意义），并在
 *       `XfElemQuality` 中保持 0 而不是 NaN——NaN 会污染统计归约。
 * @note **本入口不因 Q4 单元返回错误码**：分级是数据，坏单元经 `grade`
 *       与 `XfQualityStat` 暴露；按"失败不写出参"，因个别坏单元让整批失败
 *       会使调用方连好单元的数据也拿不到。
 * @see XfMesh_QualityStats(), XfMesh_AskNegativeJacobian()
 */
XfStatus XfMesh_ElemQuality(XfMesh mesh, const XfQualityThresholds* th,
                            int64_t firstElem, int64_t cap, XfElemQuality* out,
                            int64_t* got);

/**
 * @brief 统计全网格的分级分布与极值（**归约按单元号升序**，逐位可复现）。[STABLE]
 * @param[in]  mesh 网格句柄。
 * @param[in]  th   阈值（NULL = 取默认值）。
 * @param[out] stat 出参统计。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；空网格返回 XF_MESH_DEGENERATE
 *         且**不写**出参（无单元可分级）。
 * @note 归约**禁用并行归约树**：并行折叠顺序随调度变化 ⇒ 均值逐位不同
 *       （§8.3 的定序纪律，与 `XfField_Norm` 同款）。
 * @note Q3/Q4 单元的存在**不由本入口报错**：它只如实计数。拒绝求解是上层的
 *       决定，因为只有上层知道该单元是否被约束/被刚性体吸收（被吸收的坏单元
 *       不该拒整个模型）。
 * @see XfMesh_ElemQuality()
 */
XfStatus XfMesh_QualityStats(XfMesh mesh, const XfQualityThresholds* th,
                             XfQualityStat* stat);

/**
 * @brief 计算单指标的分布直方图（供自适应与报告）。[STABLE]
 * @param[in]  mesh   网格句柄。
 * @param[in]  metric XfQualityMetric 取值。
 * @param[in]  th     阈值（NULL = 取默认值；用于定 lo/hi 的物理区间）。
 * @param[out] hist   出参直方图。
 * @return XF_OK；参数非法（metric 越界或 hist 为 NULL）返回 XF_BAD_PARAM；
 *         空网格返回 XF_MESH_DEGENERATE 且**不写**出参。
 * @note 桶区间取该指标的**理论区间**（skew 与 J_ratio 用 [0,1]、长宽比用
 *       [1, th->aspectAbort]），而非实测 min/max——后者会让两张不同网格的
 *       直方图**不可比**，而可比正是直方图存在的理由。
 * @note 越界单元不丢弃：`belowLoNums`/`aboveHiNums` 分别计数，
 *       保证 `Σ counts + belowLoNums + aboveHiNums == elemNums`。
 * @see XfMesh_QualityStats()
 */
XfStatus XfMesh_QualityHistogram(XfMesh mesh, int32_t metric,
                                 const XfQualityThresholds* th,
                                 XfQualityHist* hist);

/**
 * @brief 生成不合格单元的布尔掩码（**批量标记**）。[STABLE]
 * @param[in]  mesh   网格句柄。
 * @param[in]  metric XfQualityMetric：按哪个指标判。
 * @param[in]  grade  XfQualityGrade：低于该等级即置位（传 XF_QG_Q3 ⇒ 标出 Q3 与 Q4）。
 * @param[in]  th     阈值（NULL = 取默认值）。
 * @param[out] mask   出参掩码（`bits` 为只读视图）。
 * @return XF_OK；参数非法（metric 越界）返回 XF_BAD_PARAM；空网格返回
 *         XF_MESH_DEGENERATE 且**不写**出参。
 * @note **本层只交付位图，不代写场**：把掩码写进布尔场（`XF_VALUE_BOOL`）
 *       需要 L4 的场访问器，而 L3 不能向上依赖（L3 → L4 会被 D001 判红）。
 *       两层各做一半是这里的正确边界：L3 判定"哪些单元不合格"，L4 负责存储。
 * @warning `mask->bits` 指向网格内部存储，禁止改写，随 `XfMesh_Destroy` 失效；
 *          **跨建模期操作后同样失效**（用 `XfMesh_AskGen` 判定）；
 *          需要跨网格生命周期保存时调用方须自行拷贝。
 * @see XfMesh_ElemQuality()
 */
XfStatus XfMesh_QualityMask(XfMesh mesh, int32_t metric, int32_t grade,
                            const XfQualityThresholds* th, XfQualityMask* mask);

/**
 * @brief 分页定位负雅可比单元（**给单元号与自然坐标位置**）。[STABLE]
 * @param[in]  mesh      网格句柄。
 * @param[in]  firstElem 起始单元号（升序游标；0 从头开始）。
 * @param[in]  cap       本页最多取回条数（>0）。
 * @param[out] out       出参缓冲（长度 = cap）。
 * @param[out] got       出参实际取回条数。
 * @return XF_OK；参数非法（out/got 为 NULL 或 cap ≤ 0）返回 XF_BAD_PARAM。
 * @note 判据是 `det J ≤ 0`（**硬错误**，§8.1④ 的双向判据）：`min|det J|`
 *       为正但比值极小属"接近退化"，走分级与阈值，不进本清单。
 * @note `05 篇 §8.4` 把该情形记为 `XF_ELEM_JACOBIAN`（**L5 段**状态码）。
 *       本层**刻意不引用它**：L3 引用 L5 的宏即构成依赖向上（D001），故以
 *       `grade == XF_QG_Q4` + 本清单表达，判定码由拥有单元有效性判据的 L5 给出。
 * @warning 定位到位置才有意义：同一单元可能有多个 det J ≤ 0 的积分点，
 *          本入口只返回**自然坐标最小的那一个**（逐位确定的取法），要枚举
 *          全部请分族用 `XfElemPoint` 自行扫描。
 * @see XfMesh_ElemQuality()
 */
XfStatus XfMesh_AskNegativeJacobian(XfMesh mesh, int64_t firstElem, int64_t cap,
                                    XfBadJacobian* out, int64_t* got);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；G14 批次 `S2-FAILMATRIX-BATCH` 新建块）
 *
 *   入口                          失败状态码                                                       出参
 *   --------------------------- ----------------------------------------------------------- ---------
 *   XfQuality_Defaults          XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_ElemQuality          XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   XfMesh_QualityStats         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DEGENERATE      保持原值
 *   XfMesh_QualityHistogram     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DEGENERATE      保持原值
 *   XfMesh_QualityMask          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DEGENERATE      保持原值
 *   XfMesh_AskNegativeJacobian  XF_BAD_PARAM / XF_NOT_IMPLEMENTED                           保持原值
 *   --------------------------- ----------------------------------------------------------- ---------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）：
 *    本头各入口的失败路径**一律不写出参**（`XfMesh_ElemQuality` 失败时 `out`/
 *    `got` 保持调用方原值；`XfMesh_QualityStats` 失败时 `stat` 保持原值）。
 *  · **码列口径** = 各入口 `@return` 散文**明文承诺**的失败码，**并**补 `XF_NOT_IMPLEMENTED`
 *    ⇒ 散文 / 矩阵 / 实现三层一致（逐行对齐口径，同 `Solver/Fatigue.h`）。
 *  · ⚠ **`XF_NOT_IMPLEMENTED` 是本头当前的事实**：本头 6 个入口中**仅
 *    `XfQuality_Defaults` 已有真实实现**（`src/Mesh/Quality/QualityDefaults.cpp`），
 *    其余 5 个仍是生成桩（`src/Mesh/Quality/Stub.cpp`，恒返该码）⇒ 表中列它是**面向
 *    未来的正确写法**（桩换成真实实现后该码即退场，**不删码**——删属改契约）。
 *  · `XF_MESH_DEGENERATE` = **空网格**（无单元可分级/可分桶）——**不是**单元退化
 *    （那由 `grade == XF_QG_Q4` 表达）；`XF_BAD_PARAM` = 参数本身非法（出参为 NULL、
 *    越界枚举、`cap ≤ 0`）。
 *  · ⚠ **本头刻意不承诺 `XF_ELEM_JACOBIAN`**（L5 段的码）：L3 引用 L5 的宏即构成
 *    依赖向上（D001）⇒ 负雅可比改由 `XfMesh_AskNegativeJacobian` 的清单与
 *    `grade == XF_QG_Q4` 表达（见该入口的 `@note`）。
 *  · 本表**不列** `XF_OK`（失败矩阵只列失败码）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MESH_QUALITY_H */