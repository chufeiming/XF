# markdown 表格「未转义裸竖线」全仓普查（审计件 · 只出表不改表）

> **本件只做审计，不改任何既有 markdown**：§4 逐处给出「文件:行 + 原文 + 建议修法」，**修与否由主审裁定**；本轮写面**仅本文件 1 个新文件**。

> **记号约定**：本篇用 `│`（U+2502）代表 **ASCII 裸竖线 U+007C**；**转义写法**「反斜杠 + `│`」在原文里保留原样（`\|`）。

## §0 摘要

| 项 | 读数 |
|---|---|
| 普查范围 | **168** 份 markdown（`git ls-files "*.md"`）· 提交 `5982568` |
| 表格总数 | **2647** 张 · 表行 **24756** 行 |
| **缺陷总数** | **116** 处 = 过切 **94**（高：切断 ⇒ 内容被丢弃）+ 表头失配 **6**（高：整表不渲染）+ 欠列 **16**（低：补空格） |
| 过切（**本项缺陷**：裸竖线 ⇒ GFM 切分 ⇒ 内容丢失） | **94** 处 · 涉及 **44** 份文件 · 真渲染器确认 **94/94** |
| 转义竖线误报 | **0**（阴性对照见 §2） |

**一句话结论**：全仓 **94** 处表格行含未转义裸竖线，每处都把单元格从中间切断、被切断的尾部内容**被 GFM 静默丢弃** ⇒ **渲染后列数不变 ⇒ 只看列数发现不了**；另有 **6** 处表头失配导致**整张表不渲染**（后果更重，但非裸竖线）。


## §1 口径 · 范围 · 复算依据（数字三件套）

