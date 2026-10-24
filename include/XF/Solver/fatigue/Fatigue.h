/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Fatigue.h
 *  模块:   solver（L8 编排） / fatigue（疲劳与寿命评估）
 *  职责:   S-N/ε-N、多轴临界平面、焊接、裂纹、TMF、随机振动与 FPM 加速
 *          （`txt/XF/14_疲劳与寿命设计.md §2 §3 §5 §7`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **寿命评估必须是"循环"而不是"载荷幅值"**：S-N 曲线是应力幅对循环数
 *      的关系，对**单次峰值载荷**用它算寿命会给出无意义的数。XF 的契约要求
 *      循环计数（雨流计数）发生在本层之前，且计数结果带进元数据。
 *
 *      **多轴必须给临界平面而不是"等效应力"**：对焊接接头与缺口件，等效应力
 *      法（von Mises + S-N）与临界平面法的寿命差异可达数倍，且方向不同的场合
 *      结论相反。本层同时提供两者但**标记默认用临界平面**。
 *
 *      **名义应力与局部应变法的分界是焊趾处理**：光滑件用名义 S-N，缺口/焊趾
 *      用局部应变 ε-N。混用会让寿命差 10 倍以上，而两者的输入数据（焊趾几何
 *      细节）看起来只是"多给了几个参数"。
 *
 *      **网格相关性的诚实登记**：局部应变法对网格尺寸敏感。**当前**
 *      `XfFatigueResult` **无网格尺寸字段** ⇒ **调用方须自行记录**，否则
 *      "寿命随网格收敛到无穷大"的静默失效无人察觉（该矛盾已登记 ⇒ 裁定 139 ⑤
 *      的 G-11；⚠ **批 C 未加网格尺寸字段** ⇒ 登记**仍然有效** ⇒ 另批）。
 *
 *      **平均应力修正默认仍是不修正（批 C-1 · 裁定 181 ④）**：内核默认
 *      `XF_MEAN_NONE` ⇒ **宿主若要 Goodman 须显式选** ⇒ **内核不替宿主决定
 *      强度数据是否可信**。⚠ **反向风险**：正本 `14 篇 §3.2` 裁定 1 写「默认
 *      Goodman」⇒ 宿主照正本写代码 ⇒ 得**未修正**寿命 ⇒ ⇒ **偏乐观** ⇒ 本头
 *      明写（正本订正**归负责人**）。
 *
 *      **循环历程的输入通道（批 C）**：`XfFatigue_Life` 的 `ctx` 载荷是
 *      `XfFatigueLoad` ⇒ 同时给出 ① **分析句柄**（取**分析级**材料曲线表）与
 *      ② **循环历程载体**（`XF/Solver/CycleSpectrum.h` · 裁定 138 下沉到 L8）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、mesh/data、
 *          field/data、solver/cyclespectrum
 *  导出:   XfFatigueKind、XfMultiaxialMethod、XfMeanStressKind、
 *          XfFatigueConfig、XfFatigueResult、XfFatigueCurve、
 *          XfFatigueConservItem、XfFatigueDamageRule、XfFatigueLoad、
 *          XfFatigue_Defaults、XfFatigue_RegisterCurve、XfFatigue_AskCurve、
 *          XfFatigue_Life、XfFatigue_CriticalPlane、XfFatigue_Damage
 *  不变量: 寿命结果为正有限；Miner 累积损伤单调不减且 ≤ 1 时判失效；临界平面搜索的角度步长固定（保证确定性）
 *  线程:   疲劳上下文 ctx-confined；材料曲线为只读视图
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *      2026-10-20  rev2  新建失败矩阵块（`00 篇 §1.3`；G14-B6 批次：消 W002-30
 *                      `XF_MATH_DOMAIN`）—— **纯注释**：接口/结构体/枚举/宏一字未改
 *      2026-10-20  rev3  **失败矩阵块的表内几何对齐**（D-10 裁定 169 ①「表内自洽」；
 *                        纯注释、纯空白 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① **数据行内部不自洽**：4 行的首码列原在第 28 列、2 行在第
 *                           29 列（入口名最长 23 字符 ⇒ 码列不可能早于第 29 列）⇒ 4 行
 *                           整体右移 1 列 ⇒ 全部码列落在第 29 列；② **出参列**：表头
 *                           标签与分隔线第三组同步落到第 88 列（表宽不变）；③ **码集合
 *                           与码文本一字未改**（本块 `224–231`）。
 *      2026-10-21  rev4  **裁定 142 接线批**：疲劳族**批 A + 批 B** 真实实现后的
 *                        **块 + 码 + 散文三者同批**（裁定 90 · 裁定 169 ③）——
 *                        **纯注释 / 纯空白级 ⇒ 接口、字段、枚举成员、宏一字未动
 *                        ⇒ ABI 快照零变化**（`abi.py --check` 仍 2626 条一致）：
 *                        ① **失败矩阵块**：`XfFatigue_Damage` 行**加
 *                           `XF_INVALID_DATA`**（裁定 139 的 G-13：求值层校验
 *                           非严格递减的 `logN[]`）⇒ 码列撑破 ⇒ **整块几何重排**
 *                           （码列宽与出参列位置同步 ⇒ `matrix_geom` 0 违规）⇒
 *                           **块标题一字未动**（改标题 ⇒ 门禁对三块表失明）；
 *                        ② 共同纪律：6 个入口「**全部**是生成桩」⇒ 改为
 *                           **3 实（`Fatigue.cpp`）3 桩（`Stub.cpp`）**；
 *                        ③ 共同纪律新增 `XF_INVALID_DATA` 的释义 bullet；
 *                        ④ 入口散文：补裁定 139 的口径（G-1 / G-2 / G-3 / G-3.0 /
 *                           G-13）**与** G-11 的**散文降级**（`XfFatigueResult`
 *                           无网格尺寸字段 ⇒ 承诺改为「调用方须自行记录」⇒
 *                           结构扩展留待批 C 同批 ⇒ **零 ABI**）。
 *      2026-10-22  rev5  **疲劳族批 C 公共面**（裁定 138 + 裁定 181 · **一个 ABI
 *                        批次 = 一次重基线**）：
 *                        ① **载体下沉**（裁定 138）：include L8 新公共头
 *                           `XF/Solver/CycleSpectrum.h`（`XfCycleSpectrum` 与
 *                           两个枚举已从 L9 `Post/Result.h` 迁来）⇒ **L8 可见**；
 *                        ② **批 C-1**：`XfFatigueCurve` **末尾追加** `tensileUlt`
 *                           / `yieldUlt`（**追加在 `_pad0` 之后** ⇒ 既有字段偏移
 *                           逐字不动）；`XfMeanStressKind` **末尾追加**
 *                           `XF_MEAN_GERBER = 5` / `XF_MEAN_SODERBERG = 6`
 *                           （既有 5 个成员的值逐字不动）；
 *                        ③ **批 C-2**：`XfFatigueResult` **补 `structSize` 置首**
 *                           （S-2 ⇒ 旧宿主被**大声拒绝**而不是静默越界写）+
 *                           三档修正寿命槽位 + 保守性掩码与逐项寿命区间 +
 *                           `damageRule` + 外推拟合点数/距离；新增枚举
 *                           `XfFatigueConservItem` / `XfFatigueDamageRule`；
 *                        ④ **循环历程输入通道**：新增 `XfFatigueLoad`（`ctx` 的
 *                           载荷：分析句柄 + 循环历程载体）——**设计缺口登记**见
 *                           `XfFatigue_Life` 的 `@note`；
 *                        ⑤ **默认不改**：仍是 `XF_MEAN_NONE`（裁定 181 ④）⇒
 *                           公共头散文**明写**「宿主若要 Goodman 须显式选」与
 *                           **偏乐观**的反向风险。
 *      2026-10-23  rev6  **批 D：疲劳族的判定通道**（`L8-FAM-FATIGUE-VERDICT` ·
 *                        裁定 78 的 D9/D10 + 裁定 106 的族层翻译义务）——
 *                        **纯散文 / 纯空白级 ⇒ 接口、字段、枚举成员、宏一字未动
 *                        ⇒ ABI 快照零变化**：
 *                        ① **入口散文**：`XfFatigue_Life` 补「**每次返回 `XF_OK`
 *                           都写一次成对判定**」与「**判定落在该分析自己的层内
 *                           上下文**（由载荷里的分析句柄借出）」的**可观察契约**，
 *                           并补 `@return` 的**两条漏码**（`XF_STALE_HANDLE` /
 *                           `XF_INVALID_DATA` —— 实现**本来就**返它们 ⇒ 散文
 *                           补齐 ⇒ **矩阵与散文逐条对齐**）；
 *                        ② **失败矩阵块**：两行的码集合按**逐行对齐**口径订正
 *                           （`XfFatigue_Defaults` / `XfFatigue_Damage` 两行的
 *                           **前瞻性** `XF_NOT_IMPLEMENTED` 删去 —— 这两个入口的
 *                           **真实实现从不返回该码** ⇒ **不承诺永不返回的码**；
 *                           裁定 156 ⑥ 的「每行一律列它」在本头**按逐行对齐
 *                           口径**执行 ⇒ 与裁定 110 的 Fluid 先例同款）⇒ ⇒
 *                           `prose_matrix_check` 对本头 **0 命中**；
 *                        ③ **共同纪律**：补「**判定走 ctx 故障槽**」一条，并订正
 *                           `XF_MATH_DOMAIN` 那一条（「`XfFatigue_Life` 的『算不出
 *                           来』**既不走状态码、也不只用哨兵** ⇒ 走**判定 + 故障**
 *                           通道，哨兵 `−1` 仍保留在出参里」）。
 *============================================================================*/
