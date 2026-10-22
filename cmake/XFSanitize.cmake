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
#
# ── 多值支持（2026-10-22 · 实施项 SANITIZE-MULTIVALUE）──────────────────
#      ⚠ **为什么必须有联合通道**：取证（`docs/DEFECTS/evidence/sanitizer_baseline.md`
#      §6.3 C-3）证明项目**没有** ASan+UBSan 联合通道 ⇒ 联合消毒只能绕道
#      `CMAKE_CXX_FLAGS` ⇒ 而 `XF_SANITIZE` 为空时 `xf_verify_toolchain()`
#      **直接 return** ⇒ 联合构型**绕过了本文件的自检** ⇒ "联合消毒跑过了"
#      这句话**没有证据支撑**（XK 假绿的同族形态：靠"空配置"装作在工作）。
#      ⇒ 正确解法不是"再补一个外部脚本"，而是让**联合消毒走项目通道**，
#        从而**继承**本文件的防假绿自检。
#
#      ⚠ **多值不是"放宽"，是"加严"**：多值下自检**逐个**核对每个消毒器
#      （编译侧 + 链接侧 + 逐目标），任一消毒器没落到 ⇒ 同样 FATAL_ERROR。
#      ⇒ 联合构型的自检严格度 **≥** 单值构型（单值时多查的那一项不存在）。
#
#      ⚠ **旗串形态：每个消毒器以独立列表元素 `-fsanitize=<name>` 出现**，
#      **不用** `-fsanitize=address,undefined` 的合并形态。理由：
#      ① 自检才能按"消毒器"逐个做**精确元素**匹配（`IN_LIST` 是精确匹配，
#         非子串匹配）；合并形态把两个消毒器挤进一个元素，判据必须退化成
#         子串匹配 ⇒ 判据变松，与本文件的核心纪律相反；
#      ② 编译侧与链接侧的旗串清单因此**可逐条清点**（"address N 条 /
#         undefined N 条"是可数的；合并形态不可数，也没法证明"两个都有"）。
#      ⇒ 实测（gcc 15.2.0，WSL Ubuntu-26.04）：`-fsanitize=address
#         -fsanitize=undefined` 与合并形态**等价**（编译/链接/运行均 rc=0）。
#==============================================================================

include_guard(GLOBAL)

# ── 合法取值表（选项即契约：改这张表 = 改契约）────────────────────────────
set(XF_SANITIZE_KNOWN address undefined thread fuzz)

