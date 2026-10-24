# COV-REFRESH-S2 —— F1 网格 / F2 材料 / F3 载荷 / F4 约束 / F5 接触 五族（79 行）的符号刷新**对照表**

> **本文件只出证据，不改正本。** `txt/XF/18_功能覆盖矩阵.md`（下称「正本」）由负责人统一落。
> 本件**未**修改 `txt/XF/**`、`src/**`、`include/**`、`tests/**`、`tools/**`、`docs/BACKLOG/queue.json`、
> `docs/DEFECTS/evidence/README.md`；**未** `git add` / `commit` / `push` / `restore` / `checkout` / `stash` / `clean` / `reset`。
> 唯一写操作：新建本文件（隔离副本内）+ 生成补丁 `/tmp/xf-covs2/patch.diff`。
> ⚠ **行号引用是时点快照**（commit `ef6a7e1`）⇒ 权威解析器是**每行的「复算命令」列**（见 §9）。

---

## 0. 必读声明（先读这一节）

### 0.1 范围与时点

| 项 | 内容 |
|---|---|
| **覆盖范围** | 正本 **表 B-1.1 / B-2.1 / B-3.1 / B-4.1 / B-5.1** 五张分段表，**共 79 行**（F1 18 · F2 18 · F3 14 · F4 14 · F5 15） |
| **正本行号** | F1 `133–152` · F2 `183–202` · F3 `229–244` · F4 `271–286` · F5 `314–330`（**表头行 + 分隔行**） |
| **时点（基线）** | commit `ef6a7e1`（含 S2 实现波已入库部分：`S2-MESH-CORE` / `S2-MESH-ELEMINFO` / `S2-MESH-SYMMETRY` / `S2-ELEM-KERNEL` / `S2-MESH-CORE-IMPL` / `S2-MESH-CORE-TEST` 均为 `done`） |
| **隔离副本** | `git worktree add /tmp/xf-covs2/wt HEAD` ⇒ **本件的所有读数与构建都在该副本内**（主树未被构建污染） |
| **独占构建目录** | `/tmp/xf-covs2/wt/build/covs2`（**未用共享的 `build/dev`**） |
| **落笔复检** | 本件成稿时主树已前进到 `5982568`（`git log ef6a7e1..5982568` **仅 1 个提交**：`AGENTS.md` +3 行 · `docs/DEFECTS/D-10-dense-rulings.md` +31 行 · **裁定 261**）⇒ ⇒ **`txt/XF/18 篇` / `src/**` / `include/**` / `tests/**` 一字未改** ⇒ ⇒ 本件的全部 `file:line` 引用**在 `5982568` 上仍然成立**（未重取） |
| **未评估** | F0 / F6 / F7 / F8 / F9 / F10 / F11 / F12 / F13 九族（第一轮 `cov_refresh_stable.md` 已评 F0/F6/F9/F11；其余待后续批） |

### 0.2 本次**执行**的动作（如实登记）

- ✅ 读了正本 §1.1 / §1.3 / §1.4 / §16.1 / §16.2 与 F1–F5 五张表 B（**只读**）。
- ✅ 在隔离副本内**编译了全树**（`cmake --preset dev -B build/covs2` ⇒ **218 个编译步骤全过，0 告警**）并**实跑 ctest**：
  **112/112 通过 · 0 失败 · 总耗时 336.92 s**（独占目录；另一次剔除慢档 `gate_bench_selftest` 的复跑 = 111/111 通过 · 223.92 s）。
- ✅ 跑了只读门禁 `python3 tools/abi.py --check --root .` ⇒ **`abi: 快照一致（版本 0.2.0，2688 行 / 2213 条条目）`，rc=0**。
- ✅ 实测了 79 行的**现锚存在性**（75 个具名锚全部 0 命中）与**五族族级断言覆盖**（`XfLoad_`/`XfConstraint_`/`XfContact_`/`XfMatl_` 等 = 0 命中）。
- ✅ 逐行 grep 了 `include/XF/**`（契约）、`src/**`（桩/真实现）、`tests/**`（断言锚与套件）。

### 0.3 本次**未**执行的动作（遵守派工禁令）

- ❌ **未**修改正本或任何 `txt/XF/**`；**未**改 `src/**`、`include/**`、`tests/**`、`tools/**`、队列文件、台账索引。
- ❌ **未**做任何 git 写操作（`add`/`commit`/`restore`/`checkout`/`stash`/`clean`/`reset` 一律未执行；补丁用 `git diff --no-index` 生成，**不碰索引**）。
- ❌ **未**跑 `lint.py` / `depscan.py` / `plancheck.py` / `unimplscan.py` / `xref_anchor.py`（本次只跑 `abi.py --check` 与 `ctest`；`ctest` 内部已含 `gate_abi` 等 40+ 门禁项，**它们自己的判据未被本件改动**）。
- ❌ **未**做消毒器构建（asan/ubsan/tsan）⇒ 本件所有「通过」结论**只对 `dev` 构型（无消毒器）成立**。

### 0.4 符号与证据的绑定规则（本件自定，供负责人复核）

| 证据强度 | 判据 |
|---|---|
| **实测** | 该行**判定标准的主干**有可定位的断言挂靠（`Case*` 函数 + `file:line`），且**所属套件在本次实跑中 `failed=0`** |
| **推断** | 公共头**契约已冻结**（`include/XF/**` 有声明，可给 `file:line`）或**实现状态已实测**，但判定标准**主干无断言** |
| **未实测** | 契约与断言**均无证据** ⇒ 无法判定，符号不动 |

**建议符号的档位定义（与正本 §1.1 一致，只许变严）：**

- `●` = §1.3 三条硬标准**同时**满足（见 §0.5 的逐条口径）。
- `▲` = ①**主干**有断言且实测通过，但**存在明确未断言的子项**（逐项列出）**且**给出「待建补全」用例名。
- `◐` = **契约已冻结**（公共头有声明）或**实现骨架已落地**，但判定标准主干**无断言** ⇒ **不可用于生产**。
- `◻` = **无契约或仅有意图**。
- `✖` = 明确不做（不动）。

### 0.5 ★「`◐` 的契约口径」——本件自定的判定口径（防「有个头就算契约」）

`◻ → ◐` 的升级必须**可复核**，否则 61 行会因「某某族存在」而被无差别拔高。故本件用**一条可机械判定的口径**：

> **判定口径**：该行「判定标准（可验证）」所要求的能力，必须在**冻结公共头**里有**直接对应的声明**——
> 即**声明的语义就是该行的能力**（同名同义的入口 / 枚举值 / 结构字段）。
> **间接支撑不算**（例：「某个求解器存在 ⇒ 该行的载荷/约束/接触能力有契约」——**不算**）。

⇒ 由此产生的三档结果（可复算）：
- **有直接对应声明** ⇒ `◐`（如 `XfLoad_AddPressure` ↔ F3-03 面压力载荷）；
- **只是同一族的**一个**变体/实例**，**无独立入口或参数位** ⇒ `◐` + **逐行注明「变体无独立入口」**（如 F4-05 刚性面 ↔ `XfConstraint_AddRigidRegion`）；
- **该能力在公共头里完全没有对应物**（实测 token **0 命中**）⇒ **保持 `◻`**（⇒ 这是**公共面缺口**，不是实现缺口）。

### 0.6 三条硬标准的逐条口径（§1.3 · 正本 `36–44` 行）

| # | 正本原文（`§1.3`） | 本件的可核对判据 |
|---|---|---|
| ① | **有断言挂靠的测试**：T1/T2 至少 1 条，且**通过**；数值族须有解析解或参考解对照 | 本件在 `tests/` 内**实测存在的 `Case*`**（给 `file:line`）+ **本次实跑该套件 `failed=0`**；**数值族**另要求「FE 求解器结果 vs 解析/参考解」——本件**全仓无 FE 求解器结果对照**（见 H-S2-1） |
| ② | **有 ABI 快照**：相关公共头签名进入 `docs/ABI/` 快照，G5 零漂移 | 本次实测 `tools/abi.py --check` ⇒ **快照一致 / rc=0**；且五族相关头（`Mesh/*`、`Elem/*`、`Material/*`、`Form/*`、`IO/*`、`Runtime/Domain.h`）**逐一在快照内命中**（各 1 处 `include/XF/...` 登记行） |
| ③ | **有文档节对应**：该能力在 `txt/XF/` 对应篇有**专门章节**，不是只在本文出现 | 本件按族查 `05/06/07/08/11` 篇的**章节标题**（逐行给出节号）；⚠ **未**查 `22 篇`（接口冻结计划）——**超出本件读范围**，如实登记 |

---

## 1. 实测读数（环境 · 构建 · 测试 · ABI）

### 1.1 构建与测试（独占目录 `build/covs2`）

| 读点 | 命令 | 实测值 |
|---|---|---|
| 编译 | `cmake --build build/covs2 -j 36` | **218/218 步全过**，0 错误 0 告警（`-Wall -Wextra -Werror -Wconversion …` 全开） |
| ctest（全量） | `ctest --test-dir build/covs2 --output-on-failure` | **112/112 通过 · 0 失败 · 336.92 s** |
| ctest（剔除慢档） | `ctest --test-dir build/covs2 -E 'gate_bench_selftest'` | **111/111 通过 · 0 失败 · 223.92 s** |
| ABI 零漂移 | `python3 tools/abi.py --check --root .` | `abi: 快照一致（版本 0.2.0，2688 行 / 2213 条条目）` · **rc=0** |

### 1.2 本件用到的套件读数（本次实跑 `LastTest.log`）

| 套件 | 断言数 | 失败 | 与本件的关系 |
|---|---|---|---|
| `[Unit/Mesh/Core]` | **135** | 0 | F1-10 / F1-11 / F1-13（★ **含 4 条 PENDING，见 H-S2-3**） |
| `[pre-probe]` | 129 | 0 | 同上（探针段） |
| `[MeshSymmetry]` | **118** | 0 | F1-17 |
| `[ElemKernel]` | **69** | 0 | F1-01（族能力位）、F1-02/F1-05 的能力面 |
| `[MeshQualityDefaults]` | 43 | 0 | F1-13（**只覆盖默认值面**） |
| `[MeshRenumberDefaults]` | 41 | 0 | F1-14（**只覆盖默认值面**） |
| `[MeshRepairDefaults]` | 37 | 0 | F1-13/F1-14（**只覆盖默认值面**） |
| `[Unit/Core]` | 271 | 0 | F1-01（`CaseElemInfo`） |
| `[Unit/Core/Concurrency]` | 74 | 0 | F1-14（**并发/归约精确，不是域数逐位一致**） |
| `[Numeric/Analytic]` | 173 | 0 | F2-01 / F1-06（★ **只验闭式解本身**，见 H-S2-4） |

