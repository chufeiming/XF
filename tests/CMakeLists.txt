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

# ── L0 场数据段登记表（ADR-0025）：L2 句柄级入口的契约前提 ──────────────
# ⚠ 本套件**不依赖 L4**：它直接用 L0 的 `XfField_BindData` 造句柄 ⇒
#   L4 的建场尚未实现（仍是桩）也不影响本层的可测性。
add_executable(xf_tests_field_view Unit/Core/TestFieldView.cpp)
target_link_libraries(xf_tests_field_view PRIVATE xf_core)
target_include_directories(xf_tests_field_view PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_field_view CACHE INTERNAL "" FORCE)

add_test(NAME unit_field_view COMMAND xf_tests_field_view)
set_tests_properties(unit_field_view PROPERTIES TIMEOUT 120)

# ── L4 场取数转发（ADR-0025）· 镜像迁正后的行为锚（CLEANUP-ORPHAN-DATA-STUB）──
# ⚠ 本套件**依赖 L4**（`XfField_Data` 在 L4 target 内）⇒ 与上的
#   `xf_tests_field_view`（只依赖 L0）是**两条不同的通道**，不可合并。
add_executable(xf_tests_field_core Unit/Field/TestFieldCore.cpp)
target_link_libraries(xf_tests_field_core PRIVATE xf_field)
target_include_directories(xf_tests_field_core PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_field_core CACHE INTERNAL "" FORCE)

add_test(NAME unit_field_core COMMAND xf_tests_field_core)
set_tests_properties(unit_field_core PROPERTIES TIMEOUT 120)

# ── L4 自由度重排（`Field/DofReorder.h` 批次 1/2：前 4 个入口）────────────
# ⚠ 本套件依赖 L4（`XfDofPerm_*` 在 `xf_field` target 内）⇒ 与 `xf_tests_field_core`
#   是**两条不同的通道**，不可合并。
add_executable(xf_tests_field_dofreorder_a Unit/Field/TestDofReorderA.cpp)
target_link_libraries(xf_tests_field_dofreorder_a PRIVATE xf_field)
target_include_directories(xf_tests_field_dofreorder_a PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_field_dofreorder_a CACHE INTERNAL "" FORCE)

add_test(NAME unit_field_dofreorder_a COMMAND xf_tests_field_dofreorder_a)
set_tests_properties(unit_field_dofreorder_a PROPERTIES TIMEOUT 120)

# ── 内存计量口径回归（D-10 裁定 214 ① · 裁定 220）─────────────────────────
# ⚠ `XfArena_Stat` 的 `used`/`peak` 改为**全域**口径、`NoteAlloc` 改记**宿主实取字节**、
#   arena 销毁**对称递减** ⇒ ⇒ 本套件锁住这三项口径。
#   ⚠ **阳性对照已实测**：回退到旧实现 ⇒ failed=45/459（rc=1）；新实现 ⇒ failed=0（rc=0）
#   ⇒ ⇒ 判据有牙齿（不是恒真断言）。
add_executable(xf_tests_mem Unit/Core/TestMem.cpp)
target_link_libraries(xf_tests_mem PRIVATE xf_core)
target_include_directories(xf_tests_mem PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mem CACHE INTERNAL "" FORCE)

add_test(NAME unit_mem COMMAND xf_tests_mem)
set_tests_properties(unit_mem PROPERTIES TIMEOUT 120)

# ── 内存「尺寸前缀」口径回归（D-10 裁定 216 ③ · 队列项 `MEM-SIZED-FREE-IMPL`）──
# ⚠ `XfMem_Alloc` 在块首写 64 B 尺寸前缀 ⇒ `XfMem_Free` 读回 ⇒ `liveBytes`
#   成为**真·存活字节**（分配 +、释放 − ⇒ 配对后归零）⇒ 前缀**不计入**用户
#   口径（裁定 220 ⑥③）· `allocNums` **不**为前缀另记一次（裁定 220 ⑥②）。
# ⚠ 公共头 `include/XF/Core/Mem.h` **一字未改** ⇒ ABI 零漂移。
# ⚠ 阳性对照已实测：回退到旧实现 ⇒ failed=19/164（rc=1）⇒ 判据有牙齿。
add_executable(xf_tests_mem_sized Unit/Core/TestMemSized.cpp)
target_link_libraries(xf_tests_mem_sized PRIVATE xf_core)
target_include_directories(xf_tests_mem_sized PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mem_sized CACHE INTERNAL "" FORCE)

add_test(NAME unit_mem_sized COMMAND xf_tests_mem_sized)
set_tests_properties(unit_mem_sized PROPERTIES TIMEOUT 120)

# ⚠ **注入计数宿主模式**：同一个二进制的第二种跑法 ⇒ 用来**实测**前缀开销
#   （观测宿主被要求的字节数 = 用户载荷 + 64）⇒ 契约要求在任何分配之前注入。
add_test(NAME unit_mem_sized_host COMMAND xf_tests_mem_sized --host)
set_tests_properties(unit_mem_sized_host PROPERTIES TIMEOUT 120)


# ── 网格核心契约测试（裁定 224 拆批 · S2-MESH-CORE-TEST）────────────────────
# ⚠ 对**冻结公共头**逐条写契约断言（空指针 / 出参哨兵不变 / 统计六项 / 包围盒逐位 /
#   两条独立 DOF 映射 / 未支持场族 `XF_NOT_IMPLEMENTED` / 双销毁安全 / 确定性）。
# ⚠ `XfMesh_Create` 的**四项链族相关校验**（索引越界 / 长度不符 / 退化单元 / 非流形）
#   在本批**不可判定** —— 冻结签名无单元族参数 ⇒ 连接表长度不可知 ⇒ 已在用例内
#   标注「⏳ 待后续批」（**不删用例、不改成断言成功** ⇒ 不掩盖缺口）。
add_executable(xf_tests_mesh Unit/Mesh/TestMesh.cpp)
target_link_libraries(xf_tests_mesh PRIVATE xf_mesh xf_core)
target_include_directories(xf_tests_mesh PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mesh CACHE INTERNAL "" FORCE)

add_test(NAME unit_mesh COMMAND xf_tests_mesh)
set_tests_properties(unit_mesh PROPERTIES TIMEOUT 120)


# ── L2 稀疏实现单测：CSR / SpMV / 行归属 / 排序（1103 断言的实测资产）─────
# ⚠ 该测试**此前一直不在 ctest 里**（实现住在 build/wip-linalg 的临时副本中），
#   ⇒ 其 1103 条断言从未被 CI 跑到。L2-ADOPT 把它接回受管位置并注册。
add_executable(xf_tests_linalg_sparse Unit/Linalg/TestSparse.cpp)
target_link_libraries(xf_tests_linalg_sparse PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_sparse PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_sparse CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_sparse COMMAND xf_tests_linalg_sparse)
set_tests_properties(unit_linalg_sparse PROPERTIES TIMEOUT 900)

# ── L2 预条件单测（ILU0/ILUK/ILUT/IC + vtable 通道）────────────────────────
# ✅ **已改链真 Sparse 层**（2026-10-20，PRECOND-INT）：本套件原先自带
#   `XfCsr_PatternView`/`XfCsr_ValueView` 两个**接缝替身**（用自造的 FakeTable
#   查表喂矩阵）⇒ 预条件器**从未对真矩阵验证过**。替身块已整块删除，改链
#   `xf_linalg`（真 Sparse 实现），矩阵用 `Sparse.h` 的**公共面**造
#   （`XfMat_CreatePattern` + `XfMat_Data` + `XfMat_Assemble`）。
# ⚠ 该目标**不再自带 `Precond.cpp`**：`xf_linalg` 内已含它（`src/CMakeLists.txt`
#   的 L2 段）⇒ 同时编两处会链接期重复定义。
add_executable(xf_tests_linalg_precond Unit/Linalg/TestPrecond.cpp)
target_link_libraries(xf_tests_linalg_precond PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_precond PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_precond CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_precond COMMAND xf_tests_linalg_precond)
set_tests_properties(unit_linalg_precond PROPERTIES TIMEOUT 900)

# ── L2 AMG（SA-AMG）单测（多重网格预条件）──────────────────────────────────
# ✅ 2026-10-20 接线（负责人集成验证）：SA_AMG 由 NOT_IMPLEMENTED 变为真实现
#   （贪心最大独立集聚合 + 分片常数插值 + Galerkin 粗层算子 + 对称 Gauss–Seidel
#   平滑 + V 循环 / FGMRES(d)）。判据：迭代数 171→51、稠密 oracle 独立复现
#   （AMG 优于 Jacobi 45×）、M⁻¹ 对称性 2.09e-16、两次构造逐位相同、
#   5 个 amg* 选项真被读取（G10 登记 15→10）。
# ⚠ 诚实边界：延拓是**分片常数插值**（**非** Falgout 双线性）⇒ V 循环单步
#   A-范数误差比约 0.85（经典 AMG 应 0.1–0.2）⇒ **AMG-QUALITY** 后续项。
# ⚠ 该目标**链 xf_linalg**：AMG 经层内私有头用 `XfCsr_PatternView` 取矩阵
#   ⇒ 需要 Sparse 层在链接期提供该符号。
add_executable(xf_tests_linalg_precond_amg Unit/Linalg/TestPrecondAmg.cpp)
target_link_libraries(xf_tests_linalg_precond_amg PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_precond_amg PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_precond_amg CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_precond_amg COMMAND xf_tests_linalg_precond_amg)
set_tests_properties(unit_linalg_precond_amg PROPERTIES TIMEOUT 900)

# ── L2 Krylov 族单测（PCG：收敛判据 + 失败矩阵逐码 + 确定性）─────────────────
# ✅ 2026-10-20 接线（负责人集成验证）：`include/XF/Linalg/Iter.h` rev2 的**唯一**公共入口
#   `XfIter_Solve` 的真实现。判据：正路径与稠密 Cholesky 解对账（前向误差 ≤
#   cond∞·(residRel+4n·ε) 的**有来源**上界）、**8 个失败码逐条实测**、
#   失败时 `x` 逐位保持原值、同进程两次 + 跨进程 stdout **逐字节相同**。
# ⚠ 该目标**链 xf_linalg**：PCG 经层内私有头用 `XfCsr_PatternView` 取矩阵，
#   且预条件器经层内接缝 `XfPrec_ApplyRaw` 施加（**公共面零变化**）。
add_executable(xf_tests_linalg_iter Unit/Linalg/TestIter.cpp)
target_link_libraries(xf_tests_linalg_iter PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_iter PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_iter CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_iter COMMAND xf_tests_linalg_iter)
set_tests_properties(unit_linalg_iter PROPERTIES TIMEOUT 900)

# ── L2 Krylov 族接缝单测（GMRES(m) + BiCGSTAB · W34 · 342 断言）──────────────────
# ✅ 2026-10-23 接线（负责人集成验证 · 裁定 209 ⑦ 的 G-3 / 裁定 210）：层内接缝
#   `XfIter_SolveKrylov` 的**数值内核**判据（与 XF 直解 LDLᵀ 及稠密 oracle 双向
#   对账 · 4 个变异体全被咬住 · 跨进程 stdout 逐字节相同）⇒ **公共面零变化**
#   （接缝声明在 `LinalgInternal.h`，不进公共面 ⇒ ABI 快照零变化）。
# ⚠ 本目标验的是**接缝本身**；「**接线是否生效**」（公共路径）的判据在
#   `unit_linalg_iter` 的 ③' 用例块与本目标的用例 G（公共路径与接缝**逐位相同**）
#   ⇒ 两层证据互不替代。
add_executable(xf_tests_linalg_iterkrylov Unit/Linalg/TestIterKrylovW34.cpp)
target_link_libraries(xf_tests_linalg_iterkrylov PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_iterkrylov PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_iterkrylov CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_iterkrylov COMMAND xf_tests_linalg_iterkrylov)
set_tests_properties(unit_linalg_iterkrylov PROPERTIES TIMEOUT 900)

# ── L2 ILU 族「对称一致模式」单测（W36 · 224 断言）──────────────────────────────
# ✅ 2026-10-23 接线（负责人集成验证 · 裁定 210 ②）：ILU 族在**对称声明**的矩阵上
#   走对称一致模式（完整对称算子 + M = L·D·Lᵀ ⇒ M⁻¹ 对称正定 ⇒ PCG 前提成立）⇒
#   判据：算子对称性缺陷 ~1e-16（ILU0 / ILUK）、kernel 与独立参考实现同序
#   （max|Δ| = 7.105e-15）、ILU0 与 ILUK **不是别名**（max|M0−MK| = 7.42e-02）、
#   PCG 迭代数下降（2D5pt n=36：19 → 11；3D7pt n=216：27 → 12）、经典模式的
#   `Create` 在奇异矩阵上返 `XF_LINALG_PRECOND_APPLIC`。
add_executable(xf_tests_linalg_precond_ilu Unit/Linalg/TestPrecondIluW36.cpp)
target_link_libraries(xf_tests_linalg_precond_ilu PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_precond_ilu PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_precond_ilu CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_precond_ilu COMMAND xf_tests_linalg_precond_ilu)
set_tests_properties(unit_linalg_precond_ilu PROPERTIES TIMEOUT 900)

# ── L2 对称特征值单测（Lanczos + 正交化 + Rayleigh–Ritz，636 断言）──────────
# ✅ 2026-10-20 接线（负责人集成验证）：判据① 闭式 λ_pq 逐阶相对误差 1.121e-14、
#   稠密残差 6.557e-15、跨进程 stdout 逐字节相同 ⇒ 组员收工，真实实现进构建。
# ⚠ 该目标**链 xf_linalg**：Eigen.cpp 经层内私有头用 `XfCsr_PatternView` 取矩阵
#   ⇒ 需要 Sparse 层在链接期提供该符号。
add_executable(xf_tests_linalg_eigen Unit/Linalg/TestEigen.cpp)
target_link_libraries(xf_tests_linalg_eigen PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_eigen PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_eigen CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_eigen COMMAND xf_tests_linalg_eigen)
set_tests_properties(unit_linalg_eigen PROPERTIES TIMEOUT 900)

# ── L5 Elem 族 vtable 注册侧单测（`XfElem_Register` / `XfElem_AskVtable` /
#   `XfElem_CheckCaps` 三入口，69 断言）────────────────────────────────────
# ✅ 2026-10-24 接线（负责人集成验证 · 裁定 241）：`Mesh/Symmetry`… 略 ——
#   三入口**真实实现**进构建（`src/Elem/ElemKernel/ElemKernelCore.cpp`）；
#   该族的 `Stub.cpp` 已随之移除（实现落地 ⇒ 桩无引用 ⇒ 留着会被孤儿门禁判红）。
# ⚠ **判别力证据**：组员在隔离副本做过阳性对照（撤实现、只留桩）⇒
#   `asserts=55 failed=44` rc=1 ⇒ ⇒ 本套件的断言**有牙齿**（不是恒真）。
# ⚠ 注册表 = 按 `XfElemType` 索引的定长数组 ⇒ 族号升序遍历 ⇒ **无哈希序依赖**。
add_executable(xf_tests_elem_kernel Unit/Elem/TestElemKernel.cpp)
target_link_libraries(xf_tests_elem_kernel PRIVATE xf_elem xf_mesh xf_core)
target_include_directories(xf_tests_elem_kernel PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_elem_kernel CACHE INTERNAL "" FORCE)

