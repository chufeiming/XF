/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Spectral.h
 *  模块:   solver（L8 编排） / spectral（模态·屈曲·频响与谱分析）
 *  职责:   模态求解、屈曲特征值、谐/瞬态/随机频响与谱结果约定
 *          （`txt/XF/04_线性代数与稀疏求解设计.md §8`、`txt/XF/15_后处理与结果模型设计.md`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **模态是"部分特征值 + 对应特征向量"，不是全谱**：工业模态分析关心
 *      低阶，自研 Lanczos/Arnoldi 的默认目标就是前 N 阶。全谱求解在三维
 *      上是 O(n²) 的输出量，而 99% 的分析用不到高频段。
 *
 *      **质量归一化口径必须显式**：归一方式不同的两组振型之间不可比较，
 *      而"参与因子"又依赖归一方式。故归一口径进配置且进结果元数据。
 *
 *      **屈曲用同一套特征求解器但不同问题**：线性屈曲特征值问题
 *      `(K + λK_G)φ = 0` 的谱**不是** K⁻¹K_G 的全部谱，只在正定 K 下才
 *      等价于其最大特征值——这个前提必须在契约里写死。
 *
 *      **模态结果占用大内存**：百万自由度 100 阶振型约 1.6 GB。故本层按
 *      阶数分批求、按批写出，而不是先全求再统一存。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data、
 *          linalg/sparse
 *  导出:   XfSpectralKind、XfMassNorm、XfModalConfig、XfModalMode、
 *          XfSpectralReport、XfSpectral_Defaults、XfSpectral_Solve、
 *          XfSpectral_AskReport、XfSpectral_TakeMode、XfSpectral_FreqResponse
 *  不变量: 振型按质量矩阵正交（质量归一化后 ∫φᵢφⱼρ=δij）；特征值按升序输出；
 *          屈曲特征值为正才有物理意义（负值 = 机构/约束不足）
 *  线程:   求解上下文 ctx-confined；已取出的振型为只读视图
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *      2026-10-20  rev2  **失败矩阵块补列散文已承诺的码**（G15-PM001 批 1A ·
 *                        裁定 165 ①③）：`XfSpectral_Solve` 行补
 *                        `XF_LINALG_SINGULAR` 与 `XF_LINALG_NO_CONVERGE`（散文
 *                        `:129` 已承诺「质量矩阵缺秩」/「迭代未达容差」两码，矩阵
 *                        漏列 ⇒ 调用方无从知道会收到该码）⇒ 纯注释，ABI 快照不变。
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `186–193`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev4  **散文补正：fault 通道 + 双通道口径 + 诚实边界**（D-10 裁定 78 的
 *                        D9/D10 · 3′ 子项② 的**第 2 族** · `L8-FAM-SPECTRAL-VERDICT`）：
 *                        ① `XfSpectral_Solve` 的 `@note` 补 **fault 通道**说明（收敛写
 *                           `XF_STEP_CONVERGED` 且故障为空；不收敛写非 CONVERGED 判定 +
 *                           `code != XF_CONV_F_NONE` 的结构化故障 ⇒ 调用方用
 *                           `XfSolver_AskVerdict` 读回 ⇒ **判定与故障成对解读**）——**只
 *                           提通道，不提族私有状态**（裁定 78 的 D10）；② 补**双通道**口径
 *                           （迭代未达容差**既**返回 LINALG 段的状态码**又**写 ctx 故障槽
 *                           ⇒ 两通道并存、互不替代 ⇒ **该码不撤**）；③ 补**诚实边界**：
 *                           本族当前**不求解特征值** ⇒ 报告里的 `modeNums` / `iterTotal`
 *                           恒 0、`freqLoFound` / `freqHiFound` 恒 −1 ⇒ **该报告是「分析计
 *                           划」的自述，不得当「模态已求得」的判据**（否则会得到假绿）；
 *                           ④ 各入口的 `@return` 与矩阵行**逐条对齐**（`TakeMode` /
 *                           `FreqResponse` 补 `XF_NOT_IMPLEMENTED`；散文只承诺矩阵已列的
 *                           码 ⇒ 不产生 PM001）。
 *                        ⚠ **纯散文**：接口/字段/枚举成员/宏**一字未动** ⇒ ABI 快照零变化。
 *============================================================================*/
