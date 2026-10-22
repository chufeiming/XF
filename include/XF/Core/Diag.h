/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Diag.h
 *  模块:   core（L0 底座） / diag（断言与诊断）
 *  职责:   断言宏、传播宏与结构化诊断上报
 *          （`txt/XF/01_工程与代码规范.md §3`、`txt/XF/24_安全与健壮性设计.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **诊断不失败**：XF_DIAG_TEXT / XfDiag_Report 的唯一硬约束是"永不失败、
 *      永不返回 NULL、永不分配内存"。理由是诊断路径处在故障链的最末端——
 *      若上报本身可能 OOM，故障现场就会丢失，而现场恰恰是排障唯一依据。
 *      故本层的缓冲由宿主在启动期一次性预置，XF 侧零动态分配。
 *
 *      **XF_CHECK 与 XF_ASSERT 的分工（易错点，写在此处防止误用）**：
 *      · XF_ASSERT  —— 违反即为**编程错误**（内核自身逻辑不自洽）。`release`
 *        构型（XF_NDEBUG）被编译掉。用于"人类改错代码才会触发"的判断。
 *      · XF_CHECK   —— 违反即为**数据不变量被破坏**，可能由输入数据触发，
 *        `release` 构型**保留**（走 XfDiag_Report + 返回状态码）。
 *        例：单元节点编号越界来自模型文件，不是编程错误，release 必须拦得住。
 *      ⇒ 「外来的坏数据」一律 XF_CHECK；「自己写错的逻辑」才用 XF_ASSERT。
 *
 *      **传播宏必须紧跟判码**：XF_PROPAGATE 只在 `st != XF_OK` 时返回，
 *      因此**绝不可**写成 `XF_PROPAGATE(F(...));` 丢弃返回值——那样等于关闭
 *      全部错误处理。调用侧纪律见 `01 篇 §6`。
 *------------------------------------------------------------------------------
 *  依赖:   core/status
 *  导出:   XF_ASSERT / XF_CHECK / XF_PROPAGATE / XF_FAIL / XF_UNREACHABLE、
 *          XF_DIAG_TEXT、XfDiagLevel、XfDiagRecord、XfDiagSink、XfDiag_SetSink,
 *          XfDiag_Report、XfDiag_Text、XfDiag_FillText、XfDiag_Count、
 *          XfDiag_ResetCount、XfDiag_AssertFail
 *  不变量: 诊断路径零动态分配；Sink 为空时 XF_DIAG_TEXT 返回合法只读空串
 *  线程:   thread-safe（Sink 本身可由宿主设置为非线程安全，由宿主自负其责）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1：Core 契约层冻结）
 *============================================================================*/
#ifndef XF_CORE_DIAG_H
#define XF_CORE_DIAG_H

#include "XF/Core/Status.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 诊断级别（对标 ANSYS 的 message class：输出/警告/错误/致命） [STABLE]
typedef enum XfDiagLevel : int {
    XF_DIAG_INFO    = 0,   ///< 信息：正常进度与里程碑
    XF_DIAG_NOTE    = 1,   ///< 注意：可忽略的降级或近失稳提示
    XF_DIAG_WARNING = 2,   ///< 警告：结果可信但模型有瑕疵（单元畸变、迭代接近上限）
    XF_DIAG_ERROR   = 3,   ///< 错误：本次分析结果不可用，但内核状态仍完好
    XF_DIAG_FATAL   = 4    ///< 致命：内核状态不可信，Analysis 须丢弃重建
} XfDiagLevel;

/// 单条诊断记录的定长载荷（**不得含指针所有权**，`int32_t why` 承载结构化原因）
/// 载荷容量取 96 字节：够放下"单元号 + 坐标 + 数值"的紧凑文本，
/// 又保证记录数组可静态预置（诊断零分配）。
#define XF_DIAG_TEXT_MAX 96

/// 一条诊断记录 [STABLE]
typedef struct XfDiagRecord {
    XfDiagLevel level;                   ///< 级别
    int32_t     segment;                 ///< 来源模块段（XF_SEG_*），便于按模块过滤
    int32_t     why;                     ///< 结构化原因码；0 表示无附加原因
    int64_t     step;                    ///< 关联分析步序号；-1 表示与步无关
    int32_t     line;                    ///< 关联迭代号；-1 表示与迭代无关
    int32_t     _pad;                    ///< 显式填充，保证载荷 8 字节对齐
    char        text[XF_DIAG_TEXT_MAX];  ///< NUL 结尾文本；**恒以 NUL 收尾**
} XfDiagRecord;

/// 诊断接收端函数指针（宿主实现）。
/// @param[in] ctx    宿主上下文，回调期有效。
/// @param[in] record 记录指针，**仅在回调期内有效**，宿主须在返回前拷走。
typedef void (*XfDiagSink)(void* ctx, const XfDiagRecord* record);

/// 单条诊断文本宏：把定点表达式就地写入记录的定长缓冲，**零分配**
/// ⚠ 必须传入完整句子所需的全部实参；超长时按 XF_DIAG_TEXT_MAX-1 截断并保证
///   NUL 收尾（截断信息本身不另外报告——诊断路径不得再失败）。
#define XF_DIAG_TEXT(rec, ...)                                                   \
    (XfDiag_FillText((rec)->text, sizeof((rec)->text), __VA_ARGS__))

/**
 * @brief 填写定长文本缓冲（截断 + 强制 NUL 收尾）。[STABLE]
 * @param[out] buf   目标缓冲，长度 cap。
 * @param[in]  cap   缓冲容量（字节）。
 * @param[in]  fmt   printf 风格格式串；**调用方保证其为可信常量**。
 * @param[in]  ...   变长实参。
 * @return 写入字符数（不含 NUL）；发生截断时返回 cap-1。
 * @note 诊断路径唯一允许的变参入口（`01 篇 §5` 禁内核核心变参的豁免点，
 *       因为诊断格式化必须走结构化参数而非业务侧变参）。
 * @warning buf 为 NULL 或 cap < 1 时静默返回 0，不崩溃。
 */
int32_t XfDiag_FillText(char* buf, int32_t cap, const char* fmt, ...);

/**
 * @brief 注册诊断接收端（传 NULL 注销）。[STABLE]
 * @param[in] sink 接收端函数指针；NULL 表示恢复为静默。
 * @param[in] ctx   宿主上下文，回调期有效。
 * @return XF_OK；sink 非空且 ctx 为 NULL 时返回 XF_BAD_PARAM。
 * @note 全局单例语义；**宿主须保证多线程注册时的互斥**（XF 不代管，
 *       理由：注册是一次性的启动期行为，用锁反而把宿主拉进 XF 的线程模型）。
 *       求解期间注册行为未定义，须在 `XfSession_Create` 之前完成。
 */
XfStatus XfDiag_SetSink(XfDiagSink sink, void* ctx);

/**
 * @brief 上报一条诊断。[STABLE]
 * @param[in] level   级别。
 * @param[in] segment 来源模块段（XF_SEG_*）。
 * @param[in] why     结构化原因码；0 表示无附加原因。
 * @param[in] step    关联分析步序号；-1 表示与步无关。
 * @param[in] line    关联迭代号；-1 表示与迭代无关。
 * @param[in] text    NUL 结尾文本（可空）；**仅在本次调用期内有效**。
 * @return XF_OK；text 为 NULL 或 level 越界时返回 XF_BAD_PARAM。
 * @note 永不失败于资源不足（无分配路径）；Sink 为空时静默丢弃但计数递增。
 */
XfStatus XfDiag_Report(XfDiagLevel level, int32_t segment, int32_t why,
                       int64_t step, int32_t line, const char* text);

/**
 * @brief 取诊断文本（空态）。[STABLE]
 * @return 静态空串 `""`，恒非 NULL，恒可释放——**调用方无需判空**。
 */
const char* XfDiag_Text(void);

/**
 * @brief 累计上报的警告级以上记录数（用于门禁与回归）。[STABLE]
 * @param[out] fatal   FATAL 累计数（可空）。
 * @param[out] serious ERROR 累计数（可空）。
 * @param[out] warning WARNING 累计数（可空）。
 * @note 计数为进程级单调累计，**不随 XfDiag_SetSink(NULL) 复位**——
 *       复位会使"关掉输出后诊断消失"变成绕过回归测试的手段。
 */
XfStatus XfDiag_Count(int32_t* fatal, int32_t* serious, int32_t* warning);

/**
 * @brief 复位诊断计数。**[INTERNAL]**
 * @return XF_OK。
 * @warning **仅供基准测试与门禁使用**。复位会让"关掉输出后诊断消失"变成绕过
 *          回归测试的手段，故生产路径不得调用。
 */
XfStatus XfDiag_ResetCount(void);

/// 不变量断言：违反即编程错误。`release`（XF_NDEBUG）下被编译掉。
/// @param[in] cond  断言条件。
/// @param[in] code  违反时返回的状态码（仅 XF_ASSERT 生效时被使用）。
#define XF_ASSERT(cond, code)                                                    \
    do {                                                                         \
        if (!(cond)) {                                                           \
            XF_DIAG_ASSERT_FAIL(__FILE__, __LINE__, #cond, (code));             \
        }                                                                        \
    } while (0)

/// 不变量校验：违反即数据损坏。**`release` 构型保留**，走诊断 + 返回状态码。
/// @param[in] cond  校验条件。
/// @param[in] code  违反时返回的状态码。
#define XF_CHECK(cond, code)                                                     \
    do {                                                                         \
        if (!(cond)) {                                                           \
            XfDiag_Report(XF_DIAG_FATAL, XF_SEG_CORE, (code), -1, -1,           \
                          "XF_CHECK failed: " #cond);                            \
            return (code);                                                       \
        }                                                                        \
    } while (0)

/// 状态传播：非 OK 即返回并带上位点诊断。
/// @param[in] st 待判状态码。
#define XF_PROPAGATE(st)                                                         \
    do {                                                                         \
        const XfStatus xf__st = (st);                                            \
        if (!XF_SUCCEEDED(xf__st)) {                                             \
            XfDiag_Report(XF_DIAG_ERROR, XfStatus_Segment(xf__st),              \
                          XfStatus_Number(xf__st), -1, -1, "propagated");        \
            return xf__st;                                                       \
        }                                                                        \
    } while (0)

/// 显式失败出口：立即返回给定状态码。
/// @param[in] code 返回的状态码。
/// @param[in] msg  诊断文本（可空）。
#define XF_FAIL(code, msg)                                                       \
    do {                                                                         \
        XfDiag_Report(XF_DIAG_ERROR, XF_SEG_CORE, (code), -1, -1, (msg));        \
        return (code);                                                           \
    } while (0)

/// 不可达：switch 未覆盖枚举、或理论上不可能的分支。
/// 必须命中，命中即 XF_INVALID_DATA（数据不变量破坏），**不得**静默通过——
/// 静默通过会把"漏了分支"变成"行为随枚举值漂移"的幽灵缺陷。
#define XF_UNREACHABLE()                                                         \
    do {                                                                         \
        XfDiag_Report(XF_DIAG_FATAL, XF_SEG_CORE, XF_INVALID_DATA, -1, -1,      \
                      "unreachable: " __FILE__ ":" XF_STRINGIFY(__LINE__));      \
        return XF_INVALID_DATA;                                                  \
    } while (0)

#define XF_STRINGIFY_(x) #x
#define XF_STRINGIFY(x) XF_STRINGIFY_(x)

/* ── XF_ASSERT 的内部落点（不对外承诺，签名可能变） ─────────────────────────
 * 刻意声明为函数而非宏内联：一是让 release 下的空分支被优化掉，二是不把
 * 文件名/行号以字符串常量形式塞进每个调用点（缓存友好 + 二进制体积）。 */
void XfDiag_AssertFail(const char* file, int32_t line, const char* expr,
                        XfStatus code);

#define XF_DIAG_ASSERT_FAIL(file, line, expr, code)                              \
    XfDiag_AssertFail((file), (line), (expr), (code))

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_CORE_DIAG_H */
