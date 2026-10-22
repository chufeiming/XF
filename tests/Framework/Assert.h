/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Framework/Assert.h
 *  模块:   tests / framework（断言）
 *  职责:   自研零依赖断言宏：布尔/状态码/容差比较与断言计数
 *          （`txt/XF/16_测试与验证方法学.md §2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **自研断言框架是 XF「零外部依赖」主张的一部分，不是省事**：GoogleTest
 *      需要 C++ 异常（其内部大量使用），而 XF 的内核纪律是禁异常；且引入
 *      它就意味着一次 git submodule / FetchContent，**无网环境下无法验证**——
#      这正是"零依赖"要解决的问题。XF 的断言框架必须自己长，且要能在离线、
#      交叉编译、国产化平台上原样构建。
 *
 *      **断言计数是进度的真实源**：每个套件结束时输出 `asserts=N`，
 *      汇总行求和。XK 曾在这里写过"约 5.0k"这种含糊口径，README 里不得不
 *      加一条"⚠ 计数口径须写明是套件级求和还是含子用例"——教训是
#      **含糊的计数比没有计数更糟**。故 XF 的口径固定为"套件级宏调用次数之和"，
 *      子用例展开不重复计入。
 *
 *      **失败即长出全量报告**：单条断言失败不中断套件，而是记录后继续，
#      这样一次运行能暴露多个问题。致命错误（崩溃/断言风暴）由 Runner 兜底。
#------------------------------------------------------------------------------
 *  依赖:   仅标准头
 *  导出:   XF_ASSERT_TRUE/FALSE/EQ/NE/LT/GT/LE/GE、XF_ASSERT_OK、
 *          XF_ASSERT_NEAR、XfTest::Count/XfTest::Fail/XfTest::Report
 *  不变量: 计数为整型单调递增；失败记录文本永不为空
 *  线程:   non-thread-safe（测试是串行的；并行测试由 Runner 分进程）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版
 *============================================================================*/
#ifndef XF_TESTS_FRAMEWORK_ASSERT_H
#define XF_TESTS_FRAMEWORK_ASSERT_H

#include <cmath>
#include <cstdio>
#include <cstring>

namespace XfTest {

/// 断言计数（**套件级宏调用次数之和**，子用例展开不重复计入）
inline int& Count() { static int n = 0; return n; }
/// 失败计数
inline int& FailCount() { static int n = 0; return n; }

/// 构造一个**越界枚举值**，用于验证 API 的负路径（越界必须被拒绝）。
///
/// ⚠ **为什么不能直接 `static_cast<E>(99)`（历史缘由）**：取值超出枚举取值范围时，
///   C++ 规定该转换的结果**未指定**，GCC 的 `-Wconversion` 会直接报错。
///   在 `-Werror` 下这让"测试越界防护"这件事本身无法被编译——
///   也就是说，**编译纪律会悄悄地把负路径测试挡在门外**。
///   ⇒ 当时改用 `memcpy` 写入（对任意可平凡复制类型良定义、且零告警）。
/// ⚠ **该绕行已随裁定 198 撤销**（2026-10-22）：全部公共枚举已**固定底层类型**
///   （int）⇒ 越界 `static_cast` **良定义**（值落在底层类型范围内）⇒ 零告警、
///   零 UB ⇒ ⇒ **原局部豁免（UBSan 的 `enum` 检查）已整条删除**（判据变严）
///   ⇒ ⇒ ⚠ **不得**再引入绕过（那会放过**真实**的枚举越界）。
///   （原第 60–64 行的 `XF_NO_SANITIZE_ENUM` 宏块 —— GCC/Clang 分支与其
///   非 GCC/Clang 分支两处定义 —— **已删除**；引用本行者请改看本节说明。）
///   ⚠ 历史记录保留在 `docs/DEFECTS/evidence/sanitizer_baseline.md`（B-1）
///   与 `docs/DEFECTS/D-10-dense-rulings.md`（裁定 183 · B-1 · 保持不动）。
///   ⇒ 越界值的构造现在统一走 `static_cast`（见下）。

template <typename E>
inline E BadEnum(int32_t raw)
{
    static_assert(sizeof(E) == sizeof(int32_t),
                  "BadEnum 仅适用于 4 字节枚举（XF 全部枚举皆然）");
    // ⚠ 固定底层类型（int）的枚举：越界 `static_cast` **良定义**
    //   （值落在底层类型范围内）⇒ 不触发 UBSan 的 `enum` 检查 ⇒ 豁免已不需要。
    return static_cast<E>(raw);
}

/// 记录一条失败（不中断套件——见文件头）
inline void Fail(const char* file, int line, const char* expr)
{
    FailCount() += 1;
    std::printf("  FAIL %s:%d  %s\n", file, line, expr);
    // ⚠ **立即刷出**：stdout 是块缓冲 ⇒ 若套件随后崩溃（段错误/断言），已记录的
    //   失败行会随缓冲一起丢失 ⇒ **判据失声**（看不到已红的地方）。
    //   ⇒ 每条失败行都强制刷新，保证「崩前的判据」不丢。
    std::fflush(stdout);
}

/// 汇总本套件（打印 `asserts=` 行，供 Runner 汇总）
inline void Report(const char* suite)
{
    std::printf("[%s] asserts=%d failed=%d\n", suite, Count(), FailCount());
    std::fflush(stdout);
}

}  // namespace XfTest

/// 布尔断言
#define XF_ASSERT_TRUE(cond)                                                      \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        if (!(cond)) { ::XfTest::Fail(__FILE__, __LINE__, #cond); }              \
    } while (0)

#define XF_ASSERT_FALSE(cond) XF_ASSERT_TRUE(!(cond))

/// 整数/枚举相等（不做类型转换，避免 -Wconversion 把错误吃掉）
#define XF_ASSERT_EQ(a, b)                                                        \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        const auto xf_a = (a);                                                   \
        const auto xf_b = (b);                                                   \
        if (!(xf_a == xf_b)) {                                                   \
            ::XfTest::Fail(__FILE__, __LINE__, #a " == " #b);                     \
        }                                                                        \
    } while (0)

#define XF_ASSERT_NE(a, b)                                                        \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        if ((a) == (b)) { ::XfTest::Fail(__FILE__, __LINE__, #a " != " #b); }    \
    } while (0)

#define XF_ASSERT_LT(a, b)                                                        \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        if (!((a) < (b))) { ::XfTest::Fail(__FILE__, __LINE__, #a " < " #b); }   \
    } while (0)

#define XF_ASSERT_GT(a, b)                                                        \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        if (!((a) > (b))) { ::XfTest::Fail(__FILE__, __LINE__, #a " > " #b); }   \
    } while (0)

#define XF_ASSERT_LE(a, b)                                                        \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        if (!((a) <= (b))) { ::XfTest::Fail(__FILE__, __LINE__, #a " <= " #b); }  \
    } while (0)

#define XF_ASSERT_GE(a, b)                                                        \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        if (!((a) >= (b))) { ::XfTest::Fail(__FILE__, __LINE__, #a " >= " #b); }  \
    } while (0)

/// 浮点容差比较（**同时检查 NaN**：NaN != NaN 会让 "== 结果比较" 假通过）
#define XF_ASSERT_NEAR(a, b, tol)                                                \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        const double xf_a = static_cast<double>(a);                              \
        const double xf_b = static_cast<double>(b);                              \
        const bool xf_bad = std::isnan(xf_a) || std::isnan(xf_b) ||              \
                            std::isinf(xf_a) || std::isinf(xf_b) ||              \
                            std::fabs(xf_a - xf_b) > (tol);                      \
        if (xf_bad) {                                                            \
            ::XfTest::Fail(__FILE__, __LINE__, #a " ~= " #b " (tol=" #tol ")");  \
        }                                                                        \
    } while (0)

/// 状态码断言（比裸 `== XF_OK` 多一层：失败时打印码值便于定位）
#define XF_ASSERT_OK(st)                                                         \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        const XfStatus xf_st = (st);                                             \
        if (xf_st != XF_OK) {                                                    \
            ::XfTest::Fail(__FILE__, __LINE__, #st " == XF_OK");                 \
            std::printf("       got=%d (%s)\n", static_cast<int>(xf_st),          \
                        XfStatus_Text(xf_st));                                  \
            std::fflush(stdout);                                                \
        }                                                                        \
    } while (0)

#define XF_ASSERT_ST(a, b) XF_ASSERT_EQ(static_cast<int32_t>(a), static_cast<int32_t>(b))

#endif /* XF_TESTS_FRAMEWORK_ASSERT_H */
