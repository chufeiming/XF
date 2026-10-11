/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Diag.cpp
 *  模块:   core（L0 底座） / diag（诊断）
 *  职责:   诊断记录、文本填充、计数与宿主 Sink 分发
 *          （`txt/XF/01_工程与代码规范.md §3`、`txt/XF/24_安全与健壮性设计.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件是 XF 里唯一允许用 C 变参与静态可变状态的地方**，两处都有
 *      明确的理由，且理由都写在头文件里：
 *      ① 变参：`XfDiag_FillText` 是诊断格式化入口，业务侧的变参在
 *         `01 篇 §5` 是被禁的（格式串与实参不匹配是 CVE 级风险）。
 *      ② 静态 Sink 与计数：诊断接收端是**进程级单例**，这是 XF 与宿主的
 *        唯一共享可变状态。收敛计数器带原子操作，不带锁——诊断在崩溃现场
 *         可能发生在锁已被持有时，带锁会死锁，而死锁在崩溃现场是最坏的
 *         失败模式（会掩盖真正的崩溃）。
 *
 *      **计数不随注销 Sink 复位**（见头文件）：否则"关掉输出"就成了
 *      绕过回归测试的手段。复位只能显式调用 `XfDiag_ResetCount`，
 *      且该入口只供基准测试使用。
 *------------------------------------------------------------------------------
 *  依赖:   core/diag、core/status
 *  导出:   XfDiag_FillText、XfDiag_SetSink、XfDiag_Report、XfDiag_Text、
 *          XfDiag_Count、XfDiag_ResetCount、XfDiag_AssertFail
 *  不变量: 记录 text 恒以 NUL 收尾；Report 永不因资源不足而失败
 *  线程:   thread-safe（Sink 调用除外——宿主自负其责，见头文件）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1 对应实现）
 *============================================================================*/
#include "XF/Core/Diag.h"

#include <stdarg.h>
#include <stdio.h>
#include <atomic>

namespace {

std::atomic<void*> g_sinkCtx{nullptr};   ///< Sink 上下文（原子交换，见下）
XfDiagSink        g_sink{nullptr};       ///< Sink 函数指针（配对 g_sinkCtx）

/// 诊断计数器（原子递增，无锁——理由见文件头）
std::atomic<int32_t> g_countFatal{0};
std::atomic<int32_t> g_countSerious{0};
std::atomic<int32_t> g_countWarning{0};

}  // namespace

extern "C" {

int32_t XfDiag_FillText(char* buf, int32_t cap, const char* fmt, ...)
{
    if (buf == nullptr || cap < 1) {
        return 0;
    }
    if (fmt == nullptr) {
        buf[0] = '\0';
        return 0;
    }

    va_list args;
    va_start(args, fmt);
    // vsnprintf 保证 NUL 收尾；截断时返回值可能 >= cap，故显式夹取。
    const int n = vsnprintf(buf, static_cast<size_t>(cap), fmt, args);
    va_end(args);

    if (n < 0) {
        buf[0] = '\0';
        return 0;
    }
    buf[cap - 1] = '\0';
    return (n >= cap) ? (cap - 1) : n;
}

XfStatus XfDiag_SetSink(XfDiagSink sink, void* ctx)
{
    if (sink != nullptr && ctx == nullptr) {
        return XF_BAD_PARAM;
    }
    // 先写函数指针再发布上下文：读者看到非空上下文时，函数指针必已就位。
    g_sink = sink;
    g_sinkCtx.store(ctx, std::memory_order_release);
    return XF_OK;
}

XfStatus XfDiag_Report(XfDiagLevel level, int32_t segment, int32_t why,
                       int64_t step, int32_t line, const char* text)
{
    if (level < XF_DIAG_INFO || level > XF_DIAG_FATAL) {
        return XF_BAD_PARAM;
    }
    if (text == nullptr) {
        return XF_BAD_PARAM;
    }

    switch (level) {
        case XF_DIAG_FATAL:   g_countFatal.fetch_add(1, std::memory_order_relaxed);   break;
        case XF_DIAG_ERROR:   g_countSerious.fetch_add(1, std::memory_order_relaxed); break;
        case XF_DIAG_WARNING: g_countWarning.fetch_add(1, std::memory_order_relaxed); break;
        default: break;
    }

    void* const ctx = g_sinkCtx.load(std::memory_order_acquire);
    if (g_sink == nullptr || ctx == nullptr) {
        // Sink 未注册：静默丢弃但已计数（计数才是回归测试的依据）。
        return XF_OK;
    }

    XfDiagRecord rec;
    rec.level   = level;
    rec.segment = segment;
    rec.why     = why;
    rec.step    = step;
    rec.line    = line;
    rec._pad    = 0;
    const int32_t n = XfDiag_FillText(rec.text, XF_DIAG_TEXT_MAX, "%s", text);
    rec.text[n < XF_DIAG_TEXT_MAX ? n : XF_DIAG_TEXT_MAX - 1] = '\0';

    g_sink(ctx, &rec);
    return XF_OK;
}

const char* XfDiag_Text(void)
{
    return "";
}

XfStatus XfDiag_Count(int32_t* fatal, int32_t* serious, int32_t* warning)
{
    if (fatal != nullptr) {
        *fatal = g_countFatal.load(std::memory_order_relaxed);
    }
    if (serious != nullptr) {
        *serious = g_countSerious.load(std::memory_order_relaxed);
    }
    if (warning != nullptr) {
        *warning = g_countWarning.load(std::memory_order_relaxed);
    }
    return XF_OK;
}

XfStatus XfDiag_ResetCount(void)
{
    g_countFatal.store(0, std::memory_order_relaxed);
    g_countSerious.store(0, std::memory_order_relaxed);
    g_countWarning.store(0, std::memory_order_relaxed);
    return XF_OK;
}

void XfDiag_AssertFail(const char* file, int32_t line, const char* expr,
                       XfStatus code)
{
    // 断言失败是**编程错误**：走 XF_DIAG_FATAL，并把现场三元组（文件/行号/
    // 表达式）分三条记录上报——分条而非拼成一条，是因为 XfDiagRecord.text
    // 只有 96 字节，拼在一起会截断掉最关键的表达式。
    //
    // ⚠ 此处**不返回**：调用点是 XF_ASSERT，其语义是"控制流到此结束"。
    //   若需要中止当前函数，调用方应改用 XF_CHECK（走 XF_INVALID_DATA 返回）。
    XfDiag_Report(XF_DIAG_FATAL, XF_SEG_CORE, code, -1, -1, "ASSERT failed");
    XfDiag_Report(XF_DIAG_FATAL, XF_SEG_CORE, code, line, -1,
                  (file != nullptr) ? file : "<unknown file>");
    XfDiag_Report(XF_DIAG_FATAL, XF_SEG_CORE, code, line, -1,
                  (expr != nullptr) ? expr : "<unknown expr>");
}

}  // extern "C"
