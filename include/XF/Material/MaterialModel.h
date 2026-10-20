/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   MaterialModel.h
 *  模块:   material（L6） / model（本构组件契约）
 *  职责:   本构注册、实例化、状态三级持久化、切线输出与能量一致性校验
 *          （`txt/XF/07_材料本构设计.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **状态变量按"是否需要跨步历史"分三级**（ADR-M3）：这是本篇最重要的
 *      工程决策，它决定显式动力学能不能上亿单元。统一按历史级存，则
 *      8 积分点 × 32 分量 × 1e7 单元 = **205 GB** 状态，显式直接不可行；
 *      统一按瞬态级存，则蠕变的隐式积分跨步无法实现。分级后：静力/模态类
 *      （绝大多数工业模型）走瞬态级 + 少量步级 ⇒ 状态内存 ≈ 0。
 *
 *      **切线与应力必须同一个槽产出**（ADR-M1）：分开产出会出现"应力算对了
 *      但切线是另一次求值"的量不一致，牛顿法会振荡而残差看似在降。分两次
 *      调用还会引入两次求值的舍入差，在软化段直接变成不收敛。
 *
 *      **本构层不做耦合方程**：本层只回答"给定点的增量，给出应力与切线"。
 *      把控制方程塞进本构是 Abaqus UMAT 的历史包袱，代价是换材料就要重编。
 *
 *      **槽返回 int32_t 而非 XfStatus**：二者同一类型；vtable 是跨插件 ABI 面，
 *      用基础整型可让非 C++ 绑定层不必了解 XF 类型体系即可实现槽。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、math/value
 *  导出:   XfMatlKind、XfMatlPersistClass、XfMatlPoint、XfMatlStateDesc、
 *          XfMatlState、XfMatlStore、XfMatlCard、XfMatlCtx、XfMatlVtable、
 *          XfMatlInitStateFn、XfMatlStressFn、XfMatlTangentFn、
 *          XfMatlCommitStateFn、XfMatlEnergyFn、XfMatlRollbackFn、
 *          XfMatlDiagnoseFn、XfMatl_Register、XfMatl_AskVtable、XfMatl_Create、
 *          XfMatl_Evaluate、XfMatl_Tangent、XfMatl_InitState、XfMatl_CommitState、
 *          XfMatl_EnergyCheck、XfMatl_Destroy
 *  不变量: state.n ≤ XF_MATL_STATE_CAP；历史级状态存活期长于分析步；应力与切线
 *          恒来自同一次求值；能量校验的残差在弹性段恒为机器精度量级
 *  线程:   vtable immutable；XfMatl 实例 ctx-confined（每域一份）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B5：本构契约）
 *      2026-10-20  rev2  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：
 *                    `XfMatl_Create` 的出参由 `XfMatl**` 改为 `XfMatl*`
 *                    ⇒ 散文同步写清调用范式与**旧形态差别**（**破坏性变更**；
 *                    版本提升与 ABI 重基线由负责人办理）
 *                    · **接口/字段/枚举成员/宏零变化**。
 *============================================================================*/
#ifndef XF_MATERIAL_MATERIALMODEL_H
#define XF_MATERIAL_MATERIALMODEL_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Math/Value.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 状态变量容量上限（double 分量数；**属 ABI，只增不减**）
/// 取 32 的理由：足以覆盖"各向同性硬化(1) + 背应力(6) + 各向异性硬化(6)
/// + 塑性应变(6) + 损伤(1) + 粘塑性累积(2) + 循环记忆(3) + 温度记忆(2) = 27"，
/// 余 5 个分量给第三方材料。
#define XF_MATL_STATE_CAP 32

/* ---- 状态分量单位标记（缺单位会让归一化容差选错参考量） ---- */
#define XF_MATL_UNIT_1      0  ///< 无量纲（硬化变量/损伤）
#define XF_MATL_UNIT_PA     1  ///< 应力（背应力/硬化应力）
#define XF_MATL_UNIT_STRAIN 2  ///< 应变（塑性应变）
#define XF_MATL_UNIT_TIME   3  ///< 时间（蠕变累积时间）
#define XF_MATL_UNIT_K      4  ///< 温度（热记忆变量）
#define XF_MATL_UNIT_J_M3   5  ///< 体能量密度（J/m³）
#define XF_MATL_UNIT_J_M2   6  ///< 面能量密度（J/m²；内聚，与体密度差一个长度量级）

/* ---- 状态标志 ---- */
#define XF_MATL_FLAG_INIT   0x1  ///< 已由初值槽写入（可安全读取）
#define XF_MATL_FLAG_TRIAL  0x2  ///< 为试探态（未提交，回滚时丢弃）
#define XF_MATL_FLAG_COMMIT 0x4  ///< 已提交（步末老化后的状态）

/// 本构族（**注册表键**；同族可有多个 vtable 实例，按卡数据区分）
typedef enum XfMatlKind {
    XF_MATL_ELASTIC       = 0,  ///< 线性/各向同性弹性（无状态）
    XF_MATL_ORTHO_ELASTIC = 1,  ///< 正交各向异性弹性（无状态）
    XF_MATL_PLASTIC       = 2,  ///< 弹塑性（见 `Material/Plasticity.h`）
    XF_MATL_HYPERELASTIC  = 3,  ///< 超弹性（见 `Material/Hyperelastic.h`）
    XF_MATL_VISCOELASTIC  = 4,  ///< 粘弹性（见 `Material/Viscoelastic.h`）
    XF_MATL_DAMAGE        = 5,  ///< 损伤力学（见 `Material/Damage.h`）
    XF_MATL_CREEP         = 6,  ///< 蠕变/粘塑性（历史状态）
    XF_MATL_THERMAL       = 7,  ///< 热传导输运（流体/组分材料）
    XF_MATL_USER          = 8   ///< 用户材料（第三方 vtable）
} XfMatlKind;

/// 状态持久化级别（**决定状态缓冲的物理布局**，ADR-M3）
typedef enum XfMatlPersistClass {
    XF_MATL_PERSIST_EPHEMERAL = 0, ///< 瞬态：由当前增量纯函数重算，**不存**
    XF_MATL_PERSIST_STEP      = 1, ///< 步级：跨增量存活，步末随 Arena 复位
    XF_MATL_PERSIST_HISTORY   = 2  ///< 历史级：跨分析步存活，独立 Arena 常驻
} XfMatlPersistClass;

/**
 * @brief 求值点上下文（**一点一次求值的全部输入**）。[STABLE]
 * @note 成员用 `///<` 尾随注释。变形梯度 F 在此提供（契约缺口 B-07 的落点）：
 *       超弹性/塑性/蠕变都需要 F，而 L3 的积分点结构只给坐标与雅可比。
 */
