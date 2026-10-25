# COV-PUBLIC-CONTRACT-GAPS —— 覆盖矩阵 F3/F4/F5 的 **13 行公共面缺口**实测 · `22 篇` 台账登记文本

> **本文件只出证据与「待登记文本」，不改正本。**
> `txt/XF/22_接口先行与头文件冻结计划.md`（下称「22 篇」）与 `txt/XF/18_功能覆盖矩阵.md`（下称「18 篇」）
> **由负责人统一落**；本件**未**修改任何 `txt/XF/**`、`include/**`、`src/**`、`tests/**`、`tools/**`、
> `docs/BACKLOG/queue.json`、`docs/DEFECTS/evidence/README.md`。
> **未** `git add` / `commit` / `push` / `restore` / `checkout` / `stash` / `clean` / `reset`。
> 唯一写操作：新建本文件（隔离副本内）+ 生成补丁。
>
> ⚠ **本件未给任何能力「补一个公共头声明」**（判据③）——那是**凭空立契约** ⇒ 公共面变更 ⇒ 须另立批 + 安静窗口。
> ⇒ **登记 ≠ 豁免**：登记进 22 篇**不等于**该能力被解决。

---

## 0. 必读声明

### 0.1 身份与范围

| 项 | 内容 |
|---|---|
| **队列项** | `COV-PUBLIC-CONTRACT-GAPS`（`status: ready` · `owns: docs/DEFECTS/evidence/cov_public_contract_gaps.md`） |
| **来源** | `COV-REFRESH-S2` 组员硬发现 ④（`docs/DEFECTS/evidence/cov_refresh_s2.md` §H-S2-7 · 13 行清单） |
| **本件范围** | 18 篇 表 B 的 **F3（载荷）· F4（约束）· F5（接触）** 三族中，被 H-S2-7 点名的 **13 行** |
| **判定对象** | **公共面（契约层）**：该能力**自身**在 `include/XF/**` 是否有**直接对应**的冻结声明 |
| **隔离副本** | `git worktree add /tmp/xf-gap/wt HEAD`（**主树零写入**；无任何 git 写操作） |
| **时点（基线）** | commit **`cfb82eb`** · 公共头 **69** 个 · `include/XF` 下 `.h` 合计 **19 122** 行 |
| **落笔复检** | 成稿时主树已前进到 **`e1b094a`** ⇒ ⇒ 实测 `include/XF/**` **0 个文件**变动、`18 篇` **0**、`22 篇` **0** ⇒ ⇒ **本件全部 `文件:行` 引用在 `e1b094a` 上仍成立**（逐 token 复检见 §1.3） |
| **交付形态** | ① 本证据件 ② `22 篇` 的**待登记条目文本 + 落点建议**（不改正本）③ 解锁路径（每行一条）④ 复算命令 |

### 0.2 本次**执行**的动作（如实登记）

- ✅ 在隔离副本内逐行 **grep 全仓公共头**（`include/XF/**` 全部 69 个头）确认 13 行能力**有无**声明
  —— **四轮量具校准**（见 §1.1），最终口径 = `grep -rniF`（**大小写不敏感** + **子串** + **不加词边界**）。
- ✅ 对 13 行逐行给出：**判定标准**（18 篇原文）· **能力自身**的公共头声明有无 · **同族线索**（只作线索、不作依据）· 证据 `文件:行` · 结论。
- ✅ 复核了 22 篇 §5.2 的**登记格式**（列头逐字照抄）与既有行的写法（只读 · **不改**）。
- ✅ 核对了 `PG-` 编号前缀在全仓的占用（实测 **0** ⇒ 拟用前缀无冲突）。

### 0.3 本次**未**执行的动作（遵守派工禁令）

- ❌ **未**修改 22 篇 / 18 篇（**正本**）；**未**改 `include/**`（**公共面**）；**未**改 `src/**` / `tests/**` / `tools/**`。
- ❌ **未**给任何能力补声明（判据③）；**未**改任何矩阵符号（符号改判权在负责人）。
- ❌ **未**做任何 git 写操作；补丁用 `git diff --no-index` 生成，**不碰索引**。
- ❌ **未**跑 `abi.py` / `depscan.py` / `plancheck.py`（本件**未动公共面** ⇒ ABI 快照零漂移是**恒等式**，无需实测）。

### 0.4 ★ 口径依据（判定标尺）

| 来源 | 原文 | 本件怎么用 |
|---|---|---|
| `18 篇 §1.1`（`txt/XF/18_功能覆盖矩阵.md:14`） | `◻` = **未开始**，门槛 = 「**无契约**或仅有意图」 | ⇒ **无该能力自身的公共头声明 ⇒ 只能判 `◻`** |
| `18 篇 §1.1`（`:15`） | `◐` = 契约已冻结（**公共头有声明**）**或**实现骨架已落地，但不可用于生产 | ⇒ 「**或**」⇒ **契约单独即可成立 `◐`** |
| 负责人裁定 **U5/U6**（队列项 `COV-REFRESH-S2` 的 notes） | 「`◐` 的依据必须是**该行能力自身**在公共头的**声明位置**（给 `文件:行`）⇒ ⇒ 「**同族变体**」只能作为**线索**，**不得**作为依据 ⇒ ⇒ **给不出 ⇒ 判 `◻`**」 | ⇒ 本件对每行分两栏写：**「能力自身声明」** 与 **「同族线索（不作依据）」** |
| 负责人裁定 **U10** | `◐` 的门槛是「**或**」⇒ 不得因「实现全是桩」把 `◐` 回落 `◻` | ⇒ 本件**只判契约层**，不因 `src/Form/*` 全是桩而改判 |

⇒ ⇒ **两类解锁路径不可混谈**（本件 §5 逐行分开写）：
**「立契约」** = 达成 `◐` 的必要条件（公共头须有的声明）；
**「补实现」** = 达成 `▲` 的必要条件（断言挂靠 + 主路径可用）。
⇒ ⇒ **这不是「实现不够」，是「契约没立」**（对无声明的 12 行成立）。

