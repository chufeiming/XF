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
 *      **网格相关性的诚实登记**：局部应变法对网格尺寸敏感（应变集中区的
 *      峰值随网格细化而升）。**当前** `XfFatigueResult` **无网格尺寸字段**
 *      ⇒ 本层**不**输出网格尺寸 ⇒ **调用方须自行记录**，否则"寿命随网格收敛
 *      到无穷大"的静默失效无人察觉（该矛盾已登记 ⇒ 裁定 139 ⑤ 的 G-11；
 *      结构扩展留待批 C 与循环历程输入**同批**处理）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data
 *  导出:   XfFatigueKind、XfMultiaxialMethod、XfMeanStressKind、XfFatigueConfig、
 *          XfFatigueResult、XfFatigueCurve、XfFatigue_Defaults、
 *          XfFatigue_RegisterCurve、XfFatigue_AskCurve、XfFatigue_Life、
 *          XfFatigue_CriticalPlane、XfFatigue_Damage
 *  不变量: 寿命结果为正有限；Miner 累积损伤单调不减且 ≤ 1 时判失效；
 *          临界平面搜索的角度步长固定（保证确定性）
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
 *                        与码文本一字未改**（本块 `224–231`）。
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
 *============================================================================*/
#ifndef XF_SOLVER_FATIGUE_H
#define XF_SOLVER_FATIGUE_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 疲劳评估类型
typedef enum XfFatigueKind {
    XF_FAT_SN       = 0,  ///< 名义应力 S-N（光滑件；**默认**）
    XF_FAT_EPSN     = 1,  ///< 局部应变 ε-N（缺口/焊趾）
    XF_FAT_WELD     = 2,  ///< 焊接接头（名义 + 热点应力修正）
    XF_FAT_CRITICAL = 3,  ///< 临界平面（多轴疲劳裂纹起始）
    XF_FAT_CRACK    = 4,  ///< 裂纹扩展（Paris 律；需初始裂纹与几何）
    XF_FAT_TMF      = 5   ///< 热机械疲劳（含温度-时间匹配）
} XfFatigueKind;

/// 多轴处理方法
typedef enum XfMultiaxialMethod {
    XF_MPFA_EQUIV_STRESS = 0,  ///< 等效应力（快；焊接区不可靠）
    XF_MPFA_CRITICAL_PLANE = 1, ///< 临界平面（**默认**；方向相关问题必需）
    XF_MPFA_TENSOR      = 2,  ///< 张量准则（Walker/椭圆；成本最高）
    XF_MPFA_USER        = 3   ///< 用户准则（回调）
} XfMultiaxialMethod;

/// 平均应力修正
typedef enum XfMeanStressKind {
    XF_MEAN_NONE       = 0,  ///< 不修正
    XF_MEAN_MORROW     = 1,  ///< Morrow（塑性修正；常用）
    XF_MEAN_SMITH      = 2,  ///< Smith-Watson-Topper（应变寿命适用）
    XF_MEAN_GOODMAN    = 3,  ///< Goodman（脆性材料/焊接）
    XF_MEAN_USER       = 4   ///< 用户修正（回调）
} XfMeanStressKind;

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
} XfFatigueCurve;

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
    int32_t  status;        ///< XfStatus 值
    int32_t  kind;          ///< XfFatigueKind 取值（复述）
    int32_t  criticalFound; ///< 1 = 找到控制平面/热点
    int32_t  _pad0;         ///< 显式填充至 8 字节对齐
    double   lifeMin;       ///< 最小寿命（循环数；模型内最小值）
    double   lifeAtMax;     ///< 最大位置寿命（循环数）
    double   damage;        ///< Miner 累积损伤（≤1 判失效）
    double   safetyUsed;    ///< 实际使用的安全系数
    double   planeAngle;    ///< 临界平面法向与主应力方向夹角（rad）
    int64_t  hotElemId;     ///< 控制热点单元号（−1 = 无）
} XfFatigueResult;

/**
 * @brief 填充疲劳配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfFatigueConfig)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取名义 S-N + **临界平面** + 不修正平均应力 + 36 个角度步。
 *       临界平面是默认而非等效应力：等效应力在焊接区（占工业疲劳问题的大头）
 *       的误差可达数倍。
 * @see XfFatigue_Life()
 */
XfStatus XfFatigue_Defaults(XfFatigueConfig* cfg);