| 维度 | 口径 |
|---|---|
| **来源** | 本轮实测；隔离副本 = `git worktree add /tmp/xf-mdpipe/wt2 5982568`（提交 `5982568`） |
| **基线漂移** | 开工基线 = `ef6a7e1`；交稿时主树已推进到 `5982568` ⇒ **按新提交重扫**；两次 finding 集合差异 = **新增 4 处 / 消失 0 处**（新增 `docs/DEFECTS/D-10-dense-rulings.md:5433`、`docs/DEFECTS/D-10-dense-rulings.md:5439`、`docs/DEFECTS/D-10-dense-rulings.md:5445`、`docs/DEFECTS/D-10-dense-rulings.md:5453`）；**过切 94 处逐字未变** |
| **范围口径** | ① 该提交下**全部被 git 跟踪的 `*.md`**（**168** 份）；② 含 `docs/**`、`txt/XF/**`、根 `*.md`；③ 不含 `build/`（gitignore，工作副本内不存在）、不含未跟踪文件 |
| **表格定义** | GFM 表 = 表头行 + 分隔行 + 0..n 个表体行；**列数以分隔行为准**（GFM：分隔行定义列数，表头格数必须与之相等） |
| **切分口径** | **只按未转义的竖线切分**；转义写法（反斜杠 + `│`）= 字面竖线、**不切** ⇒ 与 `tools/cov_anchor.py:45-48`、`txt/XF/18_功能覆盖矩阵.md:633` 的负向后顾正则**同口径** |
| **排除 / 复算命令** | 围栏代码块（``` / ~~~）内的行不参与普查；复算命令见 **§9**（自包含脚本，标准库 + git，仓内可跑） |


## §2 ★ 量具自证（判据②：先证明审计脚本认识转义写法）

### 2.1 合成阴性对照（脚本自证，`SELFTEST_RC = 0`）

```
| 列 A | 列 B |
|---|---|
| `max\|Δ\|` | 转义竖线（应判绿） |
| `max|Δ|` | 裸竖线（应判红） |
```

⇒ 实测：转义行 **2 格（判绿）** · 裸竖线行 **4 格（判红）** ⇒ **转义竖线不算缺陷**。

### 2.2 ★ 真渲染器对照（`markdown-it` 3.0.0 · `gfm-like` 预设 · 独立于本脚本）

```
样本 1  | `max\|Δ\|` | 正常 |        ->  <td> = ['max|Δ|', '正常']  2 格  ✅ 不切
样本 2  | `max|Δ|`     | 正常 |        ->  <td> = ['`max', 'Δ']      2 格  ❌ 切断，尾部被丢弃
样本 3  | max|Δ|       | 正常 |        ->  <td> = ['max', 'Δ']       2 格  ❌ 切断，尾部被丢弃
```

⇒ ★ **两个决定性事实**：① **代码跨（inline code）不保护竖线** ⇒ 公式里的绝对值、反引号里的竖线**都必须转义**；② **渲染后列数不变**（GFM 丢弃多余格而非补列）⇒ **「列数不一致」不是可靠检出信号**，本审计在**源码层**比对「正文行格数 vs 分隔行格数」，比渲染层**更严**。

### 2.3 仓内真实阴性样本（已正确转义 ⇒ 判绿）

| 文件:行 | 分隔行格数 N | 该行实测格数 | 判定 |
|---|---|---|---|
| `docs/BREAKING-CHANGES.md:374` | 3 | 3 | ✅ 判绿（含转义竖线 ⇒ 不切） |
| `docs/BREAKING-CHANGES.md:379` | 3 | 3 | ✅ 判绿（含转义竖线 ⇒ 不切） |

⇒ 仓内**已正确使用转义写法**的行存在且被判绿 ⇒ 审计脚本**不把转义竖线当缺陷**。

---

## §4 缺陷清单

> **读法**：原文列中的 `│` = 该行的**裸竖线**；**建议修法** = 把这几处 `│` 各加一个**反斜杠**（即写成「反斜杠 + `│`」）⇒ 转义写法。原文里**已转义**的保持原样、不需改动。

### 4.1 过切（裸竖线）· **94** 处

| # | 文件:行 | N→实得 | 原文（`│` = 裸竖线） | 建议修法 |
|---|---|---|---|---|
| 1 | `AGENTS.md:37` | 2→3 | │ grep 陷阱 │ 模式**带空格会被外层吞掉** ⇒ 用无空格形式；多模式用 `grep -e A -e B`（`│` 会被当管道拆） │ | 1 处 `│` 加反斜杠 |
| 2 | `docs/DEFECTS/D-10-dense-rulings.md:3970` | 5→6 |   │ **丙**（N 个） │ 69 + N │ N ≤ 12 归零 · **N = 13 即告警** │ 同乙 │ **今日 N = 0 ⇒ 丙 ≡ 乙**；发布后 N 只能**宿主申报** ⇒ 仓内**不可判定** │ 不采纳 │ | 1 处 `│` 加反斜杠（⚠ 允许边界 5 > 需 4 ⇒ 多余 1 根按「两侧空白优先」判为内容竖线） |
| 3 | `docs/DEFECTS/evidence/README.md:53` | 4→8 | │ `gen_stub_real_count.md` │ **G11「真实实现 N」构成披露**：`gen_stub.py --check` 增列 N1（字面含 `XF_NOT_IMPLEMENTED`）/ N2（整体为桩形态）两数 + 三段差值 + 逐入口清单 ⇒ **口径与读数一条未动**（239/245 逐字未变 · rc 仍 0） │ 225 │ 阳性对照（副本注入 4 种桩形态 ⇒ N2 +4 而 N1 只 +1，**实证字面计数 ≠ 构成分解**）· 负向对照（移走生成桩 ⇒ rc=1，判红能力未削弱）· 交叉对照（vs `unimplscan`：**│G−U│=│U−G│=0** · 公共头交集 **204=204**）· ⚠ 本树 **N2=0**（已无手写桩文件）· ⚠ §7.1 含 `gen_stub.py` 行号漂移定位表（26 处已订正） │ | 4 处 `│` 各加反斜杠（⚠ 允许边界 7 > 需 3 ⇒ 多余 4 根按「两侧空白优先」判为内容竖线；其中 4 根两侧均非空白（人工复核）） |
| 4 | `docs/DEFECTS/evidence/abi_old_path_map.md:68` | 5→6 | │ 6 │ `docs/ABI/XF_0.1.0-*`（族通配 · 也覆盖裸 `docs/ABI/XF_0.1.0-` / `docs/ABI/XF_0.1.0`）│ `docs/ABI/XF_0.2.0-*.txt`（= 上表 5 份 · 1:1）│ R2 │ `ls docs/ABI/XF_0.2.0-*.txt │ wc -l` ⇒ 应为 **5** │ | 1 处 `│` 加反斜杠 |
| 5 | `docs/DEFECTS/evidence/abi_old_path_map.md:155` | 4→6 | │ `docs/ABI/XF_0.1.0-abi.txt:2040` │ `docs/ABI/XF_0.2.0-abi.txt:2077` │ **是**（唯一命中 1 行）│ `git show 2f8020a^:docs/ABI/XF_0.1.0-abi.txt │ sed -n '2040p' │ grep -n -F -x -f - docs/ABI/XF_0.2.0-abi.txt` │ | 2 处 `│` 各加反斜杠 |
| 6 | `docs/DEFECTS/evidence/abi_old_path_map.md:156` | 4→6 | │ `docs/ABI/XF_0.1.0-abi.txt:1927` │ `docs/ABI/XF_0.2.0-abi.txt:1964` │ **是**（唯一命中 1 行）│ `git show 2f8020a^:docs/ABI/XF_0.1.0-abi.txt │ sed -n '1927p' │ grep -n -F -x -f - docs/ABI/XF_0.2.0-abi.txt` │ | 2 处 `│` 各加反斜杠 |
| 7 | `docs/DEFECTS/evidence/abi_old_path_map.md:157` | 4→6 | │ `docs/ABI/XF_0.1.0-typedef-prose.txt:95` │ `docs/ABI/XF_0.2.0-typedef-prose.txt:89` │ **是**（唯一命中 1 行）│ `git show 2f8020a^:docs/ABI/XF_0.1.0-typedef-prose.txt │ sed -n '95p' │ grep -n -F -x -f - docs/ABI/XF_0.2.0-typedef-prose.txt` │ | 2 处 `│` 各加反斜杠 |
| 8 | `docs/DEFECTS/evidence/amg_coarse_quality.md:44` | 4→6 | │ **A** │ 新增：**逐层模板宽**与**非对角幅值谱** │ `nnz/n`、按 `│A_ij│` 聚类的幅值类数 │ 模板结构的直接观测（5 点 / 9 点 / 非结构化） │ | 2 处 `│` 各加反斜杠 |
| 9 | `docs/DEFECTS/evidence/ci_pipeline_note.md:499` | 4→6 | │ 1 │ `perf` job 取 `benchgate --check` 的退出码写成 `rc=$?`（独立一行） │ GHA 的默认 shell 是 `bash -e` ⇒ `benchgate` 一旦 rc≠0（判红/不可用）**在 `rc=$?` 之前就中止脚本** ⇒ 退出码取不到、**结论行也打不出来** ⇒ 变成「只红不说」 │ 改成 `… ││ rc=$?` ⇒ 取码与「不被 `-e` 打断」一次做完（§4 末与本表） │ | 2 处 `│` 各加反斜杠 |
| 10 | `docs/DEFECTS/evidence/ci_pipeline_note.md:528` | 2→4 | │ 2026-10-23 │ 同日修订：`perf` job 的退出码取法改 `││ rc=$?`（`bash -e` 下会被提前中止）、`verdict` job 的变量改 `${VAR:-}`；两处均为**实跑暴露**（见 §10.4），未改动任何判定逻辑 │ | 2 处 `│` 各加反斜杠 |
| 11 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:88` | 2→7 | │ **规则原文** │ `09:880`：`│ 1 │ code == TANGENT_SINGULAR 且主导自由度是**零值且数量 ≤ 8** │ REVIEW_CONSTRAINT │ 这些自由度"不受力却能动"= 漏约束的特征 │` │ | 5 处 `│` 各加反斜杠 |
| 12 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:98` | 2→7 | │ **规则原文** │ `09:883`：`│ 4 │ contactMode == OPEN_CLOSE 且 churn 率 > 50% │ RELAX_CONTACT + hint「提高罚刚度或减小增量」 │ 接触开闭翻转 │` │ | 5 处 `│` 各加反斜杠 |
| 13 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:108` | 2→7 | │ **规则原文** │ `09:886`：`│ 7 │ code == CONTACT_CHURN 且 tryNums > maxCutback/2 │ REDUCE_STEP │ 多次切割无效说明是**罚参数**问题而非增量问题 │` │ | 5 处 `│` 各加反斜杠 |
| 14 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:109` | 2→7 | │ **冻结契约事实** │ `maxCutback` 是**步选项**，在 `XfStepSpec` 里（`include/XF/Solver/Analysis.h:102` `int32_t maxCutback;`）⇒ 不在故障里。默认值 5 取自 `09 篇 §6` 的默认表（`09:561`：`│ maxCutback │ 5 │ 3 ~ 20 │ 同上 │`）。⚠ `09:563-564` 明写「以上阈值的"实测"栏一律为 **TBD**…该表是**目标值**而非已验证值」⇒ **代理阈值本身建立在未实测的目标值上** │ | 5 处 `│` 各加反斜杠 |
| 15 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:118` | 2→7 | │ **规则原文** │ `09:887`：`│ 8 │ code == LINE_SEARCH │ ENABLE_LINE_SEARCH（若未启用）/ REDUCE_STEP（若已启用） │ 线搜索失败 │` │ | 5 处 `│` 各加反斜杠 |
| 16 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:128` | 2→7 | │ **规则原文** │ `09:891`：`│ 12 │ code == FORCE_RESIDUAL 且主导自由度集中在**一个接触面** │ RELAX_CONTACT │ 局部接触刚度问题 │` │ | 5 处 `│` 各加反斜杠 |
| 17 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:138` | 2→12 | │ **规则原文** │ `09:892`：`│ 13 │ iterNums < maxIterNums 且残差**单调下降** │ REDUCE_TOLERANCE + hint 给出当前值/目标值 │ 只差一点点，典型的"阈值太严" │`；`09:893`：`│ 14 │ iterNums == maxIterNums 且残差**振荡** │ ENABLE_LINE_SEARCH │ 振荡 = 步太长 │` │ | 10 处 `│` 各加反斜杠 |
| 18 | `docs/DEFECTS/evidence/cov_refresh_stable.md:181` | 7→8 | │ F9-09 │ ◻ │ **◐** │ 契约已冻结（`IO/ResultIO.h`）；**主干未覆盖**：「VTK/CSV/JSON 三格式往返一致」无断言（`tests/` 内 `Export│VTK` **0 命中**）；实现为桩 │ 名义锚 `TestL9_Export_Roundtrip` **不存在**；**无实际挂靠** │ `include/XF/IO/ResultIO.h`；`src/IO/ResultIO/Stub.cpp` │ **推断** │ | 1 处 `│` 加反斜杠 |
| 19 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:298` | 6→10 | │ **DC2-37** │ **三态之「亏」**：`min_i │R_ii│ ≤ rankTol` ⇒ 秩亏 ⇒ `XF_LINALG_SINGULAR` │ v1 `DS-5a` `[[1,2],[2,4]]`（复测） │ `XF_LINALG_SINGULAR` │ `F-6` │ `R` 对角 = `-2.2360679774997894, -4.440892098500626e-16`；`min│R_ii│ = 4.440892098500626e-16`；`rankTol = 1.7763568394002505e-15`（**比值 0.25**）⇒ 亏；精确 `ℚ` 秩 **1**、精确 det `= 0` │ | 4 处 `│` 各加反斜杠 |
| 20 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:299` | 6→8 | │ **DC2-38** │ **三态之「不亏」**：⇒ **不**报 `SINGULAR`（因子产出 `XF_OK`） │ v1 `DS-5b` `[[1,2],[2,4+2⁻²⁰]]`（复测） │ `XF_OK` │ `F-6` │ `min│R_ii│ = 4.264961201982942e-07`；`rankTol = 1.776357262916724e-15` ⇒ **比值 `240095913.7566734`** ⇒ 不亏；精确 `ℚ` 秩 **2**、精确 det `= 2⁻²⁰` │ | 2 处 `│` 各加反斜杠 |
| 21 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:300` | 6→8 | │ **DC2-39** │ **三态之「阈值秩 ≠ 精确秩」**：阈值口径判**亏** ⇒ `XF_LINALG_SINGULAR`，**尽管精确 `ℚ` 秩 = 2** │ v1 `DS-5c` `[[1,2],[2+2⁻⁵⁰,4]]`（复测） │ `XF_LINALG_SINGULAR` │ `F-6` │ `min│R_ii│ = 0.0`；`rankTol = 1.7763568394002505e-15` ⇒ 亏；精确 `ℚ` 秩 **2**、精确 det `= −2⁻⁴⁹` ⇒ **阈值秩 1 ≠ 精确秩 2**（裁定 36 的前提，**如实固化**） │ | 2 处 `│` 各加反斜杠 |
| 22 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:301` | 6→10 | │ **DC2-40** │ **等号边界探针**：`min_i │R_ii│ **恰等于** rankTol` ⇒ **仍判亏** ⇒ `XF_LINALG_SINGULAR`（钉死 `≤` 而非 `<`） │ **DS2-7d** `diag(1, 2⁻⁵¹)` │ `XF_LINALG_SINGULAR` │ `F-6` │ `rankTol = min(2,2)·2⁻⁵²·1 = 2⁻⁵¹`（**精确有理数相等已验**：`2⁻⁵¹ == 2·2⁻⁵²·1` ⇒ `True`）；`min│R_ii│ = 4.440892098500626e-16` ⇒ **比值恰 `1.0`** │ | 4 处 `│` 各加反斜杠 |
| 23 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:302` | 6→8 | │ **DC2-41** │ **稳健「亏」**（阈值的一半）⇒ `XF_LINALG_SINGULAR` │ **DS2-7f** `diag(1, 2⁻⁵²)` │ `XF_LINALG_SINGULAR` │ `F-6` │ `min│R_ii│ = 2.220446049250313e-16`；`rankTol = 4.440892098500626e-16` ⇒ **比值 `0.5`** │ | 2 处 `│` 各加反斜杠 |
| 24 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:303` | 6→8 | │ **DC2-42** │ **稳健「不亏」**（阈值的 2 倍）⇒ 因子 `XF_OK` │ **DS2-7e** `diag(1, 2⁻⁵⁰)` │ `XF_OK` │ `F-6` │ `min│R_ii│ = 8.881784197001252e-16`；`rankTol = 4.440892098500626e-16` ⇒ **比值 `2.0`** │ | 2 处 `│` 各加反斜杠 |
| 25 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:304` | 6→8 | │ **DC2-43** │ **稳健「亏」**（`R_ii` **逐位 = 0**）⇒ `XF_LINALG_SINGULAR` │ **DS2-7g** `[[1,2],[0,0]]` │ `XF_LINALG_SINGULAR` │ `F-6` │ `R` 对角 = `-1.0, 0.0` ⇒ `min│R_ii│ = 0.0`（**逐位 0**，实测 `True`）；`rankTol = 8.881784197001252e-16`；精确 `ℚ` 秩 **1** │ | 2 处 `│` 各加反斜杠 |
| 26 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:389` | 4→12 | │ **F-1** `Gemv`（`DC2-01`/`DC2-02`） │ `16·(inner+2)·u·S`，`S = │α│·‖A‖max·‖x‖max + │β│·‖y0‖max` │ 内积 `γ_{inner−1} ≤ (inner−1)u`，乘 `α` 1 次舍入、乘 `β` 1 次、加法 1 次 ⇒ 误差 `≤ (inner+1)·u·│α│·inner·‖A‖max·‖x‖max + 2u·│β│·‖y0‖max`。取 `c₁₆ = 16` ⇒ 需 `(inner+1)·inner ≤ 16(inner+2)` ⇒ **成立当 `inner ≤ 16`**（`inner² − 15inner − 32 ≤ 0` ⇒ `inner ≤ 16.9`）。`inner` = `n`（`N`）/ `m`（`T`） │ DS2-1：`N`（inner 2）余量 **65.5×**；`T`（inner 3）余量 **129.5×** │ | 8 处 `│` 各加反斜杠 |
| 27 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:390` | 4→8 | │ **F-2** `Gemm`（`DC2-03`~`DC2-06`） │ `16·(k+2)·u·S`，`S = │α│·‖A‖max·‖B‖max + │β│·‖C0‖max` │ 同 F-1（内积长度 = `k`），`k ≤ 16` 时成立 │ 余量 **39.8× ~ 164.6×** │ | 4 处 `│` 各加反斜杠 |
| 28 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:391` | 4→8 | │ **F-3** `Syrk`（`DC2-07`/`DC2-08`） │ `16·(k+2)·u·S`，`S = │α│·‖A‖max² + │β│·‖C0‖max` │ 同 F-1，`k ≤ 16` 时成立 │ 余量 **64.0×**（`N` 侧 fp 误差恰为 `0`） │ | 4 处 `│` 各加反斜杠 |
| 29 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:394` | 4→6 | │ **F-6** 秩判据（`DC2-37`~`DC2-43`） │ 判定式 `min_i │R_ii│ ≤ rankTol`，`rankTol = min(m,n)·ε·‖A‖max` │ 裁定 53：不做 SVD、不用 Gram（`AᵀA` 条件数是 `κ²` ⇒ 灾难性抵消）。**"阈值秩"≠"精确秩"**，两者只在有谱间隔证明时相等（裁定 36）⇒ 判据只钉**判定**，不钉中间量逐位值 │ `DC2-40` 等号命中（比值 `1.0`）；`DC2-41`/`DC2-42` 比值 `0.5`/`2.0`（**稳健**）；`DC2-43` `R_ii` 逐位 `0` │ | 2 处 `│` 各加反斜杠 |
| 30 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:416` | 6→10 | │ **DS2-7** 秩判据族 │ (a) `DS-5a` `[[1,2],[2,4]]`；(b) `DS-5b` `[[1,2],[2,4+2⁻²⁰]]`；(c) `DS-5c` `[[1,2],[2+2⁻⁵⁰,4]]`；(d) `diag(1, 2⁻⁵¹)`；(e) `diag(1, 2⁻⁵⁰)`；(f) `diag(1, 2⁻⁵²)`；(g) `[[1,2],[0,0]]` │ 2×2 │ (d) 的**等号边界**；(e)/(f) 的 2×/0.5× 稳健对照；(g) 的 `R_ii` 逐位 `0` │ `rankTol = min(m,n)·ε·‖A‖max`：实测 (a) `1.7763568394002505e-15`、(b) `1.776357262916724e-15`、(c) `1.7763568394002505e-15`、(d) `4.440892098500626e-16`、(e) `4.440892098500626e-16`、(f) `4.440892098500626e-16`、(g) `8.881784197001252e-16` │ **`O2-5` 的 `min_i │R_ii│`（fp）** vs **`O2-4` 的精确 `ℚ` 秩与精确 det** ⇒ 两者**互为独立路径**；判定式 `min_i │R_ii│ ≤ rankTol` │ | 4 处 `│` 各加反斜杠 |
| 31 | `docs/DEFECTS/evidence/dense_contract_cases_v2.md:437` | 4→6 | │ **T-5** │ ⚠ **秩判据的中间量 `min_i │R_ii│` 的**逐位值**是实现相关的** ⇒ 判据只能钉「判定」 │ **已按"只钉判定"处理，待确认** │ 同一 `DS-5a`：v1 报告 `R₁₁` **逐位 = 0**，而**我的 Householder 路径给出 `4.440892098500626e-16`** ⇒ "逐位 0" 不是契约。⇒ 本 v2 的 `DC2-37`~`DC2-43` **全部只断言返回码**，不钉中间量；且 `DC2-40`（等号探针）有 **1 ulp 敏感性** ⇒ 必须与 `DC2-41`（0.5×）/`DC2-42`（2×）合看。⇒ 建议把 v1 `DC-45` 的"前提：须证 `σ_min > rankTol`"补一句："**中间量逐位值不作契约**" │ | 2 处 `│` 各加反斜杠 |
| 32 | `docs/DEFECTS/evidence/determinism_selftest.md:1033` | 3→7 | │ **RCM** │ `Ordering.cpp:1837` 的**双射校验**：`if (v < 0 ││ v >= nn ││ invPerm[v] != -1) return XF_LINALG_ORDER_REJECT;` │ 模型实测：置换 144 项里 **114 个重复 + 114 个缺失** ⇒ **非双射** ⇒ 命中该点 │ | 4 处 `│` 各加反斜杠 |
| 33 | `docs/DEFECTS/evidence/doc_fake_field_name.md:50` | 4→7 | │ **P7** │ **类型声明** │ `\b(struct│union│class│enum)\s+(ident)` │ `typedef struct XfSNCard {` │ | 3 处 `│` 各加反斜杠 |
| 34 | `docs/DEFECTS/evidence/doc_fake_field_name.md:60` | 3→4 | │ **P12** │ **正本内嵌的"公共头/源文件块"** │ 代码块里带 XF 文件头注释（`*  文件:  Xxx.h`），块内含 `typedef struct/enum X { … }` │ 逐字段与公共面真实定义对账（**两个方向**都查） │ | 1 处 `│` 加反斜杠（⚠ 允许边界 3 > 需 2 ⇒ 多余 1 根按「两侧空白优先」判为内容竖线） |
| 35 | `docs/DEFECTS/evidence/eigen_general_precheck.md:107` | 3→5 | │ ① │ XF 冻结头的**验收量**是 `XfEigenMode.residRel` = `‖Ax − λx‖₂/(│λ│·‖x‖)`，判据「≤ `opts.tol`」 │ `include/XF/Linalg/Eigen.h:206`（逐字） │ | 2 处 `│` 各加反斜杠 |
| 36 | `docs/DEFECTS/evidence/eigen_general_precheck.md:108` | 3→5 | │ ② │ 广义对应物：`residRel^gen = ‖Ax − λBx‖₂/(│λ│·‖Bx‖)` │ 本项定义（须由负责人确认口径，见 §2.6） │ | 2 处 `│` 各加反斜杠 |
| 37 | `docs/DEFECTS/evidence/eigen_general_precheck.md:109` | 3→7 | │ ③ │ 二者关系：`residRel^gen = β · (‖A‖ + │λ│·‖B‖) / (│λ│·‖Bx‖)` │ 代数恒等 │ | 4 处 `│` 各加反斜杠 |
| 38 | `docs/DEFECTS/evidence/eigen_general_precheck.md:110` | 3→7 | │ ④ │ 要求 `residRel^gen ≤ tol` ⇒ `β ≤ tol·(│λ│·‖Bx‖)/(‖A‖ + │λ│·‖B‖)` ⇒ **良态束下 ≈ `tol·O(1)`** │ 量级估计（缩放因子 `S` 见下） │ | 4 处 `│` 各加反斜杠 |
| 39 | `docs/DEFECTS/evidence/enum_fixed_underlying_type.md:351` | 2→3 | │ `-Wswitch` 行为 │ **不变**：固定底层类型的 `E`（缺 `EC`、无 `default`）与无固定底层类型的 `F`（缺 `FC`、无 `default`）**报出同款警告** `enumeration value 'X' not handled in switch [-Wswitch]` │ `build/_w17_enumtest.sh` §[5]（两侧 `rc=0`，警告文本逐字一致） │ | 1 处 `│` 加反斜杠（⚠ 允许边界 2 > 需 1 ⇒ 多余 1 根按「两侧空白优先」判为内容竖线） |
| 40 | `docs/DEFECTS/evidence/enum_fixed_underlying_type.md:352` | 2→3 | │ 编译后果 │ 隔离树 **59 个目标全部 `-Werror` 编译通过**（ubsan 与 dev 两套构型）⇒ **零新增告警** │ §5 │ | 1 处 `│` 加反斜杠（⚠ 允许边界 2 > 需 1 ⇒ 多余 1 根按「两侧空白优先」判为内容竖线） |
| 41 | `docs/DEFECTS/evidence/enum_fixed_underlying_type.md:541` | 4→6 | │ 3 │ `src/Solver/Coupled/CoupledFault.cpp:361` │ `if (cfg->kind == XF_CPL_STRONG ││ cfg->kind == XF_CPL_EXPLICIT) {` │ **产品代码** │ | 2 处 `│` 各加反斜杠 |
| 42 | `docs/DEFECTS/evidence/fatigue_adr_default_conflict.md:169` | 7→12 | │ **44** │ **`docs/DEFECTS/evidence/fatigue_result_struct_design.md:49`** │ **1245** │ \ │ \| ADR-3 \| Goodman 默认，⚠ 已被裁定 181 ④ 取代 ⇒ **内核默认不修正**（`XF_MEAN_NONE`），产品默认（Goodman）由宿主配置层显式设定（见 `§3.2` 裁定 1），但**三种平均应力修正同时输出** \| 否决单一选择：保守性差异可达 3 倍，而计 … │ `cbc49481`/`6fb33d95` │ **否** —— **裁定 204 订正**（纯插入 · 理由格逐字未动）⇒ **按裁定 192 ④ 刻意保留**（已登记 · 见 §10.4） │ \ │ ADR-3 \ │ Goodman 默认，⚠ 已被裁定 181 ④ 取代 ⇒ 默认不修… │ `cbc49481`/`082b8598` │ **否 —— 已加旁注（见 §2）** │ | 5 处 `│` 各加反斜杠（⚠ 允许边界 11 > 需 6 ⇒ 多余 5 根按「两侧空白优先」判为内容竖线） |
| 43 | `docs/DEFECTS/evidence/fatigue_curve_ownership.md:371` | 4→6 | │ 3 │ `src/**` │ **仅 grep**（`XfFatigue_RegisterCurve│AskCurve│Life`） │ 同上，定位实现文件 │ | 2 处 `│` 各加反斜杠 |
| 44 | `docs/DEFECTS/evidence/fatigue_family_ruling_candidates.md:658` | 3→6 | │ **G-15** │ **补正本**（清 TBD-5：它已过期 —— `XF/Solver/Fatigue.h` 早已存在）⇒ **不夹带本波**；同时把 §16.1 的**目标列**从 TBD 填成可测值（实测列可留空） │ TBD-5 `14 篇:1165`「`XfSNCard` / `XfEpsNCard` / `XfFatigueResult` 在已冻结公共头中不存在，需 B3 新增 `XF/Solver/Fatigue.h`」⇒ **已过期**（`include/XF/Solver/Fatigue.h` 存在，rev3）。§16.1 `14 篇:1109-1119`：标题「目标值（**全部 TBD**）」，但**目标列其实有 3 个实值** —— `:1114`「Goodman/Gerber/Soderberg 三解同时计算 │ 额外开销 ≤ 10%」、`:1118`「三级网格外推（L3）│ 3× 求解成本」、`:1119`「同一输入 + 不同线程数 │ 寿命逐位相同」⇒ ⇒ **「§16.1 性能目标全 TBD」不准确**：**TBD 的是实测列**（`:1113-1119` 的「实测」列全为 `TBD`）⇒ **批 A/B 的验收判据可以含「逐位相同」（`:1119`）但不能含数值性能指标（无实测基线）**。 │ | 3 处 `│` 各加反斜杠（⚠ 允许边界 5 > 需 2 ⇒ 多余 3 根按「两侧空白优先」判为内容竖线） |
| 45 | `docs/DEFECTS/evidence/fatigue_family_wiring.md:404` | 3→5 | │ 张量运算全套 │ `include/XF/Math/Tensor.h`：`XfTensor_VoigtToTensor6`(:151) / `TensorToVoigt6`(:161) / `Contract33`(:65) / `Product33`(:77) / `EquivalentStress`(:140) / `Deviatoric`(:88) / `I1 I2 I3`(:97/:107/:117) / `J2`(:129) │ 临界平面法：`σ_n = n·σ·n`（Contract33）、`τ_n = │σ·n − σ_n·n│`（Product33）、Voigt 序互转（`XfFatigue_CriticalPlane` 的 `stress` 正是「长度 = 时程数 × 6，Voigt 序」，`Fatigue.h:192`） │ | 2 处 `│` 各加反斜杠 |
| 46 | `docs/DEFECTS/evidence/hdr_line_ref_audit.md:1167` | 6→8 | │ 23 │ `result_structsize_audit.md:423` │ 「（行 174–182，第 4 问）」 │ **A4 裸形不可解析** │ 「（行 220–226，第 4 问在 `:225`）」＋ 引文块前缀 ` 181│` → ` 225│`（目标 = `txt/XF/22_接口先行与头文件冻结计划.md` §4） │ `sed -n '220p;225p;226p' 'txt/XF/22_接口先行与头文件冻结计划.md'` │ | 2 处 `│` 各加反斜杠 |
| 47 | `docs/DEFECTS/evidence/ilu_sym_gate_impl.md:27` | 3→5 | │ **④** │ **四处判据是「重新注入」不是「翻断言」**：既有**数值断言一条未改**（`│A−M│max` 仍为 `0.000e+00`、非退化判据仍为 `2.929e-01`、探针缺陷仍为 `1.467e-02`、迭代数与摘要哈希逐位不变） │ §3 逐条 + §2 的前后输出 diff │ | 2 处 `│` 各加反斜杠 |
| 48 | `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md:38` | 3→5 | │ **声明的校验** │ `src/Linalg/Sparse/Csr.cpp:167-170` │ `sym < 0 ││ sym > 3` ⇒ `XF_BAD_PARAM`（只校**枚举合法性**，不校与实际结构是否相符） │ | 2 处 `│` 各加反斜杠 |
| 49 | `docs/DEFECTS/evidence/ilu_symmetry.md:320` | 2→6 | │ **既有 ILU 数值行为必变** │ 队列项 acceptCriteria ④ 要求「既有 ILU 族的分解/施加数值行为（`unit_linalg_precond` 405 断言）一条不许变」；方案 A 下 ILU0 在对称存储上由「M = A_lower 恒等」变为「M = ILU0(全存储)」⇒ A6 上 `‖A_half − M‖max` 由 `0` 变 `2.928894e-01` ⇒ **冻结断言 `TestPrecond.cpp:448`（`│A−M│max ≤ 1e-12·│A│max`）必然判红** ⇒ 须逐条列差异并改测试（违反 acceptCriteria ④ 的字面要求） │ | 4 处 `│` 各加反斜杠 |
| 50 | `docs/DEFECTS/evidence/iter_contract_cases.md:368` | 5→9 | │ **TC-01** │ SPD 良态对账 │ `maxᵢ│x_pcg[i] − x_chol[i]│ / maxᵢ│x_chol[i]│ < 1e-10`，**且先**断言 `cond₂ < 1e3` │ 1e-10 = GATE-UNI `acceptCriteria` 原文口径（`queue.json` 的 `GATE-UNI` 条目）；`cond₂` 上限由 `κ·n·ε` 反推（§3.2 G-1） │ O-1 + O-4 │ | 4 处 `│` 各加反斜杠 |
| 51 | `docs/DEFECTS/evidence/iter_contract_cases.md:387` | 5→9 | │ **TC-10** │ 预条件开/关**解一致** │ 两种设置下 `maxᵢ│Δxᵢ│ / maxᵢ│xᵢ│ < 1e-10` │ 同 TC-01（同一 SPD、同一 tol ⇒ 收敛解应一致） │ O-1 │ | 4 处 `│` 各加反斜杠 |
| 52 | `docs/DEFECTS/evidence/iter_contract_cases_v2.md:299` | 3→5 | │ **TC-01（tol 收紧）** │ `iterativeTol = 1e-12` │ **来源**：请求的容差本身（**不是**阈值）；收紧的目的 = 让"前向误差随 tol 缩放"可被观测。**实测**：tol 从 1e-6 → 1e-12，实测 `│pcg−chol│` 依次 2.669364e-06 → 5.748619e-08 → 5.303847e-10 → **2.403522e-12**（单调跟随 tol） │ | 2 处 `│` 各加反斜杠 |
| 53 | `docs/DEFECTS/evidence/l2_directsolve_spec.md:343` | 5→9 | │ **C-01** │ SPD 对账（直解 vs 稠密 Cholesky） │ `max│x_sparse − x_dense│ / max│x_dense│ < 1e-10`，且 `cond₂(A) < 1e3` **先断言** │ 1e-10 = **GATE-UNI `acceptCriteria` 原文**；cond₂ 上限 = 由 `κ·n·ε ≤ 1e-10` 反推（`n ≤ 200` ⇒ `κ ≤ 1e3`），**来源=误差传播分析** │ P-9 │ | 4 处 `│` 各加反斜杠 |
| 54 | `docs/DEFECTS/evidence/l2_directsolve_spec.md:350` | 5→9 | │ **C-08** │ **预条件开/关的解一致** │ 两种设置下 `max│Δx│ / max│x│ < 1e-10` │ 1e-10 同 C-01（同一 SPD、同一 tol ⇒ 收敛解应一致） │ P-9 │ | 4 处 `│` 各加反斜杠 |
| 55 | `docs/DEFECTS/evidence/line_ref_0_1_0_batch.md:1803` | 4→11 | │ **M-5** │ `l8_ctx_source_design.md:544` 的表格行 │ R3 旁注把行尾 ` │` 移到行末 ⇒ 该行由 `…0） │` 变为 `…0）· ⚠ … 1） │` ⇒ **原文字逐字保留、数字未改**、表格行仍合法（行首 `│`、行尾 ` │`） │ 登记；**可推翻项**：若要求保留原分隔符位置 ⇒ 该行须改为 `…0） │· ⚠ … 1） │`（改 1 个字符，**不增行**） │ | 7 处 `│` 各加反斜杠 |
| 56 | `docs/DEFECTS/evidence/release_perf_baseline.md:25` | 3→5 | │ 全仓 `docs/**` 检索 `perf_baseline│性能基线│baseline.*\.txt` │ 命中 5 个文件，均为**文字提及**（`D-10-dense-rulings.md`、`gate_tool_path_dependency.md`、`sanitizer_baseline.md`、`docs/BENCH/README.md`、`docs/README.md`），**无任何稀疏算例性能数据** │ ⇒ 无旧基线可对照 │ | 2 处 `│` 各加反斜杠 |
| 57 | `docs/DEFECTS/evidence/sanitizer_baseline.md:821` | 2→4 | │ 事实 3 │ `cmake/XFSanitize.cmake:111` 的自检判据是 `(^│ )-fsanitize=${XF_SANITIZE}( │$)` —— 即使把 `XF_SANITIZE` 设成联合值，这一条正则也会**匹配失败** ⇒ 必须同步改自检判据 │ | 2 处 `│` 各加反斜杠 |
| 58 | `docs/DEFECTS/evidence/solver_code_promotion.md:162` | 5→6 | │ 2 │ `txt/XF/12_耦合与多物理场设计.md:1203` │ `\| **G5** \| `XF_SEG_SOLVER`（0x0008）**为空段** \| `XF_SOLVER_NOT_CONVERGE` 等无处安放 \| **必须由批次 C2 统一分配**…` │ **双重失效**：① 引用的码不存在 ② 「**为空段**」的事实前提**已错**（该段已有 5 码，E-1） │ **改引用 + 订正「空段」表述** ⇒ 建议改为「`XF_SEG_SOLVER`（0x0008）**已登记 5 码**（`NO_CONVERGE`/`STEP_CUTBACK_MAX`/`SNAPBACK`/`ENERGY_DIVERGE`/`COUPLE_NOT_CONV`）│ `XF_SOLVER_NOT_CONVERGE` 应为 `XF_SOLVER_NO_CONVERGE`」 │ | 1 处 `│` 加反斜杠（⚠ 允许边界 5 > 需 4 ⇒ 多余 1 根按「两侧空白优先」判为内容竖线） |
| 59 | `docs/DEFECTS/evidence/solver_dir_asymmetry.md:182` | 4→8 | │ `§2.2` │ L53-69 │ `### 2.2 层内职责与关键约束` · 表头 `│ 层 │ 职责 │ 本层最重要的约束 │` │ 表的**第一列就是层号 L0..L12**；粒度是层内职责 │ | 4 处 `│` 各加反斜杠 |
| 60 | `docs/DEFECTS/evidence/solver_dir_asymmetry.md:184` | 4→8 | │ `§8` │ L209-224 │ `## 8. 失败语义的分层归属` · 表头 `│ 失败类型 │ 表达 │ 层 │` │ 表的**第三列就是层号** │ | 4 处 `│` 各加反斜杠 |
| 61 | `docs/DEFECTS/evidence/solver_dir_asymmetry.md:193` | 4→14 | │ `§6.1` │ L174-183 │ `### 6.1 阈值纪律` · 表行 `:178` `│ 目录内同类实现文件数 │ 12 │ 20 │ **必须**建聚合子目录（门禁 D002 判红） │` · 表行 `:183` `│ 公共头位置 │ — │ — │ **永远留在模块父级**，子目录只放实现 │` │ **目录内文件数阈值** + **公共头位置** │ | 10 处 `│` 各加反斜杠 |
| 62 | `docs/DEFECTS/evidence/solver_fanout_compat_header.md:385` | 4→6 | │ **R22** │ 仓内**没有**「宿主引用表」 │ R2 的 119 处代码侧引用**全部**落在 `include/`·`src/`·`tests/`·`tools/` 内（**无一处在仓外**）⇒ 仓内**不存在**任何「哪个仓外宿主引用了哪个头」的清单 │ `grep -rlE '"XF/Solver/[A-Za-z]+\.h"' include src tests tools \| wc -l` ⇒ 47 个文件全部在仓内 │ 复核人 │ R2 的输出里**没有一个路径在仓外** │ | 2 处 `│` 各加反斜杠（⚠ 允许边界 5 > 需 3 ⇒ 多余 2 根按「两侧空白优先」判为内容竖线） |
| 63 | `docs/DEFECTS/evidence/solver_seg_table_reconcile.md:55` | 3→4 | │ E-13 │ **改动后 09 篇的码名集合 = 5 已登记 + 8 拟增** │ 改动后 `grep -c '^│ \`XF_SOLVER_'` = **13** 行（5 + 8）⇒ **一个码名都没丢** │ | 1 处 `│` 加反斜杠 |
| 64 | `docs/DEFECTS/evidence/xref_anchor_policy.md:243` | 6→8 | │ **A8** │ **表格行的标题列** │ 台账原文：`│ **A（登记）** │ ✅ **采信** │ 带宽量具可信 + 口径 = 按非零元位置 + 误差 0 ⇒ …` │ **低**：标题列会被改写 │ ❌ **不推荐**（只能作辅助） │ | 3 处 `│` 各加反斜杠（⚠ 候选边界不足（允许 4 < 需 5）⇒ 需人工裁决） |
| 65 | `txt/XF/03_数学与数值内核设计.md:794` | 4→8 | │ Neumaier（Kahan–Babuška） │ O(n)，+6 flop │ 稳定，含 `Σx` 与 `Σ│x│` 同时正确 │ 范数（需 `Σ│x│`） │ | 4 处 `│` 各加反斜杠 |
| 66 | `txt/XF/04_线性代数与稀疏求解设计.md:1356` | 3→5 | │ **并列打破规则** │ **取最小下标**（`│a[i][k]│` 并列时选行号最小者）⇒ **同一输入两次分解逐位相同** │ `Dense.h` rev5 `LuFactor` `@note`（`DC-38`） │ | 2 处 `│` 各加反斜杠 |
| 67 | `txt/XF/06_有限元离散与装配设计.md:274` | 4→6 | │ `jacobian` │ **L3** │ `w_g · │det J│`（**已乘好**） │ 3×3 行列式 ~30 flop │ | 2 处 `│` 各加反斜杠 |
| 68 | `txt/XF/07_材料本构设计.md:444` | 4→6 | │ T7 │ Ogden `m_i → 0` │ `C_i/m_i · I1^{m_i}` 出现 `0/0` │ 装载时要求 `│m_i│ > 1e-3`；提供 `m→0` 极限的稳定表达 │ | 2 处 `│` 各加反斜杠 |
| 69 | `txt/XF/07_材料本构设计.md:459` | 4→6 | │ **Tresca** │ `max│σ_i│ − σ_y` │ `XF_MATL_PLAS_TRESCA` │ `σ_y` │ | 2 处 `│` 各加反斜杠 |
| 70 | `txt/XF/08_接触与约束设计.md:686` | 5→9 | │ **Coulomb（罚）** │ `│f_t│ ≤ μ│f_n│`，超出则滑移 │ `XF_FRICTION_COULOMB` │ 低 │ 通用 │ | 4 处 `│` 各加反斜杠 |
| 71 | `txt/XF/08_接触与约束设计.md:687` | 5→9 | │ **Coulomb（正则化）** │ `f_t = −μ│f_n│·tanh(│v_t│/v_reg)` │ `XF_FRICTION_REGULARIZED` │ 中 │ **XF 默认** │ | 4 处 `│` 各加反斜杠 |
| 72 | `txt/XF/08_接触与约束设计.md:688` | 5→9 | │ **粘塑性（Tanaka）** │ `f_t = μ│f_n│·(1−exp(−│v_t│/c))` │ `XF_FRICTION_TANAKA` │ 中 │ 速度相关摩擦 │ | 4 处 `│` 各加反斜杠 |
| 73 | `txt/XF/08_接触与约束设计.md:729` | 3→5 | │ 粘着面积缩放 │ `f_t = −μ│f_n│·(A_touch/A_nom)` │ `XF_FRICTION_CONTACT_AREA` │ | 2 处 `│` 各加反斜杠 |
| 74 | `txt/XF/09_非线性与线性求解设计.md:512` | 4→6 | │ **力残差** │ `max_i │R_i│ ≤ tol_f · q̃_i` │ `q̃_i`：该自由度的典型内力 │ `5e-3`（0.5%） │ | 2 处 `│` 各加反斜杠 |
| 75 | `txt/XF/09_非线性与线性求解设计.md:513` | 4→8 | │ **位移修正** │ `max_i │Δu_i│ ≤ tol_u · │Δu_in,i│` │ `Δu_in,i`：本增量内的**位移变化量** │ `1e-2` │ | 4 处 `│` 各加反斜杠 |
| 76 | `txt/XF/09_非线性与线性求解设计.md:514` | 4→8 | │ **能量** │ `│ΔΠ│ ≤ tol_e · │Π_in│`（外功增量 vs 内功增量） │ `Π_in`：本步累计外功 │ `1e-5` ~ `1e-3` │ | 4 处 `│` 各加反斜杠 |
| 77 | `txt/XF/10_瞬态与显式动力学设计.md:225` | 4→6 | │ 振幅误差 │ `ln│A│ = ½ln(1 − μ²/4 + μ⁴/16)` │ `−μ²/8 − μ⁴/32 − …` │ `−1.25e-3` 每步 │ | 2 处 `│` 各加反斜杠 |
| 78 | `txt/XF/10_瞬态与显式动力学设计.md:588` | 3→5 | │ 库仑摩擦 │ `│f_t│ ≤ μ·f_n`，超出则滑移 │ 显式下黏滑转换需要**摩擦稳化**（LS-DYNA 的 `FS/ISTUP`） │ | 2 处 `│` 各加反斜杠 |
| 79 | `txt/XF/10_瞬态与显式动力学设计.md:770` | 3→5 | │ 接触力相对动能 │ `│F_contact·v│ / E_kin` │ 保持平衡 │ | 2 处 `│` 各加反斜杠 |
| 80 | `txt/XF/11_热传导与流体求解设计.md:315` | 2→4 | │ `jacobian` │ 积分权重 × `│det J│`（**直接用作 CV 体积 / 面积**） │ | 2 处 `│` 各加反斜杠 |
| 81 | `txt/XF/11_热传导与流体求解设计.md:742` | 5→6 | │ **壁面（no-slip）** │ `u = 0`，`│T = Tw` 或绝热 │ 速度 + 温度 │ `XF_BC_WALL_NO_SLIP` │ ✔ │ | 1 处 `│` 加反斜杠 |
| 82 | `txt/XF/11_热传导与流体求解设计.md:1242` | 4→6 | │ 局部散度 │ `max_P │Σ_f (ρu·n)_f│` / 总流率 │ `1e-4` │ `XF_DIAG_ERROR` + argmax 位置 │ | 2 处 `│` 各加反斜杠 |
| 83 | `txt/XF/11_热传导与流体求解设计.md:1374` | 5→7 | │ T-F1 │ SG 格式的 `exp` 溢出 │ 数值垃圾 │ 渐近展开（`│z│>40`） │ ✅ 已设计 │ | 2 处 `│` 各加反斜杠 |
| 84 | `txt/XF/12_耦合与多物理场设计.md:787` | 4→6 | │ 质量守恒 │ `Σ│div u│ / 总流率` │ 1e-6 │ 步级 │ | 2 处 `│` 各加反斜杠 |
| 85 | `txt/XF/13_优化与参数辨识设计.md:327` | 2→4 | │ 交叉校验放在收尾而非每次迭代 │ 校验成本 `O(│S│)` 次求解，不该进主循环；但**必须做**（纪律①） │ | 2 处 `│` 各加反斜杠 |
| 86 | `txt/XF/13_优化与参数辨识设计.md:614` | 4→6 | │ **可分负荷（Fully Stressed Design）** │ 各工况独立满足 `│f_l│ ≤ 1`，求最小体积 │ 很保守（不能借力） │ 载荷工况差异极大 │ | 2 处 `│` 各加反斜杠 |
| 87 | `txt/XF/13_优化与参数辨识设计.md:670` | 3→5 | │ **活动集分析** │ 收敛后统计 `│g_i│ ≈ 0` 的约束 │ 活动约束列表 │ | 2 处 `│` 各加反斜杠 |
| 88 | `txt/XF/13_优化与参数辨识设计.md:671` | 3→5 | │ **冗余约束识别** │ 用伴随乘子 `λ_i` 判定：`│λ_i│ < 阈值` ⇒ 该约束非有效 │ 可删除的约束清单 │ | 2 处 `│` 各加反斜杠 |
| 89 | `txt/XF/13_优化与参数辨识设计.md:701` | 4→6 | │ **最小梁厚（斜坡）** │ `│dρ/dx│ ≤ tan(α)` │ 拔模角（3–7°） │ 中 │ | 2 处 `│` 各加反斜杠 |
| 90 | `txt/XF/13_优化与参数辨识设计.md:962` | 4→6 | │ **梯度型（HG）** │ `η = │∇u│`（应力梯度型） │ 应力精度 │ **默认** │ | 2 处 `│` 各加反斜杠 |
| 91 | `txt/XF/16_测试与验证方法学.md:101` | 3→5 | │ `XF_T_ASSERT_ORDER(observed, theory, tol)` │ 收敛阶 │ `│observed − theory│ ≤ tol`，§4.2 专用 │ | 2 处 `│` 各加反斜杠 |
| 92 | `txt/XF/16_测试与验证方法学.md:288` | 3→5 | │ 阶与理论一致 │ `│p − p_theory│ ≤ 0.3` │ 离散实现有缺陷（**这是 bug 信号，不是报告信号**） │ | 2 处 `│` 各加反斜杠 |
| 93 | `txt/XF/16_测试与验证方法学.md:373` | 3→5 | │ 舍入地板 │ `│e_{n} − e_{n+1}│ > 10·eps·‖u‖` │ 停止加密，改报"已达双精度" │ | 2 处 `│` 各加反斜杠 |
| 94 | `txt/XF/21_架构决策记录.md:301` | 3→4 | │ ADR-0013 │ 模块分层与 depscan 门禁 │ 层序若无门禁，半年内必然腐化 │（ADR） | 1 处 `│` 加反斜杠（⚠ 允许边界 3 > 需 2 ⇒ 多余 1 根按「两侧空白优先」判为内容竖线） |