---

## 1. 复算口径（**先立量具，再下结论**）

### 1.1 ⚠ 两个**必须避开**的量具坑（本件实测踩过并修正）

| # | 坑 | 现象 | 修法 |
|---|---|---|---|
| **M1** | **大小写敏感** grep | `grep -r 'Periodic' include/XF/` → **0 命中**，但 `XF_SYM_PERIODIC`（全大写）**确实存在**（`include/XF/Field/Boundary.h:73`）⇒ ⇒ 「0 命中」是**量具假象** | 一律用 **`grep -rniF`**（`-i` 不可省） |
| **M2** | **词边界 `\b`** | `grep -rwiE 'Pressure' include/XF/` → **0 命中**，但 `XfLoad_AddPressure` **确实存在**（camelCase 前缀粘住 ⇒ `\b` 不成立） | 一律用**子串**匹配，**不加** `\b` |

⇒ ⇒ **H-S2-7 的 token 表若按上述任一口径执行，其「0 命中」结论不成立**（详见 §3）。
⇒ ⇒ **最终口径**：`grep -rniF '<token>' include/XF/`（`-i` + 子串 + 无 `\b`）。

### 1.2 基线数字（三件套：来源 · 范围口径 · 复算命令）

| 数字 | 来源 | 范围口径 | 复算命令 |
|---|---|---|---|
| **13** | `docs/DEFECTS/evidence/cov_refresh_s2.md` §H-S2-7（上游组员已定位） | `18 篇` 表 B 中 F3/F4/F5 三族的指定行 | `grep -nE '^\| (F3-08\|F3-09\|F3-11\|F3-12\|F3-14\|F4-08\|F4-10\|F4-11\|F4-12\|F5-09\|F5-10\|F5-14\|F5-15) \|' txt/XF/18_功能覆盖矩阵.md` |
| **69** | 本件实测（隔离副本 `cfb82eb`） | `include/XF/**` 下 `.h` 文件数 | `find include/XF -name '*.h' \| wc -l` |
| **19 122** | 本件实测 | `include/XF/**` 下全部 `.h` 的行数合计 | `cat $(find include/XF -name '*.h') \| wc -l` |
| **12 / 1** | 本件 §2 逐行结论 | 13 行中「能力自身无直接对应声明」/ 「前提被实测推翻」的行数 | 见 §2 复算命令 |

> ⚠ **本件不把「13」写成长期事实**：它是**审计快照**（钉在 `cfb82eb`）⇒ 随公共头演化会**过期**
> ⇒ ⇒ **22 篇 的登记文本里**必须带复算命令与口径**（§4.3 已带），否则下一个读者会把快照当现状。

### 1.3 落笔复检（成稿时的漂移核对 · **基线 `cfb82eb` → 主树当前 `e1b094a`**）

| 复检项 | 命令 | 实测结果 | 结论 |
|---|---|---|---|
| 公共头是否变动 | `git diff --name-only cfb82eb e1b094a -- include/XF/` | **0** 个文件 | ⇒ 本件的公共头 `文件:行` **全部仍成立** |
| 18 篇（正本）是否变动 | `git diff --name-only cfb82eb e1b094a -- txt/XF/18_功能覆盖矩阵.md` | **0** 个 | ⇒ 13 行的行号（`238/239/241/242/244/280/282/283/284/324/325/329/330`）**全部仍成立** |
| 22 篇（正本）是否变动 | `git diff --name-only cfb82eb e1b094a -- txt/XF/22_接口先行与头文件冻结计划.md` | **0** 个 | ⇒ §4.2 照抄的**登记格式**（列头与既有行写法）**仍是现状** |
| 30 个 token 命中数 | §2.1 的 (2) 命令，在 `e1b094a` 上重跑 | `Periodic`→**1** · `Cyclic`→**1** · `Accel`→**4** · `Cohesive`→**2** · **其余 26 个全部 0** | ⇒ 与 §2 逐行表的读数**逐项吻合**（无漂移） |

⇒ ⇒ **本件的读数在 `e1b094a` 上可复现。**
⚠ **但这仍是快照**：主树仍在前进 ⇒ **引用前先跑 §2.1 的复算命令**（公共头一变 ⇒ 行号即漂移）。

---

## 2. ★ 逐行实测表（13 行 · 判据①）

> **读法**：
> **「能力自身声明」** = 该行能力**自身**在公共头的冻结声明位置（裁定 U5/U6 的依据口径）。
> **「同族线索」** = 语义相邻但**不是**本行能力的声明 —— **只作线索，不作依据**（裁定 U5/U6）。
> **结论**列的 `◻`/`◐` 是**本件按 `18 篇 §1.1` 给出的建议**，**符号改判权在负责人**（本件**不改** 18 篇）。

