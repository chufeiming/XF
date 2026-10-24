/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Analysis.h
 *  模块:   solver（L8 编排） / analysis（分析步序列与载荷渐变）
 *  职责:   XfAnalysis/XfStep 生命周期、步序列、载荷 ramp 律、步重启
 *          （`txt/XF/09_非线性与线性求解设计.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **步是一等实体而不是全局参数块**（ADR-1）：全局参数块无法实现步级
 *      并行、步级检查点、步级失败隔离。XF 的步带独立生命周期，失败后可回退
 *      到上一个已提交步，且该回退**不需要重跑整个分析**。
 *
 *      **ramp 做成闭集而不是函数指针族**：① λ 与 dλ/dτ 必须**解析可得**
 *      （惯性载荷项要用导数，隐式牛顿的收敛率证明也依赖它）；② 主路径
 *      （线性）无间接调用开销；③ 每种 ramp 的导数形式固定 ⇒ 能量类判据可做
 *      符号分析。代价是用户自定义历程要走表格（`XF_RAMP_TABLE`）而不是回调。
 *
 *      **终止与失败分两处表达**：步跑完（收敛/切割耗尽/工程终止）走
 *      `XfStepOutcome`；"模型非法"这类**再跑一次也是错的**情况才走状态码。
 *      两处并存不矛盾，分工见 `Core/Status.h` 文件头。
 *
 *      **ramp 因子由编排期求值后传入载荷层**：载荷层不认识步、不认识 ramp，
 *      只认识标量因子。保持这一层不认识"时间"是可测试性的关键。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/thread、mesh/data、
 *          field/data、solver/converge
 *  导出:   XfStepKind、XfRampKind、XfStepSpec、
 *          XfStepResult、XfAnalysisSpec、XfAnalysis_Create、XfAnalysis_AddStep、
 *          XfAnalysis_RunStep、XfAnalysis_AskStep、XfStep_AskSpec、XfStep_Restart、
 *          XfRamp_Eval、XfAnalysis_Destroy
 *  不变量: 步序号连续递增；λ(τ=0) = 0（`XF_RAMP_CONST` 除外）；
 *          步跑完必然给出 XfStepOutcome；已提交增量的结果在步终止后仍可读
 *  线程:   XfStep ctx-confined；XfAnalysis 的加步操作内部加锁
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *      2026-10-20  rev2  **失败矩阵块补列散文已承诺的码**（G15-PM001 批 1A ·
 *                        裁定 165 ①）：`XfAnalysis_Create` 行补 `XF_OOM`（散文
 *                        `:125` 已承诺「内存不足返回 XF_OOM」，矩阵漏列 ⇒ 调用方
 *                        无从知道会收到该码）⇒ 纯注释，ABI 快照不变。
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `233–241`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev4  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：
 *                    ① `XfAnalysis_Create` 的出参由 `XfAnalysis**` 改为
 *                       `XfAnalysis*`；② `XfAnalysis_AddStep` / ③ `XfAnalysis_AskStep`
 *                       的出参由 `XfStep**` 改为 `XfStep*` ⇒ **三处同批**（裁定 91
 *                       「同头多入口同批」）· 散文同步写清调用范式与**旧形态差别**
 *                       （**破坏性变更**；版本提升与 ABI 重基线由负责人办理）
 *                       · **接口/字段/枚举成员/宏零变化**。
 *============================================================================*/
#ifndef XF_SOLVER_CORE_ANALYSIS_H
#define XF_SOLVER_CORE_ANALYSIS_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Thread.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Solver/core/Convergence.h"

#ifdef __cplusplus
extern "C" {
#endif

// `XfAnalysis` 的类型声明在 XF/Core/Entity.h（L0 唯一登记点），此处不重复

// `XfStep` 的类型声明在 XF/Core/Entity.h（L0 唯一登记点），此处不重复

/// 分析步类型
typedef enum XfStepKind : int {
    XF_STEPKIND_STATIC      = 0,  ///< 静力（λ 驱动，无时间量）
    XF_STEPKIND_TRANSIENT   = 1,  ///< 瞬态（含隐式与显式；见 Transient.h）
    XF_STEPKIND_MODAL       = 2,  ///< 模态/屈曲/频响（见 Spectral.h）
    XF_STEPKIND_HEAT        = 3,  ///< 瞬态热（见 Heat.h）
    XF_STEPKIND_FLUID       = 4,  ///< 流体（见 Fluid.h）
    XF_STEPKIND_COUPLED     = 5,  ///< 多物理场耦合（见 Coupled.h）
    XF_STEPKIND_OPTIMIZE    = 6,  ///< 优化迭代（见 Optimization.h）
    XF_STEPKIND_FATIGUE     = 7   ///< 疲劳评估（见 Fatigue.h）
} XfStepKind;

/// 载荷随步内归一化时间 τ ∈ [0,1] 的渐变律（**闭集**）
typedef enum XfRampKind : int {
    XF_RAMP_CONST  = 0,  ///< λ(τ)=1（自重等恒定载荷）
    XF_RAMP_LINEAR = 1,  ///< λ(τ)=τ（**默认**；线性静力最常用）
    XF_RAMP_STEP   = 2,  ///< λ(τ)=1（τ>0）；冲击初值/预紧
    XF_RAMP_EXP    = 3,  ///< λ(τ)=exp(ατ)−1（按 α 归一；指数硬化预设）
    XF_RAMP_SIN    = 4,  ///< λ(τ)=sin(πτ/2)（缓启动，抑制起步冲击）
    XF_RAMP_SMOOTH = 5,  ///< λ(τ)=3τ²−2τ³（二阶时间导数连续）
    XF_RAMP_TABLE  = 6,  ///< 用户表线性插值（实测载荷历程）
    XF_RAMP_USER   = 7   ///< 宿主回调（**禁止在回调内分配**）
} XfRampKind;

/// 分析步规格（**版本化结构体**）
typedef struct XfStepSpec {
    int32_t       structSize;  ///< **首字段，必须 == sizeof(XfStepSpec)**
    XfStepKind    kind;        ///< 步类型
    XfRampKind    ramp;        ///< 载荷渐变律
    double        tauEnd;      ///< 步内终值（静力恒 1；瞬态为时间，SI s）
    int32_t       incInitial;  ///< 初始增分数（>0）
    int32_t       incMin;      ///< 最小增分数（<incInitial）
    int32_t       incMax;      ///< 最大增分数（>incInitial）
    int32_t       maxCutback;  ///< 最大切割次数（≥0）
    double        stepTime;    ///< 步绝对起始时间（SI s；首步为 0）
    const double* rampTable;   ///< ramp 表（(τ,λ) 对，长度 = 2×tablePairs）
    int32_t       tablePairs;  ///< 表对数（`XF_RAMP_TABLE` 必填；否则 0）
    int32_t       _pad0;       ///< 显式填充至 8 字节对齐
} XfStepSpec;

/// 单步运行结果
typedef struct XfStepResult {
    int32_t  outcome;        ///< XfStepOutcome 取值
    int32_t  stepId;         ///< 步序号
    int64_t  incCount;       ///< 已提交的增量数
    int64_t  cutbackTotal;   ///< 本步累计切割次数
    double   tau;            ///< 步内归一化时间（0..1）
    double   time;           ///< 绝对时间（SI s）
    int32_t  converged;      ///< 1 = 末增量已收敛并提交
    int32_t  _pad0;          ///< 显式填充至 8 字节对齐
} XfStepResult;

/// 分析规格（作业级）
typedef struct XfAnalysisSpec {
    int32_t          structSize;   ///< **首字段，== sizeof(XfAnalysisSpec)**
    XfMesh           mesh;         ///< 关联网格
    int32_t          domainNums;   ///< 并行域数（≥1）
    int32_t          stepReserve;  ///< 预留步数（仅影响首次分配块大小）
    int32_t          _pad0;        ///< 显式填充至 8 字节对齐
    XfParallelConfig parallel;     ///< 并行配置（域划分由它决定）
} XfAnalysisSpec;

/**
 * @brief 创建分析（**步序列的容器**）。[STABLE]
 * @param[in]  spec  分析规格（structSize 须等于 sizeof(XfAnalysisSpec)）。
 * @param[out] ana   出参分析句柄（**整数句柄族出参**：形参 `XfAnalysis*` 是
 *        「指向整数句柄的指针」）⇒ **调用方须声明句柄变量并传其地址**：
 *        `XfAnalysis ana = XF_HANDLE_NULL;`
 *        `XfAnalysis_Create(&spec, &ana);`
 *        ⚠ **与旧 `XfAnalysis**` 形态的差别**：旧形参是「指向指针的指针」⇒
 *        调用方须声明**指针变量** `XfAnalysis* p = &ana;` 再传 `&p`
 *        （双指针绕行）；改后直接传 `&ana` 即可 ⇒ 惯用写法终于编译得过
 *        （与 `XfField_Create` 等整数句柄族出参同形）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；内存不足返回 XF_OOM。
 * @note 分析句柄持有网格引用与全部步；任一步发生 fatal 后**整个分析不可信**，
 *       调用方须销毁重建（`Status.h` 的严重级语义）。
 *       ⚠ **出参形态**：`XfAnalysis` 是 `XfHandle`（`Core/Handle.h`
 *       的 64 位无符号整数）⇒ 本出参只写**句柄值**；句柄变量须**预先初始化
 *       为 `XF_HANDLE_NULL`**（失败不写出参 ⇒ 原值保持不变）。
 * @see XfAnalysis_Destroy()
 */
XfStatus XfAnalysis_Create(const XfAnalysisSpec* spec, XfAnalysis* ana);

/**
 * @brief 追加分析步。**[INTERNAL]**
 * @param[in] ana    分析句柄。
 * @param[in] spec   步规格（structSize 须等于 sizeof(XfStepSpec)）。
 * @param[out] step  出参步句柄（**只读视图**，随分析销毁而失效）。
 *        ⚠ **整数句柄族出参**：形参 `XfStep*` 是「指向整数句柄的指针」⇒
 *        **调用方须声明句柄变量并传其地址**：
 *        `XfStep step = XF_HANDLE_NULL;`
 *        `XfAnalysis_AddStep(ana, &spec, &step);`
 *        ⚠ **与旧 `XfStep**` 形态的差别**：旧形参是「指向指针的指针」⇒
 *        调用方须声明**指针变量** `XfStep* p = &step;` 再传 `&p`
 *        （双指针绕行）；改后直接传 `&step` 即可。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；选项组合非法（如已启用弧长又指定
 *         位移控制）返回 XF_BAD_PARAM；步时间不连续返回 XF_BAD_PARAM；步序号不连续
 *         或引用未定义步返回 XF_SOLVER_NO_STEP。
 * @note ⚠ **出参形态**：`XfStep` 是 `XfHandle`（`Core/Handle.h` 的
 *       64 位无符号整数）⇒ 本出参只写**句柄值**（**只读视图**的句柄，随
 *       分析销毁而失效）；句柄变量须**预先初始化为 `XF_HANDLE_NULL`**
 *       （失败不写出参 ⇒ 原值保持不变）。
 * @warning [INTERNAL]：宿主经"模型 → 步序列"的映射批量加步，不逐步手工调用。
 * @see XfStep_Restart()
 */
XfStatus XfAnalysis_AddStep(XfAnalysis* ana, const XfStepSpec* spec,
                            XfStep* step);

/**
 * @brief 运行单步（**返回合法的步进结果，不是不收敛错误**）。[STABLE]
 * @param[in]  ana    分析句柄。
 * @param[in]  step   步句柄。
 * @param[out] result 出参单步结果（**必填**，即使步不收敛也要写）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；模型非法（非数值原因）返回
 *         相应状态码；**数值不收敛不产生错误码**，只体现于 `result.outcome`。
 * @note `XF_STEP_TERM_MAXCUTBACK` / `TERM_MININC` / `TERM_TOLERANCE` 都是
 *       **合法终止**：已提交增量的结果全部保留可读，调用方自行决定是接受
 *       部分结果续跑还是报错终止。
 * @see XfStepOutcome
 */
XfStatus XfAnalysis_RunStep(XfAnalysis* ana, XfStep* step,
                            XfStepResult* result);

/**
 * @brief 按序号取步（**只读视图**）。[STABLE]
 * @param[in]  ana    分析句柄。
 * @param[in]  stepId 步序号（0 起）。
 * @param[out] step   出参步句柄（**只读视图**；**整数句柄族出参**：形参
 *        `XfStep*` 是「指向整数句柄的指针」）⇒ **调用方须声明句柄变量并
 *        传其地址**：`XfStep step = XF_HANDLE_NULL;`
 *        `XfAnalysis_AskStep(ana, stepId, &step);`
 *        ⚠ **与旧 `XfStep**` 形态的差别**：旧形参是「指向指针的指针」⇒
 *        调用方须声明**指针变量** `XfStep* p = &step;` 再传 `&p`
 *        （双指针绕行）；改后直接传 `&step` 即可。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；序号越界返回 XF_BAD_PARAM。
 * @note 步序号不连续返回 `XF_MESH_NOT_FOUND`（步不是网格实体，故复用该码的
 *       "实体不存在"语义；专用码 `XF_SOLVER_NO_STEP` **已追加**进 `Status.h`
 *       的 SOLVER 段）。
 *       ⚠ **出参形态与有效期**：`XfStep` 是 `XfHandle`
 *       （`Core/Handle.h` 的 64 位无符号整数）⇒ 本出参只写**句柄值**
 *       （**只读视图**的句柄，随分析销毁而失效）；句柄变量须**预先初始化
 *       为 `XF_HANDLE_NULL`**（失败不写出参 ⇒ 原值保持不变）。
 * @see XfAnalysis_AddStep()
 */
XfStatus XfAnalysis_AskStep(XfAnalysis* ana, int64_t stepId, XfStep* step);

/**
 * @brief 取步规格副本。**[INTERNAL]**
 * @param[in]  step 步句柄。
 * @param[out] spec 出参规格（值拷贝，调用方可自由改写副本）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 spec。
 * @note [INTERNAL]：求解编排内部取用；宿主经加步时的输入持有同一份数据。
 * @see XfAnalysis_AddStep()
 */
XfStatus XfStep_AskSpec(XfStep* step, XfStepSpec* spec);

/**
 * @brief 从指定增量重启步（**不收敛后的原生续算**）。[STABLE]
 * @param[in] step  步句柄。
 * @param[in] incId 起始增量号（0 = 从步首开始）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；增量号超出已提交范围返回
 *         XF_BAD_PARAM。
 * @note 这是 XF 相对 Abaqus 的差异点：后者需手工改输入文件重跑，本入口
 *       **原生长驻步内**并保留全部已提交结果。
 * @warning 重启**回滚**本增量之后的全部状态（材料历史、接触历史）——
 *          不回滚会让第二次尝试从脏状态继续，结果与首次不同。
 * @see XfAnalysis_RunStep()
 */
XfStatus XfStep_Restart(XfStep* step, int64_t incId);

/**
 * @brief 求 ramp 值与其导数（**解析可得，见文件头第二段**）。[STABLE]
 * @param[in]  spec 步规格。
 * @param[in]  tau  归一化时间（0..1；越界返回 XF_BAD_PARAM）。
 * @param[out] lam  出参载荷因子（0..1）。
 * @param[out] dlam 出参因子对 τ 的导数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；自定义回调返回非零
 *         状态码时原样透传且不写出参。
 * @note 用户回调路径（`XF_RAMP_USER`）时，`dlam` 可能为 0：宿主若不支持
 *       解析导数，该值代表"不可用"，求解编排据此退回有限差分。
 * @see XfRampKind
 */
XfStatus XfRamp_Eval(const XfStepSpec* spec, double tau, double* lam,
                     double* dlam);

/**
 * @brief 销毁分析（**连带全部步与步内状态**）。**[INTERNAL]**
 * @param[in] ana 分析句柄；NULL 为无操作。
 * @note 先于网格销毁：分析内部持有网格引用与步级状态池。
 * @see XfAnalysis_Create()
 */
void XfAnalysis_Destroy(XfAnalysis* ana);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                    失败状态码                                                               出参
 *   --------------------- ------------------------------------------------------------------- --------
 *   XfAnalysis_Create     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_OOM            保持原值
 *   XfAnalysis_AddStep    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_SOLVER_NO_STEP 保持原值
 *   XfAnalysis_RunStep    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfAnalysis_AskStep    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfStep_AskSpec        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfStep_Restart        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfRamp_Eval           XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   --------------------- ------------------------------------------------------------------- --------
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

#endif /* XF_SOLVER_CORE_ANALYSIS_H */
