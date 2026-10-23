# L8 第 3′ 步 子项②：疲劳族（`Fatigue`）写 ctx fault 槽 —— 成对判定 + 故障（`L8-FAM-FATIGUE-VERDICT`）

> **本项只改 5 个文件**（`src/Solver/Fatigue/Fatigue.cpp` · `include/XF/Solver/Fatigue.h` ·
> `src/Solver/SolverInternal.h`（**仅追加** `XF_FAMILY_FATIGUE` 槽的族内工作面）·
> `tests/Unit/Solver/TestFatigue.cpp` · 本证据文档）⇒ **公共面零变化**（纯散文）⇒
> **ABI 快照零漂移**；**未改** `src/CMakeLists.txt` / `tests/CMakeLists.txt` /
> `docs/ABI/` / `docs/BACKLOG/queue.json` / `docs/DEFECTS/D-10-dense-rulings.md` /
> `src/Solver/Analysis/Analysis.cpp`（**接线与摘桩归负责人**）。
>
> **取证基线**：仓库 `/mnt/e/MiniMax/XF`，隔离树 = `git archive HEAD`（提交 `a3ae705` 的树）
> ⇒ 落 `build/_fatigue_iso1/` ⇒ **别人的在途改动不污染本项读数**（仓库工作树当时有
> Linalg 批次（W34/W35/W36）的**未提交**改动，其 `src/Linalg/Iter/Iter.cpp` 在
> GCC 15.2 下触发 `-Werror=comment` ⇒ **仓库树当时编译不过** ⇒ 故取隔离树）。
> 测量脚本落 `build/_fatigue_{gate,gates,mutate,mutate.py,cols}.{sh,py}`（`build/` 已
> 在 `.gitignore` ⇒ 不进版本库）。

---

## 0. 结论速览（各一句）

1. **疲劳族的步入口 `XfFatigue_Life` 现在每次返回 `XF_OK` 都写一次成对判定**
   （裁定 78 的 D9）：收敛写「已收敛」+ **故障为空**；「算不出寿命」写「合法终止
   （无解）」+ **有判别类别**的结构化故障 ⇒ 宿主用 `XfSolver_AskVerdict` **成对读回**。
2. **判定写在「该分析自己的层内上下文」里**（故障槽在 ctx 偏移 0）—— 这是本单最关键的
   一处口径：疲劳族入口的 `ctx` 形参是**循环历程载荷**（`XfFatigueLoad*`）⇒ **不是**层内
   上下文 ⇒ ⇒ 载荷里的**分析句柄**是唯一的诚实来源 ⇒ 由它借出该分析的 ctx ⇒ ⇒ 族写的
   判定落在**分析层步驱动读回的那一个槽**里（`Analysis.cpp` 的 `RunStep` 用的是同一个
   `&impl->ctx`）⇒ ⇒ **编排路径天然对得上，公共面零变化**。
3. **裁定 106 的族层翻译义务已兑现**：族**不把 MATH 段码返给编排层** —— 「曲线外推等
   算不出来」一律走**判定 + 故障**通道（出参里的哨兵 `−1` 保留）⇒ 编排层拿到的是
   `XF_OK` + 判定，而不是外泄的段码（与裁定 95 的 `IsNumericFailureCode` 白名单口径一致）。
4. **族私有状态走 `XF_FAMILY_FATIGUE` 槽**（`XfFatigueState`，**只取不建** ⇒ 族不分配不
   释放）⇒ 族内评估计数**经公共故障的 `tryNums` 字段对宿主可见**（这是私有槽在本族
   唯一的公共可见口径 ⇒ 也是「私有状态走槽」这条判据的**可观察**载体）。
5. **公共面零变化 ⇒ ABI 零漂移**：本波只改散文（矩阵块两行的码集合按「逐行对齐」口径
   订正）⇒ `abi.py --check` 与基线**逐条一致**（**仓库真实树同读数** ⇒ **不需要重基线**）。
6. **诚实边界（未做、登记在案）**：① **编排接线**仍缺**循环谱**的诚实来源（曲线名已由
   负责人裁定解决）⇒ 接线归负责人；② `XfFatigue_Damage`（**无 ctx 形参**）仍以
   `XF_MATH_DOMAIN` 表达曲线外推 ⇒ 它**不在编排路径上** ⇒ 不构成裁定 106 的外泄；
   ③ `XfFatigue_Defaults` / `XfFatigue_Damage` / `XfFatigue_CriticalPlane` **不参与判定
   通道**（前两者无 ctx；第三者的 ctx 按裁定 139 不消费）⇒ **不伪造 ctx 通道**。