| 行（`18 篇`） | 能力项 | 判定标准（18 篇原文摘要） | **能力自身**声明 | 同族线索（**不作依据**） | 结论 |
|---|---|---|---|---|---|
| **F3-08**<br>`18 篇:238` | 声压载荷 | 声压载荷驱动声固耦合，箱体响应 vs 解析本征频率（NV-07） | **无**<br>`Acoustic`→**0** · `Sonic`→**0** · 中文「声压」→**0** | `include/XF/Field/Boundary.h:68` `XF_BC_FARFIELD`（注记「供声学与 CFD 外边界」）· `include/XF/Solver/physics/Spectral.h:80-84` `XF_SPEC_MODAL/HARMONIC/TRANSIENT_R/RANDOM` | **`◻`** · 契约缺口 |
| **F3-09**<br>`18 篇:239` | 压差载荷 | 压差载荷在流固耦合下产生面力分布，法向合力 = Δp·A | **无**<br>`DeltaP`→**0** · `DiffPress`→**0** · `PressureDiff`→**0** · 中文「压差」「差压」→**0** | `include/XF/Form/Load.h:164` `XfLoad_AddPressure` —— **标量均压**（`press` 单值，`:165`） | **`◻`** · 契约缺口 |
| **F3-11**<br>`18 篇:241` | 时间历程载荷 | 阶跃响应 vs 冲激响应解析（模态叠加） | **载荷层无**<br>`TimeSeries`→**0** · `TimeHistory`→**0** · `Form/Load.h` 的 8 个 `XF_LOAD_*`（`:62-69`）**无**时间历程项 | ★ `include/XF/Solver/core/Analysis.h:96` `XF_RAMP_TABLE`（「用户表线性插值（**实测载荷历程**）」）· `:111` `rampTable` · `:112` `tablePairs` · `include/XF/Solver/physics/Spectral.h:83` `XF_SPEC_TRANSIENT_R`（「须给阻尼与时间历程」）· `include/XF/Solver/fatigue/CycleSpectrum.h:71` `XF_CYCLE_TIMEHIST` | **`◻`** · 契约缺口<br>（缺口**定位在载荷层承载**） |
| **F3-12**<br>`18 篇:242` | 入口质量流量 | 入口质量流量给定则出口流量差 ≤ 收敛判据（质量守恒） | **无**<br>`MassFlow`→**0** · `Inlet`→**0** · `Outlet`→**0** · 中文「质量流量」→**0** | `include/XF/Solver/physics/Fluid.h:230` `XfFluid_BuildCells` · `:271` `XfFluid_Solve` · `:289` `XfFluid_AskResidual`（**无 BC 入口**） | **`◻`** · 契约缺口 |
| **F3-14**<br>`18 篇:244` | 冲击载荷 | 冲击载荷：能量/动量守恒（单步 + 全程累积） | **无**<br>`Impact`→**0** · `Shock`→**0** · `Pulse`→**0** · 中文「冲击载荷」→**0** | `include/XF/Solver/core/Analysis.h:92` `XF_RAMP_STEP`（「冲击初值/预紧」）· `include/XF/Material/Plasticity.h:63` `XF_YIELD_JOHNSON_COOK`（「显式冲击」）· `include/XF/Solver/algo/Explicit.h:12`（「毫秒级钢件冲击的 dt…」） | **`◻`** · 契约缺口 |
| **F4-08**<br>`18 篇:280` | 胶接 | 胶接：失效前位移连续、失效后载荷-位移沿软化曲线 | **无**<br>`Bond`→**0** · `Adhesi`→**0** · 中文「胶接」→**0** · `Soften`→**1** 但唯一命中是 `include/XF/Material/Damage.h:81` `softening`（**材料损伤软化模量**，非胶接软化曲线） | `include/XF/Form/Constraint.h:77` `XF_CON_CONNECTOR`（「连接器（螺栓/焊缝/弹簧/铰接）」）—— **无失效/软化语义** | **`◻`** · 契约缺口 |
| **F4-10**<br>`18 篇:282` | 周期扇区约束 | 周期扇区模型与完整模型在同一载荷下解 `BITWISE` 一致（线性） | ★ **有**（前提被推翻）<br>`include/XF/Field/Boundary.h:73` `XF_SYM_PERIODIC`（周期 平移/旋转）· `:76` `XF_SYM_CYCLIC_AXIS`（轴循环 旋转机械）· `:156` `XfBoundary_Symmetry`（建 src→dst 自由度映射对）＋ 施加侧 `include/XF/Form/Constraint.h:74` `XF_CON_MPC_LINEAR` · `:151` `XfConstraint_AddLinearMpc` | `Sector`→**0** · 中文「扇区」→**0**（**无扇区语义命名**）<br>残余：`include/XF/Field/Boundary.h:145-153` 要求 src/dst **一一对应且等长**且映射**双射**（否则 `XF_BAD_PARAM`）⇒ 旋转扇区的节点对应一般**非双射** ⇒ **缺「周期对插值/投影权重」** | ★ **不满足 `◻` 门槛**<br>（按 U10/U5/U6：**有**该能力自身的声明位置 ⇒ `◐` 门槛可达）<br>⇒ **建议按「部分闭合」登记**（见 §4）<br>⚠ **符号改判交负责人** |
| **F4-11**<br>`18 篇:283` | 远程力 / 远程位移 | 远程力经刚性链传递，与直接施加在目标点解一致 | **无**<br>`Remote`→**0** · `Pilot`→**0** · 中文「远程」「参考节点」→**0** | `include/XF/Form/Constraint.h:75-76` `XF_CON_MPC_RIGID` / `XF_CON_MPC_RBE` · `:81-85` `XfRbeType`（RBE1/2/3）· `:167` `XfConstraint_AddRigidRegion` —— ★ 其 `@note`（`:207-208`）明写「**刚性域没有『参考坐标系』这个概念**」⇒ **无 pilot node 语义** | **`◻`** · 契约缺口<br>（缺口 = **参考节点语义**） |
| **F4-12**<br>`18 篇:284` | 加速度计 | 加速度计：约束自由度的加速度等于测点加速度 | **无**<br>`Sensor`→**0** · 中文「加速度计」「传感器」→**0** · `Accel`→**4** 但全为 `include/XF/Solver/algo/Transient.h:82-83` Newmark β/γ 参数 ＋ `include/XF/Form/Load.h:203,212` `AddInertia` 的 `accel` 入参（**均非传感器**） | 无 | **`◻`** · 契约缺口 |
| **F5-09**<br>`18 篇:324` | 磨损 | 磨损：累积滑移→体积损失线性关系（Archard 解析） | **无**<br>`Wear`→**0** · `Archard`→**0** · 中文「磨损」→**0** | 无（`Material/Damage.h` 的损伤演化 **≠** 磨损） | **`◻`** · 契约缺口<br>⚠ **落点本身待裁定**（接触历史 vs 材料本构） |
| **F5-10**<br>`18 篇:325` | 热接触 | 热接触：接触热阻与并联/串联热阻解析值一致 | **无**<br>`ThermalContact`→**0** · `ContactThermal`→**0** · 中文「热接触」「接触热阻」→**0** · `Form/Contact.h` 内 `Thermal`/`Heat`/`Conduct`/`Resist` **各 0** | `include/XF/Form/Load.h:65` `XF_LOAD_THERMAL` ＋ `:180` `XfLoad_AddThermal`（**载荷侧**）· `include/XF/Material/MaterialModel.h:89` `XF_MATL_THERMAL`（**材料侧**） | **`◻`** · 契约缺口<br>（缺口 = **接触侧**热耦合） |
| **F5-14**<br>`18 篇:329` | 黏结-分离接触 | 黏结-分离：界面牵引-分离曲线、失效后载荷归零 | **接触层无**<br>`Form/Contact.h` 内 `Cohesive`/`Separation`/`Traction` **各 0** · 中文「黏结」→**0** | ★ 材料层**有**：`include/XF/Material/Damage.h:63` `XF_DAMAGE_COHESIVE`（「内聚面损伤（牵引-分离 law）」）· `:72` `XF_DAMAGE_DRIVE_TRACTION`（「界面牵引」）· `:82` `fractureEn` | **`◻`** · 契约缺口<br>（缺口 = **接触层承载**） |
| **F5-15**<br>`18 篇:330` | 摩擦生热 | 摩擦生热：热流 = 摩擦功率（解析对账，≤1e-10 相对） | **无**<br>`FrictionHeat`→**0** · `HeatGen`→**0** · 中文「摩擦生热」「生热」→**0** · `Form/Contact.h` 内无任何热字段 | `include/XF/Form/Contact.h:94-101` `XfFrictionKind`（6 种摩擦**模型**）· `:118` `XfContactOpts.friction` —— **只给模型，不给发热** | **`◻`** · 契约缺口 |

