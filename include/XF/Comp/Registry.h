/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Registry.h
 *  模块:   comp（L10） / registry（注册表·工厂·插件·能力协商·事件）
 *  职责:   组件注册表、按名工厂、插件 ABI 对账、能力查询与事件订阅
 *          （`txt/XF/21_架构决策记录.md ADR-0004`、`txt/XF/02_分层架构与数据流.md §5`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **注册表是进程级全局单例而不是会话级对象**：组件（单元族/本构/屈服面/
 *      派生量）的注册发生在插件加载期，而插件加载早于任何会话建立。做成会话级
 *      会让"第二个会话看不到第一个会话注册的插件"这种诡异问题。
 *
 *      **插件加载必须做 ABI 对账且**立即拒绝**：插件记录构建时的 ABI 版本，
 *      与运行时不一致时加载失败并给出明确消息，而不是带病运行到某个函数崩。
 *      结构体布局错配的后果是静默读到错位的字段——比崩溃危险得多。
 *
 *      **同名注册被拒不覆盖**：单元族、本构、派生量三类都是"名字即契约"
 *      （名字会进结果元数据），覆盖会让同一模型两次运行产生不同的组件绑定，
 *      而从结果文件里看不出来。
 *
 *      **事件订阅是弱耦合的通知，不是控制流**：订阅者不能改变求解行为，
 *      否则进度条插件就能让求解结果变掉——这是工业软件里真实发生过的故障。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/diag
 *  导出:   XfRegKind、XfRegEntry、XfEventKind、XfEventRecord、XfEventFn、
 *          XfReg_Register、XfReg_Find、XfReg_Catalog、XfReg_LoadPlugin、
 *          XfReg_Subscribe、XfReg_Emit、XfReg_Count、XfReg_Abi
 *  不变量: 同 (kind, name) 唯一；订阅回调**不得**修改求解状态；
 *          插件 ABI 与运行时不一致时拒绝加载（不留半加载状态）
 *  线程:   注册表 thread-safe（内部锁）；事件派发在**发射线程**上顺序执行
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B9：组件引擎契约）
 *      2026-10-20  rev2  G15 契约对账（裁定 165 批 1D）：失败矩阵块补列散文已
 *                          承诺的码（`XfReg_LoadPlugin` 补 `XF_INVALID_DATA`）
 *                          · 码列随补列变宽并按样板重排（表头/分隔线/数据行/续行四者齐平）
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `208–218`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_COMP_REGISTRY_H
#define XF_COMP_REGISTRY_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Diag.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 组件类别（**注册表的分区键**）
typedef enum XfRegKind : int {
    XF_REG_ELEMENT   = 0,  ///< 单元族（`Elem/ElemKernel.h` 注册）
    XF_REG_MATERIAL  = 1,  ///< 本构（`Material/MaterialModel.h` 注册）
    XF_REG_YIELD     = 2,  ///< 屈服面（`Material/Plasticity.h` 注册）
    XF_REG_DERIVED   = 3,  ///< 派生量（`Post/Derived.h` 注册）
    XF_REG_QUAD      = 4,  ///< 积分规则（`Math/Quadrature.h` 注册）
    XF_REG_LINALG    = 5,  ///< 线性求解后端（可替换直解/迭代实现）
    XF_REG_POST      = 6,  ///< 后处理扩展
    XF_REG_PLUGOUT   = 7   ///< 插件自有组件（XF 不解释其语义）
} XfRegKind;

/// 注册表条目（**只读视图**）
typedef struct XfRegEntry {
    int32_t        kind;      ///< XfRegKind 取值
    int32_t        abiVersion;///< 注册时的 ABI 版本
    int32_t        version;   ///< 组件自身版本
    int32_t        _pad0;     ///< 显式填充至 8 字节对齐
    const char*    name;      ///< 稳定名（恒非 NULL，不释放）
    const char*    provider;  ///< 提供方标识（插件名或 "builtin"）
    const void*    handle;    ///< 组件对象指针（**只读**，由组件自解释）
} XfRegEntry;

/// 事件类别（**通知性质**）
typedef enum XfEventKind : int {
    XF_EVENT_PROGRESS = 0,  ///< 进度（步/增量推进）
    XF_EVENT_STEP_DONE = 1, ///< 步完成（携带 XfStepOutcome）
    XF_EVENT_DIAG     = 2,  ///< 诊断（转发的警告/错误）
    XF_EVENT_PLUGIN   = 3,  ///< 插件加载/卸载
    XF_EVENT_CANCEL   = 4   ///< 取消请求（订阅者只能观察，不能直接停机）
} XfEventKind;

/// 事件载荷（**定长、零分配、无指针所有权**）
typedef struct XfEventRecord {
    XfEventKind kind;      ///< 事件类别
    int32_t     segment;   ///< 来源模块段（XF_SEG_*）
    int64_t     stepId;    ///< 关联步序号（−1 = 与步无关）
    int32_t     iter;      ///< 关联迭代号（−1 = 无关）
    int32_t     _pad0;     ///< 显式填充至 8 字节对齐
    char        text[XF_DIAG_TEXT_MAX]; ///< 文本；**恒以 NUL 收尾**
} XfEventRecord;

/// 事件订阅回调（**观察者，不得改变求解行为**）
typedef void (*XfEventFn)(void* ctx, const XfEventRecord* rec);

