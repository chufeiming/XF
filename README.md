# XF — 工业级自研 CAE 求解内核与引擎套件

> 代号 **XF**（*eXecuto Field*）｜语言 **C++20**｜构建 **CMake ≥ 3.20**
> ｜平台 **Windows / Linux 双一等公民**｜许可 **Apache-2.0**

XF 是面向**生产工业级**的自研 CAE 求解内核与引擎。
对标 **ANSYS Mechanical / ANSYS Fluent / ANSYS CFX / SIMULIA Abaqus /
MSC Nastran / Altair OptiStruct / LS-DYNA / nCode DesignLife / COMSOL /
CalculiX / Code_Aster**，在**性能、稳定性、安全性、运行速度、功能覆盖、
扩展能力**六个维度达到生产工业级标准，并在**确定性可复现、零外部依赖、
结构化数值失败**三个方向实现超越。

当前处于**接口先行（API-First）阶段**：公共头先评审冻结，实现按批次推进。

---

## 1. 它做什么 / 不做什么

> **定位关系（2026-10-11 订正）**：XF **使用**兄弟项目 **XK**（CAD 几何内核）
> 作为几何上游输入（点包含/最近点/距离查询，供接触与网格校验）；
> XF 与 **XMaths**、**XCAE** **没有任何关系**——XF **自研完整数学库**，
> 并**自研实现 XCAE 的全部功能**（网格数据模型、单元库、本构、约束、
> 求解器、**前后处理**），且能力边界更宽（多物理场/显式/流体/疲劳/优化）。

| ✅ 做 | ❌ 不做（及理由） |
| --- | --- |
| **数学内核**（自研：容差体系、精确谓词、张量、插值、积分） | CAD 几何建模、曲线曲面、布尔（属 `XK`，**XF 使用它**） |
| 网格数据模型、拓扑、自由度编号与重排 | GUI / Web 前端 / 渲染引擎（输出 VTK 等标准格式） |
| 网格**处理** + 网格 IO（缝合、修复、编号、分区、对称化） | 特征树、设计意图、重排、抑制（应用层语义） |
| 单元库（23 族：结构/热/流体/声/层合/超单元） | PLM/PDM/ERP 集成 |
| 材料本构（10+ 族）、接触（4 种离散格式） | |
| 求解器（静力·非线性·屈曲·模态·瞬态·显式·热·流·耦合·优化·疲劳） | |
| **后处理**（结果模型/派生/提取/数据库/写出） | |
| 基础设施（内存·诊断·并行·IO·组件·作业） | |

> **边界原则**：XF 只做「**从网格到结果**」这一段的**内核能力**；
> 上游几何（XK）与下游可视化/PDM 通过**数据契约**而非代码耦合。

---

## 2. 三个差异化能力（可验证，非口号）

| 能力 | 机制 | 验证门禁 |
| --- | --- | --- |
| **确定性可复现** | 域固定分块 + 串行归约 + 禁工作窃取 + `-ffp-contract=off`；同输入 ⇒ **任意线程数下逐位一致** | **G8**：1/2/4/8/16 线程逐位比较（`23 篇`） |
| **零外部依赖** | BLAS/LAPACK/稀疏直解/AMG/特征**全部自研**；内网、国产化平台、交叉编译、最小容器均可直接构建 | `XfMemHost_Count` + 依赖清单为空 |
| **结构化数值失败** | **不收敛不是错误码**，是 `XfStepOutcome` + `XfConvergeFault`（失败准则类别 + 主导自由度 + 建议动作） | S4 退出条件 4.7：建议动作有效率 ≥70% |

> 代价已显式登记，不藏着：确定性使**峰值并行效率低 5–15%**，
> `-ffp-contract=off` 损失 3–8% 峰值。理由与取舍见 `00 篇 §1.2`、`23 篇 §6`。

---

## 3. 分层架构