typedef struct XfMatlPoint {
    double       x[3];      ///< 点坐标（SI 米）
    double       f[3][3];   ///< 变形梯度 F（**行主序**；刚体分析时为恒等阵）
    double       t;         ///< 绝对温度（SI K）
    double       dt;        ///< 时间增量（SI s；显式子步下为子步长）
    double       speed;     ///< 归一化等效速度（**无量纲**，蠕变/率相关用）
    int32_t      threadPt;  ///< 点在单元内的序号（族内自定义用途）
    int32_t      layer;     ///< 层序号（层状单元；否则 0）
} XfMatlPoint;

/// 状态变量表（**静态只读**，进程生命周期内有效）
typedef struct XfMatlStateDesc {
    int32_t        n;                            ///< 有效分量数（≤ XF_MATL_STATE_CAP）
    int32_t        unit[XF_MATL_STATE_CAP];      ///< 逐分量单位标记（XF_MATL_UNIT_*）
    const char*    name[XF_MATL_STATE_CAP];      ///< 逐分量名（恒非 NULL，不释放）
} XfMatlStateDesc;

/// 一点的状态切片（**AoS 视图**：内核内部按分量拆平面数组，二者位兼容）
typedef struct XfMatlState {
    double  v[XF_MATL_STATE_CAP];  ///< 分量值（按 desc 的单位解释）
    int32_t n;                     ///< 有效分量数（= desc.n）
    int32_t flags;                 ///< XF_MATL_FLAG_* 位或组合
} XfMatlState;