### 4.2 表头失配（整表不渲染）· 6 处

| # | 文件:行 | N→表头 | 原文 | 建议修法 |
|---|---|---|---|---|
| 1 | `docs/DEFECTS/D-10-dense-rulings.md:5433` | 4→5 | - **⚠ 裁定 ②（★★ 三项 → `done`：判据**逐条**复核通过，不是「看起来做完了」）**：│ 项 │ 原状态 │ 裁为 │ 盘上依据（可逐条复核） │ | **表头行不是独立表格行**（行首是列表项/散文）⇒ 须把它拆成独立行 |
| 2 | `docs/DEFECTS/D-10-dense-rulings.md:5439` | 4→5 | - **⚠ 裁定 ③（★★ 撤销两项**虚标 `done`** ⇒ 订正为 `blocked`）**：事实：`S2-MESH-TOPOLOGY-B` 与 `S2-ELEM-EVAL-B` 标着 `done`，但**盘上事实不成立**。**裁决**：撤销二者的 `done` ⇒ 订正为 `blocked`（二者的 `blockedBy` 依赖**未清** ⇒ 与裁定 ④ 同一条规则）。│ 项 │ 原状态 │ 裁为 │ 盘上事实 │ | **表头行不是独立表格行**（行首是列表项/散文）⇒ 须把它拆成独立行 |
| 3 | `docs/DEFECTS/D-10-dense-rulings.md:5445` | 4→5 | - **⚠ 裁定 ⑤（★★ `owns` 订正 4 处 —— ★ 「写面清单」的两端都要查：**不虚报**与**不漏报**）**：│ 项 │ 缺陷 │ 裁决 │ 依据 │ | **表头行不是独立表格行**（行首是列表项/散文）⇒ 须把它拆成独立行 |
| 4 | `docs/DEFECTS/D-10-dense-rulings.md:5453` | 3→4 | - **⚠ 裁定 ⑦（★★ 新登记 2 项 —— ★ 均已**按主题搜既有项**，确认非重复）**：│ 新项 │ 覆盖 │ **搜项结果**（登记前必做） │ | **表头行不是独立表格行**（行首是列表项/散文）⇒ 须把它拆成独立行 |
| 5 | `docs/DEFECTS/evidence/coupled_geom_code.md:335` | 12→11 | │ 变体 │ 几何码 │ 外部模型码 │ 登记表码数 │ 对账入口 │ PM001 │ PM002 │ PM003 │ PM004 │ `failmatrix` 违规/告警/登记 │ `Coupled.h` 自身几何违规 │ | **非裸竖线**：表头与分隔行格数不等 ⇒ **整表不被 GFM 识别**；须核对二者格数 |
| 6 | `txt/XF/09_非线性与线性求解设计.md:1246` | 3→4 | │ 状态 │ 含义 │ 事件 → 动作 │　⚠ 本表事件名（XF_EVT_* 共 **14** 个）**全部是正本自拟的内部状态机事件名**，**公共面无此族**（include/ 与 src/ 实测 **0  命中**）；公共面的通知事件是 XF_EVENT_*（Comp/Registry.h:82-86，**5** 类粗粒度：PROGRESS / STEP_DONE / DIAG / PLUGIN / CANCEL）⇒ 两者**粒度与用途都不同**（本表是求解器**内部**转移，公共面是**对外通知**）⇒ ⇒ 本表事件名**不可据以编码**。 | **非裸竖线**：表头与分隔行格数不等 ⇒ **整表不被 GFM 识别**；须核对二者格数 |