add_test(NAME unit_elem_kernel COMMAND xf_tests_elem_kernel)
set_tests_properties(unit_elem_kernel PROPERTIES TIMEOUT 900)

# ── L3 Mesh 对称性族单测（`XfSymm_Defaults` / `XfMesh_ProbeSymmetry` /
#   `XfMesh_VerifySymmetry` / `XfMesh_AskSymmetryBreaks` 四入口）────────────
# ✅ 2026-10-24 接线（负责人集成验证 · 裁定 243）：`Mesh/Symmetry` 四入口
#   **真实实现**进构建（`src/Mesh/Symmetry/SymmetryApi.cpp` + `SymmetryCore.cpp`）；
#   该族的 `Stub.cpp` 已随之移除（实现落地 ⇒ 桩无引用 ⇒ 留着会被孤儿门禁判红）。
# ⚠ **判别力**：套件含**零泄漏**断言（探测前后堆存活字节增量 = 0）⇒ 若分箱网格
#   不释放则必红 ⇒ 断言**有牙齿**（不是恒真）。
# ⚠ 负责人验收另补三组断言（裁定 243）：① 证据字段伪造被拒 ② vtable structSize 门
#   ③ 分箱网格零泄漏（堆存活字节增量 = 0 ⇒ 泄漏即红）。
add_executable(xf_tests_mesh_symmetry Unit/Mesh/TestSymmetry.cpp)
target_link_libraries(xf_tests_mesh_symmetry PRIVATE xf_mesh xf_core)
target_include_directories(xf_tests_mesh_symmetry PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mesh_symmetry CACHE INTERNAL "" FORCE)

add_test(NAME unit_mesh_symmetry COMMAND xf_tests_mesh_symmetry)
set_tests_properties(unit_mesh_symmetry PROPERTIES TIMEOUT 900)

# ── L2 移位求逆族单测（A−σI 构造 + 因子挂接，362 断言）─────────────────────
# ✅ 2026-10-20 接线：独立 oracle = 测试里自己从 CSR 数组现算稠密 (A−σI) 再逐元素比。
add_executable(xf_tests_linalg_eigen_shift Unit/Linalg/TestEigenShift.cpp)
target_link_libraries(xf_tests_linalg_eigen_shift PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_eigen_shift PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_eigen_shift CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_eigen_shift COMMAND xf_tests_linalg_eigen_shift)
set_tests_properties(unit_linalg_eigen_shift PROPERTIES TIMEOUT 900)

# ── L2 块特征值单测（块 Lanczos，618 断言）──────────────────────────────────
# ✅ 2026-10-20 接线：块 Lanczos 已落地（`XF_EIGEN_BLOCK_LANCZOS`）⇒ 实测
#   逐阶相对误差 1.962e-15、**重数正确**（λ=4.0 给满 6 份）、稠密残差 5.360e-15、
#   跨进程 stdout 逐字节相同 ⇒ asserts=618 failed=0。
#   ⚠ 块路径**复用**单向量路径的正交化与 Rayleigh–Ritz（不另写第二份谱求解器）：
#   块三对角 T 与显式投影 H 在精确算术下同谱 ⇒ H 经 Householder 抹平成普通三对角
#   ⇒ 同一套隐式位移 QL 直接可解。
add_executable(xf_tests_linalg_eigen_block Unit/Linalg/TestEigenBlock.cpp)
target_link_libraries(xf_tests_linalg_eigen_block PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_eigen_block PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_eigen_block CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_eigen_block COMMAND xf_tests_linalg_eigen_block)
set_tests_properties(unit_linalg_eigen_block PROPERTIES TIMEOUT 900)

# ── L2 非对称特征值单测（W35 批次：LOBPCG / Arnoldi / Krylov–Schur / 移位反迭代）──
# ✅ 2026-10-23 接线（负责人集成验证 · 裁定 211）：四个非对称 kind 由
#   `Linalg/Eigen/EigenAsym.cpp` 的层内接缝 `XfEigenAsym_Solve` 承担 ⇒
#   **外部基准对拍**（伴随矩阵解析谱 · 一维 Laplacian 闭式谱 · 稠密残差复核）⇒
#   **公共面（`Eigen.h`）零改动**（ABI 快照零漂移，实测 rc=0）。
#   实测：asserts=72 failed=0（接线前 asserts=41 failed=19）。
add_executable(xf_tests_linalg_eigen_asym Unit/Linalg/TestEigenAsymW35.cpp)
target_link_libraries(xf_tests_linalg_eigen_asym PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_eigen_asym PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_eigen_asym CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_eigen_asym COMMAND xf_tests_linalg_eigen_asym)
set_tests_properties(unit_linalg_eigen_asym PROPERTIES TIMEOUT 900)

# ── L2 排序选项有效性单测（coarsenRatio 显式拒绝 + deep 在 ND/NDS 真实现）────
# ✅ 2026-10-20 接线：`coarsenRatio` 由「全收」改「只收 0/0.1」（粗化未实现 ⇒
#   越界与"合法但未实现"的非默认值一律 XF_BAD_PARAM，**不静默接受**）；
#   `deep=1` 在 **ND/NDS 上真实现**（更深剖分 + 精确 nnz(L) 仲裁 ⇒ 填充**保证不劣**：
#   10×10 由 758 → 707，−6.7%）；其余族对 deep=1 显式拒绝。
#   ⚠ 7 族默认基线**逐字节不变**（探针 A 段 diff 为空）。
add_executable(xf_tests_linalg_ordopts Unit/Linalg/TestOrderingOpts.cpp)
target_link_libraries(xf_tests_linalg_ordopts PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_ordopts PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_ordopts CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_ordopts COMMAND xf_tests_linalg_ordopts)
set_tests_properties(unit_linalg_ordopts PROPERTIES TIMEOUT 900)

# ── L2 句柄级运算入口单测（SpMV/转置/块乘/向量三件套，239 断言）────────────
# ✅ 2026-10-20 接线（负责人集成验证）：`Oper.h` 的 13 个公共入口**全部真实实现**
#   （8 个句柄级入口 + 5 个探针/行归属入口）⇒ `src/Linalg/Oper/Stub.cpp` 已删除。
#   判据实测：句柄级 vs Raw 级 max|Δ| = 0.000e+00（同一函数路径）；对称声明 vs
#   朴素显式展开 0.000e+00，且两声明结果之差 5.566e+00（证明展开真发生）。
add_executable(xf_tests_linalg_oper Unit/Linalg/TestOperHandle.cpp)
target_link_libraries(xf_tests_linalg_oper PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_oper PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_oper CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_oper COMMAND xf_tests_linalg_oper)
set_tests_properties(unit_linalg_oper PROPERTIES TIMEOUT 900)

# ── L2 排序单测（外部度长度校验 + 确定性，583 断言）──────────────────────────
# ✅ 2026-10-20 接线（负责人集成验证）：`XfOrderingOpts.externalDegNums` 的长度校验
#   补齐后，**合法路径逐位不变**（探针 sha256 前后一致），非法长度返回 XF_BAD_PARAM
#   且零副作用。⚠ 该缺口经 ASan 证实是**真实越界读**（`OrderAmdLike` 读超声明长度的
#   外部度数组），不只是"缺返回码"。
add_executable(xf_tests_linalg_ordering Unit/Linalg/TestOrdering.cpp)
target_link_libraries(xf_tests_linalg_ordering PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_ordering PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_ordering CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_ordering COMMAND xf_tests_linalg_ordering)
set_tests_properties(unit_linalg_ordering PROPERTIES TIMEOUT 900)

# ── L2 直解族单测（稀疏 LU / 对称 LDLᵀ + 因子缓存，150 断言）───────────────
# ✅ 2026-10-20 接线（负责人集成验证）：`Sparse.h` 的 `XfMat_Factorize` /
#   `XfMat_Solve` **直解族**真实实现 ⇒ `Sparse/Stub.cpp` 里这两个入口的桩已由
#   `gen_stub` 重生成时移除（否则链接期重复定义）。
#   判据核心：稀疏直解 vs **测试内现写的稠密朴素解**在 SPD 上一致（相对误差 < 1e-10），
#   奇阵报 `XF_LINALG_SINGULAR`（`Sparse.h` rev4 补进失败矩阵后才可满足）。
add_executable(xf_tests_linalg_solve Unit/Linalg/TestSolve.cpp)
target_link_libraries(xf_tests_linalg_solve PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_solve PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_solve CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_solve COMMAND xf_tests_linalg_solve)
set_tests_properties(unit_linalg_solve PROPERTIES TIMEOUT 900)

# ── L2 层内三角施加接缝单测（D-10 裁定 120 采信①：置换透明 + 折入 D^{1/2}）────
# ✅ 2026-10-21 接线（负责人集成验证）：层内接缝 `XfCsr_LdltApplyRaw` /
#   `XfCsr_LdltCheckPositive`（定义于 `src/Linalg/Solve/Solve.cpp`）⇒ 公共面零变化
#   （ABI 快照仍 2543 条）。⚠ 本套件**直接声明**这两个层内符号（与 TestSparse /
#   TestSolve 同款）⇒ 测试层**不得** include 层内私有头（lint L001 路径感知）。
#   判据核心：两个算子与**独立稠密参考算子**逐元素相等（置换透明 + 折入 D^{1/2}）
#   · `C = Op⁻¹·A·Op⁻ᵀ` 的谱与独立稠密广义归约一致 · **逐对**验 `A·x = λ·B·x`
#   · 失败码逐条（裁定 120 裁定②的表）· 失败不出参 · 两次调用逐位相同。
add_executable(xf_tests_linalg_seam Unit/Linalg/TestLinalgSeam.cpp)
target_link_libraries(xf_tests_linalg_seam PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_seam PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_seam CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_seam COMMAND xf_tests_linalg_seam)
set_tests_properties(unit_linalg_seam PROPERTIES TIMEOUT 900)

# ── L2 对称广义特征值单测（裁定 82 D3 · 裁定 117 路线 A · 裁定 128 验收）──────────
# ✅ 2026-10-21 接线（负责人集成验证）：`Linalg/Eigen/EigenGeneral.cpp` 真实实现 ⇒
#   **`Linalg/EigenGeneral/Stub.cpp` 已同批摘除**（桩与实现同批切换）。
#   判据核心：逐对验 `A·x = λ·B·x` + `xᵀBx = 1`（normalize==1）+ 归约后的谱与
#   **独立稠密广义归约**一致 · 不定/半正定 B ⇒ `XF_LINALG_ILL_COND` ·
#   **A 未按对称声明 ⇒ `XF_LINALG_SHAPE`**（前提不满足）· `cond₁` 下界闸门。
add_executable(xf_tests_linalg_eigengeneral Unit/Linalg/TestEigenGeneral.cpp)
target_link_libraries(xf_tests_linalg_eigengeneral PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_eigengeneral PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_eigengeneral CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_eigengeneral COMMAND xf_tests_linalg_eigengeneral)
set_tests_properties(unit_linalg_eigengeneral PROPERTIES TIMEOUT 900)

# ── L2 用户预条件器 **v2 能力表**（`applyRaw` 裸通道）单测（裁定 147 验收）──────
# ✅ 2026-10-21 接线（负责人集成验证）：`Linalg/Precond/PrecondRaw.cpp` 真实实现 ⇒
#   `PrecondRaw.h`（**新公共头**）**冻结** ⇒ ABI 快照**同批**重基线（+6 / +7 条）。
#   判据核心：**裸通道与场级通道 `memcmp` 逐位相同**（同源 ⇒ 内核可保证）·
#   v1 表在登记期**大声拒绝**（`XF_BAD_PARAM`）· `version != 2` 一律**不读**新槽
#   （**唯一**解引用点加防御 ⇒ 旧表不被越界读取）· USER(v2) 端到端场级 vs 裸通道。
add_executable(xf_tests_linalg_precond_raw Unit/Linalg/TestPrecondRaw.cpp)
target_link_libraries(xf_tests_linalg_precond_raw PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_precond_raw PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_precond_raw CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_precond_raw COMMAND xf_tests_linalg_precond_raw)
set_tests_properties(unit_linalg_precond_raw PROPERTIES TIMEOUT 900)

# ── L8 疲劳曲线**分析级**登记与回读单测（裁定 115 丙-3 · 裁定 130 验收）───────
# ✅ 2026-10-21 接线（负责人集成验证）：`Solver/FatigueCurve/FatigueCurve.cpp` 真实实现 ⇒
#   **`Solver/FatigueCurve/Stub.cpp` 已同批摘除**（桩与实现同批切换）。
#   判据核心：登记后**释放宿主副本**仍可回读（**深拷贝**）· 同分析**同名即失败**且原条目
#   逐字未变 · 跨分析同名互不影响 · 回读是**借用只读视图**（落在分析 Arena 内）·
#   查不到 ⇒ `XF_NOT_IMPLEMENTED` 且不写出参 · 分析销毁后 ⇒ `XF_STALE_HANDLE`。
add_executable(xf_tests_solver_fatiguecurve Unit/Solver/TestFatigueCurve.cpp)
target_link_libraries(xf_tests_solver_fatiguecurve PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_fatiguecurve PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_fatiguecurve CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_fatiguecurve COMMAND xf_tests_solver_fatiguecurve)
set_tests_properties(unit_solver_fatiguecurve PROPERTIES TIMEOUT 900)

# ── L8 耦合子问题**故障带出**单测（裁定 79 走乙 · 裁定 131 验收）──────────────────
# ✅ 2026-10-21 接线（负责人集成验证）：`Solver/Coupled/CoupledFault.cpp` 真实实现 ⇒
#   **`Solver/CoupledFault/Stub.cpp` 已同批摘除**（桩与实现同批切换）。
#   判据核心：数值失败**也返 XF_OK**（判定 + 结构化故障写 ctx）· 白名单外码**原样透传**
#   · 报告不可用 ⇒ XF_INVALID_DATA · 父层参数非法 ⇒ 场数组未被触碰 · **别名禁令结构上成立**
#   （父层栈上另备 scratch）· 失败后场**半更新不回滚** · 无报告 ⇒ XF_NOT_IMPLEMENTED。
add_executable(xf_tests_solver_coupledfault Unit/Solver/TestCoupledFault.cpp)
target_link_libraries(xf_tests_solver_coupledfault PRIVATE xf_solver xf_core xf_linalg)
target_include_directories(xf_tests_solver_coupledfault PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_coupledfault CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_coupledfault COMMAND xf_tests_solver_coupledfault)
set_tests_properties(unit_solver_coupledfault PROPERTIES TIMEOUT 900)

