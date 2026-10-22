/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Constraint.h
 *  模块:   form（L7） / constraint（约束施加与静力凝聚）
 *  职责:   SPC/DPC/MPC/RBE/刚性域/连接器的定义、凝聚策略选择与反力取数
 *          （`txt/XF/06_有限元离散与装配设计.md §8`、`txt/XF/08_接触与约束设计.md §3`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **MPC 与 tie 默认走静力凝聚而不是罚**（ADR-06-5）：罚参数依赖刚度尺度与
 *      网格密度——罚得不够则约束"漏"（结果偏软），罚得太多则矩阵病态且迭代
 *      不收敛，而这两条失败模式在工程上都真实发生过。静力凝聚是**精确**的：
 *      凝聚后系统与原系统在保留自由度上等价。
 *
 *      **凝聚的代价必须写进选择判据**：接触状态反复切换需要**重建**凝聚
 *      （每次切换一次 O(n_c) 三角分解），切换过频时凝聚反而更慢。故本头
 *      提供的是**判据函数**而不是无条件策略。
 *
 *      **SPC 在模式建立前施加**（XF 的优化）：在建立自由度映射时就把固定
 *      自由度算进编号，避免"建完模式再删行"——删行会让已建立的排序与符号
 *      分解全部作废，是"第一次求解快、第二次慢一个数量级"的常见原因。
 *
 *      **一般 MPC 的系数矩阵 T 是稀疏的**：只涉及少数自由度，若按稠密处理，
 *      一个 50 自由度的刚性域会要求 50×50 的稠密块。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data
 *  导出:   XfConstraintKind、XfRbeType、XfConstraintMethod、
 *          XfConstraintDesc、XfConstraint_Create、XfConstraint_AddSpc、
 *          XfConstraint_AddLinearMpc、XfConstraint_AddRigidRegion、
 *          XfConstraint_AddConnector、XfConstraint_ChooseMethod、
 *          XfConstraint_Apply、XfConstraint_AskReaction、XfConstraint_Destroy
 *  不变量: 同一自由度不得被两个 SPC 同时固定；刚性域的质心与坐标轴由几何
 *          唯一确定；凝聚后的系统与原系统在保留自由度上等价
 *  线程:   约束集 immutable（建立后只读）；凝聚矩阵由求解编排独占写
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B6：弱形式与约束契约）
 *      2026-10-20  rev2  **失败矩阵块补列散文已承诺的码**（G15-PM001 批 1C ·
 *                        裁定 165 ①）：`XfConstraint_Create` 行补 `XF_OOM`（散文
 *                        `:97` 已承诺「内存不足返回 XF_OOM」，矩阵漏列 ⇒ 调用方
 *                        无从知道会收到该码）⇒ 纯注释，ABI 快照不变。
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `235–245`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev4  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：
 *                    `XfConstraint_Create` 的出参由 `XfConstraint**` 改为
 *                    `XfConstraint*` ⇒ 散文同步写清调用范式与**旧形态差别**
 *                    （**破坏性变更**；版本提升与 ABI 重基线由负责人办理）
 *                    · **接口/字段/枚举成员/宏零变化**。
 *============================================================================*/
#ifndef XF_FORM_CONSTRAINT_H
#define XF_FORM_CONSTRAINT_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"

