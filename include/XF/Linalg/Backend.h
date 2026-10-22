/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Backend.h
 *  模块:   linalg（L2） / backend（求解后端注册与选择）
 *  职责:   直解/迭代后端的注册与能力查询、默认后端选择决策树、降级路径的登记
 *          与回查、插件式后端的 ABI 对账
 *          （`txt/XF/04_线性代数与稀疏求解设计.md §6.5`、`§6.6`、`§9.5`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **后端必须可被替换，否则"L2 不认 FEM"这条纪律只值一半**：稀疏求解器与
 *      FEM 绑死的真正代价不是抽象不美，而是 MUMPS/PaStiX 这类后端再也接不进来。
 *      本头把后端做成"登记表 + 能力表 + 槽可空"的形态，与 L10 的组件注册表
 *      同构，但**依赖只向下**：本层不 include L10，而是约定宿主把已加载、
 *      已完成 ABI 对账的插件经 `XfBackend_LoadPlugin` 交进来。
 *
 *      **默认后端选择是一棵写在契约里的决策树，而不是各调用方的经验**：同一
 *      个问题在求解层、模态层、特征层会走三条不同的选型路径，它们对"多大算大、
 *      多少内存算超"的判断若不一致，用户就会看到"静力步能解、模态步 OOM"。
 *      决策树的输入是**规模 × 内存 × 对称性 × 病态度 × 是否显式**，输出是
 *      `XfSolverKind` + 降级风险标记（`04 篇 §6.5` 的选型决策表与 §9.5）。
 *
 *      **降级必须可查，而不是可猜**：`Sparse.h` 已冻结 `XfSolveReport.fallback`
 *      这一位，文件头也明写"调用方必须检查该位"。但只有一位布尔量是不够的——
 *      同样一个 1，可能是因子超内存（该换迭代）、也可能是填充超限（该调排序）
 *      或后端 ABI 错配（该换后端），三者的处置完全不同。故本头提供登记与回查
 *      两个入口，把**原因、降级前后算法族、触发时的字节估算**都留下。
 *
 *      **奇异默认不降级**：`XF_LINALG_SINGULAR` 通常意味着模型问题（约束施加错、
 *      秩亏自由度未处理），降级到迭代法只会把"直解立刻报错"变成"迭代慢慢不收敛"，
 *      把五分钟能定位的问题拖成两天。故 `onSingular` 默认关闭，须显式打开。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/mem、core/entity、math/value、linalg/sparse
 *  导出:   XF_LINALG_NO_BACKEND、XF_LINALG_BACKEND_CAP、XfBackendKind、
 *          XfFallbackReason、XF_BACKEND_SYM_、XF_BACKEND_KRYLOV_、XF_BACKEND_WHY_、
 *          XfBackendCaps、XfBackendQuery、XfBackendDecision、XfFallbackInfo、
 *          XfFallbackPolicy、XfBackendFactorizeFn、XfBackendSolveFn、
 *          XfBackendMemFn、XfBackendReleaseFn、XfBackendDesc、XfBackendPlugin、
 *          XfBackend_Register、XfBackend_Ask、XfBackend_Catalog、
 *          XfBackend_LoadPlugin、XfBackend_Select、XfBackend_AskFallback、
 *          XfBackend_NoteFallback、XfBackend_SetFallbackPolicy、
 *          XfBackend_AskFallbackPolicy
 *  不变量: 同名后端重复注册被拒不覆盖；`XfBackend_Select` 是**纯函数**
 *          （同输入同输出、与线程数无关、不分配）；登记过的降级原因必可回查
 *  线程:   注册表 thread-safe（进程级一次）；Select/降级回查 immutable 只读；
 *          降级登记 ctx-confined（绑定到具体矩阵）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  初版（接口先行批次 B3：后端注册与选择决策树，
 *                        并把 `Sparse.h` 的 `fallback` 位从"布尔"扩成"可回查"）
 *      2026-10-12  rev2  新增 L2 段状态码 `XF_LINALG_NO_BACKEND`(8)、
 *                        `XF_LINALG_BACKEND_CAP`(9)
 *      2026-10-20  rev3  **失败矩阵补写**（纯文档，接口与 ABI 未动）：本头 9 个入口的
 *                        实现当前**全部是生成桩**（`src/Linalg/Backend/Stub.cpp`，恒返
 *                        `XF_NOT_IMPLEMENTED`）⇒ 矩阵**逐行补该码**（`XfBackend_Ask`
 *                        一行原已列，其余 8 行补写）。补写依据 = 桩实现逐入口实测
 *                        （**非**按惯例推断）⇒ 调用方按矩阵写 `switch` 才不会漏掉这一支
 *                        （ADR-0028）。⚠ 均为**契约兑现与自洽性修正**，非新增能力。
 *      2026-10-20  rev4  **散文层补写**（纯文档，接口与 ABI 未动；G14-DOC-LAYER
 *                        批次）：按本头失败矩阵**逐入口**回填 `@return` 的漏列码 ⇒
 *                        8 个入口（`XfBackend_Register` / `XfBackend_Catalog` /
 *                        `XfBackend_LoadPlugin` / `XfBackend_Select` /
 *                        `XfBackend_NoteFallback` / `XfBackend_AskFallback` /
 *                        `XfBackend_SetFallbackPolicy` /
 *                        `XfBackend_AskFallbackPolicy`）补 `XF_NOT_IMPLEMENTED`；
 *                        `XfBackend_Ask` 一行原已列该码，本条只补**「当前为生成桩」**
 *                        的同款措辞以保持头内逐入口一致。
 *                        ⚠ 矩阵层先于散文层落地（D-10 裁定 152 ③ 登记的落差）⇒
 *                        本条把两层拉齐：**矩阵块一字未动**，只改散文。
 *      2026-10-20  rev5  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `401–413`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `BAD_PARAM` / `INVALID_DATA` /
 *                        `NOT_IMPLEMENTED` …）⇒ 读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_BAD_PARAM` / `XF_INVALID_DATA` / `XF_NOT_IMPLEMENTED` …
 *                        …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_LINALG_BACKEND_H
#define XF_LINALG_BACKEND_H

#include "XF/Core/Status.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"   // XfMat / XfField 句柄类型（L0 登记）
#include "XF/Math/Value.h"    // XfScalar（L1 标量别名）
#include "XF/Linalg/Sparse.h" // XfMat、XfSolverKind、XfSolverOpts、XfSolveReport

#ifdef __cplusplus
extern "C" {
#endif

/* ── L2 段新增状态码（序号自 4 起，永不复用；见 Oper.h 的同段说明）────── */
#define XF_LINALG_NO_BACKEND  XF_MAKE_STATUS(XF_SEG_LINALG, 8)  ///< 登记表内无任何满足约束的可用后端
#define XF_LINALG_BACKEND_CAP XF_MAKE_STATUS(XF_SEG_LINALG, 9)  ///< 指定后端的能力与问题不匹配（对称性/规模区间/ABI）

/// 后端类别 [STABLE]
typedef enum XfBackendKind : int {
    XF_BACKEND_DIRECT    = 0,  ///< 直解后端（多 frontal 超节点 LU / 对称 LDLᵀ）
    XF_BACKEND_ITERATIVE = 1,  ///< 迭代后端（PCG / GMRES / BiCGSTAB）
    XF_BACKEND_PRECOND   = 2,  ///< 预条件器后端（ILU / AMG，见 `Precond.h`）
    XF_BACKEND_EIGEN     = 3,  ///< 特征求解后端（见 `Eigen.h`）
    XF_BACKEND_USER      = 4   ///< 插件式后端：经 `XfBackend_LoadPlugin` 登记
} XfBackendKind;

/// 降级原因（**枚举而非位掩码**：原因要能唯一地指导处置动作）[STABLE]
typedef enum XfFallbackReason : int {
    XF_FALLBACK_NONE        = 0,  ///< 未发生降级
    XF_FALLBACK_MEMORY      = 1,  ///< 因子字节超 `memoryLimitBytes`：换迭代法
    XF_FALLBACK_FILL        = 2,  ///< nnz(L) 超 `fillLimit`：换迭代法或换排序
    XF_FALLBACK_SINGULAR    = 3,  ///< 直解遇零/近零主元：**通常是模型问题**（默认不降级）
    XF_FALLBACK_NO_CONVERGE = 4,  ///< 直解后端自述不可用（如 frontal 不可分块）
    XF_FALLBACK_ABI         = 5   ///< 后端 ABI 对账失败（插件式后端不可用）
} XfFallbackReason;

/// 后端支持的对称性（**位掩码**，可组合）[STABLE]
#define XF_BACKEND_SYM_GENERAL   0x1  ///< 一般非对称（陀螺、质量耦合块）
#define XF_BACKEND_SYM_SYMMETRIC 0x2  ///< 对称（含 SPD 与对称不定）
#define XF_BACKEND_SYM_SPD       0x4  ///< 严格正定：可走无 pivot 的 LDLᵀ 路径

/// 后端支持的 Krylov 方法（**位掩码**，可组合）[STABLE]
#define XF_BACKEND_KRYLOV_CG       0x1  ///< 预条件共轭梯度（要求 SPD）
#define XF_BACKEND_KRYLOV_GMRES    0x2  ///< 预条件 GMRES(m)
#define XF_BACKEND_KRYLOV_BICGSTAB 0x4  ///< 预条件双共轭稳定法
#define XF_BACKEND_KRYLOV_SCHUR    0x8  ///< Krylov–Schur（谱区间）

/// 选型理由码（**决策树的可审计输出**：每个结论都能对回一条判据）[STABLE]
#define XF_BACKEND_WHY_SMALL     0  ///< 规模 < 10⁵：装配开销主导，迭代无优势
#define XF_BACKEND_WHY_FIT       1  ///< 10⁵–10⁶：直解可接受，AMG-GMRES 兜底
#define XF_BACKEND_WHY_MEM       2  ///< 预估因子超内存上限：选迭代（§6.6 第 3 级）
#define XF_BACKEND_WHY_HUGE      3  ///< 规模 > 10⁷：直解因子不可行（§9.5）
#define XF_BACKEND_WHY_ILLCOND   4  ///< 病态：直解可控，迭代可能不收敛
#define XF_BACKEND_WHY_EXPLICIT  5  ///< 显式动力学：BiCGSTAB + ILU(0)
#define XF_BACKEND_WHY_SYMMETRIC 6  ///< 对称 ⇒ 首选 LDLᵀ（比 LU 快约 30%）
#define XF_BACKEND_WHY_NOMEMEST  7  ///< 因子无法估算：保守选迭代

/// 后端能力（**只读**，由后端自述，注册时校验）[STABLE]
typedef struct XfBackendCaps {
    int32_t structSize;      ///< **首字段，必须 == sizeof(XfBackendCaps)**（属 ABI）
    int32_t symSupport;      ///< XF_BACKEND_SYM_* 位掩码
    int32_t krylovSupport;   ///< XF_BACKEND_KRYLOV_* 位掩码（非迭代后端为 0）
    int32_t needsSymbolic;   ///< 1 = 必须缓存符号分解（非线性迭代关键路径）
    int32_t reuseNumeric;    ///< 1 = 支持仅数值分解复用（`reuseSymbolic` 路径）
    int32_t blockRhs;        ///< 1 = 支持多右端块求解（BLAS-3 回代路径）
    int64_t minRows;         ///< 适用阶数下界（含）
    int64_t maxRows;         ///< 适用阶数上界（含）；-1 = 无上界
    int64_t maxFactorBytes;  ///< 可承受因子字节上限；-1 = 不限
} XfBackendCaps;

/// 选型决策的输入（**纯数据**：决策树不读矩阵、不分配）[STABLE]
typedef struct XfBackendQuery {
    int32_t       structSize;       ///< **首字段，必须 == sizeof(XfBackendQuery)**（属 ABI）
    XfMatSymmetry symmetry;         ///< 声明的对称性（未做抽样校验时的乐观值）
    int32_t       explicitDynamics;///< 1 = 显式动力学路径
    int32_t       illCondSuspect;   ///< 1 = 已判定或疑似病态
    int32_t       reuseSymbolic;    ///< 1 = 期望复用符号分解
    int32_t       fallbackAllowed;  ///< 1 = 允许降级到迭代法
    int32_t       _pad0;            ///< 显式填充至 8 字节对齐
    int64_t       rowNums;          ///< 矩阵阶数
    int64_t       nnz;              ///< 非零元数
    int64_t       memoryLimitBytes; ///< 可用内存上限（0 = 不限）
    int64_t       estFactorBytes;   ///< 上游给出的因子字节估计（0 = 未知）
} XfBackendQuery;

/// 选型决策的输出（**每条结论都可对回一个理由码**）[STABLE]
typedef struct XfBackendDecision {
    int32_t      structSize;    ///< **首字段，必须 == sizeof(XfBackendDecision)**（属 ABI）
    XfSolverKind kind;          ///< 选中的算法族
    int32_t      reason;        ///< XF_BACKEND_WHY_* 之一
    int32_t      backendIndex;  ///< 登记表下标（-1 = 无可用直解后端）
    int32_t      fallbackRisk;  ///< 1 = 直解预估超限，会在求解时触发降级
    int64_t      estFactorBytes;///< 本层估算的因子字节（估算值，非实测）
    int64_t      estIterNums;   ///< 预估迭代数（量级估计，用于判"值不值得迭代"）
} XfBackendDecision;

/// 降级记录（**登记一次、回查一次**；绑到矩阵上，ctx-confined）[STABLE]
typedef struct XfFallbackInfo {
    int32_t       structSize;    ///< **首字段，必须 == sizeof(XfFallbackInfo)**（属 ABI）
    int32_t       reason;        ///< XfFallbackReason
    int32_t       fromSolverKind;///< 降级前的 XfSolverKind
    int32_t       toSolverKind;  ///< 降级后的 XfSolverKind（未降级时与前者相同）
    int32_t       enforced;      ///< 1 = 强制降级；0 = 仅建议（调用方可拒绝）
    int32_t       _pad0;         ///< 显式填充至 8 字节对齐
    int64_t       estimatedBytes;///< 触发降级时的因子字节估算（估计值）
} XfFallbackInfo;

/// 降级策略（**全局一份、只读生效**；改策略不改变已发生的降级）[STABLE]
typedef struct XfFallbackPolicy {
    int32_t structSize;   ///< **首字段，必须 == sizeof(XfFallbackPolicy)**（属 ABI）
    int32_t enabled;      ///< 1 = 允许直解 → 迭代降级
    int32_t onMemory;     ///< 1 = 因子超 `memoryLimitBytes` 时降级
    int32_t onFill;       ///< 1 = nnz(L) 超 `fillLimit` 时降级（单位见 Ordering.h）
    int32_t onSingular;   ///< 1 = 直解遇奇异时降级（**默认 0**，理由见文件头）
    int64_t reserveBytes; ///< 降级前的内存预留阈值（0 = 用默认 5% 的可用内存）
    int32_t _pad0;        ///< 显式填充至 8 字节对齐
} XfFallbackPolicy;

/// 分解槽（**可空**：纯迭代后端没有分解阶段；返回 `XfStatus` 原值，0 = XF_OK）。[STABLE]
typedef int32_t (*XfBackendFactorizeFn)(void* ctx, XfMat mat,
                                        const XfSolverOpts* opts,
                                        XfSolveReport* report);
/// 求解槽（**必填**；返回 `XfStatus` 原值，0 = XF_OK）。[STABLE]
typedef int32_t (*XfBackendSolveFn)(void* ctx, XfMat mat, XfField rhs, XfField x,
                                    const XfSolverOpts* opts, XfSolveReport* report);
/// 因子字节前瞻估算槽（可空；返回 -1 = 未知，决策树据此走保守分支）。[STABLE]
typedef int64_t (*XfBackendMemFn)(const void* ctx);
/// 后端释放槽（可空；插件式后端用它释放自身上下文）。[STABLE]
typedef void (*XfBackendReleaseFn)(void* ctx);

/// 后端描述（**登记表条目；同名重复注册被拒不覆盖**）[STABLE]
typedef struct XfBackendDesc {
    int32_t                 structSize; ///< **首字段，必须 == sizeof(XfBackendDesc)**（属 ABI）
    XfBackendKind           kind;       ///< 后端类别
    int32_t                 abiVersion; ///< ABI 版本（插件式后端必填，须已与宿主对账）
    int32_t                 solverKind; ///< 对应的 `XfSolverKind` 取值
    const char*             name;       ///< 稳定名（恒非 NULL；**会进结果元数据**）
    const char*             provider;   ///< 提供方标识（"builtin" 或插件名）
    const XfBackendCaps*    caps;       ///< 能力（恒非 NULL，只读）
    void*                   ctx;        ///< 后端私有上下文（回调期有效）
    XfBackendFactorizeFn    factorize;  ///< 分解（可空：纯迭代后端）
    XfBackendSolveFn        solve;      ///< 求解（**必填**）
    XfBackendMemFn          estimateBytes;///< 因子字节前瞻估算（可空）
    XfBackendReleaseFn      release;    ///< 释放（可空）
} XfBackendDesc;

/// 插件式后端包（**ABI 对账在最外层做一次，内部条目不再逐个对账**）[STABLE]
typedef struct XfBackendPlugin {
    int32_t              structSize; ///< **首字段，必须 == sizeof(XfBackendPlugin)**（属 ABI）
    int32_t              abiVersion; ///< 插件构建时的 ABI 版本（与运行时不一致即拒绝）
    int32_t              backendNums;///< 后端个数（≥1）
    int32_t              _pad0;      ///< 显式填充至 8 字节对齐
    const char*          provider;   ///< 提供方名（恒非 NULL，进结果元数据）
    const XfBackendDesc* backends;   ///< 后端描述数组（长度 == backendNums）
} XfBackendPlugin;

/**
 * @brief 注册求解后端（进程级，一次性）。[STABLE]
 * @param[in] desc 后端描述（`structSize` 须 == sizeof(XfBackendDesc)，`solve` 与
 *              `caps` 必填；插件式后端 `abiVersion` 须等于宿主运行时 ABI）。
 * @return XF_OK；参数非法（含必填槽缺失、`caps->symSupport == 0`）返回
 *         XF_BAD_PARAM；同名重复注册返回 XF_BAD_PARAM 且**不覆盖**；**当前实现
 *         为生成桩 ⇒ 恒返回 `XF_NOT_IMPLEMENTED`（MILD）且不写出参**（实现落地
 *         后该码逐行退出，见文末失败矩阵块）。
 * @note **同名拒绝覆盖**：覆盖会让"两个后端库都注册了 mumps"变成静默取后者，
 *       而用户以为自己用的是前者（与 `XfReg_Register` 同一理由）。
 * @note `caps` 必须**自洽**：声明 `needsSymbolic` 却只给了 `solve` 槽的后端会在
 *       非线性迭代的复用路径上退化成每次重分解，而报告显示"已复用符号分解"。
 *       本入口只校验存在性，不校验该组合的合理性。
 * @warning 后端代码与内核同进程、同地址空间：**注册前必须确认可信**
 *          （隔离不在本层职责内，`24 篇 §7`）。
 * @see XfBackend_Ask(), XfBackend_Select()
 */
XfStatus XfBackend_Register(const XfBackendDesc* desc);

/**
 * @brief 按名取后端（**只读视图**，零拷贝）。[STABLE]
 * @param[in]  name 后端稳定名。
 * @param[out] desc 出参后端描述（**禁止改写**；恒非 NULL）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 desc；未注册返回
 *         `XF_NOT_IMPLEMENTED`（MILD，可换名重试）且不写 desc；**当前实现为
 *         生成桩 ⇒ 恒返回 `XF_NOT_IMPLEMENTED`（MILD）且不写出参**（实现落地
 *         后该码逐行退出，见文末失败矩阵块）。
 * @note 视图指向注册表内的只读存储，在登记表不再变动时恒有效；调用方**不得**
 *       缓存它跨版本使用（每次取用经本入口，ABI 升级后才不会取到旧布局）。
 * @see XfBackend_Register()
 */
XfStatus XfBackend_Ask(const char* name, const XfBackendDesc** desc);

/**
 * @brief 枚举后端（**按 (kind, name) 升序**，与结果元数据同序）。[STABLE]
 * @param[in]  kind   类别筛选（`-1` = 全部）。
 * @param[out] entries 出参条目指针数组（**内核只读数组**；禁止改写）。
 * @param[in]  cap    容量（元素个数）。
 * @param[out] count  出参条目数（可空；容量不足时给出实际总数）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；容量不足返回 XF_OVERFLOW 且仍写出
 *         条目数（`00 篇 §1.3` 的唯一豁免项）；**当前实现为生成桩 ⇒ 恒返回
 *         `XF_NOT_IMPLEMENTED`（MILD）且不写出参**（实现落地后该码逐行退出，
 *         见文末失败矩阵块）。
 * @note **排序固定**是为了让"这次分析用了哪些后端"有一份可复现的答案——
 *       该清单进结果元数据，跨运行必须一致。
 * @see XfBackend_Register()
 */
XfStatus XfBackend_Catalog(XfBackendKind kind, const XfBackendDesc** entries,
                           int32_t cap, int32_t* count);

/**
 * @brief 登记插件式后端包（**ABI 对账在最外层做一次**）。[STABLE]
 * @param[in]  plugin       插件包（结构与数组均只读；`backendNums >= 1`）。
 * @param[out] acceptedNums 出参成功登记的后端数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；`plugin->abiVersion` 与运行时不符
 *         返回 XF_INVALID_DATA 且**不留下半加载状态**；数组内任一条目非法返回
 *         XF_BAD_PARAM 且**全部不登记**（原子性）；**当前实现为生成桩 ⇒ 恒返回
 *         `XF_NOT_IMPLEMENTED`（MILD）且不写出参**（实现落地后该码逐行退出，
 *         见文末失败矩阵块）。
 * @note **ABI 不符立即拒绝而不带病运行**：结构体布局错配的后果是静默读到错位
 *       字段，比崩溃危险得多（`Comp/Registry.h` 文件头同一理由）。
 * @note 本入口**不加载动态库**：加载与符号解析由宿主或 L10 完成，本层只接收
 *       已解析好的函数指针——这让本层保持"零外部依赖"，也让 ABI 对账只有一个
 *       发生点（`plugin->abiVersion`）。
 * @note 重复登记同一名字按 `XfBackend_Register` 的规则**拒绝而非覆盖**。
 * @warning 插件代码与内核同进程：**调用前必须确认可信**。
 * @see XfBackend_Register()
 */
XfStatus XfBackend_LoadPlugin(const XfBackendPlugin* plugin, int32_t* acceptedNums);

/**
 * @brief 默认后端选择决策树（**纯函数，不分配、不读矩阵**）。[STABLE]
 * @param[in]  query    选型输入（`structSize` 须 == sizeof(XfBackendQuery)）。
 * @param[out] decision 出参决策（`structSize` 须 == sizeof(XfBackendDecision)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 decision；登记表内无任何
 *         满足约束的后端返回 `XF_LINALG_NO_BACKEND` 且不写 decision；**当前实现
 *         为生成桩 ⇒ 恒返回 `XF_NOT_IMPLEMENTED`（MILD）且不写出参**（实现落地
 *         后该码逐行退出，见文末失败矩阵块）。
 * @retval XF_LINALG_NO_BACKEND 无可用后端——**这不是"本层坏了"**，而是配置
 *         问题：没有注册直解后端却在问直解，或后端的能力区间全部排除当前规模。
 * @note 判据逐条对应 `04 篇 §6.5` 的选型决策表与 §9.5 的规模分界：
 *       ①显式动力学 ⇒ `XF_ITER_BICGSTAB`（§6.5 末行）；
 *       ②阶数 < 10⁵ ⇒ 直解（迭代法的装配开销主导）；
 *       ③对称 ⇒ 首选 `XF_DIRECT_LDLT`（比 LU 快约 30%），非对称 ⇒ `XF_DIRECT_LU`；
 *       ④预估因子字节超 `memoryLimitBytes` ⇒ 选迭代并置 `fallbackRisk = 1`；
 *       ⑤阶数 > 10⁷ ⇒ 迭代（3D 直解因子 O(n^4/3) 不可行）。
 * @note **病态（`illCondSuspect`）时倾向直解**：直解配合迭代精化的结果可控，
 *       而病态矩阵上的迭代法收敛因子会失去理论保证（§3.3 的条件数判据）。
 * @note 输出里的 `estFactorBytes` 与 `estIterNums` 是**量级估计**（标量模型），
 *       不是承诺；把估计当实测会让容量规划差数倍（与 `Ordering.h` 的
 *       估计/实测分工同源）。
 * @warning 本入口**不做对称性抽样校验**：它只信任 `query->symmetry`。若调用方
 *          尚未校验就按对称选 LDLᵀ，错误声明的后果由 `XfMat_CheckSymmetry`
 *          负责暴露。
 * @see XfBackend_Register(), XfPrecond_EstimateMemory()
 */
XfStatus XfBackend_Select(const XfBackendQuery* query, XfBackendDecision* decision);

/**
 * @brief 登记一次降级（供直解路径与后端实现调用）。[STABLE]
 * @param[in] mat  发生降级的矩阵句柄（记录绑定到它，ctx-confined）。
 * @param[in] info 降级记录（`structSize` 须 == sizeof(XfFallbackInfo)，
 *              `fromSolverKind` 与 `toSolverKind` 必须不同）。
 * @return XF_OK；参数非法（含两者相同）返回 XF_BAD_PARAM；策略禁止该原因返回
 *         XF_BAD_PARAM 且**不登记**（调用方应据失败改为直接报错而非静默继续）；
 *         **当前实现为生成桩 ⇒ 恒返回 `XF_NOT_IMPLEMENTED`（MILD）且不写出参**
 *         （实现落地后该码逐行退出，见文末失败矩阵块）。
 * @note 登记的**唯一作用是让 `fallback` 位有据可查**：`XfMat_Solve` 下一次经
 *       本层路径完成时会据此把 `XfSolveReport.fallback` 置 1，并把 `reason`
 *       写进本记录。降级本身由后端执行，本入口不参与计算。
 * @note **只保留最后一次降级**：非线性迭代里降级发生一次后就不会再降，记录
 *       多次只会让"哪一次触发的"变得不可查。
 * @warning 策略禁止却强行登记会返回失败——这是有意的：静默登记一个不该发生的
 *          降级，会让 `fallback` 位变成噪声，真正的降级反而被淹没。
 * @see XfBackend_AskFallback(), XfBackend_SetFallbackPolicy()
 */
XfStatus XfBackend_NoteFallback(XfMat mat, const XfFallbackInfo* info);

/**
 * @brief 回查最近一次降级（**把 `fallback` 位变成可诊断的原因**）。[STABLE]
 * @param[in]  mat  矩阵句柄。
 * @param[out] info 出参降级记录（`structSize` 须 == sizeof(XfFallbackInfo)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 info；**未发生降级时返回
 *         XF_OK 并把 `reason` 置 `XF_FALLBACK_NONE`**（这是合法答案而非失败）；
 *         **当前实现为生成桩 ⇒ 恒返回 `XF_NOT_IMPLEMENTED`（MILD）且不写出参**
 *         （实现落地后该码逐行退出，见文末失败矩阵块）。
 * @note 三种原因的正确处置完全不同：内存超限 ⇒ 换迭代/减规模；填充超限 ⇒
 *       换排序（`Ordering.h`）；奇异 ⇒ 查约束与秩亏（**不要**降级）。把它们
 *       混在一个布尔位里，是"降级了但不知道为什么"的根源。
 * @note 本入口与 `XfSolveReport.fallback` 一致但不替代它：报告位供断言与门禁，
 *       本入口供人诊断（原因、字节估算、降级前后算法族）。
 * @see XfBackend_NoteFallback()
 */
XfStatus XfBackend_AskFallback(XfMat mat, XfFallbackInfo* info);

/**
 * @brief 设置降级策略（进程级，须在任何求解开始前调用）。[STABLE]
 * @param[in] policy 策略（`structSize` 须 == sizeof(XfFallbackPolicy)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；`enabled == 0` 时其余开关被忽略；
 *         **当前实现为生成桩 ⇒ 恒返回 `XF_NOT_IMPLEMENTED`（MILD）且不写出参**
 *         （实现落地后该码逐行退出，见文末失败矩阵块）。
 * @note `enabled == 0` 表示**禁止一切自动降级**：因子超限时直接报 XF_OOM，
 *       让调用方自己决定是减规模、换机器还是接受超时。这比自动降级更慢，
 *       但它把"我以为是直解"这件事从隐式变成显式。
 * @note 默认策略（首次调用前的内建值）：enabled=1、onMemory=1、onFill=1、
 *       onSingular=0、reserveBytes=0（取可用内存的 5%）。
 * @warning 求解进行中修改策略无定义效果：线程字段保证本入口 ctx-confined。
 * @see XfBackend_AskFallbackPolicy(), XfBackend_NoteFallback()
 */
XfStatus XfBackend_SetFallbackPolicy(const XfFallbackPolicy* policy);

/**
 * @brief 取当前降级策略（回显实际生效值）。[STABLE]
 * @param[out] policy 出参策略（`structSize` 须 == sizeof(XfFallbackPolicy)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 policy；**当前实现为生成桩 ⇒
 *         恒返回 `XF_NOT_IMPLEMENTED`（MILD）且不写出参**（实现落地后该码逐行
 *         退出，见文末失败矩阵块）。
 * @note 回显**实际生效值**而非请求值：策略会与内建默认合并，只回显请求值会
 *       让"我设的 onSingular 去哪了"无法回答。
 * @see XfBackend_SetFallbackPolicy()
 */
XfStatus XfBackend_AskFallbackPolicy(XfFallbackPolicy* policy);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`：除 XF_OVERFLOW 外，一切失败**不写出参**）
 *
 *   入口                           失败状态码                                           出参
 *   ---------------------------- ----------------------------------------------- --------
 *   XfBackend_Register           XF_BAD_PARAM / XF_NOT_IMPLEMENTED               注册表不变
 *   XfBackend_Ask                XF_BAD_PARAM / XF_NOT_IMPLEMENTED               保持原值
 *   XfBackend_Catalog            XF_BAD_PARAM / XF_OVERFLOW / XF_NOT_IMPLEMENTED 写出条目数
 *   XfBackend_LoadPlugin         XF_BAD_PARAM / XF_INVALID_DATA /                全部不登记
 *                                XF_NOT_IMPLEMENTED
 *   XfBackend_Select             XF_BAD_PARAM / XF_LINALG_NO_BACKEND /           保持原值
 *                                XF_NOT_IMPLEMENTED
 *   XfBackend_NoteFallback       XF_BAD_PARAM / XF_NOT_IMPLEMENTED               不登记
 *   XfBackend_AskFallback        XF_BAD_PARAM / XF_NOT_IMPLEMENTED               保持原值
 *   XfBackend_SetFallbackPolicy  XF_BAD_PARAM / XF_NOT_IMPLEMENTED               策略不变
 *   XfBackend_AskFallbackPolicy  XF_BAD_PARAM / XF_NOT_IMPLEMENTED               保持原值
 *   ---------------------------- ----------------------------------------------- --------
 *
 *  ⚠ **rev3 补写的 `XF_NOT_IMPLEMENTED`**（补写依据 = 桩实现逐入口实测，**非**按
 *  惯例推断）：本头 9 个入口的实现当前**全部是生成桩**（`src/Linalg/Backend/Stub.cpp`，
 *  恒返 `XF_NOT_IMPLEMENTED` 且不写出参）⇒ 矩阵**逐行列该码**（`XfBackend_Ask` 一行
 *  原已列，其余 8 行漏列 ⇒ 调用方按矩阵写 `switch` 会漏掉这一支，ADR-0028）。
 *  ⚠ 这是**「模块尚未落地」的进度事实**，不是新增的能力承诺：实现落地后该码逐行
 *  退出（与 `Dense.h` rev1 的同款过渡期哨兵）。
 *
 *  共同纪律：`XfBackend_Catalog` 的 XF_OVERFLOW 是**唯一豁免**——容量不足时
 *  仍必须写出实际条目数（两段式契约，`01 篇 §5`）；其余入口失败一律保持出参
 *  原值。降级相关入口的失败**不静默**：策略禁止时返回 XF_BAD_PARAM，让调用方
 *  显式决定，而不是替它选一个默认动作。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_BACKEND_H */