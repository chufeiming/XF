# 批 C-2 取证报告 + 公共面冻结草案（`FATIGUE-RESULT-STRUCT`）

> **交付性质**：**只读取证 + 草案**。本文件**不实现任何东西、不改任何既有文件**。
> 公共面**定案权**在项目负责人；本文件第 3 节的一切字段/枚举/码处置**均标「建议」**。
>
> **派工来源**：`docs/BACKLOG/queue.json:5578-5599`（`FATIGUE-RESULT-STRUCT-DESIGN` · 裁定 181 派工 ·
> 状态 `in-flight` · owner `worker-fatigue-result-design`）。
> **本批的正本兄弟项**：`docs/BACKLOG/queue.json:5209-5234`（`FATIGUE-RESULT-STRUCT` · 实现项 · `owns` 含
> `include/XF/Solver/Fatigue.h` 与 `docs/ABI/XF_0.2.0-abi.txt`）。

---

## 0. 取证基准、锚点与行号口径

| 项 | 值 | 复核命令 |
|---|---|---|
| 仓库 HEAD | `7146f3a2b504ea9ce66d6245f8f65dbdc1c0f7f0`（2026-10-22 01:09:56） | `git rev-parse HEAD` |
| 分支 | `master` | `git branch --show-current` |
| ABI 基线（实测） | **2641 行 / 2179 条 ABI 条目**（`FL` 1242 / `EN` 487 / `FN` 450） | `python3 tools/abi.py --check --root .` → `abi: 快照一致（版本 0.2.0，2641 行 / 2179 条条目）` |

**行号口径（两类，必须分开看）**：

| 文件 | 相对 HEAD 是否已提交 | 行号含义 | md5 |
|---|---|---|---|
| `txt/XF/14_疲劳与寿命设计.md` | **已提交**（`git status` 无该文件） | **稳定**，以 HEAD 为准 | `2ff445e5a7e5f72bd6b02cc0cbd5df8a` |
| `include/XF/Solver/Fatigue.h` | **未提交**（` M`） | **工作区状态**，会漂移 | `8857d879624b192f804547f19049a680` |
| `include/XF/Core/Status.h` | 未提交（` M`） | 工作区状态 | — |
| `include/XF/Post/Result.h` | 未提交（` M`） | 工作区状态 | — |
| `docs/DEFECTS/D-10-dense-rulings.md` | 未提交（` M`） | 工作区状态 | — |
| `docs/BACKLOG/queue.json` | 未提交（` M`） | 工作区状态 | — |

⚠ **队列备注已预告漂移**（`queue.json:5598`）：「`include/XF/Post/Result.h` 与 `include/XF/Solver/Fatigue.h`
**正被阶段 2 迁移组员改动** ⇒ 本项**只读**这两个文件。」
⇒ **本报告对这两个文件的引用一律附「逐字原文」**，行号仅作定位辅助 ⇒ **按内容可复核**。

⚠ **本报告对「既有取证文档的行号」做了独立复核，发现它们已过期**（详见 §8.3）—— 这是本报告与
`fatigue_family_ruling_candidates.md` / `fatigue_family_wiring.md` 的**不一致处**，请以本报告的行号为准。

---

## 1. 结论摘要

### F1 — 三档修正寿命：正本有明文，公共面**只有一组寿命槽位**

- 正本原文（`txt/XF/14_疲劳与寿命设计.md:140`，§3.2 裁定表第 3 行）：

  > `| 3 | **输出时同时给出三种修正下的寿命** | 保守性选择的成本极低（一次求逆），信息量极高 |`

- 同源强化（`14_疲劳与寿命设计.md:1245`，ADR-3）：

  > `| ADR-3 | Goodman 默认，但**三种平均应力修正同时输出** | 否决单一选择：保守性差异可达 3 倍，而计算成本近零（`§3.2`） |`

- 性能口径（`14_疲劳与寿命设计.md:1219`，§16.1 目标表）：

  > `| Goodman/Gerber/Soderberg 三解同时计算 | 额外开销 ≤ 10% | `TBD` | 同上 |`

- 公共面现状（`include/XF/Solver/Fatigue.h:139-140`）：

  ```c
      double   lifeMin;       ///< 最小寿命（循环数；模型内最小值）
      double   lifeAtMax;     ///< 最大位置寿命（循环数）
  ```

  ⇒ **全结构体只有一组「寿命」槽位**（模型内最小 / 最大位置），**没有按修正种类分槽**。
- **差距**：三档（Goodman / Gerber / Soderberg）**一个都没有槽位**。
- **是否需改公共面**：**是**。⇒ **是 ABI 变更**（新增字段 ⇒ `FL` 新增条目）。
- ⚠ 裁定 139 已把本项登记为「**批 C 同批扩结构**」（`docs/DEFECTS/evidence/fatigue_family_ruling.md:124`）。

### F2 — 保守性标记：正本要的是**一张「表」**（含寿命区间），不是一串布尔

- 正本原文（`14_疲劳与寿命设计.md:1029-1030`，§12.2 裁定）：

  > `**XF 的裁定：寿命结果必须附带"保守性标记"表**，逐条列出本次计算中`
  > `上表哪些项被启用/未启用，以及对应的寿命区间（若能给出）。`

- 「上表」= §12.2 的 **10 条**保守性来源（`14_疲劳与寿命设计.md:1016-1027`，行 1018–1027 为 1–10 条），
  形如：

  > `| 1 | Goodman 平均应力修正 | 保守 | 相对 Gerber 可差 2 倍 |` （:1018）
  > `| 10 | 网格未收敛（L0/L1） | **非保守** | 缺口件可差数倍 |` （:1027）

- **核清结论（直接回答 brief 的问题）**：它要求的**不是**「一串布尔/枚举」，而是
  **10 行 × (启用/未启用 + 可选寿命区间)** 的**表**。**每行还要能带一个区间（lo/hi 两个数）**。
- **结构体里放不下吗** ⇒ **放得下，但代价大**：位掩码能表达「启用/未启用」，**表达不了「寿命区间」**
  ⇒ 区间需要 **2 × 10 = 20 个 `double` = 160 B**。三种承载形态的**实测**代价见 §3.1.3。
- **是否需改公共面**：**是**。⇒ **是 ABI 变更**。
- ⚠ **正本与队列验收判据不等价**（本报告发现，brief 未列）：
  `queue.json:5229` 的 acceptCriteria ① 写的是「保守性标记（**位掩码**）」——
  **位掩码不满足 §12.2 的「寿命区间」半句** ⇒ 这是一个**待裁点**（§3.1.3 / §5.1）。

### F3 — 网格尺寸（G-11）：**散文侧已闭合**，结构侧未做；且正本字面要求**不是**「带网格尺寸」

- **当前公共面状态**（`include/XF/Solver/Fatigue.h`）：

  盒式头（`:23-27`）：

  > ` *      **网格相关性的诚实登记**：局部应变法对网格尺寸敏感（应变集中区的`
  > ` *      峰值随网格细化而升）。**当前** `XfFatigueResult` **无网格尺寸字段**`
  > ` *      ⇒ 本层**不**输出网格尺寸 ⇒ **调用方须自行记录**，否则"寿命随网格收敛`
  > ` *      到无穷大"的静默失效无人察觉（该矛盾已登记 ⇒ 裁定 139 ⑤ 的 G-11；`
  > ` *      结构扩展留待批 C 与循环历程输入**同批**处理）。`

  `XfFatigue_Life` 的 `@warning`（`:198-200`）：

  > ` * @warning **网格尺寸当前不在结果元数据里**：`XfFatigueResult` **无网格尺寸`
  > ` *          字段** ⇒ 调用方须**自行记录**网格尺寸，否则"寿命随网格收敛到`
  > ` *          无穷大"的静默失效无人察觉（该矛盾已登记 ⇒ 裁定 139 ⑤ 的 G-11）。`

  ⇒ **裁定 142 已把 G-11 的「改散文」那一半做完**（`docs/DEFECTS/D-10-dense-rulings.md:3469`
  裁定 142 ④：「`XfFatigueResult` **无网格尺寸字段** ⇒ 承诺由「本层输出带网格尺寸的寿命」降级为
  「**调用方须自行记录**」⇒ 结构扩展留待批 C 与循环历程输入**同批**⇒ **零 ABI**」）。
  ⇒ **G-11 现在只剩「结构侧」**。
- **正本要求的字面形式**（**直接回答 brief 的问题**）：
  `14_疲劳与寿命设计.md:419`（§5.4 裁定 2）：

  > `| 2 | **结果必须声明网格依赖等级**（`gridDependenceLevel`），并给出该次评估的**网格敏感度指标** | 不同等级的寿命不可混用比较（`§5.6`） |`

  ⇒ **正本字面要求的是「网格依赖等级」+「网格敏感度指标」，不是「网格尺寸」本身**。
  「网格尺寸」是**手段**（`h/r₀` 的分子），不是**要求**。
- **单网格时能给出什么**（`14_疲劳与寿命设计.md:441-450`，§5.6「网格敏感度指标（必须输出）」）：

  > ```
  > S_g = |N_life(h) − N_life(h/2)| / N_life(h/2)      （需两级网格）
  > S_g = 1 ⇒ 完全网格依赖；S_g < 0.05 ⇒ 可接受
  > ```
  > `⚠ XF 的诚实立场：**只做一次网格时无法给出 `S_g`**，只能给出`
  > `"所用网格的单元尺寸与热点半径之比 `h/r₀`"，让用户自行判断。`
  > `XF **不**声称单网格结果与网格无关。`

  ⇒ ⇒ **单网格路径下**，`S_g` **不可算** ⇒ 结果面必须能表达「**不可算**」这个状态
  （哨兵值或「有/无」掩码），**不能**让调用方误以为 `S_g = 0` 就是「无网格依赖」。