### 4.3 欠列（**非本项缺陷**，顺带登记）· 16 处（正文行格数少于分隔行格数 ⇒ GFM 补空格；**不是裸竖线问题**，本项不改）

`docs/DEFECTS/evidence/coupled_geom_code.md:337` · `docs/DEFECTS/evidence/coupled_geom_code.md:338` · `docs/DEFECTS/evidence/coupled_geom_code.md:339` · `docs/DEFECTS/evidence/coupled_geom_code.md:340` · `docs/DEFECTS/evidence/heat_noconverge_class.md:236` · `docs/DEFECTS/evidence/ilu_sym_gate_proposal.md:122` · `docs/DEFECTS/evidence/public_face_batches.md:488` · `docs/DEFECTS/evidence/public_face_batches.md:490` · `docs/DEFECTS/evidence/public_face_batches.md:491` · `docs/DEFECTS/evidence/public_face_batches.md:492` · `docs/DEFECTS/evidence/public_face_batches.md:493` · `docs/DEFECTS/evidence/public_face_batches.md:494` · `docs/DEFECTS/evidence/public_face_batches.md:495` · `docs/DEFECTS/evidence/public_face_batches.md:496` · `docs/DEFECTS/evidence/public_face_batches.md:497` · `docs/DEFECTS/evidence/public_face_batches.md:498`