---

## 1. 设计与口径（逐条 · 含「为什么不那样做」）

### 1.1 判定写在哪个 ctx（★ 本单最关键的一处口径）

| 方案 | 做法 | 代价 | 结论 |
|---|---|---|---|
| **甲（采信）** | 载荷里的 `analysis` 句柄 ⇒ `XfSolver_AskCtx` 借出**该分析自己的** ctx ⇒ 判定写它的故障槽 | **公共面零变化**（不改任何签名/结构体） | **采信** |
| 乙 | 把 `XfFaultCtx` 塞进 `XfFatigueLoad` 的首字段（让它当层内上下文） | **改公共结构体布局 ⇒ ABI 变更**；且载荷与 ctx 两种角色混在一个结构里 | 不做 |
| 丙 | 把 `ctx` 形参改回「层内上下文」，载荷另找入口 | **改冻结头语义** + **新增公共面**（载荷的传递通道）⇒ 与「零变化」冲突 | 不做 |

- **甲的关键性质**：分析层步驱动读回的槽（`RunStep` 的 `XfSolver_AskVerdict(ctx, &v)`，
  `ctx = &impl->ctx`）**就是**族写的那个槽 ⇒ ⇒ **编排路径不需要任何额外搬运**。
- **诚实性**：`XfFatigue_Life` 本来就**必须**有一个活着的分析（取分析级曲线表）⇒ ⇒ 借
  ctx 不引入新的前置条件；分析已销毁 ⇒ 曲线查表先失败（`XF_STALE_HANDLE`）⇒ 既有行为
  逐字不变。
- **跨分析隔离**：一分析一 ctx ⇒ 判定**不跨分析串台**（单测 `CaseLifeVerdictPrivateState`
  实测：A 分析计数 1、2；B 分析从 1 起）。

### 1.2 判定语义（收敛 / 不收敛）

| 情形 | 返回码 | 判定 | 故障 | 出参 |
|---|---|---|---|---|
| 所选口径**算出了寿命** | `XF_OK` | `XF_STEP_CONVERGED` | **空**（与判定不矛盾） | 正常值 |
| **算不出寿命**（等效幅值出 S-N 曲线定义域 / 低于疲劳极限 / 谱里没有循环 / 所选平均应力修正不可算） | `XF_OK`（**不是**状态码） | `XF_STEP_TERM_NOSOLUTION` | **有判别类别**的结构化故障 | 哨兵 `−1` |
| 参数非法 / 能力未落地 / 分析已销毁 / 曲线不自洽 | 对应状态码 | **不写**（非 `XF_OK` 返回不写判定） | — | **保持原值** |

- **为什么「算不出寿命」不是失败**：数值上「算不出来」**不是状态码**（XF 总则）⇒ 既有
  契约（哨兵 `−1` + `XF_OK`）**逐字保留** ⇒ 本波**只加**一条「为什么」的通道 ⇒ **判据
  只变严，不变松**。
- **为什么判定用 `XF_STEP_TERM_NOSOLUTION`**：它是既有枚举里语义最贴的一个（「未达目标
  → 合法终止」），且**同族先例**（`Fluid` 族的不收敛判定用同一个值）⇒ 不自造枚举。

### 1.3 故障类别与建议动作的映射（诚实登记）

| 故障字段 | 取值 | 理由 |
|---|---|---|
| `code` | `XF_CONV_F_PLASTIC_REMAP` | 根因 = **材料层求值失败**（S-N 曲线在该等效幅值处无定义）⇒ 取枚举里语义最贴近的「材料层」类别。⚠ **本族无塑性返回映射** ⇒ 本族**只取其「材料层求值失败」的语义**（**登记**，非隐瞒） |
| `action` | `XF_ACT_REVIEW_MATERIAL` | 与根因**逐字对应**：「检查材料曲线（单调性/软化段）」⇒ 动作 = 换曲线 |
| `contactMode` | `XF_CMODE_NONE` | 与接触无关 |
| `residRatio` | 相对欠量（超出/低于判据边界的相对幅度；无 ⇒ 0） | 与 `Transient` / `Heat` / `Fluid` 同款口径 |
| `residTolerance` | `0.0` | 判据 = 「等效幅值 ∈ 曲线定义域」⇒ **零容差** |
| `iterNums` / `maxIterNums` | `0` | 本族**无迭代** ⇒ **不编造**迭代数 |
| `incSize` | `0.0` | 本族**无增量**语义 |
| `dominantDofNums` / `elementMinJac` / `contactPairNums` | `0` | 无场 / 无网格 / 无接触 ⇒ **不可知 ⇒ 0**（不是「测得为 0」） |
| `stepId` / `incId` | `-1` | 族不知道步级记账 ⇒ 交给分析层**二次合并**（裁定 78 的报告口径） |
| `tryNums` | **族内累计评估次数** | 本族**无增量尝试**语义 ⇒ 填族内计数（分析层步末会二次合并覆盖它）⇒ **这是私有槽计数的唯一公共可见口径** |
| `actionHint` | ASCII 短句 | 说明**为什么**算不出来（定长 96 字节 ⇒ ASCII，不涉编码） |

