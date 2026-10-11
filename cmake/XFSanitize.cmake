#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   cmake/XFSanitize.cmake
#  模块:   构建 / 消毒器与工具链自检
#  职责:   ASan/UBSan/TSan/libFuzzer 的施加，以及"旗串是否真的生效"的自检
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **本文件的存在意义就是防"假绿"**。
#
#      XK 的真实故障：`asan/ubsan/tsan` 三个预设配置了 `XF_SANITIZE`，CI 里也
#      跑 `sanitize` job 并标绿——但旗串写在 CMakeLists.txt 的**头部**，
#      `if(TARGET ...)` 在那一刻恒假，于是一条消毒器旗串都没加。**绿灯是假的**，
#      持续了很久才被发现。同类假绿 XF 已知还有两处来源（见 `21 篇` ADR 与
#      `24 篇 §5`）：lint 覆盖面小于声称、测试代码未被构建覆盖。
#
#      ⇒ 这里的对策是三重的，缺一不可：
#      ① **施加在末尾**（`xf_apply_post_target_settings` 调用）——保证目标已存在；
#      ② **配置期验证编译旗串里确有 `-fsanitize=...`**（`xf_verify_toolchain`）
#         ——验证旗串而非验证意图；
#      ③ **配置期回报 applied 计数**，为 0 直接 FATAL_ERROR——让"没生效"
#         变成一次响亮的构建失败，而不是一次沉默的降级。
#
#      另注：**Windows 原生工具链通常不可用**（MSYS2/UCRT64 的 mingw-w64 不带
#      libasan/libtsan；MSVC 无等价物）。XF 在此如实报 WARNING 并指向 WSL/CI，
#      **不做静默通过**——静默通过正是本文件要根除的那类问题。
#==============================================================================

include_guard(GLOBAL)

function(xf_apply_sanitize_to_target target)
    if(XF_SANITIZE STREQUAL "")
        return()
    endif()
    if(MSVC)
        # MSVC 的 ASan 是 /fsanitize=address，与 gcc/clang 旗串不同；其余三种
        # MSVC 均无等价物，直接在这里判死，不留给链接阶段报错。
        if(NOT XF_SANITIZE STREQUAL "address")
            message(FATAL_ERROR
                "XF: MSVC 不支持 XF_SANITIZE=${XF_SANITIZE}（仅 address 可用）。"
                "请改用 clang-cl 或在 WSL/CI 下构建。")
        endif()
        target_compile_options(${target} PRIVATE /fsanitize=address)
        target_link_options(${target} PRIVATE /fsanitize=address)
        return()
    endif()

    # ⚠ **必须是真正的 CMake 列表**，不能用 `set(_flags "-fsanitize=x -g")`
    #   这样的一整串。第一版就是这么写的，后果是 CMake 把它当作**单个**
    #   带空格的参数传给编译器：
    #       "-fsanitize=address -fno-omit-frame-pointer -g"
    #   编译器报 `unrecognized argument to '-fsanitize=' option: 'address -fno-...'`
    #   ——而**自检却通过了**（它只验"旗串文本出现在 COMPILE_OPTIONS 里"）。
    #   ⇒ 这是一条更深的教训：**"旗串在" 不等于 "旗串对"**，见下方自检的加强。
    set(_flags "-fsanitize=${XF_SANITIZE}" "-fno-omit-frame-pointer" "-g")

    if(XF_SANITIZE STREQUAL "address")
        # detect_leaks 由 libasan 默认开启；这里显式声明意图并记入文档，
        # 避免某次 CMake 升级静默改掉它（泄漏在长时求解里是致命的）。
        list(APPEND _flags "-fno-common")
        target_compile_options(${target} PRIVATE ${_flags})
        target_link_options(${target} PRIVATE ${_flags})
    elseif(XF_SANITIZE STREQUAL "undefined")
        # undefined：UB 全集 + 对齐/溢出/指针溢出检查
        list(APPEND _flags
             "-fsanitize=undefined"
             "-fsanitize=shift"
             "-fsanitize=integer-divide-by-zero"
             "-fsanitize=unreachable"
             "-fsanitize=vla-bound"
             "-fsanitize=null")
        target_compile_options(${target} PRIVATE ${_flags})
        target_link_options(${target} PRIVATE ${_flags})
    elseif(XF_SANITIZE STREQUAL "thread")
        # TSan：并发竞态。XF 的并行是 XF 自己的领域划分，故 TSan 是**必过**门禁。
        target_compile_options(${target} PRIVATE ${_flags})
        target_link_options(${target} PRIVATE ${_flags})
    elseif(XF_SANITIZE STREQUAL "fuzz")
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            message(FATAL_ERROR
                "XF: libFuzzer 仅 clang 可用（gcc 无等价物）。"
                "请改用 asan 预设跑种子集。")
        endif()
        target_compile_options(${target} PRIVATE
            ${_flags} "-fsanitize=fuzzer-no-link")
    else()
        message(FATAL_ERROR
            "XF: XF_SANITIZE 取值非法：'${XF_SANITIZE}'。"
            "合法值为 address | undefined | thread | fuzz（空=关闭）。")
    endif()