## §5 ★ 7 处「已确认样本」逐条复核（判据④：防样本本身是量具错）

**样本定位（口径）**：仓内**既有**、已被量具记录过的「表格列数不一致」样本 = `docs/DEFECTS/evidence/convergence_rule_gaps.md` 的过切行；既有量具 `build/b6r2/table_check.py` 记 **6 个块**（块首行 86/96/106/116/126/136），本审计按**行**记 **7 行** ⇒ **6 块 ↔ 7 行**逐行一一对应（块 106 含 2 行）。

| # | 文件:行 | N→实得 | 原文（`│` = 裸竖线） | 复核结论 | 真渲染器 |
|---|---|---|---|---|---|
| 1 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:88` | 2→7 | │ **规则原文** │ `09:880`：`│ 1 │ code == TANGENT_SINGULAR 且主导自由度是**零值且数量 ≤ 8** │ REVIEW_CONSTRAINT │ 这些自由度"不受力却能动"= 漏约束的特征 │` │ | **真缺陷**：裸竖线在代码跨内（GFM 先切分再行内解析 ⇒ 代码跨不保护竖线） | ✅ 确认 |
| 2 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:98` | 2→7 | │ **规则原文** │ `09:883`：`│ 4 │ contactMode == OPEN_CLOSE 且 churn 率 > 50% │ RELAX_CONTACT + hint「提高罚刚度或减小增量」 │ 接触开闭翻转 │` │ | **真缺陷**：裸竖线在代码跨内（GFM 先切分再行内解析 ⇒ 代码跨不保护竖线） | ✅ 确认 |
| 3 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:108` | 2→7 | │ **规则原文** │ `09:886`：`│ 7 │ code == CONTACT_CHURN 且 tryNums > maxCutback/2 │ REDUCE_STEP │ 多次切割无效说明是**罚参数**问题而非增量问题 │` │ | **真缺陷**：裸竖线在代码跨内（GFM 先切分再行内解析 ⇒ 代码跨不保护竖线） | ✅ 确认 |
| 4 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:109` | 2→7 | │ **冻结契约事实** │ `maxCutback` 是**步选项**，在 `XfStepSpec` 里（`include/XF/Solver/Analysis.h:102` `int32_t maxCutback;`）⇒ 不在故障里。默认值 5 取自 `09 篇 §6` 的默认表（`09:561`：`│ maxCutback │ 5 │ 3 ~ 20 │ 同上 │`）。⚠ `09:563-564` 明写「以上阈值的"实测"栏一律为 **TBD**…该表是**目标值**而非已验证值」⇒ **代理阈值本身建立在未实测的目标值上** │ | **真缺陷**：裸竖线在代码跨内（GFM 先切分再行内解析 ⇒ 代码跨不保护竖线） | ✅ 确认 |
| 5 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:118` | 2→7 | │ **规则原文** │ `09:887`：`│ 8 │ code == LINE_SEARCH │ ENABLE_LINE_SEARCH（若未启用）/ REDUCE_STEP（若已启用） │ 线搜索失败 │` │ | **真缺陷**：裸竖线在代码跨内（GFM 先切分再行内解析 ⇒ 代码跨不保护竖线） | ✅ 确认 |
| 6 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:128` | 2→7 | │ **规则原文** │ `09:891`：`│ 12 │ code == FORCE_RESIDUAL 且主导自由度集中在**一个接触面** │ RELAX_CONTACT │ 局部接触刚度问题 │` │ | **真缺陷**：裸竖线在代码跨内（GFM 先切分再行内解析 ⇒ 代码跨不保护竖线） | ✅ 确认 |
| 7 | `docs/DEFECTS/evidence/convergence_rule_gaps.md:138` | 2→12 | │ **规则原文** │ `09:892`：`│ 13 │ iterNums < maxIterNums 且残差**单调下降** │ REDUCE_TOLERANCE + hint 给出当前值/目标值 │ 只差一点点，典型的"阈值太严" │`；`09:893`：`│ 14 │ iterNums == maxIterNums 且残差**振荡** │ ENABLE_LINE_SEARCH │ 振荡 = 步太长 │` │ | **真缺陷**：裸竖线在代码跨内（GFM 先切分再行内解析 ⇒ 代码跨不保护竖线） | ✅ 确认 |

