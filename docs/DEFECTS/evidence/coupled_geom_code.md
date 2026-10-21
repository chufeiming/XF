# 类丙两处（`XfOverset_Create` 几何搜索失败 · `XfCosi_Exchange` 外部模型透传）的专属码 —— 方案对比报告（`GATE-COUPLED-GEOM-CODE`）

> **本项只出报告，不改任何源文件、头文件、测试、CMake、队列与裁定文档；不代裁。**
> 取证基线：仓库 `/mnt/e/MiniMax/XF`，提交 `f065aa2`（`docs(rulings): 裁定 83 …`）；工作树**非干净**——`include/XF/Solver/Transient.h`、`src/CMakeLists.txt`、`src/Solver/Analysis/Analysis.cpp`、`src/Solver/SolverInternal.h`、`src/Solver/Transient/Transient.cpp`、`tests/Unit/Solver/TestTransient.cpp` 为**他人在飞项**的改动，**非本项所改**（本项结束时复核：`git diff --stat` 与本项开始时逐字相同）。
> 命令全部在 WSL `Ubuntu-26.04` 下执行；一次性脚本落 `build/cgc_probe.py` / `build/cgc_probe2.py` / `build/cgc_sandbox.py` / `build/cgc_sandbox2.py` / `build/cgc_sandbox3.py` / `build/cgc_sandbox4.py` / `build/cgc_verify.py`（`build/` 已在 `.gitignore` ⇒ 不进版本库）。
> **沙盒实测**：所有「建块后门禁会怎么判」的读数，都由 `build/cgc_sandbox*/` 下的 **`include/` + `src/` 副本**实测得到 ⇒ **仓库源文件零改动**。
> 本报告的唯一交付物是本文件。

---

## 0. 结论速览（各一句）

1. **两处的准确定性（各带符号名证据）** ——
   ① `XfOverset_Create`（`include/XF/Solver/Coupled.h`）= **几何/插值搜索未命中**（前景网格点不在背景域内 / 搜索距离超限）：判据是它**没有迭代收敛概念**、且头注 `@warning` 明写「搜索距离超限说明前景网格已脱离背景域，此时**必须报错而不是放宽**」⇒ 放宽容差救不回来 ⇒ 是**模型几何关系非法**类，不是数值不收敛；② `XfCosi_Exchange`（同头）= **外部模型本次数据交换未成功**（第三方 FMU 没收敛/报错），XF 只做**转述**：判据是头注 `@note`「**XF 不反向控制外部模型**」＋ 散文「让上层决定是否切步」⇒ 数值结果是**第三方的**，XF 不背、也无权「切步」。
2. **候选方案数量与代价** — `XfOverset_Create` **4 条互斥路径**（复用 `XF_MESH_NOT_FOUND` / 复用 `XF_MATH_DOMAIN` / 新增 MESH 段段内码 / 沿用 `XF_BAD_PARAM`），`XfCosi_Exchange` **4 条互斥路径**（新增 SOLVER 段段内码 / 沿用预留码 `XF_SOLVER_COUPLE_NOT_CONV` / 新增查询入口承载第三方状态 / 真·原样透传〔**结构性不可行**〕）；逐条见 §3，**本报告不代裁**。
3. **必须先裁的决策点 8 条**（D1–D8）见 §4，其中 **D1 几何归段**、**D2 外部模型是 XF 的码还是第三方码**、**D3 是否新增段内码（= 公共面变更）**、**D4 `XF_SOLVER_COUPLE_NOT_CONV` 消零与否**、**D5 两处是否进矩阵块** 为题面点名的五条。
4. **`Coupled.h` 那两行的建议写法**（已沙盒实测：**PM001 0 / PM002 不增 / 几何违规 0**）见 §5：
   `XfOverset_Create` ⇒ `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND`；`XfCosi_Exchange` ⇒ `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_SOLVER_COSI_MODEL_FAIL`；出参均「保持原值」。
5. **最大门禁盲区（必须让负责人知道）** ——
   ① `include/XF/Solver/Coupled.h` **今天没有失败矩阵块** ⇒ `tools/failmatrix.py` 的 W003 **抓不到它的行**，`tools/prose_matrix_check.py` 也**整头不覆盖**（实测 `parse_matrix(Coupled.h) → rows=0`；它是 20 个无块头里**唯一的 Solver 头**）；
   ② 即便建了块，**W003 也抓不到实现落差**：`src/Solver/Coupled/Stub.cpp` 带 `XF_STUB_GENERATED` 哨兵 ⇒ W003 **整文件跳过** ⇒ 桩真返的 `XF_NOT_IMPLEMENTED` 不受对账 ⇒ **矩阵行必须自己列上 `XF_NOT_IMPLEMENTED`**，否则无门禁会提醒。

---

## 1. 取证方法与基线（命令 + 实测输出摘要）

| 目的 | 命令 | 实测输出摘要 |
|---|---|---|
| 仓库基线 | `git log --oneline -3` / `git status --porcelain` | `f065aa2` / `43ba2fc` / `628e592`；工作树**非干净**（他人在飞项的 Transient 族改动，见文首） |
| 门禁基线（散文↔矩阵） | `python3 tools/prose_matrix_check.py --root .` | 扫 **63** 个公共头（**43 含块 / 20 无块，本门禁不覆盖**）/ 对账 **288** 个入口 / 登记表 **60** 码 ⇒ **333 处差异（PM001 0、PM002 12、PM003 1、PM004 320）**；「共同纪律」段解析到声明的头 41 个 |
| 门禁基线（实现↔矩阵） | `python3 tools/failmatrix.py --root .` | 63 头 / 登记表 60 码 / 实现文件 18 个 ⇒ **违规 0**、告警 **1**（W003，`src/Linalg/Sparse/Csr.cpp:1061`）、登记 **11** |
| 门禁基线（块几何） | `python3 tools/matrix_geom.py --check --root .` | **14 处违规（MG001 7、MG002 7）**，**全部**在 `include/XF/Solver/Transient.h:235-241`（在飞项新建的块）⇒ **仓库基线本就不是绿的**（事实，见 §6.4） |
| `Coupled.h` 有无失败矩阵块 | `python3 build/cgc_probe.py` §2 | `parse_matrix(Coupled.h) → rows=0, orphans=0, block_line=0` ⇒ **无块**；63 头里 43 含块 / 20 无块，**无块名单中 `Solver/` 只有 `include/XF/Solver/Coupled.h` 一个** |
| W003 是否覆盖 Coupled 实现 | 同上 §4 | `src/Solver/Coupled/Stub.cpp` 含 `XF_STUB_GENERATED` 哨兵 ⇒ **W003 整文件跳过** ⇒ 桩真返的 `XF_NOT_IMPLEMENTED` 不参与对账 |
| 预留码消零判据（引用面） | 同上 §5 | 登记表 **60** 码中 **48** 已被矩阵引用；`XF_SOLVER_COUPLE_NOT_CONV` **已被引用 = False**；`RESERVED` 表 **11** 项，全部「在登记表 = True、已被引用 = False」 |
| 既有码的引用面 | `python3 build/cgc_probe2.py` §A | `XF_MATH_NO_CONVERGE` 被 **5** 个矩阵行引用（`Math/Tensor.h` 的 `XfEigen_Symmetric3`、`Post/Result.h` 的 `XfResult_AskExtreme`、`Solver/Fatigue.h` 的 `XfFatigue_Life`、`Solver/Fluid.h` 的 `XfFluid_Solve`、`Solver/Optimization.h` 的 `XfOpt_Solve`）；`XF_MESH_NOT_FOUND` 被 **16** 行引用（**含 `Solver/Analysis.h` 的 `XfAnalysis_AskStep`**）；`XF_MATH_DOMAIN` 被 **1** 行引用（`Solver/Fatigue.h` 的 `XfFatigue_Damage`） |
| 预留码台账原文 | `tools/failmatrix.py` 的 `RESERVED` 表 | `XF_SOLVER_COUPLE_NOT_CONV`：「**段内预留码（SOLVER 5，耦合不收敛）**：耦合不收敛判据尚未落地（`Solver/Coupled.h` 无失败矩阵块，散文只复用 `XF_MATH_NO_CONVERGE`）⇒ 纯预留，不是缺陷。**消零条件**：耦合判据落地且 `Solver/Coupled.h` 把它列进失败矩阵。**责任项**：G14-C-RESERVED」 |
| 建块后门禁读数（沙盒） | `python3 build/cgc_sandbox3.py` / `build/cgc_sandbox4.py` | 三个变体见 §6.1 表；**`prose_matrix_check` exit 0（PM001 0）、`failmatrix` exit 0（违规 0）、`Coupled.h` 自身几何违规 0** |
| 变体 C 的「登记行失效」提示 | `python3 tools/failmatrix.py --root build/cgc_sandbox/C2` | 末行：「⚠ 登记预留 `XF_SOLVER_COUPLE_NOT_CONV` 已**失效**（该码已被矩阵引用 ⇒ 消零条件已达成）⇒ 建议删掉该登记行」⇒ **消零联动已实测** |
| 仓库未被触碰核对 | `git status --porcelain` / `git diff --stat` | 与本项开始时**逐字相同**（改动仍全部是他人在飞项那 6 个文件） |