### 1.3 五族的**断言覆盖实测**（`tests/` 内命中行数）

| 族 | 实测探针 | 命中 | 含义 |
|---|---|---|---|
| F2 材料 | `XfMatl_` / `XfPlastic_` / `XfHyper_` / `XfVisco_` / `XfDamage_` | **各 0** | 材料族**零断言** |
| F3 载荷 | `XfLoad_` | **0** | 载荷面**零断言** |
| F4 约束 | `XfConstraint_` | **0** | 约束面**零断言** |
| F5 接触 | `XfContact_` | **0** | 接触面**零断言** |
| F1 网格 | `XfMesh_` / `XfDofMap_` / `XfElem_` | **187 / 20 / 32** | 网格面**有**断言（唯一有实测的一族） |
| F1 IO | `XfMeshIO_` / `XfModelIO_` | **0 / 0** | 网格读写**零断言** |

### 1.4 现锚存在性实测（79 行逐行，机械统计）

```
解析正本表 B 五段 ⇒ 79 行；其中 4 行锚列为「—」（F1-15 / F2-09 / F2-11 / F5-11）⇒ 75 行具名锚，**互异 75 个**
75 个现锚在 tests/ 内命中数 = **0**（逐个 `grep -rn -w <锚> tests/ --include=*.cpp`）
```

⇒ 与正本 §1.4 的「193 行 / 183 个互异锚 / 全部 0 命中」**同族且一致**（本件只测本 79 行的子集）。

---

## 2. 硬发现（负责人落正本前必读）

### H-S2-1 ★ `●` 仍为 0 —— 但**原因已变**（不是锚列失效，是**主干未覆盖**）

- 本件的 79 行**全部**已把锚重指到**真实存在的 `Case*`**（§3–§7）⇒ **正本 §1.4 那条「锚列全表失效 ⇒ 判据①对 193 行全部不成立」的推理链，在本 79 行上已不成立**。
- 但 §1.3 判据①还有**第二半**：「数值族须有解析解或参考解对照」且断言须**覆盖判定标准主干**。
- 本件实测：**五族 79 行里，没有任何一行的判定标准主干被断言全覆盖** ⇒ ⇒ **79 行仍无一可给 `●`**。
- ⇒ **解锁路径变了**（比第一轮更窄也更实）：
  1. F1-10 / F1-11：补「面邻接对称」「全局 DOF 编号无重复」两个子项断言（`▲ → ●` 的剩余条件）；
  2. F2–F5：**先有断言**，再有 `●`（当前是「零断言」）。

### H-S2-2 ★ 网格套件「全绿」**含 4 条 PENDING** ⇒ F1-13 上的「全绿」**没有信息量**

- `tests/Unit/Mesh/TestMesh.cpp:87` ⇒ `constexpr bool kCreateConnectivityPending = true;`
- 守卫提前 `return` 的用例：`CaseXfMesh_Create_RejectsNodeIndexOutOfRange`（`:201`，4 条断言）·
  `CaseXfMesh_Create_RejectsDegenerateElement`（`:246`，2 条）· `CaseXfMesh_Create_RejectsNonManifoldEdge`（`:270`，2 条）。
- 实跑输出（`ctest -R '^unit_mesh$' -V`）：
  ```
  PENDING [Create/索引越界] … PENDING [Create/连接表长度不符] PENDING [Create/退化单元] PENDING [Create/非流形]
  [pre-probe] asserts=129 failed=0
  [Unit/Mesh/Core] asserts=135 failed=0
  ```
- ⇒ **`XF_MESH_DEGENERATE` / `XF_MESH_NON_MANIFOLD` / 越界索引的断言「写在但不执行」** ⇒ **F1-13 的三个子项无一被有效覆盖** ⇒ 该行**不得给 `▲`**。
- ⇒ 根因是**公共面缺口**：`XfMesh_Create` 的冻结签名无族参数/连接表长度 ⇒ 退化判定与拓扑判定**不可判定**（队列 `S2-MESH-CORE-TEST` 自述；05 篇 **G-05-12** 登记）。

### H-S2-3 ★ F1-10 的后半个判据**连实现都还没有** ⇒ 补断言也无处可断言

- `XfMesh_AskFaceAdjacency` 的唯一实现仍是**桩**：`src/Mesh/Mesh/Stub.cpp:38`（`src/Mesh/Mesh/Stub.cpp` 全文 45 行，含 `XF_STUB_GENERATED` 标记）。
- 正本 `include/XF/Mesh/Mesh.h:61` 自己写着「③ `XfMesh_AskFaceAdjacency` 改为完整 CSR」＝**待办**；`:299` 是冻结声明。
- ⇒ F1-10 的「邻接对称且无重复」**当前不可判定**（不是「没写测试」，是**实现面还没做**）⇒ 队列 `S2-MESH-SEW` = `blocked`。

### H-S2-4 ★ 数值基准台账**仍是两套编号**（第一轮 H-B 的同族复发，落在本 79 行上）

- 正本 §1.3 判据①要求「数值族须有解析解或参考解对照」。
- 测试侧 `tests/Numeric/TestNumericAnalytic.cpp:94` = `CaseNV01Cantilever`（NV-01 悬臂梁）· `:337` = `CaseNV06AcousticBox`（NV-06 声腔箱体）。
- 正本/设计口径：NV-05 = 充气薄壁球（F1-02 引）· **NV-07 = 矩形声腔**（F1-06、F3-08 引）· NV-09 = 空间框架悬臂（F1-03 引）· NV-10 = 热弹性耦合（F2-14、F3-06 引）。
- ⇒ **NV-02 之后全部错位**（第一轮 `cov_refresh_stable.md` H-B 已登记）⇒ ⇒ **F1-02 / F1-03 / F1-06 / F2-14 / F3-06 / F3-08 这 6 行的「解析基准号」在测试侧指向的是别的基准** ⇒ ⇒ **本件对这几行一律不给 `▲`**，并建议负责人**统一 NV 编号口径**（二选一，不要两套并存）。

### H-S2-5 ★ `XfMatl_` 族**只冻结到弹性/正交各向异性** ⇒ F2 的 15 个 `◐` 有「契约只有一小截」的限定

- `include/XF/Material/MaterialModel.h:82-83` 的 `XfMatlKind` 只有 `XF_MATL_ELASTIC` / `XF_MATL_ORTHO_ELASTIC` 两个值。
- ⇒ F2-02（J2）/ F2-04（超弹性）/ F2-05（黏弹）/ F2-07（损伤）/ F2-17（黏塑）/ F2-18（循环塑）走的是**各自的专头**（`Plasticity.h` / `Hyperelastic.h` / `Viscoelastic.h` / `Damage.h`），**各有冻结声明** ⇒ 契约成立；但**统一本构面只覆盖弹性/正交各向异性** ⇒ **F2-18（循环塑性：ratcheting）在 `Plasticity.h` 里没有对应声明**（只冻结了屈服/流动/硬化/返回映射）⇒ ⇒ **F2-18 保持 `◻`（不升级）**（见 §4 的逐行说明）。

### H-S2-6 ★ 队列 `S2-SCOPE-RULING`（`done`）已裁定：**本件的 79 行横跨 S2 / S3 / S4 三个阶段**

- 裁定原文（队列项 `S2-SCOPE-RULING` 的 title）：「**S2 = Mesh 全族 + Field(DofReorder/Boundary) + Elem 全族 + Form/Assembly + Form/Constraint**；**Form/Load 属 S3**（19 篇 3.3 载荷体系）；**Form/Contact 属 S4**（19 篇 4.1 接触）」。
- ⇒ 本件五族按该裁定归位：**F1（Mesh+Elem）⊂ S2** · **F4（约束）⊂ S2** · **F3（载荷）⊂ S3** · **F5（接触）⊂ S4** · **F2（材料 L6）∉ S2/S3/S4 任一（材料本构是 B5，19 篇 §5 力学阶段的输入面）**。
- ⇒ ⚠ **队列项 `COV-REFRESH-S2` 的标题「S2 相关族（F1/F2/F3/F4/F5）」与该裁定不一致** ⇒ **本件如实登记，不自行改队列项**（队列写面归负责人）⇒ **建议负责人**：把该标题改为「F1/F2/F3/F4/F5 五族（跨 S2–S4 三阶段）」。
- ⇒ **另一条时点风险**：`19 篇 §2` 的 **S2 退出条件 2.1–2.8 逐条未达成**（2.1 23 族全部注册未实测 · 2.2 缝合/修复/质量主入口仍桩 · 2.3 DOF 映射**三族**只落地节点式 · 2.4 重排主入口仍桩 · 2.5 对称性只落地「探测/校验」未落地「只解 1/2」· 2.6 约束全族仍桩 · 2.7 悬臂梁 FE 解析对照未实测 · 2.8 刚体模态 6 零频未实测）⇒ ⇒ **S2 实现波尚未收口** ⇒ 本件的结论会随后续提交变动（**钉住 SHA `ef6a7e1`**）。

### H-S2-7 ★ 13 行是**公共面缺口**（不是实现缺口）⇒ 按 §0.5 口径保持 `◻`

| 族 | 行 | 能力 | 实测（公共头 token 0 命中） |
|---|---|---|---|
| F3 | F3-08 | 声压载荷 | `Acoust` → 0 |
| F3 | F3-09 | 压差载荷（流固） | `Form/Load.h` 只有等压面（`AddPressure`），无压差项 |
| F3 | F3-11 | 时间历程载荷 | `Series` / `TimeH` → 0 |
| F3 | F3-12 | 入口质量流量 | `MassFlow` / `Inlet` / `Outlet` → 0 |
| F3 | F3-14 | 冲击载荷 | `Impact` / `Shock` / `Wave` → 0 |
| F4 | F4-08 | 胶接 | `Bond` / `Adhesi` → 0 |
| F4 | F4-10 | 周期扇区约束 | `Periodic` → 0 |
| F4 | F4-11 | 远程力/远程位移 | `Remote` / `Pilot` → 0 |
| F4 | F4-12 | 加速度计 | `Accel` / `Sensor` → 0 |
| F5 | F5-09 | 磨损 | `Wear` → 0 |
| F5 | F5-10 | 热接触 | `Form/Contact.h` 无导热项（`Thermal` 仅见于 `Form/Load.h`） |
| F5 | F5-14 | 黏结-分离接触 | `Form/Contact.h` 无 `Cohesive`（仅 `Material/Damage.h` 有） |
| F5 | F5-15 | 摩擦生热 | 无热-摩擦耦合契约 |