# ── L8 耦合族**旧入口** `XfCoupled_Solve` 契约测试（裁定 78/96/106 · 裁定 137 验收）──
# ✅ 2026-10-21 接线（负责人集成验证）：`Solver/Coupled/Coupled.cpp` 真实实现 ⇒
#   **同名桩由 `gen_stub.py` 重生成并摘掉**（桩与实现同批切换；同头其余 9 个入口
#   的桩**仍在** ⇒ 该头尚未全族落地）。
#   判据核心：数值失败**也返 XF_OK**（判定 + 结构化故障写 ctx 故障槽）· **MATH
#   段码在族层被翻译掉**（不出现在公共返回码里）· 白名单外码**原样透传**（不翻译、
#   不写槽）· 回调的确切码**不丢**（落族私有状态 ⇒ 宿主可读回）· 参数非法 ⇒
#   `XF_BAD_PARAM` + **回调从未被调用** + **不写判定** · 失败后场**半更新不回滚**
#   · 同一输入两次调用 ⇒ 故障对象**逐字节**相同（确定性）。
add_executable(xf_tests_solver_coupled Unit/Solver/TestCoupled.cpp)
target_link_libraries(xf_tests_solver_coupled PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_coupled PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_coupled CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_coupled COMMAND xf_tests_solver_coupled)
set_tests_properties(unit_solver_coupled PROPERTIES TIMEOUT 900)

# ── L9 循环历程载体 `XfCycleSpectrum` 单测（裁定 135 起草 · 裁定 137 冻结验收）────
# ✅ 2026-10-21 接线（负责人集成验证）：`include/XF/Post/Result.h` rev4 冻结
#   （`XfCycleSpectrum` + `XfCycleSpectrumKind` + `XfCycleCountMethod`）⇒
#   ABI 基线**同批**重基线（2582 → 2626 条 · +44 = 28 FL + 16 EN · 0 删除）。
#   判据核心：布局（`structSize` 首字段 + 显式填充 ⇒ 尾部无隐式填充）· 容量下限
#   （正本 §2.2 的 `n_bins = 200` 放得下）· 两枚举序号连续且 0 = 未声明 · 1D/2D
#   互检总体（残余段不计入 · 半循环计入）· 逐位可复现（未用槽位恒为 0）。
#   ⚠ **本套件只测类型契约**（无入口 ⇒ 不测数值行为）；类型不带 `status` 字段
#   （Post 层惯例：类型不返码）⇒ 失败语义只写成**生产者义务**散文。
add_executable(xf_tests_post_resultmodel Unit/Post/TestResultModel.cpp)
target_link_libraries(xf_tests_post_resultmodel PRIVATE xf_post xf_core)
target_include_directories(xf_tests_post_resultmodel PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_post_resultmodel CACHE INTERNAL "" FORCE)

add_test(NAME unit_post_resultmodel COMMAND xf_tests_post_resultmodel)
set_tests_properties(unit_post_resultmodel PROPERTIES TIMEOUT 900)

# ── L8 疲劳族 **批 A + 批 B + 批 C** 单测（裁定 139/181 口径 · 裁定 142 验收）──
# ✅ 2026-10-21 接线（负责人集成验证）：`Solver/Fatigue/Fatigue.cpp` 真实实现 ⇒
#   同名桩由 `gen_stub.py` 重生成并**摘掉**（其余 2 个入口的桩**仍在**）。
# ✅ 2026-10-22 批 C 追加（裁定 138/181）：`XfFatigue_Life` 真实实现落地 ⇒
#   **本文件无新增测试目标**（仍是 `xf_tests_solver_fatigue` 同一个可执行文件，
#   新增 9 个用例进 `Unit/Solver/TestFatigue.cpp`）⇒ **接线零变更**。
#   判据核心：**闭式 oracle**（裁定 139/181 给定 · Python 独立复算）· 确定性
#   （两次调用逐位相同）· **9 组隔离变异每组单独判红**（含「去掉修正必须红」）·
#   旋转不变性（`param` 逐位相同）· 失败路径出参保持原值 · 批 C-2 哨兵 `−1` 口径。
#   ⚠ **诚实边界**：批 A/B 的三个入口**均无 `ctx` 形参** ⇒ 当时**物理上无法写
#   判定** ⇒ 判定纪律**不适用**；批 C 的 `XfFatigue_Life` **有** `ctx` 载荷
#   （`XfFatigueLoad`）⇒ 判定通道**存在** ⇒ 失败矩阵块逐条对拍（`XF_BAD_PARAM` /
#   `XF_NOT_IMPLEMENTED` / `XF_STALE_HANDLE` / `XF_INVALID_DATA`）。
add_executable(xf_tests_solver_fatigue Unit/Solver/TestFatigue.cpp)
target_link_libraries(xf_tests_solver_fatigue PRIVATE xf_solver xf_core xf_math xf_linalg)
target_include_directories(xf_tests_solver_fatigue PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_fatigue CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_fatigue COMMAND xf_tests_solver_fatigue)
set_tests_properties(unit_solver_fatigue PROPERTIES TIMEOUT 900)

# ── L2 稠密族单测·批次 1（BLAS-1 + 对称向量乘 + 对称性检查）──────────────────
# ✅ 2026-10-20 接线（负责人集成验证，DENSE-IMPL-BLAS）：`include/XF/Linalg/Dense.h`
#   rev2 的 6 个公共入口（`XfDense_Axpy`/`Scal`/`Dot`/`Nrm2`/`Symv`/
#   `CheckSymmetry`）**全部真实实现**（`src/Linalg/Dense/DenseBlas.cpp` +
#   `DenseCheck.cpp`）⇒ `Dense/Stub.cpp` 已由 `gen_stub.py` 重生成并摘掉这 6 个桩。
#   判据实测（组员自验 + 负责人复验）：**asserts=235 failed=0**；axpy/scal/symv
#   逐元素最大偏差 **0.000e+00**；dot 参考 2.25 相对误差 **0.000e+00**；
#   nrm2 = 6.2299678971885557；全零矩阵 `CheckSymmetry` ⇒ `XF_OK`（D-10 裁定 164）；
#   负路径逐条复验「失败时出参保持哨兵」。
#   ⚠ 该目标**只**链 `xf_linalg`：`Dense` 族走裸 `XfScalar*` 通道，不接 `XfField`。
add_executable(xf_tests_linalg_dense_blas Unit/Linalg/TestDenseBlas.cpp)
target_link_libraries(xf_tests_linalg_dense_blas PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_dense_blas PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_dense_blas CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_dense_blas COMMAND xf_tests_linalg_dense_blas)
set_tests_properties(unit_linalg_dense_blas PROPERTIES TIMEOUT 900)

# ── L2 稠密族单测·批次 2（LU 部分选主元 + LDLᵀ 无 pivot）────────────────────
# ✅ 2026-10-20 接线（负责人集成验证，DENSE-IMPL-FACTOR）：4 个公共入口
#   （`XfDense_LuFactor`/`LuSolve`/`LdltFactor`/`LdltSolve`）**全部真实实现**
#   （`src/Linalg/Dense/DenseFactor.cpp`）⇒ `Dense/Stub.cpp` 已由 `gen_stub.py`
#   重生成并摘掉这 4 个桩。
#   判据实测（组员自验 + 负责人复验）：**asserts=188 failed=0**；DCW-01 LU 残差
#   **2.220446e-16**、DCW-02 det **−3.683100739e+02**（相对误差 0、符号 −1）、
#   DCW-03 残差 **2.775558e-17**、DCW-04 ∏dᵢ **7.865521e+06** vs 精确 7865521
#   （误差 0）；基准为**长双精度独立 oracle** + **Leibniz 精确整数展开**。
#   负路径：NaN/Inf ⇒ `XF_OVERFLOW`；宿主分配器故意失败 ⇒ `XF_OOM`；哨兵逐位复验；
#   **输入缓冲分解前后逐位不变**。
#   ⚠ 该目标**只**链 `xf_linalg`：稠密族走裸 `XfScalar*` 通道。
add_executable(xf_tests_linalg_dense_factor Unit/Linalg/TestDenseFactor.cpp)
target_link_libraries(xf_tests_linalg_dense_factor PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_dense_factor PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_dense_factor CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_dense_factor COMMAND xf_tests_linalg_dense_factor)
set_tests_properties(unit_linalg_dense_factor PROPERTIES TIMEOUT 900)

# ── L2 稠密族单测·批次 3（QR：Householder + 秩判据）─────────────────────────
# ✅ 2026-10-20 接线（负责人集成验证，DENSE-IMPL-QR）：4 个公共入口
#   （`XfDense_QrFactor`/`QrSolve`/`QrApply`/`QrApplyT`）**全部真实实现**
#   （`src/Linalg/Dense/DenseQr.cpp`）⇒ `Dense/Stub.cpp` 已由 `gen_stub.py`
#   重生成并摘掉这 4 个桩（**余 5 个**仍由桩承担：Gemv/Trsv/Gemm/Syrk/Trsm）。
#   判据实测（组员自验 + 负责人复验）：**asserts=179 failed=0**；**6 种构建变体
#   全绿**（`-O0/-O1/-O2/-O3/-O3+FMA/ASan+UBSan`）—— 这一条是硬要求：FMA 变体会
#   改变舍入路径 ⇒ **跨舍入路径不成立的基线必须被发现**（DC-48 即因此被订正，
#   见 D-10 裁定 64）。DCW-05 残差 DS-1 **2.886580e-15** / DS-2 **4.440892e-15**；
#   DCW-06 正交性 **1.443290e-15**；DC-44 最小二乘误差 **1.148415e-12**
#   ≤ 32·ε·κ₂=1.740815e-10（余量 151.6×）；独立 MGS oracle 对拍 max|ΔR| 4.77e-15。
#   ⚠ **组员在过程中抓出并修掉一个真缺陷**：反射子缓冲原按「行步距 n」排布，
#   而反射子长度是 m−k ⇒ **m>n 时相邻段重叠** ⇒ 瘦形 Q 不正交（残差 9.09e+00）
#   而 R 仍正确 ⇒ **方阵数据全部掩盖了它**，非方阵 5×4 才暴露 ⇒ 已改紧凑排布。
#   ⚠ 该目标**只**链 `xf_linalg`：稠密族走裸 `XfScalar*` 通道。
add_executable(xf_tests_linalg_dense_qr Unit/Linalg/TestDenseQr.cpp)
target_link_libraries(xf_tests_linalg_dense_qr PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_dense_qr PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_dense_qr CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_dense_qr COMMAND xf_tests_linalg_dense_qr)
set_tests_properties(unit_linalg_dense_qr PROPERTIES TIMEOUT 900)

# ── L2 稠密族**白盒**判据单测（DCW-01~DCW-08）─────────────────────────────
# ✅ 2026-10-20 接线（负责人集成验证，DENSE-CASES-WB）：把 v1 判据里**写了但从无
#   测试执行**的 8 条白盒判据落成可执行断言 —— 经**层内接缝**（`XfDense_LuFactors`
#   / `XfDense_LdltFactors` / `XfDense_QrFactors`）**直取因子内部布局** ⇒
#   **公共面零变化**（不碰 `include/XF/**`）。
#   判据实测（组员交稿 + 负责人复验）：**asserts=138 failed=0**；DCW-01/03/05 残差
#   8.881784e-16 ~ 4.440892e-15；DCW-06 正交性 3.330669e-16 ~ 1.332268e-15；
#   DCW-02/04 行列式相对误差 0.000000e+00 ~ 1.742306e-16（Leibniz 精确整数展开
#   与三对角递推**互相对拍**）；独立 MGS oracle 对拍 max|ΔR| 8.881784e-16。
#   ⚠ **带「误读对照」**：把因子误读成 Lᵀ 时残差 2.665600e+02（正确读法 8.881784e-16）
#   ⇒ 防「判据恒真」的假绿。⚠ **数据集含非方阵**（7×4 / 9×2 / 4×3 / 6×6 / 5×5）
#   —— 方阵是 QR 缺陷的天然盲区（D-10 裁定 64 ⑤）。
add_executable(xf_tests_linalg_dense_whitebox Unit/Linalg/TestDenseWhitebox.cpp)
target_link_libraries(xf_tests_linalg_dense_whitebox PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_dense_whitebox PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_dense_whitebox CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_dense_whitebox COMMAND xf_tests_linalg_dense_whitebox)
set_tests_properties(unit_linalg_dense_whitebox PROPERTIES TIMEOUT 900)

# ── L2 稠密族单测·批次 4（trans 族：Gemv / Gemm / Syrk / Trsv / Trsm）────────
# ✅ 2026-10-20 接线（负责人集成验证，DENSE-TRANS）：**最后 5 个**公共入口由
#   `src/Linalg/Dense/DenseTrans.cpp` **真实实现**承担 ⇒ `Dense/Stub.cpp` 已
#   **整文件移出构建**（稠密族 19 个入口全部有真实实现）。
#   判据实测（组员自验 + 负责人复验）：**asserts=491 failed=0**；**6 种构建变体全绿**
#   （`-O0/-O1/-O2/-O3/-O3 -mfma/ASan+UBSan`）；**牙齿用变异测试坐实**（把实现下界
#   退回 `>= m` ⇒ 3 处红；`QrApply` 零维提前返回扩到 `n==0` ⇒ 2 处红）。
#   ⚠ **零维语义先实测后断言**（D-10 裁定 34 ①）：5 个入口的零维行为由探针实测后
#   写入断言（含「`QrApply` 内维 0 ⇒ y ← +0.0」「`QrApplyT` 内维 0 公共面**不可达**」）。
#   ⚠ `Trsm` 的行间距下界由 `>= m` **收紧为 `>= n`**（D-10 裁定 35）⇒ 旧用例
#   `m=2,n=3,ldb=2` 变非法 ⇒ 已改为合法下界正例 + **旧下界负例**（期望 BAD_PARAM）。
add_executable(xf_tests_linalg_dense_trans Unit/Linalg/TestDenseTrans.cpp)
target_link_libraries(xf_tests_linalg_dense_trans PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_dense_trans PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_dense_trans CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_dense_trans COMMAND xf_tests_linalg_dense_trans)
set_tests_properties(unit_linalg_dense_trans PROPERTIES TIMEOUT 900)

# ── L2 填充预估单测（AMDe 与真分解同口径，481 断言）─────────────────────────
# ✅ 2026-10-20 接线（负责人集成验证）：修前 AMDe 预估**系统性低估**填充
#   （grid2 估 656 / 实际 696 = 低估 5.8%；grid3 估 3218 / 实际 3933 = 低估 18.2%）
#   ⇒ 修后**逐位相等**（696/696、3933/3933）；其余族（NATURAL/RCM/ND/NDS/AMD/COLAMD）
#   的预估、nnz(L)、带宽、指纹、置换校验和**逐字节未变**。
add_executable(xf_tests_linalg_estfill Unit/Linalg/TestEstimateFill.cpp)
target_link_libraries(xf_tests_linalg_estfill PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_linalg_estfill PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_linalg_estfill CACHE INTERNAL "" FORCE)