⚠ **基线口径说明**：`prose_matrix_check` / `failmatrix` / `matrix_geom` 只扫 `include/**` 的公共头（`failmatrix` 另扫 `src/**` 的实现）⇒ **本报告本身（`docs/**.md`）不影响这三个门禁的读数**。

---

## 2. 两处的准确定性

### 2.1 `XfOverset_Create` —— 几何/插值搜索未命中（**不是**数值不收敛）

**事实（散文原文，`include/XF/Solver/Coupled.h`）**

```
 * @brief 建立重叠网格插值场。[STABLE]
 * @param[in]  arena 作用域（插值权重与搜索结构在此）。
 * @param[in]  bgMesh 背景网格。
 * @param[in]  fgMesh 前景网格。
 * @param[in]  cfg    重叠网格配置（structSize 须等于 sizeof(XfOversetCfg)）。
 * @param[out] ov     出参重叠域句柄。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；网格不重叠返回 XF_BAD_PARAM；
 *         插值搜索失败返回 XF_MATH_NO_CONVERGE。
 * @warning 搜索距离超限说明前景网格已脱离背景域，此时**必须报错而不是放宽**：
 *          放错了会得到"有插值但位置错误"的结果。
```

**事实（入参形态）** — `XfStatus XfOverset_Create(XfArena* arena, XfMesh bgMesh, XfMesh fgMesh, const XfOversetCfg* cfg, XfOverset* ov);`
入参是 **Arena 作用域 + 两个 `XfMesh` + 配置**，**没有层内 ctx、没有 verdict 出参位** ⇒ 结构上**不可达** ctx 故障通道（与裁定 78 类丙的判断一致）。

**事实（配置字段）** — `XfOversetCfg` 里与本失败直接相关的是 `double maxSearchDist; ///< 插值搜索最大距离（× 特征尺寸）` 与 `int32_t holeCut; ///< 1 = 先挖洞再插值`。

**事实（设计资料）** — `txt/XF/12_耦合与多物理场设计.md` §7.3「孤儿点（Orphan Point）处理」：「⚠ **孤儿点检测的算法**：背景网格的 BVH 查询返回**空** ⇒ 孤儿。」；§7.4 洞识别：「洞 = 前景网格**切割**背景网格产生的区域」。

**语义判据（四问）**

| 问 | 答 | 依据 |
|---|---|---|
| ① 失败是否源于**数值迭代**（牛顿/投影/自适应细分）？ | **否** | 插值搜索是**几何定位**（前景点落在背景网格的哪个单元），无「迭代达上限」概念 ⇒ MATH 段三码（`XF_MATH_SINGULAR`/`XF_MATH_NO_CONVERGE`/`XF_MATH_DOMAIN`，`03 篇 P4`）里**没有一个是它** |
| ② 失败能否靠**减小步长 / 放宽容差**消除？ | **否** | 头注 `@warning`：「搜索距离超限说明前景网格已脱离背景域，此时**必须报错而不是放宽**」⇒ 放宽只会得到「有插值但位置错误」的**静默错误结果** |
| ③ 失败是**确定性**的吗？ | **是** | 同一对网格必现 ⇒ 是**模型/配置事实**，不是数值偶发 ⇒ 不需要「重试」语义 |
| ④ 失败时内核**有没有把活干完**？ | **没有** | `txt/XF/00_总纲与架构设计.md` §1.1 的分类表：「**内核没把活干完** ⇒ `XfStatus`；**算出来了，但不满足准则** ⇒ `XfStepOutcome` + `XfConvergeFault`」⇒ 本处属**前者** ⇒ **应当**用状态码表达，且**不是** outcome+fault |

**⇒ 定性（推断，基于上表事实）**：`XfOverset_Create` 的失败是 **「前景网格与背景网格的几何关系非法：插值搜索未命中（点不在背景域内 / 搜索距离超限）」** —— 是**模型几何关系错误**，既不是 XF 的「步不收敛」，也不是「迭代不收敛」。

**触发条件（事实 + 推断）**
- 事实：`maxSearchDist` 超过 ⇒ 触发（`@warning` 明写「搜索距离超限」）。
- 事实：背景网格 BVH 查询返回空 ⇒ 该点为孤儿（设计 §7.3）。
- 事实（散文自述的第二类）：**网格不重叠** ⇒ 今天已写作 `XF_BAD_PARAM` ⇒ **与「插值搜索失败」是散文里两个不同的码，但语义上可能同源**（前景网格整体脱离背景域 ⇒ 既是「不重叠」也是「搜索超限」）⇒ 这正是 D7 要裁的点。

**⚠ 现状的段语义错误（事实）**：散文把「插值搜索失败」写成 `XF_MATH_NO_CONVERGE`（MATH 段第 2 号，注释「迭代不收敛（牛顿/投影/自适应细分）」）。这与裁定 163③ 的分层限定（「**L1 MATH 段的三码 =「算不动」类数值失败**」`03 篇 P4`）**不符** —— 几何搜索未命中**不是**「算不动」。裁定 78 复核原话已点名此点（「`XF_MATH_NO_CONVERGE` 是 MATH 段「算不动」码 ⇒ **用错段**」，见 `docs/DEFECTS/evidence/l8_fam_write_scope.md` §3.4）。

### 2.2 `XfCosi_Exchange` —— 外部模型本次交换未成功（**第三方数值结果，XF 只转述**）

**事实（散文原文）**

```
 * @brief 共仿真数据交换（**单步**）。[STABLE]
 * @param[in]  link  链路句柄。
 * @param[in]  t     当前时间（SI s；外部主控时必须与之对齐）。
 * @param[in]  xfOut XF 的输出变量（长度 = exchangeOut；可空）。
 * @param[out] xfIn  XF 的输入变量（长度 = exchangeIn；由外部模型填写）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；外部模型不收敛返回
 *         XF_MATH_NO_CONVERGE（**原样透传，让上层决定是否切步**）。
 * @note **XF 不反向控制外部模型**：外部模型的步进策略由其自身或外部主控决定。
 * @warning 时间不单调时返回 XF_BAD_PARAM：FMI 2.0 的事件迭代要求时间单调。
```

**事实（入参形态）** — `XfStatus XfCosi_Exchange(XfCosiLink link, double t, const XfField xfOut, XfField xfIn);`
入参是**链路句柄**（`XfCosiLink` 是不透明句柄，`include/XF/Core/Entity.h`：`typedef XfHandle XfCosiLink;`）⇒ **同样没有层内 ctx、没有 verdict 出参位** ⇒ ctx 通道结构上不可达。

