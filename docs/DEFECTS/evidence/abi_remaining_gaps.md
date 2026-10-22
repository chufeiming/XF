# ABI 门禁复审报告 —— **独立复核**：计数与结论

> **本文件只做独立取证与复核，不改任何工具、门禁、基线、公共头。**
> 复核对象 = `docs/DEFECTS/evidence/abi_layout_fingerprint.md`（500 行 · 剩余缺口复审 + 路线 D 复审 + 第三方案）。
> 本组员**只写本文件**；未 `git add` / `commit` / `push`；未碰 `tools/**`、`docs/BACKLOG/queue.json`、
> `docs/DEFECTS/D-*.md`、`docs/ABI/**`、`include/**`、`src/**`、`tests/**`。
> 全部受控实验在隔离树（`git archive HEAD` 导出）内完成；复算脚本落在 `build/_abirev_20261022/`（`build/` 已被 `.gitignore` 忽略）。

| 项 | 值 |
|---|---|
| **复核基准 commit** | `7ecbb41`（`master`）—— 与被审报告的基准 `e6c03c4` 相比，`include/`、`docs/ABI/` **逐字节相同**（`git diff --stat e6c03c4 HEAD -- include/ docs/ABI/` 为空）⇒ 结论可平移 |
| **基线口径** | **rev2**（`git show HEAD:tools/abi.py` ⇒ `TOOL_VERSION = "rev2"`） |
| ⚠ **工作树已并发演进** | 复核期间工作树被他人推进到 **rev3**（`tools/abi.py` 工作树版 `TOOL_VERSION = "rev3"`、新增 `resolve_dim`；`docs/ABI/XF_0.2.0-abi.txt` 已被重基线为 **169 371 B**）。⇒ **所有复算一律钉在 `HEAD`（`git show HEAD:…` / `git archive HEAD`）**，否则结论不可复现 |
| 复核环境 | WSL Ubuntu-26.04 · Python 3.14.4 · g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0 · clang++ 21 · binutils 2.46 |
| 复算脚本 | `build/_abirev_20261022/{s1_base,s2_dims,s3_macroctx,s4_structs,s5_layout,s6_experiments,s8_ptrcov,s9_extra,s10_final,s11_hist,s12_check}.py` + `{compile_probe,probe_feas,probe2,probe3,probe4,guards,anon,hdrdeps,s7_d4_ptr,s7b,s11b}.sh` |
| 复核方法 | ① 纯文本重算（自写脚本）② **编译期探针**（把 `sizeof`/`offsetof` 塞进模板实参 ⇒ 诊断里直接打印常量；不需链接 / 不需运行 / 32-64 位通用 / 无需 libstdc++）③ **clang AST** 作结构体/成员枚举的独立对照 ④ 隔离树受控实验 |

---

## ① 结论摘要表（12 项）

| # | 缺口 | 报告声称 | **我的实测** | 判定 | 与负责人实测一致？ |
|---|---|---|---|---|---|
| **D1** | 符号维数的**值**漂移漏检 | B1 rc=0；影响面 **15 字段**（12 宏 + 3 枚举项） | B1 **rc=0**、快照**逐行相同**；`sizeof(XfDiagRecord)` **128 → 160**；可解析面 **16 字段 / 16 token（13 宏 + 3 枚举项）** | **成立**（且影响面比报告**大 1 个字段**） | ⚠ 部分一致：定性与量级一致；**字段数 15 → 16** |
| **D2** | 非 const 指针在 G5 永久失明 | **23** 个（`void*`13/`double*`5/`XfArena*`4/`XfMatlStore*`1） | **23** 个，类型分布**逐类一致**；但 **23/23 全部被 G5-ptr 覆盖**（147 槽位 / 49 结构体） | **成立**，但**已被另一道门禁完全覆盖** ⇒ 属**跨门禁覆盖面缺口**，非 G5 单门盲区 | ✅ 一致（数字）；定性建议下调 |
| **D3** | 结构体名改动不可见 | **≥9** 个结构体；B8 rc=0 | **9** 个，**名单逐字一致**（`XfDiagRecord`/`XfContactHistory`/`XfMatlStore`/`XfVec2`/`XfVec3`/`XfMat2`/`XfMat6`/`XfBox3`/`XfCommRecord`）；B8 **rc=0**、快照逐行相同 | **成立** | ✅ 一致 |
| **D4** | 编译器/构建配置层面布局 | 当前 **0** 实例 | **0**（7 种模式全 0：`#pragma pack`/`alignas`/`__attribute__`/`packed`/`__declspec(align`/`alignas(`/`#pragma GCC`） | **成立**（理论缺口，当前无影响面） | ✅ 一致 |
| **G1** | `FL` 行无 owner | **606 / 1242 = 48.8 %**；§③.4/§⑤ 把它读成「owner 化后**可定位**的行数」 | **名字唯一 ⇒ 可定位 = 636 / 1242 = 51.2 %**；**名字非唯一（无 owner）= 606 / 1242 = 48.8 %**（141 个名字被 ≥2 结构体共用）；777 个不同名字 | **成立**；**数字对、表述方向错**（详见 §⑤-N1） | ✅ **一致**（与负责人的 636/606 独立复算**完全吻合**） |
| **G2** | 「消失型」误诊 | **4** 个写法都读成「字段·消失」 | **4** 个写法实测**全部 rc=1 且全部读成「[字段·消失]」**（缩进 4→8 / `= 0` / 多声明符 / 类型跌出白名单） | **成立** | ✅ 一致 |
| **G3** | `EN` 族整块消失 | B9：2641 → 2626 ⇒「**15 条 `EN`** 一次性消失」 | B9：rc=1、2641 → 2626 ✅；但消失的是 **8 条 `EN` 条目**（`XfRegKind` 的 8 个成员）⇒「15」是**物理行数**，不是 `EN` 条目数 | **成立**；**数字单位错**（详见 §⑤-N2） | ⚠ 部分一致：现象一致；**单位需订正** |
| **P1** | `size_t` 字段宽度歧义 | **3** 个 | **3** 个 | **成立** | ✅ 一致 |
| **P2** | 32/64 位布局差不可表达 | 96/159（60.4 %）、409/1265（32.3 %）、最大 132 B / 60 B、最多 505 条假红 | **逐个一致**：96/159、409/1265、`XfMatlStateDesc` 260→392（Δ**132**）、`XfElemVtable.layerDecomp` 76→136（Δ**60**）、假红上限 **505** | **成立** | ✅ 一致 |
| **O1** | 治理成本：1242 条字段散文进契约 | 1242/1242 带 `///<`；A10/A10b/A11 判红 | **1242 / 1242** ✅；A10/A10b/A11 实测 **rc=1** ✅ | **成立**（**治理/文档问题**，非检测缺口） | ✅ 一致 |
| **O2** | 判据脆弱性 | 白名单未扩 + 3 类写法整条消失 | 白名单未扩 ⇒ **23** 失明；三类写法 ⇒ 条目消失实测复现 | **成立**（与 D2/G2 **重叠**，建议合并） | ✅ 一致 |
| **O3** | 历史可比性 | rev1→rev2 语义变更 | 1232 → 1242，名字多重集 **+10 / −0**、旧序列是新序列**按序子序列** ✅；rev1 → rev2 体积 **+67.9 %** | **成立**（**治理/可比性问题**，非检测缺口） | ✅ 一致 |