#ifndef XF_SOLVER_FATIGUE_FATIGUE_H
#define XF_SOLVER_FATIGUE_FATIGUE_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Solver/fatigue/CycleSpectrum.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 疲劳评估类型
typedef enum XfFatigueKind : int {
    XF_FAT_SN       = 0,  ///< 名义应力 S-N（光滑件；**默认**）
    XF_FAT_EPSN     = 1,  ///< 局部应变 ε-N（缺口/焊趾）
    XF_FAT_WELD     = 2,  ///< 焊接接头（名义 + 热点应力修正）
    XF_FAT_CRITICAL = 3,  ///< 临界平面（多轴疲劳裂纹起始）
    XF_FAT_CRACK    = 4,  ///< 裂纹扩展（Paris 律；需初始裂纹与几何）
    XF_FAT_TMF      = 5   ///< 热机械疲劳（含温度-时间匹配）
} XfFatigueKind;

/// 多轴处理方法
typedef enum XfMultiaxialMethod : int {
    XF_MPFA_EQUIV_STRESS = 0,  ///< 等效应力（快；焊接区不可靠）
    XF_MPFA_CRITICAL_PLANE = 1, ///< 临界平面（**默认**；方向相关问题必需）
    XF_MPFA_TENSOR      = 2,  ///< 张量准则（Walker/椭圆；成本最高）
    XF_MPFA_USER        = 3   ///< 用户准则（回调）
} XfMultiaxialMethod;

