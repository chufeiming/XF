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
 *  依赖:   core/status、core/handle、core/mem、core/entity、mesh/data、field/data
 *  导出:   XfResultMeta、XfResultStep、XfEnergyCheck、XfExtreme、XfCycleSpectrumKind、
 *          XfCycleCountMethod、XfCycleSpectrum、XfResult_Create、XfResult_AddStep、XfResult_AskMeta、
 *          XfResult_AskStep、XfResult_EnergyCheck、XfResult_AskExtreme、XfResult_Destroy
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
 *============================================================================*/
#ifndef XF_POST_RESULT_H
#define XF_POST_RESULT_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"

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

/* ---------------------------------------------------------------------------
 * 循环历程载体（**L9 结果模型追加类型**；`14 篇` G-1 缺口表 · §2 · §10）
 * ------------------------------------------------------------------------- */

/**
 * @brief 循环历程的承载形态（**0 = 未声明**，不是"默认"）。[STABLE]
 * @note 本枚举的 3 个形态覆盖 `14 篇` 的**三条结果路径**（§2.1 离散时间历程 ·
 *       §2.2 计数结果 · §10.1 频域 PSD）；**不是** §2.1 全部输入形式的逐项
 *       枚举 ——§2.1 的其它输入形式（**飞行剖面**等）其输入**仍是时程** ⇒ 走
 *       `XF_CYCLE_TIMEHIST` ⇒ 不另设形态（裁定 137 定案）。
 *       `XF_CYCLE_SPECTRUM` 一项同时承载
 *       §2.2 规定的 **1D 幅值谱与 2D 幅-均值迟滞直方图**——§2.2 明写二者
 *       **必须同时输出**（只给 1D 谱 ⇒ SWT/Morrow 一类需均值信息的模型无法使用）。
 * @see XfCycleSpectrum
 */
typedef enum XfCycleSpectrumKind {
    XF_CYCLE_NONE     = 0,  ///< **未声明**（0 不代表"默认"；同 `Post/Derived.h` 纪律）
    XF_CYCLE_TIMEHIST = 1,  ///< 离散时间历程（`14 篇 §2.1`：rainflow 的输入）
    XF_CYCLE_SPECTRUM = 2,  ///< 计数结果：1D 幅值谱 + 2D 幅-均值迟滞直方图（`14 篇 §2.2`）
    XF_CYCLE_PSD      = 3   ///< 频域 PSD（`14 篇 §10.1`：频域修正路径的输入）
} XfCycleSpectrumKind;

/**
 * @brief 循环计数 / 频域折算方法（**0 = 未声明**，不是"默认"）。[STABLE]
 * @note `14 篇 §10.3` 裁定 1：频域结果**必须**标注所用方法与谱形因子 D ⇒ 方法是
 *       结果的一部分，不是日志。裁定 2/4 要求 Dirlik、Morrow 与第三条路径**同时**
 *       给出并报告差异 ⇒ 本类型按 `foldCount` 承载多条折算结果（不是单值）。
 * @see XfCycleSpectrum
 */
typedef enum XfCycleCountMethod {
    XF_CYCLEM_NONE       = 0,  ///< **未声明**
    XF_CYCLEM_RAINFLOW   = 1,  ///< 时域 rainflow 计数（ASTM E1049；`14 篇 §2.1`）
    XF_CYCLEM_DIRLIK     = 2,  ///< Dirlik 频域修正（`14 篇 §10.3`；默认路径）
    XF_CYCLEM_MORROW     = 3,  ///< Morrow 频域修正（`14 篇 §10.3` 裁定 2：对照输出）
    XF_CYCLEM_NARROWBAND = 4   ///< 窄带解析（Rice；`14 篇 §10.4`：窄带输入的默认路径）
} XfCycleCountMethod;

