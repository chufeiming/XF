#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   CMakeLists.txt
#  模块:   构建 / 顶层
#  职责:   顶层构建定义：项目声明、构型选择、编译纪律、门禁接入、模块编排
#          （`txt/XF/01_工程与代码规范.md §1`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **XK 的历史教训直接落到本文件的三条硬约束**（详见 `txt/XF/24_安全与
#      健壮性设计.md §5` 与本仓 `21 篇` ADR）：
#
#      ① **旗串必须在本文件末尾生效**。XK 曾把 `if(TARGET ...)` 写在文件头部，
#         此刻目标尚未创建、条件恒假 ⇒ asan/ubsan/tsan 三个预设**长期静默失效**、
#         CI 的 asan job 是假绿。凡"按目标存在性施加属性"的操作，一律集中到
#         末尾的 `xf_apply_post_target_settings()`，并在配置期打印一行
#         `XF_SANITIZE=<value> / applied=<N>` —— **applied=0 直接 FATAL_ERROR**。
#         宁可构建失败，也不接受"消毒器静默失效"。
#
#      ② **测试代码与工具代码也在 -Werror 覆盖范围内**（XK 的 G1 曾只覆盖库层，
#         导致测试层告警长期不被发现）。故本文件用 `xf_add_library` 统一施加，
#         不用 `add_subdirectory` 的默认行为。
#
#      ③ **`release` 是性能门禁的唯一有效构型**，且它必须是**独立构建目录**。
#         Dev 构型（-O1+断言）的耗时不是性能数据；把两者混在一棵树里会让
#         CMake 缓存带着上一轮的编译旗串，形成"预设切换了但实际构型没变"的
#         假象（XK 的 dev 预设曾因缓存残留而带着 asan 旗串却链接失败）。
#         故 `binaryDir` 在预设中按构型分离，`XF_SANITIZE` 在 dev/debug/release
#         三个预设中显式清空。
#
#  依赖:   CMake ≥ 3.20；零第三方依赖（GoogleTest 可选且默认 OFF）
#  导出:   xf_core / xf_* 静态库、xf_tests、xf_bench、xf_snapshot
#  不变量: 每个 `xf_add_library` 产出的目标都在末尾被施加过编译纪律
#==============================================================================

cmake_minimum_required(VERSION 3.20)

# ── 版本三元组：**唯一真相源 = 公共头宏**（`include/XF/XF.h`）────────────────
# ⚠ **本段刻意不手写版本号**（队列项 `GATE-VERSION-TRIPLE-CHECK` · 2026-10-24）：
#   `project(XF VERSION ...)` 若手写第二份数字，它与公共头宏就是**两条独立事实**
#   ⇒ 一改一漏就漂移。**本仓已实测过这个漂移**：头宏 0.2.0 / CMake 0.1.0 ⇒
#   构型横幅与 CMake 派生的安装/导出元数据全是 0.1.0，而**无任何门禁发现**
#   ⇒ ⇒ 此处**从公共头解析**版本号，与 `tools/abi.py` 的
#   「ABI 基线文件名由版本宏派生」同源（**单一事实源**）。
# ⚠ **解析失败 ⇒ 配置期 FATAL_ERROR**：绝不回落到手写常量（回落到常量是把
#   「静默漂移」换成「静默错值」——两者都是假绿）。
set(XF_VERSION_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/include/XF/XF.h")
if(NOT EXISTS "${XF_VERSION_HEADER}")
    message(FATAL_ERROR "XF: 版本事实源缺失：${XF_VERSION_HEADER}")
endif()
# ⚠ `file(STRINGS)` 会把行按 `;` 拆开 ⇒ 必须用 REGEX **只筛出三行 #define**
#   （这三行不含 `;` ⇒ 拆分无害）；`[ \t]` 同时容忍空格与制表符缩进。
file(STRINGS "${XF_VERSION_HEADER}" _xf_version_defines
     REGEX "^#[ \t]*define[ \t]+XF_VERSION_(MAJOR|MINOR|PATCH)[ \t]+[0-9]+[ \t]*$")
foreach(_xf_comp IN ITEMS MAJOR MINOR PATCH)
    set(_xf_version_value "")
    foreach(_xf_line IN LISTS _xf_version_defines)
        if(_xf_line MATCHES "^#[ \t]*define[ \t]+XF_VERSION_${_xf_comp}[ \t]+([0-9]+)")
            set(_xf_version_value "${CMAKE_MATCH_1}")
            break()
        endif()
    endforeach()
    if(_xf_version_value STREQUAL "")
        message(FATAL_ERROR
            "XF: 公共头 ${XF_VERSION_HEADER} 中未解析到 "
            "#define XF_VERSION_${_xf_comp} ⇒ 版本事实源不可读 ⇒ 拒绝猜测。")
    endif()
    set("XF_HEADER_VERSION_${_xf_comp}" "${_xf_version_value}")
endforeach()
unset(_xf_version_defines)
unset(_xf_line)
unset(_xf_comp)
unset(_xf_version_value)

project(XF
    VERSION ${XF_HEADER_VERSION_MAJOR}.${XF_HEADER_VERSION_MINOR}.${XF_HEADER_VERSION_PATCH}
    DESCRIPTION "XF — 工业级自研 CAE 求解内核与引擎套件"
    LANGUAGES CXX
)

# ⚠ `project()` **自己**会把 `XF_VERSION` / `XF_VERSION_MAJOR|MINOR|PATCH` /
#   `PROJECT_VERSION*` 设成上面那个派生值 ⇒ 因此本文件**不再**手写同名变量
#   （此前手写的 `set(XF_VERSION_MINOR 1)` 会被 `project()` 覆盖 ⇒ 徒增一份
#   「看起来是真相源、实际被覆盖」的假真相源）。
# ⚠ **判据必须用「空串」而不是「真假」**：CMake 里字符串 `"0"` 是**假值**
#   ⇒ `if(NOT PROJECT_VERSION_MAJOR)` 在 major=0（合法版本！）时**恒真**
#   ⇒ ⇒ 这里一律用 `STREQUAL ""` 判空。（本条曾实测误报一次：首次配置直接
#   FATAL_ERROR，根因就是把「0」当成了「缺失」。）
if("${PROJECT_VERSION_MAJOR}" STREQUAL ""
   OR "${PROJECT_VERSION_MINOR}" STREQUAL ""
   OR "${PROJECT_VERSION_PATCH}" STREQUAL "")
    message(FATAL_ERROR
        "XF: project() 未产出完整的三段版本（PROJECT_VERSION_MAJOR/MINOR/PATCH）"
        "⇒ 版本三元组不完整 ⇒ 拒绝继续（不得让下游拿到半截版本）。")
endif()

# ── 导入目标：把外部 include 路径交给本文件专属的 INTERFACE 目标 ──────────
add_library(xf_project_options INTERFACE)
add_library(XF::ProjectOptions ALIAS xf_project_options)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)          # 必须不依赖 GNU 扩展（可移植性）

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # clang-tidy / IDE 的事实来源
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