```
L12  IO        数据交换：网格/模型/结果的读写与格式适配
L11  Runtime   会话 / 任务池 / 并行域 / 分布式 / 作业与检查点
L10  Comp      组件引擎：注册表 / 工厂 / 插件 / 能力协商 / 事件
L9   Post      结果模型 / 场量派生 / 提取 / 数据库 / 写出
L8   Solver    静力·非线性·屈曲·模态·瞬态·显式·热·流·耦合·优化·疲劳
L7   Form      弱形式 / 装配 / 约束 / 载荷 / 接触 / 耦合方程
L6   Material  本构内核：张量·不变量·弹塑·超弹·粘弹·损伤·流体
L5   Elem      单元族 / 形函数 / 积分点 / 雅可比 / 数值积分
L4   Field     场量描述 / DOF 映射 / 插值 / 守恒量 / 边界条件
L3   Mesh      节点/单元/面/边 / DOF 图 / 编号 / 重排 / 质量 / 分区
L2   Linalg    稠密线代 / 稀疏存储 / 直解 / Krylov / AMG / 特征
L1   Math      张量 / 插值 / 积分 / 容差 / 精确谓词 / 特殊函数
L0   Core      Status·Handle·Mem·Diag·Thread·PAL
```

依赖方向**只允许向下**（`tools/depscan.py` 静态校验，门禁 G4）。
层号表是三处共同事实源：本文、`src/CMakeLists.txt`、`depscan.py`。

---

## 4. 快速开始

```bash
# 依赖：CMake ≥ 3.20、任一 C++20 编译器（gcc ≥12 / clang ≥15 / MSVC ≥2022）
# 零第三方运行时依赖

cmake --preset dev
cmake --build build/dev -j
ctest --test-dir build/dev --output-on-failure

# 门禁
python tools/lint.py    --root .   # G3 静态检查（L001–L014）
python tools/depscan.py --root .   # G4 依赖方向
python tools/abi.py --check --root .  # G5 ABI 冻结
python tools/abi.py --accept --root . # 提升 minor 后重新生成基线
```

### 4.1 七预设

| 预设 | 构型 | 落盘 | 说明 |
| --- | --- | --- | --- |
| `dev` | `-O1` + 断言 | `build/dev/` | 日常构建（默认） |
| `debug` | `-O0 -g` | `build/debug/` | 断言全开，调试用 |
| `release` | **`-O3` + LTO** | `build/release/` | **G6 性能门禁的唯一有效构型** |
| `asan` / `ubsan` / `tsan` | 三种消毒器 | `build/<名>/` | **仅 Linux 可用**（见下方警告） |
| `fuzz` | libFuzzer + ASan | `build/fuzz/` | **仅 clang** |

> ⚠ **消毒器仅 Linux 可用**：MSYS2/UCRT64 的 mingw-w64 不提供 `libasan`，
> MSVC 无等价物。Windows 本机请走 WSL 或 CI 的 ubuntu。
> XF 在此**如实报 SKIPPED，绝不静默通过**。
>
> ⚠ XK 曾发生"消毒器旗串写在 CMake 头部、`if(TARGET)` 恒假、三预设长期静默
> 失效、CI 假绿"的真实事故。XF 的对策是**配置期自检**：读探针目标的
> `COMPILE_OPTIONS` 确认旗串真的在，不在则 `FATAL_ERROR`（见
> `cmake/XFSanitize.cmake`）。

---

## 5. 源码导航

```
include/XF/      ★ 公共契约（API-First 冻结，G5 门禁对象）
  XF.h           伞头 + 版本三元组 + ABI 常量
  Core/          Status·Diag·Handle·Mem·Thread
  Mesh/Mesh.h    ★ 接缝契约：网格数据模型
  Field/Field.h  ★ 接缝契约：场量与自由度
  Linalg/Sparse.h ★ 接缝契约：稀疏矩阵与求解
src/
  Core/Service/  L0 真实实现
  Mesh|Data/ Field|Data/ Linalg|Sparse/   接缝桩实现（XF_NOT_IMPLEMENTED）
tests/
  Framework/     自研断言（零依赖，不用 GoogleTest）
  Unit/          单元测试
  Gate/          门禁的反例测试（每条规则一例）
tools/           门禁脚本 + 基准/快照驱动
docs/ABI/        ABI 快照（入库）
docs/BENCH/      性能基线（入库）
txt/XF/          ★ 设计事实源（00–24 共 25 篇）
```

---

## 6. 文档导航

