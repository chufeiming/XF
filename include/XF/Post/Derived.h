/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Derived.h
 *  模块:   post（L9） / derived（派生量目录与口径）
 *  职责:   派生量注册/求值、**四项口径的强制显式声明**、目录查询
 *          （`txt/XF/15_后处理与结果模型设计.md §2.3 §3`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **四个口径字段一律无默认值，缺省即报错**（`15 篇 §2.3` 的硬契约）：
 *      插值位置、平均方式、厚度方向、时间点。同一模型的 von Mises 应力在
 *      两家软件里差几个百分点的根源几乎全在这四项；而工业软件普遍让用户
 *      "选一个默认"，于是没人知道另一个软件的默认是什么。
 *
 *      **宁可让用户明确一次，也不给隐含假设**：工程判断不能有隐含假设。
 *      派生量求值失败返回 `XF_BAD_PARAM` 而不是"悄悄用默认值算一个"。
 *
 *      **口径写进结果元数据而不是只在日志里**：日志会丢，结果文件会进版本库。
 *
 *      **派生量目录是可注册的**：第三方量（应力归一化、损伤参数、寿命指标）
 *      与内建量走同一注册路径，否则每加一个量就要改后处理层。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、mesh/data、
 *          field/data, math/value
 *  导出:   XfInterpMode、XfAveraging、XfThicknessDir、XfTimeSel、XfDerivedSpec、
 *          XfDerivedInfo、XfDerivedEvalFn、XfDerived_Register、
 *          XfDerived_AskInfo、XfDerived_Evaluate、XfDerived_Catalog、
 *          XfDerived_Destroy
 *  不变量: 口径四项**恒非零**（枚举 0 不代表"默认"，而是"未声明"）；同一
 *          派生量在不同口径下的结果允许不同但**必须可由元数据区分**
 *  线程:   目录 immutable（注册后只读）；求值无共享状态
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B8：结果模型契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `187–192`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_POST_DERIVED_H
#define XF_POST_DERIVED_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Math/Value.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 插值位置口径（**0 = 未声明，不是"默认"**）
typedef enum XfInterpMode : int {
    XF_INTERP_NONE       = 0,  ///< **未声明**（求值入口据此拒绝）
    XF_INTERP_GP         = 1,  ///< 积分点原值（不外插；峰值最真但不便绘图）
    XF_INTERP_NODAL_EXT  = 2,  ///< 节点外插（**可超调，峰值可能偏高**）
    XF_INTERP_NODAL_AVG  = 3,  ///< 节点平均（面积/体积加权）
    XF_INTERP_CELL       = 4   ///< 单元中心（体单元恒等映射）
} XfInterpMode;

/// 平均方式口径
typedef enum XfAveraging : int {
    XF_AVE_NONE          = 0,  ///< **未声明**
    XF_AVE_PLAIN         = 1,  ///< 算术平均（简单但偏向中心）
    XF_AVE_AREA          = 2,  ///< 面积加权
    XF_AVE_VOLUME        = 3,  ///< 体积加权
    XF_AVE_EDGE_MID      = 4,  ///< 边中点法（二次单元更平滑）
    XF_AVE_IGAUSS_WEIGHT = 5   ///< 积分点权加权（最贴合有限元含义）
} XfAveraging;

/// 厚度方向口径（**壳单元的关键分歧点**）
typedef enum XfThicknessDir : int {
    XF_THICK_NONE      = 0,  ///< **未声明**
    XF_THICK_EXCLUDE   = 1,  ///< 不含厚度方向（只算中面）
    XF_THICK_INCLUDE   = 2,  ///< 含厚度方向（跨层积分）
    XF_THICK_TOP_BOT    = 3   ///< 分别取上/下表面（输出两份）
} XfThicknessDir;

/// 时间点选择口径
typedef enum XfTimeSel : int {
    XF_TIME_NONE        = 0,  ///< **未声明**
    XF_TIME_LAST        = 1,  ///< 末步
    XF_TIME_PEAK        = 2,  ///< 峰值步（按何量取峰值须在名字里说明）
    XF_TIME_RANGE_INTEG = 3,  ///< 区间积分（循环历程评估）
    XF_TIME_RANGE_AVG   = 4   ///< 区间平均
} XfTimeSel;

/// 派生量求值规格（**四项口径必填，无默认值**）
typedef struct XfDerivedSpec {
    int32_t         structSize;   ///< **首字段，必须 == sizeof(XfDerivedSpec)**
    XfInterpMode    interpMode;   ///< 插值位置口径
    XfAveraging     averaging;    ///< 平均方式口径
    XfThicknessDir  thicknessDir; ///< 厚度方向口径
    XfTimeSel       timeSel;      ///< 时间点选择口径
    double          timeLo;       ///< 区间下界（SI s；区间口径时必填）
    double          timeHi;       ///< 区间上界（SI s；区间口径时必填）
    int32_t         itemNums;     ///< 输出分量数（1..6）
    int32_t         _pad0;        ///< 显式填充至 8 字节对齐
} XfDerivedSpec;