⇒ ⇒ 这 13 行**不该由实现组去补断言**（没有可断言的公共面）⇒ **建议登记进 `22 篇` 的公共面缺口台账**（本件**未**改 `22 篇`，超出读范围）。

---

## 3. F1 网格与模型（表 B-1.1，18 行）

> **判据②（ABI）**：`Mesh/Mesh.h`、`Mesh/Quality.h`、`Mesh/Repair.h`、`Mesh/Renumber.h`、`Mesh/Symmetry.h`、`Mesh/Topology.h`、`Elem/Eval.h`、`Elem/ElemKernel.h`、`IO/MeshIO.h`、`IO/ModelIO.h` **全部在 ABI 快照内**（各 1 处登记行）+ `abi.py --check` rc=0 ⇒ **本族 ② 全行成立**。
> **判据③（文档节）**：05 篇（网格）· 06 篇（离散/装配/约束）· 11 篇（热/流体）· 19 篇 §2（S2 退出条件）。

| 编号 | 旧符号 | **建议新符号** | 判据依据（①主干 vs 实际覆盖 / ② / ③ ⇒ 档位） | 断言锚（重指后） | 证据出处（file:line） | 证据强度 | 复算命令 |
|---|---|---|---|---|---|---|---|
| F1-01 | ◐ | **◐** | ①**主干未覆盖**：`CaseElemInfo` 只断言 **HEX8 + SHELL4 两族** + 2 条负路径；「**23 族全部**返回正确 `nodeNums/dim/gpNums/order`」与「**TET10/HEX20 求积权重和 = 单元体积**」**零断言**（实现已有 23 族表）②✓ ③05篇§2.5 ⇒ **◐**（升级证据：实现已由桩转真） | 名义锚 `TestL5_ElemInfo_All23Types` **不存在**；实际：`CaseElemInfo`（`tests/Unit/TestCore.cpp:329`） | `tests/Unit/TestCore.cpp:329-346`；实现 `src/Mesh/Mesh/ElemInfo.cpp:57-79`（23 族表）；契约 `include/XF/Mesh/Mesh.h:155` | 推断 | `grep -rn 'void CaseElemInfo()' tests/ --include=*.cpp` |
| F1-02 | ◻ | **◐** | ①**零断言**：`XfElem_Evaluate/Stiffness` 在 `tests/` 内 0 命中；②✓ ③06篇§3（形函数与求积）+ §2.2（族表含 SHELL4/6/8）⇒ **◐**（契约冻结，实现为桩 ⇒ 不可用于生产） | 名义锚 `TestL5_Shell4_Sphere` **不存在**；**无实际挂靠** | 契约 `include/XF/Elem/Eval.h:241,279`；实现 `src/Elem/Eval/Stub.cpp`（102 行，桩）；文档 `txt/XF/06_有限元离散与装配设计.md:150` | 推断 | `grep -rnE 'XfElem_(Evaluate\|Stiffness)' tests/ --include=*.cpp \| wc -l` |
| F1-03 | ◻ | **◻** | **无契约**：`XF_ELEM_BEAM2` 未冻结（`include/XF/Mesh/Mesh.h:104-126` 的 23 族里只有 `XF_ELEM_LINE`＝二节点 1D，**无转角**）；队列 `ELEM-BEAM-CONTRACT-BATCH` = `blocked` ⇒ ②③不适用 ⇒ **保持 `◻`** | 名义锚 `TestL5_Line3_Timoshenko` **不存在**；**无实际挂靠** | `include/XF/Mesh/Mesh.h:105`（`XF_ELEM_LINE` 注释「杆/梁/桁架（二节点，1D）」）；队列 `docs/BACKLOG/queue.json` 项 `ELEM-BEAM-CONTRACT-BATCH` | 推断 | `grep -rn 'BEAM' include/XF/ \| wc -l` |
| F1-04 | ◻ | **◻** | **无契约**：公共头内 `Superelem`/`Super` token **0 命中** ⇒ ②不成立 ⇒ **保持 `◻`** | 名义锚 `TestL6_Superelement_Consistent` **不存在**；**无实际挂靠** | `grep -rhoE 'Xf[A-Za-z]*Super[A-Za-z]*' include/XF/ \| sort -u \| wc -l` → 0 | 推断 | 同左（`grep -rhoE 'Xf[A-Za-z]*Super[A-Za-z]*' include/XF/ \| sort -u`） |
| F1-05 | ◻ | **◐** | ①**零断言**：层状族的求值/分裂无断言；②✓ ③06篇§2.2（`LAYER4`/`PENTA6L`/`HEX8L` 族行 `:120,122`）+ `:85` ⇒ **◐**（契约面：族枚举 + `XF_ELEM_CAP_LAYER`） | 名义锚 `TestL5_Layer4_Interface` **不存在**；**无实际挂靠** | 契约 `include/XF/Mesh/Mesh.h:124-126`、`include/XF/Elem/ElemKernel.h:89`；文档 `txt/XF/06_有限元离散与装配设计.md:120` | 推断 | `grep -n 'XF_ELEM_LAYER4\|XF_ELEM_PENTA6L\|XF_ELEM_HEX8L' include/XF/Mesh/Mesh.h` |
| F1-06 | ◐ | **◐** | ①**主干未覆盖**：`CaseNV06AcousticBox` 只验**闭式解本身**（f=(c/2)·k），**不是** FE 模态频率；且 **NV 编号错位**（H-S2-4）②✓ ③06篇§2.2（`VOICE8` 族 `:119`）+ 19篇 §2 2.6 ⇒ **◐** | 名义锚 `TestL8_Mode_RigidBox` **不存在**；实际：`CaseNV06AcousticBox`（`tests/Numeric/TestNumericAnalytic.cpp:337`） | `tests/Numeric/TestNumericAnalytic.cpp:337`；契约 `include/XF/Mesh/Mesh.h:123`、`include/XF/Solver/Spectral.h:29` | 推断 | `grep -rn 'void CaseNV06AcousticBox()' tests/ --include=*.cpp` |
| F1-07 | ◻ | **◻** | **无契约**：公共头内 `Cohesive`（**Elem 面**）token **0 命中**（`Material/Damage.h` 的 cohesive 是**材料损伤**，非断裂面单元）⇒ **保持 `◻`** | 名义锚 `TestL5_Cohesive_Traction` **不存在**；**无实际挂靠** | `grep -rn 'Cohesive' include/XF/Elem/ include/XF/Mesh/ \| wc -l` → 0 | 推断 | 同左 |
| F1-08 | ◻ | **◻** | **无契约**：公共头内 `Spring` token **0 命中**（弹簧**连接器**在 `Form/Constraint.h`，属 F4-14，不是弹簧**单元**）⇒ **保持 `◻`** | 名义锚 `TestL5_Spring_Series` **不存在**；**无实际挂靠** | `grep -rn 'Spring' include/XF/ \| wc -l` → 0 | 推断 | 同左 |
| F1-09 | ◻ | **◐** | ①**零断言**：`XfAssembly_`/`XfConstraint_` 在 `tests/` 内 0 命中；②✓ ③06篇§8.4（Tie / Lm 接触约束）+ 08篇§2.1 ⇒ **◐**（契约冻结：`Form/Assembly.h` + `Form/Constraint.h`；实现 `src/Form/Assembly/Stub.cpp` 桩） | 名义锚 `TestL7_MixedMesh_TieContinuity` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Assembly.h:32-34`、`include/XF/Form/Constraint.h:136-203`；实现 `src/Form/Assembly/Stub.cpp`（94 行，桩）；文档 `txt/XF/06_有限元离散与装配设计.md:592` | 推断 | `grep -rnE 'XfAssembly_\|XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F1-10 | ◐ | **▲** | ①**主干部分覆盖且实测通过**：`XfMesh_Stats` 计数**逐字段精确断言**（7 个字段）+ 确定性用例 ⇒ 实测；**未断言子项**：「`XfMesh_AskFaceAdjacency` 邻接对称且无重复」——**实现仍在桩**（H-S2-3）⇒ ②✓ ③05篇§2.1（四张表+两张邻接表）⇒ **▲**（附待建补全：`CaseMeshFaceAdjacencySymmetric`） | 名义锚 `TestL3_Mesh_TopologyConsistency` **不存在**；实际：`CaseXfMesh_Stats_ReportsSixFieldsExactly`（`tests/Unit/Mesh/TestMesh.cpp:391`）+ `CaseXfMesh_Stats_IsDeterministic`（`:451`） | `tests/Unit/Mesh/TestMesh.cpp:391-410,451-468`；套件 `[Unit/Mesh/Core] asserts=135 failed=0`；桩 `src/Mesh/Mesh/Stub.cpp:38`；契约 `include/XF/Mesh/Mesh.h:239,299` | **实测** | `grep -rn 'void CaseXfMesh_Stats_ReportsSixFieldsExactly()' tests/ --include=*.cpp` |
| F1-11 | ◐ | **▲** | ①**主干部分覆盖且实测通过**：两条映射（结构 3/节点 + 温度 1/节点）+ 各自计数**已断言**；**未断言子项**：「**自由度不重复编号**」**未单独断言** ⇒ ②✓ ③05篇§5（DOF 映射三族）+ 19篇 §2 2.3 ⇒ **▲**（附待建补全：`CaseMeshDofMapNoDuplicateNumbering`） | 名义锚 `TestL3_DofMap_TwoFieldSets` **不存在**；实际：`CaseXfMesh_DofMap_BuildsTwoIndependentMappings`（`tests/Unit/Mesh/TestMesh.cpp:560`）+ `CaseXfDofMap_Count_ReportsFieldSetWidth`（`:624`） | `tests/Unit/Mesh/TestMesh.cpp:560-586,624-645`；套件 `[Unit/Mesh/Core] asserts=135 failed=0`；实现 `src/Mesh/Mesh/MeshDof.cpp`（164 行，真） | **实测** | `grep -rn 'void CaseXfMesh_DofMap_BuildsTwoIndependentMappings()' tests/ --include=*.cpp` |
| F1-12 | ◻ | **◐** | ①**零断言**：`XfMeshIO_`/`XfModelIO_` 在 `tests/` 内 0 命中；②✓ ③05篇§11（XCM 格式）+ `:981`（对外交换格式）⇒ **◐**（契约冻结；实现 `src/IO/MeshIO/Stub.cpp`、`src/IO/ModelIO/Stub.cpp` 双桩） | 名义锚 `TestIO_BdfInpMsh_Roundtrip` **不存在**；**无实际挂靠** | 契约 `include/XF/IO/MeshIO.h:105,122,143,153`、`include/XF/IO/ModelIO.h:96,112,132,142`；文档 `txt/XF/05_网格与离散化设计.md:896,981` | 推断 | `grep -rnE 'XfMeshIO_\|XfModelIO_' tests/ --include=*.cpp \| wc -l` |
| F1-13 | ◻ | **◐** | ①**断言存在但被守卫跳过**（`kCreateConnectivityPending=true`）⇒ **有效断言 0**；退化/非流形判定**需族参数**（公共面缺口 G-05-12）②✓ ③05篇§8（质量度量）+ §9.4（退化单元修复）⇒ **◐** | 名义锚 `TestL3_Mesh_QualityGuards` **不存在**；实际（**被跳过**）：`CaseXfMesh_Create_RejectsDegenerateElement`（`tests/Unit/Mesh/TestMesh.cpp:246`）· `…RejectsNonManifoldEdge`（`:270`）· `…RejectsNodeIndexOutOfRange`（`:201`） | `tests/Unit/Mesh/TestMesh.cpp:87`（守卫常量）、`:201,246,270`（被跳过用例）；实跑 PENDING 4 条；`[MeshQualityDefaults] asserts=43 failed=0`（**只覆盖默认值面**） | 推断 | `grep -n 'kCreateConnectivityPending' tests/Unit/Mesh/TestMesh.cpp` |
| F1-14 | ◻ | **◐** | ①**主干未覆盖**：`CaseConcurrentViaXfApi`/`CaseConcurrentViaStd` 验的是**并发度 + 归约精确**，**不是**「域数改变后结果 `BITWISE` 一致」；「分区不均衡度 ≤1.2」无断言 ②✓ ③05篇§7（并行分区）+ §6（重排）⇒ **◐**（契约：`Runtime/Domain.h` + `Mesh/Renumber.h`；主入口 `XfMesh_Renumber` 仍桩） | 名义锚 `TestG8_DomainBalance` **不存在**；实际（**弱旁证**）：`CaseConcurrentViaXfApi`（`tests/Unit/Core/TestConcurrency.cpp:383`） | `tests/Unit/Core/TestConcurrency.cpp:383,390`；契约 `include/XF/Runtime/Domain.h:30-31`、`include/XF/Mesh/Renumber.h:36-38`；文档 `txt/XF/05_网格与离散化设计.md:490` | 推断 | `grep -rn 'void CaseConcurrentViaXfApi()' tests/ --include=*.cpp` |
| F1-15 | ✖ | **✖** | **明确不做**（ADR-0012：XF 消费网格，不生成网格）⇒ 锚列为 `—`，**不需要锚** ⇒ **不动** | `—` | `txt/XF/18_功能覆盖矩阵.md:149`；§17.1 | 不适用 | `grep -n 'F1-15' txt/XF/18_功能覆盖矩阵.md` |
| F1-16 | ◻ | **◻** | **无契约**：公共头内 `Adapt`/`Adaptivity` token **0 命中**（`XfQuad_SimpsonAdaptive` 是**积分**自适应，非网格自适应）⇒ **保持 `◻`** | 名义锚 `TestL5_Adaptivity_Converged` **不存在**；**无实际挂靠** | `grep -rn 'Adapt' include/XF/ \| wc -l` → 0 | 推断 | `grep -rhoE 'Xf[A-Za-z]*Adapt[A-Za-z]*' include/XF/ \| sort -u` |
| F1-17 | ◻ | **◐** | ①**网格层已实测**：对称性探测/校验/断点三入口**真实实现** + 套件 `[MeshSymmetry] asserts=118 failed=0`；**未断言子项**：判定标准主干是「**扇区模型 vs 完整模型解一致（线性静力）**」⇒ **FE 解对照零断言** ⇒ ②✓ ③05篇§10（对称性探测与应用）⇒ **◐** | 名义锚 `TestL7_PeriodicSector_EqualFull` **不存在**；实际（**层不匹配**）：`CaseProbePaths`/`CaseVerifyPaths`（`tests/Unit/Mesh/TestSymmetry.cpp:143,198`） | `tests/Unit/Mesh/TestSymmetry.cpp:143,198,261`；实现 `src/Mesh/Symmetry/SymmetryApi.cpp`（308 行，真）；契约 `include/XF/Mesh/Symmetry.h:35,265-267`；文档 `txt/XF/05_网格与离散化设计.md:774` | 推断 | `grep -rn 'void CaseVerifyPaths()' tests/ --include=*.cpp` |
| F1-18 | ◻ | **◻** | **无契约**：无脚本/编程接口公共面（F13 域，未冻结）⇒ **保持 `◻`** | 名义锚 `TestF13_Script_BuildIdentical` **不存在**；**无实际挂靠** | `grep -rnE 'Script\|Python\|Lua' include/XF/ \| wc -l` → 0 | 推断 | 同左 |