> ⚠ **类别映射是本单唯一「借用既有枚举」的地方**（枚举在冻结头 `Convergence.h` 里，本单
> **无权新增**）⇒ 该映射已在此**显式登记**，供负责人复核（若认为 `PLASTIC_REMAP` 的语义
> 不可借用，**改一处常量 + 一条注释**即可）。

### 1.4 族私有状态（`XF_FAMILY_FATIGUE` 槽）

- `XfFatigueState`（**内核私有头** `src/Solver/SolverInternal.h`）**末尾追加**三个族内工作面
  字段：`lifeEvalTotal` / `notComputableTotal` / `lastLife`（**追加在 `entries[]` 之后** ⇒
  既有字段偏移逐字不动 ⇒ 表布局只**增长**）。
- ⚠ **只放族内工作面，不放诊断**（裁定 78 的 D8）：判定与故障**只**住在 ctx 的公共故障槽
  ⇒ **不出现第二份诊断事实源**。
- 取用方式：`XfSolver_AskFamilyState(&ana, XF_FAMILY_FATIGUE, 0, &raw)` —— **只取不建**
  （`create = 0`）⇒ **族不分配、不释放**（分配点唯一在分析层）⇒ ⇒ 槽不在 ⇒ 明确
  `XF_NOT_IMPLEMENTED`（**不伪造一个「零状态」继续算**）。
  ⚠ **为什么能「只取不建」**：分析级曲线表就住在**同一个块**里 ⇒ 取曲线成功 ⇒ 槽必已存在。

### 1.5 裁定 106 的族层翻译义务（兑现方式）

- 义务原文（裁定 106 ③）：「真 3′ 三族落地时**必须**在族层把 L1 的 MATH 段码翻译掉
  （否则该码会从编排层原样外泄 ⇒ 与裁定 95 的白名单口径一致）⇒ **不写进散文，进实现批次
  的验收清单**」。
- 本单的兑现：① 编排路径上的族入口是 `XfFatigue_Life` ⇒ 它**不返任何 MATH 段码**
  ⇒ 「算不出来」一律 `XF_OK` + 判定 + 故障；② **单测显式咬住**（`CaseLifeVerdictNotComputable`
  断言返回码 `== XF_OK` **且** `!= XF_MATH_DOMAIN`）⇒ ⇒ 变异 M5（故意让族返
  `XF_MATH_DOMAIN`）⇒ **failed=14** ⇒ 判据**有牙齿**；③ 该义务**不写进散文**（散文只承载
  可观察契约）—— 只在本证据文档与实现注释里登记。
- ⚠ **残留（登记）**：`XfFatigue_Damage`（**无 ctx 形参** ⇒ 物理上无法写判定）仍以
  `XF_MATH_DOMAIN` 表达曲线外推 ⇒ 它是**宿主直调的族级入口、不在编排路径上** ⇒ 不构成
  外泄 ⇒ **本单不动**（其散文与矩阵**逐字未改**）。

### 1.6 公共面：零 ABI

- 本波对 `include/XF/Solver/Fatigue.h` 的改动**只有散文**（文件头说明 + 4 个入口的
  `@return`/`@note` + 失败矩阵块的两行码集合 + 共同纪律）⇒ **接口 / 结构体 / 枚举成员 /
  宏一字未动** ⇒ **ABI 快照零漂移**（`abi.py --check` 与基线逐条一致，见 §2.3）。
- **失败矩阵块的两行订正**（按裁定 110 的 Fluid 先例「逐行对齐」口径）：
  `XfFatigue_Defaults` 与 `XfFatigue_Damage` 两行删去**前瞻性**的 `XF_NOT_IMPLEMENTED`
  —— 这两个入口的**真实实现从不返回该码** ⇒ **不承诺永不返回的码**；其余四行的码集合
  与散文**逐条一致** ⇒ ⇒ `prose_matrix_check` 对本头 **0 命中**（基线为 6 条：PM002 ×2
  + PM004 ×4）。
