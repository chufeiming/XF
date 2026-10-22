#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   cmake/XFFlags.cmake
#  模块:   构建 / 编译旗串
#  职责:   编译器旗串矩阵、警告纪律与末尾统一的逐目标施加
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **两段式施加**（XK 教训的直接对策）：
#      · 第一段 `xf_apply_common_flags()` 在顶层目录作用域用 `add_compile_options`
#        施加，它**向下传播到所有子目录**——这是"不会漏掉新模块"的唯一可靠方式。
#      · 第二段 `xf_apply_post_target_settings()` 在**所有 add_subdirectory 之后**
#        执行，逐目标施加那些**依赖目标已存在**的旗串（优化、LTO、消毒器、
#        插桩）。XK 曾把后者写在文件头部，`if(TARGET)` 恒假 ⇒ 消毒器静默失效。
#
#      **警告纪律**：XF 把 XK 的 `-Wall -Wextra -Wpedantic` 再加严一档。
#      新增的三项各自有明确理由，不是"看着严"：
#      · `-Wshadow`  —— 内核里同名局部变量遮蔽会让"改的是哪个自由度"变得不可查，
#                      而这类 bug 在多线程下表现为数据竞争，极难定位。
#      · `-Wconversion` —— 尺寸换算是 XF 的头号 bug 来源（int32/size_t 混算），
#                      见 `01 篇 §8`；让它在编译期全部显式化。
#      · `-Wdouble-promotion` —— 静默把 double 降到 float 会让"精度"变成不可控
#                      变量，而 XF 的收敛判据依赖精度可控。
#==============================================================================

include_guard(GLOBAL)

function(xf_apply_common_flags)
    if(MSVC)
        # MSVC：/permissive- 关掉旧行为（依赖的实现定义行为会让 ABI 不可复现）
        add_compile_options(/permissive- /Zc:__cplusplus /Zc:preprocessor
                            /W4 /wd4820)   # 4820: 结构布局警告由 ABI 门禁接管
        if(XF_WERROR)
            add_compile_options(/WX)
        endif()
        # /fp:precise 是 XF 的硬要求：默认的 /fp:fast 会改变 FMA 结合顺序，
        # 使同一输入在不同优化级别下得到不同结果——**确定性因此不成立**。
        add_compile_options(/fp:precise)
        if(CMAKE_BUILD_TYPE STREQUAL "Release")
            add_compile_options(/O2 /GL)
        endif()
        return()
    endif()

    add_compile_options(-Wall -Wextra -Wpedantic
                        -Wshadow -Wconversion -Wdouble-promotion
                        -Wcast-qual -Wcast-align -Wold-style-cast
                        -Woverloaded-virtual -Wredundant-decls
                        -Wnon-virtual-dtor -Wnull-dereference
                        -Wformat=2 -Wundef)
    if(XF_WERROR)
        add_compile_options(-Werror)
    endif()

    # --fast-math 的四个子项分别关掉，比 -fno-fast-math 更精确：
    # 只需关"会改变数学语义"的四个，保留可用的向量化假设。
    # ⚠ 这段是 XF 数值可信性的地基：绝不能整体开 -ffast-math（见 XFOptions）。
    add_compile_options(-fno-fast-math -fno-finite-math-only
                        -fno-associative-math -fno-reciprocal-math
                        -ffp-contract=off)
    # -ffp-contract=off 关闭 FMA 合并：FMA 的合并会改变舍入，且**是否合并
    # 取决于编译器**，是"同一份源码在不同编译版本下结果不同"的常见来源。

    # ⚠ **不要手写 `-flto=thin`**：那是 clang 专有旗串，GCC 直接报
    #   `unrecognized argument to '-flto=' option: 'thin'`。
    #   LTO 由 `CMAKE_INTERPROCEDURAL_OPTIMIZATION` 驱动，让 CMake 按编译器
    #   选对旗串（GCC → `-flto`，Clang/MSVC → 各自的 thin/PGO 形式）。
    #   这条在 `release` 预设首次构建时被抓到——**`dev` 构型永远发现不了它**，
    #   因为 LTO 只在 release 生效 ⇒ 记入 `16 篇`：
    #   **每个预设都要至少构建过一次**，否则它等于没有测试。
    #   （`release` 是 G6 性能门禁的唯一有效构型，它构建失败 = 门禁失效。）

    if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        add_compile_options(-fno-omit-frame-pointer)  # perf 剖析需要
    endif()

    if(XF_NATIVE_ARCH)
        add_compile_options(-march=native)
    else()
        # 发布物用 baseline 指令集：XF 的 SIMD 路径走**手写 intrinsics + 运行期
        # 分派**，不用 -march=native 自动向量化（自动向量化对稀疏 gather/scatter
        # 几乎无收益，却把发布物的可移植性换掉了）。
        add_compile_options(-msse2)
    endif()
endfunction()