**F1 小计（18 行）**：`▲` **2**（F1-10 · F1-11）· `◐` **9**（F1-01 · 02 · 05 · 06 · 09 · 12 · 13 · 14 · 17）· `◻` **6**（F1-03 · 04 · 07 · 08 · 16 · 18）· `✖` **1**（F1-15）· `●` **0**
**F1 变化**：升级 **9**（7 行 `◻→◐` + 2 行 `◐→▲`）· 不变 **9** · 需降级 **0**

---

## 4. F2 材料（表 B-2.1，18 行）

> **判据②（ABI）**：`Material/{MaterialModel,Plasticity,Hyperelastic,Viscoelastic,Damage}.h` **全部在 ABI 快照内** + `abi.py --check` rc=0 ⇒ **本族 ② 全行成立**。
> **判据③（文档节）**：07 篇 §3–§13（材料本构）—— 本族 15 个 `◐` 行**逐行在 07 篇有专门章节**（见各行 ③ 列）。
> ⚠ **族级实测**：`XfMatl_` / `XfPlastic_` / `XfHyper_` / `XfVisco_` / `XfDamage_` 在 `tests/` 内**命中数各 = 0** ⇒ **全族零断言** ⇒ 本族**无 `▲`、无 `●`**。

| 编号 | 旧符号 | **建议新符号** | 判据依据（①/②/③ ⇒ 档位） | 断言锚（重指后） | 证据出处（file:line） | 证据强度 | 复算命令 |
|---|---|---|---|---|---|---|---|
| F2-01 | ◻ | **◐** | ①**零断言**：`XfMatl_` 0 命中；`CaseNV01Cantilever` 验的是**闭式解自身**，非 FE 刚度 ⇒ ②✓ ③07篇§3.1（各向同性）⇒ **◐** | 名义锚 `TestL6_Isoelastic_Analytic` **不存在**；实际（**弱旁证**）：`CaseNV01Cantilever`（`tests/Numeric/TestNumericAnalytic.cpp:94`） | 契约 `include/XF/Material/MaterialModel.h:28-34`；实现 `src/Material/MaterialModel/Stub.cpp`（96 行，桩）；文档 `txt/XF/07_材料本构设计.md:267` | 推断 | `grep -rnE 'XfMatl_' tests/ --include=*.cpp \| wc -l` |
| F2-02 | ◻ | **◐** | ①**零断言**（`XfPlastic_` 0 命中）②✓ ③07篇§5.4（J2 径向返回映射）⇒ **◐** | 名义锚 `TestL6_J2_ReturnMapping` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/Plasticity.h:26-30`；实现 `src/Material/Plasticity/Stub.cpp`（73 行，桩）；文档 `txt/XF/07_材料本构设计.md:523` | 推断 | `grep -rnE 'XfPlastic_' tests/ --include=*.cpp \| wc -l` |
| F2-03 | ◻ | **◐** | ①**零断言** ②✓ ③07篇§3.3（正交各向异性：工程常数）⇒ **◐** | 名义锚 `TestL6_Orthotropic_Compliance` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/MaterialModel.h:82-83`（`XF_MATL_ORTHO_ELASTIC`）；文档 `txt/XF/07_材料本构设计.md:319` | 推断 | `grep -rnE 'XfMatl_' tests/ --include=*.cpp \| wc -l` |
| F2-04 | ◻ | **◐** | ①**零断言**（`XfHyper_` 0 命中）②✓ ③07篇§4（超弹性）⇒ **◐** | 名义锚 `TestL6_Hyperelastic_NoLock` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/Hyperelastic.h:28-30`；实现 `src/Material/Hyperelastic/Stub.cpp`（69 行，桩）；文档 `txt/XF/07_材料本构设计.md:386` | 推断 | `grep -rnE 'XfHyper_' tests/ --include=*.cpp \| wc -l` |
| F2-05 | ◻ | **◐** | ①**零断言**（`XfVisco_` 0 命中）②✓ ③07篇§8（粘弹性：广义 Maxwell / Prony）⇒ **◐** | 名义锚 `TestL6_Visco_PronyRelaxation` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/Viscoelastic.h:27-29`；实现 `src/Material/Viscoelastic/Stub.cpp`（69 行，桩）；文档 `txt/XF/07_材料本构设计.md:639` | 推断 | `grep -rnE 'XfVisco_' tests/ --include=*.cpp \| wc -l` |
| F2-06 | ◻ | **◐** | ①**零断言** ②✓ ③07篇§7（蠕变：Bailey-Norton / Cenero-Norton）⇒ **◐** | 名义锚 `TestL6_Creep_Norton` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/MaterialModel.h:70`（`XF_MATL_UNIT_TIME` 蠕变累积时间）；文档 `txt/XF/07_材料本构设计.md:599` | 推断 | `grep -rnE 'XfMatl_' tests/ --include=*.cpp \| wc -l` |
| F2-07 | ◻ | **◐** | ①**零断言**（`XfDamage_` 0 命中）②✓ ③07篇§9（损伤族 + 单元删除准则）⇒ **◐** | 名义锚 `TestL6_Damage_StiffnessSPD` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/Damage.h:28-30`；实现 `src/Material/Damage/Stub.cpp`（69 行，桩）；文档 `txt/XF/07_材料本构设计.md:673` | 推断 | `grep -rnE 'XfDamage_' tests/ --include=*.cpp \| wc -l` |
| F2-08 | ◻ | **◐** | ①**零断言** ②✓ ③07篇§3.4（层合板 CLT）+ §9（损伤）⇒ **◐**（注：`Damage.h` 的 `cohesive` 属**材料损伤**，非接触面粘结） | 名义锚 `TestL6_Laminate_DamageOnset` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/Damage.h:28-30`；文档 `txt/XF/07_材料本构设计.md:339,673` | 推断 | `grep -rnE 'XfDamage_' tests/ --include=*.cpp \| wc -l` |
| F2-09 | ✖ | **✖** | **明确不做**（§17.2：超塑性超出 XF 目标域）⇒ 锚列为 `—` ⇒ **不动** | `—` | `txt/XF/18_功能覆盖矩阵.md:193` | 不适用 | `grep -n 'F2-09' txt/XF/18_功能覆盖矩阵.md` |
| F2-10 | ◻ | **◐** | ①**零断言** ②✓ ③07篇§12.2（热软化与温度相关）⇒ **◐** | 名义锚 `TestL6_TempDep_ThermalStrain` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/MaterialModel.h:71`（`XF_MATL_UNIT_K` 温度热记忆）+ `include/XF/Solver/Heat.h:42-43`；文档 `txt/XF/07_材料本构设计.md:788` | 推断 | `grep -rnE 'XfMatl_' tests/ --include=*.cpp \| wc -l` |
| F2-11 | ✖ | **✖** | **明确不做**（§17.2：环境软化非内核可负责）⇒ 锚列为 `—` ⇒ **不动** | `—` | `txt/XF/18_功能覆盖矩阵.md:195` | 不适用 | `grep -n 'F2-11' txt/XF/18_功能覆盖矩阵.md` |
| F2-12 | ◻ | **◐** | ①**零断言** ②✓ ③07篇§3.4（层合板）⇒ **◐** | 名义锚 `TestL6_Lamina_Stiffness` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/MaterialModel.h:28-34`；文档 `txt/XF/07_材料本构设计.md:339` | 推断 | `grep -rnE 'XfMatl_' tests/ --include=*.cpp \| wc -l` |
| F2-13 | ◻ | **◐** | ①**零断言**（材料 vtable 无断言；`CaseUserVtableReplace` 是**预条件子** vtable，**不可作锚**）②✓ ③07篇§2.2（本构 vtable 契约）+ ADR-0011 ⇒ **◐** | 名义锚 `TestL6_UserMaterial_vtableParity` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/MaterialModel.h:32`（`XfMatl_Register` / `XfMatl_AskVtable`）；文档 `txt/XF/07_材料本构设计.md:92` | 推断 | `grep -rnE 'XfMatl_(Register\|AskVtable)' tests/ --include=*.cpp \| wc -l` |
| F2-14 | ◻ | **◐** | ①**零断言** ②✓ ③07篇§12.1（热膨胀）⇒ **◐**（注：NV-10 编号在测试侧不存在 ⇒ 不给 `▲`） | 名义锚 `TestL8_Thermoelastic_Boussinesq` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/MaterialModel.h:28-34` + `include/XF/Solver/Heat.h:42-43`；文档 `txt/XF/07_材料本构设计.md:767` | 推断 | `grep -rnE 'XfMatl_' tests/ --include=*.cpp \| wc -l` |
| F2-15 | ◻ | **◐** | ①**零断言** ②✓（本构 vtable 面有契约；`XfMatlKind` 只冻结弹性/正交各向异性 ⇒ **限定**）③07篇§13（流体输运本构）⇒ **◐** | 名义锚 `TestL6_Fluid_PowerLaw` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/MaterialModel.h:28-34`；文档 `txt/XF/07_材料本构设计.md:804` | 推断 | `grep -rnE 'XfMatl_' tests/ --include=*.cpp \| wc -l` |
| F2-16 | ◻ | **◻** | **无契约**：公共头内 `Magnet`/`MAGNET` token **0 命中**（磁-结构无任何公共面）⇒ ②不成立 ⇒ **保持 `◻`** | 名义锚 `TestL9_MagStruct_LorentzForce` **不存在**；**无实际挂靠** | `grep -rn 'Magnet' include/XF/ \| wc -l` → 0 | 推断 | 同左 |
| F2-17 | ◻ | **◐** | ①**零断言** ②✓ ③07篇§6（粘塑性 Perzyna / Norton）⇒ **◐** | 名义锚 `TestL6_Viscoplastic_Overstress` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/Plasticity.h:27-30`；文档 `txt/XF/07_材料本构设计.md:570` | 推断 | `grep -rnE 'XfPlastic_' tests/ --include=*.cpp \| wc -l` |
| F2-18 | ◻ | **◻** | **无对应声明**：判定标准要的是「**对称循环下 ratcheting 量**」；`Plasticity.h` 冻结的是**屈服/流动/硬化/返回映射**（`XfYieldKind`/`XfFlowRule`/`XfHardeningKind`/`XfReturnKind`），**循环塑性/ratcheting 无对应声明** ⇒ 按 §0.5 口径 **②不成立** ⇒ **保持 `◻`**（⚠ 这是**唯一一行本轮判为「该升不升」**，理由如上，供负责人复核） | 名义锚 `TestL6_CyclicPlastic_Ratcheting` **不存在**；**无实际挂靠** | 契约 `include/XF/Material/Plasticity.h:26-30`（逐条核对：**无循环/ratcheting 项**）；`grep -rn 'ratchet\|Ratchet\|CyclicPlastic' tests/ --include=*.cpp \| wc -l` → 0 | 推断 | `grep -rnE 'ratchet\|Ratchet\|CyclicPlastic' tests/ --include=*.cpp \| wc -l` |

**F2 小计（18 行）**：`◐` **14**（F2-01 · 02 · 03 · 04 · 05 · 06 · 07 · 08 · 10 · 12 · 13 · 14 · 15 · 17）· `◻` **2**（F2-16 · F2-18）· `✖` **2**（F2-09 · F2-11）· `▲` **0** · `●` **0**
**F2 变化**：升级 **14**（`◻→◐`）· 不变 **4**（F2-16 · F2-18 · F2-09 · F2-11）· 需降级 **0**

---

## 5. F3 载荷（表 B-3.1，14 行）

> **判据②（ABI）**：`Form/Load.h` + `Solver/{Fluid,Heat,Explicit}.h` 在 ABI 快照内 + `abi.py --check` rc=0 ⇒ 本族 ② 全行成立。
> **判据③（文档节）**：19 篇 §3.3（载荷体系）· 11 篇 §2.7（热-结构耦合的温度场加载）· 08 篇（接触预紧）。
> ⚠ **族级实测**：`XfLoad_` 在 `tests/` 内**命中数 = 0** ⇒ **全族零断言** ⇒ 本族**无 `▲`、无 `●`**。

| 编号 | 旧符号 | **建议新符号** | 判据依据（①/②/③ ⇒ 档位） | 断言锚（重指后） | 证据出处（file:line） | 证据强度 | 复算命令 |
|---|---|---|---|---|---|---|---|
| F3-01 | ◻ | **◐** | ①**零断言** ②✓ ③19篇§3.3 ⇒ **◐**（契约：`XfLoad_AddConcentrated` + `XfLoad_Resultant`） | 名义锚 `TestL7_Load_GlobalEquilibrium` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Load.h:132,258`；实现 `src/Form/Load/Stub.cpp`（110 行，桩） | 推断 | `grep -rnE 'XfLoad_' tests/ --include=*.cpp \| wc -l` |
| F3-02 | ◻ | **◐** | ①**零断言** ②✓ ③19篇§3.3 ⇒ **◐**（契约：`XfLoad_AddDistributed`） | 名义锚 `TestL7_DistLoad_Integral` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Load.h:148` | 推断 | `grep -rnE 'XfLoad_' tests/ --include=*.cpp \| wc -l` |
| F3-03 | ◻ | **◐** | ①**零断言** ②✓ ③19篇§3.3 ⇒ **◐**（契约：`XfLoad_AddPressure`） | 名义锚 `TestL7_Pressure_Resultant` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Load.h:164` | 推断 | `grep -rnE 'XfLoad_' tests/ --include=*.cpp \| wc -l` |
| F3-04 | ◻ | **◐** | ①**零断言** ②✓ ③19篇§3.3 ⇒ **◐**（契约：`XfLoad_AddGravity`） | 名义锚 `TestL7_Gravity_Cantilever` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Load.h:195` | 推断 | `grep -rnE 'XfLoad_' tests/ --include=*.cpp \| wc -l` |
| F3-05 | ◻ | **◐** | ①**零断言** ②✓ ③19篇§3.3 ⇒ **◐**（契约：`XfLoad_AddCentrifugal`） | 名义锚 `TestL7_Centrifugal_Soften` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Load.h:227` | 推断 | `grep -rnE 'XfLoad_' tests/ --include=*.cpp \| wc -l` |
| F3-06 | ◻ | **◐** | ①**零断言** ②✓ ③11篇§2.7（热-结构耦合的温度场加载）⇒ **◐**（契约：`XfLoad_AddThermal`；NV-10 子项编号在测试侧不存在 ⇒ 不给 `▲`） | 名义锚 `TestL7_ThermalLoad_ThermalStrain` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Load.h:180`；文档 `txt/XF/11_热传导与流体求解设计.md:239` | 推断 | `grep -rnE 'XfLoad_' tests/ --include=*.cpp \| wc -l` |
| F3-07 | ◻ | **◐** | ①**零断言** ②✓ ③19篇§3.3 ⇒ **◐**（契约：`XfLoad_AddPrestress`） | 名义锚 `TestL7_InitialStress_Relaxation` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Load.h:243` | 推断 | `grep -rnE 'XfLoad_' tests/ --include=*.cpp \| wc -l` |
| F3-08 | ◻ | **◻** | **无契约**：公共头内 `Acoust` token **0 命中**（声压载荷**无载荷面入口**）⇒ ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL8_AcousticLoad_BoxMode` **不存在**；**无实际挂靠** | `grep -rn 'Acoust' include/XF/ \| wc -l` → 0；声单元族另见 `include/XF/Mesh/Mesh.h:123` | 推断 | 同左 |
| F3-09 | ◻ | **◻** | **无对应声明**：载荷面只有**等压面**（`XfLoad_AddPressure`），**无压差/流固面载荷项** ⇒ 按 §0.5 口径 ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL7_FluidLoad_Resultant` **不存在**；**无实际挂靠** | `include/XF/Form/Load.h:29-32`（导出表逐条核对：**无压差项**）；`include/XF/Solver/Fluid.h:41-42` | 推断 | `sed -n '29,32p' include/XF/Form/Load.h` |
| F3-10 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§2.1（连接器族）⇒ **◐**（⚠ **预紧走约束连接器**，不在载荷面：`XfConstraint_AddConnector` 的 `stiff` 参数散文明写「**弹簧与螺栓用**」⇒ 属**变体口径**，见 §0.5） | 名义锚 `TestL7_BoltPretension` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:176-183`；文档 `txt/XF/08_接触与约束设计.md:64` | 推断 | `sed -n '170,184p' include/XF/Form/Constraint.h` |
| F3-11 | ◻ | **◻** | **无契约**：公共头内 `Series`/`TimeH` token **0 命中**（`Form/Load.h` 无时间历程/时间序列概念）⇒ ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL8_Transient_StepResponse` **不存在**；**无实际挂靠** | `grep -rnE 'Series\|TimeH' include/XF/Form/Load.h \| wc -l` → 0 | 推断 | 同左 |
| F3-12 | ◻ | **◻** | **无契约**：`MassFlow`/`Inlet`/`Outlet` token **0 命中**；`Solver/Fluid.h` 只有 `AskTurbulence`/`Defaults`/`BuildCells`/`Solve`/`AskResidual`，**无入口/出口边界入口** ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestT2_CFD_MassConservation` **不存在**；**无实际挂靠** | `include/XF/Solver/Fluid.h:41-42,297-302` | 推断 | `grep -rnE 'MassFlow\|Inlet\|Outlet' include/XF/ \| wc -l` |
| F3-13 | ◻ | **◐** | ①**零断言** ②✓ ③11篇§2.7 ⇒ **◐**（契约：`XfLoad_AddThermal` 的 `isFlux=1`＝**面热流**，散文明写 ⇒ **直接对应**） | 名义锚 `TestT2_HeatFlux_erfSolution` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Load.h:170-181`；文档 `txt/XF/11_热传导与流体求解设计.md:239` | 推断 | `sed -n '168,182p' include/XF/Form/Load.h` |
| F3-14 | ◻ | **◻** | **无契约**：公共头内 `Impact`/`Shock`/`Wave` token **0 命中**（`Solver/Explicit.h` 是**求解面**，按 §0.5「间接支撑不算契约」⇒ ②不成立）⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestT2_Explicit_Conservation` **不存在**；**无实际挂靠** | `include/XF/Solver/Explicit.h:32,183-187`（**无载荷面入口**） | 推断 | `grep -rnE 'Impact\|Shock\|Wave' include/XF/ \| wc -l` |

**F3 小计（14 行）**：`◐` **9**（F3-01 · 02 · 03 · 04 · 05 · 06 · 07 · 10 · 13）· `◻` **5**（F3-08 · 09 · 11 · 12 · 14）· `▲` **0** · `●` **0** · `✖` **0**
**F3 变化**：升级 **9**（`◻→◐`）· 不变 **5** · 需降级 **0**

---

## 6. F4 约束与连接（表 B-4.1，14 行）

> **判据②（ABI）**：`Form/Constraint.h` 在 ABI 快照内 + `abi.py --check` rc=0 ⇒ 本族 ② 全行成立。
> **判据③（文档节）**：08 篇 §2.1（约束分类学全谱）· §2.3（约束冲突检测）· §3（MPC）· §4（RBE 家族）· 06 篇 §8.1–§8.4（SPC/MPC/静力凝聚/Tie）。
> ⚠ **族级实测**：`XfConstraint_` 在 `tests/` 内**命中数 = 0** ⇒ **全族零断言** ⇒ 本族**无 `▲`、无 `●`**。

| 编号 | 旧符号 | **建议新符号** | 判据依据（①/②/③ ⇒ 档位） | 断言锚（重指后） | 证据出处（file:line） | 证据强度 | 复算命令 |
|---|---|---|---|---|---|---|---|
| F4-01 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§2.1（SPC/BC 类）+ §3.3（静力凝聚）⇒ **◐**（契约：`XfConstraint_AddSpc` + `XfMesh_Stats.fixedDofNums`） | 名义锚 `TestL7_Spc_DofCount` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:136`、`include/XF/Mesh/Mesh.h:239`；实现 `src/Form/Constraint/Stub.cpp`（97 行，桩）；文档 `txt/XF/08_接触与约束设计.md:64` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F4-02 | ◻ | **◐** | ①**零断言**（刚体模态 6 零频属**求解侧**判据，全仓无 FE 模态对照）②✓ ③08篇§2.1（SPC/DCP 类）⇒ **◐**（**变体口径**：圆柱约束＝SPC 的几何实例，无独立入口） | 名义锚 `TestT2_RigidModes_SixZero` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:136`；文档 `txt/XF/08_接触与约束设计.md:64` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F4-03 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§3（MPC 的两种实现）+ §3.6（静力凝聚下的约束反力回代）⇒ **◐**（契约：`XfConstraint_AddLinearMpc` + `XfConstraint_AskReaction`） | 名义锚 `TestL7_MPC_ForceBalance` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:151,235`；文档 `txt/XF/08_接触与约束设计.md:115,219` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F4-04 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§4（RBE 家族完整推导）+ 06篇§8.3 ⇒ **◐**（契约：`XF_RBE1/2/3` 枚举 `:80-84` + `XfConstraint_AddRigidRegion` `:167`） | 名义锚 `TestL7_RBE3_Rigid` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:80-84,167`；文档 `txt/XF/08_接触与约束设计.md:240` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F4-05 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§2.1 全谱（刚性域：刚性面/体 单独成类）+ §2.2（为何单列）+ 06篇§8.3 ⇒ **◐**（**变体口径**：刚性**面**无独立入口，由 `XfConstraint_AddRigidRegion` 覆盖节点集） | 名义锚 `TestL7_RigidSurface_Flatness` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:167`；文档 `txt/XF/08_接触与约束设计.md:64,80` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F4-06 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§2.1（连接器族：螺栓）⇒ **◐**（**变体口径**：预紧的「轴向 + 接触面压力分解」无独立入口；连接器面有 `stiff` 语义） | 名义锚 `TestL7_BoltPretension_Split` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:176-183`；文档 `txt/XF/08_接触与约束设计.md:64` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F4-07 | ◻ | **◐** | ①**零断言** ②✓ ③06篇§8.4（Tie / Lm 接触约束：凝聚 vs penalty）+ 08篇§3 ⇒ **◐**（**变体口径**：Tie 无独立入口，其「凝聚 vs 罚」由 `XfConstraint_ChooseMethod` 的判据语义覆盖） | 名义锚 `TestL7_Tie_DisplacementContinuous` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:203`（策略判据散文引 `06 篇 §8.3`）；文档 `txt/XF/06_有限元离散与装配设计.md:592` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F4-08 | ◻ | **◻** | **无契约**：公共头内 `Bond`/`Adhesi` token **0 命中** ⇒ ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL7_Bond_Softening` **不存在**；**无实际挂靠** | `grep -rnE 'Bond\|Adhesi' include/XF/ \| wc -l` → 0 | 推断 | 同左 |
| F4-09 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§2.1（连接器 Joint 类）⇒ **◐**（契约：`XfConstraint_AddConnector`，散文「螺栓/焊缝/弹簧/铰」） | 名义锚 `TestL7_Joint_DofReduction` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:170-183`；文档 `txt/XF/08_接触与约束设计.md:64` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F4-10 | ◻ | **◻** | **无契约**：公共头内 `Periodic` token **0 命中**（08篇§2.1 的「MPC（周期）」是**设计谱系**，无对应公共面）⇒ ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL7_Periodic_BitwiseEqual` **不存在**；**无实际挂靠** | `grep -rn 'Periodic' include/XF/ \| wc -l` → 0 | 推断 | 同左 |
| F4-11 | ◻ | **◻** | **无契约**：公共头内 `Remote`/`Pilot` token **0 命中**（08篇§2.1 有「位移（远端）DPC」「运动耦合 Motion」设计类，**无公共面**）⇒ ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL7_PilotNode_EqualDirect` **不存在**；**无实际挂靠** | `grep -rnE 'Remote\|Pilot' include/XF/ \| wc -l` → 0；设计 `txt/XF/08_接触与约束设计.md:64-80` | 推断 | 同左 |
| F4-12 | ◻ | **◻** | **无契约**：公共头内 `Accel`/`Sensor` token **0 命中** ⇒ ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL7_AccelSensor_Constraint` **不存在**；**无实际挂靠** | `grep -rnE 'Accel\|Sensor' include/XF/ \| wc -l` → 0 | 推断 | 同左 |
| F4-13 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§2.3（约束冲突检测）+ §1.3（三条贯穿全篇的纪律）⇒ **◐**（契约：`XfConstraint_AddSpc` 的失败矩阵承诺 `XF_MESH_DUPLICATE`（`:252`）＝**结构化状态码**已冻结） | 名义锚 `TestL7_OverConstraint_Diagnosed` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:251-254`；文档 `txt/XF/08_接触与约束设计.md:98` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |
| F4-14 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§2.1（弹性连接 Elastic 类：`F = k·(u−u₀)`）⇒ **◐**（契约：`XfConstraint_AddConnector` 的 `stiff` 参数散文明写「**弹簧**与螺栓用」⇒ **直接对应**） | 名义锚 `TestL7_SpringLink_Series` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Constraint.h:176-183`；文档 `txt/XF/08_接触与约束设计.md:64-80` | 推断 | `grep -rnE 'XfConstraint_' tests/ --include=*.cpp \| wc -l` |

**F4 小计（14 行）**：`◐` **10**（F4-01 · 02 · 03 · 04 · 05 · 06 · 07 · 09 · 13 · 14）· `◻` **4**（F4-08 · 10 · 11 · 12）· `▲` **0** · `●` **0** · `✖` **0**
**F4 变化**：升级 **10**（`◻→◐`）· 不变 **4** · 需降级 **0**

---

## 7. F5 接触（表 B-5.1，15 行）

> **判据②（ABI）**：`Form/Contact.h` 在 ABI 快照内 + `abi.py --check` rc=0 ⇒ 本族 ② 全行成立。
> **判据③（文档节）**：08 篇 §5（接触四大难题）· §6（接触检测算法）· §7.1（离散格式全谱）· §7.2（罚法公式）· §7.3（增广拉格朗日）· §8（摩擦模型）。
> ⚠ **族级实测**：`XfContact_` 在 `tests/` 内**命中数 = 0** ⇒ **全族零断言** ⇒ 本族**无 `▲`、无 `●`**。

| 编号 | 旧符号 | **建议新符号** | 判据依据（①/②/③ ⇒ 档位） | 断言锚（重指后） | 证据出处（file:line） | 证据强度 | 复算命令 |
|---|---|---|---|---|---|---|---|
| F5-01 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§6.3（精确窄相：点-三角形）⇒ **◐**（契约：`XfContact_AddPair` + `Prepare`/`Assemble`） | 名义锚 `TestL7_Contact_Hertz` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:150,183,197`；实现 `src/Form/Contact/Stub.cpp`（89 行，桩）；文档 `txt/XF/08_接触与约束设计.md:498` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-02 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§7.1（非对称罚 face-face 行）⇒ **◐**（契约：`XF_CONTACT_ALG_ASYM_PENALTY` + `AddPair` 的 `masterFace`） | 名义锚 `TestL7_Contact_Surface` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:85-91,150`；文档 `txt/XF/08_接触与约束设计.md:577` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-03 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§7.2（罚法公式：Hunt–Crossley 法向 + 切向）⇒ **◐**（契约：`XF_CONTACT_ALG_SYMMETRIC_PENALTY` + `Opts.knScale/ktScale/gapTolRatio`） | 名义锚 `TestL7_Penalty_Convergence` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:86,115-127`；文档 `txt/XF/08_接触与约束设计.md:588` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-04 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§7.1（Lagrange 乘子法行）⇒ **◐**（契约：`XF_CONTACT_ALG_LAGRANGE`） | 名义锚 `TestL7_Lagrange_NoPenetration` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:85-91`；文档 `txt/XF/08_接触与约束设计.md:577` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-05 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§7.3（增广拉格朗日：XF 的乘子路径推荐）⇒ **◐**（契约：`XF_CONTACT_ALG_AUGMENTED_LAGRANGE`） | 名义锚 `TestL7_ALM_IterLessPenalty` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:85-91`；文档 `txt/XF/08_接触与约束设计.md:609` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-06 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§5.1（接触检测稳健性）+ §6.4（边-边接触）⇒ **◐**（**变体口径**：有限滑移**无独立入口/参数位**，由接触准备语义覆盖） | 名义锚 `TestL7_FiniteSlide_Torsion` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:183`；文档 `txt/XF/08_接触与约束设计.md:349,526` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-07 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§5（四大难题）⇒ **◐**（**变体口径**：自接触**无独立入口**，由 `AddPair` 的主从面语义覆盖） | 名义锚 `TestL7_SelfContact_Balance` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:150`；文档 `txt/XF/08_接触与约束设计.md:344` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-08 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§8（摩擦模型：6 种 `XF_FRICTION_*`）⇒ **◐**（契约：`XfFrictionKind` 枚举 `:94-100` + `Opts.friction/mu`） | 名义锚 `TestL7_Friction_CriticalAngle` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:94-100,115-127`；文档 `txt/XF/08_接触与约束设计.md:680` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-09 | ◻ | **◻** | **无契约**：公共头内 `Wear` token **0 命中**（08篇§8.1 表里的「用户自定义（磨损、黏着剂）」是**摩擦模型的用户回调**，不是磨损本构）⇒ ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL7_Wear_Archard` **不存在**；**无实际挂靠** | `grep -rn 'Wear' include/XF/ \| wc -l` → 0 | 推断 | 同左 |
| F5-10 | ◻ | **◻** | **无契约**：`Form/Contact.h` 无导热项（`Thermal` token 仅见于 `Form/Load.h`）⇒ ②不成立 ⇒ **保持 `◻`**（③ 成立：11篇§2.4 热接触热阻 **有**专门章节，但**无公共面** ⇒ 只能 `◻`）（H-S2-7） | 名义锚 `TestL7_ThermalContact_Resistance` **不存在**；**无实际挂靠** | 文档 `txt/XF/11_热传导与流体求解设计.md:159`；`grep -rn 'Thermal' include/XF/Form/Contact.h \| wc -l` → 0 | 推断 | 同左 |
| F5-11 | ✖ | **✖** | **明确不做**（§17.2：电接触属目标域外）⇒ 锚列为 `—` ⇒ **不动** | `—` | `txt/XF/18_功能覆盖矩阵.md:326` | 不适用 | `grep -n 'F5-11' txt/XF/18_功能覆盖矩阵.md` |
| F5-12 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§5.3（穿透容差与单元尺寸的关系）⇒ **◐**（契约：`Opts.gapTolRatio` + `hystRatio`） | 名义锚 `TestL7_Penetration_Bounded` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:115-127`；文档 `txt/XF/08_接触与约束设计.md:399` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-13 | ◻ | **◐** | ①**零断言** ②✓ ③08篇§5.4（chatter 与状态机）⇒ **◐**（契约：`XfContact_StateScan`（状态迁移）+ `XfContact_AskStats`（激活对数）） | 名义锚 `TestT4_Contact_ActiveSetSnapshot` **不存在**；**无实际挂靠** | 契约 `include/XF/Form/Contact.h:210,225` + `XfContactStatus` 枚举 `:76-84`；文档 `txt/XF/08_接触与约束设计.md:423` | 推断 | `grep -rnE 'XfContact_' tests/ --include=*.cpp \| wc -l` |
| F5-14 | ◻ | **◻** | **无契约**：`Form/Contact.h` 无 `Cohesive` 项（`Material/Damage.h` 的 cohesive 是**材料损伤**，非接触面粘结）⇒ ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL7_CohesiveContact_Separation` **不存在**；**无实际挂靠** | `grep -rn 'Cohesive' include/XF/Form/Contact.h \| wc -l` → 0 | 推断 | 同左 |
| F5-15 | ◻ | **◻** | **无契约**：无热-摩擦耦合契约（`Contact.h` 无导热项，`Coupled.h` 无摩擦项）⇒ ②不成立 ⇒ **保持 `◻`**（H-S2-7） | 名义锚 `TestL7_FrictionHeat_Power` **不存在**；**无实际挂靠** | `grep -rn 'Friction' include/XF/Solver/Coupled.h \| wc -l` → 0 | 推断 | 同左 |

