#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   src/CMakeLists.txt
#  模块:   构建 / src
#  职责:   实现层编排：按分层顺序声明静态库，注册到顶层目标表
#          （`txt/XF/02_分层架构与数据流.md §3`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **声明顺序即依赖顺序，且与 02 篇的层序图一一对应**：下面的每一行都
#      是一个层。新增层必须同时改三处——本文件、`02 篇` 的层序图、
#      `tools/depscan.py` 的层号表。三处不一致时 depscan 会判红，
#      这是刻意的：层序是 XF 最核心的架构纪律，让它需要"改三处"才能生效
#      反而是好事——它迫使改动者真正读过层序图。
#
#      **骨架期策略**：`xf_core` 是真实实现；接缝契约（mesh/field/linalg）
#      目前只有桩实现，一律返回 XF_NOT_IMPLEMENTED（**绝不返回伪成功**，
#      见 `00 篇 §8`）。桩实现集中在各自的 `Stub.cpp`，并在盒式头的「不变量」
#      字段写明"该文件的每个入口恒返回 XF_NOT_IMPLEMENTED"。
#
#      ⚠ 本文件（与 CMakeLists.txt / tests/CMakeLists.txt）**必须**用 `#`
#        注释。早期版本误用了盒式头的 C 风格 `/* * */` 注释块，CMake 会把
#        它当命令解析，报 `Parse error. Expected a command name, got
#        unquoted argument with text "/*===="`——**构建期**才发现，且错误
#        文本完全指不到真正的成因（是注释符，不是行数或路径）。
#        ⇒ 记入 `24 篇 §2` 的教训表：CMake 注释符错误属于"错误信息与成因
#          相距最远"的一类，值得单列。
#===============================================================================

# ── L0 Core：全套件的地基，必须真实实现（其余层都依赖它）─────────────────
xf_add_library(xf_core SOURCES
    Core/Service/Status.cpp
    Core/Service/Diag.cpp
    Core/Service/Handle.cpp
    Core/Service/Mem.cpp
    Core/Service/Thread.cpp
    Core/Service/Version.cpp
)
# Core 是**唯一**允许静态可变状态的层（诊断 Sink / 拓扑缓存），
# 其余层的同名形态由 lint L013 判红。
target_compile_definitions(xf_core PRIVATE XF_CORE_LAYER=0)

# ── L2 Linalg / L3 Mesh / L4 Field：接缝契约，桩实现 ─────────────────────
# ⚠ 声明顺序按**层号升序**（L2 < L3 < L4），不是按接缝的重要性。
#   顺序即依赖顺序，读者从上往下读就得到一张隐式的依赖表。
xf_add_library(xf_linalg SOURCES
    Linalg/Sparse/Stub.cpp
)
target_link_libraries(xf_linalg PUBLIC xf_core)
target_compile_definitions(xf_linalg PRIVATE XF_LAYER=2)

xf_add_library(xf_mesh SOURCES
    Mesh/Data/Stub.cpp
)
target_link_libraries(xf_mesh PUBLIC xf_core)
target_compile_definitions(xf_mesh PRIVATE XF_LAYER=3)

xf_add_library(xf_field SOURCES
    Field/Data/Stub.cpp
)
target_link_libraries(xf_field PUBLIC xf_core)
target_compile_definitions(xf_field PRIVATE XF_LAYER=4)