- 风险登记（`14_疲劳与寿命设计.md:1289`，§18.3）：

  > `| **静默的网格依赖** | 寿命随网格变化，用户不知道 | 强制标记 `gridDependenceLevel` + `S_g`（`§5.4`） |`

- **是否需改公共面**：**是**。⇒ **是 ABI 变更**。

### F4 — 三种修正的公式与所需数据；**数据缺失时已有码可复用（不需新增状态码）**

- 公式原文（`14_疲劳与寿命设计.md:128-132`，§3.2 修正表）：

  > `| **Goodman** | `σ_a/σ_e(R) = σ_a/σ_f + σ_m/σ_UTS` | 中 | 最常用 |` （:130）
  > `| **Gerber** | `σ_a/σ_f + (σ_m/σ_UTS)² = 1` | **非保守**（更准） | 抛物线 |` （:131）
  > `| **Soderberg** | `σ_a/σ_f + σ_m/σ_YS = 1` | **最保守** | 直线过屈服 |` （:132）

- **所需输入**：`σ_UTS`（Goodman / Gerber）＋ `σ_YS`（Soderberg）＋ 曲线上的 `σ_f`。
- **正本数据卡已有这两个量**（`14_疲劳与寿命设计.md:226-227`，§3.5 `XfSNCard`）：

  > `    double      tensileUlt;   /**< 抗拉强度 σ_uts（Pa）；Goodman/Gerber 需要 */`
  > `    double      yieldUlt;     /**< 屈服强度 σ_ys（Pa）；Soderberg 需要 */`

  ⇒ **「正本有、公共面无」**（公共面 `XfFatigueCurve` 只有 `eModulus` / `nuRatio`）。
- **缺数据时的处置**（`14_疲劳与寿命设计.md:141`，§3.2 裁定 4）：

  > `| 4 | `σ_UTS` 与 `σ_YS` 都缺失时**拒绝计算**并报缺数据 | 静默用 `σ_f` 代替会把 Goodman 退化成 `σ_a/σ_f = 1`（即不修正），这是常见错误 |`

  **码**（`14_疲劳与寿命设计.md:248`，§3.5 装载校验第 7 条）：

  > `| 7 | 所需修正的强度数据存在（Gerber 需 `tensileUlt`，Soderberg 需 `yieldUlt`） | `XF_BAD_PARAM`（`§3.2` 纪律 4） |`

  ⇒ ⇒ **缺失数据 ⇒ `XF_BAD_PARAM`**，与公共面失败矩阵的既有口径一致
  （`Fatigue.h:288-289`：「`XF_BAD_PARAM` = **参数本身非法**（空指针、`structSize` 不符、越界枚举、…）」）。
- **是否需改公共面**：**是**（强度承载缺口）⇒ **是 ABI 变更**；
  ⚠ **但该项归属另一个队列项** `FATIGUE-MEAN-STRESS`（`queue.json:5259-5281`），**不属批 C-2**
  ⇒ 见 §4。

### F5 — ⚠ **正本 §3.2 裁定 1「默认 Goodman」 vs 公共面默认 `XF_MEAN_NONE`**（两处原文均引出）

**正本侧**（`14_疲劳与寿命设计.md:138`，§3.2 裁定表第 1 行）：

> `| 1 | 默认 **Goodman**（`meanStressCorrection = GOODMAN`） | 工程惯例，保守性适中，且多数数据卡是按 Goodman 报出的 |`

**公共面侧（三处，逐字）**：

1. 枚举成员（`include/XF/Solver/Fatigue.h:99`）：

   ```c
       XF_MEAN_NONE       = 0,  ///< 不修正
   ```

2. 入口散文（`include/XF/Solver/Fatigue.h:151`，`XfFatigue_Defaults` 的 `@note`）：

   > ` * @note 默认取名义 S-N + **临界平面** + 不修正平均应力 + 36 个角度步。`

3. **真实实现**（`src/Solver/Fatigue/Fatigue.cpp:424`，`XfFatigue_Defaults`）：

   ```c
       cfg->meanStress = XF_MEAN_NONE;        // 默认：不修正平均应力
   ```

⇒ **两处确实相反**。三条补充事实：

- ⚠ **正本与公共面的字段名也对不上**：正本写 `meanStressCorrection = GOODMAN`，
  公共面是字段 `meanStress`（类型 `XfMeanStressKind`）+ 成员 `XF_MEAN_GOODMAN`
  （`Fatigue.h:123` / `:102`）⇒ **正本用的是散文伪码，公共面才是真名** ⇒ 属**散文口径**问题。
- ⚠ **当前实现明确拒绝一切平均应力修正**（`src/Solver/Fatigue/Fatigue.cpp:554-556`）：

  ```c
      if (cfg->meanStress != XF_MEAN_NONE) {
          return XF_NOT_IMPLEMENTED;        // Goodman / Gerber / Soderberg / SWT 不可算
      }
  ```

  ⇒ 「把默认改成 Goodman」在**今天**会让 `XfFatigue_Life` 从「不修正可算」变成「**恒返
  `XF_NOT_IMPLEMENTED`**」⇒ **这是行为变更（回归风险）**，**不是 ABI 变更**。
- ⚠ **裁定 139 与正本当前是矛盾的**：裁定 139 §5 裁「**批 C 范围 = 名义 S-N + 无平均应力修正**」
  （`docs/DEFECTS/evidence/fatigue_family_ruling.md:116`），而正本 §3.2 裁定 1 要求默认 Goodman、
  裁定 3 要求三档同时输出 ⇒ **本批必须裁**：批 C 是「按正本改成默认 Goodman + 三档同算」，
  还是「按裁定 139 保持不修正、三档槽位先占位后填」。

### F6 — 既有布局（**实测**）与「只增不改」的追加位置；⚠ **最大发现：`XfFatigueResult` 无 `structSize`**

**实测布局**（探针程序见 §6.2）：

```
sizeof(XfFatigueResult) = 64  alignof = 8
  status        @ 0      kind          @ 4      criticalFound @ 8      _pad0 @ 12
  lifeMin       @ 16     lifeAtMax     @ 24     damage        @ 32
  safetyUsed    @ 40     planeAngle    @ 48     hotElemId     @ 56
```

- `_pad0` 在**偏移 12**（`int32_t` 填充到 16）；`int64_t hotElemId` 在**偏移 56**（8 对齐）；
  ⇒ **末尾无尾随填充**，`sizeof` 恰好 64。
- **「只增不改」的追加位置 = 偏移 64 起**（既有 10 个字段的偏移**一个都不动**）。

**⚠ 重大发现（brief 未列，但直接决定本批的 ABI 性质）**：

- `XfFatigueResult` **没有 `structSize` 首字段**（`Fatigue.h:134-145` 字段全集：
  `status` / `kind` / `criticalFound` / `_pad0` / `lifeMin` / `lifeAtMax` / `damage` /
  `safetyUsed` / `planeAngle` / `hotElemId`，**共 10 个**）；
  **对比同头同文件的** `XfFatigueCurve`（`Fatigue.h:108`）与 `XfFatigueConfig`（`Fatigue.h:120`）
  —— **两者都有** `int32_t structSize; ///< **首字段，必须 == sizeof(...)**`。
- XF 的纪律对此有明文（`txt/XF/22_接口先行与头文件冻结计划.md:39-53`，§2.1）：

  > `追加字段本身也有代价：**按旧头编译的调用方会读到新结构**。XF 的处置是` （:39）
  > `**所有选项/参数结构体的首字段一律是 `int32_t structSize`**：` （:40）
  > `读取侧据 `structSize` 立即以 `XF_BAD_PARAM` 拒收 ⇒ **旧调用方被大声拒绝**，` （:50）
  > `而不是静默读到错位的字段。`structSize` 的意义正是这个。` （:51）
  > `> 若某个结构体**漏了** `structSize`，本文件把它登记为缺陷（`A-nnn`），` （:53）

  同源 ADR（`txt/XF/21_架构决策记录.md:838`）：

  > `**决策**：所有可版本化的选项结构体（…）**首字段一律 `int32_t structSize`**，入口校验 `structSize == sizeof(T)`，不符返回 `XF_BAD_PARAM`。**追加字段只允许加在末尾**（保持既有偏移不变）。`

  与先例（`21_架构决策记录.md:1181-1183`）：

  > `⇒ 在 `XfSolverOpts` 末尾追加 `precond` 字段 = **破坏性变更**，不允许`
  > `   （`structSize` 首字段会让按旧头编译的调用方被 `XF_BAD_PARAM` 大声拒绝，但那是**运行期拒**，`
  > `   **不是 ABI 兼容**）。`

- **推论（对批 C-2 的决定性影响）**：
  ① 按 XF 纪律，**在 `XfFatigueResult` 上追加任何字段 = 破坏性变更**（须 minor 提升 + 同批重基线）；
  ② 但**因为它没有 `structSize`**，旧调用方**不会**被「大声拒绝」，而是**被静默越界写**
  （旧头 `sizeof`=64，新实现写 296 B ⇒ 旧调用方的 64 B 栈/堆缓冲被写穿 ⇒ **静默内存破坏**）；
  ③ 22篇 §2.1 要求把漏打 `structSize` 的结构体**登记为 A-nnn 缺陷**，而登记表（`22_接口先行与头文件冻结计划.md:195-209`，
     末条 **A-116**）**没有 `XfFatigueResult` 的条目** ⇒ **登记缺失**（本报告新发现）。
