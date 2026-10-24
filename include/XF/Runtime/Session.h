/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Session.h
 *  模块:   runtime（L11） / session（会话·作业·检查点与重启）
 *  职责:   会话与作业生命周期、检查点写出与重启、资源回收
 *          （`txt/XF/02_分层架构与数据流.md §8`、`txt/XF/24_安全与健壮性设计.md §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **检查点必须包含足以逐位复现的完整状态**：包括并行域数、容差体系、
 *      材料历史、接触历史与上一收敛解。只存位移是不够的——只存位移的重启
 *      会在材料有历史状态时给出**不同的**续算结果，而用户以为在续算。
 *
 *      **检查点写入的时机是"步末已提交增量之后"**，不是"任意时刻"：增量内
 *      的中间状态包含未收敛的试探解与材料试探态，写出来无法安全恢复。
 *
 *      **会话是资源的唯一回收边界**：会话内的一切（分析、结果、并行池）
 *      都在 `XfSession_Destroy` 时按依赖序回收。跨会话持有内核对象是 XF
 *      明确禁止的用法——它让"谁释放、谁拥有"变成调用方的隐性责任。
 *
 *      **重启必须先校验 ABI 与输入指纹**：不匹配时拒绝重启并给出明确消息，
 *      而不是尽力恢复出一份看似能跑、实则错误的状态。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、core/thread,
 *          solver/analysis
 *  导出:   XfSessionCfg、XfJobCfg、XfCheckpointInfo、XfSession_Create、
 *          XfSession_RegisterJob、XfSession_RunJob、XfSession_SaveCheckpoint、
 *          XfSession_AskCheckpoint、XfSession_Restart、XfSession_Destroy,
 *          XfCheckpoint_Destroy
 *  不变量: 检查点的输入指纹与 ABI 必须与创建它时一致；会话销毁后一切内核
 *          对象失效；作业不可在会话外运行
 *  线程:   会话 thread-safe（加作业内部加锁）；作业 ctx-confined
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B10：运行时契约）
 *      2026-10-20  rev2  G15 契约对账（裁定 165 批 1B）：失败矩阵块补列散文已
 *                          承诺的码（`XfSession_Create` 补 `XF_OOM` ·
 *                          `XfSession_Restart` 补 `XF_INVALID_DATA`）· 撤
 *                          `XfSession_SaveCheckpoint` 散文中「磁盘满 ⇒
 *                          `XF_OOM`」的错误承诺（磁盘满归 `XF_IO_WRITE_FAILED`）
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `198–207`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev4  **散文补齐参数检查分支**（`XfSession_AskCheckpoint`）：
 *                        该入口收 (sess, path, info) 三个指针，失败矩阵块已列
 *                        `XF_BAD_PARAM` 而散文只列了数据相关分支（路径不可达 /
 *                        畸形 / 校验和不符）⇒ 只读 `@return` 的调用方会漏掉参数
 *                        非法分支 ⇒ 本次**只补散文**：`@return` 补 `XF_BAD_PARAM`，
 *                        另加一条 `@note` 点明本行另列的 `XF_NOT_IMPLEMENTED` ·
 *                        `XF_OVERFLOW` 由本块的**共同纪律段**统一声明。
 *                        ⚠ **矩阵块一字未动**（内容与几何均未改）· 纯注释 ·
 *                        ABI 零漂移（`abi.py --check` 快照一致）。
 *============================================================================*/
#ifndef XF_RUNTIME_SESSION_H
#define XF_RUNTIME_SESSION_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Core/Thread.h"
#include "XF/Solver/core/Analysis.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 会话配置（**进程内的一次运行**）
typedef struct XfSessionCfg {
    int32_t          structSize;   ///< **首字段，必须 == sizeof(XfSessionCfg)**
    XfParallelConfig parallel;     ///< 并行配置（**决定域数，进而决定可复现性**）
    const char*      sessionName;  ///< 会话名（进日志与结果元数据；可空）
    int64_t          memQuotaBytes; ///< 内存配额（0 = 不限；超限报 OOM 前兆）
    int32_t          checkpointOn;  ///< 1 = 允许写检查点
    int32_t          _pad0;        ///< 显式填充至 8 字节对齐
} XfSessionCfg;

/// 作业配置（**会话内的一个分析任务**）
typedef struct XfJobCfg {
    int32_t         structSize;   ///< **首字段，必须 == sizeof(XfJobCfg)**
    int32_t         stepFrom;     ///< 起始步序号（0 = 从头）
    int32_t         stepTo;       ///< 终止步序号（含；−1 = 到最后一步）
    int32_t         checkpointStep; ///< 检查点步号（−1 = 每步末）
    int32_t         _pad0;        ///< 显式填充至 8 字节对齐
    const char*     jobName;      ///< 作业名（恒非 NULL，进日志）
} XfJobCfg;

/// 检查点信息（**读回时用于校验，不匹配即拒绝重启**）
typedef struct XfCheckpointInfo {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfCheckpointInfo)**
    int32_t  abiVersion;   ///< 写出时的 ABI 版本
    int32_t  domainNums;   ///< 写出时的域数（**决定结果可复现性**）
    int32_t  threadNums;   ///< 写出时的线程数（仅记录，不参与一致性校验）
    int64_t  stepId;       ///< 对应的分析步序号
    int64_t  incId;        ///< 对应的增量序号
    int64_t  bytes;        ///< 检查点字节数
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
    char     digest[65];   ///< 输入指纹（十六进制 + NUL）
} XfCheckpointInfo;

/**
 * @brief 创建会话（**资源回收的唯一边界**）。[STABLE]
 * @param[in]  cfg  会话配置（structSize 须等于 sizeof(XfSessionCfg)）。
 * @param[out] sess 出参会话句柄。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；内存不足返回 XF_OOM。
 * @note 会话持有并行池与全局作用域；**跨会话持有内核对象是被禁止的用法**。
 * @warning 并行配置一经设定不可改：改线程数会改变归约顺序，使新旧结果不可比。
 * @see XfSession_Destroy()
 */
XfStatus XfSession_Create(const XfSessionCfg* cfg, XfSession* sess);

/**
 * @brief 登记作业（**尚未运行**）。[STABLE]
 * @param[in]  sess 会话句柄。
 * @param[in]  ana  分析句柄（**移交会话托管**：会话销毁即销毁它）。
 * @param[in]  cfg  作业配置（structSize 须等于 sizeof(XfJobCfg)）。
 * @param[out] job  出参作业句柄。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；分析不属于本会话返回
 *         XF_WRONG_DOMAIN；作业名重复返回 XF_BAD_PARAM。
 * @note 登记即**移交所有权**：登记后调用方销毁该分析会得到 XF_STALE_HANDLE。
 * @see XfSession_RunJob()
 */
XfStatus XfSession_RegisterJob(XfSession* sess, XfAnalysis ana,
                               const XfJobCfg* cfg, XfJob* job);

/**
 * @brief 运行作业（**阻塞至结束或被取消**）。[STABLE]
 * @param[in]  sess   会话句柄。
 * @param[in]  job    作业句柄。
 * @param[out] result 出参运行摘要（成功步数/失败步号）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；被取消返回 XF_OK 并在
 *         `result` 中标记取消（**取消是合法的作业结局**）。
 * @note 数值不收敛**不产生错误码**：作业在合法终止处停下，已提交结果全部保留。
 * @warning 长时间作业必须配合检查点：进程被杀后没有检查点就只剩已提交增量。
 * @see XfSession_SaveCheckpoint()
 */
XfStatus XfSession_RunJob(XfSession* sess, XfJob* job, XfStepResult* result);

/**
 * @brief 写检查点（**只在已提交增量之后**）。[STABLE]
 * @param[in]  sess   会话句柄。
 * @param[in]  job    作业句柄。
 * @param[in]  path   输出路径（宿主字符串，仅本次调用期有效）。
 * @param[out] info   出参检查点信息（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；路径不可写或磁盘满返回
 *         `XF_IO_WRITE_FAILED`。
 * @note 检查点**必须包含并行域数与全部历史状态**，否则重启结果不可复现
 *       （见文件头第一段）。
 * @warning 写检查点会**冻结**当前步的部分状态，其内存开销约为该步工作集的
 *          20–30%；高频写检查点会显著挤占求解内存预算。
 * @see XfCheckpointInfo
 */
XfStatus XfSession_SaveCheckpoint(XfSession* sess, XfJob* job, const char* path,
                                 XfCheckpointInfo* info);

/**
 * @brief 读检查点信息（**不恢复状态**，用于校验与列表）。[STABLE]
 * @param[in]  sess 会话句柄。
 * @param[in]  path 检查点路径。
 * @param[out] info 出参检查点信息。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；路径不可达返回 `XF_IO_OPEN_FAILED`；
 *         数据畸形返回 `XF_IO_MALFORMED`；校验和不符返回 XF_IO_MALFORMED。
 * @note 校验和在读取时**必须校验**：检查点文件被截断或位翻转后静默恢复出来的
 *       状态会让结果"能跑但错"。
 * @note 失败矩阵块在本入口那一行还列了 `XF_NOT_IMPLEMENTED` 与 `XF_OVERFLOW`
 *       两码：二者属**全表通用**，由该块的**共同纪律段**统一声明（前者是 MILD
 *       级失败码、须用 XfStatus_Severity 判可否忽略；后者是「失败保持出参原值」
 *       的唯一例外）⇒ 逐入口的 `@return` 不重复列出，但调用方须知它们存在。
 * @see XfSession_SaveCheckpoint()
 */
XfStatus XfSession_AskCheckpoint(XfSession* sess, const char* path,
                                 XfCheckpointInfo* info);

/**
 * @brief 从检查点重启（**先校验后恢复**）。[STABLE]
 * @param[in]  sess 会话句柄。
 * @param[in]  job  作业句柄（**必须是空作业**：尚未运行或已回退到检查点）。
 * @param[in]  path 检查点路径。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；ABI 或输入指纹不匹配返回
 *         XF_INVALID_DATA 且**不恢复任何状态**；数据畸形返回
 *         `XF_IO_MALFORMED`。
 * @note 域数不同**不允许**重启：并行域数改变会改变归约顺序，重启结果与
 *       原运行逐位不一致。这是"可复现"与"可迁移"的边界，必须在契约里钉死。
 * @see XfSession_SaveCheckpoint()
 */
XfStatus XfSession_Restart(XfSession* sess, XfJob* job, const char* path);

/**
 * @brief 销毁会话（**按依赖序回收一切内核对象**）。**[INTERNAL]**
 * @param[in] sess 会话句柄；NULL 为无操作。
 * @note 登记到会话的分析、结果与并行池**全部随之销毁**；调用方若仍持有
 *       任何句柄，之后的调用会返回 XF_STALE_HANDLE（不是崩溃）。
 * @see XfSession_Create()
 */
void XfSession_Destroy(XfSession* sess);

/**
 * @brief 销毁检查点句柄。**[INTERNAL]**
 * @param[in] chk 检查点句柄；NULL 为无操作。
 * @see XfSession_SaveCheckpoint()
 */
void XfCheckpoint_Destroy(XfCheckpoint* chk);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                       失败状态码                                                                出参
 *   ------------------------ -------------------------------------------------------------------- --------
 *   XfSession_Create         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_OOM             保持原值
 *   XfSession_RegisterJob    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_WRONG_DOMAIN    保持原值
 *   XfSession_RunJob         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *   XfSession_SaveCheckpoint XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_WRITE_FAILED 保持原值
 *   XfSession_AskCheckpoint  XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                      保持原值
 *                            XF_IO_MALFORMED / XF_IO_OPEN_FAILED
 *   XfSession_Restart        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW /                    保持原值
 *                            XF_INVALID_DATA / XF_IO_MALFORMED
 *   ------------------------ -------------------------------------------------------------------- --------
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

#endif /* XF_RUNTIME_SESSION_H */