**F5 小计（15 行）**：`◐` **10**（F5-01 · 02 · 03 · 04 · 05 · 06 · 07 · 08 · 12 · 13）· `◻` **4**（F5-09 · 10 · 14 · 15）· `✖` **1**（F5-11）· `▲` **0** · `●` **0**
**F5 变化**：升级 **10**（`◻→◐`）· 不变 **5** · 需降级 **0**

---

## 8. 守恒自检 + 全表投影

### 8.1 ★ 守恒自检（三档之和 == 总行数，**自证**）

| 族 | 总行数 | `●` | `▲` | `◐` | `◻` | `✖` | 档位和 | 守恒 |
|---|---|---|---|---|---|---|---|---|
| F1 | 18 | 0 | **2** | 9 | 6 | 1 | 18 | ✅ |
| F2 | 18 | 0 | 0 | 14 | 2 | 2 | 18 | ✅ |
| F3 | 14 | 0 | 0 | 9 | 5 | 0 | 14 | ✅ |
| F4 | 14 | 0 | 0 | 10 | 4 | 0 | 14 | ✅ |
| F5 | 15 | 0 | 0 | 10 | 4 | 1 | 15 | ✅ |
| **合计** | **79** | **0** | **2** | **52** | **21** | **4** | **79** | ✅ |

