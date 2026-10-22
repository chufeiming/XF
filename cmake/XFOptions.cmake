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

# ── LTO 真接：把 `XF_LTO` 从"死选项"变成真开关 ──────────────────────────
# ⚠ **本块必须在任何目标创建之前执行**：本文件在 `CMakeLists.txt` 的
#   `include(XFOptions)` 处被引入，早于第一个 `add_subdirectory` ⇒ 位置正确。
#   原因：CMake 只在 `add_library`/`add_executable` 的**那一刻**读
#   `CMAKE_INTERPROCEDURAL_OPTIMIZATION`，用它初始化目标的
#   `INTERPROCEDURAL_OPTIMIZATION` 属性。设晚了 ⇒ 属性仍是默认 FALSE ⇒
#   **一条 LTO 旗串都不落**，而选项看起来是"开着的"——这正是本缺陷的形态：
#   **选项为真、事实为假**（实测：`release` 的编译命令里 `-flto` 0 条）。
#
# ⚠ **为什么用 `CMAKE_INTERPROCEDURAL_OPTIMIZATION` 而不是手写 `-flto`**：
#   ① LTO 旗串必须**同时**出现在编译与链接两侧（漏链接侧 = undefined
#      reference 到 LTO 符号）；② 静态库要用能处理 LTO 对象的 `ar`；
#   ③ 各编译器旗串形态不同（GCC `-flto=auto` / Clang `-flto=thin` /
#      MSVC `/GL`+`/LTCG`）⇒ 交给 CMake 按编译器选对旗串。
#
# ⚠ **为什么只对 Release 生效**：LTO 换来的是运行时性能，代价是编译期
#   （全程序分析）与可调试性。`dev`/`debug`/`asan`/`ubsan`/`tsan` 构型要的
#   是"最快暴露问题"，不是"最快运行"；消毒器下开 LTO 还会让 ASan 的栈帧
#   信息在 WPA/LTRANS 阶段失真 ⇒ **必须零外溢**。
#
# ⚠ **为什么 else 分支要显式置 FALSE**：本分支的 `set()` 写的是**普通变量**，
#   它会**遮蔽**命令行/缓存里的同名值（如 `-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON`）。
#   若只在 Release 分支置 TRUE，则这类残留值会在非 Release 构型里**生效**
#   ⇒ LTO 外溢到调试/消毒器构型。显式置 FALSE 让 `XF_LTO` 成为
#   **XF 构建内 LTO 的唯一开关**（与本文件头的"选项即契约"一致）。
if(XF_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)
    set(XF_LTO_ACTIVE TRUE)
    message(STATUS "XF: LTO 已启用（XF_LTO=ON ∧ CMAKE_BUILD_TYPE=Release）"
                   "—— 由 CMAKE_INTERPROCEDURAL_OPTIMIZATION 驱动")
else()
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION FALSE)
    set(XF_LTO_ACTIVE FALSE)
    message(STATUS "XF: LTO 未启用（XF_LTO=${XF_LTO} ∧ "
                   "CMAKE_BUILD_TYPE='${CMAKE_BUILD_TYPE}'）—— "
                   "XF_LTO 是 XF 构建内 LTO 的唯一开关；LTO 只对 Release 有意义")
endif()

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
#
# ⚠ **选项即契约**：`XF_SANITIZE` 的**唯一声明点就是本文件**。
#   （`CMakeLists.txt` 曾在目标注册表旁**重复声明**一次 —— 那是**空操作**
#   （`set(... CACHE ...)` 无 `FORCE` 时不覆盖已存在的缓存项），但它会让
#   **两处帮助文本可能不同步** ⇒ 「选项即契约」这层就变成了假的。已删。）
#
# ⚠ **多值支持**（裁定 193）：取值可用**逗号组合**，如 `address,undefined`。
#   组合规则由 `cmake/XFSanitize.cmake` 的解析器在**配置期**判死：
#     · `address` + `thread` **互斥**（ASan 与 TSan 不能同进程，gcc 直接报错）；
#     · `fuzz` 须**单独使用**（libFuzzer 的 `-fsanitize=fuzzer-no-link` 与
#       其它消毒器运行时语义不同 ⇒ 组合无定义）；
#     · 重复取值、空项、非法取值 ⇒ 一律 FATAL_ERROR（不静默降级）。
#   判据在**配置期**，不在编译期 —— 放行只会把错误推到离成因很远的地方。
set(XF_SANITIZE "" CACHE STRING
    "消毒器：address | undefined | thread | fuzz（空=关闭）；可用逗号组合，如 address,undefined（address+thread 互斥 · fuzz 须单独）。仅 Linux 工具链可用。")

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