- ⚠ **连带**：裁定 156 ⑥ 的「每行一律列 `XF_NOT_IMPLEMENTED`」在本头**按逐行对齐口径**
  执行（已在共同纪律段**明写**口径与理由）⇒ 若负责人认为应保留「一律列」⇒ **改回两行
  即可**（代价：散文↔矩阵回到 PM004 ×2 的已知约定，本头命中数 0 → 2）。

---

## 2. 实测（命令 + 输出摘要）

### 2.1 单测

- 基线（HEAD，隔离树）：`asserts=222 failed=0`
- 本波后：`asserts=283 failed=0`（**+61** 断言 · 新增 3 个用例）
- 复现：

```bash
cd build/_fatigue_iso1
cmake --build build/dev --target xf_tests_solver_fatigue -j 8
./build/dev/tests/xf_tests_solver_fatigue        # ⇒ [Unit/Solver/Fatigue] asserts=283 failed=0
```

### 2.2 隔离变异（**5 组** · 每组单独施加 ⇒ 变红 ⇒ 撤销 ⇒ 回绿）

| 组 | 变异（只改隔离树副本） | 咬红的判据 | 实测 |
|---|---|---|---|
| **M1** | 收敛路径**不写判定** | 「每次返回 `XF_OK` 都写一次判定」（收敛侧） | `asserts=283 failed=3` |
| **M2** | 不收敛路径**不写判定** | 同上（不收敛侧）+ 故障成对读回 | `asserts=265 failed=13` |
| **M3** | 故障 `code` 改 `XF_CONV_F_NONE` | 故障**有判别类别**（否则 `ReportVerdict` 拒收 ⇒ 族必须返 `XF_BAD_PARAM`） | `asserts=265 failed=25` |
| **M4** | 族私有计数被**写死**（不读族私有槽） | **私有状态走 `XF_FAMILY_FATIGUE` 槽**（`f2->tryNums == 2`） | `asserts=283 failed=1` |
| **M5** | 族把 **MATH 段码**直接返给编排层 | **裁定 106 的族层翻译义务**（`st == XF_OK` 且 `st != XF_MATH_DOMAIN`） | `asserts=283 failed=14` |
| 撤销 | 全部还原 | — | `asserts=283 failed=0` |

- ⚠ **M2 / M3 的断言数 265（比基线少 18）不是崩溃**：那是「故障指针为空 ⇒ 空守卫分支
  **未进入**」⇒ 退出码 1（正常失败报告）⇒ **探针在断言失败后不解引用空指针**（探针
  纪律：失败报告不得被截断）。
- 复现：`bash build/_fatigue_mutate.sh`（脚本落 `build/` ⇒ 不进版本库）。

### 2.3 门禁（隔离树 · 逐条实测 · 全部 EXIT=0）