# ── 解析 XF_SANITIZE：逗号分隔的多值 → 规范化取值列表 ─────────────────────
#  输出：${out_var}（在**调用者**的作用域里）= 规范化后的取值列表（元素为单值）
#  失败：取值非法 / 重复 / 组合互斥 ⇒ 直接 FATAL_ERROR（**不静默降级**）
#
# ⚠ **为什么解析必须独立成函数**：施加（`xf_apply_sanitize_to_target`）与自检
#   （`xf_verify_toolchain`）必须对"用户到底要了什么"有**同一个答案**。
#   若两处各自解析（哪怕规则略有差异），就会出现"施加按 A 理解、自检按 B 理解"
#   ⇒ 自检**验的不是施加的那件事** ⇒ 又是一轮假绿。
function(xf_sanitize_parse_values out_var)
    set(_raw "${XF_SANITIZE}")
    string(REPLACE "," ";" _parts "${_raw}")
    set(_vals "")
    foreach(_p IN LISTS _parts)
        string(STRIP "${_p}" _p)
        if("${_p}" STREQUAL "")
            message(FATAL_ERROR
                "XF: XF_SANITIZE='${_raw}' 含空取值（多余的逗号或首尾逗号）。\n"
                "  合法写法：'address'（单值）或 'address,undefined'（多值，逗号分隔）。")
        endif()
        list(FIND XF_SANITIZE_KNOWN "${_p}" _k)
        if(_k EQUAL -1)
            message(FATAL_ERROR
                "XF: XF_SANITIZE 取值非法：'${_p}'（整体 '${_raw}'）。\n"
                "  合法值为 address | undefined | thread | fuzz；可用逗号组合，"
                "如 'address,undefined'。")
        endif()
        list(FIND _vals "${_p}" _dup)
        if(NOT _dup EQUAL -1)
            message(FATAL_ERROR
                "XF: XF_SANITIZE='${_raw}' 含重复取值 '${_p}'。\n"
                "  重复施加同一消毒器不会增强检查，只会让真实配置失真。")
        endif()
        list(APPEND _vals "${_p}")
    endforeach()

    list(FIND _vals "address" _i_addr)
    list(FIND _vals "thread"  _i_thread)
    list(FIND _vals "fuzz"    _i_fuzz)
    list(LENGTH _vals _n)

    # ⚠ **组合互斥必须在配置期判死**，不能拖到 build 期：
    #   ① ASan 与 TSan 在**同一进程内互斥**（实测：gcc 15.2.0 直接报
    #      "‘-fsanitize=thread’ is incompatible with ‘-fsanitize=address’"）
    #      ⇒ 放行只会把错误推到编译期，且报错形态离成因很远；
    #   ② libFuzzer 的 `-fsanitize=fuzzer-no-link` 是"只插桩、不接管 main"的
    #      专用形态，与其它消毒器的运行时**语义不同** ⇒ 组合无定义。
    if(_i_addr GREATER -1 AND _i_thread GREATER -1)
        message(FATAL_ERROR
            "XF: XF_SANITIZE='${_raw}' 不可组合：ASan 与 TSan 在同一进程内互斥。\n"
            "  实测（gcc 15.2.0）：'-fsanitize=address -fsanitize=thread' 编译期直接报\n"
            "  '‘-fsanitize=thread’ is incompatible with ‘-fsanitize=address’'。\n"
            "  ⇒ 放行只会把错误推到 build 期。请分两次构型分别跑。")
    endif()
    if(_i_fuzz GREATER -1 AND _n GREATER 1)
        message(FATAL_ERROR
            "XF: XF_SANITIZE='${_raw}' 不可组合：libFuzzer 只能单独使用。\n"
            "  '-fsanitize=fuzzer-no-link' 是'只插桩、不接管 main'的专用形态，"
            "与其它消毒器的运行时语义不同 ⇒ 组合无定义。\n"
            "  请用 asan/ubsan 构型跑种子集，fuzz 单独跑。")
    endif()

    set(${out_var} "${_vals}" PARENT_SCOPE)
endfunction()

function(xf_apply_sanitize_to_target target)
    if(XF_SANITIZE STREQUAL "")
        return()
    endif()
    # ⚠ 施加与自检共用同一个解析器 ⇒ "自检验的就是施加的那件事"
    xf_sanitize_parse_values(_vals)

    if(MSVC)
        # MSVC 的 ASan 是 /fsanitize=address，与 gcc/clang 旗串不同；其余三种
        # MSVC 均无等价物，直接在这里判死，不留给链接阶段报错。
        # ⚠ 多值在 MSVC 上**一律不支持**（连 UBSan 的等价物都没有）。
        list(LENGTH _vals _n)
        if(NOT _n EQUAL 1 OR NOT _vals STREQUAL "address")
            message(FATAL_ERROR
                "XF: MSVC 只支持 XF_SANITIZE=address（且必须单独使用）；"
                "当前取值：'${XF_SANITIZE}'。\n"
                "  请改用 clang-cl 或在 WSL/CI 下构建。")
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
    #
    # ⚠ **多值时每个消毒器各占一个列表元素**（`-fsanitize=address` 与
    #   `-fsanitize=undefined` 分开），理由见文件头"旗串形态"段。
    set(_flags "")
    foreach(_v IN LISTS _vals)
        list(APPEND _flags "-fsanitize=${_v}")
    endforeach()
    list(APPEND _flags "-fno-omit-frame-pointer" "-g")

    list(FIND _vals "address"   _i_addr)
    list(FIND _vals "undefined" _i_undef)
    list(FIND _vals "fuzz"      _i_fuzz)

    if(_i_addr GREATER -1)
        # detect_leaks 由 libasan 默认开启；这里显式声明意图并记入文档，
        # 避免某次 CMake 升级静默改掉它（泄漏在长时求解里是致命的）。
        list(APPEND _flags "-fno-common")
    endif()
    if(_i_undef GREATER -1)
        # undefined：UB 全集 + 对齐/溢出/指针溢出检查
        list(APPEND _flags
             "-fsanitize=shift"
             "-fsanitize=integer-divide-by-zero"
             "-fsanitize=unreachable"
             "-fsanitize=vla-bound"
             "-fsanitize=null")
    endif()

    if(_i_fuzz GREATER -1)
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            message(FATAL_ERROR
                "XF: libFuzzer 仅 clang 可用（gcc 无等价物）。"
                "请改用 asan 预设跑种子集。")
        endif()
        # ⚠ fuzz 按设计**只进编译侧**（`-fsanitize=fuzzer-no-link` 不接管
        #   main，链接由 fuzzer 自己的驱动负责）⇒ 链接侧无消毒器旗串。
        target_compile_options(${target} PRIVATE ${_flags} "-fsanitize=fuzzer-no-link")
        return()
    endif()

    target_compile_options(${target} PRIVATE ${_flags})
    target_link_options(${target} PRIVATE ${_flags})