/**
 * @brief 循环历程（**L9 结果模型载体**；`14 篇` G-1 缺口表 · §2 · §10）。[STABLE]
 * @note **为什么有这个类型**：`14 篇` G-1 缺口表逐字写明「无『循环历程』的数据类型
 *       （时程/PSD/hysterogram）⇒ §2 的 rainflow、PSD 路径无处安放」⇒ 本类型是
 *       该缺口的载体（D-10 裁定 135；**追加类型** ⇒ 既有类型一字未动）。
 *
 *       **零分配、不持宿主指针**：全部数据装在本结构体的**定长数组**里，配计数
 *       字段 ⇒ 可整体 memcpy 进结果库（XCR）⇒ 无生命周期、无悬空指针。
 *
 *       **三条路径的承载口径**（字段逐字对齐 `14 篇`）：
 *       · `XF_CYCLE_TIMEHIST` = §2.1 的**离散时间历程**（rainflow 的输入）；
 *       · `XF_CYCLE_SPECTRUM` = §2.2 的**计数结果**：**1D 幅值谱 + 2D 幅-均值
 *         迟滞直方图**（二者必须同时给出）与 §2.3 的**残余段**；
 *       · `XF_CYCLE_PSD` = §10.1 的**频域 PSD** 与 §10.3 的**折算结果**。
 *
 *       **定长容量**（数组长度即上限；越界 ⇒ `XF_BAD_PARAM`，**不静默截断**）：
 *       时程采样点 256 · 幅值 bin 256（§2.2 默认 `n_bins = 200` ⇒ 必须放得下）·
 *       均值 bin 8 · PSD 频率点 128 · 折算条目 3（§10.3 裁定 2/4：三者对照）。
 *
 *       **失败语义用状态码、不用异常**（XF 内核纪律）：本类型是**纯数据载体**
 *       （L9 惯例：类型不带入口 ⇒ 类型本身不返码）⇒ 下列码是**生产者义务**——
 *       任何写入本类型的入口在数据违反不变量时**必须**返回对应状态码，且**不得**
 *       写出半成品对象：
 *       · `XF_BAD_PARAM`：`structSize` 不符；`kind` 越界；`itemCount` /
 *         `meanBinCount` / `foldCount` 越界；`binRatio <= 1`（对数分箱要求）；
 *         `halfCycleCount < 0`；
 *       · `XF_OVERFLOW`：任一数值非有限（NaN / ±Inf）；
 *       · `XF_INVALID_DATA`：1D 幅值谱与 2D 迟滞谱不自洽（见下"一致性不变量"）。
 *
 *       **一致性不变量（正本只要求"同时输出"；此处为**收紧**，裁定 137 定案）**：
 *       1D 与 2D **共用同一套幅值分箱**（`binLo` / `binRatio` / `itemCount`）⇒
 *       1D 第 i 个 bin 的循环数 **恒等于** 2D 第 i 个幅值列的合计 ⇒ 二者可互检
 *       （相对差 ≤ 1e-9；浮点求和序不同 ⇒ 用相对容差而非逐位相等）。
 *       ⚠ **互检总体必须写死，否则合法谱会被误判 `XF_INVALID_DATA`**（裁定 137
 *       指出此缺口）：互检**只覆盖计入 1D/2D 的同一批循环** ⇒ `Σ count[i]` 恒
 *       等于 `Σ hyst[m*256+i]`；**残余段不计入任一侧**（§2.3 单列 ⇒ 循环数由
 *       `residualCount` 单独承载）；**半循环计入对应幅值 bin**（§2.2 答问①要求
 *       标记 ⇒ 它是 `count[]` 内循环的**子集标记**而非独立总体 ⇒
 *       `halfCycleCount` 本身**不参与**互检）。
 *
 *       **未用槽位恒为 0**（生产者先清零整个对象）⇒ 整个对象逐位可复现 ⇒ 往返
 *       写读逐位相同。
 *
 *       **口径（裁定 137 已定案；正本未写处取「不追加字段即可自描述」者）**：
 *       ① 迟滞谱的**均值轴分箱口径** = **等宽线性**（`meanBinCount` 个等宽区间，
 *       边界 `meanLo` / `meanHi` ⇒ 三字段即完整描述 ⇒ 往返写读逐位可复现）；
 *       ② 1D 谱的**幅值轴即该对数分箱**（正本 §2.2 明文）⇒ bin i 的幅值 =
 *       `binLo × binRatio^i` ⇒ **不另存幅值数组**（另存 = 第二真源）。
 * @see XfCycleSpectrumKind、XfCycleCountMethod
 */