/**
 * @brief 注册组件。**[INTERNAL]**
 * @param[in] kind     组件类别。
 * @param[in] name     稳定名（恒非 NULL，不释放；**会进结果元数据**）。
 * @param[in] provider 提供方标识（可空 ⇒ "builtin"）。
 * @param[in] handle   组件对象指针（可空；由组件自解释其类型）。
 * @param[in] version  组件版本（≥1）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；同 (kind, name) 重复注册返回
 *         XF_BAD_PARAM 且不覆盖。
 * @warning [INTERNAL]：由各层的注册入口调用，宿主一般不直接用。
 * @note **同名拒绝覆盖**的理由见文件头第三段。
 * @see XfReg_Find()
 */
XfStatus XfReg_Register(XfRegKind kind, const char* name, const char* provider,
                        const void* handle, int32_t version);

/**
 * @brief 按名取组件（**工厂入口**）。[STABLE]
 * @param[in]  kind  组件类别。
 * @param[in]  name  组件名。
 * @param[out] entry 出参条目（**只读视图**，禁止改写；恒非 NULL）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 entry；未注册返回
 *         `XF_NOT_IMPLEMENTED`（MILD，可换名重试）且不写 entry。
 * @note 这是"按名创建"的唯一正规途径：上层**不得**缓存组件指针跨版本使用，
 *       每次取用都经本入口，从而 ABI 升级后能自动落到新实现。
 * @see XfReg_Register()
 */
XfStatus XfReg_Find(XfRegKind kind, const char* name, const XfRegEntry** entry);

/**
 * @brief 枚举注册表（**按 (kind, name) 升序**）。[STABLE]
 * @param[in]  kind 类别筛选（`-1` = 全部）。
 * @param[out] entries 出参条目数组（**内核只读数组**；禁止改写）。
 * @param[in]  cap    容量（元素个数）。
 * @param[out] count  出参条目数（可空；容量不足时给出实际总数）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；容量不足返回 `XF_OVERFLOW`
 *         且仍写出条目数。
 * @note **排序固定**是为了让"我的模型用了哪些插件"这个问题有一份可复现的
 *       答案——注册表快照是结果元数据的一部分。
 * @see XfReg_Register()
 */
XfStatus XfReg_Catalog(int32_t kind, const XfRegEntry** entries, int32_t cap,
                       int32_t* count);

/**
 * @brief 加载插件（**加载期 ABI 对账，错配立即拒绝**）。[STABLE]
 * @param[in]  path     插件路径（宿主字符串；仅在本次调用期有效）。
 * @param[out] provider 出参提供方名（内核静态串，不释放；可空）。
 * @param[out] compNums 出参该插件注册的组件数（可空）。
 * @return XF_OK；路径不可达返回 `XF_IO_OPEN_FAILED`；ABI 不匹配返回
 *         XF_INVALID_DATA 且**不留下半加载状态**；入口符号缺失返回
 *         XF_NOT_IMPLEMENTED（MILD）。
 * @note **插件卸载不提供入口**：卸载需要保证没有组件在用，而 XF 没有全局的
 *       "组件使用计数"。故插件一旦加载即活到进程结束——这是有意的取舍，
 *       代价是热插拔不可用。
 * @warning 插件代码与内核同进程、同地址空间：**加载前必须确认它可信**。
 *          隔离不在本层的职责边界内（见 `24 篇 §7`）。
 * @see XfReg_Abi()
 */
XfStatus XfReg_LoadPlugin(const char* path, const char** provider,
                          int32_t* compNums);

/**
 * @brief 订阅事件。**[INTERNAL]**
 * @param[in] kind 事件类别（订阅该类别全部事件）。
 * @param[in] fn   回调（NULL = 取消订阅）。
 * @param[in] ctx  回调上下文，回调期有效。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；重复订阅同回调返回 XF_BAD_PARAM。
 * @note 订阅**必须**在求解开始前完成：求解期的订阅变更与事件派发并发，
 *       派发顺序不可定义。
 * @warning 订阅者**不得**在回调里调用求解入口：回调在求解线程上执行，
 *          重入会让状态机进入未定义状态。
 * @see XfReg_Emit()
 */
XfStatus XfReg_Subscribe(XfEventKind kind, XfEventFn fn, void* ctx);

/**
 * @brief 发射事件（**内部调用，宿主不应使用**）。**[INTERNAL]**
 * @param[in] rec 事件载荷。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；无订阅者时为无操作（XF_OK）。
 * @note 派发**在发射线程上顺序执行**：事件订阅是同步通知，不排队不并发——
 *       排队会引入"事件到达顺序随线程数变化"，破坏确定性。
 * @see XfReg_Subscribe()
 */
XfStatus XfReg_Emit(const XfEventRecord* rec);

/**
 * @brief 查询组件计数（**注册表健康度自检**）。**[INTERNAL]**
 * @param[out] total  出参组件总数（可空）。
 * @param[out] plugin 出参插件提供的组件数（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 门禁与回归用：测试断言"内建组件数 ≥ N"可发现意外丢注册。
 * @see XfReg_Register()
 */
XfStatus XfReg_Count(int32_t* total, int32_t* plugin);

/**
 * @brief 取当前 ABI 版本（**插件对账基准**）。[STABLE]
 * @return ABI 版本常量（等于 `XF_ABI_VERSION`）。
 * @see XfReg_LoadPlugin()
 */
int32_t XfReg_Abi(void);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                       失败状态码                                                               出参
 *   ------------------------ ------------------------------------------------------------------- --------
 *   XfReg_Register           XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfReg_Find               XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfReg_Catalog            XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfReg_LoadPlugin         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_IO_OPEN_FAILED 保持原值
 *                            XF_INVALID_DATA
 *   XfReg_Subscribe          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfReg_Emit               XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfReg_Count              XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfReg_Abi                XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   ------------------------ ------------------------------------------------------------------- --------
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

#endif /* XF_COMP_REGISTRY_H */