/// 平均应力修正
/// @note **口径（批 C-1 · 裁定 181）**：本枚举**只增不改** ⇒ 既有 5 个成员的
///       **值逐字不动**；新增两个成员是**应力型**修正（只要强度数据 ⇒ 可落地）。
///       ⚠ `XF_MEAN_MORROW` / `XF_MEAN_SMITH` 是**应变型**修正 ⇒ 其前置
///       （ε-N 四参数 + 应变输入通道）**本批未就绪** ⇒ ⇒ 选它们 ⇒
///       `XF_NOT_IMPLEMENTED`（**绝不静默降级为「不修正」** —— 那会让寿命
///       **偏乐观** ⇒ 安全风险）；`XF_MEAN_USER`（用户回调）同理**未落地**。
typedef enum XfMeanStressKind : int {
    XF_MEAN_NONE       = 0,  ///< 不修正
    XF_MEAN_MORROW     = 1,  ///< Morrow（塑性修正；常用）
    XF_MEAN_SMITH      = 2,  ///< Smith-Watson-Topper（应变寿命适用）
    XF_MEAN_GOODMAN    = 3,  ///< Goodman（脆性材料/焊接）
    XF_MEAN_USER       = 4,  ///< 用户修正（回调）
    XF_MEAN_GERBER     = 5,  ///< Gerber（抛物线；比 Goodman 不保守）
    XF_MEAN_SODERBERG  = 6   ///< Soderberg（最保守；直线过屈服）
} XfMeanStressKind;

/// 保守性来源（**位序 = `14 篇 §12.2` 表的行序**；bit i ↔ 第 i+1 行）
/// @note **本枚举只是「标记」，不得用于回改寿命**（`14 篇 §12.3`：保守性**只
///       标记、不修正** ⇒ 把保守值"修正"回真实值是危险的，因为不知道保守多少）。
/// @note **位序不可依赖「枚举末项」**（裁定 179 边界 ④）⇒ 掩码位序**逐条**写在
///       `XfFatigueResult` 的 `conservatismMask` 字段注释里。
typedef enum XfFatigueConservItem : int {
    XF_CONSERV_GOODMAN   = 0,  ///< §12.2 第 1 行：Goodman 平均应力修正（保守）
    XF_CONSERV_SODERBERG = 1,  ///< §12.2 第 2 行：Soderberg（很保守）
    XF_CONSERV_NOMINAL   = 2,  ///< §12.2 第 3 行：不做局部修正（用名义应力）
    XF_CONSERV_HOTSPOT   = 3,  ///< §12.2 第 4 行：线搜索式 hot-spot 外推
    XF_CONSERV_MINER     = 4,  ///< §12.2 第 5 行：Miner 线性（不含过载松弛）
    XF_CONSERV_VONMISES  = 5,  ///< §12.2 第 6 行：不计多轴（用 von Mises）
    XF_CONSERV_RESIDUAL  = 6,  ///< §12.2 第 7 行：不计残余应力（取 0）
    XF_CONSERV_DIRLIK    = 7,  ///< §12.2 第 8 行：Dirlik 经验公式
    XF_CONSERV_BASE_SN   = 8,  ///< §12.2 第 9 行：用母材 S-N（未用焊态）
    XF_CONSERV_GRID      = 9   ///< §12.2 第 10 行：网格未收敛（L0/L1）
} XfFatigueConservItem;

/// 损伤累积规则（**0 = 未声明**，不是"默认"）
/// @note `14 篇 §12.1` 裁定：默认 **Miner 线性**；**必须在结果中注明所用规则**
///       （不同规则给出的寿命可差 2–3 倍）⇒ ⇒ 结果面的 `damageRule` 字段。
typedef enum XfFatigueDamageRule : int {
    XF_DAMRULE_NONE  = 0,  ///< **未声明**
    XF_DAMRULE_MINER = 1   ///< Miner 线性（默认）
} XfFatigueDamageRule;

/// 疲劳材料曲线（**只读静态数据**）
typedef struct XfFatigueCurve {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfFatigueCurve)**
    int32_t  points;       ///< 数据点数（≥3）
    double   logN[32];     ///< 对数循环数（base 10）
    double   stress[32];   ///< 对数应力幅或应变幅（与 logN 同索引，**升序**）
    double   fatigueLimit; ///< 疲劳极限（低于此循环数视为无限寿命）
    double   eModulus;     ///< 弹性模量（SI Pa；应变寿命换算用）
    double   nuRatio;      ///< 泊松比（–）
    double   _pad0;        ///< 显式填充至 8 字节对齐
    double   tensileUlt;   ///< 抗拉强度 σ_uts（Pa）；**> 0**；Goodman/Gerber 需要
    double   yieldUlt;     ///< 屈服强度 σ_ys（Pa）；**> 0**；Soderberg 需要
} XfFatigueCurve;