**变化方向自检（三档之和 == 79）**

| 档位 | 行数 | 复算 |
|---|---|---|
| **建议升级** | **52** | F1 9 + F2 14 + F3 9 + F4 10 + F5 10 = **52** |
| **建议不变** | **27** | F1 9 + F2 4 + F3 5 + F4 4 + F5 5 = **27** |
| **建议降级** | **0** | — |
| **合计** | **79** | 52 + 27 + 0 = **79** ✅（= 79 = 18+18+14+14+15） |

⇒ **升级方向的细分**：**50 行** `◻→◐`（F1 7 + F2 14 + F3 9 + F4 10 + F5 10）＋ **2 行** `◐→▲`（F1-10 · F1-11）＝ **52 行**；**降级 0 行**。

⇒ **单向性**：本轮**无一行降级** ⇒ 满足「符号只能单向升级」纪律；⚠ 其中 **F2-18** 属「**本可升但按 §0.5 口径不升**」（见 §4 该行与 H-S2-5）——**这不是降级**，是保持原符号。

### 8.2 对正本 §16.1 的投影（**建议值**，供负责人落正本时对账）

| 功能族 | 能力项数 | `●` | `▲` | `◐` | `◻` | `✖` | 本轮变化 |
|---|---|---|---|---|---|---|---|
| F0 底座 | 10 | 0 | 4 | 6 | 0 | 0 | 不动（第一轮已落） |
| **F1 网格与模型** | 18 | 0 | **2** | **9** | **6** | 1 | `◐`4→9 · `◻`13→6 · `▲`0→2 |
| **F2 材料** | 18 | 0 | 0 | **14** | **2** | 2 | `◻`16→2 |
| **F3 载荷** | 14 | 0 | 0 | **9** | **5** | 0 | `◻`14→5 |
| **F4 约束与连接** | 14 | 0 | 0 | **10** | **4** | 0 | `◻`14→4 |
| **F5 接触** | 15 | 0 | 0 | **10** | **4** | 1 | `◻`14→4 |
| F6 求解类型 | 18 | 0 | 0 | 11 | 7 | 0 | 不动 |
| F7 流体 | 16 | 0 | 0 | 0 | 13 | 3 | 不动 |
| F8 多物理场 | 12 | 0 | 0 | 0 | 12 | 0 | 不动 |
| F9 场与后处理 | 14 | 0 | 0 | 11 | 2 | 1 | 不动 |
| F10 优化 | 10 | 0 | 0 | 0 | 10 | 0 | 不动 |
| F11 疲劳 | 10 | 0 | 5 | 5 | 0 | 0 | 不动 |
| F12 作业与工程 | 14 | 0 | 0 | 0 | 13 | 1 | 不动 |
| F13 API 与扩展 | 10 | 0 | 0 | 2 | 8 | 0 | 不动 |
| **全表合计（193）** | **193** | **0** | **11** | **87** | **86** | **9** | `▲`9→11 · `◐`39→87 · `◻`136→86 |