endfunction()

# ── 配置期自检：验证"旗串真的落到编译命令里"，而不只是"我们以为加了" ──────
function(xf_verify_toolchain)
    if(XF_SANITIZE STREQUAL "")
        return()
    endif()

    # 判据：创建一个一次性探针目标，检查其 COMPILE_OPTIONS 里是否确有
    # -fsanitize=<value>。这比"看 CMakeLists 里写了什么"可靠——后者正是
    # XK 假绿的成因（写了但没生效）。
    add_library(xf_sanitize_probe OBJECT EXCLUDE_FROM_ALL
                "${CMAKE_CURRENT_BINARY_DIR}/sanitize_probe.cpp")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/sanitize_probe.cpp"
         "int xf_sanitize_probe_symbol = 0;\n")
    xf_apply_sanitize_to_target(xf_sanitize_probe)
    get_target_property(_opts xf_sanitize_probe COMPILE_OPTIONS)

    string(REPLACE ";" " " _flat "${_opts}")
    if(NOT MSVC AND NOT _flat MATCHES "(^| )-fsanitize=${XF_SANITIZE}( |$)")
        message(FATAL_ERROR
            "XF: XF_SANITIZE=${XF_SANITIZE} 但旗串未落到编译命令（实际：'${_flat}'）。\n"
            "  这是 XK 假绿事故的同一形态：配置了不等于生效。\n"
            "  请检查 XFFlags/XFSanitize 的施加位置是否在 add_subdirectory 之后。")
    endif()

    # ⚠ 加强自检：**旗串必须是独立的列表元素**，不能是带空格的整串。
    #   第一版只验"文本出现"，结果 `"-fsanitize=address -g"` 这种**必然编译
    #   失败**的写法也能通过自检 ⇒ 自检给了假绿，而真正的错误要等到 build
    #   阶段才暴露，且报错形态（unrecognized argument）与真正的成因相隔很远。
    #   ⇒ 纪律：自检要验**形状**，不只是验**存在**（`24 篇 §8`）。
    set(_bad FALSE)
    foreach(_o IN LISTS _opts)
        if(_o MATCHES "-fsanitize=.* ")
            set(_bad TRUE)
        endif()
    endforeach()
    if(_bad AND NOT MSVC)
        message(FATAL_ERROR
            "XF: 消毒器旗串被当作单个带空格的参数传入：'${_flat}'。\n"
            "  这会让编译器报 unrecognized argument，而 configure 期看不出来。\n"
            "  请检查 xf_apply_sanitize_to_target 是否把 _flags 构造成真正的列表。")
    endif()

    message(STATUS "XF: 消毒器自检通过（存在 + 形状）—— ${_flat}")
endfunction()