add_test(NAME unit_linalg_estfill COMMAND xf_tests_linalg_estfill)
set_tests_properties(unit_linalg_estfill PROPERTIES TIMEOUT 900)


# ── T2 数值验证：解析基准集 + 数值原语自检 ─────────────────────────────────
# 这两个目标**不链接任何 XF 库**：解析解基准不依赖任何实现（裁定 D11），
# 这样 E/F/G 三组的实现在并行改动时不会让验证底座跟着红。它们只用标准库。
# ⚠ 两个文件各自提供 `int main()`，**必须各自成目标**——合成一个目标会在链接期
#   报 `multiple definition of 'main'`。这不是配置问题，两个 `main` 都合法。
foreach(_pair "analytic;TestNumericAnalytic" "convergence;TestNumericConvergence")
    list(GET _pair 0 _s)
    list(GET _pair 1 _src)
    add_executable(xf_tests_numeric_${_s} Numeric/${_src}.cpp)
    target_include_directories(xf_tests_numeric_${_s} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}          # "Framework/..." 形式（L001 白名单前缀）
        ${CMAKE_CURRENT_SOURCE_DIR}/Numeric) # "Framework/Analytic.h" 形式
    set(XF_TARGETS ${XF_TARGETS} xf_tests_numeric_${_s} CACHE INTERNAL "" FORCE)
    add_test(NAME numeric_${_s} COMMAND xf_tests_numeric_${_s})
    set_tests_properties(numeric_${_s} PROPERTIES TIMEOUT 120)
endforeach()

# ── T2 数值验证：稀疏直解 vs 稠密直解**跨族对账** ──────────────────────────
# ✅ 2026-10-20 接线（负责人集成验证，GATE-UNI）：稠密族落地 LU/LDLᵀ 后，
#   **跨族对账第一次成为可能**（此前稠密族只有头 ⇒ 无法对账）。
#   判据实测（组员自验 + 负责人复验）：**asserts=181 failed=0**，**6 种构建变体全绿**
#   （`-O0/-O1/-O2/-O3/-O3 -mfma/ASan+UBSan`，**关键判据行逐字相同** ⇒ 判据未钉死
#   实现相关量）；ASan 变体用**全量插桩**（`build/asan` 预编译库是旧件无稠密族
#   ⇒ 组员把 xf_core/xf_math/xf_linalg 一并用 sanitizer 重编）。
#   · **跨族解一致**：DS-A（5 点 Laplacian 6×6, n=36）稀疏 LDLᵀ vs 稠密 LDLᵀ
#     相对解差 **5.898124e-16**、稀疏 LU vs 稠密 LU **3.932083e-16**；DS-B 两者
#     **0.000000e+00**（逐位相同）。容差 = `2·κ₂·γ_n·ρ`（Trefethen–Bau §9.3），
#     **不**用实测残差反推（避免实现给自己打分）。
#   · **cond₂ 先独立验**：谱闭式 + 解析特征向量残差 + **自写长双精度幂迭代**
#     三路交叉 ⇒ 未借用被测分解。
#   · **奇阵**：真奇异 4×4 ⇒ 稀疏侧 `XfMat_Solve`/`Factorize` 与稠密侧
#     `LdltFactor`/`LuFactor` **均返 `XF_LINALG_SINGULAR`** 且不产生因子、x 保持哨兵。
#   · **码义分叉实证**：零首主元但可逆的 `[[0,1],[1,0]]` ⇒ 稀疏 LU **SINGULAR**
#     （无 pivot）而稠密 LU **XF_OK** 且解正确 ⇒ **实证「稀疏 SINGULAR = 遇零主元 /
#     稠密 LU SINGULAR = 真奇异」**（`Dense.h` 头注的码义分叉首次有实测支撑）。
#   · **反误读对照**：稠密侧若只填下三角 ⇒ 与稀疏 LU 差 8.715071e-01 ⇒
#     「整填且逐元素对称」是**承重**纪律 ⇒ 判据非恒真假绿。
# ⚠ 与同目录另两个目标不同：**本目标必须链接 XF 库**（稀疏 `XfMat_Solve` + 稠密
#   `XfDense_Lu/LdltFactor/Solve`）——另两个是**不链接**任何库的分析解基准。
add_executable(xf_tests_numeric_solveragreement Numeric/TestSolverAgreement.cpp)
target_link_libraries(xf_tests_numeric_solveragreement PRIVATE xf_linalg xf_math xf_core)
target_include_directories(xf_tests_numeric_solveragreement PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/Numeric)
set(XF_TARGETS ${XF_TARGETS} xf_tests_numeric_solveragreement CACHE INTERNAL "" FORCE)

add_test(NAME numeric_solveragreement COMMAND xf_tests_numeric_solveragreement)
set_tests_properties(numeric_solveragreement PROPERTIES TIMEOUT 120)




# ── Arena 载荷起点不变量回归（D-01）────────────────────────────────────────
add_executable(xf_tests_arena Unit/Core/TestArena.cpp)
target_link_libraries(xf_tests_arena PRIVATE xf_core)
target_include_directories(xf_tests_arena PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_arena CACHE INTERNAL "" FORCE)

add_test(NAME unit_arena COMMAND xf_tests_arena)
set_tests_properties(unit_arena PROPERTIES TIMEOUT 120)

# ── 真并发判据（D-10 裁定 183 ④ C-4：TSan 门禁的「零发现」曾**覆盖为空**）──────
# ⚠ 本套件是仓内**第一个**真起多线程、并对**跨线程共享状态**下判据的用例 ⇒
#   没有它，TSan 门禁跑的是**纯串行**代码 ⇒「TSan 零发现」是**空结论**
#   （一条没有内容的门禁比没有门禁更坏）。本套件顺带覆盖 `src/Core/Service/Thread.cpp`
#   这个产品侧唯一的 `std::thread` 封装。
# ⚠ **判据不得用 sleep**（睡多久是猜的 ⇒ 慢机上必 flaky ⇒ flaky 的门禁会被
#   习惯性忽略）⇒ 改用纯原子自旋屏障（release/acquire 建立 happens-before）。
add_executable(xf_tests_concurrency Unit/Core/TestConcurrency.cpp)
target_link_libraries(xf_tests_concurrency PRIVATE xf_core)
target_include_directories(xf_tests_concurrency PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_concurrency CACHE INTERNAL "" FORCE)

add_test(NAME unit_concurrency COMMAND xf_tests_concurrency)
set_tests_properties(unit_concurrency PROPERTIES TIMEOUT 300)

# ── L8 收敛故障通道单元测试（D-10 裁定 164：ctx 级 fault 通道 + 强制 verdict）────
add_executable(xf_tests_solver_fault Unit/Solver/TestSolverFault.cpp)
target_link_libraries(xf_tests_solver_fault PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_fault PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_fault CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_fault COMMAND xf_tests_solver_fault)
set_tests_properties(unit_solver_fault PROPERTIES TIMEOUT 120)

# ── L8 收敛诊断规则引擎单元测试（D-10 裁定 174：NextAction + FaultText 两纯函数真实化）──
# ⚠ 这两个入口此前是**生成桩**（恒返 XF_NOT_IMPLEMENTED）⇒ 「有 fault 读不出」= 事实上的
#   无出口（裁定 164 判据 4）。本测试覆盖 09 篇 §7.4 的 15 条规则表**逐条**映射。
add_executable(xf_tests_solver_convergence Unit/Solver/TestConvergence.cpp)
target_link_libraries(xf_tests_solver_convergence PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_convergence PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_convergence CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_convergence COMMAND xf_tests_solver_convergence)
set_tests_properties(unit_solver_convergence PROPERTIES TIMEOUT 120)

# ── L8 故障文本状态码通道单元测试（D-10 裁定 114/118：XfSolver_FaultTextStatus）──
# ⚠ 覆盖：容量不足 ⇒ XF_OVERFLOW + written 写**需求数** + buf **一个字节都不写**
#   （00 篇 §1.3 的容量通则）· 参数非法 ⇒ XF_BAD_PARAM + 两个出参都不写 ·
#   **故障结构不符契约**（尺寸/枚举/条数越界）⇒ XF_BAD_PARAM（**不是**
#   XF_NOT_IMPLEMENTED：那会把真错误伪装成「能力未落地」）· 与旧入口
#   XfSolver_FaultText 的文本**逐字节相同**（共用同一渲染器）· 截断边界 ·
#   无故障（code == XF_CONV_F_NONE）时也返回**非空**说明文本 · 确定性 ·
#   故障对象全程只读。
add_executable(xf_tests_solver_faulttext Unit/Solver/TestFaultText.cpp)
target_link_libraries(xf_tests_solver_faulttext PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_faulttext PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_faulttext CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_faulttext COMMAND xf_tests_solver_faulttext)
set_tests_properties(unit_solver_faulttext PROPERTIES TIMEOUT 120)

# ── L8 层内上下文单元测试（D-10 裁定 172：唯一层内上下文类型 + 按分析借用入口）────
# ⚠ 覆盖：fault 位于**偏移 0**（裁定 172 ① 的硬约定，用 static_assert 钉死）·
#   structSize 语义 · AskCtx 的三条负路径（不写出参）· 同一分析两次借用**同一指针**·
#   不同分析**不同指针** · 与 Solver/Fault.h 的接缝（ReportVerdict 写入 ⇒ AskVerdict 读回，
#   且**另一分析不串台**）· 惰性创建 XF_OOM（FATAL）的哨兵语义。
add_executable(xf_tests_solver_layerctx Unit/Solver/TestLayerCtx.cpp)
target_link_libraries(xf_tests_solver_layerctx PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_layerctx PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_layerctx CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_layerctx COMMAND xf_tests_solver_layerctx)
set_tests_properties(unit_solver_layerctx PROPERTIES TIMEOUT 120)

# ── L8 Analysis 族单元测试（D-10 裁定 68：Analysis 最小真实化 + ctx 归属模型）────
# ⚠ 覆盖：分析创建/加步/查步/跑步/问规格/重启/斜坡求值/销毁的完整生命周期 ·
#   XfSolverCtx 作为分析对象的内嵌成员（ctx 零堆分配）· 不收敛走 XF_OK + outcome
#   （不伪成功）· 步时间连续性与增量号边界 · 失败路径一律不写出参。
add_executable(xf_tests_solver_analysis Unit/Solver/TestAnalysis.cpp)
target_link_libraries(xf_tests_solver_analysis PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_analysis PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_analysis CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_analysis COMMAND xf_tests_solver_analysis)
set_tests_properties(unit_solver_analysis PROPERTIES TIMEOUT 120)

# ── L8 Transient 族单元测试（D-10 裁定 78 · 3′ 子项② 的**模板族**）────────────
# ⚠ 覆盖：族**每次返回 XF_OK 都写一次判定**（D9 契约）—— 收敛写 XF_STEP_CONVERGED
#   且故障为空 · 子步长低于 dtMin 写 XF_STEP_TERM_MININC + 故障 code=XF_CONV_F_ITER_LIMIT ·
#   宿主侧经 XfSolver_AskFault（按 Analysis 句柄的只读转发）读到**同一份**判定与故障 ·
#   **跨步不串台**（步首复位故障槽）· **跨分析隔离**（一分析一 ctx）·
#   族私有状态表（内核私有头 src/Solver/SolverInternal.h）随分析 Arena 分配与释放。
# ⚠ 桩手术与接线由负责人统一做：Solver/Transient/Stub.cpp 在**同批**删除
#   （否则链接期重复定义 —— gen_stub 只认**在构建里**的实现）。
add_executable(xf_tests_solver_transient Unit/Solver/TestTransient.cpp)
target_link_libraries(xf_tests_solver_transient PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_transient PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_transient CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_transient COMMAND xf_tests_solver_transient)
set_tests_properties(unit_solver_transient PROPERTIES TIMEOUT 120)

# ── L8 Spectral 族单元测试（D-10 裁定 78 · 3′ 子项② 的第 2 族 · **双通道**）────
# ⚠ 覆盖：族**每次返回 XF_OK 都写一次判定**（D9 契约）—— 收敛写 XF_STEP_CONVERGED
#   且故障为空 · 不收敛写 XF_STEP_TERM_NOSOLUTION + 故障 code=XF_CONV_F_ITER_LIMIT ·
#   **双通道**：不收敛**既返 `XF_LINALG_NO_CONVERGE`（LINALG 段 · 段语义正确 ⇒ 保留）
#   又写 ctx fault 槽**（并存互不替代）· 宿主侧经 XfSolver_AskFault 读到同一份判定与故障 ·
#   **跨步不串台** · **跨分析隔离** · 私有状态填 XF_FAMILY_SPECTRAL 槽（由分析层分配）。
# ⚠ 诚实边界：本族公共面**无矩阵取值通道** ⇒ 不求解特征值 ⇒ modeNums/iterTotal 恒 0、
#   频带恒 −1 ⇒ 不得当「模态已求得」判据（已写进族头散文）。
# ⚠ 桩手术与接线由负责人统一做：Solver/Spectral/Stub.cpp 在**同批**删除。
add_executable(xf_tests_solver_spectral Unit/Solver/TestSpectral.cpp)
target_link_libraries(xf_tests_solver_spectral PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_spectral PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_spectral CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_spectral COMMAND xf_tests_solver_spectral)
set_tests_properties(unit_solver_spectral PROPERTIES TIMEOUT 120)

# ── L8 Heat 族单元测试（D-10 裁定 96 · 3′ 子项② 的**第 3 族**）────────────────
# ⚠ 覆盖：族**每次返回 XF_OK 都写一次判定**（D9 契约）—— 收敛写 XF_STEP_CONVERGED
#   且故障为空 · 不收敛写非 CONVERGED 判定 + 结构化故障（code=XF_CONV_F_ENERGY
#   相变区间过窄 / XF_CONV_F_ITER_LIMIT 步长降至 dtMin 仍不可解析）·
#   **action 恒 XF_ACT_FIX_MODEL**（模型病态 ⇒ 改模型；≠ Transient 的 REDUCE_STEP、
#   ≠ Spectral 的双通道）· 宿主侧经 XfSolver_AskFault 读到同一份判定与故障 ·
#   **跨步不串台** · **跨分析隔离** · 私有状态填 XF_FAMILY_HEAT 槽（分析层分配）。
# ⚠ **诚实边界**：本族公共面**无面网络/场** ⇒ 「辐射 Picard 迭代超限」本批**不可达**
#   （不是造假，是尚未具备触发条件）；`XfHeat_AskEnthalpy` / `XfHeat_ViewFactor` /
#   `XfHeat_AskTemperature` 明确返 XF_NOT_IMPLEMENTED（其 XF_OK 承诺已退役）。
# ⚠ 桩手术与接线由负责人统一做：Solver/Heat/Stub.cpp 在**同批**删除。
add_executable(xf_tests_solver_heat Unit/Solver/TestHeat.cpp)
target_link_libraries(xf_tests_solver_heat PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_heat PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_heat CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_heat COMMAND xf_tests_solver_heat)
set_tests_properties(unit_solver_heat PROPERTIES TIMEOUT 120)