- **是否需改公共面**：**是**。⇒ **是 ABI 变更**（且是**静默型**，比一般 ABI 变更更危险）。

### F7 — 枚举与码：**需新增枚举**（不可复用既有）；**不需新增状态码**（成立，有前提）

- **既有可复用枚举**：**无**。全域检索 `include/**` 得
  `Miner|MINER|damageRule|DamageRule|conserv|Conserv` **0 命中**（`grep` 复现见 §6.1）
  ⇒ **损伤累积规则、网格依赖等级、保守性来源三项都无既有枚举可复用**。
- **需新增的枚举**（建议见 §3.2）：
  `XfMeanStressKind` 追加 2 个成员（`XF_MEAN_GERBER` / `XF_MEAN_SODERBERG`）；
  新类型 `XfGridDependenceLevel`（L0/L1/L2/L3）；新类型 `XfFatigueDamageRule`（MINER/…）。
- ⚠ **追加枚举成员会改写既有末位成员的 ABI 条目（实测）**：`tools/abi.py` 的 `ENUM_RE`
  （`tools/abi.py:134`）按 `,` 切分枚举体 ⇒ **末位成员的尾随 `///<` 注释会「粘」到下一项** ⇒
  在 `XF_MEAN_USER = 4` 后追加成员**必须给该行补一个逗号** ⇒ 该成员的 `EN` 条目**文本被改写**
  （实测：`+31 条 / −1 条`，被改写的是 `XF_MEAN_USER       = 4   ///< 用户修正（回调）`）。
  ⇒ 按裁定 138 新登记的事实（`docs/DEFECTS/D-10-dense-rulings.md:3394`：
  「**冻结头的枚举成员尾随注释是 ABI 条目的一部分** ⇒ ⇒ **改枚举成员的尾随注释 = ABI 变更**」）
  ⇒ **这属于 ABI 变更，须走冻结流程**（本批本就要走 ⇒ 合批即可）。
- **状态码**：**不需新增**，逐条给码：
  - **缺 `σ_UTS` / `σ_YS`** ⇒ `XF_BAD_PARAM`（`14_疲劳与寿命设计.md:141` + `:248`；口径见 `Fatigue.h:288-289`）
  - **修正能力尚未落地** ⇒ `XF_NOT_IMPLEMENTED`（`Fatigue.h:290`：「`XF_NOT_IMPLEMENTED` = 曲线未注册（MILD，可换曲线重试）**或该能力尚未落地**」）
  - **结构体 `structSize` 不符**（若采纳 F6 的补 `structSize` 方案）⇒ `XF_BAD_PARAM`（`Fatigue.h:288` 已含「`structSize` 不符」）
  - **网格依赖超限告警** ⇒ `XF_DIAG_WARNING`（`include/XF/Core/Diag.h:52`）⇒ **这是诊断级、不是状态码**
    ⇒ **不占 `XfStatus` 号段**（正本 `14_疲劳与寿命设计.md:421` / `:1126` / `:1160` 用的就是它）。
  ⇒ **结论：「不需要新增状态码」成立**——前提是**不引入新的失败语义**；
  若将来要区分「缺数据」与「参数非法」，则需重裁（当前不需要）。

### F8 — ⚠ 正本还有一条**结果面**要求，brief 未列：**必须在结果中注明所用损伤规则**

- 正本原文（`14_疲劳与寿命设计.md:1010-1012`，§12.1）：

  > `**XF 的裁定**：默认 **Miner 线性**；提供非线性与连续损伤作为可选。` （:1010）
  > `**必须在结果中注明所用规则**（`damageRule = MINER`）——不同规则给出的寿命` （:1011）
  > `可差 2–3 倍（`§12.2`）。` （:1012）

- 公共面现状（`Fatigue.h:141`）：

  ```c
      double   damage;        ///< Miner 累积损伤（≤1 判失效）
  ```

  ⇒ 字段的**语义被写死成 Miner**（尾随注释是 ABI 条目），**没有「用了哪条规则」的标记位**。
- **差距**：若将来支持非线性 / 连续损伤（正本 §12.1 明写「提供非线性与连续损伤作为可选」），
  `damage` 的含义会**随规则漂移**而字段名/注释不变 ⇒ 读者无从分辨。
- **是否需改公共面**：**是**（加 1 个规则标记）⇒ **是 ABI 变更**。
- ⚠ 队列验收判据（`queue.json:5229` ①）**只列了三档寿命 + 保守性标记 + `gridDependenceLevel` +
  `extrapolated`** ⇒ **漏了 `damageRule`** ⇒ 本报告建议补入（**建议**）。

### F9 — ⚠ 正本还有一条**结果面**要求，brief 未列：**外推的拟合点数与外推距离必须写入结果**

- 正本原文（`14_疲劳与寿命设计.md:1140`，§14.2 规定 1）：

  > `| 1 | 外推的**拟合点数**（默认 3）与**外推距离**必须写入结果 | 外推是强假设，用户须能审计 |`

  配 §14.2 规定 3（`:1142`）：

  > `| 3 | 外推后的应力**必须标记**（`extrapolated = 1`） | 与真实积分点值区分 |`

- 公共面现状：**无**任何外推相关字段。
- **差距**：`extrapolated`（0/1）在队列判据里有；**拟合点数 + 外推距离**两个量**没有**。
- **是否需改公共面**：**是** ⇒ **是 ABI 变更**（**建议**补 2 个字段，或裁掉并登记为「另批」）。

---

## 2. 正本条款 → 公共面现状 逐条对账表

> 「改公共面？」= 是否必须动 `include/**` 的公共头。
> 「ABI 变更？」= 若改，会不会进 `docs/ABI/XF_0.2.0-abi.txt` 的漂移（`tools/abi.py --check` 判红）。

| # | 正本条款（逐字要点） | 原文位置 | 公共面现状 | 差距 | 改公共面？ | ABI 变更？ | 归属 |
|---|---|---|---|---|---|---|---|
| T1 | 「默认 **Goodman**（`meanStressCorrection = GOODMAN`）」 | `14 篇:138` | `XF_MEAN_NONE = 0`（`Fatigue.h:99`）；`Defaults` 不修正（`Fatigue.h:151`；`Fatigue.cpp:424`） | 默认相反；正本伪码名与公共面真名不符 | **是**（改 `Defaults` 语义 + 散文） | **否**（行为变更） | 批 C-1 / 批 C-2 裁点 |
| T2 | 「Gerber 与 Soderberg 提供，须显式选择」 | `14 篇:139` | `XfMeanStressKind` 只有 NONE/MORROW/SMITH/GOODMAN/USER（`Fatigue.h:98-104`） | 缺 2 个枚举成员 | **是** | **是**（`EN`） | 批 C-2 |
| T3 | 「**输出时同时给出三种修正下的寿命**」 | `14 篇:140`（+ ADR-3 `:1245`） | 只有 `lifeMin`/`lifeAtMax` 一组槽位（`Fatigue.h:139-140`） | 缺 3 个槽位 | **是** | **是**（`FL`） | 批 C-2 |
| T4 | 「`σ_UTS` 与 `σ_YS` 都缺失时**拒绝计算**并报缺数据」 | `14 篇:141`（+ 校验 7 `:248`） | `XfFatigueCurve`/`Config` 无强度字段 | 公共面无强度承载（**正本有**：`14 篇:226-227`） | **是** | **是** | **`FATIGUE-MEAN-STRESS`**（另批） |
| T5 | 三修正公式 `σ_a/σ_f + σ_m/σ_UTS` 等 | `14 篇:130-132` | —（公式侧） | 无公式冲突 | 否 | 否 | 批 C-1 |
| T6 | 「**必须在结果中注明所用规则**（`damageRule = MINER`）」 | `14 篇:1011-1012` | `damage` 注释写死「Miner 累积损伤」（`Fatigue.h:141`） | 无规则标记 | **是** | **是** | 批 C-2（**建议补**） |
| T7 | 「寿命结果必须附带"保守性标记"**表**，逐条列出…以及对应的**寿命区间**」 | `14 篇:1029-1030`（10 条来源 `:1016-1027`） | 无任何保守性承载 | 缺「表」（含区间） | **是** | **是** | 批 C-2 |
| T8 | 「保守性**只标记、不修正**」 | `14 篇:1042-1044`；ADR-11 `:1253` | —（纪律） | 无（属实现纪律） | 否（散文/实现） | 否 | 批 C 实现 |
| T9 | 「**结果必须声明网格依赖等级**…并给出…**网格敏感度指标**」 | `14 篇:419`；风险 `:1289` | 无 | 缺等级 + 指标 | **是** | **是** | 批 C-2 |
| T10 | 「只做一次网格时无法给出 `S_g`，只能给出…`h/r₀`」 | `14 篇:441-450` | 无 | 缺 `h/r₀`；且须能表达「`S_g` 不可算」 | **是** | **是** | 批 C-2 |
| T11 | 「外推后的应力**必须标记**（`extrapolated = 1`）」 | `14 篇:1142` | 无 | 缺标记 | **是** | **是** | 批 C-2 |
| T12 | 「外推的**拟合点数**（默认 3）与**外推距离**必须写入结果」 | `14 篇:1140` | 无 | 缺 2 个量（队列判据也漏了） | **是** | **是** | 批 C-2（**建议补**） |
| T13 | 分层：**L9 Post 寿命分布 + 概率 + 不确定度** | `14 篇:59-65`（§1.3） | — | **不属 L8** | **否** | 否 | **排除**（见 §4） |
| T14 | ADR-10「寿命输出**分布 + 保守性标记表**，不是单值」 | `14 篇:1252` | — | 「分布」半边归 L9；「保守性标记表」归 L8 | 部分（保守性部分＝T7） | 随 T7 | 拆分 |
| T15 | 性能目标「三解同时计算 · 额外开销 ≤ 10%」 | `14 篇:1219` | — | 性能验收项（非结构） | 否 | 否 | 批 C 实现 |
| T16 | 22 篇 §2.1：**结构体首字段一律 `int32_t structSize`**；漏打要登记 A-nnn | `22 篇:39-53`；`21 篇:838` | `XfFatigueResult` **无 `structSize`**（对照 `Fatigue.h:108`/`:120` 有） | 违反纪律；A-nnn 登记表（末条 A-116）**无此条目** | **是** | **是** | 批 C-2（**裁点**） |
| T17 | 数据卡 `tensileUlt` / `yieldUlt` | `14 篇:226-227` | 公共面无 | 承载缺口（**正本有、公共面无**） | **是** | **是** | `FATIGUE-MEAN-STRESS`（另批） |
| T18 | TBD-5「`XfFatigueResult` 在已冻结公共头中不存在」 | `14 篇:1270` | 头**已存在** | **已过期** | 否 | 否 | 补正本（另批） |
| T19 | 22 篇 §2「公共头的结构体字段与布局 **冻结** · 字段只可**追加到末尾**」 | `22 篇:31-32` | — | 追加位置＝偏移 64 起 | — | **是** | 批 C-2 |

