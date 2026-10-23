/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Stream.h
 *  模块:   io（L12） / stream（流回调组与限额）
 *  职责:   宿主流回调的注册与读取、大小/深度/体积三重限额（防炸弹文件）
 *          （`txt/XF/24_安全与健壮性设计.md §3`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **内核不做文件 IO，只用宿主给的回调**：路径字符串、编码、换行、权限
 *      全是宿主语义；内核自己开文件就等于把平台细节钉死在求解器里，也
 *      让"在内存里跑一个模型不出盘"变得不可能。
 *
 *      **限额是默认开启的而不是可选项**：一个声称 10 亿单元的文本网格文件
 *      若被完全信任，会在解析阶段把进程内存吃光。XF 的处置是**限额先行**：
 *      实例数/递归深度/展开体积任一超限即拒绝并报 `XF_IO_BOMB`。
 *
 *      **限额值取"宿主可覆盖"而不是"内核写死"**：不同规模的分析需要不同
 *      限额，但默认值必须是安全的那个——即"不设限"永远不是默认值。
 *
 *      **流句柄不透明且由内核持有**：调用方不得缓存跨调用使用，回调期结束后
 *      缓冲区可能已被复用。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/entity
 *  导出:   XfStreamOp、XfStreamLimits、XfStreamReadFn、XfStreamWriteFn,
 *          XfStreamSeekFn、XfStreamCloseFn、XfStreamVtable、XfStream_Register,
 *          XfStream_Open、XfStream_Read、XfStream_Write,
 *          XfStream_Seek、XfStream_Tell、XfStream_Close、XfStream_AskLimits,
 *          XfStream_SetLimits
 *  不变量: 限额默认值非零（安全默认）；已打开流在关闭前有效；写入量受限额约束
 *  线程:   注册表 thread-safe；单个流 ctx-confined（**同一流不得并发读写**）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B11：数据交换契约）
 *      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `219–231`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-23  rev3  **散文层补齐 `XfStream_Close` 的失败语义**（PM003 全仓唯一一条 · 纯注释 · ABI 不变）：本头
 *                        失败矩阵块（本块 `231–243`；`XfStream_Close` 行 = `241`）给该入口列了三个码：
 *                        `XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW`；而该入口**没有 `@return` 散文**
 *                        ⇒ 只读 `@return` 的调用方拿不到任何失败语义 ⇒ 本次**只补散文、不改失败矩阵块**：
 *                        `@return` 逐个列出该行所列三个码（以矩阵行为准、不多不少）· 另加 `@note` 点明另两个
 *                        码由本块**共同纪律段**统一声明 · ⚠ **失败矩阵块一字未动**（内容与几何均未改）· 散文与
 *                        失败矩阵块同批（裁定 51③）· 纯注释 ⇒ 剥掉 C 注释后代码与 HEAD 逐字节相同 ⇒ ABI 零漂移。
 *============================================================================*/
#ifndef XF_IO_STREAM_H
#define XF_IO_STREAM_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Entity.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 流操作模式
typedef enum XfStreamOp : int {
    XF_STREAM_READ  = 0,  ///< 只读
    XF_STREAM_WRITE = 1   ///< 只写（**截断**）
} XfStreamOp;

/// 三重限额（**默认值非零，见文件头第二段**）
typedef struct XfStreamLimits {
    int32_t  structSize;    ///< **首字段，必须 == sizeof(XfStreamLimits)**
    int64_t  maxInstances;  ///< 单文件最大实例数（节点/单元/记录；防炸弹）
    int32_t  maxDepth;      ///< 最大嵌套/递归深度
    int64_t  maxBytes;      ///< 单文件最大字节数
    int64_t  maxExpand;     ///< 最大展开体积（文本→二进制的膨胀上限）
    int32_t  _pad0;         ///< 显式填充至 8 字节对齐
} XfStreamLimits;

/**
 * @brief 流读回调（宿主实现）。[STABLE]
 * @param[in]  ctx  流上下文，回调期有效。
 * @param[out] buf  目标缓冲。
 * @param[in]  size 请求字节数。
 * @return 实际读到的字节数；0 表示结束；负值表示错误（转成状态码）。
 */
typedef int64_t (*XfStreamReadFn)(void* ctx, void* buf, int64_t size);