| 篇 | 文档 | 内容 |
| --- | --- | --- |
| [00](txt/XF/00_总纲与架构设计.md) | 总纲与架构设计 | **十二条不可让渡不变式**、边界、分层、ADR 摘要 |
| [01](txt/XF/01_工程与代码规范.md) | 工程与代码规范 | 构建、门禁、注释范式、命名、内存/错误/安全纪律 |
| [02](txt/XF/02_分层架构与数据流.md) | 分层架构与数据流 | 层序全景、跨层数据流、域模型、目录阈值 |
| [03](txt/XF/03_数学与数值内核设计.md) | 数学与数值内核 | 容差、精确谓词、张量、积分、误差分析 |
| [04](txt/XF/04_线性代数与稀疏求解设计.md) | 线性代数与稀疏求解 | BLAS/LAPACK、排序、多 frontal 直解、Krylov、AMG、特征 |
| [05](txt/XF/05_网格与离散化设计.md) | 网格与离散化 | 数据模型、缝合、DOF 映射、编号重排、分区、修复 |
| [06](txt/XF/06_有限元离散与装配设计.md) | 有限元离散与装配 | 单元族、形函数、积分、两遍装配、约束、混合单元 |
| [07](txt/XF/07_材料本构设计.md) | 材料本构 | 弹塑/超弹/粘弹/蠕变/损伤/热/流体输运 |
| [08](txt/XF/08_接触与约束设计.md) | 接触与约束 | 约束分类、MPC、接触检测、离散格式、摩擦、状态机 |
| [09](txt/XF/09_非线性与线性求解设计.md) | 非线性与线性求解 | 牛顿迭代、步长控制、收敛准则、弧长法、**结构化不收敛诊断** |
| [10](txt/XF/10_瞬态与显式动力学设计.md) | 瞬态与显式动力学 | 中心差分、质量缩放、沙漏、显式接触、ALE/SPH、能量平衡 |
| [11](txt/XF/11_热传导与流体求解设计.md) | 热传导与流体求解 | 瞬态热、相变、辐射；FVM、RANS/LES、SIMPLE/PISO、多相 |
| [12](txt/XF/12_耦合与多物理场设计.md) | 耦合与多物理场 | 弱/强耦合、块 Jacobian、overset、FSI、co-simulation |
| [13](txt/XF/13_优化与参数辨识设计.md) | 优化与参数辨识 | 拓扑/尺寸/形状、灵敏度三法、静力缩聚、代理模型 |
| [14](txt/XF/14_疲劳与寿命设计.md) | 疲劳与寿命 | S-N/ε-N、多轴、焊接、裂纹、TMF、随机振动、FPM |
| [15](txt/XF/15_后处理与结果模型设计.md) | 后处理与结果模型 | 结果模型、派生量口径、提取、XCR 数据库、写出 |
| [16](txt/XF/16_测试与验证方法学.md) | 测试与验证方法学 | 测试金字塔、**收敛阶验证**、守恒校验、GCI、模糊测试 |
| [17](txt/XF/17_性能基准与验收.md) | 性能基准与验收 | 指标体系、基准集、测量方法学、调优手册、验收阈值 |
| [18](txt/XF/18_功能覆盖矩阵.md) | 功能覆盖矩阵 | **进度事实源**：对标 12 家逐项 ◻◐▲●✖ |
| [19](txt/XF/19_开发路线图与里程碑.md) | 开发路线图 | 阶段、退出条件、反模式、并行工作流 |
| [20](txt/XF/20_风险登记册.md) | 风险登记册 | R-nnn 结构化风险与**可验证的触发信号** |
| [21](txt/XF/21_架构决策记录.md) | 架构决策记录 | ADR-0001 起，每条含**备选与否决理由** |
| [22](txt/XF/22_接口先行与头文件冻结计划.md) | 接口先行与头文件冻结 | 批次划分、评审流程、ABI 门禁、契约缺口台账 |
| [23](txt/XF/23_确定性与并行模型.md) | 确定性与并行模型 | 逐位可复现的机制、归约顺序、分布式扩展 |
| [24](txt/XF/24_安全与健壮性设计.md) | 安全与健壮性 | IO 防炸弹、数值失效、**门禁防假绿**、供应链 |

---

## 7. 门禁（CI 与本地一致）

