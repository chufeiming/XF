#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/CMakeLists.txt
#  模块:   构建 / tests
#  职责:   测试目标编排与 CTest 注册
#          （`txt/XF/16_测试与验证方法学.md §2`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **测试代码也在 -Werror 覆盖范围内**（XK 的 G1 曾只覆盖库层，导致测试层
#      的告警长期不被发现——这是 XK 记录过的门禁假绿形态之一）。
#      顶层 CMakeLists 用 `xf_apply_common_flags()` 在目录作用域施加旗串，
#      该作用域向下传播到本目录，故此处无需重复设置。
#
#      **零依赖是硬要求**：不引入 GoogleTest（默认 OFF）。断言与 Runner 均自研
#      （`tests/Framework/`），这样离线环境、国产化平台、交叉编译都能原样跑
#      全部测试——这是 XF「零外部依赖」主张的可验证形态。
#===============================================================================

if(NOT XF_BUILD_TESTS)
    return()
endif()

# ── 自研断言框架：头文件-only，不单独成库 ────────────────────────────────
# ── 单元测试：每套件一个可执行文件，独立崩溃域 ──────────────────────────
add_executable(xf_tests_core Unit/TestCore.cpp)
target_link_libraries(xf_tests_core PRIVATE xf_core xf_mesh xf_field xf_linalg)
target_include_directories(xf_tests_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_core CACHE INTERNAL "" FORCE)

add_test(NAME unit_core COMMAND xf_tests_core)
set_tests_properties(unit_core PROPERTIES TIMEOUT 120)

# ── 门禁：把设计文档里承诺的门禁变成构建系统里的真实目标 ──────────────
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME gate_lint
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/lint.py --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_depscan
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/depscan.py --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_abi
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/abi.py --check --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_plancheck
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/plancheck.py --root ${CMAKE_SOURCE_DIR})
    # G11 桩同步门禁：桩必须与公共头逐字节一致（`tools/gen_stub.py --check`）。
    # ⚠ 它与 G9「幽灵 API」是同一问题的两个方向：G9 判"头有声明、src 无实现"，
    #   G11 判"桩已生成但**过期**"——头删了/改了声明而桩没跟上。后者若无人
    #   管，桩会静默保留已删除的入口（多余定义）或漏掉新增的入口（undefined
    #   reference），而两者都要等到链接失败才暴露。
    add_test(NAME gate_stubcheck
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen_stub.py
                     --check --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(gate_lint gate_depscan gate_abi gate_plancheck gate_stubcheck
                         PROPERTIES TIMEOUT 300)
else()
    message(WARNING
        "XF: 未找到 Python3 解释器，门禁（lint/depscan/abi/plancheck/stubcheck）"
        "不会注册为 CTest 用例。这**不会**让构建失败，但意味着本地少了五道门禁"
        "——请在 CI 中补齐。")
endif()