**事实（「原样透传」这四个字今天名不副实）**
- `XF_MATH_NO_CONVERGE` 是 **XF 自己的 L1 MATH 段码** ⇒ XF 实际做的是「把外部模型的失败**改写成 XF 的码**」，**不是**原样透传。
- **真·原样透传在今天的签名下不可表达**：① 返回类型 `XfStatus` 是**带段编码**的 32 位值（`Core/Status.h`：`XF_MAKE_STATUS(seg, no)`，高 16 位段号 + 低 16 位段内序号），而 FMI 2.0 的 `fmi2Status` 是**第三方枚举**（`fmi2OK`/`Warning`/`Discard`/`Error`/`Fatal`/`Pending`）⇒ 直接塞进去会破坏 `XfStatus_Segment`/`XfStatus_Number`/`XfStatus_Text` 的查表语义；② `XfCosi_Exchange` **没有出参**可承载第三方状态；③ `XfCosiLink` **无任何查询外部状态的公共入口**（实测：`include/` + `src/` 全树中 `fmi2`/`FMI` 只命中 `include/XF/Core/Entity.h`（`XfCosiLink` 的注释）与 `include/XF/Solver/Coupled.h`（`XfCosiCfg` 的注释），**都不是状态查询入口**）。
- 事实（仓内「编排层透传下层段码」的先例存在，但**不是**同款）：裁定 78 复核原话：「`XfSpectral_Solve`（承诺 `XF_LINALG_NO_CONVERGE` ⇒ **LINALG 段码**，编排层透传已有同款先例 ⇒ 允许双通道）」——那是 **XF 自己的下层**；外部模型是**第三方**，仓内**无同款先例**。

**语义判据（四问）**

| 问 | 答 | 依据 |
|---|---|---|
| ① 失败的责任方在谁？ | **第三方**（外部 FMU），不在 XF | 头注 `@note`「**XF 不反向控制外部模型**」 |
| ② XF 有权「切步重试」吗？ | **没有** | 头注 `@note`：「外部模型的步进策略由其自身或外部主控决定」⇒ 反应的决策权在**上层**（散文：「让上层决定是否切步」） |
| ③ 这是 XF 的「步不收敛」吗？ | **不是** | XF 在这一步**没有自己的迭代** ⇒ 裁定 78 类丙/裁定 79 末段的判断成立 ⇒ **不得**改写成「写 ctx 槽」 |
| ④ 结果该不该进状态码？ | **要进 XF 的码，但码表达的是「外部模型没成功」而非「XF 算不动」** | `00 篇 §1.1` 的分类表：这是「**内核没把活干完**」⇒ `XfStatus`；但码的**语义主体**是第三方 |

**⇒ 定性（推断）**：`XfCosi_Exchange` 的失败是 **「外部模型（FMI 2.0）本次数据交换未成功」** —— XF 是**转述者**不是**责任方**；XF 的码只能表达「**XF 这一步没能拿到外部模型的输出**」，**不能**表达「外部模型为什么失败」。

**触发条件（事实 + 推断）**
- 事实：外部模型在本次 `fmi2DoStep`/交换中返回失败态（不收敛、报错、丢弃）⇒ XF 换手失败。
- 事实（另一类，散文已有）：**时间不单调** ⇒ `XF_BAD_PARAM`（FMI 2.0 事件迭代要求时间单调）⇒ 这是 XF 自己的参数校验，**不是**外部模型失败 ⇒ 两类必须分开。
- 推断：外部模型失败后**可能已写了一半 `xfIn`** ⇒ 「失败保持出参原值」在实现层需要额外动作（见 D8）。

---

## 3. 候选码方案对比（**给对比，不替负责人选**）

### 3.1 `XfOverset_Create`（几何/搜索失败类）—— 4 条互斥路径

| 维度 | **甲** 复用 `XF_MESH_NOT_FOUND` | **乙** 复用 `XF_MATH_DOMAIN` | **丙** 新增 MESH 段段内码 | **丁** 沿用 `XF_BAD_PARAM` |
|---|---|---|---|---|
| **码** | `XF_MESH_NOT_FOUND`（MESH 段第 1 号，注释「实体不存在（节点/单元/面/集）」） | `XF_MATH_DOMAIN`（MATH 段第 3 号，注释「求值超出参数域（映射/样条/积分点越界）」） | 新增如 `XF_MESH_OVERSET_SEARCH`（**MESH 段第 11 号**；段内序号只追加不复用） | `XF_BAD_PARAM`（CORE 段第 1 号） |
| **段归属** | **MESH 段（L3 网格与离散化）** —— 失败对象是**网格/几何**，不是迭代 | **MATH 段（L1）** —— 逐字符合「算不动」三码之一，但本处**不是**数值失败 | MESH 段 | **CORE 段（L0）** —— 「模型配置非法」 |
| **公共面影响** | **零**：`Core/Status.h` 一字不改 ⇒ **不触发接口评审 / ABI 流程** | **零** | **要改 `Core/Status.h` 段内码表 ⇒ 公共面变更 ⇒ 必须走接口评审 + ABI 流程**（队列 `notes` 明写）；另需同步 `tests/Unit/TestCore.cpp` 的码登记表（实测该文件逐码登记了 60 个码） | **零** |
| **与预留码台账的联动** | **不触发** `XF_SOLVER_COUPLE_NOT_CONV` 的消零 | 不触发 | 不触发（但**新码本身**要进 `tools/failmatrix.py` 的 `RESERVED` 表或直接被矩阵引用，否则 W002 会判「未被任何矩阵引用」告警） | 不触发 |
| **对调用方的影响** | 宿主见 MESH 段 ⇒ 走「查网格」分支（前景/背景是否重叠、点是否在背景域内）；**与既有 16 行矩阵里 `XF_MESH_NOT_FOUND` 的用法同码**（`Field/Form/Mesh/Analysis` 头）⇒ 已按段分流的宿主**零改动** | 宿主见 MATH 段 ⇒ 可能走「数学/数值」诊断分支；**正确动作是改网格而不是改数值参数** ⇒ 动作指引错位 | 宿主见 MESH 段 + 明确的「插值搜索未命中」字样 ⇒ 动作最准 | 宿主见 CORE 段 ⇒ 「参数非法」⇒ 宿主会去查**调用参数**（arena/mesh/cfg），而真正的原因是**两网格的几何关系** ⇒ 诊断误导 |
| **一句话代价 / 风险** | **代价**：零公共面。**风险**：同码两义——仓内 `XF_MESH_NOT_FOUND` 今天主要用于**编号越界**语义（`Field/Boundary.h`、`Form/Constraint.h`、`Form/Contact.h`、`Form/Load.h`、`Mesh/Topology.h`），本处是**几何位置**语义 | **代价**：零公共面。**风险**：段语义与裁定 163③ 分层限定**冲突**（MATH 段 = L1 算不动类）；且该码在仓内**近乎独占**（仅 1 个矩阵行引用） | **代价**：一次公共面变更（接口评审 + ABI + 码表 + 登记表）。**风险**：长期公共面负担；与「网格不重叠」必须**分码**才值当 | **代价**：零公共面。**风险**：把「改参数」与「改网格」并成一码；且仓内已有「用 `XF_BAD_PARAM` 表达模型病态」的先例（`Solver/Heat.h` 的 `XfHeat_Step` 把「时间步降到下限仍不收敛」写成 `XF_BAD_PARAM`，见 `l8_fam_write_scope.md` §2 表）⇒ 该先例被裁定 73① 判为「模型病态型」信号，**不是**本处这类几何事实 |
| **可验证判据** | ① 矩阵行含 `XF_MESH_NOT_FOUND` 且散文 `@return` 同步提 ⇒ **PM001 0**（沙盒实测）；② `failmatrix` 登记数**不变**（该码已被引用 ⇒ W002 不新增告警） | ① 同上（PM001 0）；② `XF_MATH_DOMAIN` 的矩阵引用行数 1 → 2 | ① 登记表码数 60 → **61**；② `tests/Unit/TestCore.cpp` 码表同步；③ 走接口评审 + ABI 流程 | ① 散文与矩阵同步（PM001 0）；② 「网格不重叠」与「插值搜索失败」**合并成一码** ⇒ 散文的两个子句要重写 |