| 门 | 内容 |
| --- | --- |
| **G1 构建** | 七预设零告警零错误（`-Werror`，**覆盖测试与工具代码**） |
| **G2 测试** | ctest + 自研 Runner；断言数只增不减 |
| **G3 lint** | `tools/lint.py`：L001–L014 |
| **G4 依赖** | `tools/depscan.py`：依赖只向下 + 目录扇出 + include↔src 镜像 |
| **G5 ABI** | `tools/abi.py --check`：公共头快照冻结，漂移即红 |
| **G6 性能** | `tools/benchgate.py`：`release` 构型回退 >15% 判红 |
| **G7 内存安全** | ASan 全量 ctest（Linux）；检出报告即失败 |
| **G8 确定性** | 域数 1/2/4/8/16 结果**逐位一致**（XF 独有门禁） |
| **G9 幽灵 API** | 公共头有声明、`src/` 无实现者 |
| **G10 死选项** | 形参/选项"写了从不读" |
| **G11 桩同步** | `tools/gen_stub.py --check`：骨架期桩与公共头逐字节一致（生成器幂等） |

> **规则号按工具各自分配**：`lint.py` 的 `L0xx` 与 `depscan.py` 的 `D0xx` 是两套
> 独立编号空间——XK 曾因此让读者查错规则表。
>
> **每条门禁规则必须有一条能触发它的反例测试**（`tests/Gate/`），
> 否则该规则标为"未验证"，**不得**标为"通过"（见 `24 篇 §8`）。

---

## 8. 贡献前必读

**[`txt/XF/00_总纲与架构设计.md`](txt/XF/00_总纲与架构设计.md) 的十二条不变式**是
本仓库的唯一强制性规范。最常被违反的五条：

1. **接口先行**：`include/XF/**` 是唯一跨模块契约，先冻结后实现。
2. **依赖只向下**：`Linalg` 不得 include `Field`；`Solver` 不得 include `Mesh`。
3. **状态码与数值失败分离**：不收敛走 `XfStepOutcome`，**不是**状态码。
4. **失败不写出参**：除 `XF_OVERFLOW` 外，一切失败保持出参原值。
5. **命名**：文件与目录 PascalCase；公共符号 `Xf*` / `XF_*` 是**冻结的 C ABI**。

注释一律中文、盒式头、固定 Doxygen 标签顺序（`01 篇 §3`）。

---

## 9. 当前状态（诚实登记）

> **⚠ 本节于 2026-10-23 按实测刷新**（此前记的是 2026-10-11 的快照，已落后实现约 12 天）。
> 复算命令见各行括号内；数字以实测为准。

- **版本** `0.2.0`（接口先行批次 **B1–B14 + 逐头裁定冻结 ⇒ 69 头全部冻结**）
- **公共头** **69** 个（`find include -name '*.h' | wc -l`）⇒ ABI 快照
  `docs/ABI/XF_0.2.0-abi.txt`（**2688 行 / 2213 条条目**；`grep -cE '^(FL |FN |EN )'` = 2213）
  —— 逐层分布：**L0 Core 7** / L1 Math 4 / L2 Linalg 10 / L3 Mesh 7 / L4 Field 3 /
  L5 Elem 2 / L6 Material 5 / L7 Form 4 / L8 Solver 17 / L9 Post 2 / L10 Comp 1 /
  L11 Runtime 2 / L12 IO 4 / 伞头 `XF.h` 1