**总判定**：12 项 **全部成立**（无「不成立」项）；其中 **G3 的数字单位错**、**D1 的影响面少算 1**、**G1 的表述方向错**，其余数字与报告**逐字一致**。

---

## ② 数字逐项复算表

> 所有命令均在 WSL 下执行；基线数据一律取自 `git show HEAD:docs/ABI/XF_0.2.0-abi.txt`（**钉在 rev2**）。

### 2.1 基线与体积

| 量 | 报告值 | **我的值** | 复算命令 |
|---|---|---|---|
| 基线字节 | 169 329 B | **169 329** ✅ | `git show HEAD:docs/ABI/XF_0.2.0-abi.txt \| wc -c` |
| 基线物理行 | 2641 | **2641** ✅ | 同上 `\| wc -l` |
| `FL` 条数 | 1242 | **1242** ✅ | `grep -c '^FL '` |
| `FN` 条数 | 450 | **450** ✅ | `grep -c '^FN '` |
| `EN` 条数 | 487 | **487** ✅ | `grep -c '^EN '` |
| 头注释行 `# ` | 68 | **68** ✅ | `grep -c '^# '` |
| `EN` 族**物理行** | 881（394 条成员文本含换行） | **881**（续行 **394**）✅ | `s10_final.py`：`EN_continuation_lines = 394` |
| 行数闭合核对 | 68+450+881+1242 = 2641 | **2641** ✅ | `s10_final.py`：`row_sum_check = 2641` |
| `FL` 段字节 | 82 503 B | **82 503** ✅ | `s1_base.py`：`FL_section_bytes = 82503` |
| 尾随注释占 `FL` 段 | 56 335 B / **68.3 %** | **56 335 B / 68.28 %** ✅ | `s2_dims.py`：`comment_text_bytes = 55093` + `comment_separator = 1242` ⇒ 56 335；`comment_share_FL = 68.28%` |
| rev1 基线（`cd497ea`） | 100 825 B / 2626 行 / 1232 `FL` / `FL` 段 14 385 B | **逐项一致** ✅ | `git show cd497ea:docs/ABI/XF_0.2.0-abi.txt \| wc -c/-l`；`s2_dims.py` |
| rev1 → rev2 增量 | +68 504 B = **+67.9 %**；`FL` 段 **×5.74** | **+68 504 B / +67.9 %**；**×5.74** ✅ | `s2_dims.py` |
| 剥尾随注释后的同口径基线 | **112 994 B** | **112 994** ✅ | `s2_dims.py`：`stripped_baseline_B = 112994`（`169329 − 56335 = 112994`） |
| 同口径增量 | +12.1 % | **+12.07 %** ✅ | `112994 / 100825 − 1` |
| 名字多重集迁移 | +10 / −0（旧序列是新序列的按序子序列） | **+10 kinds / −0 occurrences**；**子序列 = True** ✅ | `s2_dims.py`：`rev1_seq_is_subseq_of_rev2 = True` |
| rev2 后带 `///<` 的 `FL` 行 | 1242 / 1242 | **1242 / 1242** ✅ | `s1_base.py`：`fl_with_docmark = 1242` |

### 2.2 G1（字段名唯一性）—— **本复核的核心争议点**

| 量 | 报告值 | **我的值** | 复算命令 |
|---|---|---|---|
| 不同字段名 | 777 | **777** ✅ | `s1_base.py`：`distinct_names = 777` |
| 被 >1 个结构体共用的名字 | 141 | **141** ✅ | `s1_base.py`：`shared_names = 141` |
| **名字唯一 ⇒ 可定位** | （报告未单列；§③.4/§⑤ 把 606 读成可定位） | **636 / 1242 = 51.2 %** ✅ | `s1_base.py`：`rows_name_unique = 636 (51.2%)` |
| **名字非唯一 ⇒ 无 owner** | 606 / 1242 = **48.8 %** | **606 / 1242 = 48.8 %** ✅ | `s1_base.py`：`rows_name_shared = 606 (48.8%)` |
| 共用最多的名字 | `_pad0`×97 · `structSize`×92 · `kind`×32 · `domainNums`×9 · `_pad1`×8 · `linalgOpts`×8 · `version`×7 · `name`×7 | **逐项一致** ✅（另：`dofNums`×6 · `itemNums`×6 · `status`×6 · `value`×6） | `s1_base.py`：`top_shared_names` |
| （我的补充度量）名字跨**头文件**共用的行数 | 报告未给 | **584 / 1242 = 47.0 %**（131 个名字跨头共用） | `s1_base.py`：`rows_multi_header = 584` |

