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

# ── 版本三元组与 ABI 标签：与 include/XF/XF.h 的宏严格一致（由 tests 断言对账）──
set(XF_VERSION_MAJOR 0)
set(XF_VERSION_MINOR 1)
set(XF_VERSION_PATCH 0)
project(XF
    VERSION ${XF_VERSION_MAJOR}.${XF_VERSION_MINOR}.${XF_VERSION_PATCH}
    DESCRIPTION "XF — 工业级自研 CAE 求解内核与引擎套件"
    LANGUAGES CXX
)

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
    XF_BUILD_SANITIZE="${XF_SANITIZE}")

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