/// 疲劳评估的**输入载荷**（`XfFatigue_Life` 的 `ctx` 载荷）
/// @note **为什么需要它**：寿命评估要两样东西 —— ① **材料曲线**（按名取自
///       **分析级**曲线表 ⇒ 需要**分析句柄**）与 ② **循环历程**（带均值的
///       循环谱 ⇒ 平均应力修正的输入）。`void* ctx` 只有一个 ⇒ ⇒ 两个来源
///       **必须同处一个载荷结构** ⇒ 本类型就是那个载荷。
/// @note **零分配、只读**：本结构体只持**指针**（不拷贝曲线、不拷贝谱）⇒
///       宿主拥有两者的生命周期 ⇒ 本层**不持任何所有权**。
typedef struct XfFatigueLoad {
    int32_t              structSize; ///< **首字段，必须 == sizeof(XfFatigueLoad)**
    int32_t              _pad0;      ///< 显式填充至 8 字节对齐
    XfAnalysis           analysis;   ///< 分析句柄（曲线表的归属分析；**必填**）
    const XfCycleSpectrum* spectrum; ///< 循环历程载体（**只读**；**必填**）
} XfFatigueLoad;

/// 疲劳配置
typedef struct XfFatigueConfig {
    int32_t            structSize;   ///< **首字段，必须 == sizeof(XfFatigueConfig)**
    XfFatigueKind      kind;         ///< 评估类型
    XfMultiaxialMethod multiaxial;   ///< 多轴处理方法
    XfMeanStressKind   meanStress;   ///< 平均应力修正
    int32_t            angleSteps;   ///< 临界平面角度扫描步数（默认 36）
    double             notchR;       ///< 缺口半径（mm；局部应变法用）
    double             weldThroat;   ///< 焊趾有效厚度（mm；焊接用）
    double             kT;           ///< 应力集中系数（名义法用）
    double             safetyFactor; ///< 安全系数（≥1）
    int32_t            useFpm;       ///< 1 = 启用场投影法（大规模加速）
    int32_t            _pad0;        ///< 显式填充至 8 字节对齐
} XfFatigueConfig;

/// 疲劳评估结果
typedef struct XfFatigueResult {
    int32_t  structSize;    ///< **首字段，必须 == sizeof(XfFatigueResult)**（属 ABI）
    int32_t  status;        ///< XfStatus 值
    int32_t  kind;          ///< XfFatigueKind 取值（复述）
    int32_t  criticalFound; ///< 1 = 找到控制平面/热点
    int32_t  _pad0;         ///< 显式填充至 8 字节对齐
    int32_t  _pad1;         ///< 显式填充至 8 字节对齐
    double   lifeMin;       ///< 最小寿命（循环数；模型内最小值）
    double   lifeAtMax;     ///< 最大位置寿命（循环数）
    double   damage;        ///< Miner 累积损伤（≤1 判失效）
    double   safetyUsed;    ///< 实际使用的安全系数
    double   planeAngle;    ///< 临界平面法向与主应力方向夹角（rad）
    int64_t  hotElemId;     ///< 控制热点单元号（−1 = 无）
    double   lifeGoodman;   ///< Goodman 修正下的寿命（循环数；不可算 = −1）
    double   lifeGerber;    ///< Gerber 修正下的寿命（循环数；不可算 = −1）
    double   lifeSoderberg; ///< Soderberg 修正下的寿命（循环数；不可算 = −1）
    double   extrapolateDistance; ///< 外推距离（SI m；未外推 = −1）
    uint32_t meanStressAvail; ///< 位掩码：bit0=Goodman · bit1=Gerber · bit2=Soderberg
    uint32_t damageRule;      ///< XfFatigueDamageRule 取值（所用损伤累积规则）
    /// **保守性来源掩码**（bit i = `14 篇 §12.2` 第 i+1 行已启用；**位序逐条
    /// 列下** ⇒ **不得依赖「枚举末项」**（裁定 179 边界 ④））：
    /// bit0=Goodman · bit1=Soderberg · bit2=不做局部修正 · bit3=hot-spot 外推 ·
    /// bit4=Miner 线性 · bit5=不计多轴 · bit6=不计残余应力 · bit7=Dirlik ·
    /// bit8=母材 S-N · bit9=网格未收敛。
    uint32_t conservatismMask; ///< 保守性来源掩码（**位序见上方注释**）
    uint32_t conservatismRangeMask; ///< bit i = 第 i+1 行有寿命区间（区间在 conservatismLifeLo/Hi 的同下标槽；无区间 = −1）
    int32_t  extrapolated;    ///< 1 = 应力经外推（`14 篇 §14.2` 规定 3）
    int32_t  extrapolateFitNums; ///< 外推拟合点数（`14 篇 §14.2` 规定 1；未外推 = 0）
    double   conservatismLifeLo[10]; ///< 第 i+1 行的寿命区间下界（不可算 = −1）
    double   conservatismLifeHi[10]; ///< 第 i+1 行的寿命区间上界（不可算 = −1）
} XfFatigueResult;

