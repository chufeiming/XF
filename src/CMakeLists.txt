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
#      **声明顺序即依赖顺序，且与 02 篇的层序图一一对应**：下面的每一段都
#      是一个层，严格按层号升序（L0→L12）排列。新增层必须同时改三处——
#      本文件、`02 篇` 的层序图、`tools/depscan.py` 的层号表。三处不一致
#      时 depscan 会判红，这是刻意的：层序是 XF 最核心的架构纪律，让它需要
#      「改三处」才能生效反而是好事——它迫使改动者真正读过层序图。
#
#      **一库一层，且层号用编译定义钉死**：每个库都带 `XF_LAYER=<层号>`。
#      该宏当前无人消费，但它的价值在**未来**：`static_assert(XF_LAYER == 3)`
#      一旦写错层号就是编译期报错，而不是等到 depscan 事后才发现。层序纪律
#      应该是**编译期**约束，不能只靠一个事后扫描的脚本。
#
#      **骨架期策略**：`xf_core` 是真实实现；其余 12 层目前只有桩实现，一律
#      返回 XF_NOT_IMPLEMENTED（**绝不返回伪成功**，见 `00 篇 §8`）。桩实现
#      由 `tools/gen_stub.py` 按公共头生成（G11 门禁校验其与头同步），
#      集中在各自的 `Stub.cpp`，并在盒式头的「不变量」字段写明
#      「本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且不写出参」。
#
#      **桩文件不要手改**（文件内带 `XF_STUB_GENERATED` 哨兵行）：手改的内容
#      会在下次生成时被覆盖，且 `--check` 立刻判红。要加桩请改公共头；要写
#      真实实现请新建非 Stub.cpp 的文件（生成器**拒绝覆盖**手写文件）。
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
    Core/Service/Field.cpp
)
# Core 是**唯一**允许静态可变状态的层（诊断 Sink / 拓扑缓存），
# 其余层的同名形态由 lint L013 判红。XF_CORE_LAYER 与 XF_LAYER 同时给出：
# 前者是本层的既有限定名，后者是 13 层统一形式。
target_compile_definitions(xf_core PRIVATE XF_LAYER=0 XF_CORE_LAYER=0)

# ── L1 Math：容差 / 精确谓词 / 张量 / 积分 ────────────────────────────────
# 实现文件按 **头目录镜像** 放置（`Math/<头名>/<头名>.cpp`），与 `gen_stub.py`
# 的布局约定一致 —— 否则同一头会同时存在「真实实现」与「生成桩」两份定义，
# 链接期报重复符号。
#
# 当前落地状态（**如实登记**，见 `22 篇` 实现批次台账）：
#   · L1 四个头（Predicate / Tensor / Value / Quadrature）—— **首批实现已回到
#     本树**，且是**真实实现**（非 `gen_stub.py` 生成的桩）。
#     W3-O100（2026-10-19）核实：四个文件在严格告警集
#     （`-Wall -Wextra -Werror -Wconversion -Wold-style-cast -Wcast-qual
#     -Wdouble-promotion`）下**零告警编译通过**。
#     ⚠ 但**长期未经运行验证**：`tests/Unit/Math/` 下的两个单测
#       （TestMath.cpp 1066 行、TestPredicate.cpp 211 行）**从未注册进
#       ctest**，所以实现层的问题一直隐形。首次注册即暴露 43 处真实失败
#       （TestMath 38、TestPredicate 5，含实现自带的 `XfPred_SelfTest`
#       返回 7 = 内部一致性检查失败）。
#     ⇒ 故实现**留在** SOURCES 上：它编译干净、且已被 ctest 真正跑到；
#       失败以**红灯**形式可见，而不是躲在"未注册的测试"里。
#       修复责任见 `docs/BACKLOG/queue.json` 的 MATH-PRED / MATH-QUAD。