### 2.3 类型分布与 P1

| 量 | 报告值 | **我的值** | 复算命令 |
|---|---|---|---|
| 类型分布 | `int32_t` 549 · `double` 291 · `int64_t` 140 · `XfScalar` 34 · `const char*` 20 · … · `size_t` 3 | **逐项一致** ✅（`size_t` = 3 ⇒ P1 成立） | `s1_base.py`：`type_dist` |
| `size_t` 字段 | 3 | **3** ✅ | 同上 |

### 2.4 结构体 / 成员 / D2 / D3

| 量 | 报告值 | **我的值** | 复算命令 |
|---|---|---|---|
| 公共头 | 68（其中 56 个含结构体） | **68 / 56** ✅ | `s5_layout.py`：`ast_headers_ok = 68`；`find include/XF -name '*.h' \| wc -l` |
| 公共结构体 | 159 | **159** ✅（clang AST 与自写解析器**双路一致**，差集为空） | `s5_layout.py`：`ast_distinct_structs = 159` / `rx_structs = 159`；`ast_minus_rx_members = {}` |
| 成员（可取 `offsetof`） | 1265 | **1265** ✅（`probes_not_evaluated = 0` ⇒ 全部真被编译器求值） | `s5_layout.py`：`members_with_offsetof = 1265` |
| D2：G5 快照里**完全不出现**的成员 | 23（`void*`13 / `double*`5 / `XfArena*`4 / `XfMatlStore*`1） | **23**，类型分布**逐类一致** ✅ | `s4_structs.py`：`members_not_in_snapshot = 23` |
| D2：是否已被 G5-ptr 覆盖 | 「部分覆盖」 | **23 / 23 全部覆盖**（G5-ptr = 147 槽位 / 49 结构体） | `s8_ptrcov.py`：`blind_covered_by_abi_ptr = 23 / 23` |
| D3：基线全文**不出现**的结构体名 | 9（名单见 §①） | **9**，名单**逐字一致** ✅ | `s4_structs.py`：`struct_names_absent_from_baseline = 9` |
| D4：`#pragma pack`/`alignas`/`__attribute__`/`packed` 等 | 0 | **0**（7 种模式全 0）✅ | `s7_d4_ptr.sh` |

### 2.5 路线 D 成本与平台假红

| 量 | 报告值 | **我的值** | 复算命令 |
|---|---|---|---|
| 公共头不可共处一个 TU | 冲突 | **复现**：`Mesh/Renumber.h` vs `Linalg/Ordering.h` ⇒ 5 个 error（`XF_ORDER_NATURAL`/`AMD`/`COLAMD`/`RCM`）✅；且两组**取值不同**：`XF_ORDER_COLAMD` 2 vs 3、`XF_ORDER_RCM` 3 vs 4（`NATURAL` 0=0、`AMD` 1=1） | `compile_probe.sh`（`g++ -std=c++20 -I include -fsyntax-only`） |
| 最小 32/64 例 | `sizeof` 8→16、`offsetof` 4→8 | **8 / 16**、**4 / 8** ✅ | `compile_probe.sh`（汇编立即数 `movl $8`/`$16`/`$4`/`$8`） |
| `sizeof` 在 32/64 位不同的结构体 | 96 / 159（60.4 %） | **96 / 159（60.4 %）** ✅ | `s5_layout.py` |
| `offsetof` 不同的成员 | 409 / 1265（32.3 %） | **409 / 1265（32.3 %）** ✅ | `s5_layout.py` |
| 最大 `sizeof` 差 | 132 B（`XfMatlStateDesc` 260 → 392） | **132**（32=260 / 64=392）✅ | `s5_layout.py` |
| 最大 `offsetof` 差 | 60 B（`XfElemVtable.layerDecomp` 76 → 136） | **60**（32=76 / 64=136）✅ | `s5_layout.py` |
| 32 位构建上锁 64 位基线的判红上限 | 最多 **505** 条 | **505**（96 + 409）✅ | `s5_layout.py`：`max_red_entries = 505` |
| 仓库原生例 `XfRegEntry` | 28 → 40（Δ12）；`provider` 20/24、`handle` 24/32 | **逐项一致** ✅（64: kind 0/abiVersion 4/version 8/_pad0 12/name 16/provider 24/handle 32；32: provider 20/handle 24） | `s5_layout.py` |
| 指纹基线体积 | **37 535 B**（159 `sizeof` + 1265 `offsetof` = 1424 条） | 条目数 **1424** ✅；**体积：我的自定格式 39 188 B / 1480 行（含 56 行头注释）= 基线的 23.1 %** ⇒ 报告的 37 535 B / 22.2 % **依赖其未公开的文本格式，无法独立复现** | `s5_layout.py`：`fingerprint_lines / fingerprint_bytes` |
| 构建依赖 | 32 位 glibc 头缺 ⇒ 须 `-ffreestanding` + multilib | **复现**：`g++ -m32` 连 `bits/c++config.h` 都缺 ⇒ 32 位那半边**只能** `-m32 -ffreestanding`（XF 公共头 68 个里**仅 1 个**（`Core/Status.h`）include 系统头，且 `<stdint.h>`/`<stddef.h>` 属 freestanding 头 ⇒ 可编译）✅ | `probe_feas.sh` / `hdrdeps.sh` |