/**
 * @brief 填充疲劳配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfFatigueConfig)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取名义 S-N + **临界平面** + 不修正平均应力 + 36 个角度步。
 *       临界平面是默认而非等效应力：等效应力在焊接区（占工业疲劳问题的大头）
 *       的误差可达数倍。
 * @note ⚠ **平均应力默认仍是不修正**（`XF_MEAN_NONE` · 裁定 181 ④）⇒ ⇒
 *       **宿主若要 Goodman 须显式选**（`cfg->meanStress = XF_MEAN_GOODMAN`）。
 *       ⚠ **反向风险**：正本 `14 篇 §3.2` 裁定 1 写的是「默认 Goodman」⇒ ⇒
 *       宿主若照正本写代码 ⇒ 在 XF 上得到**未修正**的寿命 ⇒ ⇒ **偏乐观** ⇒
 *       ⇒ 这是**必须由宿主显式消除**的风险（内核不替宿主决定强度数据是否可信）。
 * @see XfFatigue_Life()
 */
XfStatus XfFatigue_Defaults(XfFatigueConfig* cfg);

/**
 * @brief 注册材料疲劳曲线（进程级，一次性）。[STABLE]
 * @param[in] name 曲线名（稳定 ASCII 串，恒非 NULL，不释放；进结果元数据）。
 * @param[in] curve 曲线数据（structSize 须等于 sizeof(XfFatigueCurve)；
 *                  **内部拷贝**，不持有指针）。
 * @return XF_OK；参数非法或数据点非升序返回 XF_BAD_PARAM；同名重复注册返回
 *         XF_BAD_PARAM；**本入口当前是生成桩** ⇒ 实际恒返 XF_NOT_IMPLEMENTED（MILD；
 *         `XF_BAD_PARAM` 一列是该入口**真实实现落地后**的契约）。
 * @note **必须内部拷贝**：曲线数据来自宿主（可能是模型文件解析出的临时缓冲），
 *       持有指针会在宿主释放后变成悬空引用。
 * @note **规范路径是 `Solver/FatigueCurve.h` 的 `XfFatigueCurve_Register`**（分析级
 *       归属 · 曲线随分析存活与释放）；本入口**保留仅供 ABI 兼容**（进程级 · 无注销
 *       入口 · 不随分析释放）⇒ **新代码不得**用它登记将要参与分析的曲线。
 * @note **强度数据随曲线一起登记**：`tensileUlt` / `yieldUlt` 是曲线的**一部分**
 *       ⇒ 登记与回读**必须**带上它们 ⇒ 否则平均应力修正会静默拿不到强度数据。
 * @see XfFatigue_AskCurve()
 */
XfStatus XfFatigue_RegisterCurve(const char* name, const XfFatigueCurve* curve);

/**
 * @brief 取材料疲劳曲线（**只读视图**）。[STABLE]
 * @param[in]  name  曲线名。
 * @param[out] curve 出参曲线（**只读视图**，调用方禁止改写）。
 * @return XF_OK；name 为 NULL 返回 XF_BAD_PARAM；未注册返回 XF_NOT_IMPLEMENTED
 *         （MILD，可换曲线重试）且不写 curve。
 * @note 视图随注册表生命周期有效；XF 的材料曲线数量是几十量级，全量拷贝
 *       反而让每次评估多一次无关访存。
 * @note **规范路径是 `Solver/FatigueCurve.h` 的 `XfFatigueCurve_Ask`**（分析级归属 ·
 *       借用只读视图 · 随分析销毁失效）；本入口**保留仅供 ABI 兼容**（进程级注册表
 *       的只读视图）⇒ 同名曲线跨分析共用 ⇒ 新代码请走分析级入口。
 * @see XfFatigue_RegisterCurve()
 */
XfStatus XfFatigue_AskCurve(const char* name, const XfFatigueCurve** curve);

