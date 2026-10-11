#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   cmake/XFOptions.cmake
#  模块:   构建 / 选项
#  职责:   全部构建选项的声明、默认值与依赖校验
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **选项即契约**：每个选项都写明"为什么需要它"与"关掉会失去什么"，
#      因为构建选项是最容易被无声关掉又无人察觉的东西——门禁全绿而某层
#      根本没编进去，是 XK 历史上出现过的真实故障模式（见 `txt/XF/24 篇 §5`）。
#
#      **默认值取向**：默认值必须让**一个刚 clone 下来的仓库**能构建、能测试、
#      能跑门禁。零外部依赖是硬要求，故 GoogleTest 默认 OFF，自研断言框架
#      承担全部测试（这也是 XF 的差异化能力之一：无网环境下可完整验证）。
#==============================================================================

include_guard(GLOBAL)

# ── 核心功能开关 ──────────────────────────────────────────────────────────
option(XF_BUILD_TESTS     "构建测试目标（xf_tests）"                ON)
option(XF_BUILD_BENCH     "构建性能基准（xf_bench）"               ON)
option(XF_BUILD_SNAPSHOT  "构建 ABI/快照工具（xf_snapshot）"       ON)
option(XF_WERROR          "告警即错误（-Werror）"                  ON)
option(XF_LTO             "链接时优化（仅 Release 有意义）"        ON)
option(XF_NATIVE_ARCH     "按本机架构优化（发布物须关）"           OFF)

# ── 数值能力开关 ──────────────────────────────────────────────────────────
option(XF_FAST_MATH       "允许 -ffast-math 等非严格浮点（默认关，见下）" OFF)
option(XF_LONG_DOUBLE     "矩阵分解内部用 long double 提升精度"   OFF)
option(XF_ITER_REFINE     "启用迭代精化（单精度或病态时）"         ON)

# ── 并发 ─────────────────────────────────────────────────────────────────
set(XF_THREAD_MAX 0 CACHE STRING "最大线程数（0=自动，探测物理核数）")

# ── 第三方依赖（一律可选；XF 内核零依赖）────────────────────────────────
option(XF_WITH_GTEST     "引入 GoogleTest（仅生态兼容测试层）"      OFF)

# ── 消毒器 ───────────────────────────────────────────────────────────────
# ⚠ 消毒器**仅在 Linux 可用**：MSYS2/UCRT64 的 mingw-w64 不提供 libasan/
#   libtsan；在 Windows 本机强行启用会得到"旗串在、链接失败"的假象。
#   XK 的教训是旗串写在文件头导致 `if(TARGET)` 恒假、预设长期静默失效——
#   XF 用 `xf_verify_toolchain()` 在配置期**显式校验**是否真的落到编译命令。
set(XF_SANITIZE "" CACHE STRING
    "消毒器：address | undefined | thread | fuzz（空=关闭）。仅 Linux 工具链可用。")

if(NOT XF_SANITIZE STREQUAL "")
    if(XF_FAST_MATH)
        # -ffast-math 与 ASan 的假报告、与迭代精化的 NaN 语义冲突：
        # 它会让"非有限值出现"这一 XF 的关键诊断（XF_OVERFLOW）失效。
        # 故二者互斥，且这里**报错而不是警告**——静默降级比构建失败更糟。
        message(FATAL_ERROR
            "XF: XF_FAST_MATH 与 XF_SANITIZE 互斥。"
            "-ffast-math 会破坏 XF 依赖的非有限值检测（XF_OVERFLOW 通道），"
            "并使消毒器产生假报告。")
    endif()
    if(WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "CYGWIN")
        message(WARNING
            "XF: 当前平台为 Windows 原生 MSVC/MinGW，${XF_SANITIZE} 消毒器"
            "通常不可用；若配置期未报 FATAL_ERROR 但链接阶段找不到 "
            "-lsan/libasan，请改用 WSL 或 CI 的 ubuntu。")
    endif()
endif()