**投影守恒自检**：`0 + 11 + 87 + 86 + 9 = 193` ✅（逐族行数求和 = 10+18+18+14+14+15+18+16+12+14+10+10+14+10 = **193** ✅）

---

## 9. 复算命令清单

### 9.1 环境（**必做**，否则下面的路径不存在）

```bash
# ★ 隔离副本（禁 git archive；禁写主树）
cd /mnt/e/MiniMax/XF
git worktree add /tmp/xf-covs2/wt HEAD
cd /tmp/xf-covs2/wt
# 独占构建目录（禁共用 build/dev）
cmake --preset dev -B build/covs2 && cmake --build build/covs2 -j 36
ctest --test-dir build/covs2 --output-on-failure          # ⇒ 112/112 通过（336.92 s）
python3 tools/abi.py --check --root .                     # ⇒ 快照一致，rc=0
```

### 9.2 全局读数（§1 / §2 的每个数）

```bash
# §1.1 ctest 全量
ctest --test-dir build/covs2 --output-on-failure | tail -3
# §1.1 ABI 零漂移
python3 tools/abi.py --check --root . ; echo "RC=$?"
# §1.2 套件断言数
grep -E 'asserts=[0-9]+ failed=[0-9]+' build/covs2/Testing/Temporary/LastTest.log | sort -u
# §1.3 族级断言覆盖（0 = 该族零断言）
for p in XfLoad_ XfConstraint_ XfContact_ XfMatl_ XfPlastic_ XfHyper_ XfVisco_ XfDamage_ \
         XfMeshIO_ XfModelIO_ XfFieldSpec_ XfMesh_ XfDofMap_ XfElem_; do
  printf '%-14s %s\n' "$p" "$(grep -rnE "$p" tests/ --include=*.cpp | wc -l)"
done
# §1.4 现锚存在性（79 行 / 75 具名锚 / 0 命中）—— 见 §9.3 的解析脚本
# H-S2-2 网格套件 PENDING
ctest --test-dir build/covs2 -R '^unit_mesh$' -V 2>&1 | grep -E 'PENDING|asserts='
grep -n 'kCreateConnectivityPending' tests/Unit/Mesh/TestMesh.cpp
# H-S2-3 面邻接仍是桩
grep -rn 'XfMesh_AskFaceAdjacency' src/ --include=*.cpp
# H-S2-5 统一本构面只冻结到弹性/正交各向异性
grep -n 'XF_MATL_ELASTIC\|XF_MATL_ORTHO_ELASTIC' include/XF/Material/MaterialModel.h
# H-S2-6 S2 退出条件 2.1–2.8
sed -n '107,118p' txt/XF/19_开发路线图与里程碑.md
# 桩/真实现对照（§3–§7 的「实现」列）
for f in src/Material/*/Stub.cpp src/Form/*/Stub.cpp src/IO/*/Stub.cpp src/Elem/Eval/Stub.cpp \
         src/Mesh/Mesh/Stub.cpp src/Mesh/Sew/Stub.cpp src/Mesh/Topology/Stub.cpp; do
  printf '%-6s %s\n' "$(grep -q XF_STUB_GENERATED "$f" && echo STUB || echo REAL)" "$f"
done
```

