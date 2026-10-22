/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Contact.h
 *  模块:   form（L7） / contact（接触与摩擦）
 *  职责:   接触对、候选集、状态机、摩擦正则化、罚刚度自动推导与装配入口
 *          （`txt/XF/08_接触与约束设计.md §5 §8 §9`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **接触对是有向对象**（ADR-C9）：窄相与力计算只在 slave 侧执行一次。
 *      这样做的收益不是回避对称性（面-面接触的阴阳判定在几何上确实是不对称
 *      的），而是把"双侧判定不一致"从**数值一致性问题**降级为**数据建模问题**
 *      ——master 侧本来就是接触分析的必要输入，不是补丁。
 *
 *      **状态机是数据不是分支**（§9）：状态存整数场，转移表是常量，非法转移
 *      触发**隔离**而不是崩溃。接触状态机的缺陷常常只影响少数接触对，
 *      让整个分析崩掉是明显的错误取舍。
 *
 *      **防 chatter 的三件套**：① 法向迟滞带（开/闭用不同阈值，中间保持原
 *      状态）；② 切向迟滞（滑移→粘着要求切向速度低于 1e-4×参考速度）；
 *      ③ 默认**正则化** Coulomb（把布尔判据换成连续函数 `-μ|f_n|·tanh`）。
 *
 *      **罚刚度由 L8 注入材料模量**（§5.2）：L7 不查材料（`XfElemInfo` 无材料
 *      指针，这是正确的分层），刚度经 `XfContactStiffnessHint` 由上层传入。
 *      本层自己猜一个魔数罚刚度是工业 CAE 接触结果不可信的头号来源。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data、
 *          linalg/sparse
 *  导出:   XfContactStatus、XfContactAlg、XfFrictionKind、
 *          XfContactHistory、XfContactOpts、XfContactStiffnessHint、
 *          XfContact_Create、XfContact_AddPair、XfContact_DeriveStiffness、
 *          XfContact_Prepare、XfContact_Assemble、XfContact_StateScan、
 *          XfContact_AskStats、XfContact_Destroy
 *  不变量: 接触对号升序即窄相执行序；状态转移一步至多一档；法向力恒 ≥ 0；
 *          摩擦力恒 ≤ μ·法向力（正则化下严格小于）
 *  线程:   接触集 ctx-confined（每域一份）；历史场拓扑 immutable
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B6：弱形式与接触契约）
 *      2026-10-20  rev2  **失败矩阵块补列散文已承诺的码**（G15-PM001 批 1C ·
 *                        裁定 165 ①）：`XfContact_Create` 行补 `XF_OOM`（散文
 *                        `:222` 已承诺「内存不足返回 XF_OOM」，矩阵漏列 ⇒ 调用方
 *                        无从知道会收到该码）· `XfContact_Assemble` 行补
 *                        `XF_INVALID_DATA`（散文 `:180` 已承诺「状态转移非法返回
 *                        XF_INVALID_DATA」）⇒ 纯注释，ABI 快照不变。
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `248–256`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev4  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：
 *                    `XfContact_Create` 的出参由 `XfContact**` 改为
 *                    `XfContact*` ⇒ 散文同步写清调用范式与**旧形态差别**
 *                    （**破坏性变更**；版本提升与 ABI 重基线由负责人办理）
 *                    · **接口/字段/枚举成员/宏零变化**。
 *============================================================================*/
#ifndef XF_FORM_CONTACT_H
#define XF_FORM_CONTACT_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"