/**
 * @brief 流写回调（宿主实现）。[STABLE]
 * @param[in] ctx   流上下文，回调期有效。
 * @param[in] buf   数据缓冲。
 * @param[in] size  字节数。
 * @return 实际写出的字节数；小于请求即短写（内核报 `XF_IO_WRITE_FAILED`）。
 */
typedef int64_t (*XfStreamWriteFn)(void* ctx, const void* buf, int64_t size);

/**
 * @brief 流定位回调（宿主实现；返回负值表示错误）。[STABLE]
 * @param[in]  ctx  流上下文，回调期有效。
 * @param[in]  off  偏移量（字节；负值表示从尾部）。
 * @param[in]  whence 基准（0 = 起点；1 = 当前；2 = 末尾）。
 * @return 定位后的绝对位置；负值表示错误。
 */
typedef int64_t (*XfStreamSeekFn)(void* ctx, int64_t off, int32_t whence);

/**
 * @brief 流关闭回调（宿主实现）。[STABLE]
 * @param[in] ctx 流上下文，回调期有效。
 */
typedef void (*XfStreamCloseFn)(void* ctx);

/**
 * @brief 流能力表（**ABI：只在末尾追加**）。[STABLE]
 * @note 结构体成员用 `///<` 尾随注释。宿主按需注入内核所需的最小集合：
 *       只读流可以不提供写回调。
 */
typedef struct XfStreamVtable {
    int32_t       structSize;  ///< **首字段，必须 == sizeof(XfStreamVtable)**
    void*         ctx;         ///< 宿主私有上下文（创建时给定）
    XfStreamReadFn  read;      ///< 读回调（可空 ⇒ 不可读）
    XfStreamWriteFn write;     ///< 写回调（可空 ⇒ 不可写）
    XfStreamSeekFn  seek;      ///< 定位回调（可空 ⇒ 顺序流）
    XfStreamCloseFn close;     ///< 关闭回调（可空 ⇒ 无需清理）
} XfStreamVtable;

/**
 * @brief 注册流回调（**进程级，一次性**）。[STABLE]
 * @param[in] vt  流能力表（structSize 须等于 sizeof(XfStreamVtable)）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；未注册返回 `XF_IO_NO_STREAM`。
 * @note 未注册流回调时**所有 IO 入口返回 `XF_IO_NO_STREAM`**，而不是自行开
 *       文件或静默跳过——宿主集成问题必须显式暴露。
 * @warning 必须在任何 IO 发生前调用；表与 ctx 的生命周期须覆盖全部 IO。
 * @see XfStream_Open()
 */
XfStatus XfStream_Register(const XfStreamVtable* vt);

/**
 * @brief 打开流（**由宿主负责实际打开**）。[STABLE]
 * @param[in]  path  路径（宿主字符串，仅本次调用期有效）。
 * @param[in]  op    操作模式。
 * @param[out] stream 出参流句柄。
 * @return XF_OK；未注册回调返回 `XF_IO_NO_STREAM`；宿主打开失败返回
 *         `XF_IO_OPEN_FAILED`；超出限额返回 `XF_IO_BOMB`。
 * @note 写模式**截断**：这是显式选择，不做"存在则拒绝"的保护——批处理里
 *       覆盖上一轮结果是常规操作，静默拒绝反而更糟。
 * @see XfStreamVtable
 */
XfStatus XfStream_Open(const char* path, XfStreamOp op, XfStreamHandle* stream);

/**
 * @brief 读。**[INTERNAL]**
 * @param[in]  stream 流句柄。
 * @param[out] buf    目标缓冲。
 * @param[in]  size   请求字节数。
 * @param[out] got    出参实际读到的字节数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；短读不报错（由上层判定格式）；
 *         超过限额返回 `XF_IO_BOMB`。
 * @warning [INTERNAL]：解析器不得跨调用缓存缓冲区指针。
 * @see XfStream_Open()
 */
XfStatus XfStream_Read(XfStreamHandle stream, void* buf, int64_t size,
                       int64_t* got);

/**
 * @brief 写。**[INTERNAL]**
 * @param[in] stream 流句柄。
 * @param[in] buf    数据缓冲。
 * @param[in] size   字节数。
 * @param[out] put   出参实际写出的字节数（可空）。
 * @return XF_OK；短写返回 `XF_IO_WRITE_FAILED`；超过限额返回 `XF_IO_BOMB`。
 * @note 短写即失败：部分写入的文件是**不可信产物**，继续写只会让损坏扩散。
 * @see XfStream_Open()
 */