### 2.6 门禁自身状态与历史收益

| 量 | 报告值 | **我的值** | 复算命令 |
|---|---|---|---|
| `python3 tools/abi.py --check --root .` | 「快照一致（0.2.0，2641 条）」rc=0 | **一致** ✅ | `s7b.sh`（隔离树） |
| `python3 tools/abi.py --selftest` | 正控 11 / 负控 2 · asserts=25 failed=0 | **正控 11 条 / 负控 2 条 · asserts=25 failed=0** ✅ | `s7_d4_ptr.sh`（隔离树） |
| 历史 2 次漏检的 `sizeof`/`offsetof` | 零变化 ⇒ 路线 D 历史收益 = 0 | **实测零变化** ✅：`XfFieldSpec` sizeof 48→48 / `offsetof(kind)` 8→8；`XfMatDesc` sizeof 64→64 / `offsetof(valueKind)` 8→8（commit `d0673da96f3e` 前后，64 位） | `s11_hist.py` |

---

## ③ D1 范围专项（方案 E 收益面）

### 3.1 `FL` 条目里的数组维数总量

| 量 | 报告值 | **我的值** | 复算命令 |
|---|---|---|---|
| 带数组维数的 `FL` 字段 | **63** | **63** ✅ | `s10_final.py`：`dim_fields = 63` |
| 维数 **token** 总数（字段级计数漏掉了多维数组的第二个 token） | 报告未单列 | **69**（63 字段 + 6 个二维字段各多 1 token） | `s10_final.py`：`dim_tokens = 69` |
| 字段级分桶（报告口径：单 token / 多 token 分开） | 字面量 41 · 宏符号 15 · 表达式 7 | **字面量 41 · 单 token 符号 15 · 多 token 6 · 单 token 表达式 1** ⇒ 与报告的 41/15/**7** **完全一致**（7 = 6 多 token + 1 表达式）✅ | `s10_final.py`：`report_style_field_buckets = {'symbol': 15, 'literal': 41, 'multi_token': 6, 'expr': 1}` |

### 3.2 token 粒度的可解析性分类（**这才是方案 E 的真实收益面**）

| 类别 | 数量 | 判据 |
|---|---|---|
| **公共头里的整型宏**（非条件块内） | **13** | 宏定义在**公共头**且值为整数字面量、且**不在语义条件块内** |
| **枚举项值** | **3** | token 是公共头里的枚举成员（`XF_QG_COUNT`∈`XfQualityGrade`=5；`XF_SYMCHK_COUNT`∈`XfSymmCheckItem`=6，**两处**使用） |
| 字面量 | 52 | `[3]` `[64]` … |
| 表达式（不可解析） | **1** | `[256 * 8]`（`Post/Result.h::hyst`） |
| **不可解析合计** | **1** | 仅 1 个表达式 token；**无「非公共头」/「歧义同名」/「条件块内」实例** |

⇒ **方案 E 收益面 = 16 个字段 / 16 个 token（13 宏 + 3 枚举项）**。

### 3.3 逐条明细（16 个受益字段）

| 头文件 | 字段 | 维数 token | 解析源 | 值 |
|---|---|---|---|---|
| `Comp/Registry.h` | `text` | `XF_DIAG_TEXT_MAX` | 宏 `Core/Diag.h:60` | 96 |
| `Core/Diag.h` | `text` | `XF_DIAG_TEXT_MAX` | 同上 | 96 |
| `Solver/Convergence.h` | `actionHint` | `XF_DIAG_TEXT_MAX` | 同上 | 96 |
| `Solver/CoupledFault.h` | `actionHint` | `XF_DIAG_TEXT_MAX` | 同上 | 96 |
| `Material/MaterialModel.h` | `unit` / `name` / `v` | `XF_MATL_STATE_CAP` | 宏 `MaterialModel.h:64` | 32 |
| `Material/Viscoelastic.h` | `term` / `q` | `XF_VISCO_PRONY_MAX` | 宏 `Viscoelastic.h:54` | 8 |
| `Mesh/Mesh.h` | `N` | `XF_ELEM_MAX_NODE` | 宏 `Mesh.h:159` | 24 |
| `Mesh/Mesh.h` | **`dNdx`** | `['3', 'XF_ELEM_MAX_NODE']` | 宏 `Mesh.h:159` | 24 |
| `Mesh/Quality.h` | `gradeNums` | `XF_QG_COUNT` | **枚举项** `XfQualityGrade` | 5 |
| `Mesh/Quality.h` | `counts` | `XF_QUALITY_HIST_BINS` | 宏 `Quality.h:62` | 32 |
| `Mesh/Symmetry.h` | `itemPass` / `itemBreakNums` | `XF_SYMCHK_COUNT` | **枚举项** `XfSymmCheckItem` | 6 |

### 3.4 「条件块内定义」这一类（**负责人裁定：条件块内的宏不解析 ⇒ 记 token**）

**实测结论：该类当前为空 ⇒ 负责人的裁定不会削减方案 E 的收益面。**

- 全仓公共头里的**语义条件块**只有 `#ifdef __cplusplus`（`extern "C"` 包裹）与 `Elem/Eval.h:91` 的 `#ifndef XF_ELEM_GEOM_MISMATCH`；
- 6 个维数用宏（`XF_DIAG_TEXT_MAX` / `XF_MATL_STATE_CAP` / `XF_VISCO_PRONY_MAX` / `XF_ELEM_MAX_NODE` / `XF_QUALITY_HIST_BINS` / `XF_CONV_MAX_DOF`）的**唯一定义点**全部只被**头文件 include guard**（`#ifndef XF_XXX_H`）包裹，**不在任何语义条件块内**；
- ⇒ 13 个宏 token **全部可解析**；「条件块内 → 记 token」的退化路径**当前不会被触发**。

复算命令：`s3_macroctx.py`（逐个打印定义点 + 条件栈）、`guards.sh`（列出全仓语义条件块）。

### 3.5 与报告的差异

| 量 | 报告 | **我** | 差异原因 |
|---|---|---|---|
| 受益字段数 | 15（12 宏 + 3 枚举） | **16（13 宏 + 3 枚举）** | 报告按**字段级**分桶，`XfElemPoint.dNdx`（维数 `['3','XF_ELEM_MAX_NODE']`，多 token）被归入「表达式」桶 ⇒ **漏算 1 个字段**；按 token 粒度它同样可解析 |

---

## ④ 负控六例复核（隔离树实测）

**隔离树构造**：`git archive HEAD | tar -x -C build/_abirev_20261022/cases/<用例>` ⇒ 每次都从 **rev2 干净树**开始；变异只改**一个**文件的**一处**。

| 用例 | 变异位置 | 报告 rc | **我的 rc** | 我的诊断原文摘录 | 判定 |
|---|---|---|---|---|---|
| **A8** | 字段**外**的文档块散文：`Comp/Registry.h:69` `/// 注册表条目（**只读视图**）` → 追加「· 散文改写」 | 0 | **0** ✅ | `abi: 快照一致（版本 0.2.0，2641 条）`；快照 **2641 行 / `FL` 1242 / `EN` 487，逐行相同 = True** | ✅ 一致 |
| **A9** | 文件头**说明段**的「职责」行：`Core/Diag.h` ` *  职责:   断言宏、传播宏与结构化诊断上报` → 追加「（散文改写）」 | 0 | **0** ✅ | 同上（快照逐行相同 = True） | ✅ 一致 |
| **A12** | **非头文件**：`docs/README.md`（BOM + `# docs —— 受管资产目录`）改写正文 | 0 | **0** ✅ | 同上 | ✅ 一致（⚠ 首跑锚点 `# XF` 在该文件里**不存在** ⇒ 变异落空，我已换锚点重跑；报告的用例本身有效） |
| **A10** | 字段行 `///<` **换成** `/* */`：`Registry.h` `int32_t _pad0;` 行 | 1 | **1** ✅ | `+ 新增：FL _pad0 int32_t`<br>`[字段·尾随注释变化] include/XF/Comp/Registry.h：_pad0（///< 显式填充至 8 字节对齐 → （无））` | ✅ 一致（诊断比报告更精确：报的是**尾随注释变化**而非笼统的「判红」） |
| **A10b** | 字段行 `///<` **之后追加** `/* */` | 1 | **1** ✅ | `[字段·尾随注释变化] include/XF/Comp/Registry.h：_pad0（///< 显式填充至 8 字节对齐 → ///< 显式填充至 8 字节对齐 /* 追加块注释 */）` | ✅ 一致（**块注释被吸进被记的行注释文本** ⇒ 报告该判断成立） |
| **A11** | 字段行 `///<` 注释改写 | 1 | **1** ✅ | `[字段·尾随注释变化] include/XF/Comp/Registry.h：_pad0（///< 显式填充至 8 字节对齐 → ///< 显式填充至 8 字节对齐（改过））` | ✅ 一致 |