enable_testing()   # ← 必须在所有 add_subdirectory 之前调用：否则下游的 add_test()
                   #   不会写入 CTestTestfile.cmake，表现为「配置成功、构建成功、
                   #   ctest 却报 No tests were found!!!」。这是门禁假绿的一种：
                   #   不报错、不失败，只是**什么都没跑**。
                   #   （与 XK 的消毒器假绿同族：`24 篇 §8` 的教训表）

include(XFOptions)
include(XFFlags)
include(XFSanitize)

# ── 第一段施加：目录作用域，向下传播到所有子目录（"不会漏掉新模块"的唯一
#    可靠方式）。必须在任何 add_subdirectory 之前调用。─────────────────────
xf_apply_common_flags()

# ── 目录存在性检查：缺失目录应立刻报错，而不是静默构建出一个残缺的库 ────────
foreach(_dir include src tests tools docs txt)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_dir}")
        message(FATAL_ERROR
            "XF: 必需目录缺失：${_dir}/。目录结构是构建的隐式契约，"
            "缺失即说明仓库不完整（不是可以忽略的警告）。")
    endif()
endforeach()

# ── 构建标识注入：让 XfBuild_Ask() 报得出构型与编译器 ─────────────────────
# ⚠ 这一段曾整个缺失，表现为快照工具打印 `XF 0.1.0 [unknown unknown]`。
#   它本身不导致失败，但**破坏可追溯性**：结果文件要能回答"这是哪次构建、
#   哪个工具链产出的"。可追溯性缺失属 `24 篇 §3` 的失效类型。
#   ⚠ 时间戳**刻意不注入**（构建可复现要求，`01 篇 §10`）。
set(XF_BUILD_TYPE_STR "${CMAKE_BUILD_TYPE}")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    set(XF_BUILD_COMPILER_STR "GNU ${CMAKE_CXX_COMPILER_VERSION}")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(XF_BUILD_COMPILER_STR "Clang ${CMAKE_CXX_COMPILER_VERSION}")
elseif(MSVC)
    set(XF_BUILD_COMPILER_STR "MSVC ${CMAKE_CXX_COMPILER_VERSION}")