/// 状态存储（**SoA 视图**：一个积分点的全部状态分量的存放地）
typedef struct XfMatlStore {
    XfArena*          arena;   ///< 所属作用域（步级或历史级；瞬态级为 NULL）
    const XfMatlStateDesc* desc; ///< 分量单位与名字（静态表，恒非 NULL）
    double*           plane;   ///< 分量平面数组（长度 = pointNums × desc.n）
    int64_t           pointNums; ///< 点数
} XfMatlStore;

/// 材料卡数据（**宿主填的结构化参数**，本层不解释其内容，只按 vtable 读）
typedef struct XfMatlCard {
    int32_t         structSize;  ///< **首字段，必须 == sizeof(XfMatlCard)**
    XfMatlKind      kind;        ///< 本构族
    const double*   data;        ///< 参数数组（含义由 vtable 的 card 说明界定）
    int32_t         count;       ///< data 元素数
    int32_t         _pad0;       ///< 显式填充至 8 字节对齐
    const char*     name;        ///< 卡名（稳定串，恒非 NULL，不释放）
} XfMatlCard;

/// 本构实例的求值上下文（**每个域一份**，供槽内访问域局部量）
typedef struct XfMatlCtx {
    XfArena*        arena;      ///< 步级作用域（临时量在此分配，步末自动回收）
    XfMatlStore*    state;      ///< 状态存储（瞬态级可为 NULL）
    const double*   param;      ///< 卡参数视图（长度 = card.count）
    int32_t         paramNums;  ///< 卡参数个数
    double          unitTol;    ///< 归一化容差（按状态分量单位换算后使用）
    int32_t         pointId;    ///< 当前点序号（一次求值内不变）
    int32_t         domainId;   ///< 所属域号（仅供诊断，**不得参与数值分支**）
} XfMatlCtx;

// `XfMatl` 的类型声明在 XF/Core/Entity.h（L0 唯一登记点），此处不重复

/**
 * @brief 初值槽：填初始状态。[STABLE]
 * @param[in]  ctx  求值上下文。
 * @param[in]  pt   求值点（只读）。
 * @param[out] st   出参初始状态（**必填写满 desc.n 个分量**）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 st。
 * @note 必须在任何应力槽之前调用一次。写不满会导致后续读到未初始化分量——
 *       该缺陷表现为"结果随域数变化"的确定性破坏，极难定位。
 * @see XfMatlStressFn()
 */
typedef int32_t (*XfMatlInitStateFn)(void* ctx, const XfMatlPoint* pt,
                                     XfMatlState* st);

/**
 * @brief 应力更新槽（**必须把状态更新到出参状态**）。[STABLE]
 * @param[in]  ctx 求值上下文。
 * @param[in]  pt  求值点。
 * @param[in]  in  当前步的已提交状态（只读）。
 * @param[out] out 出参试探状态（**同一次求值同时给出应力与试探状态**）。
 * @param[out] sig 出参应力（Voigt 6 分量，SI Pa；顺序 11 22 33 12 23 31）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；返回映射失败返回
 *         XF_MATL_YIELD。
 * @note **禁止"试探态污染已提交态"**：牛顿法会回滚，而回滚靠的是本槽不改
 *       入参状态。若本族就地修改了入参，回滚后状态已脏，后续增量结果不可信。
 * @see XfMatlTangentFn(), XfMatlRollbackFn()
 */
typedef int32_t (*XfMatlStressFn)(void* ctx, const XfMatlPoint* pt,
                                   const XfMatlState* in, XfMatlState* out,
                                   double sig[6]);