---

## 3. 公共面冻结草案（**建议**版 · **不自行定案**）

> 本节全部内容**标「建议」**。实现者不得把本节当既定规格；**定案权在项目负责人**。
> 字段名 / 类型 / 顺序 / 位置 / 语义注释文字**逐字给出**，供负责人直接裁剪。

### 3.1 结构体改法

#### 3.1.1 三个待裁的「形态维度」（**必须先裁这三条，字段清单才定得下来**）

| 维度 | 选项 | 后果 |
|---|---|---|
| **D-1 头部策略** | **S-1** 只增不改（末尾追加）／**S-2** 补 `structSize` 置首 + 末尾追加／**S-3** 另立平行类型 | S-1 ⇒ 静默越界（F6）；S-2 ⇒ 既有字段偏移全动，但旧调用方被**大声拒绝**；S-3 ⇒ 零破坏但留两份类型 |
| **D-2 保守性承载** | **甲** 掩码 ×2 + 2×10 `double` 区间／**乙** 仅掩码 ×2（区间另批）／**丙** 独立行类型 + 定长数组 | §3.1.3 有**实测**代价表 |
| **D-3 附加字段** | 是否补 `damageRule`（F8）／是否补「拟合点数 + 外推距离」（F9）／是否补 `h/r₀` 的分子分母还是只给比值 | 影响 FL 条目数与体积 |

#### 3.1.2 **建议**的追加字段清单（**S-1 + D-2=甲 + D-3=全补**）

追加位置：**`hotElemId` 之后**（偏移 64 起），**既有 10 个字段的偏移与顺序一字不动**。

```c
typedef struct XfFatigueResult {
    int32_t  status;        ///< XfStatus 值
    int32_t  kind;          ///< XfFatigueKind 取值（复述）
    int32_t  criticalFound; ///< 1 = 找到控制平面/热点
    int32_t  _pad0;         ///< 显式填充至 8 字节对齐
    double   lifeMin;       ///< 最小寿命（循环数；模型内最小值）
    double   lifeAtMax;     ///< 最大位置寿命（循环数）
    double   damage;        ///< Miner 累积损伤（≤1 判失效）
    double   safetyUsed;    ///< 实际使用的安全系数
    double   planeAngle;    ///< 临界平面法向与主应力方向夹角（rad）
    int64_t  hotElemId;     ///< 控制热点单元号（−1 = 无）
    /* ── 以下为批 C 追加段（建议 · 既有字段偏移一律不动） ── */
    double   lifeGoodman;           ///< Goodman 修正下的寿命（循环数；不可算时 = −1）
    double   lifeGerber;            ///< Gerber 修正下的寿命（循环数；不可算时 = −1）
    double   lifeSoderberg;         ///< Soderberg 修正下的寿命（循环数；不可算时 = −1）
    uint32_t meanStressAvail;       ///< 位掩码：bit0=Goodman 可算 · bit1=Gerber · bit2=Soderberg
    uint32_t damageRule;            ///< XfFatigueDamageRule 取值（所用损伤累积规则）
    int32_t  gridDependence;        ///< XfGridDependenceLevel 取值（0 = 未声明）
    int32_t  extrapolated;          ///< 1 = 应力经外推（`14 篇 §14.2` 规定 3）
    int32_t  extrapolateFitNums;    ///< 外推拟合点数（`14 篇 §14.2` 规定 1；默认 3；未外推 = 0）
    double   extrapolateDistance;   ///< 外推距离（SI m；`14 篇 §14.2` 规定 1；未外推 = −1）
    double   elemSize;              ///< 所用网格的单元尺寸 h（SI m）
    double   notchRadius;           ///< 缺口/热点半径 r₀（SI m）
    double   gridSensitivity;       ///< 网格敏感度指标 S_g（`14 篇 §5.6`；单网格不可算 = −1）
    uint32_t conservatismMask;      ///< 保守性来源掩码（bit i = `14 篇 §12.2` 第 i 项已启用）
    uint32_t conservatismRangeMask; ///< bit i = 第 i 项有寿命区间
    double   conservatismLifeLo[10];///< 第 i 项对应的寿命区间下界（不可算 = −1）
    double   conservatismLifeHi[10];///< 第 i 项对应的寿命区间上界（不可算 = −1）
} XfFatigueResult;
```

**字段语义要点（建议）**：

- 「不可算」的哨兵**统一用 `−1`**（寿命是循环数，必为正 ⇒ `−1` 天然不歧义）；
  队列判据里 `hotElemId` 已用 `−1 = 无`（`Fatigue.h:144`）⇒ **同族口径**。
  ⚠ **哨兵值选 `−1` 还是 `NaN` 是一个裁点**（`NaN` 更贴「无意义」，`−1` 更贴 XF 既有口径；本报告**不定**）。
- `meanStressAvail` **不可省**：§3.2 裁定 4 只说「**都**缺失时拒绝计算」
  ⇒ **部分缺失**（有 `σ_UTS` 无 `σ_YS` ⇒ Gerber/Soderberg 不可算）**正本没给口径**
  ⇒ 必须有「哪几档算得出来」的标记 ⇒ **这是一个正本缺口，需补正本或在本批定死**。
- `gridSensitivity` 的「不可算」必须与「算得出来且很小」**可区分** ⇒ `−1` 哨兵**必须**在散文里写死。
- `conservatismMask` 的 **bit 顺序 = §12.2 表的行序（1..10）** ⇒ 必须在字段注释里逐条列全（见 §3.2.4 建议注释）。
- ⚠ **XF 的「显式 `_pad` 填充」约定对结构体尾填充无效**（**实测**）：`_pad0 int32_t` 放在结构体末尾
  **不能**替代编译器的尾填充（`sizeof` 仍向上取到 8 的倍数）⇒ **追加段末尾不要指望 `_pad`**。

#### 3.1.3 保守性承载三形态（**实测**代价；`--root` 隔离树 + `abi.py` + `g++`）

> 实测口径：基线 `FL` 1242 条；下表 `ΔFL` = 新增 `FL` 条目数（**不含**枚举追加）；
> `sizeof` = `sizeof(XfFatigueResult)`（g++ `-std=c++20` 实测）。复现命令见 §6.4。

| 形态 | 承载 | **实测 `sizeof`** | **实测 ΔFL** | 评价（**建议**） |
|---|---|---|---|---|
| **甲** | 掩码 ×2 + `conservatismLifeLo[10]` + `conservatismLifeHi[10]` | **296 B** | **+14** | ★ **建议主推**：§12.2 的「表 + 寿命区间」**完整落地**；代价 160 B 区间数组 |
| **乙** | 仅掩码 ×2（区间留空/另批） | **136 B** | **+12** | 体积最省；但**只满足 §12.2 的前半句**（「哪些项被启用/未启用」），**不满足「寿命区间」** ⇒ 须在正本/散文里登记「区间另批」 |
| **丙** | 独立行类型 `XfFatigueConservRow` + `conservatism[10]` | **448 B** | **+16** | 最自描述（每行自带 `item` 编号 ⇒ 不依赖位序约定）；但**体积最大**，且行类型 `sizeof` = **32 B**（不是 24 B ⇒ 尾填充 4 B/行 ×10 = 40 B 白扔） |

⚠ **实测附带发现（对三个形态都成立）**：XF 的显式填充约定写在**字段行**上，
`abi.py` 记的 `FL` 条目**含尾随注释** ⇒ 追加字段的注释**可以自由写**（属**新增**条目），
但**既有字段的尾随注释一个字都不能动**（队列判据 ③，`queue.json:5229`）。

#### 3.1.4 **建议**的 D-1 形态对照（**实测** ABI 与体积）