/**
 * @brief 寿命评估（**主入口**）。[STABLE]
 * @param[in]  ctx        **循环历程载荷**（`XfFatigueLoad*`；**必填**）：给出
 *                        分析句柄（取分析级材料曲线）与循环历程载体。
 * @param[in]  cfg        疲劳配置。
 * @param[in]  curveName  材料曲线名（**本分析内**登记的曲线）。
 * @param[out] result     出参结果（**必填**；`structSize` 须等于
 *                        sizeof(XfFatigueResult)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 result；曲线未注册返回
 *         XF_NOT_IMPLEMENTED（MILD）；选 `XF_MEAN_MORROW` / `XF_MEAN_SMITH` /
 *         `XF_MEAN_USER` 返回 XF_NOT_IMPLEMENTED（该能力尚未落地）；**分析句柄
 *         世代号不匹配**（分析已销毁 ⇒ 曲线随它释放 ⇒ 取曲线必然失败）返回
 *         XF_STALE_HANDLE；**曲线不自洽**（`logN[]` 非严格递减 ⇒ 数据不变量被
 *         破坏）返回 XF_INVALID_DATA（出参保持原值）。
 * @note **判定通道（批 D · 裁定 78 的 D9）**：本入口**每次返回 `XF_OK` 都写一次
 *       成对判定**（**判定 + 故障**）⇒ 写进**该分析自己的层内上下文**的故障槽
 *       （槽在 ctx 偏移 0 ⇒ 由 `ctx` 载荷里的**分析句柄**借出 ⇒ 与分析层步驱动
 *       读回的是**同一个槽**）⇒ ⇒ 宿主用 `XfSolver_AskVerdict` **成对读回**：
 *       ① **收敛**（所选口径**算出了寿命**）⇒ 判定「已收敛」+ **故障为空**；
 *       ② **算不出寿命**（等效幅值落在 S-N 曲线定义域外 / 低于疲劳极限 / 谱里
 *       没有循环 / 所选平均应力修正不可算）⇒ 判定「合法终止（无解）」+ **有
 *       判别类别**的结构化故障（**类别 = 材料层求值失败** · **建议动作 = 检查
 *       材料曲线**）⇒ ⇒ **本入口不返 MATH 段码**（裁定 106 的族层翻译义务）
 *       ⇒ 「算不出来」**不是**状态码。
 * @note ⚠ **「算不出来」在出参里仍用哨兵 `−1`**（寿命/损伤 = `−1`）⇒ 判定与故障
 *       说明的是「**为什么**」（原因 + 相对欠量在故障里）⇒ ⇒ **两处都要读**。
 * @note 输入必须是**循环历程**（经雨流计数），不是单次峰值——见文件头第一段。
 * @note **平均应力修正（批 C-1 · 裁定 181）**：修正**只在三种应力型**上生效 ——
 *       `XF_MEAN_GOODMAN`（`σ_a/σ_f + σ_m/σ_UTS = 1` ⇒ 等效全反转幅
 *       `σ_a/(1 − σ_m/σ_UTS)`）、`XF_MEAN_GERBER`
 *       （`σ_a/σ_f + (σ_m/σ_UTS)² = 1` ⇒ `σ_a/√(1 − (σ_m/σ_UTS)²)`）、
 *       `XF_MEAN_SODERBERG`（`σ_a/σ_f + σ_m/σ_YS = 1` ⇒ `σ_a/(1 − σ_m/σ_YS)`）。
 *       ⇒ **三档寿命同时给出**（`lifeGoodman` / `lifeGerber` / `lifeSoderberg`），
 *       **与默认是否修正无关**（裁定 181 裁定⑥ ③）⇒ ⇒ 默认 `XF_MEAN_NONE` 时
 *       三档**仍有值**（前提：曲线的 `tensileUlt` / `yieldUlt` 存在）。
 *       ⇒ **部分缺失不拒绝计算**（裁定 181 裁定⑥ ④）：某一档的强度数据缺失 ⇒
 *       **该档不可算**（寿命 = `−1` 且 `meanStressAvail` 对应位清零）⇒ **其余档
 *       照算**；只有**所选修正**所需数据缺失 ⇒ `XF_BAD_PARAM`。
 *       ⚠ **正本 §3.2 的 Goodman 行写的是 `σ_a/σ_e(R) = σ_a/σ_f + σ_m/σ_UTS`**
 *       （等号右侧缺 `= 1`）⇒ 本实现按**标准式** `σ_a/σ_f + σ_m/σ_UTS = 1`
 *       落地 ⇒ **正本订正归负责人**。
 * @note **循环历程的读法**：只消费 `XfCycleSpectrum` 的 **2D 幅-均值迟滞直方图**
 *       （`hyst[m*256+i]`）⇒ 幅值 bin i = `binLo × binRatio^i`、均值 bin m 的
 *       代表值取**箱中心** `meanLo + (meanHi − meanLo)·(m + 0.5)/meanBinCount`
 *       ⇒ **残余段不计入**（§2.3 单列 ⇒ 是否计入由用户决定 ⇒ 本层**不**替用户
 *       决定）；`count[]`（1D 幅值谱）是同一批循环的**边缘分布** ⇒ **不作为第二
 *       真源**（避免两源不一致）。
 * @note ⚠ **只接受 `XF_CYCLE_SPECTRUM` 形态**（其它形态 ⇒ `XF_BAD_PARAM`）⇒ ⇒
 *       TIMEHIST 的 `time`/`value`、PSD 的 `freq`/`psd`/`m0`/`m1`、折算结果
 *       `fold*`、半循环标记 `halfCycleCount` **本入口一律不消费** ⇒ ⇒ **宿主不必
 *       为这些字段填数据**（填了也不影响结果 ⇒ 别把它们当"没生效"去查）。
 * @note **「不可算」用哨兵 `−1` 表达，不用状态码**（裁定 181 裁定⑥ ⑤）：曲线
 *       **外推**（修正后的等效幅值落在曲线表外）或**低于疲劳极限** ⇒ 该档寿命
 *       = `−1` 且 `meanStressAvail` 对应位清零 ⇒ 调用方**必须**检查哨兵。
 * @warning ⚠ **网格尺寸当前不在结果元数据里**：`XfFatigueResult` **无网格尺寸
 *          字段** ⇒ 调用方须**自行记录**网格尺寸，否则"寿命随网格收敛到
 *          无穷大"的静默失效无人察觉（该矛盾已登记 ⇒ 裁定 139 ⑤ 的 G-11）。
 * @warning ⚠ **本入口不由本层求临界平面**（循环谱已按控制平面折算）⇒ ⇒
 *          `criticalFound` 恒为 **0**、`planeAngle` 恒为 **−1**、`hotElemId` 恒为
 *          **−1**（这三个值是"本层没做"，**不是**"没找到"）。
 * @see XfFatigue_CriticalPlane()
 */
