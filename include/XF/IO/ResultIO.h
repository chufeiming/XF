/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   ResultIO.h
 *  模块:   io（L12） / resultio（结果写出：VTK / HDF5 / XCR）
 *  职责:   结果写出（三格式）、按需输出与量级过滤、校验和
 *          （`txt/XF/15_后处理与结果模型设计.md §5 §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **XCR 是归档与工作格式，VTK/HDF5 是交换格式**：XCR 无损保存内部结构
 *      （自由度编号、单元连接、元数据）并支持随机访问单步单量；VTK/HDF5
 *      是生态入口。三者并存不互相替代——这与 XK 的 XKFormat/STEP 双轨是同一判断。
 *
 *      **每块都要有校验和**：大结果文件用单精度存储以省一半体积，代价是
 *      位翻转不可察觉。CRC32 逐块校验让"损坏"变成"可检出的损坏"。
 *
 *      **I/O 优化绝不影响计算结果**：异步写、缓冲大小、是否压缩都只改变耗时。
 *      确定性门禁须在"开/关压缩"两种配置下各跑一次并断言结果逐位一致。
 *
 *      **按需输出是默认**：用户只要位移时不必写应力——这在显式分析里能把
 *      输出时间从数十个百分点降到几秒。输出本身常吃掉显式分析 30% 以上时间。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、field/data,
 *          post/result, io/stream
 *  导出:   XfResultFormat、XfResultStoreKind、XfResultIoOpts、XfResultIoStat、
 *          XfResultIO_Defaults、XfResultIO_Open、XfResultIO_WriteStep、
 *          XfResultIO_Close、XfResultIO_AskStat
 *  不变量: 每块带校验和；XCR 的段大小与顺序固定（同分析 → 逐字节相同）；
 *          过滤只影响**写出**内容，不影响计算
 *  线程:   写：ctx-confined；同一写出器不可并发写
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B11：数据交换契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `158–164`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_IO_RESULTIO_H
#define XF_IO_RESULTIO_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Field/Field.h"
#include "XF/Post/Result.h"
#include "XF/IO/Stream.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 结果文件格式
typedef enum XfResultFormat : int {
    XF_RESIO_XCR  = 0,  ///< XF 自有（**归档/工作格式**：无损、可随机访问）
    XF_RESIO_VTK  = 1,  ///< VTK（交换格式：ParaView/CFD-Post 直读）
    XF_RESIO_HDF5 = 2,  ///< HDF5（交换格式：大结果生态）
    XF_RESIO_TEXT = 3   ///< ASCII（调试与人工检查；**大结果禁用**）
} XfResultFormat;

/// 场数据存储精度
typedef enum XfResultStoreKind : int {
    XF_STORE_F64 = 0,  ///< 双精度（默认；体积大一倍）
    XF_STORE_F32 = 1   ///< 单精度 + 逐块校验和（**大结果推荐**）
} XfResultStoreKind;

/// 结果写出选项
typedef struct XfResultIoOpts {
    int32_t           structSize;   ///< **首字段，必须 == sizeof(XfResultIoOpts)**
    XfResultFormat    format;       ///< 文件格式
    XfResultStoreKind store;        ///< 存储精度
    int32_t           compress;     ///< 1 = 压缩（**不影响结果**，只影响耗时）
    int32_t           asyncWrite;   ///< 1 = 异步写线程（**不影响结果**）
    double            filterThresh; ///< 量级过滤阈值（低于此的单元不写；0 = 不过滤）
    double            unitScale;    ///< 长度单位相对 SI 的比（mm 建模 = 1e-3）
    int32_t           writeMeta;    ///< 1 = 写元数据（含 field_def 口径）
    int32_t           _pad0;        ///< 显式填充至 8 字节对齐
} XfResultIoOpts;

/// 结果写出统计
typedef struct XfResultIoStat {
    int64_t  bytes;        ///< 实际字节数
    int64_t  steps;        ///< 写出的步数
    int64_t  items;        ///< 写出的场分量总数
    int32_t  format;       ///< XfResultFormat 取值（复述）
    int32_t  filtered;     ///< 被量级过滤掉的单元数
    int32_t  checksumBad;  ///< 写后校验失败次数（恒 0；非 0 即产物不可信）
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
} XfResultIoStat;

/**
 * @brief 填充结果写出选项默认值。[STABLE]
 * @param[out] opts 出参选项（structSize 须等于 sizeof(XfResultIoOpts)）。
 * @return XF_OK；opts 为 NULL 返回 XF_BAD_PARAM。
 * @note 默认取 XCR + 双精度 + 不压缩 + **不过滤**。不过滤是默认而不是
 *       过滤：过滤会让"某个区域的场消失了"，而阈值该由用户按物理量级定。
 * @see XfResultIO_Open()
 */
XfStatus XfResultIO_Defaults(XfResultIoOpts* opts);

/**
 * @brief 打开结果写出器。**[INTERNAL]**
 * @param[in]  stream 流句柄（宿主已按写出模式打开）。
 * @param[in]  res    结果集（提供元数据与网格）。
 * @param[in]  opts   写出选项（structSize 须等于 sizeof(XfResultIoOpts)）。
 * @param[out] writer 出参写出器句柄。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；流不可写返回
 *         `XF_IO_UNSUPPORTED`（MILD）；格式未支持返回 XF_NOT_IMPLEMENTED。
 * @note **元数据必须在打开时就写**：步数据写出后才补元数据的做法，会在
 *       中途崩溃时留下一个没有口径说明的结果文件。
 * @see XfResultIO_Defaults()
 */
XfStatus XfResultIO_Open(XfStreamHandle stream, XfResult res,
                         const XfResultIoOpts* opts, XfHandle* writer);

/**
 * @brief 写出一个结果步。**[INTERNAL]**
 * @param[in] writer 写出器句柄。
 * @param[in] res    结果集。
 * @param[in] index  结果步序号。
 * @param[in] fields 场数组（长度 ≥ 1；按需给：只给要写的量即可）。
 * @param[in] count  场个数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；短写返回 `XF_IO_WRITE_FAILED`。
 * @note **按需输出**：未列出的场不写。这在显式分析里是最大的 IO 节省来源。
 * @warning 异步写模式下返回值只保证"已进入写队列"；需要确认落盘必须先关闭。
 * @see XfResultIO_Close()
 */
XfStatus XfResultIO_WriteStep(XfHandle writer, XfResult res, int64_t index,
                              XfField* fields, int32_t count);

/**
 * @brief 关闭写出器（**刷盘并校验**）。**[INTERNAL]**
 * @param[in] writer 写出器句柄。
 * @param[out] stat   出参统计（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；刷盘失败返回
 *         `XF_IO_WRITE_FAILED`；校验和不符返回 `XF_IO_WRITE_FAILED`。
 * @note **关闭时才做最终校验**：部分写入的文件是不可信产物，必须在这里
 *       拦住——写完就返回成功的语义会让损坏文件被当成正常结果使用。
 * @see XfResultIO_Open()
 */
XfStatus XfResultIO_Close(XfHandle writer, XfResultIoStat* stat);

/**
 * @brief 取最近一次写出统计。**[INTERNAL]**
 * @param[out] stat 出参统计（值拷贝）。
 * @return XF_OK；尚未写出返回 XF_NOT_IMPLEMENTED（MILD）且不写 stat。
 * @see XfResultIO_Close()
 */
XfStatus XfResultIO_AskStat(XfResultIoStat* stat);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                                                出参
 *   ------------------ -------------------------------------------------------------------- --------------------
   XfResultIO_Defaults  XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
   XfResultIO_Open      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_UNSUPPORTED  保持原值
   XfResultIO_WriteStep XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_WRITE_FAILED 保持原值
   XfResultIO_Close     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_WRITE_FAILED 保持原值
   XfResultIO_AskStat   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   ------------------ -------------------------------------------------------------------- --------------------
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

#endif /* XF_IO_RESULTIO_H */