#ifndef XF_SOLVER_PHYSICS_SPECTRAL_H
#define XF_SOLVER_PHYSICS_SPECTRAL_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 谱分析类型
typedef enum XfSpectralKind : int {
    XF_SPEC_MODAL       = 0,  ///< 模态（无阻尼/比例阻尼；**默认**）
    XF_SPEC_BUCKLING    = 1,  ///< 线性屈曲（特征屈曲因子）
    XF_SPEC_HARMONIC    = 2,  ///< 谐响应（单频或扫频）
    XF_SPEC_TRANSIENT_R = 3,  ///< 瞬态响应（模态叠加；须给阻尼与时间历程）
    XF_SPEC_RANDOM      = 4   ///< 随机振动（功率谱密度输入 → 均方响应）
} XfSpectralKind;

/// 振型质量归一化口径
typedef enum XfMassNorm : int {
    XF_MASSNORM_MASS   = 0,  ///< 质量归一（**默认**；参与因子有物理量纲意义）
    XF_MASSNORM_UNIT   = 1,  ///< 单位归一（最大分量 = 1；便于对比形状）
    XF_MASSNORM_STIFF  = 2   ///< 刚度归一（φᵀKφ = 1；模态应力能量归一）
} XfMassNorm;

/// 谱分析配置
typedef struct XfModalConfig {
    int32_t        structSize;   ///< **首字段，必须 == sizeof(XfModalConfig)**
    XfSpectralKind kind;         ///< 分析类型
    XfMassNorm     norm;         ///< 质量归一化口径
    int32_t        modeNums;     ///< 求解阶数（≥1；分批求解以控内存）
    int32_t        batchSize;    ///< 每批阶数（0 = 全部一次性；内存大时必设）
    double         shiftFreq;    ///< 移位频率（Hz；Shift-Invert 用）
    double         freqLo;       ///< 扫频下界（Hz）
    double         freqHi;       ///< 扫频上界（Hz）
    int32_t        freqPts;      ///< 扫频点数
    double         zetaRatio;    ///< 阻尼比（–；模态/频响用）
    double         loadScale;   ///< 动力载荷幅值标度
    int32_t        _pad0;        ///< 显式填充至 8 字节对齐
    const XfSolverOpts* linalgOpts; ///< 线性求解选项（可空 ⇒ 内核默认）
} XfModalConfig;

/// 单阶振型（**只读视图**）
typedef struct XfModalMode {
    int32_t  modeId;      ///< 阶号（0 起）
    double   freq;        ///< 圆频率（rad/s）
    double   freqHz;      ///< 频率（Hz）
    double   dampRatio;   ///< 阻尼比（–；模态求解给出估计值）
    double   mass;        ///< 广义质量（SI kg；单位归一时为 1）
    double   participation[3]; ///< 方向参与因子（[3]，按质量归一口径）
    const XfField* shape; ///< 振型场（**只读**，随求解上下文销毁而失效）
} XfModalMode;

/// 谱分析报告
typedef struct XfSpectralReport {
    int32_t  status;       ///< XfStatus 值
    int32_t  kind;         ///< XfSpectralKind 取值（复述，便于报告自足）
    int32_t  modeNums;     ///< 实际求得的阶数
    int32_t  iterTotal;    ///< 总迭代次数
    int32_t  fallback;     ///< 1 = 曾降级（直解→迭代）
    int64_t  factorBytes;  ///< 分解因子占用字节
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
    double   freqLoFound;  ///< 最低频率（Hz；-1 = 未求得）
    double   freqHiFound;  ///< 最高频率（Hz；-1 = 未求得）
} XfSpectralReport;