| 形态 | 说明 | **实测 `sizeof`** | **实测 ABI 条目** | 旧调用方表现 |
|---|---|---|---|---|
| **S-1** | 只增不改（末尾追加，既有偏移全不动） | **296 B**（甲） | 基线 2641 ⇒ **2671**（`FL` +14 / `EN` +9 / `FN` +0） | ⚠ **静默越界写**（无 `structSize` ⇒ 旧头 `sizeof`=64，新实现写 296 B） |
| **S-2** | 补 `int32_t structSize` 置首 + 末尾追加 | **304 B**（甲） | 基线 2641 ⇒ **2673**（`FL` +16 / `EN` +9 / `FN` +0） | ✔ **被大声拒绝**（入口校验 `structSize == sizeof(T)` 不符 ⇒ `XF_BAD_PARAM`） |

⇒ **本报告的建议（不代替裁）**：

1. **建议采 S-2**：它是 XF 自己的纪律（`22 篇:39-53` + `21 篇:838`），
   代价是**既有字段偏移全动**（`status` 0→4 … `hotElemId` 56→64，实测），
   但**所有 C 调用方本来就必须重编**（`sizeof` 变了）⇒ 真正的收益是
   **把「静默内存破坏」变成「运行期大声拒绝」**。
2. **建议同批补登 22 篇 §2.1 的 A-nnn 缺陷**（`XfFatigueResult` 漏打 `structSize`）——
   若不采 S-2，这条缺陷**仍然在册**，而批 C 又要往这个结构体上追加字段 ⇒ **债+风险叠加**。
3. **⚠ 反向风险（须一并裁）**：S-2 会**移动既有字段偏移** ⇒
   任何**硬编码偏移**的下游代码（外部宿主）会错位 ⇒ 须进 `docs/BREAKING-CHANGES.md`。
   （XF 仓内**今日无消费者**：`XfFatigue_Life` 仍是生成桩 `src/Solver/Fatigue/Stub.cpp`，
   恒返 `XF_NOT_IMPLEMENTED`；`tests/` 全域**0 命中** `XfFatigueResult` / `XfFatigue_Life`
   ⇒ 仓内代价≈0，**破坏只在仓外**。）

### 3.2 枚举处置（**建议**）

#### 3.2.1 `XfMeanStressKind` —— 追加 2 个成员（**追加在末尾 + 显式赋值**）

```c
typedef enum XfMeanStressKind {
    XF_MEAN_NONE       = 0,  ///< 不修正
    XF_MEAN_MORROW     = 1,  ///< Morrow（塑性修正；常用）
    XF_MEAN_SMITH      = 2,  ///< Smith-Watson-Topper（应变寿命适用）
    XF_MEAN_GOODMAN    = 3,  ///< Goodman（脆性材料/焊接）
    XF_MEAN_USER       = 4,  ///< 用户修正（回调）        ← ⚠ 此行必须补一个逗号（见 §3.2.4）
    XF_MEAN_GERBER     = 5,  ///< Gerber（抛物线；比 Goodman 不保守）
    XF_MEAN_SODERBERG  = 6   ///< Soderberg（最保守；直线过屈服）
} XfMeanStressKind;
```

- 既有 5 个成员的**值与尾随注释一字不动**（`EN` 条目即契约，`D-10:3394`）。
- ⚠ **唯一必须碰的既有行是 `XF_MEAN_USER` 行补逗号** ⇒ 该成员的 `EN` 条目**文本会变**（实测，§1.F7）。
- ⚠ **`XF_MEAN_SMITH`（SWT）与 `XF_MEAN_MORROW` 不在 §3.2 裁定 3 的「三种」之内**
  （§3.2 裁定 3 的三档 = **Goodman / Gerber / Soderberg**，`:139-140`）⇒ **三档槽位不覆盖 SWT/Morrow**
  ⇒ 本报告**不新增**它们的槽位。

#### 3.2.2 新枚举 `XfGridDependenceLevel`（**建议**新增类型）

```c
/// 网格依赖级别（`14 篇 §5.4`；0 = 未声明，不是"默认"）
typedef enum XfGridDependenceLevel {
    XF_GRIDDEP_NONE = 0,  ///< **未声明**（0 不代表"默认"；同 `Post/Derived.h` 纪律）
    XF_GRIDDEP_L0   = 1,  ///< L0 不处理（**完全依赖**；正本标注为"不可用"）
    XF_GRIDDEP_L1   = 2,  ///< L1 应力线性化（外推）
    XF_GRIDDEP_L2   = 3,  ///< L2 hot-spot 法
    XF_GRIDDEP_L3   = 4   ///< L3 网格收敛 + 外推
} XfGridDependenceLevel;
```

- 「0 = 未声明」是 XF 既有口径（`include/XF/Post/Result.h:252`「**0 = 未声明**，不是"默认"」、
  `include/XF/Post/Derived.h:60`、`:69`、`:79`、`:87`）⇒ **建议沿用**。
- 正本 L0/L1/L2/L3 的定义与残余依赖见 `14_疲劳与寿命设计.md:400-405`。

#### 3.2.3 新枚举 `XfFatigueDamageRule`（**建议**新增类型 · 对应 F8）

```c
/// 损伤累积规则（`14 篇 §12.1`；0 = 未声明，不是"默认"）
typedef enum XfFatigueDamageRule {
    XF_DAMRULE_NONE  = 0,  ///< **未声明**
    XF_DAMRULE_MINER = 1   ///< Miner 线性（默认）
} XfFatigueDamageRule;
```

- 只放 **NONE + MINER**（正本 §12.1 只给了 Miner 的默认裁定；非线性 / 连续损伤**公式未给**
  ⇒ **不预置空成员** ⇒ 避免「枚举有洞」的假自由度）。

#### 3.2.4 ⚠ 保守性来源的位序（**建议**逐条写进字段注释**）

`conservatismMask` 的 **bit i（i = 0..9）↔ `14 篇 §12.2` 表的第 i+1 行**，逐条为：

| bit | §12.2 来源 | 方向 | 量级（正本 `:1018-1027`） |
|---|---|---|---|
| 0 | Goodman 平均应力修正 | 保守 | 相对 Gerber 可差 2 倍 |
| 1 | Soderberg（比 Goodman 更保守） | 很保守 | 可差 3–5 倍 |
| 2 | 不做局部修正（用名义应力） | 很保守 | 缺口件可差 10 倍以上 |
| 3 | 线搜索式 hot-spot 外推 | 保守 | 10–30% |
| 4 | Miner 线性（不含过载松弛） | 保守 | 变载荷下 20–50% |
| 5 | 不计多轴（用 von Mises） | 可能**非保守**（纯剪切） | — |
| 6 | 不计残余应力（取 0） | **非保守** | 高应力焊接件可差 2 倍 |
| 7 | Dirlik 经验公式 | 可能**非保守** | 文献报告 ±30% |
| 8 | 用母材 S-N（未用焊态） | **非保守** | 焊缝可差 2–4 倍 |
| 9 | 网格未收敛（L0/L1） | **非保守** | 缺口件可差数倍 |

⚠ **「保守性只标记、不修正」**（`14 篇:1042-1044`；ADR-11 `:1253`）⇒
字段注释里必须写明「**本字段只标记，不得用于回改寿命**」。

#### 3.2.5 状态码处置（**建议**：不新增）

| 场景 | 码 | 依据 |
|---|---|---|
| 缺 `σ_UTS`/`σ_YS`（所需强度不存在） | `XF_BAD_PARAM` | `14 篇:141` + `:248`；口径 `Fatigue.h:288-289` |
| 平均应力修正能力尚未落地 | `XF_NOT_IMPLEMENTED` | `Fatigue.h:290`（第二义「该能力尚未落地」） |
| `structSize` 不符（若采 S-2） | `XF_BAD_PARAM` | `Fatigue.h:288` 已含「`structSize` 不符」 |
| 网格依赖超限 / 外推可靠性告警 | `XF_DIAG_WARNING`（**诊断级，非状态码**） | `include/XF/Core/Diag.h:52`；正本 `14 篇:421`/`:1126`/`:1160` |
| 曲线外推 | `XF_MATH_DOMAIN` | `Fatigue.h:293-295` |

⇒ **不需要新增 `XfStatus`**；**不需要占用 `XF_SEG_SOLVER` 段的新序号**。

### 3.3 散文与失败矩阵块的连带改动（**建议**）

批 C 落地时**同批**要改的（**建议**清单，不在 C-2 的实现范围内）：

1. `Fatigue.h` 盒式头：网格登记段（`:23-27`）与 `XfFatigue_Life` 的 `@warning`（`:198-200`）
   ⇒ 改回「本层**输出**网格依赖等级与敏感度指标」。
2. `Fatigue.h` 失败矩阵块：`XfFatigue_Life` 行的码集合**若变**（如新增 `XF_BAD_PARAM` 口径说明）
   ⇒ 同批改块 + **保留块标题** + 保持表内几何对齐（`tools/matrix_geom.py --check` 0 违规）
   （队列判据 ④，`queue.json:5229`）。
3. `Fatigue.h` 导出清单：新增 2 个枚举类型 ⇒ `tools/plancheck.py` 的 **P005/P006 双向**须同步
   （`tools/plancheck.py` 对「导出清单 vs 实际声明」双向校验）。
4. `docs/ABI/XF_0.2.0-abi.txt` **同批重基线**（`python3 tools/abi.py --accept --root .`），
   且 `docs/BREAKING-CHANGES.md` 记一条（`sizeof` 64 → 296/304 是**宿主可见的破坏**）。
5. ⚠ **与载体下沉合批**（裁定 138，`D-10-dense-rulings.md:3392`）：
   `FATIGUE-CYCLE-CARRIER-SINK`（`XfCycleSpectrum` 下沉到 `include/XF/Solver/CycleSpectrum.h`）
   **与本项同占 `Fatigue.h`** ⇒ **必须合批** ⇒ **ABI 只重基线一次**
   （队列 `FATIGUE-RESULT-STRUCT` 的 notes，`queue.json:5230`，也这么说）。

