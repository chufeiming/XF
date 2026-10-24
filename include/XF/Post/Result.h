/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Result.h
 *  模块:   post（L9） / result（结果模型与元数据）
 *  职责:   结果集生命周期、结果元数据、能量平衡诊断与极值搜索
 *          （`txt/XF/15_后处理与结果模型设计.md §2 §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **元数据不是"记录"而是"可复核的依据"**：没有容差体系、单元族阶次、
 *      求解器降级标志的结果文件，用户无法判断它能不能和另一个结果对比。
 *      故本层的元数据是**必填**而非可选：缺字段的结果集拒绝写出。
 *
 *      **field_def 口径进元数据是 XF 特有的硬要求**：同一模型的"von Mises
 *      应力"在两家软件里可以差几个百分点，差别几乎全部来自插值位置、平均方式、
 *      厚度方向与时间点这四个口径。不记录口径的数字无法复现。
 *
 *      **极值搜索必须区分"积分点极值"与"单元内极值"**：二次单元的真实极值
 *      通常不在积分点上，只取积分点极值会**系统性低估**峰值，在疲劳评估中
 *      直接导致非保守结论。族不支持内部搜索时必须显式声明降级。
 *
 *      **能量平衡是结果的一部分而不是调试信息**：显式分析的能量漂移、塑性
 *      耗散的负值，都只能靠它发现。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、mesh/data、field/data、
 *          solver/cyclespectrum（循环历程载体 · **L8**）
 *  导出:   XfResultMeta、XfResultStep、XfEnergyCheck、XfExtreme、XfResult_Create、
 *          XfResult_AddStep、XfResult_AskMeta、XfResult_AskStep、XfResult_EnergyCheck、
 *          XfResult_AskExtreme、XfResult_Destroy
 *  不变量: 结果元数据字段齐全才允许写出；极值位置必须落在所属单元内；
 *          能量账的相对残差单调记录（便于看漂移趋势）
 *  线程:   结果集 ctx-confined；已写入的步 immutable
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B8：结果模型契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `202–209`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-21  rev3  **追加 `XfCycleSpectrum`（循环历程载体）**：依 `14 篇` G-1 缺口表
 *                        （`txt/XF/14_疲劳与寿命设计.md:1173`）与 D-10 裁定 135 ⇒ L9 结果
 *                        模型**追加类型**（既有类型一字未动 ⇒ ABI 纯新增）。字段逐字对齐
 *                        `14 篇 §2`（rainflow / PSD / hysterogram 三条路径）与 §10（频域修正）。
 *                        ⚠ **纯草稿**：无入口、无实现、未接线 ⇒ 公共面冻结与 ABI 重基线
 *                        由负责人同批做（`docs/ABI/` 未改）。
 *      2026-10-21  rev4  **裁定 137 冻结前订正 + 公共面冻结**（纯散文 ⇒ ABI
 *                        条目**逐字不动**；`docs/ABI/` 五份基线同批重基线）：
 *                        ① 删「形态与 §2.1 的输入路径一一对应」的自相矛盾表述
 *                        （§2.1 的输入形式多于枚举的 3 个）⇒ 改为「三条结果
 *                        路径」＋ §2.1 其它输入形式走时程形态；② 4 个歧义点
 *                        **定案**（均值轴 = 等宽线性 · 1D 幅值轴 = 该对数分箱
 *                        · 1D/2D 互检 = 收紧 · 飞行剖面不另设形态）；③ 互检
 *                        **总体写死**（残余段不计入 · 半循环计入）⇒ 合法谱
 *                        **不会**被误判 `XF_INVALID_DATA`；④ 24 KB 尺寸量级
 *                        断点**登记**（结果载体 · 非求解热路径）。
 *      2026-10-22  rev5  **循环历程载体下沉到 L8**（D-10 裁定 138 · 方案 (a) 采纳）：
 *                        `XfCycleSpectrumKind` / `XfCycleCountMethod` /
 *                        `XfCycleSpectrum` 三型**移出本头** ⇒ 迁到 L8 新公共头
 *                        `XF/Solver/CycleSpectrum.h`（**L8 求解层须能消费循环历程**
 *                        ⇒ 载体与消费方同层可及）⇒ 本头改为 include 新头 ⇒
 *                        **L9→L8 的向下依赖**（允许 ⇒ `depscan` D001 保持 0）。
 *                        ⚠ **本头不含链接依赖**（新头只有类型、没有入口）。
 *                        ⚠ **导出清单少 3 个符号**（P005/P006 双向同步 ⇒ 只改
 *                        清单、**保留块标题**）· **失败矩阵块一字未动**。
 *============================================================================*/
#ifndef XF_POST_RESULT_H
#define XF_POST_RESULT_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
/* 循环历程载体（**下沉到 L8** · D-10 裁定 138）：三型已迁至
 * `XF/Solver/CycleSpectrum.h` ⇒ 本头仍可**照旧**使用它们（向下依赖 · 允许）。 */
#include "XF/Solver/fatigue/CycleSpectrum.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 单个结果步的记录
typedef struct XfResultStep {
    int32_t  stepId;       ///< 分析步序号
    int64_t  incId;        ///< 增量序号
    double   tau;          ///< 步内归一化时间
    double   time;         ///< 绝对时间（SI s）
    int32_t  outcome;      ///< 该步的 XfStepOutcome
    int32_t  fallback;     ///< 1 = 线性求解曾降级
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfResultStep;

/// 结果元数据（**缺字段即拒绝写出**，见文件头第一段）
typedef struct XfResultMeta {
    int32_t     structSize;    ///< **首字段，必须 == sizeof(XfResultMeta)**
    int32_t     analysisKind;  ///< 分析类型（XfStepKind 取值）
    int32_t     elementKind;   ///< 主导单元族（XfElemType 取值）
    int32_t     elemOrder;     ///< 单元阶次（1/2）
    int32_t     domainNums;    ///< 计算时的域数（**随域数变的结果不可比**）
    int32_t     linalgKind;    ///< 线性求解器族（XfSolverKind 取值）
    int32_t     matlCount;     ///< 本构种类数
    double      tolModel;      ///< 模型级容差 [m]
    double      unitScale;     ///< 数据单位相对 SI 的长度比（mm 建模 = 1e-3）
    double      charLength;    ///< 特征长度 [m]（极值搜索与接触容差的基准）
    int32_t     abiVersion;    ///< 生成时的 ABI 版本
    int32_t     _pad1;         ///< 显式填充至 8 字节对齐
    const char* xfVersion;     ///< XF 版本串（恒非 NULL，不释放）
    const char* buildId;       ///< 构建标识（恒非 NULL，不释放）
    const char* inputDigest;   ///< 输入指纹（哈希十六进制；恒非 NULL）
} XfResultMeta;

/// 能量平衡诊断（**结果的一部分**）
typedef struct XfEnergyCheck {
    double workIn;     ///< 外力总功 [J]
    double strainEn;   ///< 应变能 [J]
    double kineticEn;  ///< 动能 [J]
    double plasticEn;  ///< 塑性耗散 [J]
    double contactEn;  ///< 接触/摩擦耗散 [J]
    double hgEn;       ///< 沙漏/数值耗散 [J]（显式分析的重点观察项）
    double relResid;   ///< 相对残差（= 残差/外功绝对值）
    int32_t passed;    ///< 1 = 在阈值内
    int32_t _pad0;     ///< 显式填充至 8 字节对齐
} XfEnergyCheck;

/// 极值记录（**必须带位置与单元号**，否则无法复核）
typedef struct XfExtreme {
    int32_t  kind;      ///< 0 = 最大；1 = 最小
    int32_t  itemNums;  ///< 分量数（标量=1；应力=6）
    int32_t  elemId;    ///< 所在单元号
    int32_t  _pad0;     ///< 显式填充至 8 字节对齐
    int64_t  dofId;     ///< 节点自由度号（−1 = 无对应节点）
    double   value[6];  ///< 极值分量
    double   pos[3];    ///< 极值位置坐标 [m]
    double   reduced;   ///< 是否走了单元内极值搜索（0 = 退化到积分点）
} XfExtreme;

/**
 * @brief 创建结果集。[STABLE]
 * @param[in]  arena 作用域（**必须是结果级**：跨会话存活）。
 * @param[in]  mesh  关联网格（结果按网格引用，不复制拓扑）。
 * @param[in]  meta  元数据（**必填**，字段须齐全）。
 * @param[out] res   出参结果集。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；元数据缺关键字段（如
 *         `inputDigest` 为 NULL）返回 XF_BAD_PARAM 且不创建。
 * @note 结果集持有网格引用；网格须活到结果销毁之后。
 * @see XfResult_AddStep()
 */
XfStatus XfResult_Create(XfArena* arena, XfMesh mesh,
                         const XfResultMeta* meta, XfResult* res);

/**
 * @brief 追加结果步。[STABLE]
 * @param[in] res  结果集。
 * @param[in] step 步记录。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；步号非单调递增返回
 *         XF_BAD_PARAM 且不追加。
 * @note 步记录**按步号升序追加**：后处理按顺序遍历，乱序会得到与求解顺序
 *       不同的插值路径。
 * @see XfResult_AskStep()
 */
XfStatus XfResult_AddStep(XfResult* res, const XfResultStep* step);

/**
 * @brief 取结果元数据（**值拷贝**）。[STABLE]
 * @param[in]  res  结果集。
 * @param[out] meta 出参元数据（**字符串指针指向内核只读数据，不释放**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 meta。
 * @note 元数据**只读且不可补填**：中途改元数据会让同一结果文件的前后半段
 *       口径不一致。
 * @see XfResultMeta
 */
XfStatus XfResult_AskMeta(XfResult* res, XfResultMeta* meta);

/**
 * @brief 取结果步记录（**按序号**）。[STABLE]
 * @param[in]  res    结果集。
 * @param[in]  index  步序号（0 起，非分析步号）。
 * @param[out] step   出参步记录（值拷贝）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；序号越界返回 XF_BAD_PARAM。
 * @see XfResult_AddStep()
 */
XfStatus XfResult_AskStep(XfResult* res, int64_t index, XfResultStep* step);

/**
 * @brief 能量平衡诊断。**[EVOLVING]**
 * @param[in]  res   结果集。
 * @param[in]  index 结果步序号（−1 = 累计到最后一步）。
 * @param[out] chk   出参能量账。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 chk；该步无能量数据返回
 *         XF_NOT_IMPLEMENTED（MILD）。
 * @note 标 [EVOLVING]：能量项的**分类口径**（哪些耗散单列）会随支持的物理
 *       扩展而变；阈值判定的口径已冻结但分类表仍在增补。
 * @warning `hgEn` 占比超 5% 时结果已不可信——它意味着大量能量被沙漏控制
 *          吃掉，而用户从应力分布完全看不出来。
 * @see XfEnergyCheck
 */
XfStatus XfResult_EnergyCheck(XfResult* res, int64_t index, XfEnergyCheck* chk);

/**
 * @brief 极值搜索（**单元内搜索优先，否则显式降级**）。**[EVOLVING]**
 * @param[in]  res   结果集。
 * @param[in]  index 结果步序号。
 * @param[in]  name  派生量名（如 "mises"；口径经 `Post/Derived.h` 定义）。
 * @param[in]  kind  0 = 最大；1 = 最小。
 * @param[out] ext   出参极值（含位置与单元号）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 ext；该量未定义返回
 *         XF_NOT_IMPLEMENTED（MILD）；单元内搜索不收敛返回
 *         XF_MATH_NO_CONVERGE。
 * @note **降级必须可观测**：`ext->reduced` 为 1 表示只取了积分点极值，
 *       调用方**必须在报告里标注**，否则峰值被系统性低估而无人知晓。
 * @see XfExtreme
 */
XfStatus XfResult_AskExtreme(XfResult* res, int64_t index, const char* name,
                             int32_t kind, XfExtreme* ext);

/**
 * @brief 销毁结果集。**[INTERNAL]**
 * @param[in] res 结果集；NULL 为无操作。
 * @note 结果数据随结果级作用域整体释放；本入口释放索引与元数据副本。
 * @see XfResult_Create()
 */
void XfResult_Destroy(XfResult* res);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                                                 出参
 *   ------------------ --------------------------------------------------------------------- --------------------
   XfResult_Create      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfResult_AddStep     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfResult_AskMeta     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfResult_AskStep     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfResult_EnergyCheck XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfResult_AskExtreme  XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATH_NO_CONVERGE 保持原值
 *   ------------------ --------------------------------------------------------------------- --------------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
 *     XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。
 * ------------------------------------------------------------------------- */


#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_POST_RESULT_H */