- **全部 69 个头独立通过** `-Wall -Wextra -Werror -fsyntax-only`（FAIL=0）
- **实现** `src/` 共 **78** 个 `.cpp`（**37** 个 `gen_stub.py` 生成桩 + **41** 个真实实现文件，
  25 261 行）⇒ 公共函数入口 **450** 个（ABI `FN` 条目），其中**非桩实现 253**、
  **仍恒返 `XF_NOT_IMPLEMENTED` 的 231**（口径：`tools/gen_stub.py --check`；
  ⚠ `tools/unimplscan.py` 另报「217 非桩」⇒ ⇒ **两工具口径不同，且不可直接相减**
  ⇒ ⇒ **实测**：两者的**「非桩入口集合」**只差 **5 个**（`gen_stub` 多认 3 个返回类型在
  `unimplscan` 正则白名单外的入口 —— `XfCsr_Arena`（`XfArena*`）/ `XfCsr_FactorBlock`（`void*`）/
  `XfStatus_Severity`（`XfSeverity`）；`unimplscan` 多认 2 个在飞实现）⇒ ⇒ **253 与 217 的
  大差额主要来自「基集不同」（gen_stub = 构建内 + 非生成文件；unimplscan = 全树 + 非哨兵文件），
  **不是**「同一集合数出两个数」⇒ ⇒ ⇒ **禁止把两者相减当「差了多少」** ⇒ 已立
  `GATE-UNIMPLSCAN-U000` 处置）
  ⇒ ⚠ ★ **「非桩 253」的正确读法**（`D-10` 裁定 218 ②）：它 = 「**构建内、非生成文件所定义的入口数**」，
  **不是**「已实现的能力数」⇒ ⇒ 它**包含手写桩文件里的入口**（`gen_stub.py:526-543` 只排除**生成物**）
  ⇒ ⇒ **不可直接当进度读**；要读「已实现能力」用 `tools/unimplscan.py` 口径
  ⇒ ⇒ **复算命令**：`python3 tools/gen_stub.py --check`（末行给出「真实实现 N / 桩 M」）·
  `python3 tools/unimplscan.py`（给出「非桩实现覆盖 N / 仅桩 M」）· `find src -name '*.cpp' | wc -l`
  ⇒ **已落地层**：L0 Core 全层 · L1 Math 全层 · L2 Linalg 基本全落地（稠密 / 稀疏 / 排序 /
  迭代含 GMRES·BiCGSTAB / 预条件含 ILU·AMG / 特征含非对称四族 / 直解）·
  L8 Solver 部分（Analysis / Convergence / Transient / Spectral / Heat / Fluid / Coupled / Fatigue）·
  L9 Post 结果模型
  ⇒ **仍为桩**：**L3 Mesh（52 入口）· L4 Field（26）· L5 Elem（13）· L6 Material（29）·
  L7 Form（37）· L10 Comp（8）· L11 Runtime（13）· L12 IO（22）** ⇒ 共 **200** 个入口
  （**S2 离散阶段的实现批已在队列中登记**，见 `docs/BACKLOG/queue.json` 的 `S2-*` 系列）
- **测试** **48** 个测试目标 / **82** 个 ctest 用例（其中 **34** 个 `gate_*` 门禁用例）⇒ ⚠ **较上一记的 79 项新增 3 项**：`gate_bench_selftest`（G6 判定器自检）+ `unit_field_core` + `unit_mem`
  ⇒ **复算命令**：`ctest --test-dir <build> -N | tail -1`（用例总数）· `ctest --test-dir <build> -N | grep -c '^  Test'`
  ⇒ ⚠ **L3–L7 无任何专属测试套件**（`tests/` 内无 Mesh / Elem / Form / Material 套件）
  ⇒ ⚠ **6 / 13 个层库从不被任何 ctest 可执行文件链接**（`xf_elem` / `xf_material` / `xf_form` /
  `xf_comp` / `xf_runtime` / `xf_io`）—— 编译进库但**永不执行**
- **门禁** `ctest` **82 项注册**（2026-10-23 实测 · 独占构建目录 `build/w-integ2` · Debug）⇒ **81/82 通过 + 1 项复跑绿**（`gate_dispatch` 跑在队列**中间态** ⇒ 非产品缺陷 ⇒ 见 `19 篇 §1.8` 的如实登记）⇒ ⚠ **「全绿」本身没有信息量**：
  已知 **13 条**「全绿但没在咬」缺口（已确证 11 条）⇒ 见 `docs/DEFECTS/evidence/cov_refresh_stable.md`
  与 `docs/BACKLOG/queue.json` 的 `GATE-*` 系列（**登记 ≠ 豁免**）
  ⇒ ⚠ **本节数字随实现波变动**（2026-10-23 起 `S2-*` 实现波在途）⇒ ⇒ **以实测为准**，复算命令见上。
- **构建实测** WSL Ubuntu-26.04：dev / release / asan 三构型**零告警零错误**
  ⇒ `release` 构型**已真开 LTO**（`-flto=auto`，裁定 187）
- **性能基线** `docs/BENCH/current-bench.txt` = **首份可用于门禁的基线**
  （`tools/benchgate.py --accept` 生成；**首份基线 ≠ 回归对比**；已登记为「首份」）
  ⇒ ⚠ **本轮不重采**（`D-10` 裁定 219 ⑤：重采 = 白采）⇒ 三项前置：① `S2-*` 实现波落地并集成验证通过
  （`xf_bench` 链接 `xf_core xf_mesh xf_field xf_linalg` ⇒ 源码一变基线即失真）② `G6-LOAD-CLASS-BASELINE`
  落地（基线要带**负载档**）③ **同负载档**下采基线并当场复跑 `--check` 验证
  ⇒ ⇒ **「回归对比」语义尚未真正开始**（`17 篇` A-201 尾巴 ① 仍在）