| 门禁 | 实测输出 |
|---|---|
| `abi.py --check` | `快照一致（版本 0.2.0，2688 行 / 2213 条条目）` ⇒ **ABI 零漂移**（**仓库真实树同读数**：`REAL_ABI_EXIT=0` ⇒ **不需要重基线**） |
| `abi_ptr.py --check` | `指针字段契约一致（版本 0.2.0，148 条槽位 / 50 个结构体）` |
| `failmatrix.py` | 违规 **0**（打印的 3 条是**既有登记行**：`XF_SOLVER_NO_STEP` / `XF_SOLVER_COSI_MODEL_FAIL` ⇒ 与本族无关） |
| `prose_matrix_check.py` | **本族 0 命中**（基线 6 条：PM002 ×2 + PM004 ×4）· 全仓 `PM001 0`（基线 0）· `PM002 13→11` · `PM004 306→302` ⇒ **本族零缺口** |
| `matrix_geom.py --check` | `发现 0 处违规（0）`（两行码集合缩短 ⇒ **列位复原**，码列起点 29 / 出参列 99 逐字不变） |
| `enccheck.py` | `扫描 410 个文本文件，发现 0 处（替换字符 0 · 非 UTF-8 0）` |
| `lint.py` | `扫描 236 文件，发现 0 处` |
| `plancheck.py` | `扫描 199 文件，发现 0 处`（⚠ 见下方「盒式头窗口」注） |
| `deadopts.py` | `违规 0 处（0）；已登记 23 处`（登记项**不是豁免**；本族**无新增登记**） |
| `gen_stub.py --check` | `桩同步问题 0 处；公共头契约缺口 0 处`（真实实现 250 / 桩 231） |
| `unimplscan.py` | `[U002] 已有非桩实现的入口 217 个`（**不是**缺陷提示；本族入口早于本波即为真实实现） |
| `depscan.py` | `发现 0 处违规（软阈告警 1 处：include/XF/Solver 文件数 17 > 12 ⇒ **既有**） |

> ⚠ **盒式头窗口（`plancheck` P004 ⇒ 踩过一次，已修）**：`P004` 的判据是**盒式头字段
> （依赖/导出/不变量/线程）必须落在文件的前 46 行内** ⇒ 本波三处盒式头的**说明区**
> 加长后把字段顶出窗口 ⇒ 首轮 `plancheck` 报 **3 处 P004**（`Fatigue.h` /
> `Fatigue.cpp` / `TestFatigue.cpp`）⇒ ⇒ 处置：把详版**移入变更记录**（变更记录在字段
> 之后 ⇒ 不占窗口）⇒ 复跑 `plancheck` **0 处** ⇒ **判据只收紧、没放宽**（未改门禁、
> 未改判据、未动他人文件）。

---

## 3. 诚实边界与未完成项（登记 · 不假装覆盖）

1. **编排接线未做**（归负责人）：`Analysis.cpp` 的 `XF_STEPKIND_FATIGUE` 分派仍走「后端未接
   入」⇒ ① 接线**仍缺循环谱的诚实来源**（曲线名已由负责人裁定解决；**循环谱**仍需
   来源）；② 接线时**必须**在本族入口的 `ctx` 形参处传**载荷**（`XfFatigueLoad*`）——
   ⚠ **不是**传层内上下文（族内部会由载荷里的分析句柄借出该分析的 ctx）⇒ 接线适配器
   需构造 `XfFatigueLoad{analysis = 本分析句柄, spectrum = 循环谱}`。
2. **`XfFatigue_CriticalPlane` 不参与判定通道**：它的 ctx 按裁定 139 **不消费** ⇒ 物理上无
   诚实来源 ⇒ **不伪造 ctx 通道**（同族先例：`XfTransient_ApplyDamping`）。
3. **`XfFatigue_Defaults` / `XfFatigue_Damage` 不参与判定通道**（原型**无 ctx 形参**）。
4. **两个生成桩入口**（`XfFatigue_RegisterCurve` / `XfFatigue_AskCurve`）：本波在
   `XfFatigue_RegisterCurve` 的 `@return` 里**明写**「当前是生成桩 ⇒ 实际恒返
   `XF_NOT_IMPLEMENTED`」⇒ ⇒ **摘桩时需同批订正该 `@return`**（负责人接线批）。
5. **矩阵块口径**：裁定 156 ⑥ 的「每行一律列 `XF_NOT_IMPLEMENTED`」在本头按**逐行对齐**
   执行（理由见 §1.6）⇒ 若负责人要求保留「一律列」，改回两行即可。

---

## 4. 复现命令（全部在 WSL `Ubuntu-26.04` 下执行）

```bash
cd /mnt/e/MiniMax/XF
# ① 隔离树（HEAD）+ 叠加本波 4 个文件
mkdir -p build/_fatigue_iso1 && git archive HEAD | tar -x -C build/_fatigue_iso1
cp src/Solver/SolverInternal.h  build/_fatigue_iso1/src/Solver/SolverInternal.h
cp src/Solver/Fatigue/Fatigue.cpp build/_fatigue_iso1/src/Solver/Fatigue/Fatigue.cpp
cp include/XF/Solver/Fatigue.h  build/_fatigue_iso1/include/XF/Solver/Fatigue.h
cp tests/Unit/Solver/TestFatigue.cpp build/_fatigue_iso1/tests/Unit/Solver/TestFatigue.cpp
# ② 编译 + 单测
cd build/_fatigue_iso1 && cmake --preset dev
cmake --build build/dev --target xf_tests_solver_fatigue -j 8
./build/dev/tests/xf_tests_solver_fatigue        # ⇒ asserts=283 failed=0
# ③ 门禁
python3 tools/prose_matrix_check.py --root .     # ⇒ 本族 0 命中
python3 tools/matrix_geom.py --root . --check    # ⇒ 0 违规
python3 tools/abi.py --check                     # ⇒ 与基线逐条一致
# ④ 隔离变异
bash /mnt/e/MiniMax/XF/build/_fatigue_mutate.sh  # ⇒ 5 组各自变红；撤销后 283/0
```