/**
 * @brief 一致切线槽（可空：空表示走数值差分）。[STABLE]
 * @param[in]  ctx 求值上下文。
 * @param[in]  pt  求值点。
 * @param[in]  st  状态（须与应力槽使用**同一份**）。
 * @param[out] c   出参切线（Voigt 6×6，行主序，SI Pa）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 c；切线近奇异返回
 *         XF_MATH_SINGULAR。
 * @warning 数值差分切线的步长选择是本层最难调的参数：步长太大则切线不准
 *          （收敛率退化），太小则舍入误差主导（可能得到非正定切线）。故
 *          任何工业材料都**应当**实现本槽。
 * @see XfMatlStressFn()
 */
typedef int32_t (*XfMatlTangentFn)(void* ctx, const XfMatlPoint* pt,
                                   const XfMatlState* st, double c[6][6]);

/**
 * @brief 步末提交槽（可空：空表示无操作）。[STABLE]
 * @param[in] ctx  求值上下文。
 * @param[in] st   试探状态（就地老化为已提交状态）。
 * @param[in] dt   步时间增量（SI s；老化/蠕变推进用）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 只对**历史级**状态有意义。步级状态随作用域复位自动失效，不需要老化。
 * @see XfMatlRollbackFn()
 */
typedef int32_t (*XfMatlCommitStateFn)(void* ctx, XfMatlState* st, double dt);

/**
 * @brief 能量密度槽（可空：空表示不支持能量校验）。[STABLE]
 * @param[in]  ctx 求值上下文。
 * @param[in]  st  当前状态。
 * @param[out] wIn  出参内能密度（SI J/m³）。
 * @param[out] wOut 出参已耗散能密度（SI J/m³；单调不减）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 供 `Post/Result.h` 的能量平衡诊断取数。**耗散能单调性是可验证的
 *       本构不变量**：任何时刻点的耗散能小于上一点即报 `XF_MATL_STATE_INVALID`。
 * @see XfMatlDiagnoseFn()
 */
typedef int32_t (*XfMatlEnergyFn)(void* ctx, const XfMatlState* st,
                                  double* wIn, double* wOut);

/**
 * @brief 回滚槽（可空：空表示试探态直接覆盖已提交态）。[STABLE]
 * @param[in]  ctx   求值上下文。
 * @param[in]  trial 试探状态（只读）。
 * @param[out] out   出参回滚后状态。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 out。
 * @note 增量被切割时调用。**回滚不完整是"步重启后结果漂移"的头号原因**：
 *       上一次失败尝试的硬化变量残留，会让同一模型重跑得到不同结果。
 * @see XfMatlStressFn()
 */
typedef int32_t (*XfMatlRollbackFn)(void* ctx, const XfMatlState* trial,
                                    XfMatlState* out);

/**
 * @brief 本构自检槽（可空：空表示静默）。[STABLE]
 * @param[in]  ctx  求值上下文。
 * @param[in]  pt   求值点。
 * @param[out] bad  出参违例计数（单调性/耗散性等；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 门禁与回归用：单测会构造等向拉伸/剪切路径，断言应力路径单调。
 *       自检槽让族自带检查，宿主不必为每种材料写一遍用例。
 * @see XfMatlEnergyFn()
 */
typedef int32_t (*XfMatlDiagnoseFn)(void* ctx, const XfMatlPoint* pt,
                                    int32_t* bad);

/**
 * @brief 本构能力契约（**ABI：只在末尾追加**）。[STABLE]
 * @note 追加纪律与 `ElemKernel.h` 同：末尾加槽 + 递增 version + 写明原因。
 *       删除必须"先置空一个 minor、再下一个 major 删除"两步走。
 */