- **功能覆盖进度** 见 [`18 篇`](txt/XF/18_功能覆盖矩阵.md)（**唯一事实源**；
  ⚠ 其 §1.4 / §16.1 已于 2026-10-23 按实测刷新：●0 / ▲9 / ◐39 / ◻136 / ✖9）

### 9.1 已知未修项

**A. 工程环境类**

| 编号 | 事项 | 状态 |
| --- | --- | --- |
| — | **构建已在 WSL (Ubuntu-26.04) 验证通过**：GCC 15.2 / Clang 21.1 / CMake 4.2.3 / Ninja 1.13 / Python 3.14；`dev` 与 `asan` 两构型零告警零错误，`ctest` 5/5 全绿 | ✅ 已闭环（2026-10-11） |
| — | Windows 原生侧**未验证**（本机无 MSVC/MinGW）；`Mem.cpp` 的 `_aligned_malloc` 分支与 `Thread.cpp` 的 `GetSystemInfo` 分支**未经编译验证** | 待 Windows 工具链 |
| — | `tsan` / `ubsan` 构型尚未实测（本机 WSL 的 libtsan 可用性未验证） | 待实测 |
| — | `src/Probe/` 计时器库尚未落地 | 待 S2 |
| — | `XfPool_ForEach` 当前为单域串行，域级 fan-out 待 L11 | 待 B10 |

**B. 契约缺口类**（完整台账见 [`22 篇 §5`](txt/XF/22_接口先行与头文件冻结计划.md)）

| 编号 | 事项 | 待处置 |
| --- | --- | --- |
| B-01…B-04 | 无 SpMV 入口、无"行→域"归属、无"单元→节点"映射、无"按域取单元清单" | **B2.1**（并行装配的硬阻断） |
| B-05 / B-06 | 无排序接入点、无预条件器选择入口、`XfUnitSet` 无换算入口 | B3 |
| B-07 | `XfElemPoint` 缺单元面列表、面几何、变形梯度 F | B4 |
| B-08…B-10 | 场族标识 / 多组份场 / halo 跨场交换 / DOF 重排入口 | B7 / B10 |
| B-11 | **无梁单元**（带转角）⇒ 无法做常规结构分析 | B4（P0） |
| B-13 | `XF_SEG_FORM`/`XF_SEG_SOLVER` 空段序号待统一分配 | B6/B7 |
| S-01 | `XfHandle_Text` 静态缓冲，非线程安全 | 待 B3 |

**C. 首批冻结头已修复的缺陷（rev2 / rev3）**

首批构建（WSL）暴露并已修复：3 处未闭合 Doxygen 块（吞掉结构体）、
`XF_LINALF_ILL_COND` 拼写笔误、`XfElem_AskInfo` 出参带 `const`、
`XfArena` 缺前置声明、句柄槽位掩码写成 52 位（应为 36 位）、
不透明类型布局定义误置于匿名命名空间、`Mesh.h` 声明依赖 `core/mem` 却未 include、
`enable_testing()` 缺失导致 `ctest` 无测试、以及**门禁自身的 4 次假绿/假红**。
明细见 [`22 篇 §5.1`](txt/XF/22_接口先行与头文件冻结计划.md) 与
[`24 篇 §8.2`](txt/XF/24_安全与健壮性设计.md)。

> 每条已知未修项都写明了"为什么这样处置"。理由见 XK 的教训：
> **错的不是代码，是文档**——把一个本就正确的行为登记成"待修"，
> 会让下一个读者去"修"它，比缺一条待办更有害。

---

## 10. 许可

Apache-2.0（**私用**）。

> ⚠ **仓库不得含任何第三方专有文件**。XK 的 `references/ParasolidSDK` 是反例
> （其 README 自认"当前全仓无任何 LICENSE 文件而此处声明 Apache-2.0"）。
> XF 从第一天起禁止；公开发布前须再次核对。
> 对标研究限于**公开资料与学术论文**，不得复制专有实现或二进制（`24 篇 §7`）。