/**
 * @brief 填充谱分析配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfModalConfig)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取模态 + 质量归一 + 10 阶 + 10 阶一批。**分批不是默认成 0**：
 *       百万自由度一次性求 100 阶的峰值内存约 1.6 GB，批量是可调的代价。
 * @note **频带不由本族设默认**：频响/随机类的 `freqLo` / `freqHi` / `freqPts`
 *       默认全为空 ⇒ 该两类**必须由宿主给频带与采样点数**，否则求解入口按
 *       参数非法（XF_BAD_PARAM）拒收。
 * @see XfSpectral_Solve()
 */
XfStatus XfSpectral_Defaults(XfModalConfig* cfg);

/**
 * @brief 执行谱分析（模态/屈曲/频响的统一入口）。[STABLE]
 * @param[in]  ctx    求解上下文（**含质量矩阵与边界约束**）。
 * @param[in]  cfg    谱分析配置。
 * @param[out] report 出参报告（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；本族的私有工作面尚未就绪返回
 *         XF_NOT_IMPLEMENTED（MILD）；质量矩阵缺秩（约束不足）返回
 *         `XF_LINALG_SINGULAR`；迭代未达容差返回 `XF_LINALG_NO_CONVERGE`。
 * @note **fault 通道**：本族**每次返回 `XF_OK` 都写一次步进判定**进 ctx 的
 *       故障槽（`Solver/Fault.h`）：收敛写 `XF_STEP_CONVERGED` 且**故障为空**；
 *       迭代未达容差时写**非 CONVERGED** 判定 + `code != XF_CONV_F_NONE` 的
 *       结构化故障 ⇒ 调用方用 `XfSolver_AskVerdict` 读回（**判定与故障成对
 *       解读**）⇒ 「没算完」由**这一对出参**表达（状态码那一侧见下一条的
 *       **双通道**口径）。
 * @note **双通道（LINALG 段码与 fault 通道并存）**：迭代未达容差时**既**返回
 *       状态码 `XF_LINALG_NO_CONVERGE`（**LINALG 段** = 「Krylov/AMG 迭代未达
 *       容差」⇒ **段语义正确** ⇒ 该码**保留**，与 fault 通道**并存、互不替
 *       代**）**又**写 ctx 故障槽 ⇒ 调用方可任选其一（或两者对读）判别「没
 *       算完」⇒ **两条通道**都在 ⇒ 少一条就断链。
 * @warning 屈曲分析要求刚度矩阵**正定**：零或负刚度会使特征值失去意义，
 *          此时返回奇异而不是继续算。
 * @warning **诚实边界**：本族当前**不求解特征值**（公共面尚无矩阵取值通道 ⇒
 *          无质量矩阵可代入）⇒ 报告里的 `modeNums` 恒 **0**、`iterTotal` 恒
 *          **0**、`freqLoFound` / `freqHiFound` 恒 **−1**（**未求得**）⇒ **该
 *          报告是「分析计划」的自述，不是「模态已求得」的判据**（拿它当判据
 *          会得到「算完了」的假绿）⇒ 本入口的判定只表示**本族判据**（迭代预
 *          算可行性）是否满足。
 * @see XfSpectral_TakeMode()
 */
XfStatus XfSpectral_Solve(void* ctx, const XfModalConfig* cfg,
                          XfSpectralReport* report);

/**
 * @brief 取谱分析报告。**[INTERNAL]**
 * @param[in]  ctx    求解上下文。
 * @param[out] report 出参报告（值拷贝）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；尚未分析返回 XF_NOT_IMPLEMENTED
 *         （MILD）且不写 report。
 * @note **失败保持出参原值**（`00 篇 §1.3`）：本入口自身失败（参数非法 / 尚
 *       未分析）时**不写** report。
 * @note **末次报告的口径**：求解失败（迭代未达容差）时本入口返回的**末次报
 *       告**，其 `status` 复述该次的状态码 ⇒ 调用方可据此分辨「没算完」与
 *       「算完了」。
 * @warning **本族当前不求解特征值** ⇒ 报告里的 `modeNums` 恒 0、`iterTotal`
 *          恒 0、`freqLoFound` / `freqHiFound` 恒 −1（未求得）⇒ **该报告是
 *          「分析计划」的自述，不得当「模态已求得」的判据**。
 * @see XfSpectral_Solve()
 */