XfStatus XfStream_Write(XfStreamHandle stream, const void* buf, int64_t size,
                        int64_t* put);

/**
 * @brief 定位（**顺序流可跳过**）。**[INTERNAL]**
 * @param[in]  stream 流句柄。
 * @param[in]  off    偏移量（字节）。
 * @param[in]  whence 基准（0 = 起点；1 = 当前；2 = 末尾）。
 * @param[out] pos    出参定位后的绝对位置（可空）。
 * @return XF_OK；流不支持定位返回 `XF_IO_UNSUPPORTED`（MILD）。
 * @see XfStream_Open()
 */
XfStatus XfStream_Seek(XfStreamHandle stream, int64_t off, int32_t whence,
                       int64_t* pos);

/**
 * @brief 取当前位置。**[INTERNAL]**
 * @param[in]  stream 流句柄。
 * @param[out] pos    出参当前位置（字节）。
 * @return XF_OK；流不支持定位返回 `XF_IO_UNSUPPORTED`（MILD）且不写 pos。
 * @see XfStream_Seek()
 */
XfStatus XfStream_Tell(XfStreamHandle stream, int64_t* pos);

/**
 * @brief 关闭流。**[INTERNAL]**
 * @param[in] stream 流句柄；空句柄为无操作。
 * @return XF_OK（空句柄的无操作同样返 XF_OK）；参数非法返回 XF_BAD_PARAM；
 *         能力未落地返回 XF_NOT_IMPLEMENTED；其余**契约位**失败码（`XF_OVERFLOW`）
 *         见失败矩阵块该行。
 * @note 失败码承诺**以失败矩阵块该行为准**（该行共三个码：参数类一个，另两个由本块
 *       **共同纪律段**统一声明）⇒ 此处逐个列出，使只读 `@return` 的调用方不必跳转
 *       失败矩阵块即可拿到全部失败语义。⚠ 本头当前为**桩期**（实现恒返
 *       `XF_NOT_IMPLEMENTED`）⇒ 另两个码是**契约位**（将来实现后可达），**不是**当前可达分支。
 * @warning 关闭后**所有已取得的缓冲区指针失效**：宿主可能在关闭时回收缓冲。
 * @see XfStream_Open()
 */
XfStatus XfStream_Close(XfStreamHandle stream);

/**
 * @brief 取当前限额（**安全默认值**）。[STABLE]
 * @param[out] limits 出参限额。
 * @return XF_OK；limits 为 NULL 返回 XF_BAD_PARAM。
 * @note 返回值**永远非零**：限额被关闭是不可达状态。
 * @see XfStreamLimits
 */
XfStatus XfStream_AskLimits(XfStreamLimits* limits);

/**
 * @brief 覆盖限额（**进程级，求解开始前**）。[STABLE]
 * @param[in] limits 新限额（任一字段为 0 表示**保持默认值**，不是"无限制"）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；已在求解中返回 XF_WRONG_DOMAIN。
 * @note **0 表示"用默认"而不是"不限制"**：让"关闭防护"成为一个需要
 *       特殊取值的选择，而不是把 0 当作自然值。
 * @see XfStream_AskLimits()
 */
XfStatus XfStream_SetLimits(const XfStreamLimits* limits);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                 失败状态码                                                                             出参
 *   ------------------ --------------------------------------------------------------------------------- --------------
   XfStream_Register    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_NO_STREAM                 保持原值
   XfStream_Open        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                   保持原值
                        XF_IO_BOMB / XF_IO_NO_STREAM
                        XF_IO_OPEN_FAILED
   XfStream_Read        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_BOMB                      保持原值
   XfStream_Write       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_BOMB / XF_IO_WRITE_FAILED 保持原值
   XfStream_Seek        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_UNSUPPORTED               保持原值
   XfStream_Tell        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_UNSUPPORTED               保持原值
   XfStream_Close       XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                   保持原值
   XfStream_AskLimits   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                   保持原值
   XfStream_SetLimits   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_WRONG_DOMAIN                 保持原值
 *   ------------------ --------------------------------------------------------------------------------- --------------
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

#endif /* XF_IO_STREAM_H */