typedef struct XfCycleSpectrum {
    int32_t  structSize;     ///< **首字段，必须 == sizeof(XfCycleSpectrum)**（属 ABI）
    int32_t  kind;           ///< 承载形态（XfCycleSpectrumKind 取值；**0 = 未声明**）
    int32_t  itemCount;      ///< 本型条目数（TIMEHIST=采样点数；SPECTRUM=幅值 bin 数；PSD=频率点数）
    int32_t  meanBinCount;   ///< 迟滞谱均值轴分箱数（`14 篇 §2.2` 均值配对；仅 SPECTRUM 有意义）
    int32_t  halfCycleCount; ///< 半循环数（`14 篇 §2.2` 必答①：**输出时必须标记**）
    int32_t  foldCount;      ///< PSD 折算条目数（≤ 3；`14 篇 §10.3` 裁定 2/4：三者对照）
    int32_t  foldMethod[3];  ///< 每条折算的方法（XfCycleCountMethod；`14 篇 §10.3` 裁定 1）
    int32_t  _pad0;          ///< 显式填充至 8 字节对齐
    double   binLo;          ///< 幅值分箱下界（对数分箱起点，SI Pa；`14 篇 §2.2`）
    double   binRatio;       ///< 相邻幅值 bin 的公比（对数分箱，>1；`14 篇 §2.2`）
    double   meanLo;         ///< 迟滞谱均值轴下界（SI Pa）
    double   meanHi;         ///< 迟滞谱均值轴上界（SI Pa）
    double   residualAmp;    ///< 残余段幅值（`14 篇 §2.3` residualHalfCycle）
    double   residualMean;   ///< 残余段均值（`14 篇 §2.3`）
    double   residualCount;  ///< 残余段循环数（`14 篇 §2.3`：默认 0.5；是否计入由用户决定）
    double   m0;             ///< PSD 零频矩（= RMS²；`14 篇 §10.3`）
    double   m1;             ///< PSD 一阶矩（`14 篇 §10.3`）
    double   freqLo;         ///< 窄带判据下界频率（Hz；`14 篇 §10.4`）
    double   freqHi;         ///< 窄带判据上界频率（Hz；`14 篇 §10.4`）
    double   foldSigmaEq[3]; ///< 每条折算的等效应力幅（SI Pa；`14 篇 §10.3`）
    double   foldNEq[3];     ///< 每条折算的等效循环数（`14 篇 §10.3`）
    double   foldDFactor[3]; ///< 每条折算的谱形因子 D（`14 篇 §10.3` 裁定 1：必须标注所用 D）
    double   time[256];      ///< 时程采样时刻（SI s；`14 篇 §2.1`）
    double   value[256];     ///< 时程采样值（SI Pa；`14 篇 §2.1`）
    double   count[256];     ///< 1D 幅值谱第 i 个 bin 的循环数（幅值 = binLo×binRatio^i；`14 篇 §2.2`）
    double   hyst[256 * 8];  ///< 2D 幅-均值迟滞直方图计数（行主序 · 步距 256：`hyst[m*256+i]`）
    double   freq[128];      ///< PSD 频率（Hz；`14 篇 §10.1`）
    double   psd[128];       ///< PSD 值（(SI)²/Hz；`14 篇 §10.1`）
} XfCycleSpectrum;

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_POST_RESULT_H */