**六例结论**：报告的负控结论**全部成立**。补充两点实测细节：
1. A10/A10b/A11 的诊断**并非**「空泛的判红」，而是精确的 `[字段·尾随注释变化]`（含旧/新注释全文）；
2. A8/A9/A12 三例**快照逐行相同 = True**（不只是 rc=0），即散文改动**完全不进快照**。

### 4.1 支撑 12 项缺口的其余受控实验（同台跑）

| 用例 | 变异 | **我的 rc** | 我的实测 | 支撑的缺口 |
|---|---|---|---|---|
| **B1** | `Core/Diag.h` `#define XF_DIAG_TEXT_MAX 96` → `128` | **0** | 快照 **逐行相同 = True**；`sizeof(XfDiagRecord)` **128 → 160**（+32） | **D1 真漏检** |
| **B2** | 宏**记法**改名（`XF_DIAG_TEXT_MAX` → `…_V2`，含**全部 11 处使用点**） | **1** | `[字段·维数变化] include/XF/Comp/Registry.h：text（[XF_DIAG_TEXT_MAX] → [XF_DIAG_TEXT_MAX_V2]）` 等逐头列出 | 对照：记法被冻住、**值没有** ⇒ D1 |
| **B3** | 字段缩进 4 → 8 空格 | **1** | `[字段·消失] include/XF/Comp/Registry.h：FL kind int32_t ///< XfRegKind 取值`（快照 2641→2640，`FL` 1242→1241） | **G2** |
| **B4** | 加默认初始化器 `= 0` | **1** | 同上「[字段·消失]」 | **G2** |
| **B5** | 多声明符 `int32_t _pad0, _pad1;` | **1** | `[字段·消失] include/XF/Comp/Registry.h：FL _pad0 int32_t ///< 显式填充至 8 字节对齐` | **G2** |
| **B6** | `const void* handle;` → `double* handle;` | **1** | `[字段·消失] include/XF/Comp/Registry.h：FL handle const void* ///< 组件对象指针（**只读**，由组件自解释）` | **D2 + G2** |
| **B7** | `XfRegEntry._pad0` → `_pad1` | **1** | `[字段·改名] include/XF/Comp/Registry.h：_pad0 → _pad1`（`FL` 条数仍 1242 ⇒ 定位到**头文件**、定位不到结构体） | **G1** |
| **B8** | 结构体 `XfDiagRecord` → `XfDiagRecord2`（全部出现处） | **0** | 快照 **逐行相同 = True** | **D3 真漏检** |
| **B9** | `typedef enum XfRegKind {` → `typedef enum XfRegKind : int32_t {` | **1** | 快照 **2641 → 2626**（−15 **物理行**）；`EN` 条目 **487 → 479**（**−8 条**）；`FL` 仍 1242 | **G3**（单位见 §⑤-N2） |