---

## 4. 不做 / 另批的条目（**明确不属于批 C-2**）

| # | 条目 | 依据 | 归属 |
|---|---|---|---|
| N1 | **「寿命分布」/ 概率寿命 / 不确定度 / 敏感度分析** | 正本 §1.3 分层（`14 篇:59-65`）：「L9 Post 寿命分布 + 概率 + 不确定度 ← 本篇 §13」；裁定 139 G-12（`fatigue_family_ruling.md:124`）：「『**寿命分布**』按正本 §1.3 **归 L9** ⇒ **不属 L8 缺口**」；队列判据 ②（`queue.json:5229`）：「**不扩**该承载」 | **L9 Post**（另批） |
| N2 | **σ_UTS / σ_YS 的公共面承载**（`tensileUlt`/`yieldUlt`）+ ε-N 参数（`ε'_f`/`b`/`c`） | 队列 `FATIGUE-MEAN-STRESS`（`queue.json:5259-5281`）自带 acceptCriteria：承载位置要裁（曲线 or 配置）；**只补强度解不开 SWT** | `FATIGUE-MEAN-STRESS` |
| N3 | **把 `XfFatigue_Defaults` 的默认改成 Goodman** 的**实现** | 属批 C-1（应力型平均应力修正）；本报告只给冲突取证（F5） | 批 C-1 / 负责人裁 |
| N4 | **`XfFatigue_Life` 的实现**（本入口的数值口径、循环历程输入通道） | `XfFatigue_Life` 今日是生成桩（`src/Solver/Fatigue/Stub.cpp`）⇒ 数值口径另派 | 批 C 主入口 |
| N5 | **循环历程载体下沉**（`XfCycleSpectrum` L9→L8） | 裁定 138 执行时机（`D-10:3392`）⇒ 与批 C **合一批**但**另立工作项** | `FATIGUE-CYCLE-CARRIER-SINK` |
| N6 | **谱形因子 D**（G-9） | 裁定 181 已拆为**批 C-3**（`queue.json:5598`） | 批 C-3 |
| N7 | **SWT（`XF_MEAN_SMITH`）的寿命槽位** | §3.2 裁定 3 的三档 = Goodman/Gerber/Soderberg（`:139-140`）；SWT 是 ε-N 的高周版（`:133`）⇒ 需 ε-N 参数 + 应变输入 | G-5b（另立） |
| N8 | **PSD 路径**（Dirlik / 频域） | 裁定 141/143：PSD 路径**冻结为不可实现**（队列 `FATIGUE-PSD-PATH` 状态 `done`） | 已冻结 |
| N9 | **`S_g` 的两级网格实现** | §5.6：单网格**算不出** `S_g`；两级网格是**另一个工程动作**（要跑两遍网格） | 批 C 实现（可选能力） |
| N10 | **正本补笔**（TBD-5 过期、`§16.1` 目标列、部分缺失时的口径） | 裁定 139 G-15（G-15 另派） | 补正本（另批） |

---

## 5. 对实现的建议与风险

### 5.1 交给负责人的**裁点清单**（本报告**不代裁**）

| # | 裁点 | 选项 | 依据 |
|---|---|---|---|
| **C-1** | **头部策略** | S-1 只增不改／S-2 补 `structSize` 置首／S-3 平行新类型 | §3.1.4（**实测**体积与 ABI） |
| **C-2** | **保守性承载** | 甲（掩码+区间，296 B）／乙（仅掩码，136 B）／丙（行类型，448 B） | §3.1.3（**实测**） |
| **C-3** | **批 C 的平均应力语义** | 按正本（默认 Goodman + 三档同算）／按裁定 139（不修正、三档占位） | F5（正本 `:138` vs `Fatigue.h:99`/`:151`/`Fatigue.cpp:424`） |
| **C-4** | **「部分缺失」的处置** | 缺 `σ_YS` 但有 `σ_UTS` ⇒ Gerber 可算、Soderberg 不可算 ⇒ 结果面怎么表达？ | 正本只给了「**都**缺失时拒绝计算」（`:141`）⇒ **正本缺口** |
| **C-5** | **「不可算」哨兵** | `−1` 还是 `NaN` | §3.1.2 |
| **C-6** | **是否补 `damageRule`**（F8）／**是否补拟合点数+外推距离**（F9） | 补／不补（不补则须登记为另批） | §1.F8 / §1.F9；队列判据 ① 未列 |
| **C-7** | **是否同批补登 22 篇 A-nnn**（`XfFatigueResult` 漏 `structSize`） | 补／不补 | §1.F6 |
| **C-8** | **保守性「表」与队列判据不等价** | 接受「位掩码」为 §12.2 的等价物（则须在正本/散文登记「区间另批」）／坚持「表 + 区间」 | F2 + `queue.json:5229` ① |

### 5.2 风险登记（**建议**写进批 C 的验收）

| 风险 | 影响 | 缓解（**建议**） |
|---|---|---|
| **旧调用方静默越界**（无 `structSize`） | 旧头 `sizeof`=64，新实现写 296/304 B ⇒ **写穿调用方缓冲**，无运行期信号 | 采 S-2（`structSize` ⇒ `XF_BAD_PARAM` 拒收）＋ `BREAKING-CHANGES.md` 记一条 ＋ 强制重编 |
| **三档槽位填不满**（σ_UTS/σ_YS 未进公共面 ⇒ 见 N2） | 三档全为 `−1` ⇒ 结构扩了但**信息增量为零** | 与 `FATIGUE-MEAN-STRESS` **合批**；否则**先不扩三档**（只扩结构不填值 = 假增量） |
| **「不可算」被误读成 0** | `S_g = 0` 会被读成「无网格依赖」 | 哨兵统一 `−1` ＋ 散文写死 ＋ 单测断言 |
| **保守性掩码的位序漂移** | §12.2 表一旦增删行，掩码语义静默错位 | 位序**逐条**写进字段注释（§3.2.4）＋ 建议加 `XfFatigueConservItem` 枚举（**本报告未列入草案，待裁**） |
| **枚举追加改写既有 `EN` 条目** | `abi --check` 判红（预期内） | 同批重基线；**不**改既有成员的尾随注释 |
| **与载体下沉不同批** | ABI 重基线两次 | 裁定 138 已定「合一批」⇒ 严格执行 |
| **新增枚举触发 `plancheck` P005/P006** | 门禁判红 | 同步 `Fatigue.h` 导出清单（`plancheck` 双向） |
| **行尾长 / 盒式头宽度** | `lint` / `matrix_geom` 判红 | 追加段注释控制在既有行宽内（`Fatigue.h` 既有行宽约 70–80 列） |

### 5.3 ABI 基线增量（**实测**，非估算）

> ⚠ **本节全部数字为实测**（隔离树 + `tools/abi.py` 快照比对 + `g++` 探针），复现命令见 §6.3/§6.4。
> **基线**：2641 **行** / 2179 **条 ABI 条目**（`FL` 1242 / `EN` 487 / `FN` 450）。

| 变体 | `sizeof` | ABI 总条目 | Δ`FL` | Δ`EN` | Δ`FN` | 被**改写**的既有条目 |
|---|---|---|---|---|---|---|
| **S-1 + 甲 + 枚举追加** | **296 B** | **2671**（+30） | **+14** | **+9** | **0** | **1**（`EN XfMeanStressKind.XF_MEAN_USER = 4` 的条目文本） |
| **S-2 + 甲 + 枚举追加** | **304 B** | **2673**（+32） | **+16** | **+9** | **0** | **1**（同上） |
| S-1 + 乙（仅掩码） | **136 B** | 2653（+12） | +12 | 0 | 0 | 0（此行**未加**枚举） |
| S-1 + 丙（行类型） | **448 B** | 2657（+16） | +16 | 0 | 0 | 0（此行**未加**枚举） |

⚠ **口径说明（避免误读）**：

- 上表第 1、2 行**含**枚举追加（`XfMeanStressKind` +2 成员、新枚举 2 个类型）；
  第 3、4 行**只含结构体扩**（便于把「保守性形态」的代价单独隔离出来）。
- `abi.py` 的漂移诊断用**集合差**（`tools/abi.py:677-680`）⇒ **文本完全相同的 `FL` 行会折叠**
  ⇒ 丙形态实测「+15/−0」而 `FL` 条目实增 **16** ⇒ **以 `FL` 条目数为准，别以集合差为准**。
- 枚举追加导致的那 **1 条被改写的既有 `EN` 条目**，机理见 §1.F7（`ENUM_RE` 按 `,` 切分 ⇒ 末位成员的尾随注释会「粘」到下一项）。
- **总条目数 ≠ 破坏程度**：真正的破坏是 `sizeof` 64 → 296/304（**宿主可见**）。

---

## 6. 复现命令清单

> 全部命令在 **WSL** 里跑（`wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && …"`）。
> ⚠ **本报告未改动仓库任何文件**；下面第 2/3/4 条的命令会**写 `/tmp`**（隔离），不碰仓库。

### 6.1 逐条引用的复核（只读）