# ── LTO 状态自检：把"选项说开、旗串没落"变成一次响亮的配置失败 ──────────
# ⚠ **为什么必须自检**：`XF_LTO=ON` 是**意图**，`CMAKE_INTERPROCEDURAL_OPTIMIZATION`
#   被逐目标落到**事实**。本缺陷的形态正是"意图为真、事实为假"（`release`
#   的编译命令里 `-flto` 0 条，却没有任何一处报错）⇒ 故这里**逐目标核对
#   属性**，而不是核对意图。
#
#   ① 期望开启 ⇒ 任一目标属性不为 TRUE ⇒ **FATAL_ERROR**（不是警告：
#      静默降级正是本缺陷的形态）。
#   ② 期望关闭 ⇒ 任一目标属性为 TRUE ⇒ **FATAL_ERROR**（LTO 外溢会让
#      dev/消毒器构型失去可调试性，并让 ASan 的栈帧信息在 WPA/LTRANS 阶段
#      失真）。
#
# ⚠ **为什么还要验旗串形状**：属性为 TRUE 只说明 CMake"打算"开 IPO；若
#   编译器模块没给出任何 IPO 旗串（例如某些嵌入式/交叉工具链），旗串仍
#   是 0 条 ⇒ 依然是同族假绿。XFSanitize 的同款教训：**验形状，不只验存在**。
function(xf_verify_lto_state)
    if(NOT DEFINED XF_LTO_ACTIVE)
        message(FATAL_ERROR
            "XF: XF_LTO_ACTIVE 未定义——LTO 的真值必须由 XFOptions 单点导出，"
            "否则'选项为真、旗串 0 条'的假绿会再次发生。")
    endif()

    list(LENGTH XF_TARGETS _n_targets)
    set(_bad "")
    foreach(_tgt IN LISTS XF_TARGETS)
        get_target_property(_ipo ${_tgt} INTERPROCEDURAL_OPTIMIZATION)
        if(XF_LTO_ACTIVE)
            if(NOT _ipo STREQUAL "TRUE")
                list(APPEND _bad "${_tgt}(=${_ipo})")
            endif()
        else()
            if(_ipo STREQUAL "TRUE")
                list(APPEND _bad "${_tgt}(=${_ipo})")
            endif()
        endif()
    endforeach()

    if(_bad)
        string(REPLACE ";" ", " _bad_flat "${_bad}")
        if(XF_LTO_ACTIVE)
            message(FATAL_ERROR
                "XF: XF_LTO=ON ∧ CMAKE_BUILD_TYPE=Release，但下列目标的 "
                "INTERPROCEDURAL_OPTIMIZATION 属性不为 TRUE：${_bad_flat}。\n"
                "  ⇒ CMake 只在目标创建的那一刻读 CMAKE_INTERPROCEDURAL_OPTIMIZATION；"
                "设晚了就会这样：选项为真、旗串 0 条。\n"
                "  请检查 XFOptions.cmake 的 LTO 块是否早于所有 add_subdirectory。")
        else()
            message(FATAL_ERROR
                "XF: 下列目标开启了 LTO，但当前构型不应有 LTO"
                "（XF_LTO=${XF_LTO} ∧ CMAKE_BUILD_TYPE='${CMAKE_BUILD_TYPE}'）："
                "${_bad_flat}。\n"
                "  ⇒ LTO 只对 Release 有意义：它会让 dev/消毒器构型失去可调试性，"
                "并让 ASan 的栈帧信息在 WPA/LTRANS 阶段失真。\n"
                "  请检查 XFOptions.cmake 的 else 分支是否显式置 FALSE。")
        endif()
    endif()

    if(XF_LTO_ACTIVE)
        if(NOT CMAKE_CXX_COMPILE_OPTIONS_IPO)
            message(FATAL_ERROR
                "XF: 已请求 LTO，但 CMAKE_CXX_COMPILE_OPTIONS_IPO 为空——"
                "当前编译器模块没有给出任何 IPO 旗串 ⇒ 不会有 -flto 落到编译命令。"
                "（这是'选项为真、事实为假'的同族假绿。）")
        endif()
        string(REPLACE ";" " " _ipo_flags "${CMAKE_CXX_COMPILE_OPTIONS_IPO}")
        if(NOT _ipo_flags MATCHES "(^| )-flto|(^| )/GL")
            message(FATAL_ERROR
                "XF: CMAKE_CXX_COMPILE_OPTIONS_IPO='${_ipo_flags}' 里找不到 LTO 旗串"
                "（期望 -flto / -flto=auto / -flto=thin / /GL）。")
        endif()
        message(STATUS "XF: LTO 自检通过（${_n_targets} 个目标均开启 IPO；"
                       "旗串：${_ipo_flags}）")
    else()
        message(STATUS "XF: LTO 自检通过（当前构型不应有 LTO，已逐目标核对 "
                       "${_n_targets} 个目标为 0 处）")
    endif()
endfunction()

# ── 第二段：所有目标创建后统一施加 ────────────────────────────────────────
function(xf_apply_post_target_settings)
    set(_applied 0)
    foreach(_tgt IN LISTS XF_TARGETS)
        if(TARGET ${_tgt})
            xf_apply_sanitize_to_target(${_tgt})
            math(EXPR _applied "${_applied}+1")
        else()
            message(FATAL_ERROR
                "XF: 注册表中的目标 ${_tgt} 不存在。目标注册表与实际目标"
                "脱节意味着某个模块被静默跳过构建——这比构建失败更危险。")
        endif()
    endforeach()
    message(STATUS "XF: 编译纪律已施加于 ${_applied} 个目标")
    set(XF_TARGETS_COUNT "${_applied}" PARENT_SCOPE)
    # ── LTO 自检：必须在此处（全部目标已存在）才验得动 ──────────────────
    # 逐目标核对 INTERPROCEDURAL_OPTIMIZATION 属性 ⇒ 把"XF_LTO 说开、旗串
    # 没落"与"LTO 外溢到非 Release 构型"都变成配置期的响亮失败。
    xf_verify_lto_state()
endfunction()