复算命令：`python3 build/_abirev_20261022/s6_experiments.py`、`s9_extra.py`（A12b / B2b / B9 / B1b）。

---

## ⑤ 我自己新发现的问题

### N1 ⚠ **G1 的方向被读反（报告 §①.3 vs §③.4/§⑤ 自相矛盾）**

- 报告 §①.3 G1 的口径是**正确**的：`FL` 行无 owner ⇒「**名字被共用的** `FL` 行 = 606 / 1242 = 48.8 %」⇒ 这 606 行**当前定位不到**结构体。
- 但 §②.1 / §②.5 / §③.4 / §⑤ 把同一个 606 写成「owner 化 ⇒ **606 行可定位**」/「**48.8 % 的 `FL` 行可定位到结构体 + 成员**」。
  - 按字面读，owner 化后**全部 1242 行都带 owner ⇒ 100 % 可定位**；
  - 606 的正确语义是「owner 化的**增量收益** = 当前不可定位的 606 行」。
- **数字对**（606 = 名字非唯一的行数 = 当前不可定位的行数 = H 的增量收益行数）；**表述方向错**（把「增量」写成了「总量」）。
- **方案 H 的收益量级不受影响**：H 的增量收益本就是 606 行（那 636 行本来就能靠唯一名字定位）。⇒ **只有表述需要订正，取舍结论不需要动**。
- **与负责人的实测一致**：负责人独立测得「名字唯一（可定位）= 636 / 1242 = 51.2 %」「名字非唯一（无 owner）= 606 / 1242 = 48.8 %」，与我**逐位一致**。

### N2 ⚠ **G3 的「15 条 `EN`」是物理行数、不是 `EN` 条目数**

- 报告 §①.3：「快照 2641 → 2626 ⇒ **15 条 `EN`** 一次性消失」；§①.6 小结表同样写「B9：2641 → 2626（−15）」。
- 实测：`XfRegKind` 的枚举成员 **8** 个 ⇒ 消失的是 **8 条 `EN` 条目**；`487 → 479`（**−8**）。`2641 − 2626 = 15` 是**物理行**差（`EN` 成员文本含换行 ⇒ 8 条条目占 15 个物理行）。
  - 独立佐证：`s12_check.py` ⇒ `XfRegKind_EN_entries = 8`、`XfRegKind_EN_physical_lines = 15`（**恰好** 15 ⇒ 证明 15 是物理行数）。
- ⇒ 应订正为「**8 条 `EN` 条目（占 15 个物理行）**一次性消失」。

### N3 ⚠ **方案 E 的收益面被少算 1 个字段**

- 报告：15 个字段（12 宏 + 3 枚举）；实测：**16 个字段 / 16 个 token（13 宏 + 3 枚举）**。
- 漏的是 `Mesh/Mesh.h::XfElemPoint.dNdx`（维数 `['3', 'XF_ELEM_MAX_NODE']`）—— 报告的**字段级**分桶把它归进「表达式（多 token）」桶，但它的 `XF_ELEM_MAX_NODE` token **同样可解析为 24** ⇒ 方案 E（按 token 解析）**照样能闭住它**。
- ⇒ D1 的收益面比报告写的**更大**（不是更小）⇒ 「方案 E 闭 D1」的结论**更强**。

### N4 ⚠ **路线 D 指纹基线体积「37 535 B」不可独立复现（格式相关）**

- 1424 条**条目数**我复现为 ✅（159 + 1265）。
- 但**字节数**取决于未被公开的文本格式。我用自定格式（`S <结构体> <字节>` / `M <结构体>.<成员> <偏移>` + 每头一行 `# <路径>`）测得 **39 188 B / 1480 行 = ABI 基线的 23.1 %**（报告：37 535 B / 22.2 %）。
- ⇒ 报告的成本数字**方向可用、精确值不可复现**；若要进台账，建议写成「**约 38–39 KB（≈ 22–23 %）**」或补上格式定义。

### N5 ⚠ **仓库自身数字已过期：`tools/abi.py` 头注与实测不符**

- `tools/abi.py`（rev2）头注自陈：「全仓 **48.1 %** 的字段名被别的结构体共用」「失明的 **22** 个非 const 指针字段」。
- 实测：**48.8 %**（606/1242）与 **23** 个。
- ⇒ 报告用的 48.8 % / 23 才是对的；**仓库内的工具自陈（48.1 % / 22）没跟上** ⇒ 属**文档漂移**（建议随 rev3 一并订正，否则下一个复核者会被头注带偏）。

### N6 ⚠ **工作树已并发演进到 rev3 ⇒ 所有复算必须钉 commit**

- 复核期间：`tools/abi.py` 工作树版变为 **rev3**（新增 `resolve_dim`，即**方案 E 已开始落地**）；`docs/ABI/XF_0.2.0-abi.txt` 工作树版已被重基线为 **169 371 B**（rev2 为 169 329 B，差 +42 B = 若干 `=值` 后缀）。
- 复核收尾时 `git status --porcelain` 显示 **`include/XF/**` 有 46 个文件处于已修改状态**（并发组员在动公共头）⇒ 工作树是**移动靶**。
- ⇒ 若用工作树跑复算，**所有 `FL` 行文本与体积都会变**，且 D1 已被 rev3 部分关闭 ⇒ **被审报告的结论只对 rev2 成立**。
- 我已全部复算钉在 `HEAD`（`git show HEAD:…` / `git archive HEAD`）；`HEAD` 与报告基准 `e6c03c4` 的 `include/`、`docs/ABI/` **逐字节相同** ⇒ 结论平移无碍。
- ⇒ **建议负责人**：任何引用本报告数字的台账条目，**必须标注 commit**（`7ecbb41` / rev2 口径），否则不可复现。

