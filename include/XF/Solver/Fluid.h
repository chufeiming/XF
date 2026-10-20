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
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data、
 *          linalg/sparse
 *  导出:   XfFluidModel、XfPressureCoupling、XfTurbulenceKind、XfMultiphaseKind、
 *          XfFvConfig、XfFvCell、XfTurbulenceVtable、XfFluid_RegisterTurbulence、
 *          XfFluid_AskTurbulence、XfFluid_Defaults、XfFluid_BuildCells、
 *          XfFluid_Solve、XfFluid_AskResidual
 *  不变量: 每个控制体体积 > 0；面通量成对守恒（流出之和 = 流入之和）；
 *          质量不残差随迭代单调下降；角因子/单元排序固定（确定性）
 *  线程:   求解上下文 ctx-confined；湍流 vtable immutable
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B7：求解编排契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `218–225`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 44①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_SOLVER_FLUID_H
#define XF_SOLVER_FLUID_H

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
typedef enum XfFluidModel {
    XF_FLUID_INCOMPRESSIBLE = 0,  ///< 不可压（**默认**；密度常数）
    XF_FLUID_WEAK_COMPRESS = 1,  ///< 弱可压（低马赫，密度随压力线性）
    XF_FLUID_COMPRESSIBLE   = 2  ///< 可压（理想气体 + 温度耦合）
} XfFluidModel;

/// 压力-速度耦合算法
typedef enum XfPressureCoupling {
    XF_PC_SIMPLE   = 0,  ///< SIMPLE（原始；需较多迭代）
    XF_PC_SIMPLEC  = 1,  ///< SIMPLEC（**默认**；压力-速度耦合改进）
    XF_PC_PISO     = 2,  ///< PISO（涡量修正；瞬态与强曲率首选）
    XF_PC_ROSSI   = 3   ///< 旋流压力修正（旋转域专用）
} XfPressureCoupling;

/// 湍流模型族（**注册表键**）
typedef enum XfTurbulenceKind {
    XF_TURB_LAMINAR = 0,  ///< 层流（基准与校核用）
    XF_TURB_STD_KE  = 1,  ///< 标准 k-ε（自由流强，工程默认）
    XF_TURB_RNG_KE  = 2,  ///< 重整化群 k-ε（近壁与旋转流更好）
    XF_TURB_KW_SST  = 3,  ///< k-ω SST（边界层与分离预测好）
    XF_TURB_KW      = 4,  ///< k-ω（近壁好，自由流差）
    XF_TURB_LES     = 5,  ///< 大涡模拟（需网格尺度模型，高成本）
    XF_TURB_USER    = 6   ///< 用户湍流模型（vtable 回调）
} XfTurbulenceKind;

/// 多相流形式
typedef enum XfMultiphaseKind {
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
 * @return XF_OK；参数非法或 `nEq` 与模型族不符返回 XF_BAD_PARAM；同族重复
 *         注册返回 XF_BAD_PARAM。
 * @note 层流模型的 `nEq` 必为 0，否则模型注册成功却不产生任何方程——
 *       这种"注册了但不做事"的槽位是死选项的典型形态。
 * @see XfFluid_AskTurbulence()
 */
XfStatus XfFluid_RegisterTurbulence(const XfTurbulenceVtable* vt);

/**
 * @brief 取湍流模型能力表（**只读视图**）。[STABLE]
 * @param[in]  kind 模型族。
 * @param[out] vt   出参能力表指针（只读，**禁止改写**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；未注册返回 XF_NOT_IMPLEMENTED
 *         （MILD，可换模型重试）且不写 vt。
 * @see XfFluid_RegisterTurbulence()
 */
XfStatus XfFluid_AskTurbulence(XfTurbulenceKind kind,
                               const XfTurbulenceVtable** vt);

/**
 * @brief 填充流体配置默认值。[STABLE]
 * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfFvConfig)）。
 * @return XF_OK；cfg 为 NULL 返回 XF_BAD_PARAM。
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
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；退化控制体（体积/面积为 0）
 *         返回 `XF_MESH_DEGENERATE` 且不写出参。
 * @note **顺序固定是确定性的前提**：面通量与归约都按体号升序做，线程数
 *       只影响并行度、不影响累加次序（`23 篇 §3`）。
 * @warning 退化控制体必须**在建模期剔除**，不能靠运行时报错兜住——它会让
 *          质量守恒在局部失效，而残差曲线看不出问题。
 * @see XfFvCell
 */
XfStatus XfFluid_BuildCells(void* ctx, const XfFvConfig* cfg, XfFvCell* cells,
                            int64_t* cellNums);

/**
 * @brief 求解流动（**外迭代闭环**）。[STABLE]
 * @param[in]  ctx   求解上下文。
 * @param[in]  cfg   流体配置。
 * @param[in]  steps 目标时间步数（0 = 稳态跑到收敛）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；外迭代超限返回
 *         XF_MATH_NO_CONVERGE（**数值失败：可诊断的结果，不是崩溃**）。
 * @note 收敛判据是**质量残差**与残差下降率双条件：只看残差幅值会让缓慢
 *       漂移被判为收敛。
 * @warning 外迭代不收敛时返回的是合法状态而不是伪成功；调用方必须检查。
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
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @warning [INTERNAL]：残差随上下文存活，下一次求解即被覆盖。
 * @see XfFluid_Solve()
 */
XfStatus XfFluid_AskResidual(void* ctx, double* massResid, double* energyResid,
                             int32_t* outerUsed, int32_t* converged);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                       失败状态码                                                                 出参
 *   ------------------------ --------------------------------------------------------------------- --------------------
   XfFluid_Defaults           XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfFluid_RegisterTurbulence XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfFluid_AskTurbulence      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
   XfFluid_BuildCells         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_DEGENERATE  保持原值
   XfFluid_Solve              XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATH_NO_CONVERGE 保持原值
   XfFluid_AskResidual        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                       保持原值
 *   ------------------------ --------------------------------------------------------------------- --------------------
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

#endif /* XF_SOLVER_FLUID_H */