### 9.3 §1.4 的 79 行解析与现锚命中统计（可整段粘贴）

```bash
python3 - <<'PY'
import re, subprocess, pathlib
md = pathlib.Path('txt/XF/18_功能覆盖矩阵.md').read_text(encoding='utf-8')
rows = []
for ln in md.split('\n'):
    m = re.match(r'^\|\s*(F[1-5]-\d\d)\s*\|\s*([◻◐▲●✖])\s*\|.*?\|\s*([^|]*?)\s*\|\s*$', ln)
    if m: rows.append((m.group(1), m.group(2), m.group(3)))
hits = miss = dash = 0
for rid, sym, anchor in rows:
    if anchor.strip() in ('—', '-', ''): dash += 1; continue
    r = subprocess.run(['grep','-rn','-w',anchor,'tests/','--include=*.cpp'], capture_output=True, text=True)
    hits += 1 if r.stdout.strip() else 0
    miss += 0 if r.stdout.strip() else 1
print("ROWS=%d DASH=%d DISTINCT=%d HITS=%d MISS=%d" % (
    len(rows), dash, len(set(a for _,_,a in rows if a.strip() not in ('—','-',''))), hits, miss))
PY
# ⇒ 实测输出：ROWS=79 DASH=4 DISTINCT=75 HITS=0 MISS=75
```

### 9.4 单行复算示例（§3–§7 表内「复算命令」列即全部逐行命令）

```bash
# F1-10 的锚（重指后）
grep -rn 'void CaseXfMesh_Stats_ReportsSixFieldsExactly()' tests/ --include=*.cpp
# F1-11 的锚（重指后）
grep -rn 'void CaseXfMesh_DofMap_BuildsTwoIndependentMappings()' tests/ --include=*.cpp
# F1-13 的「断言存在但不执行」
grep -n 'kCreateConnectivityPending' tests/Unit/Mesh/TestMesh.cpp
# F2-02 的契约与零断言
grep -n 'XfPlastic_Yield\|XfPlastic_ReturnMap' include/XF/Material/Plasticity.h
grep -rnE 'XfPlastic_' tests/ --include=*.cpp | wc -l
# F3-03 的契约
grep -n 'XfLoad_AddPressure' include/XF/Form/Load.h
# F4-14 的契约（连接器散文含「弹簧」）
sed -n '170,184p' include/XF/Form/Constraint.h
# F5-03 / F5-08 的契约（离散格式枚举 + 摩擦枚举）
sed -n '85,100p' include/XF/Form/Contact.h
# H-S2-7 的 13 行公共面缺口（全部应为 0）
for p in Acoust Series TimeH MassFlow Inlet Outlet Impact Shock Wave Bond Adhesi Periodic Remote Pilot Accel Sensor Wear; do
  printf '%-10s %s\n' "$p" "$(grep -rnE "$p" include/XF/ | wc -l)"
done
```

---

## 10. 未做到 / 未验证 / 反向风险（如实登记）

| # | 项 | 说明 |
|---|---|---|
| U1 | **未查 `22 篇`** | 判据②的「进入 `docs/ABI/` 快照」以 `tools/abi.py --check` 的**全库零漂移**＋五族相关头**在快照内命中**为据；`22 篇 §3.2` 的冻结台账**未核**（超出读范围）⇒ **本件不声称 ② 在台账意义上成立**，只声称「ABI 快照零漂移 + 相关头在快照内」 |
| U2 | **未跑消毒器构建** | asan/ubsan/tsan **未跑** ⇒ 所有「通过」结论**仅对 `dev` 构型**成立；消毒器证据只能来自 Linux 侧（本次即 WSL），**未产出** |
| U3 | **未跑的门禁** | `lint.py` / `depscan.py` / `plancheck.py` / `unimplscan.py` / `xref_anchor.py` **未单独跑**（`ctest` 内含同名 gate 项且全绿，但**门禁自身未被本件改动**，其判据有效性不受本件影响） |
| U4 | **NV 编号未统一** | H-S2-4：NV-02 之后两套编号并存 ⇒ 影响 F1-02 / F1-03 / F1-06 / F2-14 / F3-06 / F3-08 共 6 行 ⇒ **这 6 行不得给 `▲`**，直到负责人统一口径 |
| U5 | **「变体口径」是本件自定的** | §0.5 第 2 档（「同族变体 ⇒ `◐` + 注明」）**无正本依据** ⇒ 涉及 F3-10 · F4-02 · F4-05 · F4-06 · F4-07 · F5-06 · F5-07 共 **7 行** ⇒ ⇒ **主审可改判这 7 行为 `◻`** ⇒ 若改判：`◐` 52→**45**、`◻` 21→**28**、合计仍 79 ✅ |
| U6 | **F2-18 是「该升不升」** | 按 §0.5 口径不升（`Plasticity.h` 无循环塑性声明）⇒ **供主审裁**；若主审认为「循环塑性由 `XfHardeningKind` 覆盖」，则该行应升 `◐` ⇒ `◐` 52→**53**、`◻` 21→**20**、合计仍 79 ✅ |
| U7 | **时点风险** | S2 实现波**未收口**（H-S2-6 的 2.1–2.8 逐条未达成）⇒ 本件结论**钉在 `ef6a7e1`** ⇒ 后续提交会使部分行改判 |
| U8 | **队列项标题与裁定不符** | H-S2-6：`COV-REFRESH-S2` 的「S2 相关族」与 `S2-SCOPE-RULING` 裁定不一致 ⇒ **本件只登记，不改队列**（队列写面归负责人） |
| U9 | **13 行是公共面缺口** | H-S2-7：应登记进 `22 篇` 缺口台账 ⇒ **本件未改 `22 篇`**（超出读范围） |
| U10 | **反向风险（本件最大的）** | 本件把 **52 行**从 `◻` 升到 `◐`，依据是「**契约已冻结**」⇒ ⇒ **若主审认为 `◐` 必须同时要求「实现骨架已落地」**，则 `src/Form/*`、`src/Material/*`、`src/IO/*` 全为桩 ⇒ ⇒ 这 52 行应回落 `◻` ⇒ ⇒ **本件的 `◐` 口径是 §1.1 原文「契约已冻结（公共头有声明）**或**实现骨架已落地」**的**前半支** ⇒ ⇒ **主审如取后半支，本件 52 行全部回落**（合计仍 79 ✅）⇒ **这是本件最需要主审裁决的一点** |

---

## 11. 交稿自检

| 项 | 状态 |
|---|---|
| 写面唯一 | ✅ 只新建 `docs/DEFECTS/evidence/cov_refresh_s2.md`（隔离副本内）；主树**未**写入 |
| 未改正本 | ✅ `txt/XF/18_功能覆盖矩阵.md` **零改动**（`git status` 在隔离副本内只显示本文件为新增） |
| 未做 git 写操作 | ✅ `add`/`commit`/`restore`/`checkout`/`stash`/`clean`/`reset` **一律未执行**；补丁用 `git diff --no-index` 生成（不碰索引） |
| 七字段齐全 | ✅ 79 行**每行**均含：编号 / 旧符号 / 建议新符号 / 判据依据 / 断言锚是否存在（重指后真实标识符 + `file:line`）/ 证据出处 / 证据强度 ＋ **复算命令** |
| 单向性 | ✅ 升级 **52** · 不变 **27** · 需降级 **0** ⇒ **无降级** |
| 守恒自检 | ✅ 档位和 `0+2+52+21+4 = 79`（= 18+18+14+14+15）✅；方向和 `52+27+0 = 79` ✅；全表投影 `0+11+87+86+9 = 193` ✅ |
| 数字均实测 | ✅ 全部读数带**来源 · 范围口径 · 复算命令**（§9） |
| 判据③逐条对照 | ✅ 每行 ③ 列给出 `txt/XF/` 篇号 + 节号；⚠ **未查 `22 篇`**（U1） |
| `●` 三条硬标准 | ✅ 逐条对照 §0.6；**79 行无一可给 `●`**（H-S2-1） |