typedef struct XfMatlVtable {
    int32_t             structSize;   ///< **首字段，== sizeof(XfMatlVtable)**
    XfMatlKind          kind;         ///< 本构族（注册表键，必填）
    int32_t             stateCap;     ///< 所需最大状态分量数（≤ XF_MATL_STATE_CAP）
    XfMatlPersistClass  persistClass; ///< 状态持久化级别（必填）
    int32_t             _pad0;        ///< 显式填充至 8 字节对齐
    const XfMatlStateDesc* stateDesc; ///< 状态分量表（必填，瞬态级可为 NULL）
    XfMatlInitStateFn   initState;    ///< 初值（**必填**）
    XfMatlStressFn      stress;       ///< 应力+试探态（**必填**）
    XfMatlTangentFn     tangent;      ///< 切线（可空 ⇒ 数值差分）
    XfMatlCommitStateFn commitState;  ///< 步末提交（可空 ⇒ 无操作）
    XfMatlEnergyFn      energyDensity;///< 能量密度（可空 ⇒ 跳过校验）
    XfMatlRollbackFn    rollbackState;///< 回滚（可空 ⇒ 试探态即提交态）
    XfMatlDiagnoseFn    diagnose;     ///< 自检（可空 ⇒ 静默）
    void*               userData;     ///< 插件私有上下文（XF 不解释其内容）
} XfMatlVtable;

/**
 * @brief 注册本构（进程级，一次性）。[STABLE]
 * @param[in]  vt   本构能力表（structSize 须等于 sizeof(XfMatlVtable)）。
 * @param[in]  name 稳定名（ASCII，恒非 NULL，不释放；进结果元数据）。
 * @return XF_OK；参数非法或必需槽缺失返回 XF_BAD_PARAM 且不注册；
 *         同名重复注册返回 XF_BAD_PARAM。
 * @note 同名重复**被拒而非覆盖**：覆盖会让"两个材料库都注册了同名的 J2"的
 *       情形静默取后者，用户以为自己覆盖了前者。
 * @see XfMatl_AskVtable()
 */
XfStatus XfMatl_Register(const XfMatlVtable* vt, const char* name);

/**
 * @brief 按名取本构能力表（**只读视图**）。[STABLE]
 * @param[in]  name 本构名。
 * @param[out] vt   出参能力表指针（只读，**禁止改写**）。
 * @return XF_OK；name 为 NULL 返回 XF_BAD_PARAM；未注册返回 XF_NOT_IMPLEMENTED
 *         （MILD，可换名重试）且不写 vt。
 * @see XfMatl_Register()
 */
XfStatus XfMatl_AskVtable(const char* name, const XfMatlVtable** vt);

/**
 * @brief 由卡创建本构实例（**每域一份**）。[STABLE]
 * @param[in]  arena 作用域（实例与步级状态在此分配）。
 * @param[in]  card  材料卡（structSize 须等于 sizeof(XfMatlCard)）。
 * @param[out] mat   出参本构实例（**整数句柄族出参**：形参 `XfMatl*` 是
 *        「指向整数句柄的指针」）⇒ **调用方须声明句柄变量并传其地址**：
 *        `XfMatl mat = XF_HANDLE_NULL;`
 *        `XfMatl_Create(arena, &card, &mat);`
 *        ⚠ **与旧 `XfMatl**` 形态的差别**：旧形参是「指向指针的指针」⇒
 *        调用方须声明**指针变量** `XfMatl* p = &mat;` 再传 `&p`
 *        （双指针绕行）；改后直接传 `&mat` 即可。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；内存不足返回 XF_OOM；
 *         卡名未注册返回 XF_NOT_IMPLEMENTED。
 * @note **实例不可跨域共享**：状态存储是域局部的，共享会让域之间互相污染
 *       历史状态，且并发写是数据竞争（TSan 门禁会当场判红）。
 *       ⚠ **出参形态**：`XfMatl` 是 `XfHandle`（`Core/Handle.h` 的
 *       64 位无符号整数）⇒ 本出参只写**句柄值**；句柄变量须**预先初始化为
 *       `XF_HANDLE_NULL`**（失败不写出参 ⇒ 原值保持不变）。
 * @see XfMatl_Destroy()
 */
XfStatus XfMatl_Create(XfArena* arena, const XfMatlCard* card, XfMatl* mat);

/**
 * @brief 应力更新（**一次求值同时给出应力与试探态**）。[STABLE]
 * @param[in]  mat  本构实例。
 * @param[in]  ctx  求值上下文（域内局部）。
 * @param[in]  pt   求值点。
 * @param[in]  in   已提交状态（只读）。
 * @param[out] out  出参试探状态。
 * @param[out] sig  出参应力（Voigt 6 分量，SI Pa）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；本构层错误原样透传
 *         （`XF_MATL_YIELD` / `XF_MATL_STATE_INVALID`）。
 * @note 失败时**不写出参**（`00 篇 §1.3`）：上游牛顿法会据此回滚整个增量。
 * @see XfMatl_Tangent()
 */