XfStatus XfFatigue_Life(void* ctx, const XfFatigueConfig* cfg,
                        const char* curveName, XfFatigueResult* result);

/**
 * @brief 临界平面搜索（**固定角度步长，保证确定性**）。[STABLE]
 * @param[in]  ctx    疲劳上下文。
 * @param[in]  cfg    疲劳配置。
 * @param[in]  elemId 单元号（控制点）。
 * @param[in]  stress 该点应力张量历程（**长度 = 时程数 × 6**，Voigt 序）。
 * @param[in]  steps  时程步数（≥2）。
 * @param[out] normal 出参控制平面法向（3 元素；单位向量）。
 * @param[out] param  出参该平面上的应力参数（幅值/均值；长度 ≥ 2）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；时程步数不足返回
 *         XF_BAD_PARAM；**能力边界**（非名义 S-N 档位 / 非临界平面方法 / 需要
 *         平均应力修正）返回 XF_NOT_IMPLEMENTED。
 * @note 角度扫描用**固定步长**（默认 36 步）而不是自适应细分：自适应会让
 *      结果随初始点依赖而变，破坏确定性门禁。
 * @note **口径（裁定 139 · 逐字给定）**：① 扫描族是**固定 36 步**
 *       （`θ_k = k·π/36, k = 0..35` ⇒ 36 个 10° 步**恰好覆盖 `[0, π)`**，
 *       而 `n ≡ −n` ⇒ 该族**完备**，不重不漏）；② 平面内主方向取**固定主轴
 *       框架方向**（时间平均应力张量 `σ̄` 的特征基，按特征值降序；特征值相等时
 *       取与全局 x 轴夹角更小者并把其首非零分量规范为正）⇒ **旋转不变**；
 *       ③ `param` = 该平面内主方向应力的**幅值/均值**。
 * @warning ⚠ **10° 网格的漏检上界**：最坏相对漏检 ≈ `1 − cos 5° = 3.8e-3`
 *          （≈0.38%）⇒ 窄峰**可能漏检**（已知近似误差，登记在案）。
 * @warning 法向符号不唯一（n 与 −n 等价）：本层约定"使第三剪应变为正"的
 *         方向，调用方比对结果时须知此约定。
 * @see XfMultiaxialMethod
 */
XfStatus XfFatigue_CriticalPlane(void* ctx, const XfFatigueConfig* cfg,
                                 int64_t elemId, const double* stress,
                                 int32_t steps, double normal[3],
                                 double param[2]);

/**
 * @brief Miner 累积损伤（**多载荷谱**）。[STABLE]
 * @param[in]  loadSpectrum 载荷谱（循环数 n_i 与应力幅 σ_a_i；长度 = 谱长）。
 * @param[in]  specNums     谱条数（≥1）。
 * @param[in]  curve        材料曲线（**只读**）。
 * @param[in]  kf           循环次数截断（超过即按该值取寿命）。
 * @param[out] damage       出参累积损伤（≥0；>1 即失效）。
 * @param[out] lifeTotal    出参总寿命（循环数；由损伤 = 1 反解）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；曲线外推返回
 *         XF_MATH_DOMAIN（**不是错误**：外推段本就不该用，需换曲线）；曲线
 *         **不自洽**（`logN[]` 非严格递减）返回 XF_INVALID_DATA 且不写出参。
 * @note 谱内条目**按给定次序**累加，故同一谱在不同次序下结果相同（加法可交换
 *       在浮点下不严格，故 XF 内部按幅值降序归约以保逐位一致）。
 * @note **口径（裁定 139 · 逐字给定）**：① `loadSpectrum` 是**交错单数组**
 *       （第 i 条 = `n_i` 与 `σ_a_i` 两个**连续** double）；② `kf` = **寿命上限**
 *       （循环数）⇒ 总寿命取 `min(·, kf)`；③ 插值是 **log10–log10 分段线性**
 *       （**σ 为自变量**、`logN` 为因变量）；④ 归约次序**写死**：幅值降序 ⇒
 *       `n_i` 降序 ⇒ 原下标升序 ⇒ **并列条目次序唯一** ⇒ 逐位可复现；
 *       ⑤ 谱条落在曲线表外（或低于 `fatigueLimit`）⇒ `XF_MATH_DOMAIN`
 *       （**不静默跳过** ⇒ 消音不消迹）。
 * @note **单调性契约（裁定 139）**：S-N 曲线要求 `stress[]` 升序 ⇔ `logN[]`
 *       **严格递减**；本入口**在求值层校验**（曲线形参是宿主直接给的裸指针 ⇒
 *       **绕过登记层**）⇒ 非严格递减 ⇒ `XF_INVALID_DATA`。
 * @see XfFatigueResult
 */