> **对照基线（已被裁定排除，仅列出以说明「不动」不是选项）**：维持 `XF_MATH_NO_CONVERGE` 不动 —— 违反裁定 78 类丙（「应改为各自语义的专属码」）与裁定 79 末段（同类）⇒ **排除**。

### 3.2 `XfCosi_Exchange`（外部模型透传类）—— 4 条互斥路径

| 维度 | **甲** 新增 SOLVER 段段内码（XF 的码） | **乙** 沿用预留码 `XF_SOLVER_COUPLE_NOT_CONV` | **丙** 新增查询入口承载第三方状态 | **丁** 真·原样透传（第三方码进 `XfStatus`） |
|---|---|---|---|---|
| **码** | 新增如 `XF_SOLVER_COSI_MODEL_FAIL`（**SOLVER 段第 6 号**，注释「外部模型（FMI 2.0）本次交换未成功」） | `XF_SOLVER_COUPLE_NOT_CONV`（SOLVER 段第 5 号，注释「耦合不收敛（位移-力相对变化或相位差超限）」） | 码只表达「交换未完成」（如 `XF_SOLVER_COSI_MODEL_FAIL`），**第三方原始状态另走查询入口**（如 `XfCosi_AskModelStatus`） | 无（第三方 `fmi2Status` 直接当返回值） |
| **段归属** | **SOLVER 段（L8 求解编排）** —— 外部模型交换是**编排层**的跨进程交互 | SOLVER 段 | SOLVER 段（码）+ 新公共面（入口） | **无 XF 段** ⇒ 与 XF 的分段编码体系**不兼容** |
| **公共面影响** | **要改 `Core/Status.h` 段内码表 ⇒ 公共面变更 ⇒ 接口评审 + ABI 流程** | **零**（码已存在） | **最大**：改码表 **+** 新增公共入口（ADR-0016：「新增入口一律新建头」）⇒ 需**新公共头**（如 `Solver/CosiStatus.h`） | **不可行** |
| **与预留码台账的联动** | 不触发（`XF_SOLVER_COUPLE_NOT_CONV` 仍无引用 ⇒ 登记 11 条不变） | **触发消零**：该码一旦被矩阵引用，`failmatrix` 会打印「⚠ 登记预留 `XF_SOLVER_COUPLE_NOT_CONV` 已**失效**（该码已被矩阵引用 ⇒ 消零条件已达成）⇒ 建议删掉该登记行」（**沙盒变体 C 实测**：登记 11 → **10**） | 不触发 | 不适用 |
| **对调用方的影响** | 宿主见「外部模型未成功」⇒ **决定是否切步/重试**（正是散文承诺的动作）；**但拿不到 FMU 的失败类别**（FMI 区分 `Discard`/`Error`/`Fatal`）⇒ 宿主无法区分「切步能救」与「外部模型坏了」 | 宿主见「耦合不收敛」⇒ 会以为**XF 自己的耦合判据**没达标 ⇒ **动作错位**（正确动作是查外部模型/切步，不是调 XF 的松弛因子）；且与码注释「位移-力相对变化或相位差超限」**字面不符** | 宿主可读到**外部模型的原始状态** ⇒ 诊断最完整；代价是宿主要多调一个入口 | 宿主拿到一个**非 XF 语义**的整数 ⇒ XF 的 `XfStatus_Segment`/`Text`/`Severity` 全部失真；**不可接受** |
| **一句话代价 / 风险** | **代价**：一次公共面变更（码表 + 评审 + ABI + 码表单测）。**风险**：新增 SOLVER 段码，而 SOLVER 段已有 1 个「**制度性留空**」的码（`XF_SOLVER_NO_CONVERGE`）⇒ 需在注释里写清本码**不是** XF 自己的不收敛 | **代价**：零公共面。**风险**：**语义过载 + 动作错位**（见左）；且裁定 79 路径**丁已否**把该码用于回调边界（「仍**丢结构化诊断**」）；其消零条件被本项触发后，该码的**原语义（耦合判据）就再也不会有归宿**（见 D4） | **代价**：公共面变更最大（码表 + 新头 + ABI + 登记）。**风险**：新头与 `Coupled.h` 的职责边界要重新划（且裁定 79 已定「新增入口一律新建头、不改已冻结的 `Coupled.h`」） | **代价**：**结构上做不到** —— `XfStatus` 是带段编码值，第三方枚举塞进去会破坏 `XfStatus_Segment`/`XfStatus_Number`/`XfStatus_Text` |
| **可验证判据** | ① 登记表 60 → **61**；② 矩阵行 + 散文同步 ⇒ PM001 0；③ `failmatrix` 登记数不变 | ① 登记 11 → **10** + 「已失效」提示出现（**已实测**）；② 散文措辞须与码注释对齐，否则**两处自相矛盾** | ① 新头进 ABI 快照；② 新入口有单测；③ `failmatrix` 对新头的矩阵块覆盖 | **不可验证（不可行）** |

> **对照基线（已被裁定排除）**：维持 `XF_MATH_NO_CONVERGE` 不动 —— 段语义错（MATH = L1 算不动）+ 与裁定 78/79 冲突 ⇒ **排除**。

### 3.3 两处的候选方案一句话对照

| 入口 | 路径 | 码 | 段 | 公共面 | 一句话代价 / 风险 |
|---|---|---|---|---|---|
| `XfOverset_Create` | 甲 | `XF_MESH_NOT_FOUND` | MESH | **零** | 零成本复用；但与「编号越界」同码两义 |
| | 乙 | `XF_MATH_DOMAIN` | MATH | 零 | 零成本；但段语义与裁定 163③ 冲突（不是「算不动」） |
| | 丙 | 新增 MESH 11 | MESH | **有** | 语义最准；一次公共面变更（评审 + ABI） |
| | 丁 | `XF_BAD_PARAM` | CORE | 零 | 零成本；把「改网格」误导成「改参数」 |
| `XfCosi_Exchange` | 甲 | 新增 SOLVER 6 | SOLVER | **有** | 语义准、动作对；一次公共面变更，且丢了 FMU 失败类别 |
| | 乙 | `XF_SOLVER_COUPLE_NOT_CONV` | SOLVER | 零 | 零成本；但**语义过载 + 动作错位**，且会误触该码的消零 |
| | 丙 | 新增 SOLVER 6 + 新查询入口 | SOLVER | **最大** | 诊断最完整；公共面变更最大（新头 + ABI） |
| | 丁 | 第三方码直塞 | — | 不可行 | `XfStatus` 的段编码体系不容纳第三方枚举 |

---

## 4. 必须先裁的决策点清单

> 每条给：**问题 / 两种以上读法 / 各自后果 / 本项倾向 + 理由**。倾向**不是裁定**。

### D1 几何搜索失败归哪个段？（题面 ①）