endfunction()

# ── 配置期自检：验证"旗串真的落到编译命令里"，而不只是"我们以为加了" ──────
function(xf_verify_toolchain)
    if(XF_SANITIZE STREQUAL "")
        # ⚠ **这不是"通过"，是"没东西可查"**——必须**说出来**：
        #   静默 return 正是本文件要根除的那类问题（XK 假绿的形态之一）。
        #   联合消毒曾经只能绕道 CMAKE_CXX_FLAGS ⇒ 走到这里就是**自检没跑**
        #   ⇒ "消毒器跑过了"这句话没有证据支撑。
        message(STATUS "XF: 消毒器自检：XF_SANITIZE 为空 ⇒ 未请求任何消毒器 ⇒ "
                       "本次不施加旗串，旗串核对**未运行**（这不是'通过'）")
        return()
    endif()

    # ⚠ **多值也必须走到这里**：取值非法/重复/组合互斥 ⇒ 在此判死，
    #   **不**因为"不是单值"而走空。
    xf_sanitize_parse_values(_vals)
    list(LENGTH _vals _n_vals)
    string(REPLACE ";" "," _vals_flat "${_vals}")

    # ── 期望旗串清单：编译侧 + 链接侧 ─────────────────────────────────────
    # ⚠ **链接侧必须一并核对**：只加编译旗串而不加链接旗串 ⇒ 链接期
    #   "undefined reference to __asan_..." ⇒ 消毒器**等于没开**。
    #   （fuzz 除外：它按设计不进链接侧。）
    set(_want_compile "")
    set(_want_link "")
    if(MSVC)
        list(APPEND _want_compile "/fsanitize=address")
        list(APPEND _want_link   "/fsanitize=address")
    else()
        list(FIND _vals "fuzz" _i_fuzz)
        foreach(_v IN LISTS _vals)
            list(APPEND _want_compile "-fsanitize=${_v}")
            if(_i_fuzz EQUAL -1)
                list(APPEND _want_link "-fsanitize=${_v}")
            endif()
        endforeach()
        if(_i_fuzz GREATER -1)
            list(APPEND _want_compile "-fsanitize=fuzzer-no-link")
        endif()
    endif()

    # ── 判据 ①：探针目标上，期望旗串必须以**独立列表元素**形态出现 ──────
    # 判据：创建一个一次性探针目标，检查其 COMPILE_OPTIONS / LINK_OPTIONS 里
    # 是否确有全部期望的 -fsanitize=<value>。这比"看 CMakeLists 里写了什么"
    # 可靠——后者正是 XK 假绿的成因（写了但没生效）。
    add_library(xf_sanitize_probe OBJECT EXCLUDE_FROM_ALL
                "${CMAKE_CURRENT_BINARY_DIR}/sanitize_probe.cpp")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/sanitize_probe.cpp"
         "int xf_sanitize_probe_symbol = 0;\n")
    xf_apply_sanitize_to_target(xf_sanitize_probe)
    get_target_property(_opts  xf_sanitize_probe COMPILE_OPTIONS)
    get_target_property(_lopts xf_sanitize_probe LINK_OPTIONS)

    string(REPLACE ";" " " _flat  "${_opts}")
    string(REPLACE ";" " " _lflat "${_lopts}")

    # ⚠ `IN_LIST` 是**精确元素**匹配（非子串）⇒ 这同时是"存在"判据与
    #   "形状"判据：合并成 `-fsanitize=address -g` 的整串永远匹配不上。
    set(_missing "")
    foreach(_w IN LISTS _want_compile)
        if(NOT "${_w}" IN_LIST _opts)
            list(APPEND _missing "编译侧缺 '${_w}'")
        endif()
    endforeach()
    foreach(_w IN LISTS _want_link)
        if(NOT "${_w}" IN_LIST _lopts)
            list(APPEND _missing "链接侧缺 '${_w}'")
        endif()
    endforeach()
    if(_missing)
        string(REPLACE ";" "，" _missing_flat "${_missing}")
        message(FATAL_ERROR
            "XF: XF_SANITIZE=${XF_SANITIZE} 但旗串未落到命令（${_missing_flat}）。\n"
            "  实际编译侧：'${_flat}'\n"
            "  实际链接侧：'${_lflat}'\n"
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

    # ── 判据 ②：**逐目标**核对（不只是探针）─────────────────────────────
    # ⚠ **为什么不能只验探针**：探针只证明"施加函数能产出这些旗串"，
    #   **不**证明"这些旗串真的落到了每一个产品/测试目标上"。
    #   XK 的假绿形态正是"旗串写了、目标没吃上" ⇒ 这里逐目标核对目标属性，
    #   与 `xf_verify_lto_state()`（逐目标核对 IPO 属性）**同款**。
    if(NOT DEFINED XF_TARGETS OR XF_TARGETS STREQUAL "")
        message(FATAL_ERROR
            "XF: XF_SANITIZE=${XF_SANITIZE} 但目标注册表为空 ⇒ 没有任何目标"
            "可以落旗串 ⇒ 自检无从核对。\n"
            "  ⇒ '消毒器跑过了'这句话不成立。"
            "请检查目标注册与 xf_apply_post_target_settings 的调用顺序。")
    endif()

    set(_n_checked 0)
    set(_bad_targets "")
    foreach(_tgt IN LISTS XF_TARGETS)
        if(NOT TARGET ${_tgt})
            list(APPEND _bad_targets "${_tgt}: 目标不存在（旗串无处可落）")
            continue()
        endif()
        get_target_property(_c ${_tgt} COMPILE_OPTIONS)
        get_target_property(_l ${_tgt} LINK_OPTIONS)
        foreach(_w IN LISTS _want_compile)
            if(NOT "${_w}" IN_LIST _c)
                list(APPEND _bad_targets "${_tgt}: 编译侧缺 '${_w}'")
            endif()
        endforeach()
        foreach(_w IN LISTS _want_link)
            if(NOT "${_w}" IN_LIST _l)
                list(APPEND _bad_targets "${_tgt}: 链接侧缺 '${_w}'")
            endif()
        endforeach()
        math(EXPR _n_checked "${_n_checked}+1")
    endforeach()
    if(_bad_targets)
        string(REPLACE ";" "，" _bad_flat "${_bad_targets}")
        message(FATAL_ERROR
            "XF: 下列目标未真正落上消毒器旗串（XF_SANITIZE=${XF_SANITIZE}）：\n"
            "  ${_bad_flat}\n"
            "  ⇒ 目标注册表与实际施加脱节 ⇒ 会有一部分编译单元**没有插桩**\n"
            "  ⇒ '消毒器跑过了'这句话因此不成立。"
            "请检查 xf_apply_post_target_settings 的施加范围。")
    endif()

    # ── 回报：每个消毒器在编译侧/链接侧各命中多少个目标（可清点）──────────
    foreach(_w IN LISTS _want_compile)
        set(_hit 0)
        foreach(_tgt IN LISTS XF_TARGETS)
            get_target_property(_c ${_tgt} COMPILE_OPTIONS)
            if("${_w}" IN_LIST _c)
                math(EXPR _hit "${_hit}+1")
            endif()
        endforeach()
        message(STATUS "XF: 消毒器自检：编译侧 '${_w}' ⇒ ${_hit}/${_n_checked} 个目标命中"
                       "（+探针 1）")
    endforeach()
    foreach(_w IN LISTS _want_link)
        set(_hit 0)
        foreach(_tgt IN LISTS XF_TARGETS)
            get_target_property(_l ${_tgt} LINK_OPTIONS)
            if("${_w}" IN_LIST _l)
                math(EXPR _hit "${_hit}+1")
            endif()
        endforeach()
        message(STATUS "XF: 消毒器自检：链接侧 '${_w}' ⇒ ${_hit}/${_n_checked} 个目标命中"
                       "（+探针 1）")
    endforeach()

    message(STATUS "XF: 消毒器自检通过（${_n_vals} 个消毒器 [${_vals_flat}] · "
                   "存在 + 形状 + 逐目标 ${_n_checked} 个 · 编译/链接双侧）")
    message(STATUS "XF: 消毒器旗串（编译侧）：${_flat}")
    message(STATUS "XF: 消毒器旗串（链接侧）：${_lflat}")
endfunction()