### N7 ✅ **两组同名枚举项的具体取值差异（报告只说「取值不同」，此处补齐）**

`Mesh/Renumber.h` vs `Linalg/Ordering.h`：`XF_ORDER_NATURAL` 0 vs 0（**同**）、`XF_ORDER_AMD` 1 vs 1（**同**）、`XF_ORDER_COLAMD` **2 vs 3**（**不同**）、`XF_ORDER_RCM` **3 vs 4**（**不同**）⇒ 4 个同名项里**有 2 个取值真的不同** ⇒ 这是一条**真实的 ABI 面缺陷**（同名枚举项在不同头里取值不一致），不只是「不能共 TU」的编译障碍。

### N8 ✅ **「公共头不依赖系统头」这一有利事实（报告未提，对方案 D 是好消息）**

68 个公共头里**只有 1 个**（`Core/Status.h`）include 系统头，且用的是 `<stdint.h>`/`<stddef.h>`（**freestanding 头**）⇒ `-m32 -ffreestanding` **可编译**（本复核的 126 个探针 TU 全部**完成求值**：`probes_not_evaluated = 0`，每个探针都产出了常量；探针刻意用 incomplete-type 诊断承载常量，故编译退出码非 0 属预期）。⇒ 路线 D 的 32 位那半边**在本机可行**，但 **CI 仍需 32 位工具链**（本机无 32 位 libstdc++ ⇒ 只能走 freestanding ⇒ CI 需装 multilib）。

---

## ⑥ 建议登记为独立条目的缺口清单

> ⚠ **不直接改 `docs/BACKLOG/queue.json`**（那是负责人的路权）。以下仅为**建议清单**，供负责人裁定后再登记。

| id 建议 | 缺口 | 复审实测数字 | 建议定性 | 建议优先级 |
|---|---|---|---|---|
| **ABI-GAP-01** | 符号维数的**值**不可见（D1） | B1 rc=0 + 快照逐行相同；`sizeof(XfDiagRecord)` 128→160；可解析面 **16 字段 / 16 token（13 宏 + 3 枚举）**；条件块内实例 **0** | **检测缺口（真漏检）** | **高** |
| **ABI-GAP-02** | 结构体名不进快照（D3） | **9** 个结构体名完全不出现在基线；B8 rc=0 + 快照逐行相同 | **检测缺口（真漏检）** | **高** |
| **ABI-GAP-03** | `FL` 行无 owner（G1） | 可定位 **636** 行 / 不可定位 **606** 行（48.8 %）；141 个名字被多结构体共用；跨头共用 **584** 行（47.0 %）；B7 只定位到头文件 | **诊断缺口**（表述须订正：606 是**增量**收益，不是 owner 化后的可定位总量） | **中** |
| **ABI-GAP-04** | 「消失型」误诊（G2） | **4** 类写法全部读成「[字段·消失]」 | **诊断缺口** | **中** |
| **ABI-GAP-05** | `EN` 族整块消失（G3） | 单个枚举 ⇒ **8 条 `EN` 条目（15 个物理行）**一次性消失 | **诊断缺口**（数字须改单位） | **中** |
| **ABI-GAP-06** | 32/64 位布局差在纯文本层不可表达（P2） | **96/159** 结构体、**409/1265** 成员、最大 **132 B / 60 B**、假红上限 **505** 条 | **平台缺口** | **中** |
| **ABI-GAP-07** | `size_t` 宽度歧义（P1） | **3** 个字段 | **平台缺口** | 低 |
| **ABI-GAP-08** | 非 const 指针在 G5 失明（D2） | **23** 个成员（`void*`13/`double*`5/`XfArena*`4/`XfMatlStore*`1），**23/23 已被 G5-ptr 覆盖** | **已被覆盖** ⇒ 建议**降级为「门禁分工声明」**（在 `tools/abi.py` 头注写明「这 23 个由 G5-ptr 负责」），**不单列为新缺口** | 低 |
| **ABI-GAP-09** | packing / 对齐 / 构建选项（D4） | `include/` 下 7 种模式 **0** 命中 | **理论缺口（当前 0 实例）** ⇒ 登记为**观察项**即可 | 低（观察） |
| **ABI-GAP-10** | 字段尾随注释进契约（O1） | **1242/1242** 带 `///<`；A10/A10b/A11 判红；体积 **56 335 B = `FL` 段 68.3 %** | **治理/文档问题**（非检测缺口）⇒ 负责人自裁「注释留不留契约」 | 负责人自裁 |
| **ABI-GAP-11** | 判据脆弱性（O2） | 白名单未扩（→ 23 失明）+ 3 类写法（→ 条目整条消失） | **与 GAP-04 / GAP-08 重复** ⇒ 建议**合并**入二者，不单列 | 低 |
| **ABI-GAP-12** | 0.2.0 基线语义变更（O3） | 1232→1242 一对一迁移（+10/−0，按序子序列）；rev1→rev2 体积 **+67.9 %**（同口径 +12.1 %） | **治理/可比性问题**（非检测缺口）⇒ 负责人自裁 | 负责人自裁 |

### 附：建议同时登记的「文档订正」项（非缺口）