**逐条结论**：**7 / 7 为真缺陷**，**0 处量具错**、**0 处已修**。形态完全同构：单元格内**引用了 09 篇的整行表格原文**并放进代码跨，其中竖线未转义 ⇒ 把宿主表撑破。修法一致：**把被引表格行里的竖线逐个转义**。

---

## §6 守恒自检

| # | 检查 | 结果 |
|---|---|---|
| C1 | 本工具 vs **仓内正本口径**（独立实现）逐行对账 | 过切 **94 vs 94**，对称差 **0** |
| C2 | 表行内原始竖线总数 = 未转义 + 转义 | 134900 = 132460 + 2440，**差 0** |
| C3 | 逐行结构分解（原始竖线 = 内部分隔 + 首定界 + 尾定界 + 转义） | 失配行数 **0** |
| C4 | Σ(1 表头 + 1 分隔行 + 表体行) = 表行总数 | **24756** = **24756** |
| C5 | finding 分类计数之和 = finding 总数 | 94 + 6 + 16 = **116** |
| C6 | 过切处逐条真渲染确认 | **94 / 94**，未判定 **0** |


## §7 量具自纠记录（**先怀疑量具**的一次实证）

本审计**第一版**扫描器把「反斜杠 + 反斜杠 + 竖线」判成「裸竖线 ⇒ 列分隔符」，**多报 7 处**（`docs/DEFECTS/evidence/abi_old_path_map.md` 6 处 + `docs/DEFECTS/evidence/doc_fake_field_name.md` 1 处），**被 §6-C1 的独立对账当场拦下**。复核结论：