### 2.1 逐行复算命令（每行一条 · 判据⑤）

```bash
# 工作目录 = 隔离副本根（或主树，公共头一致）
cd /tmp/xf-gap/wt

# (1) 定位 13 行在 18 篇的当前行号（行号会漂移 ⇒ 权威解析器是本命令）
grep -nE '^\| (F3-08|F3-09|F3-11|F3-12|F3-14|F4-08|F4-10|F4-11|F4-12|F5-09|F5-10|F5-14|F5-15) \|' \
     txt/XF/18_功能覆盖矩阵.md

# (2) 英文 token 逐个复算（★ -i 不可省 · 子串 · 不加 \b）
for t in Acoustic Sonic DeltaP DiffPress PressureDiff TimeSeries TimeHistory \
         MassFlow Inlet Outlet Impact Shock Pulse Bond Adhesi \
         Periodic Sector Cyclic Remote Pilot Accel Sensor \
         Wear Archard ThermalContact ContactThermal Cohesive FrictionHeat HeatGen; do
  printf '%-18s %s\n' "$t" "$(grep -rniF "$t" include/XF/ | wc -l)"
done

# (3) 中文能力名复算（中文无大小写）
for t in 声压 压差 差压 时间历程 质量流量 冲击载荷 胶接 扇区 远程 参考节点 加速度计 传感器 \
         磨损 热接触 接触热阻 黏结 摩擦生热 生热; do
  printf '%-12s %s\n' "$t" "$(grep -rnF "$t" include/XF/ | wc -l)"
done

# (4) F3-11 的三处「时间历程」载体（界定缺口位置）
grep -rniF '时间历程' include/XF/ ; grep -rniE 'ramp_table|rampTable|XF_RAMP_TABLE' include/XF/

# (5) F4-10 的声明链（★ 推翻 H-S2-7 前提的那一条）
grep -nE 'XF_SYM_|XfBoundary_Symmetry' include/XF/Field/Boundary.h
grep -nE 'XF_CON_MPC_LINEAR|XfConstraint_AddLinearMpc' include/XF/Form/Constraint.h

# (6) F5-10 / F5-14 / F5-15 的「接触侧为空」实测
for t in Thermal Heat Conduct Resist Cohesive Separation Traction Wear; do
  printf 'Contact.h %-12s %s\n' "$t" "$(grep -rniw "$t" include/XF/Form/Contact.h | wc -l)"
done

# (7) 基线三件套
git rev-parse --short HEAD                    # cfb82eb
find include/XF -name '*.h' | wc -l            # 69
cat $(find include/XF -name '*.h') | wc -l      # 19122
```

---

## 3. ★ 结论修正：**2 处与 H-S2-7 的前提不符**（先怀疑量具 ⇒ 再怀疑被测物）

| # | H-S2-7 的记法 | 本件实测 | 影响 |
|---|---|---|---|
| **C1** | F4-10「`Periodic` → 0」⇒ 无声明 | ★ **不成立**：`include/XF/Field/Boundary.h:73` `XF_SYM_PERIODIC`、`:76` `XF_SYM_CYCLIC_AXIS`、`:156` `XfBoundary_Symmetry` ＋ 施加侧 `include/XF/Form/Constraint.h:74` `XF_CON_MPC_LINEAR` / `:151` `XfConstraint_AddLinearMpc` **均在位** ⇒ 该行**有**能力自身的声明位置 ⇒ 按 `18 篇 §1.1` + 裁定 U10/U5/U6，**不满足 `◻` 门槛** | ⇒ F4-10 **不该按「无声明」登记** ⇒ 建议改按「**部分闭合**」登记（残余：扇区语义命名 + 周期对插值权重）⇒ ⇒ **F4-10 的矩阵符号可能应为 `◐`**（**改判权在负责人**，本件不改） |
| **C2** | F3-11「`Series`/`TimeH` → 0」⇒ 无声明 | **token 层面成立**，但**遗漏了编排层的历程载体**：`include/XF/Solver/core/Analysis.h:96` `XF_RAMP_TABLE`（「用户表线性插值（**实测载荷历程**）」）＋ `:111` `rampTable` ＋ `:112` `tablePairs`；`:18` 明写「**用户自定义历程要走表格（`XF_RAMP_TABLE`）而不是回调**」；`:24` 明写「**ramp 因子由编排期求值后传入载荷层**：载荷层不认识步、不认识 ramp，只认识标量因子」 | ⇒ 缺口**定位在载荷层承载**，**不是**「全仓无历程概念」⇒ ⇒ 台账条目**必须注明同族载体**，否则下一个读者会从零开始（**比缺一条待办更有害**，XK R241 教训） |

