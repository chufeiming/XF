/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Load.h
 *  模块:   form（L7） / load（载荷体系）
 *  职责:   集中/分布/压力/温度/重力/惯性/离心/预应力载荷的定义与合力归约
 *          （`txt/XF/06_有限元离散与装配设计.md §9`、`txt/XF/10_瞬态与显式动力学设计.md §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **载荷与场同构**：载荷不是"附加在方程右边的一个数组"，而是**场的外部
 *      源项**。这样做的收益是载荷可以被约束变换（刚体位移下载荷随动）、
 *      可以被增量推进（ramp）、可以被并行装配（按域归约）。
 *
 *      **集中力必须做面积/体积等效检查**：把 1 N 加在单个节点上，网格相关的
 *      局部应力尖峰会让牛顿在第一步就不收敛，而总力完全正确。XF 的做法是
 *      在集中载荷登记时给出**等效分布半径**（按邻接单元尺度自动取），并允许
 *      显式关闭——但关闭时必须显式声明，不能静默按尖峰处理。
 *
 *      **离心载荷与自重不是同一个源项**：离心力随半径变化且依赖转速平方，
 *      在刚化后其刚度贡献不来自应变能（是陀螺/循环项）。把它与自重混进
 *      同一个"体力"字段，会在陀螺系统里丢掉相位信息。
 *
 *      **预应力单独一类**：它进的是**初始应力场**（影响后续材料判断），
 *      而不是外部力向量——两者混用会让"释放预应力"得到零结果。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data
 *  导出:   XfLoadKind、XfLoadRef、XfLoadDesc、XfLoadResultant、
 *          XfLoad_Create、XfLoad_AddConcentrated、XfLoad_AddDistributed、
 *          XfLoad_AddPressure、XfLoad_AddThermal、XfLoad_AddGravity、
 *          XfLoad_AddInertia、XfLoad_AddCentrifugal、XfLoad_AddPrestress、
 *          XfLoad_Resultant、XfLoad_Destroy
 *  不变量: 每个载荷项的空间积分与解析合力一致（偏差 ≤ 1e-10 相对）；
 *          载荷 ramp 值恒 ∈ [0,1]；惯性载荷与外力的单位分别按质量/力给出
 *  线程:   载荷集 immutable（建立后只读）；ramp 因子由编排期求值后传入
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B6：弱形式与载荷契约）
 *      2026-10-20  rev4  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：
 *                    `XfLoad_Create` 的出参由 `XfLoad**` 改为 `XfLoad*`
 *                    ⇒ 散文同步写清调用范式与**旧形态差别**（**破坏性变更**；
 *                    版本提升与 ABI 重基线由负责人办理）
 *                    · **接口/字段/枚举成员/宏零变化**。
 *============================================================================*/
#ifndef XF_FORM_LOAD_H
#define XF_FORM_LOAD_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"

#ifdef __cplusplus
extern "C" {
#endif

// `XfLoad` 的类型声明在 XF/Core/Entity.h（L0 唯一登记点），此处不重复

/// 载荷种类
typedef enum XfLoadKind {
    XF_LOAD_CONCENTRATED  = 0,  ///< 集中力/力矩（节点）
    XF_LOAD_DISTRIBUTED   = 1,  ///< 分布体力（单元；恒定矢量或按边插值）
    XF_LOAD_PRESSURE      = 2,  ///< 面压力（法向为内法线；可带侧向偏置）
    XF_LOAD_THERMAL       = 3,  ///< 温度/热流（面传导与节点温度源）
    XF_LOAD_GRAVITY       = 4,  ///< 重力（体力；方向与大小分离给）
    XF_LOAD_INERTIA       = 5,  ///< 惯性力（体力；由质量与加速度导出）
    XF_LOAD_CENTRIFUGAL   = 6,  ///< 离心力（绕轴；∝ 转速²）
    XF_LOAD_PRESTRESS     = 7   ///< 预应力（**进初始应力场**，不是外力向量）
} XfLoadKind;

/// 载荷项引用（几何选区）
typedef struct XfLoadRef {
    int64_t        ids[64];    ///< 实体号数组（节点/单元/面，按 `kind` 解释）
    int32_t        count;      ///< 实体数（1..64）
    int32_t        _pad0;      ///< 显式填充至 8 字节对齐
} XfLoadRef;

/// 载荷项描述（**每个载荷项一条**，含自身的时间标度）
typedef struct XfLoadDesc {
    int32_t      structSize;  ///< **首字段，必须 == sizeof(XfLoadDesc)**
    XfLoadKind   kind;        ///< 载荷种类
    XfLoadRef    ref;         ///< 几何选区
    double       scale;       ///< 标度（SI：力 N / 压强 Pa / 体力 N/m³ / 温度 K）
    double       moment[3];   ///< 力矩/偏置向量（N·m / m / K；按 kind 解释）
    double       rampScale;   ///< 本项的 ramp 相对系数（1 = 跟随步 ramp）
    int32_t      _pad1;       ///< 显式填充至 8 字节对齐
} XfLoadDesc;

/// 合力归约结果（**验收用**：与解析解对账）
typedef struct XfLoadResultant {
    double force[3];    ///< 合力（SI N；预应力项恒 0）
    double moment[3];   ///< 对全局原点的合力矩（SI N·m）
    double scalar;      ///< 标量合（压强积分面积 / 温度源总量，按 kind）
    int32_t itemNums;   ///< 参与归约的载荷项数
    int32_t _pad0;      ///< 显式填充至 8 字节对齐
} XfLoadResultant;

/**
 * @brief 创建载荷集。[STABLE]
 * @param[in]  arena 作用域（载荷数据在此；随分析释放则用作业级作用域）。
 * @param[in]  cap   预估项数（0 = 由内核决定；仅影响首次分配块大小）。
 * @param[out] load  出参载荷集（**整数句柄族出参**：形参 `XfLoad*` 是
 *        「指向整数句柄的指针」）⇒ **调用方须声明句柄变量并传其地址**：
 *        `XfLoad load = XF_HANDLE_NULL;`
 *        `XfLoad_Create(arena, cap, &load);`
 *        ⚠ **与旧 `XfLoad**` 形态的差别**：旧形参是「指向指针的指针」⇒
 *        调用方须声明**指针变量** `XfLoad* p = &load;` 再传 `&p`
 *        （双指针绕行）；改后直接传 `&load` 即可。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；内存不足返回 XF_OOM。
 * @note ⚠ **出参形态**：`XfLoad` 是 `XfHandle`（`Core/Handle.h` 的
 *       64 位无符号整数）⇒ 本出参只写**句柄值**；句柄变量须**预先初始化为
 *       `XF_HANDLE_NULL`**（失败不写出参 ⇒ 原值保持不变）。
 * @see XfLoad_Destroy()
 */
XfStatus XfLoad_Create(XfArena* arena, int32_t cap, XfLoad* load);

/**
 * @brief 登记集中力/力矩（**按等效分布半径自动摊平**）。[STABLE]
 * @param[in] load    载荷集。
 * @param[in] node    节点号。
 * @param[in] force   力（SI N；3 分量）。
 * @param[in] moment  力矩（SI N·m；3 分量；可空）。
 * @param[in] spreadRadius 等效分布半径（SI m；0 = 自动按邻接单元尺度取）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不登记；节点越界返回
 *         `XF_MESH_NOT_FOUND`。
 * @note **默认摊平而不是只加一个节点**：单点力会产生与网格无关的应力尖峰，
 *       表现为"同样大小载荷不同网格结果差一个量级"。显式给 0 才允许尖峰，
 *       且该选择会进结果元数据。
 * @see XfLoad_AddDistributed()
 */
XfStatus XfLoad_AddConcentrated(XfLoad* load, int64_t node,
                                const double force[3], const double moment[3],
                                double spreadRadius);

/**
 * @brief 登记分布体力（单元集合）。[STABLE]
 * @param[in] load  载荷集。
 * @param[in] ref   单元号数组（**须升序**；长度 ≤ 64）。
 * @param[in] count 单元数（≥1）。
 * @param[in] body  体密度（SI N/m³；如密度×重力加速度）。
 * @return XF_OK；参数非法或 ref 非升序返回 XF_BAD_PARAM 且不登记；
 *         单元越界返回 `XF_MESH_NOT_FOUND`。
 * @note 升序是硬要求：它让载荷向量的装填顺序固定，从而并行归约的求和次序
 *       固定（确定性要求，见 `23 篇 §3`）。
 * @see XfLoad_AddGravity()
 */
XfStatus XfLoad_AddDistributed(XfLoad* load, const int64_t* ref, int32_t count,
                               const double body[3]);

/**
 * @brief 登记面压力。[STABLE]
 * @param[in] load    载荷集。
 * @param[in] faces   面号数组（**须升序**；长度 ≤ 64）。
 * @param[in] count   面数（≥1）。
 * @param[in] press   压强（SI Pa；**正号表示压向面内**）。
 * @param[in] offset  侧向偏置（SI m；用于压力中心偏移；可空）。
 * @return XF_OK；参数非法或 faces 非升序返回 XF_BAD_PARAM 且不登记；
 *         面越界返回 `XF_MESH_NOT_FOUND`。
 * @note 压力方向沿**面法向**，不做"自动判断压入还是拉出"——那个判断需要
 *       面的朝向信息，而网格文件里它经常是错的；让用户给带符号的压强更可靠。
 * @see XfLoad_AddThermal()
 */
XfStatus XfLoad_AddPressure(XfLoad* load, const int64_t* faces, int32_t count,
                            double press, const double offset[3]);

/**
 * @brief 登记热载荷（面热流或节点温度源）。[STABLE]
 * @param[in] load   载荷集。
 * @param[in] ids    节点号或面号数组（按 `isFlux` 解释；**须升序**）。
 * @param[in] count  实体数（≥1）。
 * @param[in] value  数值（SI：热流 W/m² 或温度 K）。
 * @param[in] isFlux 1 = 面热流；0 = 节点温度源。
 * @return XF_OK；参数非法或 ids 非升序返回 XF_BAD_PARAM 且不登记；
 *         实体越界返回 `XF_MESH_NOT_FOUND`。
 * @note 热载荷与力学载荷走**同一装配路径**的不同场族：耦合分析里温度是
 *       未知量而不是外力，用两条路径会让温度边界条件无法直接复用。
 * @see XfField_Boundary.h
 */
XfStatus XfLoad_AddThermal(XfLoad* load, const int64_t* ids, int32_t count,
                           double value, int32_t isFlux);

/**
 * @brief 登记重力（**方向与大小分离**，便于改方向不改模型）。[STABLE]
 * @param[in] load   载荷集。
 * @param[in] bodies 单元号数组（**须升序**；长度 ≤ 64）。
 * @param[in] count  单元数（≥1）。
 * @param[in] dir    重力方向（单位向量；**调用方保证归一**，本入口按其原值使用）。
 * @param[in] mag    重力加速度大小（SI m/s²；标准重力 9.80665）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不登记；单元越界返回
 *         `XF_MESH_NOT_FOUND`。
 * @note 体载荷 = 密度 × 方向 × 大小；密度由材料提供，本层不查材料。
 * @see XfLoad_AddInertia()
 */
XfStatus XfLoad_AddGravity(XfLoad* load, const int64_t* bodies, int32_t count,
                           const double dir[3], double mag);

/**
 * @brief 登记惯性力（**由质量与加速度导出，不是独立外力**）。[STABLE]
 * @param[in] load    载荷集。
 * @param[in] bodies  单元号数组（**须升序**；长度 ≤ 64）。
 * @param[in] count   单元数（≥1）。
 * @param[in] accel   加速度（SI m/s²；3 分量）。
 * @param[in] gravity 1 = 含重力；0 = 纯惯性加速度。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不登记；单元越界返回
 *         `XF_MESH_NOT_FOUND`。
 * @note 惯性力与外力的符号关系由控制方程约定：本层给的是**源项**，符号由
 *       求解编排决定，两者混用会得到"加速度方向反了"的假结果。
 * @see XfLoad_AddGravity()
 */
XfStatus XfLoad_AddInertia(XfLoad* load, const int64_t* bodies, int32_t count,
                           const double accel[3], int32_t gravity);

/**
 * @brief 登记离心力（绕轴；∝ 转速²）。[STABLE]
 * @param[in] load   载荷集。
 * @param[in] bodies 单元号数组（**须升序**；长度 ≤ 64）。
 * @param[in] count  单元数（≥1）。
 * @param[in] axis   转轴（3 元素；单位向量；**须过原点**）。
 * @param[in] omega  角速度（rad/s；**平方后进方程**，符号不敏感）。
 * @param[in] origin 转轴上一点（3 元素；用于求到轴的距离）。
 * @return XF_OK；参数非法或轴模长为零返回 XF_BAD_PARAM 且不登记。
 * @note 离心力在刚化后**不产生应变能**（它是位势里的坐标显式依赖项），
 *       故必须与内力分开装配，否则能量平衡检查会把旋转动能算成"外功"。
 * @see XfLoad_AddInertia()
 */
XfStatus XfLoad_AddCentrifugal(XfLoad* load, const int64_t* bodies,
                               int32_t count, const double axis[3], double omega,
                               const double origin[3]);

/**
 * @brief 登记预应力（**进初始应力场，不是外力向量**）。[STABLE]
 * @param[in] load  载荷集。
 * @param[in] kind  初始应力来源（0 = 给定常值；1 = 由平衡载荷反求）。
 * @param[in] value 常值应力（Voigt 6 分量，SI Pa；`kind`=1 时可空）。
 * @param[in] from  载荷项号（`kind`=1 时必填；由其平衡载荷反求）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不登记；`kind` 越界返回
 *         XF_BAD_PARAM。
 * @note 预应力必须单独走本入口：混入外力向量时"卸载"会得到零结果，而正确
 *       行为是卸载后保留初始应变、结果回到无应力状态。
 * @see XfLoad_AddGravity()
 */
XfStatus XfLoad_AddPrestress(XfLoad* load, int32_t kind, const double value[6],
                             int64_t from);

/**
 * @brief 合力归约（**验收用：与解析解对账**）。[STABLE]
 * @param[in]  load    载荷集。
 * @param[in]  factor  ramp 因子（0..1；1 = 全量）。
 * @param[out] res     出参合力与合矩。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 res；factor 非有限返回
 *         XF_OVERFLOW。
 * @note **归约按项号升序、按实体号升序**，跨域结果逐位一致（确定性要求）。
 * @warning 温度源项不贡献力，只更新 `scalar`；把温度源当力归约会得到
 *          量纲不对的"合力"。
 * @see XfLoadResultant
 */
XfStatus XfLoad_Resultant(XfLoad* load, double factor, XfLoadResultant* res);

/**
 * @brief 销毁载荷集。**[INTERNAL]**
 * @param[in] load 载荷集；NULL 为无操作。
 * @see XfLoad_Create()
 */
void XfLoad_Destroy(XfLoad* load);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_FORM_LOAD_H */