- **仓内正本口径**（`txt/XF/18:633` 的负向后顾正则）判该写法为**转义竖线**（不切）；**真渲染器** `markdown-it` 亦判为**字面竖线**（渲染 2 格、内容完整）；
- ⇒ 两方一致 ⇒ **是第一版扫描器错了** ⇒ 已改为「前一字符是反斜杠 ⇒ 转义」的口径（§1），**7 处假阳性撤销**。

⇒ ★ 本条是 **AGENTS.md §7 ⑫ 的正面例证**：「表格列数不一致」类报告的第一嫌疑确实是**检查脚本口径**，不是被测物。


## §8 局限与未做到（如实登记）

1. **未做任何修改**：只出审计，**116 处一处未改**（写面仅本文件 1 个新文件）⇒ 缺陷仍在仓内。
2. **§4.3 的 16 处欠列不属于本项**（缺格非裸竖线）；**§4.2 的 6 处表头失配不是裸竖线**但后果更重 ⇒ 是否并入本单由主审裁。
3. **「哪根竖线该转义」是启发式**（代码跨内不许出现格边界 + 两侧空白优先），已用真渲染器逐条复核（94/94 通过）⇒ 落地前建议主审逐条过目。
4. **离线限制**：本机**无网络**（取不到 GFM 规范原文）、**无 cmark-gfm** ⇒ 渲染判别力由 `markdown-it` 承担，**GitHub 线上渲染未实测**。
5. **未覆盖**：单列表（分隔行无竖线，与 GFM 水平线不可区分）；HTML `<table>` 内的竖线；表头/表体**无前导竖线**的表（本仓实测 **4** 张，**已全部被判为表头失配**，未漏检）。
---