#ifdef __cplusplus
extern "C" {
#endif

// `XfConstraint` 的类型声明在 XF/Core/Entity.h（L0 唯一登记点），此处不重复

/// 约束种类
typedef enum XfConstraintKind : int {
    XF_CON_SPC        = 0,  ///< 单点约束（自由度固定到给定值）
    XF_CON_DPC        = 1,  ///< 位移约束（按方向约束，可给刚体运动量）
    XF_CON_MPC_LINEAR = 2,  ///< 一般线性多点头约束 `T·u = c`
    XF_CON_MPC_RIGID  = 3,  ///< 刚性域（一组节点共享刚体运动）
    XF_CON_MPC_RBE    = 4,  ///< 刚性梁单元式连接（RBE1/2/3）
    XF_CON_CONNECTOR  = 5   ///< 连接器（螺栓/焊缝/弹簧/铰接）
} XfConstraintKind;

/// 刚性梁类型（RBE 族）
typedef enum XfRbeType : int {
    XF_RBE1 = 0,  ///< 刚性：主节点全自由度带动从节点全部自由度
    XF_RBE2 = 1,  ///< 刚性：仅转动耦合（保留从节点平动自由）
    XF_RBE3 = 2   ///< 刚性：加权（分布权重可给）
} XfRbeType;

/// 约束施加策略（**判据函数的输出**，见文件头第二段）
typedef enum XfConstraintMethod : int {
    XF_CONMETHOD_DIRECT_ROW = 0,  ///< 直接稀疏行：把 MPC 系数行并入系统矩阵
    XF_CONMETHOD_STATIC_COND   = 1,  ///< 静力凝聚：消掉从自由度再回代（**默认**）
    XF_CONMETHOD_PENALTY       = 2   ///< 罚：仅在凝聚不可行时使用（不精确）
} XfConstraintMethod;

/// 约束集描述
typedef struct XfConstraintDesc {
    int32_t        structSize;  ///< **首字段，必须 == sizeof(XfConstraintDesc)**
    int64_t        dofNums;     ///< 约束前自由度总数
    XfDofMap       dofMap;      ///< 关联自由度映射（可空；仅诊断用）
    int32_t        reserveHint; ///< 预估条目数（仅影响首次分配块大小）
    int32_t        _pad0;       ///< 显式填充至 8 字节对齐
} XfConstraintDesc;

/**
 * @brief 创建约束集。[STABLE]
 * @param[in]  arena 作用域（约束数据与凝聚临时量在此）。
 * @param[in]  desc  约束集描述（structSize 须等于 sizeof(XfConstraintDesc)）。
 * @param[out] con   出参约束集（**整数句柄族出参**：形参 `XfConstraint*` 是
 *        「指向整数句柄的指针」）⇒ **调用方须声明句柄变量并传其地址**：
 *        `XfConstraint con = XF_HANDLE_NULL;`
 *        `XfConstraint_Create(arena, &desc, &con);`
 *        ⚠ **与旧 `XfConstraint**` 形态的差别**：旧形参是「指向指针的指针」⇒
 *        调用方须声明**指针变量** `XfConstraint* p = &con;` 再传 `&p`
 *        （双指针绕行）；改后直接传 `&con` 即可。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；内存不足返回 XF_OOM。
 * @note 约束集**建立后只读**：修改约束须重建集合。理由同上——已建立的
 *       模式与排序会因约束变化而失效，就地改必然留下不一致的派生态。
 *       ⚠ **出参形态**：`XfConstraint` 是 `XfHandle`（`Core/Handle.h`
 *       的 64 位无符号整数）⇒ 本出参只写**句柄值**；句柄变量须**预先初始化
 *       为 `XF_HANDLE_NULL`**（失败不写出参 ⇒ 原值保持不变）。
 * @see XfConstraint_Apply()
 */
XfStatus XfConstraint_Create(XfArena* arena, const XfConstraintDesc* desc,
                             XfConstraint* con);

/**
 * @brief 追加单点约束（固定自由度到给定值）。[STABLE]
 * @param[in] con    约束集。
 * @param[in] dofId  自由度号。
 * @param[in] value  目标值（SI：位移 m / 转角 rad / 温度 K，按场族而定）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；自由度已被固定返回
 *         `XF_MESH_DUPLICATE` 且不添加。
 * @note 重复固定**被拒而非覆盖**：同一自由度两个不同目标值是模型错误，
 *       静默取后者会让"我明明固定了 0"的困惑无从排查。
 * @see XfConstraint_AddLinearMpc()
 */
XfStatus XfConstraint_AddSpc(XfConstraint* con, int64_t dofId, double value);

/**
 * @brief 追加一般线性多点头约束 `T·u = c`（**T 稀疏**）。[STABLE]
 * @param[in] con   约束集。
 * @param[in] dofs  参与的自由度号数组（长度 `count`，**须严格升序**）。
 * @param[in] coef  系数数组（长度 `count`，无量纲）。
 * @param[in] rhs   右端项 `c`。
 * @param[in] count 条目数（≥2；1 条等价于单点约束）。
 * @return XF_OK；参数非法或 dofs 非升序返回 XF_BAD_PARAM；自由度越界返回
 *         `XF_MESH_NOT_FOUND` 且不添加。
 * @note **升序是硬要求**：它让同一约束在不同平台上的连通块分组与凝聚顺序
 *       一致，否则结果的舍入差异会让确定性门禁假红。
 * @see XfConstraint_ChooseMethod()
 */
XfStatus XfConstraint_AddLinearMpc(XfConstraint* con, const int64_t* dofs,
                                   const double* coef, double rhs,
                                   int32_t count);

/**
 * @brief 追加刚性域（一组节点共享刚体运动）。[STABLE]
 * @param[in] con   约束集。
 * @param[in] nodes 节点号数组（长度 `count`，**须升序**）。
 * @param[in] count 节点数（≥2）。
 * @param[in] type  刚性类型（RBE1/2/3）。
 * @return XF_OK；参数非法或 nodes 非升序返回 XF_BAD_PARAM 且不添加；
 *         节点号越界返回 `XF_MESH_NOT_FOUND`。
 * @note 质心与坐标轴由几何**唯一确定**，不取自用户输入——刚性域没有"参考
 *       坐标系"这个概念，让用户提供它只会引入人为的多解。
 * @see XfConstraint_AddLinearMpc()
 */
XfStatus XfConstraint_AddRigidRegion(XfConstraint* con, const int64_t* nodes,
                                     int32_t count, XfRbeType type);

/**
 * @brief 追加连接器（螺栓/焊缝/弹簧/铰）。[STABLE]
 * @param[in] con     约束集。
 * @param[in] nodeA   节点 A。
 * @param[in] nodeB   节点 B（可空；铰接单端时为 NULL）。
 * @param[in] axis    连接轴（3 元素；可空；传 NULL 表示按两节点连线自动取）。
 * @param[in] dofMask 位掩码（1=x, 2=y, 4=z, 8=rx, 16=ry, 32=rz）。
 * @param[in] stiff   连接刚度（SI N/m；弹簧与螺栓用；刚性连接传 0）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不添加。
 * @note 刚性连接器走**直接稀疏行**，弹簧走独立对角项：两者施加方式不同，
 *       混在一条路径里会让"弹簧数量"进入刚度矩阵的模式，改变排序结果。
 * @see XfConstraint_ChooseMethod()
 */
XfStatus XfConstraint_AddConnector(XfConstraint* con, int64_t nodeA,
                                   int64_t nodeB, const double axis[3],
                                   int32_t dofMask, double stiff);

/**
 * @brief 选择约束施加策略（**判据函数，编排期调用一次**）。[STABLE]
 * @param[in]  con          约束集。
 * @param[in]  slaveCount   从（被消去）自由度个数（contact 用对 slave 侧计数）。
 * @param[in]  condPivotMax 凝聚允许的最大主元条件数倒数下界（>0）。
 * @param[out] method       出参施加策略。
 * @param[out] rebuildRate  出参预计切换率（0..1；仅凝固有意义）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；无 MPC 条目返回
 *         `XF_MESH_NOT_FOUND`。
 * @note **判据（`06 篇 §8.3` 的经验阈，待实测校准）**：切换率 < 0.05 且
 *       凝聚块规模适中 ⇒ 静力凝聚；切换率高于阈值且条目少 ⇒ 直接稀疏行；
 *       凝聚块近奇异 ⇒ 罚（不精确，须在结果元数据中标记）。
 * @warning 阈值是经验值，**必须在结果元数据里记录实际选择**——否则同一模型
 *          换台机器（浮点差异改变条件数）可能走不同路径而不自知。
 * @see XfConstraint_Apply()
 */
XfStatus XfConstraint_ChooseMethod(XfConstraint* con, int64_t slaveCount,
                                   double condPivotMax,
                                   XfConstraintMethod* method,
                                   double* rebuildRate);

/**
 * @brief 施加约束到矩阵（**在装配模式建立后、解算前调用**）。[STABLE]
 * @param[in] asm    装配器（提供矩阵与行归属）。
 * @param[in] con    约束集。
 * @param[in] method 施加策略（由 `XfConstraint_ChooseMethod` 给出）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；与装配器自由度范围不符返回
 *         XF_WRONG_DOMAIN；凝聚块近奇异返回 XF_MATH_SINGULAR。
 * @note 直接稀疏行**会改变矩阵模式** ⇒ 必须在模式建立前已知全部 MPC 结构；
 *       运行期才发现的 MPC（如自适应刚性域）必须重建模式。
 * @warning 凝聚失败**不得**静默回退到罚：两条路径的物理结果不同，回退会让
 *          用户拿到"看起来能算、精度差一个量级"的结果。
 * @see XfConstraint_ChooseMethod()
 */
XfStatus XfConstraint_Apply(XfConstraint* con, void* asmb,
                            XfConstraintMethod method);

/**
 * @brief 取约束反力/反力矩。**[EVOLVING]**
 * @param[in]  con  约束集。
 * @param[in]  dofId 自由度号。
 * @param[out] r    出参反力（SI N 或 N·m，按场族）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 r；自由度不受约束返回
 *         `XF_MESH_NOT_FOUND`。
 * @note 标 [EVOLVING] 是因为**刚体域与 RBE 的反力分布口径**（力按面积加权
 *       还是按从节点个数均分）在实测前无法定稿；签名已冻结，分布策略可演进。
 * @see XfConstraint_Apply()
 */
XfStatus XfConstraint_AskReaction(XfConstraint* con, int64_t dofId,
                                  double* r);

/**
 * @brief 销毁约束集。**[INTERNAL]**
 * @param[in] con 约束集；NULL 为无操作。
 * @note 约束数据随作用域整体释放通常更合适；本入口用于长驻约束集的显式回收。
 * @see XfConstraint_Create()
 */
void XfConstraint_Destroy(XfConstraint* con);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                          失败状态码                                                               出参
 *   --------------------------- ------------------------------------------------------------------- --------
 *   XfConstraint_Create         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_OOM            保持原值
 *   XfConstraint_AddSpc         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_DUPLICATE 保持原值
 *   XfConstraint_AddLinearMpc   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND 保持原值
 *   XfConstraint_AddRigidRegion XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND 保持原值
 *   XfConstraint_AddConnector   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfConstraint_ChooseMethod   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND 保持原值
 *   XfConstraint_Apply          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW /                   保持原值
 *                               XF_MATH_SINGULAR / XF_WRONG_DOMAIN
 *   XfConstraint_AskReaction    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND 保持原值
 *   --------------------------- ------------------------------------------------------------------- --------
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

#endif /* XF_FORM_CONSTRAINT_H */