XfStatus XfMatl_Evaluate(XfMatl mat, XfMatlCtx* ctx, const XfMatlPoint* pt,
                         const XfMatlState* in, XfMatlState* out,
                         double sig[6]);

/**
 * @brief 一致切线。**[EVOLVING]**
 * @param[in]  mat 本构实例。
 * @param[in]  ctx 求值上下文。
 * @param[in]  pt  求值点。
 * @param[in]  st  状态（须与应力求值同源）。
 * @param[out] c   出参切线（Voigt 6×6，SI Pa）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 c；切线槽为空且数值差分
 *         失败返回 XF_MATH_SINGULAR。
 * @note 标 [EVOLVING] 是因为**差分步长策略还会调整**：首版用固定相对步长，
 *       实测后可能要按刚度自适应。函数签名已冻结，内部策略可演进。
 * @see XfMatl_Evaluate()
 */
XfStatus XfMatl_Tangent(XfMatl mat, XfMatlCtx* ctx, const XfMatlPoint* pt,
                        const XfMatlState* st, double c[6][6]);

/**
 * @brief 初始化状态。**[INTERNAL]**
 * @param[in]  mat 本构实例。
 * @param[in]  ctx 求值上下文。
 * @param[in]  pt  求值点。
 * @param[out] st  出参初始状态。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 st。
 * @warning **[INTERNAL]**：单元层在首次求值前自动调用，**宿主不得直接调用**
 *          （重复初始化会抹掉历史级状态的上一分析步残留）。
 * @see XfMatlStressFn()
 */
XfStatus XfMatl_InitState(XfMatl mat, XfMatlCtx* ctx, const XfMatlPoint* pt,
                          XfMatlState* st);

/**
 * @brief 步末提交（老化）历史级状态。**[INTERNAL]**
 * @param[in] mat 本构实例。
 * @param[in] st  试探状态（就地老化）。
 * @param[in] dt  步时间增量（SI s）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @warning [INTERNAL]：由求解编排在**所有域都收敛后**统一调用。
 * @see XfMatlCommitStateFn()
 */
XfStatus XfMatl_CommitState(XfMatl mat, XfMatlState* st, double dt);

/**
 * @brief 能量一致性校验（守恒检查入口）。[STABLE]
 * @param[in]  mat    本构实例。
 * @param[in]  ctx    求值上下文。
 * @param[in]  st     当前状态。
 * @param[in]  dt     时间增量（SI s）。
 * @param[out] wIn    出参内能密度（SI J/m³）。
 * @param[out] wOut   出参累计耗散能密度（SI J/m³）。
 * @param[out] resid  出参能量残差（内能增量 − 耗散增量；SI J/m³）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；能量槽为空返回
 *         XF_NOT_IMPLEMENTED（MILD，可跳过校验）。
 * @note 这是**结构化能量失败**的取数口：显式分析的"总能量是否漂移"、
 *       静力分析的"塑性耗散是否非负"都从这里取数（`10 篇` / `15 篇`）。
 * @see XfMatlEnergyFn()
 */
XfStatus XfMatl_EnergyCheck(XfMatl mat, XfMatlCtx* ctx, const XfMatlState* st,
                            double dt, double* wIn, double* wOut,
                            double* resid);

/**
 * @brief 销毁本构实例（随作用域时亦可交由作用域整体释放）。[STABLE]
 * @param[in] mat 本构实例；NULL 为无操作。
 * @note 状态存储若挂在历史级作用域上，则**在实例销毁后仍存活**——这正是
 *       "跨分析步保存路径历史"的语义，调用方须自行管理那个作用域。
 * @see XfMatl_Create()
 */
void XfMatl_Destroy(XfMatl* mat);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_MATERIAL_MATERIALMODEL_H */