- **读法 A：MESH 段**（失败对象是网格实体/几何位置）⇒ 后果：可复用 `XF_MESH_NOT_FOUND`（零公共面）或新增 MESH 码（一次公共面变更）。
- **读法 B：MATH 段**（搜索是 L1 数值算法，「算不动」）⇒ 后果：复用 `XF_MATH_DOMAIN`；**但与裁定 163③ / `03 篇 P4` 的分层限定冲突**（MATH 段只承载「算不动」三类数值失败），且宿主会被导向「调数值参数」而非「改网格」。
- **读法 C：SOLVER 段**（入口属 L8 编排）⇒ 后果：SOLVER 段再添一个「非收敛型」码，与该段已登记的 `XF_SOLVER_NO_CONVERGE`（**制度性留空**）的制度相冲。
- **读法 D：CORE 段**（模型配置非法）⇒ 后果：零公共面；但「网格不重叠」与「插值搜索失败」被并成一码，丢掉 D7 的区分。
- **本项倾向：A（MESH 段）**。理由：① 失败对象是**网格/几何**，不是迭代 ⇒ 段按**语义**取，不按「头在哪一层」取（仓内**已有跨段先例**：`Solver/Analysis.h` 的 `XfAnalysis_AskStep` 矩阵行就列了 MESH 段的 `XF_MESH_NOT_FOUND`；`Solver/Fatigue.h` 的 `XfFatigue_Damage` 列了 MATH 段的 `XF_MATH_DOMAIN`）；② `03 篇 P4` 明确 MATH 段只承载「算不动」三类；③ 复用 `XF_MESH_NOT_FOUND` ⇒ **零公共面**，可绕过接口评审与 ABI 流程。

### D2 外部模型透传是「XF 的码」还是「外部模型（宿主方）的码」？（题面 ②）

> ⚠ **三方须分清**：XF / **外部模型**（FMU，第三方）/ **宿主**（嵌入 XF 的应用）。散文里的「上层」= 宿主。

- **读法 A：XF 的码**（XF 只承诺「外部模型没成功」）⇒ 后果：宿主拿不到 FMU 的失败类别（FMI 区分 `Discard`/`Error`/`Fatal`）⇒ 无法区分「切步能救」与「外部模型坏了」。
- **读法 B：外部模型的码**（真·透传）⇒ 后果：**今天不可表达** —— `XfStatus` 是带段编码的 XF 专有值（`Core/Status.h`：`XF_MAKE_STATUS(seg, no)`），FMI 的 `fmi2Status` 是第三方枚举；且 `XfCosi_Exchange` 无出参、`XfCosiLink` 无查询入口 ⇒ 要透传**必须新增公共查询入口**（新头 ⇒ ADR-0016 + ABI）。
- **读法 C（分层裁定）**：**返回码必须是 XF 的码**（返回类型是 `XfStatus`，这是类型层面的硬约束，不是偏好）；**第三方原始状态另走通道**（要么新增查询入口，要么暂时只存在于链路内部不外露）。
- **本项倾向：C**。理由：① 读法 B 在**不新增公共面的前提下物理不可行**（返回类型已定）；② 裁定 79 末段已把本项定性为「`Core/Status.h` 的**段内码表**问题」⇒ 落点本就在 XF 的码表内；③ 「码」与「原始状态」分层后，两种需求（宿主要动作 / 宿主要细节）可以分别满足，而不互相绑架。

### D3 是否新增段内码（新增 = 公共面变更）？（题面 ③）

- **读法 A：不新增**（几何复用 `XF_MESH_NOT_FOUND` 或 `XF_BAD_PARAM`；外部模型复用 `XF_SOLVER_COUPLE_NOT_CONV`）⇒ 后果：**零**接口评审 / 零 ABI 流程；但外部模型侧要接受「语义过载 + 动作错位」。
- **读法 B：新增 1 个**（只为外部模型侧）⇒ 后果：一次公共面变更；几何侧用现成码。
- **读法 C：新增 2 个**（几何 + 外部模型各一）⇒ 后果：公共面变更 ×2（但可合并在**同一批**接口评审 + ABI 里做，ABI 批次只重基线一次）。
- **本项倾向：几何侧倾向 A、**外部模型侧倾向 B/C**（取决于 D2 取 A 还是 C）**。理由**：① 几何侧有语义可复用的既有码（`XF_MESH_NOT_FOUND`）⇒ 零成本即可表达，而新增码的边际收益只是「更精确的字样」；② 外部模型侧**没有语义等价的既有码** —— `XF_SOLVER_COUPLE_NOT_CONV` 的注释语义（位移-力相对变化或相位差超限）与之**完全不同** ⇒ 硬塞即过载；③ 新增段的成本集中在**一次**接口评审 + **一次** ABI 重基线 ⇒ 若两处都新增，宜**同批**做（连带 `tests/Unit/TestCore.cpp` 的码表与 `tools/failmatrix.py` 的 `RESERVED` 表同批维护）。
- **本项提醒（不代裁）**：若采纳新增码，**必须同步三处**：① `include/XF/Core/Status.h` 的段内码表（**公共面 ⇒ 走接口评审 + ABI 流程**）；② `tests/Unit/TestCore.cpp` 的码登记表（实测逐码登记 60 个码）；③ `tools/failmatrix.py` 的 `RESERVED` 表（否则新码会被 W002 判为「未被任何矩阵引用」告警）。

### D4 `XF_SOLVER_COUPLE_NOT_CONV` 预留码的消零与否？（题面 ④）

**事实**
- 该码的注释语义 = 「耦合不收敛（**位移-力相对变化或相位差超限**）」⇒ 对应 `txt/XF/12_耦合与多物理场设计.md` §9.3「耦合收敛判据（完整表）」的**耦合外层**判据（位移相对变化 1e-4 / 力相对变化 1e-4 / 力-位移相位差 < 1°）⇒ 其**自然宿主是 `XfCoupled_Solve`**（类甲），**不是**类丙这两处。
- 裁定 78 类甲对 `XfCoupled_Solve` 的处置 = 「删 `XF_MATH_NO_CONVERGE` + 族写 ctx 故障槽」⇒ 落地后 `XfCoupled_Solve` **返回 `XF_OK` + 写槽** ⇒ 该预留码在类甲路径上**没有归宿**。
- 裁定 79 路径**丁**（用该码表达回调侧失败）**已被否**（「仍**丢结构化诊断**」）。
- **同型先例**：`XF_SOLVER_NO_CONVERGE` 已被 `tools/failmatrix.py` 的 `RESERVED` 表重登记为「**制度性留空**」，其消零条件写明「制度变更（`00 篇 §1.1` / `09 篇 §7` 改口径）才可能启用 ⇒ **不消零**」。

**读法 A：本次消零**（把该码列进 `Coupled.h` 矩阵的两行之一）⇒ 后果：登记数 11 → **10**（**已实测**），但该码的**字面语义**（位移-力/相位差）与两处类丙的语义**都不匹配** ⇒ 同一个码同时表达「耦合外层判据未达标」与「几何搜索失败」⇒ 宿主无法分辨 ⇒ **比不消零更糟**。
**读法 B：不消零，保持登记**（登记 11 条不变）⇒ 后果：登记行与现实一致，但该行的**消零条件**（「耦合判据落地且 `Solver/Coupled.h` 把它列进失败矩阵」）在现行裁定下**可能永远无法达成**（类甲落地后 `XfCoupled_Solve` 返 `XF_OK` + 写槽 ⇒ 该码无归宿）⇒ **登记行的措辞本身需要修**。
**读法 C：不消零 + 按 `XF_SOLVER_NO_CONVERGE` 的先例重登记为「制度性留空」** ⇒ 后果：登记理由改为「SOLVER 段的『数值不收敛』型码被总纲排除出状态码空间 ⇒ 制度性留空，不消零」；消零条件改为「制度变更才可能启用」。