```bash
# 正本 §3.2 裁定 1~4（:138-:141）与修正公式表（:128-:132）
sed -n '128,141p' 'txt/XF/14_疲劳与寿命设计.md'
# 正本 §5.4 裁定 2（:419）与 §5.6（:441-450）
sed -n '400,405p;419p;441,450p' 'txt/XF/14_疲劳与寿命设计.md'
# 正本 §12.1（:1010-1012）、§12.2 表（:1016-1027）、裁定（:1029-1033）、§12.3（:1042-1044）
sed -n '1010,1044p' 'txt/XF/14_疲劳与寿命设计.md'
# 正本 §1.3 分层（:59-65）、§14.2 规定（:1136-1142）、ADR（:1243-1253）、风险（:1289）
sed -n '59,65p;1136,1142p;1243,1253p;1289p' 'txt/XF/14_疲劳与寿命设计.md'
# 正本 §3.5 数据卡（:219-235）与装载校验（:238-248）、§16.1（:1214-1224）、TBD-5（:1270）
sed -n '219,248p;1214,1224p;1270p' 'txt/XF/14_疲劳与寿命设计.md'

# 公共面：枚举、配置、结果结构、Defaults 散文、@warning、失败矩阵纪律
sed -n '98,104p;119,145p;151p;198,200p;286,300p' include/XF/Solver/Fatigue.h
# 公共面：真实实现的默认值与能力边界
sed -n '420,432p;548,557p' src/Solver/Fatigue/Fatigue.cpp
# 22 篇 §2.1 与 A-nnn 登记表；21 篇 ADR
sed -n '31,53p;195,209p' 'txt/XF/22_接口先行与头文件冻结计划.md'
sed -n '838p;1181,1183p' 'txt/XF/21_架构决策记录.md'
# 裁定 139 的 G-11/G-12、G-4/G-5
sed -n '116,117p;123,124p' docs/DEFECTS/evidence/fatigue_family_ruling.md
# 裁定 138（载体下沉时机）/ 142（G-11 散文降级）/ EN 注释即契约
sed -n '3392p;3394p;3469p' docs/DEFECTS/D-10-dense-rulings.md
# 队列：批 C-2 派工、批 C-2 实现项、批 C-1（平均应力）
sed -n '5209,5234p;5259,5281p;5578,5599p' docs/BACKLOG/queue.json

# 「无既有可复用枚举」的负向证据（全域 0 命中）
grep -rn 'Miner\|MINER\|damageRule\|DamageRule\|conserv\|Conserv' include/
# 「XfFatigueResult 未登记 A-nnn」的负向证据
grep -n 'XfFatigue' 'txt/XF/22_接口先行与头文件冻结计划.md'   # → 无输出
# 「裁定 181 在 D-10 台账中不存在」的负向证据
grep -rn '裁定 181' docs/   # → 仅 queue.json:5583 一处引用，台账无正文
```

### 6.2 布局实测（`sizeof` / `offsetof`）

```bash
cat > /tmp/probe1.cpp << 'CPPEOF'
#include <cstdio>
#include <cstddef>
#include "XF/Solver/Fatigue.h"
int main() {
    printf("sizeof(XfFatigueResult) = %zu  alignof = %zu\n",
           sizeof(XfFatigueResult), alignof(XfFatigueResult));
    printf("  status        @ %zu\n", offsetof(XfFatigueResult, status));
    printf("  kind          @ %zu\n", offsetof(XfFatigueResult, kind));
    printf("  criticalFound @ %zu\n", offsetof(XfFatigueResult, criticalFound));
    printf("  _pad0         @ %zu\n", offsetof(XfFatigueResult, _pad0));
    printf("  lifeMin       @ %zu\n", offsetof(XfFatigueResult, lifeMin));
    printf("  lifeAtMax     @ %zu\n", offsetof(XfFatigueResult, lifeAtMax));
    printf("  damage        @ %zu\n", offsetof(XfFatigueResult, damage));
    printf("  safetyUsed    @ %zu\n", offsetof(XfFatigueResult, safetyUsed));
    printf("  planeAngle    @ %zu\n", offsetof(XfFatigueResult, planeAngle));
    printf("  hotElemId     @ %zu\n", offsetof(XfFatigueResult, hotElemId));
    printf("sizeof(XfFatigueConfig) = %zu\n", sizeof(XfFatigueConfig));
    printf("sizeof(XfFatigueCurve)  = %zu\n", sizeof(XfFatigueCurve));
    return 0;
}
CPPEOF
g++ -std=c++20 -I include /tmp/probe1.cpp -o /tmp/probe1 && /tmp/probe1
# 实测输出：sizeof=64 alignof=8；偏移 0/4/8/12/16/24/32/40/48/56；无尾随填充
```

### 6.3 ABI 基线与漂移诊断（只读）

```bash
python3 tools/abi.py --check --root .          # → abi: 快照一致（版本 0.2.0，2641 行 / 2179 条条目）
python3 tools/abi.py --root . | wc -l          # → 2641
python3 tools/abi.py --root . | grep -c '^FL '  # → 1242
python3 tools/abi.py --root . | grep -c '^EN '  # → 487
python3 tools/abi.py --root . | grep -c '^FN '  # → 450
```

### 6.4 变体 ABI/体积实测（**写 `/tmp`，不碰仓库**）

> 步骤：① 把 `include/` 与 `docs/ABI/XF_0.2.0-abi.txt` 拷到 `/tmp/xfc2a`；
> ② 按 §3.1.2 / §3.1.3 / §3.1.4 把变体文本打进 `/tmp/xfc2c_<tag>/include/XF/Solver/Fatigue.h`；
> ③ 跑 `abi.py --root` 与 `g++` 探针。

```bash
mkdir -p /tmp/xfc2a/docs/ABI
cp -r include /tmp/xfc2a/
cp docs/ABI/XF_0.2.0-abi.txt /tmp/xfc2a/docs/ABI/

# 变体树：把 §3.1.2 的字段清单 + §3.2 的枚举打进 /tmp/xfc2c_<tag>/include/XF/Solver/Fatigue.h
#   <tag> ∈ {jia(甲), yi(乙), bing(丙), v2jia(S-2+甲)}
cp -r /tmp/xfc2a /tmp/xfc2c_jia      # 打补丁后

# ① ABI 条目数
python3 tools/abi.py --root /tmp/xfc2c_jia | wc -l
python3 tools/abi.py --root /tmp/xfc2c_jia | grep -c '^FL '
python3 tools/abi.py --root /tmp/xfc2c_jia | grep -c '^EN '
# ② 门禁会怎么报（对比基线）
python3 tools/abi.py --check --root /tmp/xfc2c_jia
# ③ 体积
cat > /tmp/probe3.cpp << 'CPPEOF'
#include <cstdio>
#include "XF/Solver/Fatigue.h"
int main() { printf("sizeof(XfFatigueResult)=%zu\n", sizeof(XfFatigueResult)); return 0; }
CPPEOF
g++ -std=c++20 -I /tmp/xfc2c_jia/include /tmp/probe3.cpp -o /tmp/p3 && /tmp/p3
```

⚠ **上表 §5.3 的每个数字都是这样测出来的**（基线 2641 / `FL` 1242 / `EN` 487 / `FN` 450；
S-1+甲 2671、`FL`+14、`EN`+9、`sizeof`=296；S-2+甲 2673、`FL`+16、`sizeof`=304；
乙 2653 / `FL`+12 / `sizeof`=136；丙 2657 / `FL`+16 / `sizeof`=448）。

---

## 7. 未能独立验证的点（如实登记）

1. **未跑全仓构建与测试**：本报告**没有**执行 `cmake` / `ctest`（Windows 侧无 cmake/g++，且任务限定只读取证）。
   ⇒ **「扩字段后全仓仍能编过」未验证**。
2. **未跑其余门禁**：只在隔离树上跑了 `tools/abi.py`（`--check` 与 `--root`）。
   **未跑** `plancheck.py` / `matrix_geom.py` / `lint.py` / `deadopts.py` / `enccheck.py` / `prose_matrix_check.py`
   ⇒ ⇒ **「新增 2 个枚举类型会不会触发 `plancheck` P005/P006（导出清单双向）」未验证**；
   ⇒ ⇒ **「新增字段行会不会触发 `lint` 行宽 / `matrix_geom` 表几何」未验证**。
   （注：`Fatigue.h` 的失败矩阵块**本批不改**（码集合不变）⇒ `matrix_geom` 大概率无影响，但**未实测**。）
3. **`abi.py --accept` 的重基线结果未跑**：我只比对了「旧基线 vs 新快照」的**条目差**，
   **没有**实际执行 `--accept` 生成新基线文件 ⇒ ⇒ **重基线后基线文件的最终形态未验证**。
4. **宿主侧影响未量化**：XF 仓内**无** `XfFatigueResult` 的消费者（`tests/` 0 命中；`XfFatigue_Life` 仍是桩），
   但**仓外宿主有多少、是否硬编码了字段偏移，我无法知道** ⇒ ⇒ **破坏面未量化**。
5. **§3.1.2 的字段语义「建议」未经数值验证**：三档寿命的求解口径、保守性区间的计算方式、
   `S_g` 的两级网格流程都**属于实现期**，本报告**没有**任何数值原型。
6. **正本 §5.2「缺数据时只报缺数据」与 §3.5 装载校验 7 的「`XF_BAD_PARAM`」** 是否完全等价，我没有找到正本把两者显式连起来的句子
   ⇒ ⇒ 本报告按 §3.5 的码执行，**并把「两处口径的衔接」列为正本缺口（§4 N10）**。
7. **裁定 181 的正文我没读到**：`queue.json:5583` 说「D-10 裁定 181（G-5 拆批裁定 · 批 C-1 应力型先行 / 批 C-2 结果结构）」，
   但 `grep -rn '裁定 181' docs/` **只在 queue.json 命中一次** ⇒ **D-10 台账里没有裁定 181 的正文**
   ⇒ ⇒ 本报告对「批 C-1/C-2/C-3 的拆批边界」**只有 queue.json 的转述**可依据，**未与台账核对**。