else()
    set(XF_BUILD_COMPILER_STR "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
endif()
add_compile_definitions(
    XF_BUILD_TYPE="${XF_BUILD_TYPE_STR}"
    XF_BUILD_COMPILER="${XF_BUILD_COMPILER_STR}"
    # 消毒器亦属构型的一部分，必须进构建标识
    XF_SANITIZE="${XF_SANITIZE}"
    # ── 版本对账的**第三腿**：注入 **CMake 自己声明的版本** ──────────────
    # ⚠ 这里注入的是 `PROJECT_VERSION_*`（= `project(XF VERSION ...)` 的结果），
    #   **不是**上面那个从公共头派生的中间量 `XF_HEADER_VERSION_*` ⇒ ⇒
    #   测试比的是**两条独立事实**（构建系统声明的版本 vs 公共头宏），
    #   而不是「同一个派生量跟自己比」⇒ ⇒ 断言才有牙齿。
    # ⚨ **若改成注入 `XF_HEADER_VERSION_*`，本条断言即退化为恒真** ⇒
    #   届时它只能证明「解析器能解析自己的输出」，**证明不了 CMake 侧没漂移**。
    #   ⇒ 这一段是「第三腿断言」的存在前提，**不得**改成派生量。
    XF_CMAKE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    XF_CMAKE_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    XF_CMAKE_VERSION_PATCH=${PROJECT_VERSION_PATCH})

# ── 目标注册表：末尾统一施加纪律，杜绝"忘了给新模块加旗串" ─────────────────
set(XF_TARGETS "" CACHE INTERNAL "XF 已注册的全部目标")
# ⚠ `XF_SANITIZE` 的**唯一声明点是 `cmake/XFOptions.cmake`**（含多值语义、
#   互斥规则与帮助文本）⇒ 此处**不再重复声明**：无 `FORCE` 的
#   `set(... CACHE ...)` 对已存在的缓存项是**空操作**，但两处帮助文本
#   一旦不同步，「选项即契约」这层就是假的（裁定 193）。

function(xf_add_library target)
    cmake_parse_arguments(ARG "" "" "SOURCES;DEPS;DEFINES" ${ARGN})
    add_library(${target} STATIC ${ARG_SOURCES})
    # ⚠ include 目录必须用 BUILD_INTERFACE/INSTALL_INTERFACE 包起来：
    #   CMake ≥ 3.30 在生成导出目标（install(EXPORT)）时会拒绝把源码树内的
    #   绝对路径写进 INTERFACE_INCLUDE_DIRECTORIES，报
    #   "Target ... property contains path ... which is prefixed in the
    #   source directory"。这不是新规而是旧行为在近版本被显式化——
    #   XF 在 CMake 4.2 上首次遇到，记入 `24 篇 §2`。
    target_include_directories(${target}
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        PRIVATE
            ${CMAKE_SOURCE_DIR}/src)
    target_compile_features(${target} PUBLIC cxx_std_20)
    set_target_properties(${target} PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        EXPORT_NAME ${target})
    if(ARG_DEPS)
        target_link_libraries(${target} PUBLIC ${ARG_DEPS})
    endif()
    if(ARG_DEFINES)
        target_compile_definitions(${target} PRIVATE ${ARG_DEFINES})
    endif()
    set(XF_TARGETS ${XF_TARGETS} ${target} CACHE INTERNAL "" FORCE)
endfunction()

# ── 模块编排（依赖只向下，由 tools/depscan.py 静态复核，门禁 G4）────────────
# 层级与 include/XF 的目录一一对应；新增层必须同步改此表与 02 篇的层序图。
add_subdirectory(src)
add_subdirectory(tests)

if(XF_BUILD_BENCH)
    add_executable(xf_bench tools/bench/BenchMain.cpp)
    target_link_libraries(xf_bench PRIVATE xf_core xf_mesh xf_field xf_linalg)
    target_include_directories(xf_bench PRIVATE ${CMAKE_SOURCE_DIR}/src)
    set(XF_TARGETS ${XF_TARGETS} xf_bench CACHE INTERNAL "" FORCE)
endif()

if(XF_BUILD_SNAPSHOT)
    add_executable(xf_snapshot tools/snapshot/SnapshotMain.cpp)
    # 快照要读单元族表（xf_mesh）与场/矩阵契约（xf_field/xf_linalg），
    # 故三个接缝库都要链——漏链会在链接期报 undefined reference，
    # 错误文本同样不指明"是 CMake 少写了哪个库"。
    target_link_libraries(xf_snapshot PRIVATE xf_core xf_mesh xf_field xf_linalg)
    set(XF_TARGETS ${XF_TARGETS} xf_snapshot CACHE INTERNAL "" FORCE)
endif()

# ── 安装与导出：让下游工程 find_package(XF) 即可用（组件化的最后一环）─────
include(GNUInstallDirs)
install(DIRECTORY include/XF DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS ${XF_TARGETS}
    EXPORT XFTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(EXPORT XFTargets
    FILE XFTargets.cmake
    NAMESPACE XF::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/XF)

# ── 第二段施加：全部目标已存在，现在才能施加依赖"目标存在"的旗串 ──────────
# ⚠ 这一行必须在所有 add_subdirectory 之后。XK 把它写在头部导致 `if(TARGET)`
#   恒假、三个消毒器预设长期静默失效（详见 XFSanitize.cmake 文件头）。
xf_apply_post_target_settings()

# ── 配置期自检：把"旗串是否真的落到编译命令"变成可见事实（纪律 ①）────────
xf_verify_toolchain()

message(STATUS "XF ${PROJECT_VERSION} 构型=${CMAKE_BUILD_TYPE} "
               "线程=${XF_THREAD_MAX} 消毒器='${XF_SANITIZE}' 测试=${XF_BUILD_TESTS}")