**本项倾向：C**。理由：① 该码的**语义归属**是 XF 自己的耦合收敛判据，与类丙两处**都不同** ⇒ 本项**不应**触发它的消零；② 类甲落地后它**无归宿** ⇒ 现行消零条件**不可达成** ⇒ 登记行需要改写，而「制度性留空」有**同段同型的现成先例**（`XF_SOLVER_NO_CONVERGE`）；③ 改 `RESERVED` 表属**工具面**改动（`tools/failmatrix.py`），**不是**公共面，但仍是负责人领地 ⇒ 需裁。
**本项提醒**：无论取哪条，**若最终把该码列进 `Coupled.h` 的矩阵，登记行必须同批删**（否则门禁口径不一致：实测会打印「已**失效** ⇒ 建议删掉该登记行」）。

### D5 这两处**是否也要进 `Coupled.h` 的失败矩阵块**？（题面 ⑤）

- **已定案部分（不再讨论）**：裁定 79 **D8 ⇒ 先建块**；裁定 78 末段 ⇒「`Coupled.h` 的新建块可**一次到位**（含类丙两处的定性结论），**避免同一头二次改表**」。
- **读法 A：建块时把两行按本项裁定结果**一次写对** ⇒ 后果：块的骨架 + 8 行 + 共同纪律段一次到位；类丙落地时**只改那 2 行**（+ 对应 2 段散文）⇒ 与 D8 完全一致。
- **读法 B：先建块（两行按**现状散文**占位：`XF_MATH_NO_CONVERGE`），类丙裁定后再改** ⇒ 后果：同一头**二次改表** ⇒ 违反裁定 78 末段的明确意图；且占位期间 PM001 仍为 0（不阻塞），但**语义失同步**且门禁不拦（裁定 78 门禁口径提醒①）。
- **本项倾向：A**。理由：① 裁定 78 明写「避免同一头二次改表」；② 沙盒实测证明**两行按最终码一次写对时 PM001 仍为 0**（§6.1）⇒ 「先占位后改」没有任何门禁上的必要；③ 类甲那 1 行（`XfCoupled_Solve` 的 `XF_MATH_NO_CONVERGE`）**按现状散文写**即可 —— 它属于类甲的改动面，**不在本项**。

### D6（附加）`Coupled.h` 的块覆盖**哪些入口**、行数多少？

- **事实**：`Coupled.h` 共 **10** 个入口，其中 **2** 个是 `void`（`XfOverset_Destroy` / `XfCosi_Destroy`）⇒ 可失败入口 **8** 个；前序报告实测「**89 行，0 行含 `void` 入口** ⇒ 仓内无 void 入口入矩阵块的先例」。
- **读法 A：块只列 8 个可失败入口** ⇒ 与仓内先例一致。
- **读法 B：块列 8 行 + 2 行 void 标注「无失败码」** ⇒ 矩阵块的「失败状态码」列对 void 无意义。
- **本项倾向：A**（沙盒实测：8 行 ⇒ 对账入口 288 → **296**）。

### D7（附加）「网格不重叠」与「插值搜索失败」是**同一个失败**吗？

- **事实**：当前散文把两者写成**两个不同的码**（`XF_BAD_PARAM` 与 `XF_MATH_NO_CONVERGE`）；但 `@warning` 说「搜索距离超限说明前景网格已**脱离背景域**」⇒ 与「网格不重叠」在物理上**同源**。
- **读法 A：同源** ⇒ 只需**一个**码（`XF_BAD_PARAM` 或一个专属码），散文的两个子句合并。
- **读法 B：不同源**（①「不重叠」= 前置条件不满足，可由两网格的相交性**预检**判定；②「搜索失败」= 前置条件满足但**逐点搜索未命中**，含搜索距离超限这一可量化子情形）⇒ 需要**两个**码 ⇒ 这正是 D3「是否新增段内码」的核心分歧点。
- **本项倾向：B**。理由：① 头注 `@warning` 把「搜索距离超限」**单列**并要求「**必须报错而不是放宽**」⇒ 它是实现期逐点触发的、与「整体不重叠」不同的**可量化**子情形；② 若同源，则 D1 的「新增专属码」毫无意义（`XF_BAD_PARAM` 已够）；③ 分开才能让宿主区分「改网格布局」与「放宽搜索距离」两种不同动作。

### D8（附加）失败时的**出参契约**怎么写？

- **事实（仓内通则）**：所有块的「共同纪律」段都写「除 `XF_OVERFLOW` 外，一切失败**保持出参原值**（`00 篇 §1.3`）」。
- **事实（两处的出参）**：`XfOverset_Create` 的出参 `ov`（重叠域句柄）；`XfCosi_Exchange` 的出参 `xfIn`（**由外部模型填写**的输入场）。
- **⚠ 未登记的坑（推断）**：`XfCosi_Exchange` 失败时，外部模型**可能已经写了部分 `xfIn`** ⇒ 「保持原值」在实现层**需要额外动作**（先清零/回滚），否则宿主会读到**半成品外部数据** ⇒ 这一条要么写进族头散文，要么写进实现契约（目前两处都没有）。
- **本项倾向**：两行出参列都写「**保持原值**」，并对 `XfCosi_Exchange` 额外加一句「外部模型失败时 `xfIn` **保持原值**（实现须保证不落半成品）」⇒ 沙盒实测：该写法不产生 PM001/PM002（§6.1）。

---

## 5. 与 `Coupled.h` 失败矩阵块的联动清单（**两行建议写法**）

### 5.1 建议的**两行**（入口名 / 码列表 / 出参契约）

> 码名以 **D1/D2/D3 的倾向**为**建议值**（待负责人裁定后定稿）；行内写法与列位已按 §6.1 **沙盒实测通过**。

```
 *   XfOverset_Create            XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND             保持原值
 *   XfCosi_Exchange             XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_SOLVER_COSI_MODEL_FAIL     保持原值
```

- **入口名**：`XfOverset_Create` / `XfCosi_Exchange`（与 `@brief` 一致，**逐字**；`failmatrix` 的 `ENTRY_RE` 按 token 匹配）。
- **码列表**：
  - `XfOverset_Create` = `XF_BAD_PARAM`（参数非法 + 「网格不重叠」）· `XF_NOT_IMPLEMENTED`（**桩期真返**，见 §6.3）· `XF_OVERFLOW`（Arena 配额，见共同纪律段）· **几何搜索失败码**（建议 `XF_MESH_NOT_FOUND`；若 D1/D3 裁定新增，则换成新码）。
  - `XfCosi_Exchange` = `XF_BAD_PARAM`（参数非法 + 时间不单调）· `XF_NOT_IMPLEMENTED`（桩期真返）· `XF_OVERFLOW` · **外部模型失败码**（建议新增 `XF_SOLVER_COSI_MODEL_FAIL`）。
- **出参契约**：两行均「**保持原值**」；`XfCosi_Exchange` 另需在散文补「外部模型失败时 `xfIn` 保持原值（实现须保证不落半成品）」（D8）。

### 5.2 配套的**两段散文**（必须与矩阵行**逐条对齐**，否则 PM001 判红）

```
（`XfOverset_Create` 的 @return）
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；网格不重叠返回 XF_BAD_PARAM；
 *         插值搜索失败返回 XF_MESH_NOT_FOUND。

（`XfCosi_Exchange` 的 @return）
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；外部模型不收敛返回
 *         XF_SOLVER_COSI_MODEL_FAIL（让上层决定是否切步）。
```

⚠ **同时要改的散文**：① `XfCosi_Exchange` 的 `@return` 里「**原样透传**」四个字**必须删掉或改写** —— 今天 XF 做的不是原样透传（它转述成 XF 的码），留着会与新码语义打架；② `XfOverset_Create` 的 `@warning`（「搜索距离超限……必须报错而不是放宽」）**建议保留并加一句**「此时返回的即是插值搜索失败码」；③ 块内「共同纪律」段的第三条**必须限定主语**为「XF **自身**迭代」（否则与 `XfCosi_Exchange` 的「外部模型不收敛用状态码表达」**自相矛盾** —— 仓内先例：`Solver/Fluid.h` 的同文件自相矛盾被裁定 163④ 记为真缺陷）。