8. **§5.3 的「1 条被改写的既有 `EN` 条目」是 `abi.py` 快照层面的现象**；
   我**没有**验证「若改用别的方式追加枚举成员（例如新建独立枚举类型）能否规避该改写」
   —— 理论上新建类型可规避 `XfMeanStressKind` 的改写，但**未实测**。
9. **未核查 `docs/DEFECTS/evidence/fatigue_family_wiring.md`（925 行）全文**：
   本报告只复核了它与 `fatigue_family_ruling_candidates.md` 的**行号漂移**（§8.3），
   **未逐条**复核其 15 条缺口的原始论证。
10. **本报告的「实测」全部在 WSL / g++（Linux x86-64）下取得** ⇒ **Windows / MSVC 下的 `sizeof` 与对齐未复核**
    （`int64_t` 与 `double` 的 8 字节对齐在两平台一致，但**未实测**）。

---

## 8. 与本任务 brief / 任务描述**不一致**之处（单列，不迎合）

### 8.1 brief 第 3 点问「正本要求**结果里带网格尺寸**还是别的形式」

**brief 的问法预设了「网格尺寸」是正本的要求**。**正本字面不是**：
`14_疲劳与寿命设计.md:419` 要求的是「**网格依赖等级**（`gridDependenceLevel`）」+「**网格敏感度指标**」；
`:448-450` 更进一步规定**单网格时只能给 `h/r₀`**。
⇒ **「结果里带网格尺寸」是公共面旧散文（已降级）曾经承诺的说法**，不是正本要求本身。
（→ 报告 §1.F3）

### 8.2 brief 第 6 点说「`include/XF/Core/Status.h` 对「出参保持原值」的口径」

**实测：`Status.h` 里没有「出参保持原值」这句话。**
`Status.h`（318 行）只定义**码、严重级、段号、字符串化**（`Status.h:60`、`:63-68`、`:76-89`、`:96-97`、`:102-110`）。
「出参保持原值」的口径**在疲劳族头自己的失败矩阵块里**：
`Fatigue.h:286-287`「本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）」、
`Fatigue.h:299`「…**出参保持原值**」。
⇒ **brief 的归属指错了文件**；口径本身成立、位置在 `Fatigue.h`。（→ 报告 §1.F6、§2 T 列）

### 8.3 brief 隐含「既有取证文档的行号可直接引用」——**不成立（已漂移 +105 行）**

- `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md` 与 `fatigue_family_wiring.md`
  引用的 `14 篇` 行号是**裁定 143（PSD 落笔）之前**的版本：
  例如候选报告写 `14 篇:1147` 是 ADR-10、`14 篇:924-925` 是 §12.2 裁定；
  **当前**正本里 ADR-10 在 **1252**、§12.2 裁定在 **1029-1030** ⇒ **一律 +105 行**。
  **实测复现**：

  ```bash
  git show bdfd87f~1:'txt/XF/14_疲劳与寿命设计.md' | grep -n 'ADR-10\|寿命结果必须附带'
  # → 924: **XF 的裁定：寿命结果必须附带"保守性标记"表**…
  # → 1147: | ADR-10 | 寿命输出**分布 + 保守性标记表**，不是单值 | …
  grep -n 'ADR-10\|寿命结果必须附带' 'txt/XF/14_疲劳与寿命设计.md'
  # → 1029: **XF 的裁定：寿命结果必须附带"保守性标记"表**…
  # → 1252: | ADR-10 | 寿命输出**分布 + 保守性标记表**，不是单值 | …
  ```

- 同样地，候选报告引用的 `Fatigue.h:180-181`（旧 `@warning`）与 `Fatigue.h:23-25`（旧盒式头）
  指向 **rev3 的头**；**rev4 已把这两处散文改掉** ⇒ 当前 `Fatigue.h:198-200` 与 `:23-27` 的措辞**完全不同**。
  **实测复现**：

  ```bash
  git show 992c882~1:include/XF/Solver/Fatigue.h | sed -n '23,25p;180,181p'
  # → 「本层输出**带网格尺寸**的寿命，并在结果元数据」/「结果元数据**必须**带网格尺寸：…」
  sed -n '23,27p;198,200p' include/XF/Solver/Fatigue.h
  # → 「**当前** `XfFatigueResult` **无网格尺寸字段** ⇒ 本层**不**输出网格尺寸 ⇒ **调用方须自行记录**」
  ```

  ⇒ ⇒ **候选报告 §3.1（G-11）的「冻结头自相矛盾」结论对 rev3 成立、对 rev4 已不成立**
  （rev4 已完成 G-11 的散文降级）。

- ⚠ 另有一处**队列/候选报告的字段数笔误**：两处都写「`XfFatigueResult` **9 字段**」
  （`queue.json:5220`；`fatigue_family_ruling_candidates.md:655`），
  **实测是 10 个字段**（`status`/`kind`/`criticalFound`/`_pad0`/`lifeMin`/`lifeAtMax`/`damage`/
  `safetyUsed`/`planeAngle`/`hotElemId`）⇒ 若指「不含填充」则是 9 个。
  ⇒ **本报告一律按 10 个（含 `_pad0`）表述**。

### 8.4 brief 第 6 点把「`_pad0` 填充 / `int64_t hotElemId` 的对齐」当作**约束**列出

**实测**：`_pad0` 在偏移 12（把 4 个 `int32` 填到 16）；`hotElemId` 在偏移 56（**8 对齐，无需补**）；
**结构体末尾无尾随填充**，`sizeof` = 64 = 56 + 8。
⇒ ⇒ **「只增不改」的追加位置就是偏移 64**，既有字段偏移一个都不动。（→ 报告 §1.F6）

### 8.5 brief 第 7 点「核清**不需要新增状态码**这件事是否成立」

**成立**，但**有前提**：① 缺数据 ⇒ `XF_BAD_PARAM`（正本 `:141` + `:248`）；
② 能力未落地 ⇒ `XF_NOT_IMPLEMENTED`（`Fatigue.h:290`）；
③ 网格告警 ⇒ `XF_DIAG_WARNING`（**诊断级，不占状态码号段**，`Core/Diag.h:52`）。
**前提**：不引入**新的失败语义**；若将来要区分「缺数据」与「参数非法」，则需重裁。

### 8.6 brief 未列、但正本**明文要求**进结果面的两条

① **§12.1「必须在结果中注明所用规则**（`damageRule = MINER`）」（`14 篇:1011`）—— 见 §1.F8；
② **§14.2 规定 1「外推的**拟合点数**（默认 3）与**外推距离**必须写入结果」（`14 篇:1140`）—— 见 §1.F9。
⇒ ⇒ 队列的 acceptCriteria ①（`queue.json:5229`）**也漏了这两条** ⇒ 建议一并补入 C-6 裁点。

### 8.7 brief 未列、但**决定本批 ABI 性质**的一条

**`XfFatigueResult` 没有 `structSize` 首字段**（对照同头的 `XfFatigueCurve` / `XfFatigueConfig` **都有**）
⇒ 按 `22 篇:39-53` + `21 篇:838` 的 XF 纪律，追加字段**必然**是破坏性变更，
而**没有 `structSize` ⇒ 旧调用方不会被「大声拒绝」，而是静默越界写**；
且 22 篇 §2.1 要求把漏打 `structSize` 的结构体登记为 A-nnn，**登记表（末条 A-116）里没有它**。
⇒ 这是本报告**最重要的单条发现**（§1.F6 / §3.1.4 / §5.1 C-1 / §5.1 C-7）。

### 8.8 本报告与候选报告 §3.2 结论**一致但口径更严**的一处

候选报告 §3.2（`fatigue_family_ruling_candidates.md:700`）结论：
「`XfFatigueResult` 只需承载 **三档修正寿命（3 个 double）+ 保守性标记（位掩码/标志位）**」。
**本报告的差异**：正本 §12.2 要求的是「**表**」且**含寿命区间**（`:1029-1030`）⇒
**「位掩码」不是 §12.2 的等价物** ⇒ 候选报告与队列判据（`queue.json:5229` ①）**都少了一半要求**。
⇒ 本报告把它列为**裁点 C-8**，并把三种承载形态的**实测**代价摆出来（§3.1.3）。

---

## 9. 关联

`include/XF/Solver/Fatigue.h`（rev4 · 工作区）· `include/XF/Core/Status.h` · `include/XF/Core/Diag.h` ·
`include/XF/Post/Result.h` · `include/XF/Post/Derived.h` · `src/Solver/Fatigue/Fatigue.cpp` ·
`src/Solver/Fatigue/Stub.cpp` · `txt/XF/14_疲劳与寿命设计.md` · `txt/XF/22_接口先行与头文件冻结计划.md` ·
`txt/XF/21_架构决策记录.md` · `docs/DEFECTS/D-10-dense-rulings.md`（裁定 138 / 139 / 142 / 143） ·
`docs/DEFECTS/evidence/fatigue_family_ruling.md`（裁定 139 执行件） ·
`docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md` · `docs/DEFECTS/evidence/l8_l9_layer_conflict.md` ·
`docs/BACKLOG/queue.json`（`FATIGUE-RESULT-STRUCT` / `FATIGUE-RESULT-STRUCT-DESIGN` / `FATIGUE-MEAN-STRESS`） ·
`tools/abi.py`（`ENUM_RE:134` · 快照:446-455 · 漂移诊断:672-688）
