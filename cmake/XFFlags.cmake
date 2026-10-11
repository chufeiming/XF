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
endfunction()