/// 派生量描述（**只读静态数据**，进结果元数据）
typedef struct XfDerivedInfo {
    int32_t        structSize;  ///< **首字段，必须 == sizeof(XfDerivedInfo)**
    int32_t        itemNums;    ///< 输出分量数
    int32_t        loc;         ///< 结果挂载位置（XfFieldLoc 取值）
    int32_t        allowThick; ///< 1 = 支持厚度方向口径
    int32_t        allowTime;  ///< 1 = 支持区间口径
    const char*    name;        ///< 稳定名（如 "mises"；恒非 NULL，不释放）
    const char*    unit;        ///< 单位串（恒非 NULL，不释放）
    const char*    formula;     ///< 公式文本（供报告复现；恒非 NULL）
} XfDerivedInfo;

/// 派生量求值（**只读输入，写调用方缓冲**）
typedef int32_t (*XfDerivedEvalFn)(void* ctx, const XfDerivedSpec* spec,
                                   const XfField* input, double* out);

/**
 * @brief 注册派生量（进程级，一次性）。[STABLE]
 * @param[in] info 描述（structSize 须等于 sizeof(XfDerivedInfo)）。
 * @param[in] eval 求值函数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；同名重复注册返回 XF_BAD_PARAM。
 * @note 同名重复**被拒而非覆盖**：覆盖会让"两个插件都定义 mises"静默取后者，
 *       而用户以为自己覆盖了前者——结果仍然能算，只是数字变了。
 * @note `formula` 字段是**可复现性的一部分**：报告里必须能印出公式，
 *       否则"这个应力是怎么算的"永远要靠猜。
 * @see XfDerived_AskInfo()
 */
XfStatus XfDerived_Register(const XfDerivedInfo* info, XfDerivedEvalFn eval);

/**
 * @brief 取派生量描述（**只读视图**）。[STABLE]
 * @param[in]  name 派生量名。
 * @param[out] info 出参描述（**只读，禁止改写**）。
 * @return XF_OK；name 为 NULL 返回 XF_BAD_PARAM；未注册返回
 *         XF_NOT_IMPLEMENTED（MILD，可换量名重试）且不写 info。
 * @see XfDerived_Register()
 */
XfStatus XfDerived_AskInfo(const char* name, const XfDerivedInfo** info);

/**
 * @brief 求值派生量（**口径缺省即报错**）。[STABLE]
 * @param[in]  ctx  后处理上下文（结果集 + 网格）。
 * @param[in]  name 派生量名。
 * @param[in]  spec 规格（**四项口径必须全部非"未声明"**）。
 * @param[out] out  出参数值（长度 = `info->itemNums`；单位见 `info->unit`）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写出参；**任一口径未声明返回
 *         XF_BAD_PARAM 且不写出参**；派生量未注册返回 XF_NOT_IMPLEMENTED。
 * @note **本函数不会给任何口径兜底**：缺省即报错是契约的一部分，不是缺陷。
 *       若确需默认值，调用方应显式写入那个值并承担口径责任。
 * @warning 失败时 out 保持调用方原值——派生量结果常被直接写进报告，
 *          半成品数字比报错危险得多。
 * @see XfDerivedSpec
 */
XfStatus XfDerived_Evaluate(void* ctx, const char* name,
                            const XfDerivedSpec* spec, double* out);

/**
 * @brief 枚举派生量目录（**按名字升序，保证可复现的清单**）。[STABLE]
 * @param[out] names 出参名字数组（内核只读常量串，**禁止改写或释放**）。
 * @param[out] count 出参条目数（可空）。
 * @param[in]  cap   数组容量（元素个数）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；容量不足返回 `XF_OVERFLOW`
 *         且**写出实际条目数**（调用方据此扩容重试）。
 * @note 目录随注册变化；XF 的派生量数量是几十量级，一次性取全比按需查询更省。
 * @see XfDerived_Register()
 */
XfStatus XfDerived_Catalog(const char** names, int32_t cap, int32_t* count);

/**
 * @brief 销毁派生量句柄。**[INTERNAL]**
 * @param[in] derived 派生量句柄；NULL 为无操作。
 * @note 派生量描述是注册表级静态数据，不随本句柄释放——句柄只表示
 *       "某次求值的上下文绑定"。
 * @see XfDerived_Evaluate()
 */
void XfDerived_Destroy(XfDerived* derived);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                           出参
 *   ------------------ ----------------------------------------------- --------------------
   XfDerived_Register   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfDerived_AskInfo    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfDerived_Evaluate   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
   XfDerived_Catalog    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW 保持原值
 *   ------------------ ----------------------------------------------- --------------------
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

#endif /* XF_POST_DERIVED_H */