### 5.3 块的**骨架**（8 行 + 共同纪律段）—— 一次到位，避免同一头二次改表

> 已按 `Mesh/Topology.h` 的**续行约定**（出参只写在首行）**沙盒实测通过**（`Coupled.h` 自身几何违规 **0**）。

```
/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                         失败状态码                                                                          出参
 *   --------------------------- ------------------------------------------------------------------------------- ------------
 *   XfOverset_Defaults          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                 保持原值
 *   XfCosi_Defaults             XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                 保持原值
 *   XfCoupled_Defaults          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                 保持原值
 *   XfOverset_Create            XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND             保持原值
 *   XfCosi_Create               XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_INVALID_DATA               保持原值
 *   XfCosi_Exchange             XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_SOLVER_COSI_MODEL_FAIL     保持原值
 *   XfCoupled_Solve             XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MATH_NO_CONVERGE /         保持原值
 *                               XF_LINALG_SINGULAR
 *   XfCoupled_AskBlock          XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                                 保持原值
 *   --------------------------- ------------------------------------------------------------------------------- ------------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · XF **自身**迭代的「算不出来」（不收敛）**不是状态码**：走 XfStepOutcome +
 *     XfConvergeFault（`09 篇 §7`），本表的码一律表达「内核没把活干完」。
 * ------------------------------------------------------------------------- */
```

**逐行依据**
- 8 行 = `Coupled.h` 的 **8 个可失败入口**（2 个 `void` 入口不入块，遵 D6 与仓内先例）。
- `XfCoupled_Solve` 行的码列**用续行**写（`XF_MATH_NO_CONVERGE` 与 `XF_LINALG_SINGULAR` 是该入口**现状散文**承诺的两个码）⇒ ① 码列不侵入出参列（`matrix_geom` 的 MG004）；② 该行**留给类甲改**（类甲落地时删 `XF_MATH_NO_CONVERGE`），**本项不碰**。
- 其余 6 行的码列与各自**现状散文**逐条对齐（`XfCosi_Create` 的 `XF_INVALID_DATA` 来自它的 `@return`「ABI 版本不符返回 `XF_INVALID_DATA`」）。
- 共同纪律段第三条**限定主语**为「XF **自身**迭代」⇒ 与 `XfCosi_Exchange` 的外部模型失败码**不自相矛盾**（见 §5.2 ③）。

### 5.4 改动面清单（建块批次的边界）

| 改动 | 属谁 | 备注 |
|---|---|---|
| `Coupled.h` 的**块骨架 + 8 行 + 共同纪律段** | 裁定 79 D8（建块） | 本项只给建议写法 |
| `Coupled.h` 的 **2 行**（`XfOverset_Create` / `XfCosi_Exchange`）+ 对应 2 段散文 | **本项（类丙）** | 裁定 79 D8「只改那 2 行」 |
| `Coupled.h` 的 **1 行**（`XfCoupled_Solve`） | **类甲**（裁定 78） | 本项不碰 |
| `Core/Status.h` 段内码表 | **仅当 D3 裁定新增码** | 公共面 ⇒ 接口评审 + ABI 流程 |
| `tests/Unit/TestCore.cpp` 码登记表 | **仅当 D3 裁定新增码** | 实测逐码登记 60 个码 |
| `tools/failmatrix.py` 的 `RESERVED` 表 | **仅当 D4 裁定改写消零条件** | 工具面（非公共面），仍属负责人领地 |

---

## 6. 门禁对账清单（建块后各门禁**会怎么判**）

### 6.1 沙盒实测读数（`build/cgc_sandbox*/`，**仓库零改动**）

| 变体 | 几何码 | 外部模型码 | 登记表码数 | 对账入口 | PM001 | PM002 | PM003 | PM004 | `failmatrix` 违规/告警/登记 | `Coupled.h` 自身几何违规 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| **基线（仓库现状）** | — | — | 60 | 288 | **0** | 12 | 1 | 320 | 0 / 1 / **11** | （无块） |
| **A**（建议） | `XF_MESH_NOT_FOUND`（复用） | `XF_SOLVER_COSI_MODEL_FAIL`（新增 SOLVER 6） | **61** | **296** | **0** | 12 | 1 | 335 | 0 / 1 / **11** | **0** |
| **B** | `XF_MESH_OVERSET_SEARCH`（新增 MESH 11） | `XF_SOLVER_COSI_MODEL_FAIL` | **62** | 296 | **0** | 12 | 1 | 335 | 0 / 1 / 11 | **0** |
| **C** | `XF_MESH_NOT_FOUND` | `XF_SOLVER_COUPLE_NOT_CONV`（预留 SOLVER 5） | 60 | 296 | **0** | 12 | 1 | 335 | 0 / 1 / **10**（消零 1 条） | **0** |

- `prose_matrix_check.py` **exit 0**、`failmatrix.py` **exit 0**（三个变体全部）。
- `matrix_geom.py` **exit 1**，但 **14 处违规全部是 `include/XF/Solver/Transient.h:235-241` 的既有违规**（与仓库基线**逐字相同**）⇒ **`Coupled.h` 自身 0 违规**（见 §6.4）。

### 6.2 `tools/prose_matrix_check.py`（散文 ↔ 矩阵）会怎么判

| 判据 | 判红？ | 建块后对这两行的实际判定（沙盒实测） |
|---|---|---|
| **PM001（散文承诺了而矩阵未列）** | **是（唯一判红项）** | **0** ⇒ 两行散文与矩阵**逐条对齐**即不判红。⚠ 若只改矩阵不改散文（或只改散文不改矩阵）⇒ **判红** ⇒ 矩阵与散文**必须同批改**（裁定 78 门禁口径提醒①） |
| PM002（矩阵列了而散文未提） | 否（告警） | **不增**（仍 12 条，全在 `Comp/Registry.h` / `IO/*` / `Solver/Analysis.h`）⇒ 块内多列的 `XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` 全部落到 **PM004**（照常打印、不判红）—— 因为块的「共同纪律」段**声明**了这两个码（**前瞻性列码**约定，裁定 156⑥ / 裁定 162⑤）⇒ **共同纪律段必须写全** |
| PM003（矩阵有行但找不到 `@return` 散文） | 否（告警） | 不增（8 行都有 `@return`） |
| PM004（前瞻性列码） | 否 | **+15**（320 → 335）⇒ 这 15 条是**新块自带的**：`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` 在两行上的多列 ⇒ **不判红**，但**会持续打印** ⇒ 若嫌吵，可在这两行的散文里**显式提**这两个码 |

### 6.3 `tools/failmatrix.py`（实现 ↔ 矩阵）会怎么判

| 判据 | 判定 | 对这两行的实际含义 |
|---|---|---|
| **W003（实现真返的码不在对应头的矩阵里）** | **只告警，不判红** | ⚠ **`src/Solver/Coupled/Stub.cpp` 带 `XF_STUB_GENERATED` 哨兵 ⇒ W003 整文件跳过**（实测）⇒ **桩真返的 `XF_NOT_IMPLEMENTED` 不会被 W003 对账** ⇒ **矩阵行必须自己列上 `XF_NOT_IMPLEMENTED`**（本报告的写法已列）⇒ 否则「实现真返的码在矩阵里」这条要求**没有任何门禁会提醒** |
| W002（段内码未被任何矩阵引用） | 告警（登记项归「已登记」栏） | 变体 A/B 的新码**被矩阵引用** ⇒ 不进 W002；变体 C 的 `XF_SOLVER_COUPLE_NOT_CONV` 被引用 ⇒ 登记数 11 → **10** + 打印「⚠ 登记预留 `XF_SOLVER_COUPLE_NOT_CONV` 已**失效**（该码已被矩阵引用 ⇒ 消零条件已达成）⇒ 建议删掉该登记行」⇒ **D4 的联动已实测成立** |
| W001/F001/F002（矩阵行引用未登记/歧义码） | **判红** | ⇒ 新增码**必须先登记进 `Core/Status.h`**（否则矩阵行引用它 ⇒ 判红）⇒ 这正是 D3「新增 = 公共面变更」的机械原因 |