/**
 * @brief 注册材料疲劳曲线（进程级，一次性）。[STABLE]
 * @param[in] name 曲线名（稳定 ASCII 串，恒非 NULL，不释放；进结果元数据）。
 * @param[in] curve 曲线数据（structSize 须等于 sizeof(XfFatigueCurve)；
 *                  **内部拷贝**，不持有指针）。
 * @return XF_OK；参数非法或数据点非升序返回 XF_BAD_PARAM；同名重复注册返回
 *         XF_BAD_PARAM。
 * @note **必须内部拷贝**：曲线数据来自宿主（可能是模型文件解析出的临时缓冲），
 *       持有指针会在宿主释放后变成悬空引用。
 * @note **规范路径是 `Solver/FatigueCurve.h` 的 `XfFatigueCurve_Register`**（分析级
 *       归属 · 曲线随分析存活与释放）；本入口**保留仅供 ABI 兼容**（进程级 · 无注销
 *       入口 · 不随分析释放）⇒ **新代码不得**用它登记将要参与分析的曲线。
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
 * @param[in]  ctx        疲劳上下文（含循环历程与应力场序列）。
 * @param[in]  cfg        疲劳配置。
 * @param[in]  curveName  材料曲线名。
 * @param[out] result     出参结果（**必填**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 result；曲线未注册返回
 *         XF_NOT_IMPLEMENTED（MILD）；评估不收敛返回 XF_MATH_NO_CONVERGE。
 * @note 输入必须是**循环历程**（经雨流计数），不是单次峰值——见文件头第一段。
 * @warning **网格尺寸当前不在结果元数据里**：`XfFatigueResult` **无网格尺寸
 *          字段** ⇒ 调用方须**自行记录**网格尺寸，否则"寿命随网格收敛到
 *          无穷大"的静默失效无人察觉（该矛盾已登记 ⇒ 裁定 139 ⑤ 的 G-11）。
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
 *         XF_BAD_PARAM。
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
 *   ----------------------- -------------------------------------------------------------------- ------
 *   XfFatigue_Defaults      XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                    保持原值
 *   XfFatigue_RegisterCurve XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                    保持原值
 *   XfFatigue_AskCurve      XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                    保持原值
 *   XfFatigue_Life          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MATH_NO_CONVERGE              保持原值
 *   XfFatigue_CriticalPlane XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                    保持原值
 *   XfFatigue_Damage        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MATH_DOMAIN / XF_INVALID_DATA 保持原值
 *   ----------------------- -------------------------------------------------------------------- ------
 *
 *  共同纪律（对全表成立）：
 *  · **码列口径** = 本头各入口 `@return` 散文**明文承诺**的失败码，**并**补
 *    `XF_NOT_IMPLEMENTED` —— 本层 6 个入口中**3 个已真实实现**
 *    （`XfFatigue_Defaults` / `XfFatigue_Damage` / `XfFatigue_CriticalPlane` ⇒
 *    `src/Solver/Fatigue/Fatigue.cpp`），**3 个仍是生成桩**
 *    （`XfFatigue_RegisterCurve` / `XfFatigue_AskCurve` / `XfFatigue_Life` ⇒
 *    `src/Solver/Fatigue/Stub.cpp` 恒返该码）⇒ 桩换真实实现后若不列该码，
 *    头与实现就会失同步 ⇒ 每行**一律**列它（裁定 156 ⑥）。
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）；
 *    「保持原值」是项目总则的复述，不是本层新增的契约（裁定 157 ③）。
 *  · `XF_BAD_PARAM` = **参数本身非法**（空指针、`structSize` 不符、越界枚举、
 *    数据点非升序、时程步数不足、同名重复注册）。
 *  · `XF_NOT_IMPLEMENTED` = 曲线未注册（MILD，可换曲线重试）或**该能力尚未落地**。
 *  · `XF_MATH_NO_CONVERGE` = 寿命评估**不收敛**（`XfFatigue_Life`）—— 数值结果，
 *    不是内核失败；调用方的动作是放松判据/换模型，不是重建 Analysis。
 *  · `XF_MATH_DOMAIN` = **曲线外推**（`XfFatigue_Damage`）—— **不是错误**：外推段
 *    本就不该用，需换曲线；它与 `XF_BAD_PARAM` 的调用方动作不同（换曲线 vs 改
 *    参数本身），故独立成码（`Core/Status.h` 的粒度判据）。
 *  · `XF_INVALID_DATA` = **数据不变量被破坏**（`XfFatigue_Damage`）—— 曲线
 *    **不自洽**（如 `logN[]` 非严格递减 ⇒ S-N 曲线折返）⇒ 属**数据**问题
 *    （不是参数本身非法）⇒ 故与 `XF_BAD_PARAM` 独立成码（`Core/Status.h` 的
 *    粒度判据）；**出参保持原值**。
 *  · 本表**不列 `XF_OK`**（失败矩阵只列失败码）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_FATIGUE_H */