# ── L8 Fluid 族单元测试（D-10 裁定 108 · 3′ 子项② 的**第 4 族**）────────────────
# ⚠ 覆盖：族**每次返回 XF_OK 都写一次判定**（D9 契约）—— 收敛写 XF_STEP_CONVERGED
#   且故障为空 · 不收敛写 XF_STEP_TERM_NOSOLUTION + 结构化故障（code=XF_CONV_F_ITER_LIMIT
#   / action=FIX_MODEL 或 REDUCE_STEP）· 宿主侧经 XfSolver_AskFault 读到同一份判定与故障 ·
#   **跨步不串台** · **跨分析隔离** · 私有状态填 XF_FAMILY_FLUID 槽（分析层分配）。
# ⚠ **诚实边界**：本族公共面**无场/网格/矩阵通道** ⇒ 流体方程**不被求解** ⇒
#   残差**不可算**（报 0，**不是**「测得 0」）⇒ 收敛判据是**迭代/工作可行性**，
#   **不是残差**；控制体几何不可算 ⇒ `XfFluid_BuildCells` 返 XF_NOT_IMPLEMENTED。
# ⚠ 桩手术与接线由负责人统一做：Solver/Fluid/Stub.cpp 在**同批**删除。
add_executable(xf_tests_solver_fluid Unit/Solver/TestFluid.cpp)
target_link_libraries(xf_tests_solver_fluid PRIVATE xf_solver xf_core)
target_include_directories(xf_tests_solver_fluid PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_solver_fluid CACHE INTERNAL "" FORCE)

add_test(NAME unit_solver_fluid COMMAND xf_tests_solver_fluid)
set_tests_properties(unit_solver_fluid PROPERTIES TIMEOUT 120)

# ── L1 Math 单元测试（W3-O100：测试长期存在却从未注册 ⇒ 缺陷不可见）────────
# ⚠ 这两个测试**此前从未注册进 ctest**：L1 数学层（Predicate / Quadrature /
#   Tensor / Value）的实现与单测都躺在树上，却一次也没跑过。首次注册即暴露
#   43 处真实失败（TestMath 38 处、TestPredicate 5 处，其中 1 处来自实现
#   自带的 `XfPred_SelfTest` 返回 7）。见 `docs/BACKLOG/queue.json` 的
#   MATH-PRED / MATH-QUAD 两项。
#   **红灯是正确状态**：失败是真的，藏起来才是事故。"门禁全绿 ≠ 能工作"
#   （`24 篇 §8.1b`）在本层的具体形态就是——测试没注册 ⇒ 缺陷隐形。
add_executable(xf_tests_math Unit/Math/TestMath.cpp)
target_link_libraries(xf_tests_math PRIVATE xf_math xf_core)
target_include_directories(xf_tests_math PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_math CACHE INTERNAL "" FORCE)

add_test(NAME unit_math COMMAND xf_tests_math)
set_tests_properties(unit_math PROPERTIES TIMEOUT 900)

add_executable(xf_tests_math_pred Unit/Math/TestPredicate.cpp)
target_link_libraries(xf_tests_math_pred PRIVATE xf_math xf_core)
target_include_directories(xf_tests_math_pred PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_math_pred CACHE INTERNAL "" FORCE)

add_test(NAME unit_math_pred COMMAND xf_tests_math_pred)
set_tests_properties(unit_math_pred PROPERTIES TIMEOUT 300)

# ── L1 Math · 张量与主值分解单元测试（队列项 TEST-TARGET-UNREGISTERED · W3-C）──
# ⚠ **本文件此前从未被任何 CMakeLists.txt 引用** ⇒ ⇒ 它的断言**一次都没跑过**
#   ⇒ ⇒ 「全绿」在这条路径上**没有信息量**（本仓最贵的陷阱之一：**测试文件存在
#   ≠ 断言跑过**；见 `24 篇 §8.1b`「门禁全绿 ≠ 能工作」在 L1 层的具体形态）。
#   ⇒ 本次按 `xf_tests_math_pred` 的体例接线，**断言零改动**（不得顺手改测试内容）。
# ★ **本套件锁的是 I2 的「全量」口径 canary**：静水 σ = diag(−p,−p,−p) ⇒
#   I2 = ½(I1² − tr σ²) = 3p²（**不是 0**；静水时为 0 的是**偏差**二阶不变量 J2），
#   且 p = 100 MPa 时三个量皆可精确表示 ⇒ **逐位精确**（口径见
#   `include/XF/Math/Tensor.h` 与 `03 篇 §5.2`）。⇒ ⇒ 任何「把 I2 改成偏差口径」
#   的改动会在此**立刻变红**，而不是悄悄改掉冻结契约。
# ⚠ **库链核对**：`XfTensor_*` / `XfEigen_Symmetric3*` 全部实现于
#   `src/Math/Tensor/Tensor.cpp`（属 `xf_math`），`xf_math` 已 PUBLIC 链 `xf_core`
#   ⇒ ⇒ 故链 `xf_math xf_core`（与同族 `xf_tests_math` / `xf_tests_math_pred` 一致）。
# ⚠ **规模数口径**（不得凭印象引用）：静态断言调用点 **69** 处（复算：
#   `grep -o -E 'XF_ASSERT_[A-Z]+\(' tests/Unit/Math/TestTensor.cpp | wc -l`）；
#   运行期断言执行数 **169** 次（复算：`ctest -R unit_math_tensor --output-on-failure`
#   输出的 `asserts=` 行 ⇒ 实测 `asserts=169 failed=0`）。
add_executable(xf_tests_math_tensor Unit/Math/TestTensor.cpp)
target_link_libraries(xf_tests_math_tensor PRIVATE xf_math xf_core)
target_include_directories(xf_tests_math_tensor PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_math_tensor CACHE INTERNAL "" FORCE)

add_test(NAME unit_math_tensor COMMAND xf_tests_math_tensor)
set_tests_properties(unit_math_tensor PROPERTIES TIMEOUT 300)
# ── G12 门禁反例测试集：每条规则一条反例 + 一条正例 ─────────────────────────
# ⚠ **沙箱必须落在 `${CMAKE_BINARY_DIR}` 而不是本目录**：lint.py 的 L005 对路径含
#   `/tests/` 的文件整条豁免（测试层允许异常），沙箱若在 tests/ 下，L005 的反例
#   会因豁免而永远抓不到 —— 一条「永远绿的规则」被登记成「已验证」。测试内另有
#   一条前置断言守住这一点。
set(XF_GATE_SANDBOX "${CMAKE_BINARY_DIR}/xf_gate_sandbox")

# 目录骨架在**配置期**建好：测试运行期只写/删文件，不做目录创建
# （`file(MAKE_DIRECTORY)` 可移植，而运行期建目录在 Windows 上需要非标准头，
#   而 lint 的 L001 白名单并不放行它们）。
set(XF_GATE_LAYOUT
    lint/L001_neg/src                 lint/L001_pos/src
    lint/L001_priv_neg/src            lint/L001_priv_pos/src
    lint/L003_neg/src                 lint/L003_pos/src
    lint/L004_neg/src                 lint/L004_pos/src
    lint/L005_neg/src                 lint/L005_pos/src
    lint/L005_exempt/src
    lint/L008_neg/src                 lint/L008_pos/src
    lint/L013_neg/src/Math            lint/L013_pos/src/Math
    lint/L010_neg/include/XF          lint/L010_pos/include/XF
    depscan/D001_neg/src/Math         depscan/D001_pos/src/Math
    depscan/D002_neg/src/Linalg       depscan/D002_pos/src/Linalg
    depscan/D003_neg/src/Linalg       depscan/D003_pos/src/Linalg
    depscan/D004_neg/include/XF/Math  depscan/D004_neg/src/Math
    depscan/D004_pos/include/XF/Math  depscan/D004_pos/src/Math
    plancheck/P001_neg/src            plancheck/P001_pos/src
    plancheck/P002_neg/src            plancheck/P002_pos/src
    plancheck/P003_priv_neg/src/Math  plancheck/P003_priv_pos/src/Math
    plancheck/P003_pub_neg/include/XF/Math plancheck/P003_pub_pos/include/XF/Math
    plancheck/P004_neg/src            plancheck/P004_pos/src
    plancheck/P005_neg/src            plancheck/P005_pos/src
    plancheck/P006_neg/src            plancheck/P006_pos/src
    failmatrix/FAILMATRIX_bad/include/XF/Linalg
    failmatrix/FAILMATRIX_bad/include/XF/Core
    failmatrix/FAILMATRIX_ok/include/XF/Linalg
    failmatrix/FAILMATRIX_ok/include/XF/Core)
foreach(_p IN LISTS XF_GATE_LAYOUT)
    file(MAKE_DIRECTORY "${XF_GATE_SANDBOX}/${_p}")
endforeach()

add_executable(xf_tests_gate_gatecases Gate/TestGateCounterexamples.cpp)
target_include_directories(xf_tests_gate_gatecases PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}            # "Framework/Assert.h" 形式（lint L001 白名单前缀）
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework) # "Assert.h" 形式
set(XF_TARGETS ${XF_TARGETS} xf_tests_gate_gatecases CACHE INTERNAL "" FORCE)

# 本套件要**调用** Python 跑三个门禁脚本，故需要解释器路径。与下方门禁块各自
# 独立 find_package：重复调用是无害的，且这样本节自成一体、不依赖后文顺序。
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    target_compile_definitions(xf_tests_gate_gatecases PRIVATE
        XF_GATE_PY="${Python3_EXECUTABLE}"
        XF_GATE_TOOLS="${CMAKE_SOURCE_DIR}/tools"
        XF_GATE_SANDBOX="${XF_GATE_SANDBOX}"
        XF_GATE_CASES="${CMAKE_CURRENT_SOURCE_DIR}/Gate/cases")
    add_test(NAME gate_counterexamples COMMAND xf_tests_gate_gatecases)
    set_tests_properties(gate_counterexamples PROPERTIES TIMEOUT 300)
else()
    # ⚠ **如实登记为"未注册"，不静默跳过**（`24 篇 §8.4`：SKIP ≠ PASS）。
    #   没有解释器 ⇒ 每条门禁规则的"是否真能抓违规"都无从证明。
    message(WARNING
        "XF: 未找到 Python3 解释器，门禁反例测试集（gate_counterexamples）"
        "不会注册为 CTest 用例。这**不会**让构建失败，但意味着 L001-L014 / "
        "D001-D004 / P001-P006 中除本文件已跑的其余规则处于"
        "「未验证」状态——请在 CI 中补齐。")
endif()


# ── G13 常驻开发队列完整性门禁 ─────────────────────────────────────────────
# 队列是常驻开发的**持久工作记忆**。若队列本身失守（缺验收/缺所有权/
# ready 项撞文件），整个常驻机制就退化成"又一轮手工派工"。
# 本门禁把可静态查的硬约束变成可判红的检查。
add_test(NAME gate_dispatch
         COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/dispatch.py --check)
