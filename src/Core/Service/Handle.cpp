/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Handle.cpp
 *  模块:   core（L0 底座） / handle（实体句柄）
 *  职责:   句柄位域解包、形态校验与诊断文本
 *          （`txt/XF/00_总纲与架构设计.md §7`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **纯位运算，无状态、无分配、无锁**：句柄是内核最热的间接寻址载体
 *      （装配循环里每个自由度都要过一次句柄解包），这里的任何开销都会
 *      乘以自由度总数。故本文件只做移位与掩码。
 *
 *      **诊断文本用固定 32 字节缓冲而非 snprintf**：`XfHandle_Text` 可能出现在
 *      崩溃现场的唯一出口上，而 snprintf 是 XF 明确禁入诊断路径的变参入口
 *      （`Diag.h` 文件头）。手写十进制转换保证它在任何环境下都能工作，
 *      且无 locale 依赖（locale 会让同样的句柄在不同进程里打出不同文本，
 *      破坏日志的可比对性——这是"确定性"在日志层的延伸）。
 *------------------------------------------------------------------------------
 *  依赖:   core/handle
 *  导出:   XF_HANDLE_DOMAIN、XF_HANDLE_SLOT、XF_HANDLE_GEN、XF_HANDLE_VALID、
 *          XfHandle_Text
 *  不变量: XF_HANDLE_NULL 的解包结果全为 0
 *  线程:   immutable
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1 对应实现）
 *============================================================================*/
#include "XF/Core/Handle.h"

namespace {

constexpr int kDomainShift = 44;
/// 槽位掩码：**36 位**（= 44 − 8），掩码必须与位布局严格对应。
/// ⚠ 这里曾写成 52 位（`0x00000FFFFFFFFFFF`）——恰好与「槽位起始于第 8 位」
///   无关、只是"看起来像个大掩码"，结果 `slot >> 8` 后把域号的低 16 位
///   一并纳入，句柄解包出的槽位是天文数字。
///   它逃过了肉眼审查与类型检查，只有 `XF_HANDLE_SLOT(MAKE_HANDLE(3,12,5))`
///   的**断言**抓住了它 ⇒ 记入 `16 篇`：位布局类常量必须有值级断言。
constexpr uint64_t kSlotMask = 0xFFFFFFFFFULL;   // 36 位
constexpr int32_t kTextCap = 32;

/// 无 locale、无 snprintf 的无符号十进制转写（返回写入字符数）
int32_t WriteU64(char* buf, int32_t cap, uint64_t v)
{
    char tmp[24];
    int32_t n = 0;
    do {
        tmp[n++] = static_cast<char>('0' + (v % 10u));
        v /= 10u;
    } while (v != 0u && n < 24);

    int32_t w = 0;
    while (n > 0 && w < cap - 1) {
        buf[w++] = tmp[--n];
    }
    buf[w] = '\0';
    return w;
}

/// 无 snprintf 的单字符追加
int32_t PutChar(char* buf, int32_t w, int32_t cap, char c)
{
    if (w < cap - 1) {
        buf[w++] = c;
    }
    buf[w] = '\0';
    return w;
}

}  // namespace

extern "C" {

uint32_t XF_HANDLE_DOMAIN(XfHandle h)
{
    return static_cast<uint32_t>(h >> kDomainShift);
}

uint64_t XF_HANDLE_SLOT(XfHandle h)
{
    return (h >> 8) & kSlotMask;
}

uint32_t XF_HANDLE_GEN(XfHandle h)
{
    return static_cast<uint32_t>(h & 0xFFu);
}

XfStatus XF_HANDLE_VALID(XfHandle h)
{
    if (h == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    // 域 0 与槽位 0 都是保留值：一个形态合法的真实对象，其域必 ≥1、槽位必 ≥1。
    if (XF_HANDLE_DOMAIN(h) == 0u || XF_HANDLE_SLOT(h) == 0u) {
        return XF_BAD_PARAM;
    }
    return XF_OK;
}

const char* XfHandle_Text(XfHandle h)
{
    // 静态缓冲 + 恒非 NULL。⚠ 非线程安全：仅供诊断在**单线程**下使用；
    // 多线程下需要每线程一份，故本函数不承诺 thread-safe（见头文件导出表）。
    static char buf[kTextCap];
    int32_t w = 0;
    buf[0] = '\0';

    w = WriteU64(buf, kTextCap, XF_HANDLE_DOMAIN(h));
    w = PutChar(buf, w, kTextCap, ':');
    w = WriteU64(buf + w, kTextCap - w, XF_HANDLE_SLOT(h));
    w = PutChar(buf, w, kTextCap, ':');
    (void)WriteU64(buf + w, kTextCap - w, XF_HANDLE_GEN(h));
    return buf;
}

}  // extern "C"