XfStatus XfSpectral_AskReport(void* ctx, XfSpectralReport* report);

/**
 * @brief 取单阶振型（**值拷贝**，调用方持有独立数据）。[STABLE]
 * @param[in]  ctx   求解上下文。
 * @param[in]  modeId 阶号（0 起）。
 * @param[out] mode  出参振型（含 `shape` 场的只读指针）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；阶号越界返回 XF_BAD_PARAM；
 *         **本族当前不求解特征值**（无振型可取）返回 XF_NOT_IMPLEMENTED
 *         （MILD）且不写 mode。
 * @note `mode->shape` 是**内核内部只读视图**：不分配、不拷贝，零成本；
 *       随上下文销毁失效。调用方禁止改写。
 * @warning 若上下文被销毁而视图仍被持有，读到的是悬空指针——这是零拷贝视图
 *          的固有代价，由门禁与单测（释放后再读即崩）看守。
 * @warning **本族当前不求解特征值** ⇒ 振型缓冲尚未建立 ⇒ 本入口**恒返未实
 *          现**（MILD）且**不写出参**（绝不返回零值冒充振型）。
 * @see XfSpectral_Solve()
 */
XfStatus XfSpectral_TakeMode(void* ctx, int32_t modeId, XfModalMode* mode);

/**
 * @brief 频响/扫频求解（**薄封装：设置激励后复用谱求解**）。[STABLE]
 * @param[in]  ctx      求解上下文。
 * @param[in]  cfg      谱分析配置（`kind` 须为频响类）。
 * @param[in]  loadFreq 动力载荷场（与求解自由度等长）。
 * @param[out] respVec  出参响应（长度 = freqPts × 3；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；配置类型不匹配返回 XF_BAD_PARAM；
 *         **本族当前不求解**（无频响可给）返回 XF_NOT_IMPLEMENTED（MILD）
 *         且不写 respVec。
 * @note 幅值/相位口径（实部虚部、单位、与输入标度的关系）进结果元数据，
 *       见 `Post/Result.h`；本函数只保证"与配置口径一致"。
 * @warning **本族当前不求解特征值** ⇒ 无振型可叠加 ⇒ 本入口**恒返未实现**
 *          （MILD）且**不写出参**（绝不返回零值冒充响应）。
 * @see XfModalConfig
 */
XfStatus XfSpectral_FreqResponse(void* ctx, const XfModalConfig* cfg,
                                 XfField loadFreq, double* respVec);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                         失败状态码                                                                出参
 *   -------------------------- -------------------------------------------------------------------- --------
 *   XfSpectral_Defaults        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   XfSpectral_Solve           XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_LINALG_SINGULAR 保持原值
 *                              XF_LINALG_NO_CONVERGE
 *   XfSpectral_AskReport       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   XfSpectral_TakeMode        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   XfSpectral_FreqResponse    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   -------------------------- -------------------------------------------------------------------- --------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上"算不出来"**按段语义分三类**（D-10 裁定 165④）：**MATH 段**码 = 「算不动」
 *     类（L1 数学用法）；**LINALG 段**码 = 「迭代未达容差」类（**任何编排层可用** ——
 *     本表的 `XF_LINALG_NO_CONVERGE` 即属此类）；**SOLVER 段**码 = **制度性留空**
 *     （数值结果走 XfStepOutcome + XfConvergeFault，`09 篇 §7`）⇒ 本表的码一律表达
 *     "内核没把活干完"。
 *   · **双通道**（本族的特别口径，裁定 73① / 裁定 78 的 D9）：迭代未达容差**既**返
 *     回 LINALG 段的状态码 `XF_LINALG_NO_CONVERGE`**又**写 ctx 的故障槽（步进判
 *     定 + 结构化故障）⇒ 两条通道**并存、互不替代** ⇒ 调用方可任选其一（或两者
 *     对读）判别「没算完」⇒ **该码不撤**（它与「撤 6 处承诺」那 6 处**不同类**：
 *     那 6 处承诺的是 MATH 段的 `XF_MATH_NO_CONVERGE` ⇒ 用错段）。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_PHYSICS_SPECTRAL_H */