set_tests_properties(gate_dispatch PROPERTIES TIMEOUT 60)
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
    # G10 死选项门禁：公共结构体字段 / 函数形参 / 被丢弃的字段访问「写了从不读」
    # （`tools/deadopts.py`）。⚠ 登记项**不是豁免**：照常打印、`--strict` 可判红。
    #   自证见 `docs/DEFECTS/evidence/deadopts_selftest.md`。
    add_test(NAME gate_deadopts
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/deadopts.py
                     --root ${CMAKE_SOURCE_DIR})
    # G9 幽灵 API 门禁：反向幽灵（实现外泄）+ 散落接缝声明（无单一事实源）
    # （`tools/ghostapi.py`）。层内接缝（声明在 `src/**` 私有头、刻意不进公共面）
    # **不判红**，只单列计数。自证见 `docs/DEFECTS/evidence/ghostapi_selftest.md`。
    add_test(NAME gate_ghostapi
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/ghostapi.py
                     --root ${CMAKE_SOURCE_DIR})
    # G15 散文层对账门禁：逐入口比对该头的 `@return`/`@retval` 散文与入口失败矩阵块
    # （`tools/prose_matrix_check.py`）。⚠ 默认**只报不判红**（PM001 = 散文承诺了而矩阵
    # 未列 ⇒ 真实契约缺口；PM002 = 矩阵列了而散文未提，多为裁定 156⑥ 的**前瞻性列码**
    # ⇒ 不判红；PM003 = 矩阵有行但找不到散文 ⇒ 先单列）。`--strict` 可令 PM001 判红。
    #   矩阵侧一律 import 复用 `tools/failmatrix.py` 的解析器（不另写定位逻辑）。
    #   自证见 `tools/prose_matrix_check.py --selftest`（反例改前 0 报 / 改后 1 报）。
    add_test(NAME gate_prose_matrix
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/prose_matrix_check.py
                     --root ${CMAKE_SOURCE_DIR})
    # G16 编码门禁：全仓 U+FFFD 替换字符 + 非 UTF-8 文件（`tools/enccheck.py`）。
    # 成因（`docs/DEFECTS/D-10-dense-rulings.md` 登记 B）：中文经模型输出通道写回文件时
    # 部分 UTF-8 字节被替换成 U+FFFD ⇒ 设计资料（唯一设计事实源）与公共头（冻结契约）
    # 的文字被截断 ⇒ 语义残缺。**命中即红、不设豁免**：本门禁是机制性封堵。
    # ⚠ 文档若要举例说明该字符，必须用**码位/字节描述**，不得嵌入原始替换字符，
    #   否则本门禁会命中该文档而**自指失效**（工具自身用 `chr(0xFFFD)` 构造）。
    #   自证见 `tools/enccheck.py --selftest`（反例改前 0 报 / 改后 1 报）。
    add_test(NAME gate_enccheck
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/enccheck.py
                     --root ${CMAKE_SOURCE_DIR})
    # G8 确定性门禁：1/2/4/8 线程 / 重复 100 次 / 跨进程 / 1/2/4/8 域下**逐位相同**
    # （`tools/determinism.py`）。自证见 `docs/DEFECTS/evidence/determinism_selftest.md`。
    # ⚠ 首次运行要**编译 XF 的 L2 实现**（工具自建探针）⇒ 耗时以分钟计 ⇒ TIMEOUT 给足。
    # ⚠ 无编译器 / 编译失败 ⇒ 工具退出码 2（门禁不可用）⇒ 用例会红，**不会静默通过**。
    add_test(NAME gate_determinism
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/determinism.py
                     --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(gate_determinism PROPERTIES TIMEOUT 1800)
    # 门禁「**前提缺失 ⇒ 判红**」守卫的反例自测（裁定 202）。
    # ⚠ 它锁住四道门禁（lint / plancheck / unimplscan / deadopts）在
    #   「判据前提路径缺失」时**必须判红** ⇒ 不再「扫描量缩水却仍判绿」。
    # ⚠ 附带锁住「**既有断言零放松**」：既有反例套件的断言一条未改。
    # 自证见 `tests/Unit/Gate/TestGatePremise.py`（21 条断言）。
    add_test(NAME gate_premise
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestGatePremise.py)
    # 门禁「**显式豁免开关**」`--allow-missing-premise` 的反例自测
    # （`GATE-PREMISE-SANDBOX-FLAG` · 裁定 202 ⑨）。
    # ⚠ 它锁住四件事：① **默认判据一字不变**（不带开关 ⇒ 前提缺失照旧判红：
    #   lint / plancheck / unimplscan ⇒ 1 · deadopts ⇒ 2）；② 带开关 ⇒ 前提缺失
    #   **仍打印**「前提缺失 N 处」（留痕）但不再判红；③ **豁免只作用于前提缺失**
    #   ⇒ 真实违规**仍判红**（阴性对照）；④ **豁免必须显式** ⇒ 未接入该开关的
    #   门禁**拒绝**该开关（depscan ⇒ rc=2）⇒ 不存在「自动识别沙箱」的隐式兜底。
    # 自证见 `tests/Unit/Gate/TestGatePremiseExempt.py`。
    add_test(NAME gate_premise_exempt
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestGatePremiseExempt.py)
    # G14 失败矩阵门禁（`tools/failmatrix.py`）的**到期判据**反例自测（裁定 200）。
    # ⚠ 它锁住三件事：① **路径无关**（头搬家 ⇒ 到期判据**仍活着** ⇒ 仍按
    #   「已到期」判红 ⇒ **不是**「因为路径缺失才红」）；② **前提缺失 ⇒ 判红**
    #   （判据失能 ⇒ 不许伪装成「还没到期」）；③ **既有保守口径一条未放松**
    #   （`头rev` 读不出来 ⇒ 仍不判红 + 显式点出）。
    # 自证见 `tests/Unit/Gate/TestFailmatrixExpiry.py`。
    add_test(NAME gate_failmatrix_expiry_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestFailmatrixExpiry.py)
    # G8 确定性门禁（`tools/determinism.py`）的**源清单缺项**反例自测（裁定 200）。
    # ⚠ 清单里点名的源文件被搬家 / 改名 ⇒ 必须**点名报出**并判红（退出码 2）
    #   ⇒ 不再「静默从清单里消失」（那会让门禁带着**残缺的**被测集照样跑，
    #   只剩「探针编译失败」这种误导性症状）。
    # 自证见 `tests/Unit/Gate/TestDeterminismSources.py`。
    add_test(NAME gate_determinism_sources_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestDeterminismSources.py)
    # G5-ptr 指针字段门禁：公共结构体**指针字段**槽位（存在性 · 序号 · 指针类别）
    # （`tools/abi_ptr.py`）。⚠ 与 G5（`tools/abi.py`）**互补**：G5 的 `FIELD_RE`
    # 类型候选表里没有 `void` ⇒ 非 const `void*` 字段不进 G5 快照 ⇒ 它们的增 / 删 /
    # 改名 / 重排不被 G5 捕获；本门禁补上（**主快照 2541 条零重基线**）。
    # ⚠ 登记项**不是豁免**：照常打印、单列计数、`--strict` 可判红、删掉登记行即恢复
    # 判红。⚠ 退出码 2 = 门禁**不可用**（基线缺失 / 有判不了的成员 / 同名成员）
    # ⇒ 用例会红，**绝不静默通过**。自证见 `tests/Unit/Gate/TestAbiPtr.py`。
    add_test(NAME gate_abi_ptr
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/abi_ptr.py
                     --check --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_abi_ptr_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestAbiPtr.py)
    # 失败矩阵块**几何**门禁（`tools/matrix_geom.py`）：码列起点 == 分隔线第二组起点 ·
    # 出参**单元格**起点 == 分隔线第三组起点（裁定 76 定案的锚点口径）。⚠ 与 G15
    # （`tools/prose_matrix_check.py`）**互补**：G15 对账「散文承诺 vs 矩阵列码」，
    # 本门禁只管**列位几何** ⇒ 两者正交。⚠ **零白名单 / 零豁免**：无 `--strict`
    # （无可升级项）；退出码 0/1/2 对齐 `abi_ptr`（2 = 门禁不可用 ⇒ 用例红，绝不静默通过）。
    # ⚠ **不判入口列**（全仓 15 头的数据行是 3 空格前缀 ⇒ 入口名@3 而分隔线 G1@5 ⇒ 判必假红）
    # · **不判标签行**（CJK 显示宽度分叉）· **不判行宽**（5 块顶满 120 列）。
    # 自证见 `tests/Unit/Gate/TestMatrixGeom.py`（7 组变异：码列左移 / 出参右移 / 分隔线组数 /
    # 行前缀形态 / 空块与无块头 / 溢出余量 / 续行出参）。
    add_test(NAME gate_matrix_geom
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/matrix_geom.py
                     --check --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_matrix_geom_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestMatrixGeom.py)
    # 回调 typedef 的**散文承诺**门禁（`tools/typedef_prose.py`）：承诺码**合法性**
    # （必须在 `Core/Status.h` 的登记表内）+ **契约冻结**（承诺码集合的增/删/改名）。
    # ⚠ 与 G15（`tools/prose_matrix_check.py`）**互补**：G15 把回调 typedef **不算作
    # 入口**（实测 0/55 命中 `ENTRY_RE`）⇒ 其 `@return` 承诺**不进任何对账面** ⇒
    # 回调契约的散文承诺此前**无门禁兜底**（裁定 79 登记的盲区）。
    # ⚠ **两级档位**（范式对齐 `tools/abi_ptr.py`）：契约级（有 P 行无 R 行）判红并
    # 计入契约漂移；默认档（有 R 行）只单列、默认不判红、`--strict` 判红、
    # **删行即恢复判红**（登记 ≠ 豁免）。**零白名单 / 零豁免**。
    # 退出码 0/1/2 对齐 `abi_ptr`（2 = 门禁不可用 ⇒ 用例红，绝不静默通过）。
    # 自证见 `tests/Unit/Gate/TestTypedefProse.py`（9 组变异，含 `--strict` 档位对照）。
    add_test(NAME gate_typedef_prose
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/typedef_prose.py
                     --check --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_typedef_prose_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestTypedefProse.py)
    # 族名引用口径门禁（`tools/family_name.py`）：**同头并存收口** —— 凡用简称处，
    # 其所属清单的**全名**须在**同一头**某处出现一次（读者可反查）。
    # ⚠ **分场景**（裁定 87②）：**表内不动**（密集数据区，简称可读性优先）·
    #   **表外散文用全名** ⇒ 判据能区分表内 / 表外。
    # ⚠ **不用裸 token**：含 `_` 的多词记号恒为符号引用；单词记号须有证据
    #   （反引号内 / 紧邻符号分隔符 / 紧邻另一 ALLCAPS 记号），且**单词 tail 只报
    #   不判**（与英文词不可区分 ⇒ 判红必误报）。
    # ⚠ **零白名单**；9 个撞名 tail 走**域判定登记**（FAMILY-DOMAIN/CODE-DOMAIN/
    #   BOTH）⇒ 未登记 ⇒ FN004（`--strict` 判红）；**删登记行即恢复判红**。
    # ⚠ **禁并入 `prose_matrix_check`**（裁定 87③：负责人实测 `resolve_code('SHAPE')`
    #   → `XF_LINALG_SHAPE` ⇒ 放宽 token 口径必假 PM001）。
    # 退出码 0/1/2 对齐 `abi_ptr`（2 = 门禁不可用 ⇒ 用例红，绝不静默通过）。
    # 自证见 `tests/Unit/Gate/TestFamilyName.py`（7 组变异，含 exit 2 与删登记行）。
    add_test(NAME gate_family_name
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/family_name.py
                     --check --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_family_name_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestFamilyName.py)
    # 整数句柄族**出参深度**门禁（`tools/handle_outdepth.py`）：整数句柄族（`typedef
    # XfHandle XfXxx;` 形态，**机械识别**）的创建型出参**指针深度必须 = 1**。
    # ⚠ **只作用于整数句柄族**：真指针族（不透明结构体）的 `T**` 是**既有正确惯例**
    #   ⇒ 判据若把它判红就是**误报** ⇒ 口径隔离由自测覆盖。
    # ⚠ **槽位地址惯例单列**（`XfEigen_Create` / `XfOrder_Create` / `XfPrecond_Create`）
    #   ⇒ 登记（理由 + 消零条件），**不判红**。
    # ⚠ **三级**（对齐 `abi_ptr` / `typedef_prose` 的登记范式）：契约级 HO001/002/003
    #   ⇒ 判红；登记档 HO004 ⇒ 单列、默认不判红、`--strict` 判红、**删登记行即恢复
    #   判红**；提示级 HO005 ⇒ 永不红。**零白名单 / 零豁免**。
    # 退出码 0/1/2 对齐 `abi_ptr`（2 = 门禁不可用 ⇒ 用例红，绝不静默通过）。
    # 自证见 `tests/Unit/Gate/TestHandleOutdepth.py`（8 组变异，含「真指针族不得判红」）。
    add_test(NAME gate_handle_outdepth
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/handle_outdepth.py
                     --check --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_handle_outdepth_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestHandleOutdepth.py)
    # G13 常驻开发队列门禁（`tools/dispatch.py`）的**反例自测**。
    # ⚠ **被测的是「文件所有权冲突」判定必须认目录包含关系**（裁定 180）：
    #   旧实现按逐字符相同判 ⇒ 「拥有目录 `include/XF/Solver/`」与
    #   「拥有其下文件 `include/XF/Solver/Fatigue.h`」被判为**不冲突**
    #   ⇒ 两个组员会被同时派到同一目录树 ⇒ **并行踩踏**。
    # ⚠ 自测含**牙齿自证**：把规则退回「逐字符相同」⇒ 必须**漏检**（变绿）
    #   ⇒ 证明这条规则确实在咬，而不是本来就有别的机制在拦。
    # ⚠ 含**阴性对照**：同前缀不同名的兄弟文件（`Fatigue.h` vs `FatigueCurve.h`）
    #   ⇒ **不得**判冲突（前缀检测不得误伤）。
    add_test(NAME gate_dispatch_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestDispatch.py)
    # G13 常驻开发队列的**撞号 / 悬空引用**自检门禁（`tools/ruling_ref_check.py`）。
    # ⚠ 它是**台账自身的完整性门禁**：裁定号撞号（同一号两处标题）与**悬空引用**
    #   （引用了不存在的裁定号）⇒ 判红 ⇒ ⇒ 阶段 2 的号段迁移正是靠它闭合的。
    # ⚠ **登记项 ≠ 豁免**：已登记的已知问题照常打印、单列计数、`--strict` 判红、
    #   **删掉登记行即恢复判红** ⇒ ⇒ 门禁不会「靠登记装作在工作」。
    add_test(NAME gate_ruling_ref
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/ruling_ref_check.py
                     --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_ruling_ref_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestRulingRefCheck.py)
    # 跨文档引用锚点门禁（`tools/xref_anchor.py`）· **只登记不判红**档。
    # ⚠ **默认档恒 rc=0**（判红集合默认为空 ⇒ 本门禁**不引入任何新的内容判红**）；
    #   判红须**显式**：源码内 `REGISTERED_RED_CATEGORIES` 登记，或 `--red-cat <类别>`。
    # ⚠ **必须带 `--no-drift`**：内容漂移判定（X003）要跑 `git blame`，本仓实测
    #   **单文件 ~15 秒**（`/mnt/e` 挂载盘读对象慢）⇒ 含漂移的整档在主树上实测
    #   **204 秒**（并发 4）⇒ `TIMEOUT 300` 只剩 96 秒余量 ⇒ 并行组员在跑时会**假红**。
    #   完整档（含 X003）请用 `--git-dir <本地 ext4 上的 .git 镜像>` 跑（实测 12 秒）。
    # ⚠ `--no-drift` 档的 X004 / X006 计数与全档**不可比**（工具会自报本档口径）。
    #   ⇒ **不得用该档计数估算待修量**（会高估）。
    # 自证见 `tests/Unit/Gate/TestXrefAnchor.py`（30 断言 · 含提取器自检）。
    add_test(NAME gate_xref_anchor
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/xref_anchor.py
                     --root ${CMAKE_SOURCE_DIR} --no-drift --limit 20)
    add_test(NAME gate_xref_anchor_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestXrefAnchor.py)
    # 跨文档引用锚点门禁的**量具自检**（`tools/xref_anchor.py --selftest`）。
    # ⚠ 它跑的是**默认档**（无 `--strict` / 无 `--red-cat`）⇒ 断言的是
    #   「默认档恒 rc=0（除前提守卫 X005 失明）+ 显式判红通道可触发」。
    # ⚠ 阶段 4 = `XAR-B01`（正本面：目标类别=正本 / 来源类别=正本）；
    #   阶段 5 = **代码面批次**（来源类别 ∈ {公共头, 实现}）：
    #   `XAR-B06` X001 / `XAR-B07` X002 / `XAR-B08` X006
    #   ⇒ 正控（代码面里的坏引用）**必须响** · 阴控（合规引用 / 非代码面的坏引用）
    #   **必须不响** ⇒ 这三条判据「有牙齿」这件事由机器守着，不是靠人记得。
    # ⚠ 实测 1.30 s ⇒ 沿用门禁组的 TIMEOUT 300 即可。
    add_test(NAME gate_xref_anchor_tool_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/xref_anchor.py --selftest)
    # G7-联合 消毒器门禁（`tools/sanitizer_gate.py`）的**判定器自测**（队列 `JOINT-SANITIZER-GATE`）。
    # ⚠ 它锁住两件事：① 工具自带量具自检（正控 = 真探针 / 负控 = 干净输入）⇒ **23 断言**；
    #   ② 反例自测（`tests/Unit/Gate/TestSanitizerGate.py`）⇒ **84 断言** —— 覆盖「UBSan 打了
    #   runtime error 但**用例仍然通过**」（recover 模式）这一**口径①会假绿**的形态 ⇒ 口径②必须抓到。
    # ⚠ **整档运行（跑消毒器构型的 ctest）不入常规 ctest**：① 它要**显式消毒器构型**（正常 dev 构型
    #   没有消毒器 ⇒ 跑它必假红）；② **ctest 内嵌 ctest 会递归**（内层会重跑本门禁自身）⇒
    #   ⇒ 整档列为**手工 / 夜间档**，命令见 `docs/DEFECTS/evidence/joint_sanitizer_gate.md`。
    add_test(NAME gate_sanitizer_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/sanitizer_gate.py --selftest)
    add_test(NAME gate_sanitizer_counterexample
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestSanitizerGate.py)

    # ── 覆盖矩阵死引用守卫（`tools/cov_anchor.py`）—— 裁定 250 ⑨ · 路 A 交付 ──
    # ⚠ **本条是「探针档」，不是「门禁档」**：正本的锚列尚未被采纳为断言锚 ⇒ 命中率必然为 0
    #   ⇒ **首档只报告、不判红**（判红即假红 ⇒ 与本仓「恒绿」「假红」两种教训都冲突）。
    #   ⇒ 判红档（`--strict`）待**正本表头采纳「断言锚」列**后再接入（那才是真门禁）。
    # ⚠ **预期行为**：正本表头被改 ⇒ 工具判「失明」rc=1 —— 这是**设计意图**（表头识别依赖
    #   「表头整格含『断言锚』且首列整格为『编号』」），不是误报。
    add_test(NAME gate_cov_anchor
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/cov_anchor.py --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(gate_cov_anchor PROPERTIES TIMEOUT 300)

    # ── `tools/verify/` 的两道门禁 + 其自测（路 D 交付 + 独立复核 PASS）────────────────
    # ⚠ **这两道门禁修前是「恒绿」的假门禁**：`hdrcheck.sh` 末行无条件 `exit 0`；
    #   `syntaxcheck.sh` 末条是 `echo` ⇒ 退出码由 `echo` 决定 ⇒ 违规也不红 ⇒ 无信息量。
    #   本批才第一次真正咬合（修前恒绿已由独立复核方用 `git show HEAD:` 副本实证）。
    # ⚠ **只接常规档**：绝不接 `--strict`（那是诊断档 ⇒ 已登记项一并判红 ⇒ 必然假红）。
    # ⚠ **不设 `SKIP_RETURN_CODE`**：rc=2（门禁不可用：编译器缺失 / 扫到 0 个）与 rc=64（用法错）
    #   都必须红 ⇒ 禁止静默跳过（对齐 `gate_bench_selftest` 的既有纪律）。
    # ⚠ 脚本在 git 里是 100644（无执行位）⇒ 必须 `bash <脚本>` 调用，不能直接当 COMMAND。
    # ⚠ **需 `bash` + `g++`** ⇒ 只在 UNIX 登记；Windows 夜间档按 `24 篇 §8` 注明未覆盖、**不标绿**。
    #   实测（独立复核方 WSL2 / g++ 15.2.0）：hdrcheck 8.93s · syntaxcheck 2.88s · selftest 2.12s
    #   ⇒ TIMEOUT 一律给 ≥5× 余量（depscan 前车：474.99s vs TIMEOUT 300 ⇒ 必然超时）。
    if(UNIX)
        add_test(NAME gate_verify_hdrcheck
                 COMMAND bash ${CMAKE_SOURCE_DIR}/tools/verify/hdrcheck.sh --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(gate_verify_hdrcheck PROPERTIES TIMEOUT 900)
        add_test(NAME gate_verify_syntaxcheck
                 COMMAND bash ${CMAKE_SOURCE_DIR}/tools/verify/syntaxcheck.sh --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(gate_verify_syntaxcheck PROPERTIES TIMEOUT 300)
        add_test(NAME gate_verify_selftest
                 COMMAND bash ${CMAKE_SOURCE_DIR}/tools/verify/selftest/selftest_verify.sh)
        set_tests_properties(gate_verify_selftest PROPERTIES TIMEOUT 300)
    endif()

    # ── 陈旧路径「残留引用」门禁（`tools/verify/residual_refs.sh` · 裁定 263 ⑦）───
    # ⚠ **只增注册行，不改任何判据**：脚本的「活表述 / 留痕」分类面**原样不动**。
    # ⚠ 脚本在 git 里是 **100644**（无执行位）⇒ 必须 `bash <脚本>` 调用。
    # ⚠ **不设 `SKIP_RETURN_CODE`**：rc=2（门禁不可用：扫到 0 个 / 扫描面异常大）
    #   与 rc=64（用法错）**都必须红** ⇒ 禁止静默跳过（对齐既有 gate_verify_* 纪律）。
    # ⚠ **每条门禁规则必须有能触发它的反例测试**（`AGENTS.md §7` 第 4 条）⇒
    #   `--selftest` 的**四向对照**（阳性 rc=1 · 阴性 rc=0 · 不可用 rc=2 ·
    #   判据⑤ rc=1）**即该反例集** ⇒ ⇒ 注册即可标「已验证」（不是「未验证」）。
    # ⚠ 实测耗时（WSL ⇒ /mnt/e NTFS 路径）：**2.3–5.7 s**（优化前逐文件循环
    #   10.3–69.3 s ⇒ 提速 4.4×）⇒ TIMEOUT 给 **≥100× 余量**。
    if(UNIX)
        add_test(NAME gate_verify_residual_refs
                 COMMAND bash ${CMAKE_SOURCE_DIR}/tools/verify/residual_refs.sh --root ${CMAKE_SOURCE_DIR})
        set_tests_properties(gate_verify_residual_refs PROPERTIES TIMEOUT 300)
        add_test(NAME gate_verify_residual_refs_selftest
                 COMMAND bash ${CMAKE_SOURCE_DIR}/tools/verify/residual_refs.sh --root ${CMAKE_SOURCE_DIR} --selftest)
        set_tests_properties(gate_verify_residual_refs_selftest PROPERTIES TIMEOUT 300)
    endif()

    # ═══════════════════════════════════════════════════════════════════════
    # 补注册（队列项 `GATE-REGISTER-MISSING` · 裁定 213 ⑥ / 229 ⑤①）
    # ⚠ **本块只增注册行，不改任何门禁的判据**：
    #   · **登记项 ≠ 豁免**；**默认只告警的门禁保持默认只告警** ⇒ 下列调用一律
    #     **不接** `--strict` / `--strict-gaps` / `--red-cat` / `--legacy-pp`
    #     （那是「把**已登记项**也按判红处理」的**诊断档** ⇒ 当常规门禁跑必然
    #     rc=1 ⇒ 假失败；`AGENTS.md §2.1`）。
    #   · **判红档位由工具自己定** ⇒ 本块只负责「把门禁本体暴露到 ctest」。
    #   · ⚠ **不设 `SKIP_RETURN_CODE`** ⇒ rc=2（基础设施错 / 门禁不可用）**一律红**
    #     （对齐 `gate_bench_selftest` 的既有纪律：「禁止静默跳过」）。
    # ═══════════════════════════════════════════════════════════════════════

    # ── G14 失败矩阵对账门禁**本体**（`tools/failmatrix.py`）────────────────
    # ⚠ **此前从未注册进 ctest** ⇒ F001 悬空码 / F002 歧义 / F003 无归属码行的
    #   **正向判定**在标准 ctest 运行中一次都没执行过 —— 而 F001 的**反例**却在
    #   `gate_counterexamples` 里跑着 ⇒ 「**反例在跑、正向没跑**」。
    # ⚠ **走默认档**（**不接 `--strict`**）：登记项（别名 / 预留 / 前瞻承诺）
    #   **只告警**，`--strict` 才会把它们也判红 ⇒ 本条只暴露默认档，不改档位。
    # ⚠ **退出码语义**：rc=0 ⇒ 绿（无违规）；rc≠0 ⇒ 红（发现违规）。
    #   ⚠ **rc=2 = 门禁不可用**（公共头基数为 0 / 状态码登记表缺失 / 登记表无码
    #   ⇒ `failmatrix.py` 的 `analyze()` 直接 `SystemExit(2)`）⇒ **判红，
    #   绝不静默通过**（扫了 0 个公共头不是「通过」）。
    add_test(NAME gate_failmatrix
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/failmatrix.py
                     --root ${CMAKE_SOURCE_DIR})
    # G14 的**量具自检**（`tools/failmatrix.py --selftest`）：造违规样本 ⇒ 每条规则
    # 都必须被抓到；含「公共头基数为 0 ⇒ 退出码 2」的阳性对照。
    # ⚠ 与 `gate_counterexamples` **互补**：后者只覆盖 F001-F003 的正/反例，
    #   本条覆盖 failmatrix 工具的**全部**规则（含到期判据 / 基数守卫）。
    # ⚠ **退出码语义**：rc=0 ⇒ 绿（每条规则都有能触发它的反例）；rc≠0 ⇒ 红。
    add_test(NAME gate_failmatrix_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/failmatrix.py
                     --selftest)

    # ── G12 未达标实现检测门禁**本体**（`tools/unimplscan.py`）──────────────
    # ⚠ **此前从未注册进 ctest** ⇒ U001-U004 的判定在标准 ctest 运行中一次都没执行。
    # ⚠ **走默认档**：本工具的契约是「**只报告不判红**」（"尚未实现"不是错误）。
    #   · **不接** `--allow-missing-premise`（那是**显式豁免**通道 ⇒ 前提缺失会
    #     静默变绿 ⇒ 假绿；常规门禁不得带）。
    #   · **不接** `--ctest-root`（它会启用 U004「注册表逐名对照」这一**额外判红
    #     维度** ⇒ 属档位变更 ⇒ 留给负责人裁定，不在注册时夹带）。
    # ⚠ **退出码语义**：rc=0 ⇒ 绿（只报告，无判红）；rc≠0 ⇒ 红
    #   （**前提缺失 ⇒ 判红**：公共头层 / 实现层 / 测试层 / 未决 CMake 变量插值名
    #   四层判据源，缺一即红）。
    add_test(NAME gate_unimplscan
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/unimplscan.py
                     --root ${CMAKE_SOURCE_DIR})
    # G12 的**量具自检**（`tools/unimplscan.py --selftest`）：阳性对照（注入 CMake
    # 变量插值名 ⇒ 必须报出未决记号）+ 阴性对照（恢复后 ⇒ 必须回到注入前读数）
    # + `foreach` 展开 + 幽灵名不入名单。
    # ⚠ **退出码语义**：rc=0 ⇒ 绿；rc≠0 ⇒ 红。
    add_test(NAME gate_unimplscan_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/unimplscan.py
                     --selftest)

    # ── G11 桩生成器（`tools/gen_stub.py`）的**量具自检**（裁定 229 ⑤①）──────
    # ⚠ **此前只能手工跑** ⇒ G11 的判别力**不可持续验证** ⇒ 改工具的人可能顺手改坏
    #   判据而无人发现。
    # ⚠ **8 项断言含头路径与源路径各一条阳性对照** ⇒ 后者防的是
    #   「**已实现入口被漏认 ⇒ 生成重复桩 ⇒ 链接期 multiple definition**」。
    # ⚠ **只注册 `--selftest`** ⇒ **禁止**把 `--legacy-pp` 接进来（那是**修复前的
    #   旧口径** · 覆盖面更小 · 工具自己写明「**不得**用于门禁」，仅供 `--selftest`
    #   做对照）。同样**不接** `--strict-gaps`（诊断档）。
    # ⚠ **必须带 `--root ${CMAKE_SOURCE_DIR}`**（**实测踩到**）：`--selftest` 分支
    #   **照样读 `args.root`**（`gen_stub.py:1603-1611` ⇒ `selftest(root)`；第 ⑧ 项
    #   的树级对照用 `root/include/XF` 与 `root/tools/unimplscan.py`）⇒ 缺 `--root`
    #   ⇒ `root` 落到 ctest 的默认工作目录 `build/dev/tests` ⇒ 第 ⑧ 项报
    #   「判据前提缺失」⇒ **假红**。⇒ ⇒ **注册必须显式给绝对根**。
    # ⚠ **退出码语义**：rc=0 ⇒ 绿（8 项全过）；rc≠0 ⇒ 红。
    add_test(NAME gate_gen_stub_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen_stub.py
                     --selftest --root ${CMAKE_SOURCE_DIR})

    # ── G5 ABI 门禁（`tools/abi.py`）的**量具自检** + **字段类型**反例 ────────
    # ⚠ 两件**已存在但从未注册**的自证件（审计 G-4）：
    #   · `tools/abi.py --selftest`：正控 19 条 / 负控 11 条。
    #   · `tests/Unit/Gate/TestAbiFieldType.py`：公共结构体字段**类型**候选表的
    #     正控 10 条 / 负控 2 条（`void` 不在 `FIELD_RE` 类型候选表内 ⇒ 非 const
    #     `void*` 字段**不进** G5 快照 ⇒ 该盲区由本条锁住）。
    # ⚠ **退出码语义**：rc=0 ⇒ 绿；rc≠0 ⇒ 红。
    add_test(NAME gate_abi_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/abi.py --selftest)
    add_test(NAME gate_abi_field_type_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/Unit/Gate/TestAbiFieldType.py)

    # ── G10 死选项门禁（`tools/deadopts.py`）的**量具自检**（审计 G-4）────────
    # ⚠ **退出码语义**：rc=0 ⇒ 绿（每条规则都有能触发它的反例）；rc≠0 ⇒ 红。
    add_test(NAME gate_deadopts_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/deadopts.py --selftest)

    # ── G8 确定性门禁（`tools/determinism.py`）的**量具自检**（审计 G-4）────────
    # ⚠ I1/I2/I3/I4 **各有一条确定性反例**（⇒ 四条判据彼此可区分）⇒ 与
    #   `gate_determinism_sources_selftest`（只锁「源清单缺项」一条）**互补**。
    # ⚠ **必须带 `--root ${CMAKE_SOURCE_DIR}`**（**实测踩到**）：`--selftest` 分支
    #   **照样读 `args.root`**（`determinism.py:1614-1616` ⇒ `root` 决定编译产物目录
    #   `<root>/build/determinism`，探针的 `-I <root>/include` 也取自它）⇒ 缺
    #   `--root` ⇒ 探针落到 ctest 的默认工作目录 `build/dev/tests` ⇒ 编译报
    #   `XF/Core/Mem.h: No such file or directory` ⇒ **假红**。
    # ⚠ **退出码语义**：rc=0 ⇒ 绿；rc≠0 ⇒ 红。
    add_test(NAME gate_determinism_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/determinism.py
                     --selftest --root ${CMAKE_SOURCE_DIR})

    # ── G16 编码门禁（`tools/enccheck.py`）的**量具自检**（审计 G-4）──────────
    # ⚠ 该门禁**命中即红、零豁免** ⇒ 它的量具必须**持续**留在 ctest 里跑
    #   （否则「自证件」退化成一次性手工动作 ⇒ 改坏无人发现）。
    # ⚠ **退出码语义**：rc=0 ⇒ 绿；rc≠0 ⇒ 红。
    add_test(NAME gate_enccheck_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/enccheck.py --selftest)

    # ── G9 幽灵 API 门禁（`tools/ghostapi.py`）的**量具自检**（审计 G-4）──────
    # ⚠ **退出码语义**：rc=0 ⇒ 绿；rc≠0 ⇒ 红。
    add_test(NAME gate_ghostapi_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/ghostapi.py --selftest)

    # ── G15 散文层对账门禁（`tools/prose_matrix_check.py`）的**量具自检**（审计 G-4）──
    # ⚠ 该门禁默认**只报不判红**（PM001 ⇒ 仅 `--strict` 判红）⇒ 本条只锁**量具**
    #   的判别力（反例改前 0 报 / 改后 1 报），**不改变**该门禁的档位。
    # ⚠ **退出码语义**：rc=0 ⇒ 绿；rc≠0 ⇒ 红。
    add_test(NAME gate_prose_matrix_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/prose_matrix_check.py
                     --selftest)

    set_tests_properties(gate_lint gate_depscan gate_abi gate_plancheck gate_stubcheck
                         gate_deadopts gate_ghostapi gate_prose_matrix gate_enccheck
                         gate_abi_ptr gate_abi_ptr_selftest
                         gate_matrix_geom gate_matrix_geom_selftest
                         gate_typedef_prose gate_typedef_prose_selftest
                         gate_family_name gate_family_name_selftest
                         gate_handle_outdepth gate_handle_outdepth_selftest
                         gate_dispatch_selftest
                         gate_ruling_ref gate_ruling_ref_selftest
                         gate_failmatrix_expiry_selftest
                         gate_determinism_sources_selftest
                         gate_premise
                         gate_premise_exempt
                         gate_xref_anchor gate_xref_anchor_selftest
                        gate_xref_anchor_tool_selftest
                         gate_sanitizer_selftest gate_sanitizer_counterexample
                         gate_failmatrix gate_failmatrix_selftest
                         gate_unimplscan gate_unimplscan_selftest
                         gate_gen_stub_selftest
                         gate_abi_selftest gate_abi_field_type_selftest
                         gate_deadopts_selftest gate_determinism_selftest
                         gate_enccheck_selftest gate_ghostapi_selftest
                         gate_prose_matrix_selftest
                         PROPERTIES TIMEOUT 300)
    # ⚠ **门禁超时余量（2026-10-23 · 负责人集成批）** —— **只改时限，不改判定**：
    #   `gate_depscan` **实测 76.04 s**（优化前 **328.58 s** ⇒ 曾经**必然**撞 300 s
    #   ⇒ `gate_depscan` 在常规 ctest 里**必然超时失败**（**假失败**：不是判据红了，
    #   是门禁跑不完）⇒ ⇒ 一次「全绿」曾经只是**擦线侥幸**）。
    #   ⚠ 根因是**量具自身的性能缺陷**（在每个公共头的循环里重复全量 `rglob`）
    #   ⇒ 已修（`tools/depscan.py` · **判定语义逐字不变**）⇒ 但宿主是**共享** WSL2
    #   （访问 `/mnt/e` 走 NTFS 慢路径）⇒ **仍需余量** ⇒ 单独给 900 s。
    set_tests_properties(gate_depscan PROPERTIES TIMEOUT 900)
    # ── G6 性能门禁（`tools/benchgate.py`）· 判定器自测 ───────────────────
    # ⚠ **裁定 215 ⑥③ 的前置条件已解除**（`D-10` 裁定 219）：自检已具备
    #   **负载鲁棒性** ⇒ 阴性对照只认**确定性类**判红；**挂钟类判红不计入失败**
    #   但**必须显式打印** ⇒ ⇒ 常规 ctest 在并发构建下不再**必然误报**。
    #   ⇒ 另：③ 已加**判别力断言**（挂钟红项必须引用**被篡改后**的基线读数 ⇒
    #   ⇒ 「永远判红」的门禁会被抓住）⇒ 断言总数 **25**（rev4 负载档新增对照 ⑨⑩
    #   + ① 的负载档字段断言 ⇒ 17 → 25）。
    # ⚠ **受限档**：常规 ctest 跑 **dev 构型（-O0）** ⇒ 全档①单轮测量 ≈ 30 s
    #   ⇒ 自检多轮 ⇒ 超时 ⇒ 只取 **4 族各 1 个套件** + `--repeats=3`。
    #   实测（dev 构型）：**204.13 s / 25 项全过 / rc=0** ⇒ **TIMEOUT 900**
    #   （余量 ≥5×；与仓内其它重测试一致：`gate_determinism` 1800、`gate_depscan` 900）。
    # ⚠ **不用 `SKIP_RETURN_CODE`**：ctest 把 rc≠0 一律记失败 ⇒ 门禁的 rc=1（红）
    #   正是要的语义；rc=2（基础设施错）也必须失败 ⇒ **禁止静默跳过**。
    # ⚠ **不设环境变量、不设 `WORKING_DIRECTORY`**：与仓内其它门禁一致；
    #   门禁内部把 `--root` / `--build-dir` / `--baseline` 全部**绝对化**。
    # ⚠ 依赖 `xf_bench` 已构建（`XF_BUILD_BENCH` 默认 **ON** · `cmake/XFOptions.cmake:23`）。
    add_test(NAME gate_bench_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/benchgate.py
                     --selftest
                     --root ${CMAKE_SOURCE_DIR}
                     --build-dir ${CMAKE_BINARY_DIR}
                     --tier ci
                     --preset dev
                     --suites=linalg/model/lap3d/k20,linalg/iter/lap3d/ic/k20,linalg/direct/lap3d/k10,linalg/compare/lap3d/ic/k12
                     --repeats=3)
    set_tests_properties(gate_bench_selftest PROPERTIES TIMEOUT 900)
    # ── 孤儿 `.cpp` 门禁（`tools/orphan_src.py`）· 判红档 + 自测档 ──────────
    # ⚠ **裁定 227 首档「只报告不判红」→ 本项落判红档**（队列项 `GATE-ORPHAN-CPP-RED`）：
    #   · **默认档 = 判红档（门禁档）**：未豁免的孤儿 / `[O000]` 基数塌 0 /
    #     `[O003]` 清单声明但树内缺失 / 白名单缺失或格式错 ⇒ 退出码 1（真红）。
    #   · **首档（`--report`）退出码恒 0** 仍保留为可选档 ⇒ 裁定 227 的口径**不丢**。
    #   · ⚠ **白名单 = 「在飞实现」登记**（`docs/BACKLOG/inflight_allowlist.txt`）
    #     每行带 `expires` + 登记裁定号 ⇒ **过期自动判红**（「登记 ≠ 豁免」）
    #     ⇒ 白名单**自身**的过期条数走**软阈告警**（`[W001]`）⇒ **不判红**
    #     ⇒ 避免「白名单过期」本身变成一个让 CI 恒红的理由。
    #   · ⚠ **不设 `SKIP_RETURN_CODE`** ⇒ 与本文件既有纪律
    #     （`:1315-1316`「rc=2 一律红 · 禁止静默跳过」）**一致**。
    # ⚠ **判红档引入新的 ctest 失败源**：真树一旦出现未接线的 `.cpp` ⇒ 本条**红**
    #   ⇒ 那是**暴露真实缺陷**（好事）⇒ ⇒ **不得**因此改判据或加宽豁免。
    # ⚠ 判红档的「构建内」口径**必须**与 `tools/gen_stub.py` 的 `built_sources()`
    #   **逐字一致**（工具内已用 `--cross-check` 自比对）⇒ 否则两个口径会打架。
    add_test(NAME gate_orphan_cpp
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/orphan_src.py
                     --root ${CMAKE_SOURCE_DIR})
    add_test(NAME gate_orphan_cpp_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/orphan_src.py
                     --selftest
                     --root ${CMAKE_SOURCE_DIR})
    # ⚠ **属性必须在 `add_test` 之后设置**（CMake：`set_tests_properties` 找不到
    #   尚未注册的测试名会直接 **configure 失败**）⇒ ⇒ 本组**不并入上方那个
    #   批量列表**（那个列表在更早的 `add_test` 之后已经闭合）⇒ 单独设。
    set_tests_properties(gate_orphan_cpp gate_orphan_cpp_selftest
                         PROPERTIES TIMEOUT 300)
    # ── G7 消毒器**平台探测**门禁（`tools/sanitizer_platform.py`）· 方案 B ─────
    # ⚠ **裁定 235 ③ 的方案 B**（**不是** ctest 原生 `SKIP_RETURN_CODE`）：
    #   · **恒必跑**（无 `SKIP_RETURN_CODE`）⇒ 与既有纪律（`:1315-1316`
    #     「rc=2 一律红 · 禁止静默跳过」）**一致**。
    #   · **无消毒器** ⇒ 正文显式打印 `SKIPPED(2) reason=…` 且 **rc=0**
    #     （该条判据 = 「如实上报」⇒ 做对了 ⇒ 绿）⇒ **ctest 报告显示 PASS，
    #     但该条自带 SKIPPED 标记 ⇒ 不得计为「已通过」**（`24 篇 §8.4` 口径）。
    #   · **有消毒器** ⇒ 真跑探针整档 ⇒ 违规 ⇒ **rc=1 红**。
    #   · **探测自身失败**（找不到编译器等）⇒ **rc=2 红** ⇒ 基础设施错
    #     **不得**当作「本平台不可用」跳过。
    # ⚠ 探测**不依赖**整档结论（独立探针）⇒ 不是循环论证。
    # ⚠ 自测档用**假编译器**替换工具链（判据一行未动）⇒ 恒必跑、不随平台变形。
    #   ⚠ `--selftest` 仅 POSIX 可用（假编译器是 `sh` 脚本）⇒ 原生 Windows 上
    #     返回 rc=2「门禁不可用」（**不静默放行**）⇒ CI 的 `gates` 在 ubuntu ⇒ 不受影响。
    add_test(NAME gate_sanitizer_platform
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/sanitizer_platform.py
                     --root ${CMAKE_SOURCE_DIR}
                     --build-dir ${CMAKE_BINARY_DIR})
    add_test(NAME gate_sanitizer_platform_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/sanitizer_platform.py
                     --selftest
                     --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(gate_sanitizer_platform gate_sanitizer_platform_selftest
                         PROPERTIES TIMEOUT 300)
else()
    message(WARNING
        "XF: 未找到 Python3 解释器，门禁（lint/depscan/abi/plancheck/stubcheck/"
        "deadopts/ghostapi/determinism）"
        "不会注册为 CTest 用例。这**不会**让构建失败，但意味着本地少了这些门禁"
        "——请在 CI 中补齐。")
endif()

# ── L3 Mesh 三个「纯默认值」入口单测（Q1 / R1 批次 · 裁定 248 集成批）──────────
# ✅ 2026-10-24 接线：`XfQuality_Defaults` / `XfRenumber_Defaults` / `XfRepair_Defaults`
#    三个纯默认值入口由真实实现承担（各族其余入口仍需族前置 ⇒ 桩保留）。
# ⚠ **判别力**：三套件均含**哨兵预填**断言（每个字段都必须被覆盖成默认值 ⇒
#    只写一半字段即露馅）+ **NULL 入参 ⇒ 出参逐字段未被改写**断言
#    ⇒ 撤实现只留桩时必红（负责人独立复现的阳性对照：43/30 · 41/32 · 37/13）。
add_executable(xf_tests_mesh_quality_defaults Unit/Mesh/TestQualityDefaults.cpp)
target_link_libraries(xf_tests_mesh_quality_defaults PRIVATE xf_mesh xf_core)
target_include_directories(xf_tests_mesh_quality_defaults PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mesh_quality_defaults CACHE INTERNAL "" FORCE)

add_test(NAME unit_mesh_quality_defaults COMMAND xf_tests_mesh_quality_defaults)
set_tests_properties(unit_mesh_quality_defaults PROPERTIES TIMEOUT 900)

add_executable(xf_tests_mesh_renumber_defaults Unit/Mesh/TestRenumberDefaults.cpp)
target_link_libraries(xf_tests_mesh_renumber_defaults PRIVATE xf_mesh xf_core)
target_include_directories(xf_tests_mesh_renumber_defaults PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mesh_renumber_defaults CACHE INTERNAL "" FORCE)

add_test(NAME unit_mesh_renumber_defaults COMMAND xf_tests_mesh_renumber_defaults)
set_tests_properties(unit_mesh_renumber_defaults PROPERTIES TIMEOUT 900)

add_executable(xf_tests_mesh_repair_defaults Unit/Mesh/TestRepairDefaults.cpp)
target_link_libraries(xf_tests_mesh_repair_defaults PRIVATE xf_mesh xf_math xf_core)
target_include_directories(xf_tests_mesh_repair_defaults PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mesh_repair_defaults CACHE INTERNAL "" FORCE)

add_test(NAME unit_mesh_repair_defaults COMMAND xf_tests_mesh_repair_defaults)
set_tests_properties(unit_mesh_repair_defaults PROPERTIES TIMEOUT 900)


    # ── gate_covstat：正本「进度事实源」数值自洽（18 篇 §16.1 逐族逐格 vs 表 B 符号列实测） ────────────────────────────────
    add_test(NAME gate_covstat
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/covstat.py --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(gate_covstat PROPERTIES TIMEOUT 300)

    # ── gate_covstat_selftest：covstat 量具自检（11 项对照断言） ────────────────────────────────
    add_test(NAME gate_covstat_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/covstat.py --selftest --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(gate_covstat_selftest PROPERTIES TIMEOUT 300)

    # ── gate_orphan_census：tests/ 侧孤儿 .cpp 门禁（add_executable 源码位口径 · 无文本命中兜底） ────────────────────────────────
    add_test(NAME gate_orphan_census
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/test_orphan_census.py --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(gate_orphan_census PROPERTIES TIMEOUT 300)

    # ── gate_orphan_census_selftest：孤儿普查量具自检（9 项对照 · 含变异体对照） ────────────────────────────────
    add_test(NAME gate_orphan_census_selftest
             COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/test_orphan_census.py --selftest --root ${CMAKE_SOURCE_DIR})
    set_tests_properties(gate_orphan_census_selftest PROPERTIES TIMEOUT 300)

# ── L3 topology 族单测（Wave 1 集成批接线 · 负责人）────────────────────────
# ⚠ 接线与摘桩**同批原子**：`tools/gen_stub.py` 只认**构建内**的真实实现
#   ⇒ 新实现进 SOURCES 的同时必须摘掉同名桩，否则链接期重复符号。
add_executable(xf_tests_mesh_topology Unit/Mesh/TestTopology.cpp)
target_link_libraries(xf_tests_mesh_topology PRIVATE xf_mesh xf_core)
target_include_directories(xf_tests_mesh_topology PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mesh_topology CACHE INTERNAL "" FORCE)

add_test(NAME unit_mesh_topology COMMAND xf_tests_mesh_topology)
set_tests_properties(unit_mesh_topology PROPERTIES TIMEOUT 900)

# ── L3 renumber 族单测（Wave 1 集成批接线 · 负责人）────────────────────────
# ⚠ 接线与摘桩**同批原子**：`tools/gen_stub.py` 只认**构建内**的真实实现
#   ⇒ 新实现进 SOURCES 的同时必须摘掉同名桩，否则链接期重复符号。
add_executable(xf_tests_mesh_renumber Unit/Mesh/TestRenumber.cpp Unit/Mesh/TestRenumberL2.cpp)
target_link_libraries(xf_tests_mesh_renumber PRIVATE xf_mesh xf_linalg xf_core)
target_include_directories(xf_tests_mesh_renumber PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mesh_renumber CACHE INTERNAL "" FORCE)

add_test(NAME unit_mesh_renumber COMMAND xf_tests_mesh_renumber)
set_tests_properties(unit_mesh_renumber PROPERTIES TIMEOUT 900)