XfStatus XfFatigue_Damage(const double* loadSpectrum, int32_t specNums,
                          const XfFatigueCurve* curve, double kf,
                          double* damage, double* lifeTotal);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 37 ⑤ S-4 新建块 · G14-B6 批次）
 *
 *   入口                      失败状态码                                                                出参
 *   ----------------------- --------------------------------------------------------------------- ------
 *   XfFatigue_Defaults      XF_BAD_PARAM                                                          保持原值
 *   XfFatigue_RegisterCurve XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                     保持原值
 *   XfFatigue_AskCurve      XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                     保持原值
 *   XfFatigue_Life          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_STALE_HANDLE / XF_INVALID_DATA 保持原值
 *   XfFatigue_CriticalPlane XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                     保持原值
 *   XfFatigue_Damage        XF_BAD_PARAM / XF_MATH_DOMAIN / XF_INVALID_DATA                       保持原值
 *   ----------------------- --------------------------------------------------------------------- ------
 *
 *  共同纪律（对全表成立）：
 *  · **码列口径 = 逐行对齐**（裁定 110 的 Fluid 先例同款）：本表每一行的码集合
 *    **等于**该入口 `@return` 散文**明文承诺**的失败码 ⇒ ⇒ 散文补码即补表、
 *    **实现不返的码不列** ⇒ ⇒ **不承诺永不返回的码**：`XfFatigue_Defaults` 与
 *    `XfFatigue_Damage` 的**真实实现从不返回** `XF_NOT_IMPLEMENTED` ⇒ 两行**不列**
 *    该码 ⇒ ⇒ 裁定 156 ⑥ 的「每行一律列它」在本头**按逐行对齐口径**执行 ⇒ ⇒
 *    `prose_matrix_check` 对本头 **0 命中**。
 *  · **判定通道（批 D）**：本族的**步入口** `XfFatigue_Life` **每次返回 `XF_OK`
 *    都写一次成对判定**（收敛 ⇒ 「已收敛」+ **故障为空**；算不出寿命 ⇒ 「合法
 *    终止（无解）」+ **有判别类别**的结构化故障）⇒ 写进**该分析自己的层内上下文**
 *    的故障槽 ⇒ 宿主用 `XfSolver_AskVerdict` **成对读回**（判定 + 故障）⇒ ⇒
 *    **数值上「算不出来」不是状态码**（本表**不列**任何数值失败码 ⇒ 族层**不把
 *    MATH 段码返给编排层** ⇒ 裁定 106 的族层翻译义务）。
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）；
 *    「保持原值」是项目总则的复述，不是本层新增的契约（裁定 157 ③）。
 *  · `XF_BAD_PARAM` = **参数本身非法**（空指针、`structSize` 不符、越界枚举、
 *    数据点非升序、时程步数不足、同名重复注册、**循环谱的形态/分箱/非有限值
 *    非法**、**所选平均应力修正所需的强度数据缺失**、**`yieldUlt > tensileUlt`**
 *    （数据自相矛盾））。
 *  · `XF_NOT_IMPLEMENTED` = 曲线未注册（MILD，可换曲线重试）或**该能力尚未落地**
 *    （选 `XF_MEAN_MORROW` / `XF_MEAN_SMITH` / `XF_MEAN_USER` ⇒ 应变型或回调
 *    修正**本批未就绪** ⇒ ⇒ **绝不静默降级为「不修正」** —— 那会让寿命
 *    **偏乐观** ⇒ 安全风险）。
 *  · `XF_STALE_HANDLE` = 分析句柄**世代号不匹配**（分析已销毁 ⇒ 曲线随它释放 ⇒
 *    取曲线必然失败）—— **原样外传**（`XfFatigue_Life` 取分析级曲线表时）。
 *  · `XF_MATH_NO_CONVERGE` = 迭代类数值失败（**本表无入口会返回它**）——
 *    `XfFatigue_Life` 是**闭式归约**（无迭代）⇒ ⇒ 不会不收敛；该码由**别的头**
 *    的迭代类入口使用。
 *  · `XF_MATH_DOMAIN` = **曲线外推**（`XfFatigue_Damage`）—— **不是错误**：外推段
 *    本就不该用，需换曲线；它与 `XF_BAD_PARAM` 的调用方动作不同（换曲线 vs 改
 *    参数本身），故独立成码（`Core/Status.h` 的粒度判据）。
 *    ⚠ `XfFatigue_Life` 的"曲线外推"**不走状态码**：它用**哨兵 `−1`** 表达
 *    「该档不可算」（裁定 181 裁定⑥ ⑤）⇒ ⇒ 数值上"算不出来"**不是状态码**；
 *    ⚠ **批 D 起它还多一条通道**：同一情形**同时**写**判定 + 故障**（见上「判定
 *    通道」条）⇒ ⇒ 哨兵说「算不出来」、判定与故障说「**为什么**」⇒ **两处都读**。
 *  · `XF_INVALID_DATA` = **数据不变量被破坏**（`XfFatigue_Damage` / `XfFatigue_Life`）
 *    —— 曲线**不自洽**（如 `logN[]` 非严格递减 ⇒ S-N 曲线折返）⇒ 属**数据**问题
 *    （不是参数本身非法）⇒ ⇒ 故与 `XF_BAD_PARAM` 独立成码（`Core/Status.h` 的
 *    粒度判据）；**出参保持原值**。
 *  · 本表**不列 `XF_OK`**（失败矩阵只列失败码）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_FATIGUE_FATIGUE_H */