### 6.4 `tools/matrix_geom.py`（块几何，裁定 80）会怎么判

- **G2（码列首字符 == 分隔线第二组起点）/ G3（出参单元格起点 == 第三组起点）/ MG004（码列不得侵入出参区）** ⇒ 本报告 §5.3 的块写法**实测 0 违规**。
- ⚠ **实测教训（可直接用）**：`XfCoupled_Solve` 行的码列若**不换行**，码列末字符会越过出参列起点 ⇒ 触发 **MG004（码列侵入出参区）+ MG002（出参不在出参列）** ⇒ **必须用续行**（仓内先例：`Mesh/Topology.h` 的 `XfMesh_ElemNodes` 行；出参只写在首行）。
- ⚠ **仓库基线本就不绿（事实）**：`matrix_geom --check --root .` 现有 **14 处违规（MG001 7、MG002 7），全部在 `include/XF/Solver/Transient.h:235-241`** —— 那是**他人在飞项**新建的块（`Transient` 族，裁定 78 D9）⇒ **不是本项造成**，本项**未触碰**该文件；但**建 `Coupled.h` 的块之前**建议先把它对齐，否则 `matrix_geom` 一直红 ⇒ **建议负责人裁定该 14 处的归属**（不在本项路权内）。

### 6.5 建块后的**验收命令**（建议负责人执行）

```bash
python3 tools/prose_matrix_check.py --root .   # 期望：PM001 0（PM002 不增、PM003 不增）
python3 tools/failmatrix.py --root .            # 期望：违规 0；登记数按 D4 裁定（11 或 10）
python3 tools/matrix_geom.py --check --root .   # 期望：Coupled.h 自身 0 违规（存量 Transient.h 14 处需先归属）
```

---

## 7. 假定、残留风险与读过的文件清单

### 7.1 本报告的**假定**（若不成立，结论要重算）

1. 假定裁定 79 **D8「先建块」**与裁定 78 末段「一次到位」**仍然有效**（本报告据此给出 8 行骨架）。
2. 假定 `Coupled.h` 的 10 个入口在可预见时间内**不增删**（块按 8 个可失败入口写）。
3. 假定 `Core/Status.h` 的段内码表**只在段末追加**（`Status.h` 头注：「新增码追加到所属模块段（`XF_SEG_*`）的**末尾**」）⇒ 新码取 MESH 11 / SOLVER 6（**假定当前 MESH 段止于 10、SOLVER 段止于 5** —— 实测登记表：MESH 1-10、SOLVER 1-5）。
4. 假定 `XF_MESH_NOT_FOUND` 的现有语义**不被重定义**（若 D1 裁定重定义「实体不存在」为「编号越界」专属 ⇒ 几何侧复用即失效 ⇒ 只能走新增码路径）。
5. 假定**外部模型 = 第三方 FMU**、**宿主 = 嵌入 XF 的应用**（§2.2 的三方区分）；若「宿主模型」在别处另有含义，D2 的读法需重述。

### 7.2 **残留风险**（不因本报告而消失）

1. **块缺失盲区在建块之前一直存在** —— `Coupled.h` 是 20 个无块头里唯一的 Solver 头 ⇒ 在建块前，**它的散文承诺（两处 `XF_MATH_NO_CONVERGE` + `XfBlockSolveFn` 的承诺）不受任何门禁对账**。
2. **W003 对本族无效**（桩哨兵）⇒ 块里必须**手写** `XF_NOT_IMPLEMENTED`，否则「实现真返的码在矩阵里」无门禁兜底。
3. **回调 typedef 的散文盲区仍在**（裁定 79 已立 `GATE-TYPEDEF-PROSE`，裁定 83 验收）—— 本项**不涉及** `XfBlockSolveFn`（类乙），但建块时**不要**把回调 typedef 塞进矩阵块（`matrix_geom` 与 `failmatrix` 都不认 typedef 行）。
4. **`XF_SOLVER_COUPLE_NOT_CONV` 的消零条件可能不可达成**（D4 读法 B）⇒ 若不裁，登记行会长期与现实不符。
5. **在飞项 `Transient.h` 的块有 14 处几何违规**（§6.4）⇒ `matrix_geom` 在建块后仍会红 ⇒ 门禁读数的归属需先厘清。

### 7.3 **读过的文件**（**路权外读取已披露**）

- **本项路权内**（队列 `readScope`）：`include/XF/Solver/Coupled.h`（只读）· `include/XF/Core/Status.h`（只读）· `docs/DEFECTS/evidence/callback_fault_outlet.md` · `docs/DEFECTS/evidence/l8_fam_write_scope.md`。
- **⚠ 路权外读取（披露）**：`docs/DEFECTS/D-10-dense-rulings.md`（裁定 163/78/79/80/81 原文）· `docs/BACKLOG/queue.json`（本项队列条目）· `tools/failmatrix.py` · `tools/prose_matrix_check.py` · `tools/matrix_geom.py` · `src/Solver/Coupled/Stub.cpp` · `include/XF/Core/Entity.h`（`XfOverset`/`XfCosiLink` 句柄）· `include/XF/Solver/Transient.h`（块范式 + 在飞项）· `include/XF/Solver/Heat.h` · `include/XF/Solver/Fatigue.h` · `include/XF/Solver/Fluid.h` · `include/XF/Solver/Optimization.h` · `include/XF/Solver/Analysis.h` · `include/XF/Form/Contact.h` · `include/XF/Mesh/Topology.h` · `include/XF/Field/Boundary.h` · `include/XF/Math/Tensor.h` · `include/XF/Post/Result.h` · `include/XF/Linalg/Sparse.h` · `tests/Unit/TestCore.cpp` · `txt/XF/12_耦合与多物理场设计.md` · `txt/XF/00_总纲与架构设计.md`（§1.1）· `txt/XF/03_数学与数值内核设计.md`（P4）· `.gitignore`。
  ⇒ **以上全部只读**；**未修改任何一处**。

### 7.4 **本项未改任何源文件**（声明）

- 本项**唯一**新增/修改的文件是本报告 `docs/DEFECTS/evidence/coupled_geom_code.md`。
- **未**改任何公共头、源文件、测试、CMake、队列、裁定文档；**未** `git add` / `commit` / `push`。
- 所有实验都发生在 `build/cgc_sandbox*/` 的**副本**里；一次性脚本落 `build/cgc_probe*.py` / `build/cgc_sandbox*.py` / `build/cgc_verify.py`（`build/` 已在 `.gitignore` ⇒ 不进版本库）。
- 结束时复核：`git status --porcelain` 与 `git diff --stat` 与本项开始时**逐字相同**（剩余改动全部是他人在飞项的 Transient 族文件）。

---

**关联章节**：`docs/DEFECTS/D-10-dense-rulings.md`（裁定 163 · 裁定 78 · 裁定 79 · 裁定 80）· `docs/DEFECTS/evidence/callback_fault_outlet.md` · `docs/DEFECTS/evidence/l8_fam_write_scope.md` · `include/XF/Solver/Coupled.h` · `include/XF/Core/Status.h` · `include/XF/Core/Entity.h` · `src/Solver/Coupled/Stub.cpp` · `tools/failmatrix.py` · `tools/prose_matrix_check.py` · `tools/matrix_geom.py` · `txt/XF/12_耦合与多物理场设计.md` · `txt/XF/00_总纲与架构设计.md` · `txt/XF/03_数学与数值内核设计.md`。