## §9 复算命令（自包含 · 仓内可跑 · 与本篇读数逐字一致）

```bash
git worktree add /tmp/xf-mdpipe/wt2 5982568 && cd /tmp/xf-mdpipe/wt2   # 隔离副本（必须 /tmp；禁 git archive）
python3 /tmp/xf-mdpipe/recompute.py   # 脚本见下（存成 recompute.py）
```

```python
#!/usr/bin/env python3
# -*- coding: utf-8 -*-
r"""复算脚本 · 全仓 markdown 表格裸竖线普查（标准库 + git，仓内可跑）
口径：只按未转义的 `|` 切分（前一字符是反斜杠 ⇒ 转义 ⇒ 不切）；列数以分隔行为准；围栏代码块不参与。
"""
import re, subprocess
F=[f for f in subprocess.run(["git","-c","core.quotePath=false","ls-files","*.md"],capture_output=True,text=True).stdout.split("\n") if f]
D=re.compile(r"^[ \t]{0,3}\|?[ \t]*:?-+:?[ \t]*(?:\|[ \t]*:?-+:?[ \t]*)*\|?[ \t]*$")
G=re.compile(r"^[ \t]{0,3}(`{3,}|~{3,})")
def split(s):
    """→ (格数, 内部分隔数, 首定界, 尾定界, 转义数)"""
    b=s.strip()
    pos=[i for i,c in enumerate(b) if c=="|" and not(i>0 and b[i-1]=="\\")]
    esc=sum(1 for i,c in enumerate(b) if c=="|" and i>0 and b[i-1]=="\\")
    if not pos: return 1,0,0,0,esc
    lead=1 if b.startswith("|") else 0
    trail=1 if(b.endswith("|") and pos[-1]==len(b)-1) else 0
    lo=pos[0] if lead else -1; hi=pos[-1] if trail else len(b)
    inner=sum(1 for p in pos if lo<p<hi)
    return inner+1,inner,lead,trail,esc
def fence(L):
    f=[False]*len(L); ins=False; tok=None
    for i,l in enumerate(L):
        m=G.match(l)
        if ins:
            f[i]=True
            if m and m.group(1)[0]==tok[0] and len(m.group(1))>=len(tok): ins=False
            continue
        if m: f[i]=True; ins=True; tok=m.group(1)
    return f
T=R=O=U=H=RAW=UNC=ESC=BAD=0; sites=[]
for f in F:
    L=open(f,"rb").read().decode("utf-8").split("\n"); fe=fence(L)
    for d,l in enumerate(L):
        if fe[d] or "|" not in l or not D.match(l.strip()): continue
        if d==0 or fe[d-1] or not L[d-1].strip() or "|" not in L[d-1]: continue
        n=split(l)[0]
        if n<2: continue
        b=[]; j=d+1
        while j<len(L) and not fe[j] and L[j].strip().startswith("|"): b.append(j); j+=1
        T+=1; R+=2+len(b)
        for li in [d,d-1]+b:
            _,inner,lead,trail,e=split(L[li]); RAW+=L[li].count("|"); UNC+=inner+lead+trail; ESC+=e
            if L[li].count("|")!=inner+lead+trail+e: BAD+=1
        if split(L[d-1])[0]!=n: H+=1
        for x in b:
            c=split(L[x])[0]
            if c>n: O+=1; sites.append("%s:%d"%(f,x+1))
            elif c<n: U+=1
print("文件=%d 表=%d 表行=%d 过切=%d 欠列=%d 表头失配=%d"%(len(F),T,R,O,U,H))
print("守恒: 原始竖线=%d 未转义=%d 转义=%d 未转义+转义=%d 差=%d 逐行结构失配=%d"%(RAW,UNC,ESC,UNC+ESC,RAW-UNC-ESC,BAD))
print("过切清单=%s"%sites)
```

**预期读数**（实测于 `5982568`）：`文件=168 表=2647 表行=24756 过切=94 欠列=16 表头失配=6` · `守恒: 原始竖线=134900 未转义=132460 转义=2440 未转义+转义=134900 差=0 逐行结构失配=0`

---

**关联**：`tools/cov_anchor.py:45-48`（同口径切分）· `txt/XF/18_功能覆盖矩阵.md:633-636`（正本复算命令与分栏口径）· `build/b6r2/table_check.py`（既有量具 · 块口径）· `docs/DEFECTS/evidence/b6_round2_report.md:117`（既有量具的既存记录）· `AGENTS.md §7 ⑫`（表格列数类报告的第一嫌疑是量具）· `docs/DEFECTS/evidence/doc_fake_field_name.md`（仓内**正确**转义写法样本）
