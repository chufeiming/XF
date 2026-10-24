/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Fluid.h
 *  模块:   solver（L8 编排） / fluid（有限体积与压力-速度耦合）
 *  职责:   FVM 控制体离散、SIMPLE/SIMPLEC/PISO、湍流模型注册、多相与组分
 *          （`txt/XF/11_热传导与流体求解设计.md §4 §5 §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **压力-速度耦合是分离式而不是全隐式的原因**：全隐式把速度方程里的
 *      对流项也隐式化，矩阵不再是块三角，全域直解的代价上升一个量级而
 *      稳健性收益有限。分离式（SIMPLE 系）的代价是**每步内部迭代**，收益是
 *      每步的主求解是三角结构（可高效求解）。
 *
 *      **PISO 是 SIMPLEC 在涡量修正后的形式**：它对**同一时刻的压力场**做
 *      多级修正（修正动量源项），在瞬态与强曲率流动中显著减少伪振荡。代价
 *      是每级修正都要重新插值源项，内存带宽敏感。
 *
 *      **湍流模型注册而不是内置分支**：模型族（标准 k-ε、RNG k-ε、k-ω
 *      SST、LES、层流）通过注册表扩展，内层不认具体模型名。新增模型不改
 *      求解编排，与单元族/本构同一套"组件化即架构"。
 *
 *      **组分输运必须带上扩散与源项**：只做对流的"组分求解"在边界层里完全
 *      错，而组分结果（浓度/反应率）恰恰是对流-扩散竞争最激烈的地方。
 *
 *      **⚠ 本族的落地范围与诚实边界**（D-10 裁定 108；细则见 `XfFluid_Solve`
 *      的 `@note` 与 `src/Solver/Fluid/Fluid.cpp`）：① **两个「步数」不是同一
 *      个**（`steps` = 增量数 · `cfg->outerIter` = 族内外迭代轮数）；② **控制体
 *      归族私有状态**（宿主不持有 · 统计走 `XfFluid_AskResidual`）；③ **无场/网
 *      格/矩阵通道 ⇒ 流体方程不被求解** ⇒ 判据只能是**迭代预算可行性**类（**不
 *      是**残差判据）；④ **不收敛 ⇒ 返 `XF_OK` + 写判定与故障**（单通道）；⑤
 *      **本批实测不可达的分支**：注册表容量溢出（可注册族只有 7 个 < 容量 16）
 *      ·「稳态跑到收敛」（`steps = 0` 无诚实来源）· 控制体几何（无网格通道）
 *      · 质量/能量残差（不可算 ⇒ 报 0 ⇒ **不是**「测得为 0」）。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data、
 *          linalg/sparse
 *  导出:   XfFluidModel、XfPressureCoupling、XfTurbulenceKind、XfMultiphaseKind、
 *          XfFvConfig、XfFvCell、XfTurbulenceVtable、XfFluid_RegisterTurbulence、
 *          XfFluid_AskTurbulence、XfFluid_Defaults、XfFluid_BuildCells、
 *          XfFluid_Solve、XfFluid_AskResidual
 *  不变量: 每个控制体体积 > 0；面通量成对守恒；每次返回 XF_OK 必写一次判定；
 *          收敛 ⇒ 故障为空；不收敛 ⇒ 故障类别非「无」
 *  线程:   求解上下文 ctx-confined；湍流 vtable immutable（注册是**进程级、
 *          一次性**动作 ⇒ 须在多线程求解开始前完成）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `218–225`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev3  **散文补正 + 失败矩阵块重排**（D-10 裁定 108 · 3′ 子项②
 *                        的**第 4 族**：Fluid 族真实化）：① **两个「步数」写清**（裁定
 *                        108 ①）：`steps` = 增量数（编排路径恒 1）· `cfg->outerIter` =
 *                        族内外迭代轮数 ⇒ 二者**不是同一个「步数」**；② **控制体归属
 *                        写清**（裁定 108 ②）：归族私有状态 · 宿主不持有 · 统计走
 *                        `XfFluid_AskResidual` ⇒ **不新增公共面**；③ **诚实边界入头**：
 *                        本族**无场/网格/矩阵通道** ⇒ 流体方程**不被求解** ⇒ 收敛判据
 *                        只能是「**迭代预算可行性**」类（**不是**残差判据）⇒ **不冒充**
 *                        物理判据；④ **单通道**（与 `Transient`/`Heat` 同形）：不收敛 ⇒
 *                        返 `XF_OK` + 写判定与故障 ⇒ **同批撤**旧散文「外迭代超限返
 *                        `XF_MATH_NO_CONVERGE`」的承诺（L1 的 MATH 段码在本层**用错
 *                        段**，且编排层无从翻译 ⇒ 族层必须先把它翻译掉）；⑤ **失败矩
 *                        阵块逐行对齐**（6 行的码集合与各入口 `@return` 散文**逐条**
 *                        对齐 ⇒ PM001 = 0）：`XfFluid_BuildCells` 的 `XF_MESH_DEGENERATE`
 *                        承诺**退役**（无网格 ⇒ 退化控制体不可检）· `XfFluid_Solve` 的
 *                        `XF_MATH_NO_CONVERGE` 行**退役**（改为判定 + 故障通道）⇒ 码列
 *                        起点（@34）与出参单元格起点（@100）逐行保持（`tools/matrix_geom.py`
 *                        0 违规）。
 *                        ⚠ **纯散文 / 纯空白**：公共面既有 ABI 条目（字段 / 枚举成员
 *                        / 宏 / 签名）**一字未动** ⇒ `tools/abi.py --check` 快照零漂移。
 *============================================================================*/
#ifndef XF_SOLVER_PHYSICS_FLUID_H
#define XF_SOLVER_PHYSICS_FLUID_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 流体可压缩性
typedef enum XfFluidModel : int {
    XF_FLUID_INCOMPRESSIBLE = 0,  ///< 不可压（**默认**；密度常数）
    XF_FLUID_WEAK_COMPRESS = 1,  ///< 弱可压（低马赫，密度随压力线性）
    XF_FLUID_COMPRESSIBLE   = 2  ///< 可压（理想气体 + 温度耦合）
} XfFluidModel;

/// 压力-速度耦合算法
typedef enum XfPressureCoupling : int {
    XF_PC_SIMPLE   = 0,  ///< SIMPLE（原始；需较多迭代）
    XF_PC_SIMPLEC  = 1,  ///< SIMPLEC（**默认**；压力-速度耦合改进）
    XF_PC_PISO     = 2,  ///< PISO（涡量修正；瞬态与强曲率首选）
    XF_PC_ROSSI   = 3   ///< 旋流压力修正（旋转域专用）
} XfPressureCoupling;

/// 湍流模型族（**注册表键**）
typedef enum XfTurbulenceKind : int {
    XF_TURB_LAMINAR = 0,  ///< 层流（基准与校核用）
    XF_TURB_STD_KE  = 1,  ///< 标准 k-ε（自由流强，工程默认）
    XF_TURB_RNG_KE  = 2,  ///< 重整化群 k-ε（近壁与旋转流更好）
    XF_TURB_KW_SST  = 3,  ///< k-ω SST（边界层与分离预测好）
    XF_TURB_KW      = 4,  ///< k-ω（近壁好，自由流差）
    XF_TURB_LES     = 5,  ///< 大涡模拟（需网格尺度模型，高成本）
    XF_TURB_USER    = 6   ///< 用户湍流模型（vtable 回调）
} XfTurbulenceKind;

/// 多相流形式
typedef enum XfMultiphaseKind : int {
    XF_MP_SINGLE       = 0,  ///< 单相（**默认**）
    XF_MP_VOF          = 1,  ///< 流体体积分数（界面捕获式多相）
    XF_MP_MIXED        = 2,  ///< 混合多相（均相模型）
    XF_MP_EULERIAN     = 3,  ///< 欧拉多相（相间滑移速度方程）
    XF_MP_DPM          = 4   ///< 离散相/拉格朗日颗粒（见 `10 篇`）
} XfMultiphaseKind;

/// 有限体积控制体（**SoA 视角的单元几何**，与网格单元一一对应）
typedef struct XfFvCell {
    double  vol;          ///< 控制体体积（SI m³）
    double  centroid[3];  ///< 形心（SI m）
    double  normal[3];    ///< 外法向（体单元恒 0）
    double  faceArea;     ///< 主控面面积（SI m²；体单元恒 0）
    double  gradMag;      ///< 梯度幅值（用于梯度重构；体单元恒 0）
    int32_t cellType;     ///< 单元族（`XfElemType` 取值）
    int32_t neighbors;    ///< 邻接控制体个数（面单元为 1）
    int64_t adj[6];       ///< 邻接控制体号（最多 6；**升序**）
} XfFvCell;

/// 湍流模型能力表（**ABI：只在末尾追加**，同 `Elem/ElemKernel.h`）
typedef struct XfTurbulenceVtable {
    int32_t     structSize;  ///< **首字段，== sizeof(XfTurbulenceVtable)**
    XfTurbulenceKind kind;   ///< 模型族（注册表键）
    int32_t     nEq;         ///< 输运方程数（k-ε 为 2；层流为 0）
    int32_t     eddyVisc;    ///< 1 = 输出涡黏
    int32_t     nearWall;    ///< 1 = 近壁解析（壁函数或全解析）
    void*       ctx;         ///< 系数常量（模型专属，只读）
} XfTurbulenceVtable;

/// 流体配置
typedef struct XfFvConfig {
    int32_t           structSize;   ///< **首字段，必须 == sizeof(XfFvConfig)**
    XfFluidModel      model;        ///< 可压缩性
    XfPressureCoupling coupling;    ///< 压力-速度耦合算法
    XfTurbulenceKind  turb;         ///< 湍流模型族
    XfMultiphaseKind  multiphase;   ///< 多相形式
    int32_t           compNums;     ///< 组分数（≥1；每组分一套输运方程）
    int32_t           energyOn;     ///< 1 = 解能量方程（可压/浮力必需）
    int32_t           gravOn;       ///< 1 = 计重力
    double            density;      ///< 密度（SI kg/m³；不可压常数）
    double            bulkModul;    ///< 体积模量（SI Pa；弱可压用）
    double            gravity[3];   ///< 重力加速度（SI m/s²）
    double            relaxU;       ///< 动量松弛因子（默认 0.7）
    double            relaxP;       ///< 压力松弛因子（默认 0.3）
    int32_t            isoNums;     ///< 压力级数（PISO 源项修正级数）
    int32_t            outerIter;   ///< 外迭代上限
    int32_t            _pad0;       ///< 显式填充至 8 字节对齐
    const XfSolverOpts* linalgOpts; ///< 线性求解选项（可空 ⇒ 内核默认）
} XfFvConfig;

/**
 * @brief 注册湍流模型（进程级，一次性）。[STABLE]
 * @param[in] vt 湍流模型能力表（structSize 须等于 sizeof(XfTurbulenceVtable)）。
 * @return XF_OK；参数非法（空指针 / 版本化尺寸不符 / 模型族越界 / 输运方程数
 *         与模型族不符 / 开关值非 0-1 / 同族重复注册）返回 XF_BAD_PARAM；注册表
 *         容量溢出返回 XF_OVERFLOW。
 * @note 层流模型的 `nEq` 必为 0，否则模型注册成功却不产生任何方程——
 *       这种"注册了但不做事"的槽位是死选项的典型形态。
 * @note **注册是进程级的一次性动作** ⇒ 须在多线程求解**开始前**完成（注册与
 *       查询不是线程安全的）；注册表**定长**（不分配）⇒ 容量用尽返
 *       `XF_OVERFLOW`。
 * @warning ⚠ **诚实边界**：`XF_OVERFLOW`（注册表容量溢出）本批**实测不可达** ——
 *          可注册的模型族只有 7 个（`XfTurbulenceKind` 的枚举成员）< 注册表容量
 *          16 ⇒ 该码是**前瞻性**的（容量随用户模型族扩展后才可能触发）⇒ 单测
 *          **不覆盖**该分支（不伪造触发条件）。
 * @see XfFluid_AskTurbulence()
 */
XfStatus XfFluid_RegisterTurbulence(const XfTurbulenceVtable* vt);

/**
 * @brief 取湍流模型能力表（**只读视图**）。[STABLE]
 * @param[in]  kind 模型族。
 * @param[out] vt   出参能力表指针（只读，**禁止改写**）。
 * @return XF_OK；参数非法（空指针 / 模型族越界）返回 XF_BAD_PARAM；未注册返回
 *         XF_NOT_IMPLEMENTED（MILD，可换模型重试）且不写 vt。
 * @see XfFluid_RegisterTurbulence()
 */
XfStatus XfFluid_AskTurbulence(XfTurbulenceKind kind,
                               const XfTurbulenceVtable** vt);

/**
 * @brief 填充流体配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfFvConfig)）。
 * @return XF_OK；cfg 为 NULL 或版本化尺寸不符返回 XF_BAD_PARAM。
 * @note 默认取不可压 + SIMPLEC + 层流 + 单相。**层流是默认而非 RANS**：默认
 *       给湍流会让"先跑通再看收敛"变成"先猜湍流模型再猜收敛"。
 * @see XfFluid_BuildCells()
 */
XfStatus XfFluid_Defaults(XfFvConfig* cfg);

/**
 * @brief 建立控制体（**网格 → FVM 几何**）。[STABLE]
 * @param[in]  ctx   求解上下文。
 * @param[in]  cfg   流体配置。
 * @param[out] cells 出参控制体数组（长度 = 单元数；**按单元号升序**）。
 * @param[out] cellNums 出参控制体数（可空）。
 * @return XF_OK；参数非法（空指针 / 版本化尺寸不符）返回 XF_BAD_PARAM；**本入口
 *         当前未实现**（层内上下文无网格取值通道 ⇒ 控制体几何不可算）返回
 *         XF_NOT_IMPLEMENTED（MILD）且不写出参。
 * @note **顺序固定是确定性的前提**：面通量与归约都按体号升序做，线程数
 *       只影响并行度、不影响累加次序（`23 篇 §3`）。
 * @warning 退化控制体必须**在建模期剔除**，不能靠运行时报错兜住——它会让
 *          质量守恒在局部失效，而残差曲线看不出问题。
 * @warning **本入口当前未实现，且是刻意的**：控制体几何（体积 / 形心 / 外法向
 *          / 面面积）需要**网格取值通道**，而层内上下文只有故障槽与族私有表的
 *          挂载点 ⇒ **拿不到单元几何** ⇒ 控制体不可建 ⇒ 宁可明说「未实现」，
 *          也不给一批体积为 0 的假控制体（那会让质量守恒在局部失效而残差曲线
 *          看不出问题）。待网格通道开放后按**裁定 108 的归属**落地：控制体缓冲
 *          落**族私有状态** ⇒ **宿主不持有**、统计仍走 `XfFluid_AskResidual`。
 * @see XfFvCell
 */
XfStatus XfFluid_BuildCells(void* ctx, const XfFvConfig* cfg, XfFvCell* cells,
                            int64_t* cellNums);

/**
 * @brief 求解流动（**外迭代闭环**）。[STABLE]
 * @param[in]  ctx   求解上下文。
 * @param[in]  cfg   流体配置。
 * @param[in]  steps 本次推进的**增量数**（≥1；编排路径上恒取 1）。
 * @return XF_OK；参数非法（空指针 / 版本化尺寸不符 / 枚举越界 / 物理量越界 /
 *         增量数非正）返回 XF_BAD_PARAM；族私有状态未就绪返回
 *         XF_NOT_IMPLEMENTED（MILD）；工作量溢出返回 XF_OVERFLOW；**推进不可行
 *         （不收敛）返回 XF_OK 并把非 CONVERGED 判定与结构化故障写进 ctx 故障
 *         槽**（故障类别非「无」）。
 * @note **两个「步数」不是同一个**（D-10 裁定 108 ①）：`steps` = **本次推进的
 *       增量数**（编排路径恒取 1 = 「本次推进一个增量」；宿主直调可给任意正整数
 *       = 「推进 N 个增量」）；`cfg->outerIter` = **族内部的外迭代轮数**
 *       （Picard 迭代）⇒ 二者不可互相替代、也不可互相换算。
 * @note **不收敛不是状态码**（`Core/Status.h` 头注 · `09 篇 §7`）：本族**没有**
 *       段语义正确、且编排层能翻译的数值失败码可返 ⇒ 一律「**返 `XF_OK` + 写
 *       判定与故障**」（**单通道**）⇒ 宿主按 ctx 读回判定（`XfSolver_AskVerdict`）
 *       与故障 ⇒ 判定与故障**成对解读**。
 * @note **本族的收敛判据 = 迭代预算可行性**（**不照抄别族**、**不是残差判据**）：
 *       ⚠ **诚实边界**：本族公共面**无场、无网格、无矩阵取值通道** ⇒ **流体
 *       方程不被求解** ⇒ 质量残差**不可算** ⇒ `11 篇 §4.3` 的「外层迭代直到残差
 *       收敛」在本族**尚未发生** ⇒ ⇒ 判据只能是**可行性**类，两条：① **PISO
 *       的源项修正级数缺失**（`isoNums = 0` ⇒ 压力源项修正恒不发生 ⇒ 该耦合
 *       格式退化成无正交的 SIMPLE ⇒ 推进**在方案上不可行**）⇒ 故障类别
 *       `XF_CONV_F_ITER_LIMIT` · 建议动作 `XF_ACT_FIX_MODEL`（**改配置/方案**；
 *       减小步长无用）；② **单次推进的外迭代总量超出内核上限** ⇒ 推进**在工作
 *       预算上不可行** ⇒ 故障类别 `XF_CONV_F_ITER_LIMIT` · 建议动作
 *       `XF_ACT_REDUCE_STEP`（**减小增量数或外迭代上限确实能推进** ⇒ 执行性）。
 * @note ⚠ **故障里 `residRatio` 的口径**：本族无场 ⇒ **无残差可算** ⇒ 该字段
 *       报的是**相对超出量/欠量**（**不是**残差比）⇒ 读它时**不得**当残差读。
 * @note ⚠ **诚实边界**：`steps = 0`（旧散文写的「稳态跑到收敛」）在本族**没有
 *       诚实来源** —— 无场 ⇒ 无残差判据 ⇒ **没有**「跑到收敛」这件事 ⇒ 增量数
 *       非正返 `XF_BAD_PARAM`（**不是**「稳态已求解」）。
 * @warning **本入口不产生任何场量**：质量/能量残差**恒不可知** ⇒ 读
 *          `XfFluid_AskResidual` 得到的是 0（**不是「测得为 0」，而是「不可知 ⇒
 *          不编造」**）⇒ 宿主**不得**把该 0 当作「已收敛且守恒」。
 * @see XfFluid_AskResidual()
 */
XfStatus XfFluid_Solve(void* ctx, const XfFvConfig* cfg, int32_t steps);

/**
 * @brief 取残差与收敛信息（**调参诊断**）。**[INTERNAL]**
 * @param[in]  ctx       求解上下文。
 * @param[out] massResid 出参质量残差（kg/s）。
 * @param[out] energyResid 出参能量残差（W）。
 * @param[out] outerUsed 出参实际外迭代次数。
 * @param[out] converged 出参是否收敛（1/0）。
 * @return XF_OK；参数非法（空指针）返回 XF_BAD_PARAM；本族尚未推进过（无族私有
 *         状态或无推进记录）返回 XF_NOT_IMPLEMENTED（MILD）且不写出参。
 * @warning [INTERNAL]：残差随上下文存活，下一次求解即被覆盖。
 * @warning ⚠ **「残差」的口径**：本族**无场** ⇒ 流体方程不被求解 ⇒ 质量残差与
 *          能量残差**不可算** ⇒ 本入口报 **0**（**不是「测得为 0」，而是「不可知
 *          ⇒ 不编造」**）⇒ **不得**把它读成「残差为零 ⇒ 守恒良好」；可读的是
 *          **外迭代轮数**与**末次判定**。
 * @see XfFluid_Solve()
 */
XfStatus XfFluid_AskResidual(void* ctx, double* massResid, double* energyResid,
                             int32_t* outerUsed, int32_t* converged);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                         失败状态码                                           出参
 *   ---------------------------- ----------------------------------------------------------------- --------------------
 *   XfFluid_RegisterTurbulence   XF_BAD_PARAM / XF_OVERFLOW                                        保持原值
 *   XfFluid_AskTurbulence        XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                 保持原值
 *   XfFluid_Defaults             XF_BAD_PARAM                                                      保持原值
 *   XfFluid_BuildCells           XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                 保持原值
 *   XfFluid_Solve                XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                   保持原值
 *   XfFluid_AskResidual          XF_BAD_PARAM / XF_NOT_IMPLEMENTED                                 保持原值
 *   ---------------------------- ----------------------------------------------------------------- --------------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
 *     XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。
 *   · **本族不收敛 ⇒ 返 XF_OK + 写判定与故障**（**单通道**）：本族**没有**段
 *     语义正确、且编排层能翻译的数值失败码可返 ⇒ **不引入第二通道**、**不新增
 *     段内状态码** ⇒ 「推进不可行 ⇒ 改配置还是减步长」由故障的**建议动作**
 *     （`XF_ACT_FIX_MODEL` / `XF_ACT_REDUCE_STEP`）承载（`Solver/Convergence.h`
 *     已有的枚举）。
 *   · `XF_OVERFLOW` 只出现在**注册表容量用尽**（注册表定长）行与
 *     `XfFluid_Solve` 行（**工作量溢出**）⇒ 它是"内核没把活干完"⇒ **不是**不
 *     收敛 ⇒ 走状态码。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_SOLVER_PHYSICS_FLUID_H */
