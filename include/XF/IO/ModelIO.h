/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   ModelIO.h
 *  模块:   io（L12） / modelio（模型读写）
 *  职责:   分析模型（材料/边界/载荷/约束/步序列）的写出与读入
 *          （`txt/XF/05_网格与离散化设计.md §10`、`txt/XF/24_安全与健壮性设计.md §3`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **模型文件必须能独立复现一次分析**：网格之外的一切（单元族绑定、材料
 *      卡、边界条件、载荷、约束、步序列、收敛准则、并行域数）都要落盘。
 *      只存网格的"模型文件"在本行业里很常见，代价是结果无法复现。
 *
 *      **输入指纹是模型文件的一部分**：写出时对模型内容求哈希，读入时比对。
 *      没有它，"这个网格是不是当时那个网格"永远无法回答，而网格与模型的
 *      错配会给出看似合理的结果。
 *
 *      **注册表依赖必须随模型走**：模型引用了某个插件里的本构，读入时若该
 *      插件未加载，必须报"缺组件"而不是降级到默认本构——降级会让结果看起来
 *      正常而完全错误。
 *
 *      **单位显式**：模型文件的长度单位与网格文件的单位可以不同（网格用 mm、
 *      材料用 MPa 是常态），故两者各自的单位都要记录并在读入时统一到 SI。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、mesh/data,
 *          solver/analysis, io/stream
 *  导出:   XfModelFormat、XfModelIoLimits、XfModelIoStat、XfModelIO_Defaults、
 *          XfModelIO_Write、XfModelIO_Read、XfModelIO_AskStat
 *  不变量: 模型文件含输入指纹与 ABI 版本；读入的组件引用必须全部可解析；
 *          限额在分配之前判定
 *  线程:   写：ctx-confined；读：新建模型独占
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B11：数据交换契约）
 *      2026-10-20  rev2  G15 契约对账（裁定 165 批 1D）：失败矩阵块补列散文已
 *                          承诺的码（`XfModelIO_Read` 补 `XF_INVALID_DATA`）
 *                          · 码列随补列变宽并按样板重排（表头/分隔线/数据行/续行四者齐平）
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `147–154`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_IO_MODELIO_H
#define XF_IO_MODELIO_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Solver/core/Analysis.h"
#include "XF/IO/Stream.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 模型文件格式
typedef enum XfModelFormat : int {
    XF_MODELIO_XFM  = 0,  ///< XF 模型（二进制，**工作格式**：无损）
    XF_MODELIO_XFT  = 1,  ///< XF 模型文本（调试、版本对比用）
    XF_MODELIO_JSON = 2   ///< JSON（宿主集成用；双精度按十进制文本保精度）
} XfModelFormat;

/// 模型 IO 限额
typedef struct XfModelIoLimits {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfModelIoLimits)**
    int64_t  maxItems;     ///< 最大条目总数（材料卡/边界/载荷/约束之和）
    int64_t  maxCards;     ///< 最大材料卡数
    int64_t  maxSteps;     ///< 最大步数
    int32_t  maxNestDepth; ///< 最大嵌套深度（集合套集合）
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfModelIoLimits;

/// 模型 IO 统计
typedef struct XfModelIoStat {
    int64_t  bytes;        ///< 实际字节数
    int32_t  format;       ///< XfModelFormat 取值
    int32_t  matlCards;    ///< 材料卡数
    int32_t  bcs;          ///< 边界条件条目数
    int32_t  loads;        ///< 载荷条目数
    int32_t  constraints;  ///< 约束条目数
    int32_t  steps;        ///< 步数
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfModelIoStat;

/**
 * @brief 填充模型 IO 限额默认值。[STABLE]
 * @param[out] limits 出参限额。
 * @return XF_OK；limits 为 NULL 返回 XF_BAD_PARAM。
 * @see XfMeshIO_Defaults()
 */
XfStatus XfModelIO_Defaults(XfModelIoLimits* limits);

/**
 * @brief 写出模型。**[INTERNAL]**
 * @param[in]  stream 流句柄。
 * @param[in]  ana    分析句柄（模型的一切来源）。
 * @param[in]  mesh   关联网格（**网格本身不在此文件内**，只存指纹）。
 * @param[in]  format 文件格式。
 * @param[out] stat   出参统计（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；短写返回 `XF_IO_WRITE_FAILED`；
 *         超限返回 `XF_IO_BOMB`。
 * @note **网格只存指纹不存本体**：模型文件与网格文件分离是刻意的——大模型
 *       的网格通常远大于模型，且网格可能被多个模型共享。
 * @warning 写出的是**当前状态**：未提交的增量与试探态不落盘。
 * @see XfModelIO_Read()
 */
XfStatus XfModelIO_Write(XfStreamHandle stream, XfAnalysis ana, XfMesh mesh,
                         XfModelFormat format, XfModelIoStat* stat);

/**
 * @brief 读入模型。**[INTERNAL]**
 * @param[in]  arena 作用域（模型数据在其上分配）。
 * @param[in]  stream 流句柄。
 * @param[in]  mesh   关联网格（**指纹必须匹配**）。
 * @param[in]  format 文件格式。
 * @param[in]  limits 限额（可空 ⇒ 用默认值）。
 * @param[out] ana    出参分析句柄（步序列已建立，尚未运行）。
 * @return XF_OK；未注册流回调返回 `XF_IO_NO_STREAM`；格式不符返回
 *         `XF_IO_MALFORMED`；ABI 不符返回 XF_INVALID_DATA；**网格指纹不符
 *         返回 XF_INVALID_DATA**；缺组件返回 `XF_NOT_IMPLEMENTED`（MILD）；
 *         超限返回 `XF_IO_BOMB`。
 * @note **缺组件必须报错而不是降级**：降级到默认本构会让结果"看起来正常"
 *       而完全错误，这是模型文件最危险的失败模式。
 * @warning 失败时**不产生半个分析**：步序列要么全部建立，要么不建立。
 * @see XfModelIO_Write()
 */
XfStatus XfModelIO_Read(XfArena* arena, XfStreamHandle stream, XfMesh mesh,
                        XfModelFormat format, const XfModelIoLimits* limits,
                        XfAnalysis* ana);

/**
 * @brief 取最近一次模型 IO 统计。**[INTERNAL]**
 * @param[out] stat 出参统计（值拷贝）。
 * @return XF_OK；尚未发生 IO 返回 XF_NOT_IMPLEMENTED（MILD）且不写 stat。
 * @see XfModelIO_Write()
 */
XfStatus XfModelIO_AskStat(XfModelIoStat* stat);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                       失败状态码                                                                             出参
 *   ------------------------ --------------------------------------------------------------------------------- --------
 *   XfModelIO_Defaults       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                   保持原值
 *   XfModelIO_Write          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_BOMB / XF_IO_WRITE_FAILED 保持原值
 *   XfModelIO_Read           XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                   保持原值
 *                            XF_IO_BOMB / XF_IO_MALFORMED
 *                            XF_IO_NO_STREAM / XF_INVALID_DATA
 *   XfModelIO_AskStat        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                   保持原值
 *   ------------------------ --------------------------------------------------------------------------------- --------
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

#endif /* XF_IO_MODELIO_H */