#ifdef __cplusplus
extern "C" {
#endif

// `XfContact` 的类型声明在 XF/Core/Entity.h（L0 唯一登记点），此处不重复

/// 接触状态（**整数：禁止用浮点比较状态**）
typedef enum XfContactStatus : int {
    XF_CONTACT_OPEN        = 0,  ///< 无接触
    XF_CONTACT_CLOSED_SLIP = 1,  ///< 闭合且滑移（法向罚 + 库仑切向）
    XF_CONTACT_STICK       = 2,  ///< 闭合且粘着（法向罚 + **切向弹性**）
    XF_CONTACT_SEPARATED   = 3,  ///< 刚分离（保留切向历史）
    XF_CONTACT_QUARANTINE  = 4   ///< 已隔离（状态机异常；力被削弱，不中断）
} XfContactStatus;

/// 接触离散格式
typedef enum XfContactAlg : int {
    XF_CONTACT_ALG_SYMMETRIC_PENALTY  = 0,  ///< **默认**：对称罚（保持 SPD）
    XF_CONTACT_ALG_ASYM_PENALTY       = 1,  ///< 非对称罚（面-面）
    XF_CONTACT_ALG_AUGMENTED_LAGRANGE = 2,  ///< 增广拉格朗日（推荐乘子路径）
    XF_CONTACT_ALG_LAGRANGE           = 3,  ///< 纯乘子
    XF_CONTACT_ALG_MORTAR             = 4   ///< Mortar（规划中）
} XfContactAlg;

/// 摩擦模型
typedef enum XfFrictionKind : int {
    XF_FRICTION_REGULARIZED = 0,  ///< **默认**：正则化 Coulomb（无 chatter）
    XF_FRICTION_COULOMB     = 1,  ///< 硬 Coulomb（可能 chatter）
    XF_FRICTION_TANAKA      = 2,  ///< 粘塑性摩擦
    XF_FRICTION_DP          = 3,  ///< 压力/方向相关
    XF_FRICTION_ANISO       = 4,  ///< 各向异性摩擦
    XF_FRICTION_USER        = 5   ///< 用户摩擦（vtable 回调）
} XfFrictionKind;

/// 单接触对的历史量（**历史级：存活期长于分析步**）
typedef struct XfContactHistory {
    double  lambdaNormal;   ///< 增广拉格朗日的法向乘子（SI Pa）
    double  slipU[3];       ///< 切向相对位移累积（SI m）
    double  lastNormal[3];  ///< 上一增量法向力（SI N）
    double  slipDistance;   ///< 累计滑移距离（SI m；疲劳分析输入）
    int32_t state;          ///< XfContactStatus 取值
    int32_t flipNums;       ///< 本增量内状态翻转次数（chatter 计数）
    int32_t _pad0;          ///< 显式填充至 8 字节对齐
} XfContactHistory;

/// 接触选项（**版本化结构体，向前兼容的唯一形式**）
typedef struct XfContactOpts {
    int32_t        structSize;   ///< **首字段，必须 == sizeof(XfContactOpts)**
    XfContactAlg   alg;          ///< 离散格式
    XfFrictionKind friction;     ///< 摩擦模型
    double         mu;           ///< 摩擦系数（无量纲）
    double         vRegRatio;    ///< 正则化速度比（默认 1e-3；0 = 硬库仑）
    double         cHunt;        ///< Hunt-Crossley 阻尼系数（默认 1.0）
    double         knScale;      ///< 法向刚度缩放（默认 1.0）
    double         ktScale;      ///< 切向刚度缩放（默认 1.0）
    double         gapTolRatio;  ///< 间隙容差 / 特征尺寸（默认 1e-3）
    double         hystRatio;    ///< 迟滞带宽比（默认 0.2；防 chatter）
    double         maxCandidates;///< 每对最大候选点数（默认 16）
} XfContactOpts;

/// 罚刚度推导的输入（**由 L8 注入材料模量**）
typedef struct XfContactStiffnessHint {
    double youngSlave;   ///< slave 侧弹性模量（SI Pa）
    double youngMaster;  ///< master 侧弹性模量（SI Pa）
    double charLength;   ///< 接触区特征尺寸（SI m；罚刚度的分母）
    double charStiff;    ///< 特征刚度（SI N/m；网格尺度上的弯曲刚度）
} XfContactStiffnessHint;

/**
 * @brief 追加接触对（**有向**：master 面 + slave 面）。[STABLE]
 * @param[in] con       接触集。
 * @param[in] masterFace master 面号数组（长度 `masterNums`）。
 * @param[in] masterNums master 面数（≥1）。
 * @param[in] slaveFace  slave 面号数组（长度 `slaveNums`）。
 * @param[in] slaveNums  slave 面数（≥1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不添加；面号越界返回
 *         `XF_MESH_NOT_FOUND`。
 * @note **同一个面不得同时出现在 master 与 slave**（除 tie 的永久绑定场景）：
 *       双向定义会让窄相重复执行，且两侧判定可能给出不一致结果。
 * @see XfContact_Create()
 */
XfStatus XfContact_AddPair(XfContact* con, const int64_t* masterFace,
                           int32_t masterNums, const int64_t* slaveFace,
                           int32_t slaveNums);

/**
 * @brief 自动推导罚刚度（**由材料模量与网格尺度**）。[STABLE]
 * @param[in]  hint     刚度提示（由 L8 注入）。
 * @param[out] kn       出参法向罚刚度（SI N/m³）。
 * @param[out] kt       出参切向罚刚度（SI N/m³）。
 * @return XF_OK；参数非法或材料模量非正返回 XF_BAD_PARAM 且不写出参。
 * @note **不用魔数**：默认取 `kn = 20·E_s·E_m/(E_s+E_m) / h_c`，这是"让罚刚度
 *       约 20 倍于接触区点刚度"的可解释取法。魔数罚刚度的后果是接触刚度
 *       与网格密度无关 → 同样结构不同网格得到明显不同的接触刚度。
 * @warning 罚刚度过大 ⇒ 矩阵病态、临界时间步骤降；过小 ⇒ 接触"漏"（偏软）。
 *       本入口的取法是**起点**，用户须用 `knScale` 按实际收敛性调。
 * @see XfContact_Opts.knScale
 */
XfStatus XfContact_DeriveStiffness(const XfContactStiffnessHint* hint,
                                   double* kn, double* kt);

/**
 * @brief 接触对准备（**求候选集**，每个增量一次）。[STABLE]
 * @param[in]  con    接触集。
 * @param[in]  opts   接触选项（structSize 须等于 sizeof(XfContactOpts)）。
 * @param[out] cand   出参候选点数（可空）。
 * @param[out] pairs  出参活动接触对数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 候选集由**包围盒 + 空间哈希**给出，剔除的接触对并发诊断 NOTE
 *       （**不阻断**：候选集是保守超集，剔多了才会漏接触）。
 * @warning 候选数超限（`maxCandidates`）时必须报 NOTE 而非静默截断——
 *         静默截断的典型后果是"某个角落的接触消失了"而没人知道。
 * @see XfContact_Assemble()
 */
XfStatus XfContact_Prepare(XfContact* con, const XfContactOpts* opts,
                           int64_t* cand, int64_t* pairs);

/**
 * @brief 接触力装配（**每个增量/子步调用一次**）。[STABLE]
 * @param[in] con   接触集。
 * @param[in] opts  接触选项（structSize 须等于 sizeof(XfContactOpts)）。
 * @param[in] dom   装配域号（0 .. domainNums−1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；状态转移非法返回 `XF_INVALID_DATA`
 *         （**该接触对被隔离**，其余照常装配）。
 * @note **隔离而不是中断**：状态机缺陷常只影响少数接触对，让整个分析崩掉
 *       是错误取舍。被隔离的接触对力被削弱并在统计里可见。
 * @see XfContact_StateScan()
 */
XfStatus XfContact_Assemble(XfContact* con, const XfContactOpts* opts,
                            int32_t dom);

/**
 * @brief 状态机扫描（**增量末**，检测非法转移与 chatter 率）。[STABLE]
 * @param[in]  con       接触集。
 * @param[out] flipRate  出参翻转率（翻转对数 / 活动对数，0..1）。
 * @param[out] illegal   出参非法转移计数（被隔离的对数）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 翻转率是**给求解编排的信号**：高于阈值时主动减小增量，而不是等牛顿
 *       迭代振荡到失败才反应（`09 篇 §7.4` 规则 4/7）。
 * @see XfConvergeAction
 */
XfStatus XfContact_StateScan(XfContact* con, double* flipRate,
                             int32_t* illegal);

/**
 * @brief 接触统计（**诊断与结果元数据**）。[STABLE]
 * @param[in]  con     接触集。
 * @param[out] pairNums 出参活动接触对数。
 * @param[out] candNums 出参候选对数。
 * @param[out] meanPres 出参平均接触压力（SI Pa；面积加权，可空）。
 * @param[out] areaAct  出参活动接触面积（SI m²；可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参。
 * @note 接触面积**按面面积并集计**而不是逐对累加：同一区域被多个 slave 面
 *       接触时逐对累加会高估，压强也随之偏低。
 * @see XfContact_Prepare()
 */
XfStatus XfContact_AskStats(XfContact* con, int64_t* pairNums, int64_t* candNums,
                            double* meanPres, double* areaAct);

/**
 * @brief 创建接触集。**[INTERNAL]**
 * @param[in]  arena 作用域（**必须是历史级**：接触历史要跨分析步存活）。
 * @param[in]  desc  接触集描述（可空；字段全零时用默认规模）。
 * @param[out] con   出参接触集（**整数句柄族出参**：形参 `XfContact*` 是
 *        「指向整数句柄的指针」）⇒ **调用方须声明句柄变量并传其地址**：
 *        `XfContact con = XF_HANDLE_NULL;`
 *        `XfContact_Create(arena, &opts, &con);`
 *        ⚠ **与旧 `XfContact**` 形态的差别**：旧形参是「指向指针的指针」⇒
 *        调用方须声明**指针变量** `XfContact* p = &con;` 再传 `&p`
 *        （双指针绕行）；改后直接传 `&con` 即可。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；内存不足返回 XF_OOM。
 * @warning **arena 必须是历史级而不是步级**：用步级作用域会在每个增量后
 *          清掉接触历史，粘着/分离的迟滞判据随即失效，表现为"接触每步
 *          都从无接触重新开始"的幽灵缺陷。
 *       ⚠ **出参形态**：`XfContact` 是 `XfHandle`（`Core/Handle.h`
 *       的 64 位无符号整数）⇒ 本出参只写**句柄值**；句柄变量须**预先初始化
 *       为 `XF_HANDLE_NULL`**（失败不写出参 ⇒ 原值保持不变）。
 * @see XfContact_Destroy()
 */
XfStatus XfContact_Create(XfArena* arena, const XfContactOpts* opts,
                          XfContact* con);

/**
 * @brief 销毁接触集。**[INTERNAL]**
 * @param[in] con 接触集；NULL 为无操作。
 * @note 历史场随历史级作用域整体释放；本入口释放接触集自身与候选集缓存。
 * @see XfContact_Create()
 */
void XfContact_Destroy(XfContact* con);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                        失败状态码                                                               出参
 *   ------------------------- ------------------------------------------------------------------- --------
 *   XfContact_Create          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_OOM            保持原值
 *   XfContact_AddPair         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND 保持原值
 *   XfContact_DeriveStiffness XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfContact_Prepare         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfContact_Assemble        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_INVALID_DATA   保持原值
 *   XfContact_StateScan       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfContact_AskStats        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   ------------------------- ------------------------------------------------------------------- --------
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

#endif /* XF_FORM_CONTACT_H */