| id 建议 | 内容 | 依据 |
|---|---|---|
| **ABI-DOC-01** | 订正 `tools/abi.py` 头注的「48.1 %」「22 个」⇒ **48.8 %**、**23** | N5 |
| **ABI-DOC-02** | 订正被审报告 §③.4/§⑤ 的 606 表述方向（增量 vs 总量） | N1 |
| **ABI-DOC-03** | 订正被审报告 §①.3/§①.6 的「15 条 `EN`」⇒ **8 条条目（15 个物理行）** | N2 |
| **ABI-DOC-04** | 订正被审报告 §③.1/§①.6 的方案 E 收益面 **15 → 16 字段 / 16 token（13 宏 + 3 枚举）** | N3 |
| **ABI-DOC-05** | 路线 D 指纹体积写成「**≈ 38–39 KB（≈ 22–23 %）**」或补格式定义 | N4 |
| **ABI-DOC-06** | 登记同名枚举项取值不一致（`XF_ORDER_COLAMD` 2/3、`XF_ORDER_RCM` 3/4） | N7 |

---

## 附 A：复核的可复现步骤（全部在隔离树 / `build/` 下，仓库零改动）

```bash
# 0) 基准（钉在 rev2；工作树已演进到 rev3，务必用 HEAD）
cd /mnt/e/MiniMax/XF
git show HEAD:docs/ABI/XF_0.2.0-abi.txt | wc -c -l      # 169329 / 2641
git show HEAD:tools/abi.py | grep -n TOOL_VERSION        # TOOL_VERSION = "rev2"

# 1) 纯文本复算（基线总量 / 注释体积 / 字段名唯一性 / 维数分类）
python3 build/_abirev_20261022/s1_base.py
python3 build/_abirev_20261022/s2_dims.py
python3 build/_abirev_20261022/s3_macroctx.py
python3 build/_abirev_20261022/s10_final.py

# 2) 结构体 / 成员普查（自写解析器）+ clang AST 独立对照 + D2 / D3
python3 build/_abirev_20261022/s4_structs.py
python3 build/_abirev_20261022/s5_layout.py

# 3) 受控实验（隔离树 ⇒ 仓库零改动）
python3 build/_abirev_20261022/s6_experiments.py   # A8/A9/A10/A10b/A11/B1..B8
python3 build/_abirev_20261022/s9_extra.py          # A12b / B2b / B9 / B1b

# 4) 门禁自身 / D4 / G5-ptr 覆盖性 / 历史 2 次漏检
bash   build/_abirev_20261022/s7_d4_ptr.sh
bash   build/_abirev_20261022/s7b.sh
python3 build/_abirev_20261022/s8_ptrcov.py
python3 build/_abirev_20261022/s11_hist.py
python3 build/_abirev_20261022/s12_check.py   # XfRegKind 8 条 EN / 15 物理行 + 跨头共用度量

# 5) 编译期探针（模板实参取值法；不需链接 / 不需运行）
bash   build/_abirev_20261022/compile_probe.sh        # 最小 32/64 例 + 单 TU 冲突
bash   build/_abirev_20261022/probe_feas.sh           # -m32 / -ffreestanding 可行性
```

## 附 B：纪律自检

- **仓库本体零改动**：本组员**只新建**本文件 `docs/DEFECTS/evidence/abi_remaining_gaps.md`；其余产出全在 `build/_abirev_20261022/`（`build/` 已被 `.gitignore` 忽略）。
- **未 `git add` / `commit` / `push`**；未改 `tools/**`、`docs/BACKLOG/queue.json`、`docs/DEFECTS/D-*.md`、`docs/ABI/**`、`include/**`、`src/**`、`tests/**`、任何 `CMakeLists.txt`。
- **未采信被审报告的任一数字**：所有数字均由上列命令实跑产出，报告中每个数字都附了复算命令。
- **未改判据、未改实现**：本文件只做取证与定性建议；所有取舍留给负责人。
- **行号与结论基准**：代码行号与结论均以 commit **`7ecbb41`**（`include/`、`docs/ABI/` 与被审报告基准 `e6c03c4` 逐字节相同）为基准。

---

## 现行值说明（**追加于文末** · **2026-10-22** · 裁定 190）

> ⚠ **为什么追加在文末而不是文件顶部**：顶部注记会**移动其后所有行的行号**
> ⇒ ⇒ 它**自己制造**新的行号漂移 ⇒ ⇒ 与「不篡改定位器」的目标**自相矛盾** ⇒ ⇒
> ⇒ 故本节一律**追加在末尾**（**既有行号零移动**）。

- 本报告 §复核基准表与 §N6 记的都是**基准 commit `7ecbb41`（rev2）**的读数
  —— 该文档 `:11` / `:339` 自述「**复核基准 commit** = `7ecbb41`」且「代码行号**与结论**
  均以 commit `7ecbb41` 为基准」⇒ ⇒ **D 轴命中 ⇒ 这些数字是「对过去的忠实记录」**
  ⇒ ⇒ **不许改** ⇒ ⇒ 裁定 179 曾把其中 **6 处**就地改写为 rev3 读数 ⇒ **误伤** ⇒ ⇒ **已回退**。
- **现行基线（rev3 · 现 HEAD）实测**：基线 **169 371 B** · `FL` 段 **82 545 B** ·
  剥尾随注释后 **113 036 B** · `abi.py --check` 读数 = `快照一致（0.2.0，2688 行 / 2213 条条目）`。
- ⚠ 裁定 179 对 §N6 那处的改写还把自洽的算术改成了矛盾句（原「rev2 为 169 329 B，差 +42 B」
  ⇒ 被改成「rev2 为 169 371 B，差 +42 B」⇒ **差值 0 却仍写 +42**）⇒ ⇒ **该处已回退为原句**。