⇒ ⇒ **根因**：两处都源于**量具口径**（大小写敏感 / 只查载荷层不查编排层）⇒ ⇒ **凡「无声明」类结论，一律须用 §1.1 的双修正口径复算。**

---

## 4. 登记到 `22 篇` 的**待登记条目文本**（判据② · **只出文本与落点建议**）

### 4.1 落点建议

| 方案 | 落点 | 优点 | 代价 | 建议 |
|---|---|---|---|---|
| **甲（本件推荐）** | **新增 `22 篇 §5.3`**「契约缺口台账 · 覆盖矩阵公共面缺口（审计快照）」，**表格格式照抄 §5.2** | ① §5.2 标题是「**阻断级**缺口」且其 14 行全为 P0 —— 本 13 行绝大多数是 P1/P2，混入会**改变该表的语义**；② §5.2 的 状态列统一钉在「2026-10-22 实测」，本批是**新的一批审计快照**，另起一节可各自标注时点 | 多一节标题 | ★ **推荐甲** |
| 乙 | 直接追加进 `22 篇 §5.2` | 不增节 | ① 混入 P1/P2 会**稀释**「阻断级」语义；② §5.2 的编号空间 `B-nn` **已登记编号冲突**（22 篇 `:300-314`）⇒ 再加 12 行会**加深冲突** | 不推荐 |

⚠ **编号前缀**：22 篇现用 `A-1nn`（§5.1）· `B-nn`（§3.2.1 与 §5.2，**两处语义不同，冲突已登记未裁决**）⇒ ⇒
本件拟用 **`PG-nn`**（Public Gap）⇒ **实测全仓 `PG-` 占用 = 0**（`grep -rn --include=*.md --include=*.json -oE '\bPG-[0-9]+' . | wc -l`）⇒ **无冲突**。
⇒ ★ **编号本身仍属负责人裁定**（22 篇 `:312-314` 已立「未登记的缺口……是否补登为新条目，留待负责人裁定」的先例）。

### 4.2 建议新增 `22 篇 §5.3` 的**表格全文**（可直接粘贴）

> 列头**逐字照抄** §5.2（`22 篇:270`）；状态列的时点标注按本批实测日填。