file(GLOB_RECURSE XF_MATH_SRC CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Math/*.cpp")
if(NOT XF_MATH_SRC)
    message(FATAL_ERROR "XF: src/Math 下没有任何 .cpp —— 生成器状态异常")
endif()
xf_add_library(xf_math SOURCES ${XF_MATH_SRC})
target_link_libraries(xf_math PUBLIC xf_core)
target_compile_definitions(xf_math PRIVATE XF_LAYER=1)

# ── L2 Linalg：稠密 / 稀疏 / 排序 / 预条件 / 特征（本层不认 FEM 是硬纪律）──
# ⚠ **真实实现与桩并存**（ADR-0019）：每个模块的公共入口里，「已实现」的部分
#   由 `*<模块>.cpp` 提供，「未实现」的部分由生成器产出的 `Stub.cpp` 提供
#   （恒返 XF_NOT_IMPLEMENTED）。故两者**同时**在 SOURCES 里，不是二选一。
xf_add_library(xf_linalg SOURCES
    Linalg/Sparse/Csr.cpp
    Linalg/Oper/Oper.cpp
    Linalg/Ordering/Ordering.cpp
    Linalg/Backend/Stub.cpp
    Linalg/Eigen/Eigen.cpp
    # ✅ `Linalg/Eigen/EigenAsym.cpp` **已接线**（2026-10-23，负责人集成验证 ·
    #   裁定 211）：W35 批次的非对称四族（`XF_EIGEN_LOBPCG` / `ARNOLDI` /
    #   `KRYLOV_SCHUR` / `INVERSE_ITER`）由层内接缝 `XfEigenAsym_Solve` 承担 ⇒
    #   **六个 kind 全部落地**，`Eigen.cpp` 的公共入口按 `opts->kind` 分派到它 ⇒
    #   **公共面（`Eigen.h`）零改动、ABI 快照零漂移**。
    #   ⚠ **必须与 `Eigen.cpp` 同批落地**：只改 `Eigen.cpp` 而不加本行 ⇒ 链接期
    #   `undefined reference to XfEigenAsym_Solve` ⇒ `xf_linalg` 目标链上的测试
    #   **全部链不上**（构建期失败，不是运行期失败）。
    Linalg/Eigen/EigenAsym.cpp
    Linalg/Precond/Precond.cpp
    # ✅ `Linalg/Precond/PrecondRaw.cpp` **已接线**（2026-10-21，负责人集成验证 · 裁定 147）：
    #   用户预条件器能力表的 **v2 布局**（末尾追加 `applyRaw` 裸通道槽）落地 ⇒
    #   `PrecondRaw.h`（**新公共头** · 冻结）**只增不改** ⇒ v1 的 ABI 条目逐字不动。
    Linalg/Precond/PrecondRaw.cpp
    Linalg/Solve/Solve.cpp
    Linalg/Iter/Iter.cpp
    # ✅ `Linalg/Iter/IterKrylov.cpp` **已接线**（2026-10-23，负责人集成验证 ·
    #   裁定 209 ⑦ 的 G-2 / 裁定 210）：GMRES(m) / BiCGSTAB 的数值内核（W34
    #   落地）⇒ 公共入口 `XfIter_Solve` 按 `opts->kind` 分派到它 ⇒ **公共面零
    #   变化、ABI 快照零变化**（层内接缝 `XfIter_SolveKrylov`，声明于
    #   `LinalgInternal.h`）。⚠ **公共入口是唯一入口**：不另立公共面 ⇒ 冻结契约
    #   不破。
    Linalg/Iter/IterKrylov.cpp
    Linalg/Dense/DenseBlas.cpp
    Linalg/Dense/DenseCheck.cpp
    Linalg/Dense/DenseFactor.cpp
    Linalg/Dense/DenseQr.cpp
    Linalg/Dense/DenseTrans.cpp
    # ✅ `Linalg/Eigen/EigenGeneral.cpp` **已接线**（2026-10-21，负责人集成验证 · 裁定 128）：
    #   广义特征值实现落地（裁定 82 D3 · 裁定 117 路线 A · 裁定 120 裁定③ 的
    #   `cond₁` **下界闸门** · 层内接缝见裁定 126）⇒ **`Linalg/EigenGeneral/Stub.cpp`
    #   已同批摘除**（桩与实现同批切换 ⇒ 不留链接期重复符号）。
    Linalg/Eigen/EigenGeneral.cpp
)
# ✅ `Linalg/Eigen/Eigen.cpp` **已接线**（2026-10-20，负责人集成验证）：
#   ① **对称 Lanczos 路径**（组员收工）：判据① 闭式 λ_pq 逐阶相对误差 **1.121e-14**、
#      稠密残差 **6.557e-15**、子空间主角 **1.110e-16**、跨进程 stdout **逐字节相同**
#      ⇒ `asserts=636 failed=0`；
#   ② **移位求逆族**（`XfEigen_BuildShifted` / `XfEigen_AttachFactor`，第二组员收工）：
#      产出 A−σI（实移位继承对称性、复移位强制一般矩阵）、挂接调用方已分解的移位矩阵。
#   ⇒ `Linalg/Eigen/Stub.cpp` **已删除**（7 个公共入口全部由真实实现承担）。
#   ⚠ **四个非对称 kind 已于 2026-10-23 落地**（W35 批次 · 裁定 211）：`XF_EIGEN_LOBPCG` /
#   `ARNOLDI` / `KRYLOV_SCHUR` / `INVERSE_ITER` 由 `Linalg/Eigen/EigenAsym.cpp` 承担 ⇒
#   **六个 kind 全部落地**；`Eigen.h` rev14 已同步改写契约散文（**不伪装成功**的
#   纪律不变：将来新增而未落地的族仍恒返 `XF_NOT_IMPLEMENTED`）。
# ✅ **批次 4（2026-10-20，负责人集成验证，DENSE-TRANS）**：
#   `Linalg/Dense/DenseTrans.cpp` **已接线** ⇒ 最后 5 个入口（`XfDense_Gemv`/`Gemm`/
#   `Syrk`/`Trsv`/`Trsm`）由**真实实现**承担。
#   ⇒ **`Linalg/Dense/Stub.cpp` 已整文件移出构建**（稠密族 19 个入口**全部**有真实
#   实现 ⇒ 不再需要任何 Dense 桩）。⚠ **这一步不是可选的**：组员实测出「archive 中
#   桩排在实现之前 ⇒ `XfDense_Gemv` **静默返 `XF_NOT_IMPLEMENTED`**」⇒ 整批看起来
#   接上了实则**全假活**。⚠ 今后任何新实现接入前，都要确认对应桩已移出构建。
#   判据实测：批次 4 **asserts=491 failed=0**，**6 种构建变体全绿**
#   （`-O0/-O1/-O2/-O3/-O3 -mfma/ASan+UBSan`）；**牙齿用变异测试坐实**（把实现下界
#   退回 `>= m` ⇒ 3 处红；`QrApply` 零维提前返回扩到 `n==0` ⇒ 2 处红）。
#   ⚠ 同批修掉一处**真实越界写**（D-10 裁定 36）：`DenseQr.cpp` 零维 m×0 因子的
#   `work` 只给 1 个占位元素，而 `XfDense_QrApply` 要写 `m` 项 ⇒ m≥2 时越界写进
#   Arena 尾部（静默数据破坏）⇒ 已改为给 `max(m,n)` 项。
# ✅ `Linalg/Dense/Stub.cpp` **原已接线**（2026-10-20，负责人冻结 `Dense.h` rev1）：
#   稠密族 19 个公共入口（BLAS-1/2/3、LU、LDLᵀ、QR、对称性诊断）**全部**由生成桩
#   承担 ⇒ 恒返 `XF_NOT_IMPLEMENTED`（MILD）且不出参（**不伪装成功**）。
#   真实实现按批次落地（见 `docs/BACKLOG/queue.json` 的 DENSE-IMPL-*），
#   落地后**必须**从本文件摘掉对应桩（生成器拒绝覆盖手写实现文件）。
# ✅ **批次 1（2026-10-20，负责人集成验证，DENSE-IMPL-BLAS）**：
#   `Linalg/Dense/DenseBlas.cpp` + `Linalg/Dense/DenseCheck.cpp` **已接线** ⇒
#   6 个公共入口由**真实实现**承担（`XfDense_Axpy`/`Scal`/`Dot`/`Nrm2`/`Symv`/
#   `CheckSymmetry`）⇒ `Dense/Stub.cpp` 已由 `gen_stub.py` 重生成，**这 6 个桩
#   已被摘掉**（余 13 个仍由桩承担）。
#   判据实测（组员自验 + 负责人复验）：`asserts=235 failed=0`；axpy/scal/symv
#   逐元素最大偏差 **0.000e+00**；dot 参考 2.25 相对误差 **0.000e+00**；
#   nrm2 = 6.2299678971885557；全零矩阵 `CheckSymmetry` ⇒ `XF_OK`（裁定 52）。
#   ⚠ **组员报出的真实缺陷（负责人已裁定处理，见 `Csr.cpp` 的 `XfVec_DotRaw`）**：
#   共享核的有限性判据 `acc > HUGE_VAL` 在 glibc 上 `HUGE_VAL` **就是 `+Inf`**
#   ⇒ `±Inf` 恒漏检（返回 `XF_OK` 并写出 `Inf`）⇒ 已改为 `!std::isfinite(acc)`。
# ⚠ **批次 2/3（LU+LDLᵀ / QR）的实现文件已在树，但本批**未**接线** ⇒ 其 8 个
#   入口仍由桩承担（**不伪装成功**）；待各批次组员交稿后由负责人统一接线。
# ✅ `Linalg/Precond/Precond.cpp` **已接线**（2026-10-20，负责人集成验证）：
#   8 个公共入口全部真实实现（NONE/JACOBI/ILU0/ILUK/ILUT/IC 真实；
#   ILUB/SA_AMG/HM_AMG 恒返 XF_NOT_IMPLEMENTED 且**不退回**其它族），
#   `tests/Unit/Linalg/TestPrecond.cpp` 已注册为 ctest 项 `unit_linalg_precond`。
target_link_libraries(xf_linalg PUBLIC xf_math xf_core)
target_compile_definitions(xf_linalg PRIVATE XF_LAYER=2)
# ⚠ **层内私有头的包含路径**（裁定 3，见 docs/DEFECTS/D-04-…md）：
#   `src/Linalg/LinalgInternal.h` 收容 L2 的跨 TU 层内接缝声明（`XfCsr_*`/
#   `XfVec_*`/`XfOper_*`）——它**不入 include/**（不进 ABI 快照、内部符号保持内部），
#   使用者以**裸文件名** include（`#include "LinalgInternal.h"`，与同级工程 XK 的
#   `SolidImpl.h` 范式同构）。⇒ 包含路径加 `src/Linalg`。
#   ⚠ lint L001 的「层内私有头」分支专门放行这一形态（判据：引用者在 src/ 下
#   **且**该 basename 在 src/ 下确实存在）⇒ 拼错文件名仍判红。
target_include_directories(xf_linalg PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Linalg)

# ── L3 Mesh：数据模型 / 拓扑 / 缝合 / 修复 / 编号 / 质量 / 对称化 ─────────
xf_add_library(xf_mesh SOURCES
    Mesh/Mesh/ElemInfo.cpp
    Mesh/Mesh/MeshCore.cpp
    Mesh/Mesh/MeshDof.cpp
    Mesh/Mesh/MeshQuery.cpp
    Mesh/Mesh/MeshFamily.cpp
    Mesh/Mesh/MeshValidate.cpp
    Mesh/Mesh/Stub.cpp
    Mesh/Quality/QualityDefaults.cpp
    Mesh/Quality/QualityCore.cpp

    Mesh/Renumber/RenumberDefaults.cpp
    Mesh/Renumber/Renumber.cpp
    Mesh/Renumber/RenumberGraph.cpp

    Mesh/Repair/RepairDefaults.cpp
    Mesh/Repair/Stub.cpp
    Mesh/Sew/Stub.cpp
    Mesh/Symmetry/SymmetryApi.cpp
    Mesh/Symmetry/SymmetryCore.cpp
    Mesh/Topology/Topology.cpp
    Mesh/Topology/TopologyDerived.cpp

)
target_link_libraries(xf_mesh PUBLIC xf_math xf_core xf_linalg)
target_compile_definitions(xf_mesh PRIVATE XF_LAYER=3)
# ⚠ **层内私有头的包含路径**（与 L2 `LinalgInternal.h` / L8 `SolverInternal.h` 同构范式）：
#   `src/Mesh/Mesh/MeshInternal.h` 收容 L3 网格的族私有内部形态（`XfMeshImpl` 等）⇒
#   对称性核心经它取节点坐标（**公共面 `Mesh.h` 无节点坐标访问入口**）⇒ 包含路径加
#   `src/Mesh/Mesh`。
#   ⚠ lint L001 的「层内私有头」分支专门放行这一形态（判据：引用者在 `src/` 下
#   **且**该 basename 在 `src/` 下确实存在）⇒ 拼错文件名仍判红。
target_include_directories(xf_mesh PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Mesh/Mesh)

# ── L4 Field：场量描述 / DOF 映射 / 边界条件 ─────────────────────────────
xf_add_library(xf_field SOURCES
    Field/Field/Stub.cpp
    Field/Field/FieldCore.cpp
    Field/Boundary/Stub.cpp
    Field/DofReorder/Stub.cpp
    Field/DofReorder/DofReorder.cpp
    Field/DofReorder/DofReorderRemap.cpp
)
target_link_libraries(xf_field PUBLIC xf_mesh xf_core)
target_compile_definitions(xf_field PRIVATE XF_LAYER=4)
# ⚠ **层内私有头的包含路径**（与 L3 `MeshInternal.h` / L2 `LinalgInternal.h` /
#   L8 `SolverInternal.h` 同构范式）：`src/Mesh/Mesh/MeshInternal.h` 收容 L3 的
#   DOF 映射槽位表与两个层内接缝（`XfDofMapInt_AskLayout` 读编号布局 ·
#   `XfDofMapInt_CreateDerived` 造派生映射）⇒ L4 的 `XfDofPerm_Remap` /
#   `XfDofSubset_Remap` 才可能造出「真正的 `XfDofMap`」（句柄槽位表在 **L3 私有**
#   ⇒ **L4 无法自铸**）⇒ 包含路径加 `src/Mesh/Mesh`。
#   ⚠ **公共面零变化**（接缝是**私有**声明 ⇒ **ABI 中性**）⇒ 不触发 ABI 重基线。
#   ⚠ lint L001 的「层内私有头」分支专门放行这一形态（判据：引用者在 `src/` 下
#     **且**该 basename 在 `src/` 下确实存在）⇒ 拼错文件名仍判红。
target_include_directories(xf_field PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Mesh/Mesh)

# ── L5 Elem：单元族 / 形函数 / 积分点 / 雅可比 ───────────────────────────
xf_add_library(xf_elem SOURCES
    Elem/ElemKernel/ElemKernelCore.cpp
    Elem/Eval/Stub.cpp
)
target_link_libraries(xf_elem PUBLIC xf_mesh xf_core)
target_compile_definitions(xf_elem PRIVATE XF_LAYER=5)

# ── L6 Material：本构内核 ────────────────────────────────────────────────
xf_add_library(xf_material SOURCES
    Material/MaterialModel/Stub.cpp
    Material/Damage/Stub.cpp
    Material/Hyperelastic/Stub.cpp
    Material/Plasticity/Stub.cpp
    Material/Viscoelastic/Stub.cpp
)
target_link_libraries(xf_material PUBLIC xf_math xf_mesh xf_core)
target_compile_definitions(xf_material PRIVATE XF_LAYER=6)

# ── L7 Form：弱形式 / 装配 / 约束 / 载荷 / 接触 ──────────────────────────
xf_add_library(xf_form SOURCES
    Form/Assembly/Stub.cpp
    Form/Constraint/Stub.cpp
    Form/Contact/Stub.cpp
    Form/Load/Stub.cpp
)
target_link_libraries(xf_form PUBLIC xf_linalg xf_mesh xf_field xf_core)
target_compile_definitions(xf_form PRIVATE XF_LAYER=7)

# ── L8 Solver：静力·非线性·屈曲·模态·瞬态·显式·热·流·耦合·优化·疲劳 ──────
xf_add_library(xf_solver SOURCES
    Solver/Analysis/Analysis.cpp
    Solver/Convergence/Convergence.cpp
    Solver/Coupled/Stub.cpp
    # ✅ `Solver/Coupled/Coupled.cpp` **已接线**（2026-10-21，负责人集成验证 · 裁定 137）：
    #   耦合族**旧入口** `XfCoupled_Solve` 的真实实现 ⇒ **同名桩由 `gen_stub.py`
    #   重生成并摘掉**（桩与实现同批切换；同头其余 9 个入口的桩**仍在**）。
    #   判据核心：数值失败**也返 XF_OK**（判定 + 结构化故障写 ctx 故障槽）·
    #   白名单外码**原样透传**（不翻译、不写槽）· 族层**翻译** L1 的 MATH 段码
    #   （裁定 106）· 失败后场**半更新不回滚**（调用方须整族重解）。
    Solver/Coupled/Coupled.cpp
    # ✅ `Solver/Coupled/CoupledFault.cpp` **已接线**（2026-10-21，负责人集成验证 · 裁定 131）：
    #   耦合子问题的**故障带出**落地（裁定 79 走乙）⇒ **`Solver/CoupledFault/Stub.cpp`
    #   已同批摘除**（桩与实现同批切换）。报告住在**族私有状态表的 `XF_FAMILY_COUPLED`
    #   槽**（分配点唯一在分析层 ⇒ 随分析 Arena 释放 ⇒ 无泄漏、且不与族表争用挂载点）。
    Solver/Coupled/CoupledFault.cpp
    Solver/Explicit/Stub.cpp
    Solver/Fault/Fault.cpp
    Solver/FaultText/FaultText.cpp
    Solver/Fatigue/Stub.cpp
    # ✅ `Solver/Fatigue/Fatigue.cpp` **已接线**（2026-10-21 负责人集成验证 · 裁定 142；
    #   2026-10-22 批 C 追加 · 裁定 138/181）：疲劳族**批 A + 批 B + 批 C** 真实实现
    #   （`XfFatigue_Defaults` / `XfFatigue_Damage` / `XfFatigue_CriticalPlane` /
    #   **`XfFatigue_Life`**）⇒ 同名桩由 `gen_stub.py` 重生成并**摘掉这 4 个**
    #   （其余 2 个入口 `XfFatigue_RegisterCurve` / `XfFatigue_AskCurve` 的桩**仍在**
    #   ⇒ 该头**尚未全族落地** ⇒ 桩**不整份删除**）。
    #   判据核心（裁定 139/181 口径）：G-1 log10–log10 分段线性（σ 为自变量）·
    #   G-2 交错谱 + `kf`＝寿命上限 + 表外**拒绝** + 归约次序写死 · G-13 **求值层**
    #   单调性校验（严格递减）· G-3 固定 36 步（`[0,π)` 完备）+ G-3.0 固定主轴框架方向 ·
    #   批 C-1 **三种应力型平均应力修正**（Goodman / Gerber / Soderberg · 闭式 oracle）·
    #   批 C-2 结果结构 S-2（`structSize` 置首）+ 三档寿命槽 + 保守性掩码与区间 ·
    #   批 C-3 谱形因子 `D` 语义订正（**纯注释** · 载体已下沉到
    #   `include/XF/Solver/CycleSpectrum.h` ⇒ **本文件无新增 .cpp** ⇒ **接线零变更**）。
    Solver/Fatigue/Fatigue.cpp
    # ✅ `Solver/FatigueCurve/FatigueCurve.cpp` **已接线**（2026-10-21，负责人集成验证 · 裁定 130）：
    #   疲劳曲线的**分析级**登记与回读落地（裁定 115 丙-3）⇒ **`Solver/FatigueCurve/Stub.cpp`
    #   已同批摘除**（桩与实现同批切换）。曲线表住在**族私有状态槽**
    #   `XF_FAMILY_FATIGUE`（分配点唯一在分析层 ⇒ 随分析 Arena 释放）。
    Solver/FatigueCurve/FatigueCurve.cpp
    Solver/Fluid/Fluid.cpp
    Solver/Heat/Heat.cpp
    Solver/LayerCtx/LayerCtx.cpp
    Solver/Nonlinear/Stub.cpp
    Solver/Optimization/Stub.cpp
    Solver/Spectral/Spectral.cpp
    Solver/Transient/Transient.cpp
)
target_link_libraries(xf_solver PUBLIC xf_linalg xf_mesh xf_field xf_core)
target_compile_definitions(xf_solver PRIVATE XF_LAYER=8)
# ⚠ **层内私有头的包含路径**（**与 L2 同构的既有范式**，见裁定 3 / G9-SEAM）：
#   `src/Solver/SolverInternal.h` 收容 L8 的族私有状态表（内核私有，**不入 include/**、
#   **不进 ABI 快照**、内部符号保持内部）⇒ 使用者以**裸文件名** include
#   （`#include "SolverInternal.h"`）⇒ 包含路径加 `src/Solver`。
#   ⚠ lint L001 的「层内私有头」分支专门放行这一形态（判据：引用者在 src/ 下
#   **且**该 basename 在 src/ 下确实存在）⇒ 拼错文件名仍判红。
target_include_directories(xf_solver PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Solver)

# ── L9 Post：结果模型 / 场量派生 / 提取 ─────────────────────────────────
xf_add_library(xf_post SOURCES
    Post/Result/Stub.cpp
    Post/Derived/Stub.cpp
)
target_link_libraries(xf_post PUBLIC xf_math xf_mesh xf_field xf_core)
target_compile_definitions(xf_post PRIVATE XF_LAYER=9)

# ── L10 Comp：注册表 / 工厂 / 插件 / 能力协商 ────────────────────────────
xf_add_library(xf_comp SOURCES
    Comp/Registry/Stub.cpp
)
target_link_libraries(xf_comp PUBLIC xf_core)
target_compile_definitions(xf_comp PRIVATE XF_LAYER=10)

# ── L11 Runtime：会话 / 任务池 / 并行域 / 分布式 / 检查点 ─────────────────
xf_add_library(xf_runtime SOURCES
    Runtime/Session/Stub.cpp
    Runtime/Domain/Stub.cpp
)
target_link_libraries(xf_runtime PUBLIC xf_field xf_solver xf_core)
target_compile_definitions(xf_runtime PRIVATE XF_LAYER=11)

# ── L12 IO：网格 / 模型 / 结果的读写与格式适配 ───────────────────────────
xf_add_library(xf_io SOURCES
    IO/Stream/Stub.cpp
    IO/MeshIO/Stub.cpp
    IO/ModelIO/Stub.cpp
    IO/ResultIO/Stub.cpp
)
target_link_libraries(xf_io PUBLIC xf_mesh xf_field xf_solver xf_post xf_core)
target_compile_definitions(xf_io PRIVATE XF_LAYER=12)