```markdown
### 5.3 契约缺口台账 · 覆盖矩阵公共面缺口（**审计快照 · 2026-10-24 实测**）

> **本节是审计快照，不是永久事实**：下列条目的判定对象是**公共面（契约层）** ——
> 该能力**自身**在 `include/XF/**` 有无**直接对应**的冻结声明。
> 判定口径见 `18 篇 §1.1`（`◻` = 无契约或仅有意图）与负责人裁定 U5/U6
> （「同族变体」只能作**线索**，不得作依据）。
> ⚠ **登记 ≠ 豁免**：登记在此**不表示**该能力已被解决 ⇒ 每条都写明**解锁路径**。
> ⚠ **本节随公共头演化会过期** ⇒ 复算命令见文末；**行数/条数以实测为准**，不得当长期事实引用。

| 编号 | 缺口 | 阻塞对象 | 待处置 | 现状状态（2026-10-24 实测） | 闭合证据（文件:行） |
|---|---|---|---|---|---|
| **PG-01** | 无**声压载荷**入口（声固耦合的激励侧无契约） | F3 声固耦合载荷；`18 篇:238` F3-08 | 立契约：`Form/Load.h` 追加声压载荷种类与幅值/相位/频率入参；补实现：载荷层 + 声固耦合批 | ❌ **未闭合** | `grep -rniF 'Acoustic' include/XF/` → **0**；`Sonic` → **0**；中文「声压」→ **0** ⇒ 公共面无对应物（同族线索：`Field/Boundary.h:68` `XF_BC_FARFIELD`；`Solver/physics/Spectral.h:80-84` 模态/谐响应/瞬态响应） |
| **PG-02** | 无**压差载荷**入口（`XfLoad_AddPressure` 是**标量均压** ⇒ 无法表达面压差） | F3 流固耦合载荷；`18 篇:239` F3-09 | 立契约：`Form/Load.h` 追加压差/分布压强入口（**只追加**，不得改已冻结的 `XfLoad_AddPressure` 签名）；补实现：载荷层 | ❌ **未闭合** | `grep -rniF 'DeltaP' / 'DiffPress' / 'PressureDiff' include/XF/` → 各 **0**；中文「压差」「差压」→ **0**；现存 `include/XF/Form/Load.h:164` `XfLoad_AddPressure`（`press` 为**单值**） |
| **PG-03** | **载荷层**无**时间历程载荷**入口（编排层已有历程载体 ⇒ 缺口在承载侧） | F3 瞬态载荷；`18 篇:241` F3-11 | 立契约：`Form/Load.h` 追加时间历程载荷种类与 (τ,f) 对表入参，**须与 `XF_RAMP_TABLE` 的 (τ,λ) 表语义对齐、不得重复定义**；补实现：载荷层 + L8 编排下传 | ❌ **未闭合** | `grep -rniF 'TimeSeries' / 'TimeHistory' include/XF/` → 各 **0**；`Form/Load.h:62-69` 的 8 个 `XF_LOAD_*` 无时间历程项；★ 同族载体：`include/XF/Solver/core/Analysis.h:96` `XF_RAMP_TABLE` + `:111` `rampTable` + `:112` `tablePairs`（`:18` 「用户自定义历程要走表格」；`:24` 「ramp 因子由编排期求值后传入载荷层」） |
| **PG-04** | 无**入口质量流量**（及出口流量）边界条件入口 | F3 CFD 质量守恒；`18 篇:242` F3-12 | 立契约：`Solver/physics/Fluid.h` 追加入口/出口边界与质量流量给定（BC 类别枚举**末尾追加**）；补实现：流体层 | ❌ **未闭合** | `grep -rniF 'MassFlow' / 'Inlet' / 'Outlet' include/XF/` → 各 **0**；中文「质量流量」→ **0**；`include/XF/Solver/physics/Fluid.h:230/271/289` 三个入口**均非 BC 入口** |
| **PG-05** | 无**冲击载荷**入口（载荷波形面 + 显式初值/接触穿透判据入口） | F3 显式冲击；`18 篇:244` F3-14 | 立契约：冲击波形面（**可与 PG-03 合批**）+ `Solver/algo/Explicit.h` 的冲击初值与穿透判据入口；补实现：载荷层 + 显式层 | ❌ **未闭合** | `grep -rniF 'Impact' / 'Shock' / 'Pulse' include/XF/` → 各 **0**；中文「冲击载荷」→ **0**；同族线索：`Analysis.h:92` `XF_RAMP_STEP`、`Material/Plasticity.h:63` `XF_YIELD_JOHNSON_COOK`、`Solver/algo/Explicit.h:12` |
| **PG-06** | 无**胶接（失效 + 软化）**约束入口 | F4 胶接；`18 篇:280` F4-08 | 立契约：`Form/Constraint.h` 追加胶接种类与「失效前连续 / 失效后沿软化曲线」参数位；补实现：约束层 | ❌ **未闭合** | `grep -rniF 'Bond' / 'Adhesi' include/XF/` → 各 **0**；中文「胶接」→ **0**；`Soften` 唯一命中 `include/XF/Material/Damage.h:81` `softening` = **材料损伤软化模量**（≠ 胶接软化曲线，不得挪用） |
| **PG-07** | **周期扇区约束**的扇区语义与**周期对插值权重**未闭合（周期性/轴循环的**变换描述与施加已在位**） | F4 周期扇区；`18 篇:282` F4-10 | 立契约：扇区语义命名 + 旋转扇区非双射对应的**插值/投影权重**入口（`XfBoundary_Symmetry` 现要求 src/dst 一一对应且映射双射）；补实现：边界/约束层 | ⚠️ **部分闭合** | ✅ 变换描述：`include/XF/Field/Boundary.h:73` `XF_SYM_PERIODIC` · `:76` `XF_SYM_CYCLIC_AXIS` · `:156` `XfBoundary_Symmetry`（`:155` 注「只建立变换描述，实际施加经 `Form/Constraint.h` 的 MPC 族」）· 施加：`include/XF/Form/Constraint.h:74` `XF_CON_MPC_LINEAR` + `:151` `XfConstraint_AddLinearMpc`；❌ `Sector` → **0**、中文「扇区」→ **0**（无扇区语义命名）· ❌ `Field/Boundary.h:145-153` 要求一一对应且映射双射（旋转扇区一般非双射） |
| **PG-08** | 无**远程力 / 远程位移**入口（刚性域**无参考节点语义**） | F4 远程加载；`18 篇:283` F4-11 | 立契约：参考节点（pilot node）+ 远程力/远程位移的**另立**入口（**不得**就地改 `XfConstraint_AddRigidRegion` 的半冻结 `@note`）；补实现：约束层 | ❌ **未闭合** | `grep -rniF 'Remote' / 'Pilot' include/XF/` → 各 **0**；中文「远程」「参考节点」→ **0**；★ `include/XF/Form/Constraint.h:207-208` 明写「刚性域没有『参考坐标系』这个概念」⇒ 缺的正是参考节点语义；同族线索：`Constraint.h:75-76` `XF_CON_MPC_RIGID`/`XF_CON_MPC_RBE` + `:81-85` `XfRbeType` |
| **PG-09** | 无**加速度计 / 传感器**入口 | F4 加速度计；`18 篇:284` F4-12 | 立契约：传感器作为**约束对象**的入口（种类枚举末尾追加 + 测点/方向参数位）；补实现：约束层 + 求解层 | ❌ **未闭合** | `grep -rniF 'Sensor' include/XF/` → **0**；中文「加速度计」「传感器」→ **0**；`Accel` 的 4 处命中全为 `Solver/algo/Transient.h:82-83` NewMark β/γ 参数与 `Form/Load.h:203,212` `AddInertia` 的 `accel` 入参（**均非传感器**） |
| **PG-10** | 无**磨损**入口（累积滑移→体积损失） | F5 磨损；`18 篇:324` F5-09 | 立契约：磨损模型的承载位置（**落点待裁定**：接触历史 vs 材料本构）+ 参数位；补实现：按裁定落点 | ❌ **未闭合** | `grep -rniF 'Wear' / 'Archard' include/XF/` → 各 **0**；中文「磨损」→ **0**；`Material/Damage.h` 的损伤演化 **≠** 磨损 |
| **PG-11** | 无**热接触**（接触热阻 / 导热）通道 | F5 热接触；`18 篇:325` F5-10 | 立契约：`Form/Contact.h` 的接触对追加导热/热阻参数位 + 接触热流通道；补实现：接触层 + 热耦合批 | ❌ **未闭合** | `grep -rniF 'ThermalContact' / 'ContactThermal' include/XF/` → 各 **0**；中文「热接触」「接触热阻」→ **0**；`include/XF/Form/Contact.h` 内 `Thermal`/`Heat`/`Conduct`/`Resist` **各 0**；同族线索：`Form/Load.h:65` `XF_LOAD_THERMAL` + `:180` `XfLoad_AddThermal`（**载荷侧**）、`Material/MaterialModel.h:89` `XF_MATL_THERMAL`（**材料侧**） |
| **PG-12** | **接触层**无**黏结-分离**行为入口（材料层牵引-分离 law 已在位） | F5 黏结-分离接触；`18 篇:329` F5-14 | 立契约：`Form/Contact.h` 追加内聚/黏结-分离的接触侧行为（未失效⇒连续 / 失效⇒载荷归零）；补实现：接触层 | ❌ **未闭合** | `include/XF/Form/Contact.h` 内 `Cohesive`/`Separation`/`Traction` **各 0**；中文「黏结」→ **0**；★ 同族载体：`include/XF/Material/Damage.h:63` `XF_DAMAGE_COHESIVE`（牵引-分离 law）· `:72` `XF_DAMAGE_DRIVE_TRACTION` · `:82` `fractureEn` ⇒ 缺口在**接触层承载** |
| **PG-13** | 无**摩擦生热**（摩擦功率→热流）耦合通道 | F5 摩擦生热；`18 篇:330` F5-15 | 立契约：`Form/Contact.h` 追加「摩擦功率→热流」通道（`XfContactOpts` **末尾追加**字段 + 热流出参）；补实现：接触层 + 热耦合批 | ❌ **未闭合** | `grep -rniF 'FrictionHeat' / 'HeatGen' include/XF/` → 各 **0**；中文「摩擦生热」「生热」→ **0**；`include/XF/Form/Contact.h:94-101` `XfFrictionKind` 只给**摩擦模型**、`:118` `XfContactOpts.friction` 无热字段 |
```

### 4.3 建议随 §5.3 附的**注记**（可直接粘贴）

```markdown
> **⚠ 本节的三个读法约定（写定于 2026-10-24 登记批）**
>
> ① **判定对象 = 契约层**：本节是**公共面缺口**台账 ⇒ 「已闭合」= **冻结头里已存在该能力自身的
>    声明** ⇒ **不等于该能力已有真实实现**（实现是桩还是真实现，逐条写进「闭合证据」列）。
> ② **判定用词只有三个**：已闭合 / 部分闭合 / 未闭合 ⇒ **部分闭合 = 该条含多个子项、部分已闭合、
>    部分仍开放**（逐子项写明，**不得整体含糊**）。
> ③ **「同族变体」只能作线索、不得作依据**（裁定 U5/U6）：例如 PG-12 的 `XF_DAMAGE_COHESIVE`
>    是**材料层**的牵引-分离 law，**不是**接触层的黏结-分离行为 ⇒ 它**不构成** F5-14 的契约闭合。
>
> **⚠ 复算命令（随公共头演化会过期 ⇒ 以实测为准）**
>
> ```bash
> cd <XF 仓库根>
> for t in Acoustic Sonic DeltaP DiffPress PressureDiff TimeSeries TimeHistory \
>          MassFlow Inlet Outlet Impact Shock Pulse Bond Adhesi \
>          Periodic Sector Cyclic Remote Pilot Accel Sensor \
>          Wear Archard ThermalContact ContactThermal Cohesive FrictionHeat HeatGen; do
>   printf '%-18s %s\n' "$t" "$(grep -rniF "$t" include/XF/ | wc -l)"
> done
> ```
> ⇒ ★ **`-i` 不可省**（全大写枚举如 `XF_SYM_PERIODIC` 在大小写敏感口径下会被漏掉）
> ⇒ ★ **不加词边界 `\b`**（camelCase 如 `XfLoad_AddPressure` 会被漏掉）。
> ⇒ **条数不是长期事实**：公共头一变，本节即过期 ⇒ 引用前先复算。
>
> **⚠ 待负责人裁定（本节登记不预断）**
> ① **PG-07（F4-10）的矩阵符号**：实测该行**有**能力自身的声明位置 ⇒ 按 `18 篇 §1.1` 门槛
>    **不满足 `◻`** ⇒ 是否改判 `◐` **由负责人裁定**（本节不改符号）。
> ② **PG-10（磨损）的落点**：接触历史 vs 材料本构 —— 落点不同则契约所在的头不同。
> ③ **`PG-nn` 编号空间**：本节用 `PG-` 以避开 §3.2.1 与 §5.2 之间**已登记未裁决**的 `B-nn` 冲突。
```

---

## 5. 解锁路径（判据④ · **每行一条** · 两类路径**分列、不混谈**）

> **「立契约」= 达成 `◐` 的必要条件**（公共头须有的声明；**只追加**，不改已冻结签名）。
> **「补实现」= 达成 `▲` 的必要条件**（真实实现 + 断言挂靠 + 主路径可用）。
> ⚠ **两类不可混谈**：无声明 ⇒ 先立契约（**另立批 + 安静窗口**）⇒ 再实现 ⇒ 才给 `◐`。
> ⚠ **本件不预断落点的地方已标「待裁定」**（只出现在 PG-10）。

| 行 | **立契约**（→ `◐`）：需要哪条公共头声明 | **补实现**（→ `▲`）：哪批实现 + 断言面 |
|---|---|---|
| **F3-08** | `Form/Load.h`：`XfLoadKind` **末尾追加**声压载荷项 + 承载「幅值 / 相位 / 频率」的入口；声固耦合侧在 `Solver/physics/Spectral.h` 或 `Coupled.h` 增激励入口 | 载荷层（`src/Form/Load/` 现仅 `Stub.cpp`）+ 声固耦合批；断言面 = 箱体响应 vs 解析本征频率（`18 篇:238` 的 NV-07） |
| **F3-09** | `Form/Load.h`：**只追加**「压差 / 分布压强」入口（面级压强场或两侧面配对）+ `XfLoadKind` 末尾追加项；⚠ **不得**改 `XfLoad_AddPressure` 已冻结签名 | 载荷层 + 流固耦合批；断言面 = 法向合力 = Δp·A（`18 篇:239`） |
| **F3-11** | `Form/Load.h`：`XfLoadKind` 末尾追加时间历程项 + **(τ,f) 对表**入参；⚠ **须与 `Solver/core/Analysis.h:96` `XF_RAMP_TABLE` 的 (τ,λ) 表语义对齐、不得重复定义**（编排层已有载体 ⇒ 别造第二套） | 载荷层 + L8 编排（`Analysis` 求值后下传）+ `src/Solver/`；断言面 = 阶跃响应 vs 冲激响应解析（模态叠加，`18 篇:241`） |
| **F3-12** | `Solver/physics/Fluid.h`：追加入口/出口边界与**质量流量给定**（BC 类别枚举末尾追加 + `XfFvConfig` 字段位）；与 `Field/Boundary.h` 的 `XF_BC_*` 的分界待裁定 | 流体层（`src/Solver/Fluid/`）；断言面 = 出口流量差 ≤ 收敛判据（质量守恒，`18 篇:242` · 16 篇 §4.3） |
| **F3-14** | 冲击**波形面**（**建议与 F3-11 合批**，同一套历程语义）+ `Solver/algo/Explicit.h` 补「最小可用 dt 反推附加质量」「显式接触穿透判据」的入口（散文 `Explicit.h:12-24` 已承诺，**无入口**） | 载荷层 + 显式层（`src/Solver/Explicit/`）；断言面 = 能量/动量守恒（单步 + 全程累积，`18 篇:244`） |
| **F4-08** | `Form/Constraint.h`：`XfConstraintKind` **末尾追加**胶接项 + 「失效前连续 / 失效后沿软化曲线」参数位；⚠ **不得挪用** `Material/Damage.h:81` `softening`（材料损伤软化模量）⇒ 若复用须在头注写明区别 | 约束层（`src/Form/Constraint/` 现仅 `Stub.cpp`）；断言面 = 失效前后位移连续 + 软化曲线（`18 篇:280`） |
| **F4-10** | ★ **残余两项**：① 「扇区」语义命名（枚举/入口语义，当前 `Sector`=0）；② 旋转扇区**非双射**节点对应的**插值/投影权重**入口（现 `XfBoundary_Symmetry` 要求一一对应且双射，`Field/Boundary.h:145-153`） | 边界/约束层；断言面 = 扇区模型与完整模型 **BITWISE** 一致（线性，`18 篇:282`）⇒ ★ 该断言**同时**验证插值权重与施加路径 |
| **F4-11** | `Form/Constraint.h`：**另立**「参考节点（pilot node）+ 远程力 / 远程位移」入口与种类项；⚠ **不得**就地改 `XfConstraint_AddRigidRegion` 的半冻结 `@note`（`Constraint.h:207-208` 已把「无参考坐标系」写成契约性文字） | 约束层；断言面 = 远程力经刚性链传递与直接施加解一致（`18 篇:283`） |
| **F4-12** | `Form/Constraint.h`（或 `Solver/` 侧测量通道）：传感器作为**约束对象**的入口（种类枚举末尾追加 + 测点/方向参数位）；⚠ **不得**复用 `Solver/algo/Transient.h:82-83` 的 Newmark β/γ（那是时间积分参数） | 约束层 + 求解层；断言面 = 约束自由度加速度 = 测点加速度（`18 篇:284`） |
| **F5-09** | ⚠ **落点待负责人裁定**（接触历史 vs 材料本构）⇒ 裁定后再定「哪个头加哪条声明」；参数位至少含滑移累积量与磨损系数（Archard 线性） | 按裁定落点（`src/Form/Contact/` 或 `src/Material/`）；断言面 = 累积滑移→体积损失线性（Archard 解析，`18 篇:324`） |
| **F5-10** | `Form/Contact.h`：接触对追加**导热 / 接触热阻**参数位 + 接触热流通道；⚠ **不得**把 `Form/Load.h:65` `XF_LOAD_THERMAL` / `:180` `XfLoad_AddThermal`（**载荷侧**）或 `Material/MaterialModel.h:89` `XF_MATL_THERMAL`（**材料侧**）当接触热阻的契约 | 接触层 + 热耦合批（`src/Form/Contact/` + `src/Solver/Heat/`）；断言面 = 接触热阻与并联/串联解析一致（`18 篇:325`） |
| **F5-14** | `Form/Contact.h`：追加**接触侧**内聚/黏结-分离行为（未失效⇒位移连续 / 失效⇒载荷归零）；★ 材料层 law 已在位（`Material/Damage.h:63/72/82`）⇒ **只**补接触侧承载 | 接触层；断言面 = 界面牵引-分离曲线 + 失效后载荷归零（`18 篇:329`） |
| **F5-15** | `Form/Contact.h`：`XfContactOpts` **末尾追加**「摩擦功率→热流」字段 + 热流出参；★ `XfFrictionKind`（`:94-101`）只给**摩擦模型**，**无发热语义** ⇒ 不可复用 | 接触层 + 热耦合批；断言面 = 热流 = 摩擦功率（解析对账 ≤1e-10 相对，`18 篇:330`） |

---

## 6. 本件的局限与过期风险

1. ⚠ **13 行是审计快照**（钉在 `cfb82eb`）⇒ 随公共头演化**会过期** ⇒ ⇒ **本件与 22 篇 登记文本都带复算命令**
   ⇒ **不得**把「13」当长期事实引用（AGENTS.md §7.16「规模型数字必须自带三件套」）。
   ⇒ ★ **落笔复检已实测**（§1.3）：`cfb82eb → e1b094a` 之间公共头 / 18 篇 / 22 篇 **均 0 变动** ⇒ 读数仍成立；
   **但主树仍在前进** ⇒ **引用前必须复算**（行号会漂移）。
2. ⚠ **本件只判契约层** ⇒ 不含实现现状的复核 ⇒ `src/Form/*` 的桩状态**未**逐条复算（只作解锁路径的落点参考）。
3. ⚠ **本件未跑消毒器构建**（未实测）⇒ 本件**不含任何运行期结论**（纯静态 grep）。
4. ⚠ **符号改判权在负责人**：§2 的 `◻`/`◐` 结论是**建议**，本件**未**改 18 篇任何一行。
5. ⚠ **PG-07（F4-10）的「残余缺口二」（旋转扇区非双射对应需插值权重）是本件基于契约文本的推断**
   ⇒ **未**实测任何旋转扇区模型 ⇒ 建议负责人复核后再定登记措辞。
6. ⚠ **22 篇 的落点与编号由负责人裁定**：本件只给「甲/乙」两方案与推荐，不代替裁定。
