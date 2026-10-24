# 正本「伪码名」普查 —— 审计证据与结论

> **缺陷单**：`DOC-FAKE-FIELD-NAME`（`docs/BACKLOG/queue.json:6171`）
> **审计对象**：正本 `txt/XF/**.md`（**25 篇**、22164 行，`wc -l` 实测）
> **对照面**：公共面契约 `include/**`（75 个头文件） + 实现 `src/**`
> **工具**：`build/_w18_*.py`（WSL / Ubuntu-26.04 / Python 3.14.4 / ripgrep 15.2.0）
> **本单性质**：**审计**，不是订正。本文件**未修改** `txt/**`；正本怎么改由负责人另行裁定。
> **生成时间**：2026-10-22

---

## 0. 一句话结论

**有。** 正本里存在 **42 个**「公共面 `include/` 与 `src/` 两处都查不到」的内核名（**84 行**），
其中 **最严重的一处**是 `txt/XF/09_非线性与线性求解设计.md:118-192` —— 一段**没有标伪码**、
自称「文件: `Step.h`」「导出: `XfStep`, `XfStepSpec`, …」、并写明「与接口先行批次 B3 Solver 契约同步」的
**内嵌公共头块**，其 `XfStepSpec` 的 **20/24 个成员**在公共面**不存在**（公共面的 `XfStepSpec`
在 `include/XF/Solver/Analysis.h:100-112`，字段集完全不同），`XfStepKind` 的 **9/9 个枚举量**
全部写错（真名是 `XF_STEPKIND_*`，不是 `XF_STEP_*`）。照这份正本写代码，`spec.minIncSize`
这类成员**一行都编译不过** ⇒ **正本不可执行**这一判断成立。

其余 A 类按性质分 9 组（§3.5），最具"误导性"的是 **A-3 家族**：
正本 `10 篇:1083` 明写「`XfFieldKind` 已有 `XF_FIELD_F32`（`Field.h`）」——
这是**对公共面的事实断言**，而该断言为假（真名是 `XfValueKind` / `XF_VALUE_F32`，
在 `include/XF/Core/Entity.h:63-67`），共 **29 行 / 6 篇**受影响。

另有 **238 个**名字属 **B 设计预留**（正本在描述尚未实现的规划项）、**88 个**属 **C 伪码占位**
（明确标了"伪码/示意"，或是"已关闭"缺陷的旧拼写引用）、**191 个**属 **D 待定**（需负责人裁）。

---

## 1. 口径节（先定义，再判定）

> 本节是**判据本身**。下面 §3 的每一条判定都是按本节机械执行的；本节先于任何代码与结论落纸。

### 1.1 哪些书写形态算「候选伪码名」—— 形态穷举

工具 `build/_w18_audit.py` 的提取器**枚举了下列全部形态**（形态码写在工具里，逐一列出）：

| 形态码 | 形态 | 正则 / 规则 | 典型例 |
|---|---|---|---|
| **P1** | 指针成员访问 `obj->field` | `\b(\w+)\s*->\s*(\w+)\b` | `res->tauReached` |
| **P2** | 点号成员访问 `obj.field` | `\b(\w+)\s*\.\s*(\w+)\b`（排除 `*.h`/`*.cpp` 等文件后缀） | `spec.maxIncNums` |
| **P3** | 作用域成员 `ns::member` | `\b(\w+)\s*::\s*(\w+)\b` | `xf::accumFint` |
| **P4a** | 反引号里的**裸标识符** | `` `ident` ``（单个标识符） | `` `meanStress` `` |
| **P4b** | 反引号里的**成员表达式** | `` `a->b` `` / `` `a.b` `` / `` `a::b` `` | `` `XfElemPoint.dNdx` `` |
| **P5** | 反引号里的**函数名** | `` `XfMat_Assemble(...)` `` | `` `XfMat_Sort(mat, kind)` `` |
| **P6** | 反引号里的**赋值左值** | `` `ident = ...` `` / `` `a = 1, b = 2` `` | `` `meanStressCorrection = GOODMAN` `` |
| **P6b** | 反引号赋值里的**右值标识符** | `` `a=ident` `` 的右值 | `` `outState=inState` `` |
| **P7** | **类型声明** | `\b(struct|union|class|enum)\s+(ident)` | `typedef struct XfSNCard {` |
| **P8** | **裸函数调用名** | `\b(ident)\s*\(`（排除 C/C++ 关键字） | `XfMat_Assemble(` |
| **P9** | **代码块内的字段声明** | `^\s*(const )?TYPE\*? name(\[…\])?;` | `double minIncSize;` |
| **P10** | **裸赋值左值** | `(?<!\w)(ident)\s*=(?!=)` | `ctx->tauNext = …` |
| **P11** | **枚举常量** | `\bXF_[A-Z0-9_]+\b` | `XF_STEP_STATIC` |

**另外单列一种"高权重"形态**（`build/_w18_hdrblocks.py` / `build/_w18_final.py`）：

| 形态 | 含义 | 判据 |
|---|---|---|
| **P12** | **正本内嵌的"公共头/源文件块"** | 代码块里带 XF 文件头注释（`*  文件:  Xxx.h`），块内含 `typedef struct/enum X { … }` | 逐字段与公共面真实定义对账（**两个方向**都查） |

> **P12 是本单命中率最高、也最严重的形态** —— 它把"正本自述的公共头"和"公共面真实的头"放在同一张表上逐条对账。

### 1.2 在哪些文件里找

- **范围**：`txt/XF/*.md` 全部 **25 个**文件（含 `00_`～`24_`），**无遗漏**。
- **不扫**：`docs/**`、`tests/**`、`tools/**`（不是正本）。
- **代码块**按 ``` 围栏切分，逐块记录"是否标记为伪码/示意"（见 §1.5）与"所属小节标题"。

### 1.3 「内核/公共面不存在」的判定口径 + 精确命令

**判定口径（逐字）**：
> 在 `include/**`（公共面 = 真正的契约）与 `src/**`（实现）里检索该标识符；
> **两处都查不到**才算「公共面无对应」。

**精确命令**（工作目录 `/mnt/e/MiniMax/XF`，WSL）：

```bash
rg -w --no-heading -n -e '\bNAME\b' include src ; echo "exit=$?"
```

- `exit=0` ⇒ 至少一处命中 ⇒ **公共面存在**。
- `exit=1` 且 stdout 为空 ⇒ **两处都查不到** ⇒ 公共面无对应。

**实现口径**：工具不是用正则逐个名字查，而是把 `include/**`（75 头）与 `src/**` 的**全部文件**
读进来做**标识符 token 集合**（`[A-Za-z_][A-Za-z0-9_]*`）后做集合成员判断。
两者**逐字等价**：§2.4 的抽查证明了「批量 `rg`」与「单模式 `rg`」输出一致，
而 §3.3 的清单里给出的是**真实 `rg` stdout**（不是转述）。

> **注意**（口径的已知宽松处，先说清）：token 集合**包含注释与字符串里的字面量**。
> 这是**刻意**选的宽松侧 —— 宁可漏报（把"只在注释里出现过的名字"算作存在），
> 也不误报（把"公共面注释里提过的名字"说成不存在）。**代价**：本单会漏掉
> "名字只在公共面注释里出现、正本却把它当成真结构成员用"这类缺陷。

### 1.4 命名约定过滤（**实测依据**，不是拍脑袋）

工具用 XF 公共面的**实测命名风格**过滤候选（`build/_w18_style.py`）：

```
公共头字段总数: 1279
形态分布: {'camelCase': 750, 'other(...)': 529}      ← snake_case 字段: []  （0 个）
类型名: 共 263 个, 分布 {'Xf*': 263}                   ← 非 Xf 前缀的类型: []  （0 个）
公共头出现过的 '(' 前名: 共 533, 分布 {'Xf_A_B': 450, 'Xf*': 24, 'OtherPascal': 35, 'lower': 24}
公共头枚举常量(XF_*): 753 个
```

⇒ 约定：**字段 = camelCase**、**类型 = `Xf*`**、**入口 = `Xf*/xf*_`**、**枚举常量 = `XF_*`**。
候选名字必须命中其中之一（例外见下），否则不进入候选集。
**这条过滤把数学符号（`c_hunt`、`E_c`）、基准相位标签（`t_factor`）、测试标识（`unit_*`）等
与内核命名空间无关的 token 挡在外面** —— 否则候选集会从 578 涨到 2000+，且全是噪声。

**例外（已实现）**：形态 **P9（代码块内的字段声明）** 不受 camelCase 限制 ——
在**声明位置**上它定义式地是字段名（正本自起草的结构体里确有全小写成员，如 `nlgeom`）。
没有这条例外会漏掉 4 个真实缺陷（见 §2.5 之 ③）。

### 1.5 分类定义（**先定义清楚再判定**）

| 分类 | 定义（逐字） | 判定依据 |
|---|---|---|
| **A 真缺陷** | 正本写了**不存在的名字**，且**能推定出内核的真实名** ⇒ 读者会被误导。 | ① 结构证据：名字被声明在**公共面已存在**的类型的 `typedef` 里，但该成员在真实定义里没有（`A-D`）；② 事实断言：正本明写"已有/已冻结/定义的是/**XF 内核名**"等，而公共面查无此名（`A-C`）；③ 人工逐条核实（`A-1`…`A-9`）。 |
| **B 设计预留** | 名字在公共面不存在，但它对应的是**尚未实现**的规划项（正本在描述未来）⇒ 不是缺陷。 | 正本语境含"需新增/新增/建议/TBD/待裁定/缺口/**本文提议**/尚未进入公共头/批次/评审"等规划措辞；或该名字属于正本**起草的新类型**（该类型本身在公共面不存在）。 |
| **C 伪码占位** | 正本明确用伪码/示意（周围有"伪码""示意""例如"之类标记）⇒ 不是缺陷。 | ① 名字全部出现在标记为伪码/示意的代码块内，或其所在**小节标题**含伪码标记（`C-1`）；② 名字出现在"已关闭/已订正/旧拼写/统一为"等**历史引用**语境（`C-2`）；③ 非内核名（基准编号片段等）。 |
| **D 待定** | 无法判定，需要负责人裁。 | 既无规划措辞、也无伪码标记、也无事实断言；或名字在公共面**存在**但被正本挂到了**另一个结构体**上（归属错，§3.6）。 |

> **B 与 C 的边界**（最易混，单独说清）：
> **C = "正本自己声明了这是示意"**；**B = "正本在正经描述一个还没做的东西，但没明说这是没做的"**。
> 例：`09 篇 §3.5/§12` 的伪码块（标题写"全流程伪码"）里的 `xfStep_Terminate` ⇒ **C**；
> `08 篇:1173` 明写「⚠ **序列 1–6 是本文提议**，尚未进入公共头」的 `XF_FORM_MPC_RANK` ⇒ **B**。

### 1.6 工具级排除（不是内核名，不计入清单，**19 个**）

| 排除理由 | 命中名 |
|---|---|
| 版本号前缀（`XF_0.1.0` 之类，非标识符） | `XF_0` |
| 通配前缀（`XF_LINALG_*` 之类，非完整标识符） | `XF_COUPLING_` `XF_ELEM_` `XF_FORM_` `XF_LINALG_` `XF_MATH_` `XF_MATL_` `XF_MATL_INTEG_` `XF_SOLVER_` `XF_UNIT_` |
| 微分记号（`da/dN`、`∫…dV`） | `dF` `dN` `dU` `dV` `dW` |
| 非 XF 命名前缀的普通函数名 | `dofOf` `nOrthogonal` `onDel` `xfLineSearch` |

---

## 2. 自检节（量具先自检，再使用）

> 纪律：**量具报红时先怀疑量具**。本节给出工具自检、阳性对照、阴性对照的**真实输出**，
> 以及**本次审计中量具自己犯的 5 次错**（已修，逐条列出）—— 这是本单可信度的来源。

### 2.1 工具自检（已知答案，含 2 个阴性对照）

命令：`python3 build/_w18_audit.py --selftest`

```
=== 自检 ===
  meanStress             expect=EXISTS   got=EXISTS        PASS   (阴性对照①：明知公共面**存在**（include/XF/Solver/Fatigue.h:206）)
  structSize             expect=EXISTS   got=EXISTS        PASS   (阴性对照②：明知公共面**存在**（54 个公共头命中）)
  meanStressCorrection   expect=MISSING  got=MISSING       PASS   (阳性对照①：已知实例（裁定 192 订正前正本写法）)
  tolerance              expect=NOT_A_CANDIDATE got=NOT_A_CANDIDATE PASS   (阴性对照③：普通英文词不被误判为伪码名)
自检结论: 全部通过
selftest_exit=0
```

### 2.2 阳性对照 —— **独立复现已知实例**（`meanStressCorrection`）

**当前正本里还在不在？** —— **不在了**。实测（`build/_w18_hist_check.sh`）：

```
=== 1) 当前正本 txt/ 里搜 meanStressCorrection ===
exit=1

=== 2) 公共面 include/ + src/ 里搜 meanStressCorrection ===
exit=1

=== 3) 公共面里 meanStress（真名）的位置 ===
206:    XfMeanStressKind   meanStress;   ///< 平均应力修正
257: *       **宿主若要 Goodman 须显式选**（`cfg->meanStress = XF_MEAN_GOODMAN`）。
exit=0
```

（`exit=1` = rg 无匹配 ⇒ stdout 为空。）

`txt/XF/14_疲劳与寿命设计.md:138` 的**当前**文本（逐字）：

```
| 1 | ⚠ **原裁定「默认 Goodman」已被裁定 181 ④ 取代** ⇒ **默认不修正**（`XF_MEAN_NONE`）⇒ **宿主须显式选**（`cfg->meanStress = XF_MEAN_GOODMAN`）· 裁定 192 订正 | 原理由保留：工程惯例、保守性适中，且多数数据卡是按 Goodman 报出的；但**内核不替宿主决定强度数据是否可信** |
```

⇒ 裁定 192 已把它订正为真名 `cfg->meanStress`。**正本侧当前无此缺陷。**

**订正前的逐字记录**（本单的阳性对照素材）—— `docs/DEFECTS/evidence/fatigue_result_struct_design.md:171`：

```
> `| 1 | 默认 **Goodman**（`meanStressCorrection = GOODMAN`） | 工程惯例，保守性适中，且多数数据卡是按 Goodman 报出的 |`
```

**用历史文本跑同一套判据**（不改 `txt/**`，改用历史文本做对照）：

```bash
sed -n '171p' docs/DEFECTS/evidence/fatigue_result_struct_design.md > build/_w18_hist.txt
python3 build/_w18_audit.py --text build/_w18_hist.txt
```

**真实输出**：

```
### 统计
扫描文件数            : 1
候选条数(行×形态×名)  : 1
公共面存在的候选      : 0
公共面查无此物的候选  : 1
其中唯一名字数        : 1
  其中非伪码上下文    : 1 条 / 1 唯一名
  其中伪码上下文      : 0 条 / 0 唯一名

### 公共面查无此物 —— 唯一名字（按出现次数降序）
  meanStressCorrection             n=1   P10_assign_lhs                     _w18_hist.txt:1

### 逐行明细
build/_w18_hist.txt:1	P10_assign_lhs	meanStressCorrection	anchor=	pseudo=False	> `| 1 | 默认 **Goodman**（`meanStressCorrection = GOODMAN`） | 工程惯例，保守性适中，且多数数据卡是按 Goodman 报出的 |`
exit=0
```

⇒ **阳性对照通过**：审计口径**抓得到**已知实例。
（形态是 `P10_assign_lhs` —— 已知实例写在**表格单元格里**（`meanStressCorrection = GOODMAN`），
不是成员访问、不是反引号裸标识符。**这说明形态枚举必须覆盖"赋值左值"这一形态，否则会漏。**）

### 2.3 阴性对照 —— 普通英文词不得被误判

```bash
printf '| 4 | `tolerance` | 收敛容差（**普通英文词**） |\n| 5 | `iteration` | 迭代 |\n' > build/_w18_neg.md
python3 build/_w18_audit.py --text build/_w18_neg.md
```

**真实输出**：

```
### 统计
扫描文件数            : 1
候选条数(行×形态×名)  : 0
公共面存在的候选      : 0
公共面查无此物的候选  : 0
其中唯一名字数        : 0
  其中非伪码上下文    : 0 条 / 0 唯一名
  其中伪码上下文      : 0 条 / 0 唯一名

### 公共面查无此物 —— 唯一名字（按出现次数降序）

### 逐行明细
exit=0
```

⇒ `tolerance` / `iteration` **连候选都没进**（§1.4 的 camelCase 约定把纯小写英文词挡在外面）。

### 2.4 批量 `rg` 与单模式 `rg` 的**逐字等价**抽查

清单用一次批量 `rg` 抓全部名字，再按名字切分。为证明"切分结果 == 单模式结果"，抽查 9 个：

```
--- XfFieldKind ---
exit=1
--- XF_FIELD_F32 ---
exit=1
--- meanStressCorrection ---
exit=1
--- tauReached ---
exit=1
--- XfMat_Sort ---
exit=1
--- XF_MAT_INDICATED ---
include/XF/Linalg/Sparse.h:261:    XF_MAT_INDICATED  = 3   ///< 指示矩阵（由行指针/列索引指示，值恒 1）
src/Linalg/Sparse/Csr.cpp:89:///   `XF_MAT_INDICATED` 表达，故此处返回 0 让入口拒绝。
src/Linalg/Sparse/Csr.cpp:250:    if (m->symmetry == XF_MAT_INDICATED) {
exit=0
--- XF_RBE_TYPE_1 ---
exit=1
--- meanStress ---
src/Solver/Fatigue/Fatigue.cpp:643:    cfg->meanStress = XF_MEAN_NONE;        // 默认：不修正平均应力
src/Solver/Fatigue/Fatigue.cpp:771:    switch (cfg->meanStress) {
src/Solver/Fatigue/Fatigue.cpp:906:    if (cfg->meanStress == XF_MEAN_GOODMAN) {
exit=0
--- structSize ---
src/CMakeLists.txt:251:    #   批 C-2 结果结构 S-2（`structSize` 置首）+ 三档寿命槽 + 保守性掩码与区间 ·
include/XF/Solver/Transient.h:97:    int32_t       structSize;  ///< **首字段，必须 == sizeof(XfNewmarkConfig)**
include/XF/Solver/Transient.h:128: * @param[out] cfg 出参配置（structSize 须等于 sizeof(XfNewmarkConfig)；
exit=0
```

（`head -3` 只取前 3 行展示；完整输出在 §3.4 清单的「检索结果」列里逐字给出。）

⇒ 5 个缺失名 `exit=1`（stdout 空）、3 个存在名 `exit=0`（有输出），
与清单里逐条给出的结果**一致**。

### 2.5 量具自身在本次审计中犯的 **5 次错**（全部已修，逐条留痕）

> 这一节是本单最重要的部分之一：**每一次都是"量具报红 ⇒ 先怀疑量具"被落实的记录**。

| # | 量具的错 | 怎么发现的 | 后果 | 修法 |
|---|---|---|---|---|
| ① | `_w18_hdrblocks.py` v1 把 **struct 类型表**当 **enum 类型表**用 ⇒ 误报「公共面**无此类型** `XfStepOutcome`」 | 手工核对 `include/XF/Solver/Convergence.h:105` ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文未声明行号基线（此处按本文末次落库 commit `910a9a3` 实测）；成稿时该行号指向枚举 `XfStepOutcome` 的定义行，至 HEAD 该行号**仍指向同一行**（仅底层类型由无固定类型改为 `: int`，枚举成员与取值未变）⇒ **本行结论不变，请按符号名 `XfStepOutcome` 核对**。 | **假警报**：差点把一个存在的公共类型当成缺失 | v2 重建 `build_type_members()`：struct 与 enum **都**收，键为 `(kind, members)` |
| ② | `_w18_audit.py` 用 `path.relative_to(ROOT)` ⇒ 传相对路径直接崩 | 跑阳性对照时 `ValueError: 'build/_w18_hist.txt' is not in the subpath of ...` | 对照跑不起来 | 改 `path.resolve().relative_to(ROOT)` |
| ③ | camelCase 过滤把**全小写字段声明**（`nlgeom` `restart` `solver` `sink`）整个挡掉 | 人工裁定表里 11 个覆盖项"不在候选集里" | **漏报** 4 个真实 A 类缺陷 | 形态 **P9**（代码块内字段声明）豁免 camelCase 约束，新增形态标 `FIELD_DECL` |
| ④ | `RE_FIELD_DECL` 的类型字符类**不含 `*`** ⇒ 指针型字段（`void* sinkCtx;`）匹配不到 | 同上（`sinkCtx` 仍未进候选集） | **漏报** 1 个真实 A 类缺陷 | 类型字符类补 `*&` |
| ⑤ | 反引号赋值只取**左值** ⇒ `` `outState=inState` `` 里的 `inState` 丢失 | 人工裁定表里 `inState` 报"不在候选集里" | **漏报** 1 个真实 A 类缺陷 | 新增形态 **P6b**（赋值右值标识符） |

**这 5 次里有 4 次是"漏报"、1 次是"假警报"** —— 说明初版量具**偏保守**（宁可漏不可假）。
修正后**自检 4 项仍全绿**（§2.1），**阳性对照仍通过**（§2.2），**阴性对照仍通过**（§2.3）。

---

## 3. 清单

> §3.4 的 559 行清单是**机器生成**的（`build/_w18_table.py`），
> 「检索结果」列是 **rg 的逐字 stdout**，不是转述。
> 机器产物同时落在 `build/_w18_table.md`（可读）与 `build/_w18_table.tsv`（机读）。
> 生成器 `build/_w18_table.py`；判据实现 `build/_w18_audit.py`；分类 `build/_w18_final.py`。
> 所有命令的工作目录 = `/mnt/e/MiniMax/XF`（WSL）。

<!-- 以下为 build/_w18_table.py 的机器输出 -->
## §3 清单（机器生成）


### §3.0 计数口径（同一份扫描的六种基准）

| 口径 | 定义 | 数值 |
|---|---|---|
| ① 唯一标识符去重数 | 对**名字**去重（`by` 字典的键数） | 578 |
| ② 唯一 (文件,行,名字) | 同一行同一名字只算一次 | 799 |
| ③ 唯一 (文件,行) | 同一行的多个名字合并为一行 | 758 |
| ④ 原始候选条数 | 行×形态×名字（形态之间不合并） | 1139 |
| ⑤ 工具级排除后剩余唯一名 | ① − 工具级排除 19 个 | 559 |
| ⑥ 清单表行数 | 逐行计（每行带全部位置） | 758 |

口径差异说明：① 与 ② 差在「同一名字在多行出现」；② 与 ③ 差在「同一行有多个名字」
（例如 09 篇 §2.3 的一行 struct 声明里可能有多个名字）；③ 与 ④ 差在「同一行被多个形态命中」
（例如 `XF_STEP_STATIC` 同时被 P11 枚举常量形态与 P4a 反引号形态命中）。**对外报数用 ①**
（唯一名字数）并同时给出 ⑥（清单表行数），两者口径不同、不可混用。


### §3.1 工具级排除（19 个：不是内核名，不计入清单）

| 名字 | 排除理由 | 命中行 |
|---|---|---|
| `XF_0` | 版本号前缀（XF_0.1.0 之类） | 12 |
| `XF_COUPLING_` | 通配前缀（XF_LINALG_* 之类） | 1 |
| `XF_ELEM_` | 通配前缀（XF_LINALG_* 之类） | 1 |
| `XF_FORM_` | 通配前缀（XF_LINALG_* 之类） | 1 |
| `XF_LINALG_` | 通配前缀（XF_LINALG_* 之类） | 5 |
| `XF_MATH_` | 通配前缀（XF_LINALG_* 之类） | 1 |
| `XF_MATL_` | 通配前缀（XF_LINALG_* 之类） | 1 |
| `XF_MATL_INTEG_` | 通配前缀（XF_LINALG_* 之类） | 1 |
| `XF_SOLVER_` | 通配前缀（XF_LINALG_* 之类） | 1 |
| `XF_UNIT_` | 通配前缀（XF_LINALG_* 之类） | 1 |
| `dF` | 微分记号（da/dN、∫…dV 之类），非标识符 | 2 |
| `dN` | 微分记号（da/dN、∫…dV 之类），非标识符 | 3 |
| `dU` | 微分记号（da/dN、∫…dV 之类），非标识符 | 2 |
| `dV` | 微分记号（da/dN、∫…dV 之类），非标识符 | 3 |
| `dW` | 微分记号（da/dN、∫…dV 之类），非标识符 | 1 |
| `dofOf` | 非 XF 命名前缀的普通函数名（公共面入口一律 Xf*/xf*_ 前缀） | 2 |
| `nOrthogonal` | 非 XF 命名前缀的普通函数名（公共面入口一律 Xf*/xf*_ 前缀） | 1 |
| `onDel` | 非 XF 命名前缀的普通函数名（公共面入口一律 Xf*/xf*_ 前缀） | 1 |
| `xfLineSearch` | 非 XF 命名前缀的普通函数名（公共面入口一律 Xf*/xf*_ 前缀） | 1 |

### §3.2 分类汇总

| 分类 | 唯一名 | 清单行 | 含义 |
|---|---|---|---|
| **A** | 42 | 84 | A 真缺陷 —— 正本写了不存在的名字，且能推定出内核的真实名 ⇒ 读者会被误导。 |
| **B** | 238 | 364 | B 设计预留 —— 名字在公共面不存在，但它对应的是**尚未实现**的规划项（正本在描述未来）⇒ 不是缺陷。 |
| **C** | 88 | 113 | C 伪码占位 —— 正本明确用伪码/示意/历史引用（周围有"伪码""示意""已关闭"之类标记）⇒ 不是缺陷。 |
| **D** | 191 | 197 | D 待定 —— 无法判定，需要负责人裁。 |

### §3.3 公共面检索（批量）

批量命令：

```
rg -w --no-heading -n -e \bXF_ASSERT_TRUE\b -e \bXF_BAD_DOMAIN\b -e \bXF_BC_ADIABATIC\b -e \bXF_BC_HEAT_FLUX\b -e \bXF_BC_MASS_FLOW\b -e \bXF_BC_MASS_FLOW_IN\b -e \bXF_BC_OPEN_RADIATIVE\b -e \bXF_BC_PERIODIC\b -e \bXF_BC_PRESSURE_INLET\b -e \bXF_BC_PRESSURE_OUTLET\b -e \bXF_BC_RADIATION_WALL\b -e \bXF_BC_SPECIES_INLET\b -e \bXF_BC_TEMPERATURE\b -e \bXF_BC_TIMEVARYING_INLET\b -e \bXF_BC_VELOCITY_INLET\b -e \bXF_BC_VELOCITY_OUTLET\b -e \bXF_BC_WALL_NO_SLIP\b -e \bXF_BC_WALL_SLIP\b -e \bXF_B_BLOCK\b -e \bXF_COMBUSTION_EDC\b -e \bXF_COMBUSTION_FINITE_RATE\b -e \bXF_COMBUSTION_FLAMEFRONT\b -e \bXF_COMBUSTION_NONPREMIREX_EDC\b -e \bXF_COMBUSTION_POST\b -e \bXF_CONTACT_BONDED\b -e \bXF_CONTACT_EDGE_EXACT\b -e \bXF_CONTACT_EMBED\b -e \bXF_CONTACT_GLUE\b -e \bXF_CONTACT_SYMMETRIC\b -e \bXF_CONTACT_TIE_RIGID\b -e \bXF_CONTACT_TIE_SLIDE\b -e \bXF_COUPLE_CONFORMAL\b -e \bXF_COUPLE_INTERPOLATED\b -e \bXF_COUPLE_OVERSET\b -e \bXF_COUPLING_COUPLED\b -e \bXF_COUPLING_ITERATIVE\b -e \bXF_COUPLING_MONOLITHIC\b -e \bXF_COUPLING_ONE_WAY\b -e \bXF_COUPLING_PISO\b -e \bXF_COUPLING_SEQUENTIAL\b -e \bXF_COUPLING_SIMPLE\b -e \bXF_COUPLING_SIMPLEC\b -e \bXF_ELEM_BEAM2\b -e \bXF_ELEM_INFINITE\b -e \bXF_ELEM_INFINITE_QUAD8\b -e \bXF_EOF_IDEAL_GAS\b -e \bXF_EOF_PENG_ROBINSON\b -e \bXF_EOF_SPAN_WAGNER\b -e \bXF_EOF_VIRIAL\b -e \bXF_EOF_Z_FACTOR\b -e \bXF_EVT_ALPHA\b -e \bXF_EVT_COMMIT\b -e \bXF_EVT_COMMIT_DONE\b -e \bXF_EVT_FACT_DONE\b -e \bXF_EVT_FAULT\b -e \bXF_EVT_PF\b -e \bXF_EVT_READY\b -e \bXF_EVT_REJECT\b -e \bXF_EVT_RESID_DONE\b -e \bXF_EVT_RETRY\b -e \bXF_EVT_SOLVE\b -e \bXF_EVT_SOLVE_DONE\b -e \bXF_EVT_STEP_END\b -e \bXF_EVT_UPDATED\b -e \bXF_FIELDSET_FLOW\b -e \bXF_FIELDSET_STRESS\b -e \bXF_FIELDSET_STRUCT\b -e \bXF_FIELDSET_THERMAL\b -e \bXF_FIELD_BOOL\b -e \bXF_FIELD_F32\b -e \bXF_FIELD_F64\b -e \bXF_FIELD_I32\b -e \bXF_FLOW_COUPLING_EXPLICIT_LINKS\b -e \bXF_FLOW_COUPLING_IMPLICIT\b -e \bXF_FLUX_CENTRAL_2ND\b -e \bXF_FLUX_HYBRID_PE\b -e \bXF_FLUX_LOW_DIFF\b -e \bXF_FLUX_QUICKEST\b -e \bXF_FLUX_UPWIND_1ST\b -e \bXF_FORM_CONSTRAINT_CONFLICT\b -e \bXF_FORM_CONTACT\b -e \bXF_FORM_CYCLE_LIMIT\b -e \bXF_FORM_MPC_RANK\b -e \bXF_FORM_PENETRATE\b -e \bXF_FORM_SURFACE_MISMATCH\b -e \bXF_FRICTION_CONTACT_AREA\b -e \bXF_FRICTION_PRESSURE_DEP\b -e \bXF_FRONTAL_MAX_COLS\b -e \bXF_FSI_IMPLICIT\b -e \bXF_FSI_PRECOND_MILU\b -e \bXF_FSI_SEQ\b -e \bXF_LAYOUT_COLOCATED\b -e \bXF_LAYOUT_STAGGERED\b -e \bXF_LIMIT_MC\b -e \bXF_LIMIT_SCHARFETTER\b -e \bXF_LIMIT_SUPERBEE\b -e \bXF_LIMIT_UMIST\b -e \bXF_LIMIT_UPWIND_1ST\b -e \bXF_LIMIT_VAN_LEER\b -e \bXF_LINALF_ILL_COND\b -e \bXF_MATL_ASSOC\b -e \bXF_MATL_COUPLE_CHABOCHE\b -e \bXF_MATL_COUPLE_JC_CREEP\b -e \bXF_MATL_COUPLE_LEMMON\b -e \bXF_MATL_CREEP_CENERO_NORTON\b -e \bXF_MATL_CREEP_KACHANOV\b -e \bXF_MATL_CREEP_LARSON_MILLER\b -e \bXF_MATL_CREEP_NORTON_BAILEY\b -e \bXF_MATL_CYCLIC_TABLE\b -e \bXF_MATL_DAMAGE_CDM_SCALAR\b -e \bXF_MATL_DAMAGE_CHABOCHE\b -e \bXF_MATL_DAMAGE_FIBER\b -e \bXF_MATL_DAMAGE_HASHIN\b -e \bXF_MATL_DAMAGE_ISOTROPIC\b -e \bXF_MATL_ELASTIC_COHESIVE\b -e \bXF_MATL_ELASTIC_ISOTROPIC\b -e \bXF_MATL_ENERGY\b -e \bXF_MATL_FLAG_DIVERGE\b -e \bXF_MATL_FLAG_ELASTIC\b -e \bXF_MATL_FLAG_ELEMDEL\b -e \bXF_MATL_FLD_BINGHAM\b -e \bXF_MATL_FLD_CARREAU\b -e \bXF_MATL_FLD_CROSS\b -e \bXF_MATL_FLD_HB\b -e \bXF_MATL_FLD_IDEAL_GAS\b -e \bXF_MATL_FLD_NEWTONIAN\b -e \bXF_MATL_FLD_POWERLAW\b -e \bXF_MATL_FLD_REAL_GAS\b -e \bXF_MATL_FLD_TABLE\b -e \bXF_MATL_FLOW_DILATANCY\b -e \bXF_MATL_HARD_CALCOMANI\b -e \bXF_MATL_HYPER_ARRUDA_BOYCE\b -e \bXF_MATL_HYPER_GENT\b -e \bXF_MATL_HYPER_MOONEY_RIVLIN\b -e \bXF_MATL_HYPER_NEO_HOOKEAN\b -e \bXF_MATL_HYPER_OGDEN\b -e \bXF_MATL_HYPER_STVK\b -e \bXF_MATL_HYPER_YEOH\b -e \bXF_MATL_INCOMPRESSIBLE\b -e \bXF_MATL_INVARIANT\b -e \bXF_MATL_NONASSOC\b -e \bXF_MATL_PARAM\b -e \bXF_MATL_PLASTIC_VOL\b -e \bXF_MATL_PLAS_BARLAT\b -e \bXF_MATL_PLAS_DP\b -e \bXF_MATL_PLAS_HILL48\b -e \bXF_MATL_PLAS_HILL49\b -e \bXF_MATL_PLAS_J2\b -e \bXF_MATL_PLAS_TRESCA\b -e \bXF_MATL_SCRATCH_MIN\b -e \bXF_MATL_STATE_UNIT_TIME\b -e \bXF_MATL_SUPERPLASTIC\b -e \bXF_MATL_SUPERPLASTIC_MK\b -e \bXF_MATL_TABLE\b -e \bXF_MATL_THERMAL_ANISO\b -e \bXF_MATL_THERMAL_ISOTROPIC\b -e \bXF_MATL_THERMAL_LOG_INTERP\b -e \bXF_MATL_UMAT_BRIDGE\b -e \bXF_MATL_UNSUPPORTED\b -e \bXF_MATL_USER_1\b -e \bXF_MATL_VISCOELASTIC_BERGMAN\b -e \bXF_MATL_VISCOELASTIC_PRONY\b -e \bXF_MATL_VISCOELASTIC_SCHAPERY\b -e \bXF_MATL_VISCO_NORTON\b -e \bXF_MATL_VISCO_PERZYNA\b -e \bXF_MATL_VISCO_PERZYNA_T\b -e \bXF_MATL_VTABLE\b -e \bXF_MAT_INDICICATED\b -e \bXF_MPC_TIE\b -e \bXF_MULTIPHASE_AEM\b -e \bXF_MULTIPHASE_DEM\b -e \bXF_MULTIPHASE_DPM\b -e \bXF_MULTIPHASE_EULER\b -e \bXF_MULTIPHASE_VOF\b -e \bXF_MULTIPHASE_VOF_ALE\b -e \bXF_PHASE_CP_TABLE\b -e \bXF_PHASE_ENTHALPY\b -e \bXF_PHASE_EQ_CP\b -e \bXF_RAD_ENCLOSURE\b -e \bXF_RAD_PARTICIPATING\b -e \bXF_RAD_SURFACE_TO_SURFACE\b -e \bXF_RAD_TO_AMBIENT\b -e \bXF_RBE_TYPE_1\b -e \bXF_RBE_TYPE_2\b -e \bXF_RESTART_CONT\b -e \bXF_RESTART_END\b -e \bXF_RESTART_INC\b -e \bXF_SN_SRC_STANDARD\b -e \bXF_SN_SRC_TEST\b -e \bXF_SN_SRC_THEORY\b -e \bXF_SN_SRC_USER\b -e \bXF_SN_SRC_VENDOR\b -e \bXF_SOLVER\b -e \bXF_SOLVER_ARCLEN_FAILED\b -e \bXF_SOLVER_CUTBACK_EXHAUSTED\b -e \bXF_SOLVER_GRADIENT_INVALID\b -e \bXF_SOURCE_BODY_FORCE\b -e \bXF_SOURCE_HEAT\b -e \bXF_SOURCE_MASS\b -e \bXF_SOURCE_RADIATION\b -e \bXF_SOURCE_SPECIES\b -e \bXF_SOURCE_USER\b -e \bXF_SPATIAL_CONFORMAL\b -e \bXF_SPATIAL_INTERPOLATED\b -e \bXF_SPATIAL_OVERSET\b -e \bXF_STEP_BUCKLING\b -e \bXF_STEP_EXPLICIT\b -e \bXF_STEP_FATIGUE\b -e \bXF_STEP_FLUID\b -e \bXF_STEP_MODAL\b -e \bXF_STEP_OPTIMIZE\b -e \bXF_STEP_REJECTED\b -e \bXF_STEP_STATIC\b -e \bXF_STEP_STOPPED_MAXCUTBACK\b -e \bXF_STEP_THERMAL\b -e \bXF_STEP_TRANSIENT\b -e \bXF_TANGENT_UNSPECIFIED\b -e \bXF_THERMAL_CONTACT_CONVECTION\b -e \bXF_THERMAL_CONTACT_PAIRED\b -e \bXF_THERMAL_CONTACT_PERFECT\b -e \bXF_THERMAL_CONTACT_RESISTANCE\b -e \bXF_THERMAL_INTEG_CRANK_NICOLSON\b -e \bXF_TS_CONTACT_HEAT\b -e \bXF_TS_FRICTION_HEAT\b -e \bXF_TS_PLANTIC_HEAT\b -e \bXF_TS_THERMAL_STRAIN\b -e \bXF_TURB_DES\b -e \bXF_TURB_GE\b -e \bXF_TURB_IDDES\b -e \bXF_TURB_KE_RNG\b -e \bXF_TURB_KE_STD\b -e \bXF_TURB_KW_STD\b -e \bXF_TURB_LES_DK\b -e \bXF_TURB_LES_DYNAMIC\b -e \bXF_TURB_LES_FSM\b -e \bXF_TURB_LES_SMAG\b -e \bXF_TURB_LES_WALE\b -e \bXF_TURB_RSM\b -e \bXF_TURB_SA\b -e \bXF_TURB_WMLES\b -e \bXF_T_ASSERT_BITWISE\b -e \bXF_T_ASSERT_CONSERVATION\b -e \bXF_T_ASSERT_EQ\b -e \bXF_T_ASSERT_GCI\b -e \bXF_T_ASSERT_INVARIANT\b -e \bXF_T_ASSERT_NEAR\b -e \bXF_T_ASSERT_NONCONVERGED\b -e \bXF_T_ASSERT_NO_PARTIAL\b -e \bXF_T_ASSERT_ORDER\b -e \bXF_T_ASSERT_STATUS\b -e \bXF_T_ASSERT_TRUE\b -e \bXF_T_ASSERT_ULP\b -e \bXF_T_CASE\b -e \bXF_XFER_DISP_TO_FLOW\b -e \bXF_XFER_FLOW_TO_THERM\b -e \bXF_XFER_PRESSURE_LOAD\b -e \bXF_XFER_RADIATION\b -e \bXF_XFER_STRESS_TO_FATIGUE\b -e \bXF_XFER_T_TO_STRUCT\b -e \bXfContactGapCache\b -e \bXfContactPair\b -e \bXfContactSet\b -e \bXfCouple_AssemblePattern\b -e \bXfCouple_Converge\b -e \bXfCouple_Create\b -e \bXfCouple_NewtonStep\b -e \bXfCouplingBlock\b -e \bXfCouplingDiag\b -e \bXfCplx\b -e \bXfCplx2x2\b -e \bXfCvGeom\b -e \bXfDerived_Spec\b -e \bXfDiag\b -e \bXfDofMap_Embed\b -e \bXfDofMap_Permute\b -e \bXfElemB\b -e \bXfEnergyLedger\b -e \bXfEpsNCard\b -e \bXfEvalResult\b -e \bXfEvalSink\b -e \bXfFieldKind\b -e \bXfFieldSet\b -e \bXfField_DataMut\b -e \bXfField_HaloRange\b -e \bXfField_MaxAbs\b -e \bXfFlow_Conservation\b -e \bXfFlow_Create\b -e \bXfFlow_Flux\b -e \bXfFluxLimiter\b -e \bXfFluxScheme\b -e \bXfForm_RigidDomain\b -e \bXfI\b -e \bXfInterp_BsplineEval\b -e \bXfInterp_Invert\b -e \bXfInterp_LagrangeEval\b -e \bXfIntv\b -e \bXfIterRecord\b -e \bXfLoadRamp\b -e \bXfMat3x4\b -e \bXfMat4\b -e \bXfMatPriv\b -e \bXfMat_AskOrderPerm\b -e \bXfMat_RefreshPattern\b -e \bXfMat_SetRowDomains\b -e \bXfMat_SolveTransposed\b -e \bXfMat_Sort\b -e \bXfMath_BackwardError\b -e \bXfMath_ConditionEstimate\b -e \bXfMath_ConditionNum1\b -e \bXfMath_Gamma\b -e \bXfMatlAnisoD\b -e \bXfMatlEnergyReport\b -e \bXfMatlStore_Create\b -e \bXfMatl_EvaluateStrainRateSafe\b -e \bXfMesh_AskDomainElems\b -e \bXfMesh_AskElemNodes\b -e \bXfMesh_AskFaceAdj2\b -e \bXfMesh_AskFaceElem\b -e \bXfMesh_AskNodeCoordsAoS\b -e \bXfMesh_AskStableElemId\b -e \bXfMesh_MoveVertex\b -e \bXfMesh_Transform\b -e \bXfMpc_AskReaction\b -e \bXfOptimizeResult\b -e \bXfOptimizeSpec\b -e \bXfOptimize_Run\b -e \bXfParamSet\b -e \bXfPrec_Create\b -e \bXfQuad_GaussKronrod15\b -e \bXfRegistry\b -e \bXfRoot_Brent\b -e \bXfRot3x2\b -e \bXfSNCard\b -e \bXfSnSource\b -e \bXfSolver_ComputeDtStable\b -e \bXfSolver_EstimateDt\b -e \bXfSolver_Run\b -e \bXfSolver_RunStep\b -e \bXfSourceUser\b -e \bXfSpatialCoupling\b -e \bXfSpecial_BesselJn\b -e \bXfStepSinkFn\b -e \bXfStep_RunStep\b -e \bXfSuperNode\b -e \bXfTensor_EigenSpectral33\b -e \bXfThermalCond\b -e \bXfThread_ForEach\b -e \bXfVarLayout\b -e \bXfVec3Block\b -e \bXfVec3x4\b -e \bXfVec4\b -e \baMax\b -e \baccumFint\b -e \bactivePairNums\b -e \balphaRayleigh\b -e \battemptNums\b -e \bbalance\b -e \bbetaRayleigh\b -e \bcolFieldSet\b -e \bcommittedBase\b -e \bcommittedIncNums\b -e \bconfidenceKnown\b -e \bconfidencePct\b -e \bcontactForce\b -e \bcontactStatus\b -e \bcontactTol\b -e \bcontrollingModeShape\b -e \bcouplingIterNums\b -e \bdHdlam\b -e \bdSigma\b -e \bdTime\b -e \bddA\b -e \bdirValid\b -e \bdispCtrlDof\b -e \bdissIncrement\b -e \bdtOverridden\b -e \bdtSearchSteps\b -e \bdtUsed\b -e \bdtUserScale\b -e \beEffective\b -e \bedgeElemPtr\b -e \bedgeExact\b -e \bedgeNode\b -e \belasticAsymptote\b -e \belemDomainId\b -e \belemFlags\b -e \belemMaterialId\b -e \belemNode\b -e \belemNodePtr\b -e \belemSectionId\b -e \benergyBalanceFailed\b -e \benergyBalanceMaxError\b -e \benergyRelease\b -e \benvFactor\b -e \bequivalentDampingRatio\b -e \berrorEstimate\b -e \bevalNums\b -e \bevalShape\b -e \bfFriction\b -e \bfNormal\b -e \bfaceElemCount\b -e \bfaceElemIdx\b -e \bfaceFirst\b -e \bfaceNode\b -e \bfaceNodeCount\b -e \bfaceNormal\b -e \bfailStreak\b -e \bfieldId\b -e \bfilterRadius\b -e \bfilterTauRatio\b -e \bfmi2CallbackAllocateMemory\b -e \bfmi2CallbackLogger\b -e \bfmi2DoStep\b -e \bfmi2GetReal\b -e \bfmi2Instantiate\b -e \bfmi2SetTime\b -e \bfrictionHeatNotCoupled\b -e \bfvMatrix\b -e \bfvOptions\b -e \bgEffective\b -e \bgainRatio\b -e \bgradFallbackNums\b -e \bgradKind\b -e \bgradValid\b -e \bgridDependenceLevel\b -e \bhighCycleAsymptote\b -e \binState\b -e \bincrCtrl\b -e \binitIncSize\b -e \biterId\b -e \bkAmgMaxDenseCoarse\b -e \bkCutbackFactor\b -e \bkGrowStreak\b -e \bkGrowthFactor\b -e \bkPrincipal\b -e \bkTauEps\b -e \bkeepStrainOutput\b -e \bkindX32\b -e \blastF\b -e \bmassBalance\b -e \bmassScaleFeToVel\b -e \bmassScaledRatioMax\b -e \bmasterFaceId\b -e \bmaterialState\b -e \bmatlKind\b -e \bmaxArcLen\b -e \bmaxIncNums\b -e \bmaxIncSize\b -e \bmaxLagrangeIter\b -e \bmeanStressCorrected\b -e \bmethodUsed\b -e \bminIncSize\b -e \bmuEff\b -e \bnBlocks\b -e \bnFaces\b -e \bnLocal\b -e \bnewtonIterNums\b -e \bnlgeom\b -e \bnnzUpperBound\b -e \bnodeFlags\b -e \bnodeLocalIdx\b -e \bnodeRegionId\b -e \borphanNums\b -e \boutState\b -e \boverrideDt\b -e \bpathDependentFatigue\b -e \bphaseDeg\b -e \bpolyMesh\b -e \bposFinger\b -e \bpreflightMask\b -e \bpseudoRate\b -e \brankOut\b -e \brefArea\b -e \brefSize\b -e \bresidFlow\b -e \bresidInterval\b -e \bresidStruct\b -e \bresidThermal\b -e \brestart\b -e \breuseCouplingTangent\b -e \browDomain\b -e \browFieldSet\b -e \browIdx\b -e \browPos\b -e \bscratchBytes\b -e \bsearchRadius\b -e \bsegNums\b -e \bsegR\b -e \bsensitivityFilterRadius\b -e \bsepDist\b -e \bsigmaF\b -e \bsinkCtx\b -e \bslaveNodeId\b -e \bsliDistance\b -e \bslipDist\b -e \bslopeB\b -e \bsourceRef\b -e \bspd10M\b -e \bstateBase\b -e \bstateFlipNums\b -e \bstateNew\b -e \bstateShadowSamples\b -e \bstoredEnergy\b -e \bstruct1M\b -e \bsuper\b -e \bsuperNums\b -e \bsurface\b -e \btauNext\b -e \btauReached\b -e \btemperature\b -e \btestPresets\b -e \bthreadId\b -e \bthreadPointId\b -e \bthreadable\b -e \btimeAccelFactor\b -e \btimePeriod\b -e \btimeShift\b -e \btolLocal\b -e \btrialState\b -e \bunitSet\b -e \buserScale\b -e \buserSeed\b -e \bverMajor\b -e \bverMinor\b -e \bverifyDelta\b -e \bviolTol\b -e \bvolume\b -e \bweldClass\b -e \bworkInput\b -e \bxNewton\b -e \bxfConv_Accept\b -e \bxfConv_Fault\b -e \bxfConv_Ratios\b -e \bxfDiag_Report\b -e \bxfField_Clear\b -e \bxfField_Clone\b -e \bxfForm_AssembleResidual\b -e \bxfForm_AssembleTangent\b -e \bxfForm_BeginStep\b -e \bxfForm_Commit\b -e \bxfForm_EndStep\b -e \bxfForm_Predictor\b -e \bxfForm_Rollback\b -e \bxfForm_SetTime\b -e \bxfForm_UpdateGeometry\b -e \bxfForm_UpdateState\b -e \bxfLineSearch_Commit\b -e \bxfMat_Factorize\b -e \bxfMat_Solve\b -e \bxfMat_Zero\b -e \bxfOptimize_Converged\b -e \bxfOptimize_CrossCheck\b -e \bxfOptimize_LineSearch\b -e \bxfOptimize_StepNoGrad\b -e \bxfPartialPivot\b -e \bxfSolver_BuildFault\b -e \bxfSolver_SolveInc\b -e \bxfSolver_TestTransitionTable\b -e \bxfStep_Terminate\b include src
```

逐名字的等价单模式命令与**逐字输出**见 §3.4。`rg` 退出码 1 = 无匹配。

## §3.4 逐条清单（机器生成）

`检索结果` 列是 **rg 的逐字 stdout**（`（无输出…）` 表示 stdout 为空且退出码 1）。


| # | 分类 | 名字 | 形态 | 全部位置（文件:行，去重） | 首条上下文（逐字） | 公共面检索命令 | 检索结果（逐字） | 判定理由 |
|---|---|---|---|---|---|---|---|---|
| 1 | **A** | `XF_FIELD_BOOL` | ENUM | 04_线性代数与稀疏求解设计.md:295<br>10_瞬态与显式动力学设计.md:830<br>10_瞬态与显式动力学设计.md:976<br>10_瞬态与显式动力学设计.md:1088 | \| `valueKind` \| `XfFieldKind` \| 值数组元素宽度（F64=8/F32=4/I32=4/BOOL=1） \| `XF_FIELD_BOOL` 作矩阵值非法（布尔矩阵用 `XF_MAT_INDICATED`） \|<br>〔### 4.3 `XfMatDesc` 字段与内部布局的对齐（逐字段）〕 | `rg -w --no-heading -n -e '\bXF_FIELD_BOOL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-3 枚举量错：真名 `XF_VALUE_BOOL`（include/XF/Core/Entity.h:67） |
| 2 | **A** | `XF_FIELD_F32` | ENUM | 10_瞬态与显式动力学设计.md:828<br>10_瞬态与显式动力学设计.md:1083<br>11_热传导与流体求解设计.md:51<br>11_热传导与流体求解设计.md:991 | \| 显式大网格主路径 \| `XF_FIELD_F32` \| 2× 带宽优势；显式的精度需求通常低于静力 \|<br>〔### 10.3 数据类型选择〕 | `rg -w --no-heading -n -e '\bXF_FIELD_F32\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-3 枚举量错：真名 `XF_VALUE_F32`（include/XF/Core/Entity.h:65） |
| 3 | **A** | `XF_FIELD_F64` | ENUM | 07_材料本构设计.md:242<br>08_接触与约束设计.md:1423<br>10_瞬态与显式动力学设计.md:829<br>11_热传导与流体求解设计.md:986<br>11_热传导与流体求解设计.md:987<br>11_热传导与流体求解设计.md:988<br>11_热传导与流体求解设计.md:989<br>11_热传导与流体求解设计.md:990 |     int32_t   kindX32;       ///< XF_FIELD_F64 / F32（显式大网格用 F32）<br>〔### 2.5 状态分片与内存预算〕 | `rg -w --no-heading -n -e '\bXF_FIELD_F64\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-3 枚举量错：真名 `XF_VALUE_F64`（include/XF/Core/Entity.h:64） |
| 4 | **A** | `XF_FIELD_I32` | ENUM | 08_接触与约束设计.md:858<br>08_接触与约束设计.md:962<br>08_接触与约束设计.md:1220<br>08_接触与约束设计.md:1420<br>10_瞬态与显式动力学设计.md:831 | \| 状态存储为 `XF_FIELD_I32`（**整数状态无浮点歧义**） \| 见 `Field.h` 的 `XfFieldKind` \|<br>〔### 9.5 状态机的确定性〕 | `rg -w --no-heading -n -e '\bXF_FIELD_I32\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-3 枚举量错：真名 `XF_VALUE_I32`（include/XF/Core/Entity.h:66） |
| 5 | **A** | `XF_MAT_INDICICATED` | ENUM | 05_网格与离散化设计.md:373 | **XF 的约束承载方式**：由 `04 篇` 的 `XF_MAT_INDICICATED`/`XF_MAT_GENERAL` 矩阵 + 静力凝聚<br>〔### 5.2 跨单元插值约束〕 | `rg -w --no-heading -n -e '\bXF_MAT_INDICICATED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-9 正本 05 篇:373 写 `XF_MAT_INDICICATED`；公共面真名是 `XF_MAT_INDICATED`（include/XF/Linalg/Sparse.h:261）—— **多一个 C 的笔误**，照抄编译不过 |
| 6 | **A** | `XF_RBE_TYPE_1` | ENUM | 08_接触与约束设计.md:268 | **XF 内核名**：`XF_RBE_TYPE_1`；实现在 `xf::form::RBE1Condense`。<br>〔### 4.1 RBE1（完全刚体：slave 跟随 master）〕 | `rg -w --no-heading -n -e '\bXF_RBE_TYPE_1\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-8 正本 08 篇:268 明写「**XF 内核名**：`XF_RBE_TYPE_1`」；公共面真名是 `XF_RBE1`（include/XF/Form/Constraint.h:82，枚举类型 `XfRbeType`） |
| 7 | **A** | `XF_RBE_TYPE_2` | ENUM | 08_接触与约束设计.md:285 | **XF 内核名**：`XF_RBE_TYPE_2`；`cond(T) > 1e8` ⇒ `XF_FORM_MPC_RANK`。<br>〔### 4.2 RBE2（分布载荷/惯性载荷：master 由 slave 加权〕 | `rg -w --no-heading -n -e '\bXF_RBE_TYPE_2\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-8 正本 08 篇把 RBE2 的内核名写成 `XF_RBE_TYPE_2`；公共面真名是 `XF_RBE2`（include/XF/Form/Constraint.h:83） |
| 8 | **A** | `XF_STEP_BUCKLING` | ENUM | 09_非线性与线性求解设计.md:153 |     XF_STEP_BUCKLING    = 1,  ///< 屈曲特征值<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bXF_STEP_BUCKLING\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面 `XfStepKind` **无 BUCKLING**（真名对照见 Analysis.h:78-85） |
| 9 | **A** | `XF_STEP_EXPLICIT` | ENUM | 09_非线性与线性求解设计.md:156<br>10_瞬态与显式动力学设计.md:56<br>10_瞬态与显式动力学设计.md:167 |     XF_STEP_EXPLICIT    = 4,  ///< 显式动力学（`txt/XF/10_瞬态与显式动力学设计.md`）<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bXF_STEP_EXPLICIT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面 `XfStepKind` **无 EXPLICIT**（显式归入 `XF_STEPKIND_TRANSIENT`） |
| 10 | **A** | `XF_STEP_FATIGUE` | ENUM | 09_非线性与线性求解设计.md:160 |     XF_STEP_FATIGUE     = 8   ///< 疲劳评估（`txt/XF/14_疲劳与寿命设计.md`）<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bXF_STEP_FATIGUE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面真名 `XF_STEPKIND_FATIGUE`（include/XF/Solver/Analysis.h:85） |
| 11 | **A** | `XF_STEP_FLUID` | ENUM | 09_非线性与线性求解设计.md:158 |     XF_STEP_FLUID       = 6,  ///< 流动（定常/瞬态）<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bXF_STEP_FLUID\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面真名 `XF_STEPKIND_FLUID`（include/XF/Solver/Analysis.h:82） |
| 12 | **A** | `XF_STEP_MODAL` | ENUM | 09_非线性与线性求解设计.md:154<br>10_瞬态与显式动力学设计.md:45 |     XF_STEP_MODAL       = 2,  ///< 模态/频响<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bXF_STEP_MODAL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面真名 `XF_STEPKIND_MODAL`（include/XF/Solver/Analysis.h:80） |
| 13 | **A** | `XF_STEP_OPTIMIZE` | ENUM | 09_非线性与线性求解设计.md:159 |     XF_STEP_OPTIMIZE    = 7,  ///< 优化迭代驱动（`txt/XF/13_优化与参数辨识设计.md`）<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bXF_STEP_OPTIMIZE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面真名 `XF_STEPKIND_OPTIMIZE`（include/XF/Solver/Analysis.h:84） |
| 14 | **A** | `XF_STEP_STATIC` | ENUM | 09_非线性与线性求解设计.md:152<br>10_瞬态与显式动力学设计.md:47 |     XF_STEP_STATIC      = 0,  ///< 静力（可为非线性）<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bXF_STEP_STATIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 09 篇 §2.3 `Step.h` 块内 `XfStepKind` 枚举量；公共面真名 `XF_STEPKIND_STATIC`（include/XF/Solver/Analysis.h:78） |
| 15 | **A** | `XF_STEP_THERMAL` | ENUM | 09_非线性与线性求解设计.md:157<br>10_瞬态与显式动力学设计.md:61 |     XF_STEP_THERMAL     = 5,  ///< 纯热传导<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bXF_STEP_THERMAL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面真名 `XF_STEPKIND_HEAT`（include/XF/Solver/Analysis.h:81） |
| 16 | **A** | `XF_STEP_TRANSIENT` | ENUM | 09_非线性与线性求解设计.md:155<br>10_瞬态与显式动力学设计.md:50<br>10_瞬态与显式动力学设计.md:167<br>14_疲劳与寿命设计.md:737 |     XF_STEP_TRANSIENT   = 3,  ///< 隐式瞬态<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bXF_STEP_TRANSIENT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面真名 `XF_STEPKIND_TRANSIENT`（include/XF/Solver/Analysis.h:79） |
| 17 | **A** | `XfFieldKind` | TYPE | 04_线性代数与稀疏求解设计.md:295<br>08_接触与约束设计.md:858<br>10_瞬态与显式动力学设计.md:826<br>10_瞬态与显式动力学设计.md:1083<br>21_架构决策记录.md:80<br>21_架构决策记录.md:83 | \| `valueKind` \| `XfFieldKind` \| 值数组元素宽度（F64=8/F32=4/I32=4/BOOL=1） \| `XF_FIELD_BOOL` 作矩阵值非法（布尔矩阵用 `XF_MAT_INDICATED`） \|<br>〔### 4.3 `XfMatDesc` 字段与内部布局的对齐（逐字段）〕 | `rg -w --no-heading -n -e '\bXfFieldKind\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-3 类型名错：公共面真名是 `XfValueKind`（include/XF/Core/Entity.h:63）；正本 10 篇:1083 明写「`XfFieldKind` 已有 `XF_FIELD_F32`（`Field.h`）」⇒ 对公共面的**事实断言为假** |
| 18 | **A** | `contactTol` | FIELD | 09_非线性与线性求解设计.md:179<br>09_非线性与线性求解设计.md:570 |     double      contactTol;   /**< 接触状态变化比例上限（0 = 不用该判据） */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bcontactTol\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面 `XfStepSpec` **无 contactTol** |
| 19 | **A** | `dispCtrlDof` | FIELD | 09_非线性与线性求解设计.md:182 |     double      dispCtrlDof;  /**< 位移控制的控制自由度分量（0=UX,1=UY,2=UZ,3..=旋转） */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bdispCtrlDof\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面 `XfStepSpec` **无 dispCtrlDof** |
| 20 | **A** | `eEffective` | FIELD | 08_接触与约束设计.md:1306 |     double eEffective;   ///< E_c（Pa）<br>〔### 16.2 选项结构（`structSize` 打在首位，属 ABI）〕 | `rg -w --no-heading -n -e '\beEffective\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-D 正本在**未标伪码**的块里声明了公共面已存在类型 XfContactStiffnessHint 的成员，但该成员在真实定义里没有 |
| 21 | **A** | `edgeExact` | FIELD | 08_接触与约束设计.md:1300 |     int32_t          edgeExact;      ///< 1 = 精确边-边（默认 0，降级路径）<br>〔### 16.2 选项结构（`structSize` 打在首位，属 ABI）〕 | `rg -w --no-heading -n -e '\bedgeExact\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-D 正本在**未标伪码**的块里声明了公共面已存在类型 XfContactOpts 的成员，但该成员在真实定义里没有 |
| 22 | **A** | `fieldId` | FIELD | 09_非线性与线性求解设计.md:854 |     int32_t fieldId;    /**< 所属场（结构位移/温度/速度…） */<br>〔#define XF_CONV_MAX_DOF 8〕 | `rg -w --no-heading -n -e '\bfieldId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-6 正本声明 `XfDominantDof` 的成员 `fieldId`；公共面 `XfDominantDof`（include/XF/Solver/Convergence.h:163-169）成员为 dofId/domain/comp/elemId/gpId，**无 fieldId** |
| 23 | **A** | `filterTauRatio` | FIELD | 08_接触与约束设计.md:1298 |     double           filterTauRatio; ///< 接触力滤波 τ/Δt（默认 0 = 关闭）<br>〔### 16.2 选项结构（`structSize` 打在首位，属 ABI）〕 | `rg -w --no-heading -n -e '\bfilterTauRatio\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-D 正本在**未标伪码**的块里声明了公共面已存在类型 XfContactOpts 的成员，但该成员在真实定义里没有 |
| 24 | **A** | `gEffective` | FIELD | 08_接触与约束设计.md:1307 |     double gEffective;   ///< G_c（Pa）<br>〔### 16.2 选项结构（`structSize` 打在首位，属 ABI）〕 | `rg -w --no-heading -n -e '\bgEffective\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-D 正本在**未标伪码**的块里声明了公共面已存在类型 XfContactStiffnessHint 的成员，但该成员在真实定义里没有 |
| 25 | **A** | `inState` | FIELD | 07_材料本构设计.md:143 | \| 9 \| `rollbackState` \| ◐ \| 从 `trialState` 回退；空指针表示 `outState=inState` \| 直拷 \|<br>〔### 2.2 本构 vtable 契约（组件化即架构）〕 | `rg -w --no-heading -n -e '\binState\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-5 本构状态缓冲名错：公共面真名 `in`（include/XF/Material/MaterialModel.h:187，XfMatlStressFn 形参） |
| 26 | **A** | `incrCtrl` | FIELD | 09_非线性与线性求解设计.md:181 |     XfIncrCtrl  incrCtrl;     /**< 增量控制策略 */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bincrCtrl\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面 `XfStepSpec` **无 incrCtrl** |
| 27 | **A** | `initIncSize` | FIELD | 09_非线性与线性求解设计.md:172 |     double      initIncSize;  /**< 初始增量大小（归一化 0..1 或时间单位） */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\binitIncSize\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面真名 `incInitial`（include/XF/Solver/Analysis.h:105，语义=初始增分数） |
| 28 | **A** | `kindX32` | FIELD | 07_材料本构设计.md:242 |     int32_t   kindX32;       ///< XF_FIELD_F64 / F32（显式大网格用 F32）<br>〔### 2.5 状态分片与内存预算〕 | `rg -w --no-heading -n -e '\bkindX32\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-7 正本声明 `XfMatlStore` 的成员 `kindX32`；公共面 `XfMatlStore`（include/XF/Material/MaterialModel.h:130-135）成员为 arena/desc/plane/pointNums，**无 kindX32** |
| 29 | **A** | `maxIncNums` | FIELD | 09_非线性与线性求解设计.md:170<br>09_非线性与线性求解设计.md:726<br>09_非线性与线性求解设计.md:1421 |     int32_t     maxIncNums;   /**< 最大增量数上限（0 = 取实现默认增量数上限）（裁定 136：原符号全仓未定义 ⇒ 改写为散文，语义不丢、悬空消失） */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bmaxIncNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面真名 `incMax`（include/XF/Solver/Analysis.h:107，语义=最大增分数） |
| 30 | **A** | `maxIncSize` | FIELD | 09_非线性与线性求解设计.md:174<br>09_非线性与线性求解设计.md:415<br>09_非线性与线性求解设计.md:1447 |     double      maxIncSize;   /**< 最大增量大小（截断上限） */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bmaxIncSize\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面 `XfStepSpec` **无 maxIncSize**（增量大小在 `XfIncrCtrl`） |
| 31 | **A** | `maxLagrangeIter` | FIELD | 08_接触与约束设计.md:1297 |     int32_t          maxLagrangeIter;///< AL/乘子迭代上限（默认 20）<br>〔### 16.2 选项结构（`structSize` 打在首位，属 ABI）〕 | `rg -w --no-heading -n -e '\bmaxLagrangeIter\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-D 正本在**未标伪码**的块里声明了公共面已存在类型 XfContactOpts 的成员，但该成员在真实定义里没有 |
| 32 | **A** | `meanStressCorrected` | FIELD | 14_疲劳与寿命设计.md:283 | （`meanStressCorrected` 位）。<br>〔### 4.2 应变幅与循环类型的对应〕 | `rg -w --no-heading -n -e '\bmeanStressCorrected\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-4 结果位名错：公共面真名 `meanStressAvail`（include/XF/Solver/Fatigue.h:234，位掩码 bit0=Goodman/bit1=Gerber/bit2=Soderberg）；正本 14 篇:283 要求报「是否做了平均应力修正」的**单一位** ⇒ 名与语义都需裁定 |
| 33 | **A** | `minIncSize` | FIELD | 09_非线性与线性求解设计.md:173<br>09_非线性与线性求解设计.md:1424<br>09_非线性与线性求解设计.md:1465<br>09_非线性与线性求解设计.md:1496<br>09_非线性与线性求解设计.md:1610 |     double      minIncSize;   /**< 最小增量大小（低于此值 → 步终止） */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bminIncSize\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面真名 `incMin`（include/XF/Solver/Analysis.h:106，语义=最小增分数） |
| 34 | **A** | `nlgeom` | FIELD_DECL | 09_非线性与线性求解设计.md:167 |     int32_t     nlgeom;       /**< 1 = 计入大位移/大转动（更新几何与雅可比） */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bnlgeom\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 `XfStepSpec` 成员错：公共面 `XfStepSpec`（include/XF/Solver/Analysis.h:100-112）**无 nlgeom** |
| 35 | **A** | `outState` | FIELD | 07_材料本构设计.md:139<br>07_材料本构设计.md:143 | \| 5 \| `stress` \| ✔ \| 应力更新（**必须更新状态到 `outState`**） \| 必填 \|<br>〔### 2.2 本构 vtable 契约（组件化即架构）〕 | `rg -w --no-heading -n -e '\boutState\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-5 本构状态缓冲名错：公共面真名 `out`（include/XF/Material/MaterialModel.h:187，XfMatlStressFn 形参） |
| 36 | **A** | `pseudoRate` | FIELD | 09_非线性与线性求解设计.md:183<br>09_非线性与线性求解设计.md:1206 |     double      pseudoRate;   /**< 伪时间策略的参考时间放大比 */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bpseudoRate\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面 `XfStepSpec` **无 pseudoRate** |
| 37 | **A** | `refArea` | FIELD | 08_接触与约束设计.md:1308 |     double refArea;      ///< 参考面积（m^2），可空时用接触面统计<br>〔### 16.2 选项结构（`structSize` 打在首位，属 ABI）〕 | `rg -w --no-heading -n -e '\brefArea\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-D 正本在**未标伪码**的块里声明了公共面已存在类型 XfContactStiffnessHint 的成员，但该成员在真实定义里没有 |
| 38 | **A** | `refSize` | FIELD | 08_接触与约束设计.md:1309 |     double refSize;      ///< 参考特征尺寸 h_c（m），可空时用接触面统计<br>〔### 16.2 选项结构（`structSize` 打在首位，属 ABI）〕 | `rg -w --no-heading -n -e '\brefSize\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-D 正本在**未标伪码**的块里声明了公共面已存在类型 XfContactStiffnessHint 的成员，但该成员在真实定义里没有 |
| 39 | **A** | `restart` | FIELD_DECL | 09_非线性与线性求解设计.md:168 |     int32_t     restart;      /**< 1 = 本步结束时切回初始构型（典型：预紧步卸载） */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\brestart\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面 `XfStepSpec` **无 restart** |
| 40 | **A** | `sliDistance` | FIELD | 08_接触与约束设计.md:1275 |     double   sliDistance;     ///< 累计滑移距离（m）<br>〔### 16.1 数据结构〕 | `rg -w --no-heading -n -e '\bsliDistance\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-D 正本在**未标伪码**的块里声明了公共面已存在类型 XfContactHistory 的成员，但该成员在真实定义里没有 |
| 41 | **A** | `timePeriod` | FIELD | 09_非线性与线性求解设计.md:169<br>10_瞬态与显式动力学设计.md:66 |     double      timePeriod;   /**< 步的物理时间跨度（隐式瞬态/热，>0） */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\btimePeriod\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-1 同上；公共面 `XfStepSpec` **无 timePeriod** |
| 42 | **A** | `trialState` | FIELD | 07_材料本构设计.md:143 | \| 9 \| `rollbackState` \| ◐ \| 从 `trialState` 回退；空指针表示 `outState=inState` \| 直拷 \|<br>〔### 2.2 本构 vtable 契约（组件化即架构）〕 | `rg -w --no-heading -n -e '\btrialState\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | A-5 本构状态缓冲名错：公共面真名 `trial`（include/XF/Material/MaterialModel.h:241，XfMatlRollbackFn 形参） |
| 43 | **B** | `XF_BAD_DOMAIN` | ENUM | 16_测试与验证方法学.md:154 | 3. **负路径与正路径同权重**：每个公共 API ≥1 个非法输入用例（返回 `XF_BAD_PARAM`/`XF_BAD_DOMAIN`/`XF_STALE_HANDLE`/`XF_OVERFLOW` 等），且断言**出参未被写入**（两段式失败契约：非 `XF_OVERFLOW` 一律不写出<br>〔### 3.5 断言纪律（五条硬规）〕 | `rg -w --no-heading -n -e '\bXF_BAD_DOMAIN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 44 | **B** | `XF_COMBUSTION_EDC` | ENUM | 11_热传导与流体求解设计.md:907 | \| **涡耗散（EDC）** \| `k, ε, S_L` 三个方程 \| `XF_COMBUSTION_EDC` \| 中 \|<br>〔### 10.2 有限速率与预混燃烧〕 | `rg -w --no-heading -n -e '\bXF_COMBUSTION_EDC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 45 | **B** | `XF_COMBUSTION_FINITE_RATE` | ENUM | 11_热传导与流体求解设计.md:906 | \| **有限速率化学** \| 详细/集总机理 + Arrhenius \| `XF_COMBUSTION_FINITE_RATE` \| **极刚** \|<br>〔### 10.2 有限速率与预混燃烧〕 | `rg -w --no-heading -n -e '\bXF_COMBUSTION_FINITE_RATE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 46 | **B** | `XF_COMBUSTION_FLAMEFRONT` | ENUM | 11_热传导与流体求解设计.md:905 | \| **预混（火焰面）** \| 薄火焰面，用层流火焰速度 `S_L` \| `XF_COMBUSTION_FLAMEFRONT` \| 无（代数） \|<br>〔### 10.2 有限速率与预混燃烧〕 | `rg -w --no-heading -n -e '\bXF_COMBUSTION_FLAMEFRONT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 47 | **B** | `XF_COMBUSTION_NONPREMIREX_EDC` | ENUM | 11_热传导与流体求解设计.md:908 | \| **有限速率 + EDC** \| 非预混 \| `XF_COMBUSTION_NONPREMIREX_EDC` \| 中 \|<br>〔### 10.2 有限速率与预混燃烧〕 | `rg -w --no-heading -n -e '\bXF_COMBUSTION_NONPREMIREX_EDC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 48 | **B** | `XF_COMBUSTION_POST` | ENUM | 11_热传导与流体求解设计.md:909 | \| 污染物（NOx/CO/Soot） \| 后处理 \| `XF_COMBUSTION_POST` \| — \|<br>〔### 10.2 有限速率与预混燃烧〕 | `rg -w --no-heading -n -e '\bXF_COMBUSTION_POST\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 49 | **B** | `XF_CONTACT_BONDED` | ENUM | 08_接触与约束设计.md:1039 | \| **Bonded Contact**（LS-DYNA 语汇） \| Tie 的同义词 \| `XF_CONTACT_BONDED` \| = Tie \|<br>〔### 12.5 Tie / Embed / Glue〕 | `rg -w --no-heading -n -e '\bXF_CONTACT_BONDED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/没有） |
| 50 | **B** | `XF_CONTACT_EDGE_EXACT` | ENUM | 08_接触与约束设计.md:536 | **XF 的处置**：提供精确实现作为**可选**路径（`XF_CONTACT_EDGE_EXACT`），<br>〔### 6.4 边-边接触〕 | `rg -w --no-heading -n -e '\bXF_CONTACT_EDGE_EXACT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（缺口/登记） |
| 51 | **B** | `XF_CONTACT_EMBED` | ENUM | 08_接触与约束设计.md:1037 | \| **Embed** \| 节点被实体「包裹」（**无**穿透约束） \| `XF_CONTACT_EMBED` \| 无接触力，只做几何包含检查 \|<br>〔### 12.5 Tie / Embed / Glue〕 | `rg -w --no-heading -n -e '\bXF_CONTACT_EMBED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/没有） |
| 52 | **B** | `XF_CONTACT_GLUE` | ENUM | 08_接触与约束设计.md:1038 | \| **Glue** \| 有限刚度的「胶」 \| `XF_CONTACT_GLUE` \| 弹性罚（`k_glue` 用户给） \|<br>〔### 12.5 Tie / Embed / Glue〕 | `rg -w --no-heading -n -e '\bXF_CONTACT_GLUE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/没有） |
| 53 | **B** | `XF_CONTACT_SYMMETRIC` | ENUM | 08_接触与约束设计.md:566 | **对称接触（`XF_CONTACT_SYMMETRIC`）的实现**：内核对两侧各建一个 pair，<br>〔### 6.5 对称性处理：「阴阳判定不一致」〕 | `rg -w --no-heading -n -e '\bXF_CONTACT_SYMMETRIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 54 | **B** | `XF_CONTACT_TIE_RIGID` | ENUM | 08_接触与约束设计.md:1035 | \| **Tie** \| 永久焊接（不分离、不滑移） \| `XF_CONTACT_TIE_RIGID` \| MPC 静力凝聚（几何投影） \|<br>〔### 12.5 Tie / Embed / Glue〕 | `rg -w --no-heading -n -e '\bXF_CONTACT_TIE_RIGID\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/没有） |
| 55 | **B** | `XF_CONTACT_TIE_SLIDE` | ENUM | 08_接触与约束设计.md:1036 | \| **Tie（可滑移）** \| 不分离，可相对滑移 \| `XF_CONTACT_TIE_SLIDE` \| 法向 MPC + 切向弹性 \|<br>〔### 12.5 Tie / Embed / Glue〕 | `rg -w --no-heading -n -e '\bXF_CONTACT_TIE_SLIDE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/没有） |
| 56 | **B** | `XF_ELEM_BEAM2` | ENUM | 06_有限元离散与装配设计.md:140<br>06_有限元离散与装配设计.md:1149<br>22_接口先行与头文件冻结计划.md:151<br>22_接口先行与头文件冻结计划.md:282 | \| **G-06-1 无 BEAM 单元** \| `XF_ELEM_LINE` 只有 2 节点 3 DOF/节点（杆/桁架）。**没有带转角的梁**（BEAM2/BEAM3 的 6/7 DOF/节点） \| **高**——梁是结构 CAE 的主力单元之一（对标 Abaqus/ANSYS/Nastran<br>〔### 2.4 覆盖缺口（诚实登记）〕 | `rg -w --no-heading -n -e '\bXF_ELEM_BEAM2\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 57 | **B** | `XF_ELEM_INFINITE` | ENUM | 06_有限元离散与装配设计.md:144 | \| **G-06-5 无无限域单元** \| 声辐射/静场的无限域边界（`03 篇 §10.1` 的球贝塞尔需要它） \| 中（对标 Abaqus 的 ACIN/INFINITE） \| 需要 `XF_ELEM_INFINITE*`；`03 篇 §10.1` 的特殊函数已备好 \|<br>〔### 2.4 覆盖缺口（诚实登记）〕 | `rg -w --no-heading -n -e '\bXF_ELEM_INFINITE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/缺口/无对应） |
| 58 | **B** | `XF_ELEM_INFINITE_QUAD8` | ENUM | 06_有限元离散与装配设计.md:1153 | \| **G-06-5** \| **覆盖缺口** \| 无无限域单元（`INFINITE*`） \| 声辐射/静场无限域边界不可做；`03 篇 §10.1` 已把球贝塞尔备好但无处可用 \| 追加 `XF_ELEM_INFINITE_QUAD8`（无限域八节点）等 \| 待裁定（中） \|<br>〔## 16. 缺口与冲突登记〕 | `rg -w --no-heading -n -e '\bXF_ELEM_INFINITE_QUAD8\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/待裁定） |
| 59 | **B** | `XF_EOF_IDEAL_GAS` | ENUM | 11_热传导与流体求解设计.md:860 | \| **理想气体** \| `p = ρRT/M` \| `XF_EOF_IDEAL_GAS` \| **XF 默认** \|<br>〔### 9.2 状态方程〕 | `rg -w --no-heading -n -e '\bXF_EOF_IDEAL_GAS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/登记） |
| 60 | **B** | `XF_EOF_PENG_ROBINSON` | ENUM | 11_热传导与流体求解设计.md:863 | \| **Peng–Robinson** \| 解析 \| `XF_EOF_PENG_ROBINSON` \| 气体混相 \|<br>〔### 9.2 状态方程〕 | `rg -w --no-heading -n -e '\bXF_EOF_PENG_ROBINSON\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/登记） |
| 61 | **B** | `XF_EOF_SPAN_WAGNER` | ENUM | 11_热传导与流体求解设计.md:864 | \| **Span–Wagner**（NIST） \| 高精度参考 \| `XF_EOF_SPAN_WAGNER` \| 临界区 \|<br>〔### 9.2 状态方程〕 | `rg -w --no-heading -n -e '\bXF_EOF_SPAN_WAGNER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/登记） |
| 62 | **B** | `XF_EOF_VIRIAL` | ENUM | 11_热传导与流体求解设计.md:862 | \| 多项式（Helmholtz 子集） \| `p = ρRT·(1 + Bρ + Cρ²)` \| `XF_EOF_VIRIAL` \| 高压 \|<br>〔### 9.2 状态方程〕 | `rg -w --no-heading -n -e '\bXF_EOF_VIRIAL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/登记） |
| 63 | **B** | `XF_EOF_Z_FACTOR` | ENUM | 11_热传导与流体求解设计.md:861 | \| 真实气体（`Z` 因子表） \| `p = ρZ(T,p)RT/M` \| `XF_EOF_Z_FACTOR` \| 中压 \|<br>〔### 9.2 状态方程〕 | `rg -w --no-heading -n -e '\bXF_EOF_Z_FACTOR\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/登记） |
| 64 | **B** | `XF_EVT_COMMIT_DONE` | ENUM | 09_非线性与线性求解设计.md:1258 | \| `SOLVER_COMMIT` \| 提交增量（写历史、触发输出） \| `XF_EVT_COMMIT_DONE` → `PREDICT` 或 `STEP_END` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_COMMIT_DONE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 65 | **B** | `XF_EVT_FAULT` | ENUM | 09_非线性与线性求解设计.md:1260 | \| `SOLVER_FAULT` \| 产出 `XfConvergeFault` \| `XF_EVT_FAULT` → 宿主决定 \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_FAULT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 66 | **B** | `XF_EVT_PF` | ENUM | 09_非线性与线性求解设计.md:1257 | \| `SOLVER_POSTFAILURE` \| 失效后弧长段 \| `XF_EVT_PF` → `PREDICT`（冻结 λ） \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_PF\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 67 | **B** | `XF_EVT_STEP_END` | ENUM | 09_非线性与线性求解设计.md:1259 | \| `SOLVER_STEP_END` \| 步末：restart/检查点/终止判定 \| `XF_EVT_STEP_END` → `SOLVER_INIT`（下步） \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_STEP_END\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 68 | **B** | `XF_FIELDSET_STRESS` | ENUM | 01_工程与代码规范.md:230 | XfStatus st = XfMesh_DofMap(mesh, XF_FIELDSET_STRESS, &dofMap);<br>〔## 6. 错误处理纪律〕 | `rg -w --no-heading -n -e '\bXF_FIELDSET_STRESS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 69 | **B** | `XF_FORM_CONSTRAINT_CONFLICT` | ENUM | 08_接触与约束设计.md:108<br>08_接触与约束设计.md:109<br>08_接触与约束设计.md:200<br>08_接触与约束设计.md:1167 | \| 同一 DOF 被两个独立 SPC 赋不同值 \| 值哈希（**固定桶数**，不用有序映射容器） \| `XF_FORM_CONSTRAINT_CONFLICT` \|<br>〔### 2.3 约束冲突检测〕 | `rg -w --no-heading -n -e '\bXF_FORM_CONSTRAINT_CONFLICT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/尚未/登记） |
| 70 | **B** | `XF_FORM_CONTACT` | ENUM | 08_接触与约束设计.md:866<br>08_接触与约束设计.md:867<br>08_接触与约束设计.md:868<br>08_接触与约束设计.md:870<br>08_接触与约束设计.md:952<br>08_接触与约束设计.md:1163<br>08_接触与约束设计.md:1360 | \| 状态跳变超过 1 步 \| `XF_FORM_CONTACT` \|<br>〔### 9.6 非法转移检测〕 | `rg -w --no-heading -n -e '\bXF_FORM_CONTACT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/尚未/本文提议） |
| 71 | **B** | `XF_FORM_CYCLE_LIMIT` | ENUM | 08_接触与约束设计.md:1171 | #define XF_FORM_CYCLE_LIMIT         XF_MAKE_STATUS(XF_SEG_FORM, 6)  ///< 接触循环未达收敛<br>〔#define XF_FORM_CYCLE_LIMIT         XF_M〕 | `rg -w --no-heading -n -e '\bXF_FORM_CYCLE_LIMIT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（尚未/本文提议/尚未进入公共头） |
| 72 | **B** | `XF_FORM_MPC_RANK` | ENUM | 08_接触与约束设计.md:110<br>08_接触与约束设计.md:111<br>08_接触与约束设计.md:137<br>08_接触与约束设计.md:138<br>08_接触与约束设计.md:148<br>08_接触与约束设计.md:285<br>08_接触与约束设计.md:307<br>08_接触与约束设计.md:1161<br>08_接触与约束设计.md:1394 | \| RBE 矩阵行相关 \| 行阶梯化零主元计数 > 0 \| `XF_FORM_MPC_RANK` \|<br>〔### 2.3 约束冲突检测〕 | `rg -w --no-heading -n -e '\bXF_FORM_MPC_RANK\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/批次/没有） |
| 73 | **B** | `XF_FORM_PENETRATE` | ENUM | 08_接触与约束设计.md:57<br>08_接触与约束设计.md:1024<br>08_接触与约束设计.md:1165<br>08_接触与约束设计.md:1340 | 3. **穿透不是"不收敛"，穿透是结果**：穿透超容差走 `XF_FORM_PENETRATE`（SERIOUS）<br>〔### 1.3 三条贯穿全篇的纪律〕 | `rg -w --no-heading -n -e '\bXF_FORM_PENETRATE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/TBD/尚未） |
| 74 | **B** | `XF_FORM_SURFACE_MISMATCH` | ENUM | 08_接触与约束设计.md:471<br>08_接触与约束设计.md:1169<br>08_接触与约束设计.md:1327<br>08_接触与约束设计.md:1437<br>11_热传导与流体求解设计.md:206 | 不满足者报 `XF_FORM_SURFACE_MISMATCH`。<br>〔### 6.1 算法谱与选择〕 | `rg -w --no-heading -n -e '\bXF_FORM_SURFACE_MISMATCH\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定/尚未/登记） |
| 75 | **B** | `XF_FRICTION_CONTACT_AREA` | ENUM | 08_接触与约束设计.md:729 | \| 粘着面积缩放 \| `f_t = −μ\|f_n\|·(A_touch/A_nom)` \| `XF_FRICTION_CONTACT_AREA` \|<br>〔### 8.3 正压力与粘着面积近似〕 | `rg -w --no-heading -n -e '\bXF_FRICTION_CONTACT_AREA\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 76 | **B** | `XF_FRICTION_PRESSURE_DEP` | ENUM | 08_接触与约束设计.md:728 | \| 压力相关摩擦 \| `μ(p) = μ₀(1 − β·p/p_ref)` \| `XF_FRICTION_PRESSURE_DEP` \|<br>〔### 8.3 正压力与粘着面积近似〕 | `rg -w --no-heading -n -e '\bXF_FRICTION_PRESSURE_DEP\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 77 | **B** | `XF_FRONTAL_MAX_COLS` | ENUM | 04_线性代数与稀疏求解设计.md:530 |   frontal 列数 > XF_FRONTAL_MAX_COLS（默认 512）<br>〔### 6.6 分块（splitting）与 out-of-core〕 | `rg -w --no-heading -n -e '\bXF_FRONTAL_MAX_COLS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/没有） |
| 78 | **B** | `XF_LAYOUT_STAGGERED` | ENUM | 11_热传导与流体求解设计.md:1072<br>11_热传导与流体求解设计.md:1418 |     XF_LAYOUT_STAGGERED = 1   ///< MAC（仅结构化网格）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_LAYOUT_STAGGERED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfVarLayout（其成员自然查无此物） |
| 79 | **B** | `XF_MATL_ASSOC` | ENUM | 07_材料本构设计.md:479 | \| 关联流动 \| `dλ ∂f/∂σ` \| `XF_MATL_ASSOC`（默认） \| 隐含 Drucker 稳定/相关 \|<br>〔### 5.2 流动法则〕 | `rg -w --no-heading -n -e '\bXF_MATL_ASSOC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议） |
| 80 | **B** | `XF_MATL_COUPLE_CHABOCHE` | ENUM | 07_材料本构设计.md:747 | \| **Chaboche 损伤耦合** \| 蠕变损伤驱动损伤演化 \| `XF_MATL_COUPLE_CHABOCHE` \|<br>〔## 11. 蠕变-塑性耦合〕 | `rg -w --no-heading -n -e '\bXF_MATL_COUPLE_CHABOCHE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 81 | **B** | `XF_MATL_COUPLE_JC_CREEP` | ENUM | 07_材料本构设计.md:746 | \| **Johnson-Cook 蠕变** \| 蠕变应变作为塑性流动的附加项 \| `XF_MATL_COUPLE_JC_CREEP` \|<br>〔## 11. 蠕变-塑性耦合〕 | `rg -w --no-heading -n -e '\bXF_MATL_COUPLE_JC_CREEP\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 82 | **B** | `XF_MATL_COUPLE_LEMMON` | ENUM | 07_材料本构设计.md:745 | \| **Lemmon** \| 以塑性应变率为状态变量 \| `XF_MATL_COUPLE_LEMMON` \|<br>〔## 11. 蠕变-塑性耦合〕 | `rg -w --no-heading -n -e '\bXF_MATL_COUPLE_LEMMON\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 83 | **B** | `XF_MATL_CYCLIC_TABLE` | ENUM | 07_材料本构设计.md:928 | `XF_MATL_CYCLIC_TABLE` 支持对称循环 + 棘轮（ratcheting）：<br>〔### 15.3 循环数据表〕 | `rg -w --no-heading -n -e '\bXF_MATL_CYCLIC_TABLE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 84 | **B** | `XF_MATL_DAMAGE_CDM_SCALAR` | ENUM | 07_材料本构设计.md:680 | \| **CDM（连续损伤力学）** \| 标量 `D` 或张量 `Dᵢⱼ`，由有效应力驱动 \| `XF_MATL_DAMAGE_CDM_SCALAR` / `_TENSOR` \|<br>〔### 9.1 损伤族〕 | `rg -w --no-heading -n -e '\bXF_MATL_DAMAGE_CDM_SCALAR\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 85 | **B** | `XF_MATL_DAMAGE_ISOTROPIC` | ENUM | 07_材料本构设计.md:679 | \| **各向同性标量损伤** \| `D ∈ [0,1]`，`σ = (1−D)C:ε` \| `XF_MATL_DAMAGE_ISOTROPIC` \|<br>〔### 9.1 损伤族〕 | `rg -w --no-heading -n -e '\bXF_MATL_DAMAGE_ISOTROPIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 86 | **B** | `XF_MATL_ELASTIC_COHESIVE` | ENUM | 07_材料本构设计.md:68<br>07_材料本构设计.md:685 | ⚠ **量级陷阱**：内聚能模型（`XF_MATL_ELASTIC_COHESIVE`）的能量是 **J/m²**（N/m），<br>〔### 1.3 命名与单位纪律〕 | `rg -w --no-heading -n -e '\bXF_MATL_ELASTIC_COHESIVE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 87 | **B** | `XF_MATL_ELASTIC_ISOTROPIC` | ENUM | 07_材料本构设计.md:63 | \| 枚举/宏 \| `XF_*` \| `XF_MATL_ELASTIC_ISOTROPIC`、`XF_MATL_STATE_CAP` \|<br>〔### 1.3 命名与单位纪律〕 | `rg -w --no-heading -n -e '\bXF_MATL_ELASTIC_ISOTROPIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（缺口/登记） |
| 88 | **B** | `XF_MATL_ENERGY` | ENUM | 07_材料本构设计.md:881<br>07_材料本构设计.md:1006<br>07_材料本构设计.md:1019<br>07_材料本构设计.md:1036 |     int32_t status;          ///< XF_OK 或 XF_MATL_ENERGY<br>〔### 14.4 校验的工程形式〕 | `rg -w --no-heading -n -e '\bXF_MATL_ENERGY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/待裁定/尚未） |
| 89 | **B** | `XF_MATL_FLAG_DIVERGE` | ENUM | 07_材料本构设计.md:216 | #define XF_MATL_FLAG_DIVERGE  0x04  ///< 本构检测到局部发散（诊断用，不阻断）<br>〔#define XF_MATL_FLAG_DIVERGE  0x04  ///<〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLAG_DIVERGE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（尚未） |
| 90 | **B** | `XF_MATL_FLAG_ELASTIC` | ENUM | 07_材料本构设计.md:215 | #define XF_MATL_FLAG_ELASTIC  0x02  ///< 本步未发生不可逆演化（可跳过历史写回）<br>〔#define XF_MATL_FLAG_ELASTIC  0x02  ///<〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLAG_ELASTIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（尚未） |
| 91 | **B** | `XF_MATL_FLAG_ELEMDEL` | ENUM | 07_材料本构设计.md:214<br>07_材料本构设计.md:697 | #define XF_MATL_FLAG_ELEMDEL  0x01  ///< 单元已删除（损伤准则触发）——只增不减<br>〔#define XF_MATL_FLAG_ELEMDEL  0x01  ///<〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLAG_ELEMDEL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（尚未） |
| 92 | **B** | `XF_MATL_FLOW_DILATANCY` | ENUM | 07_材料本构设计.md:482 | \| 压力相关流动 \| `dε^p_dev` + `dλ_v · I/3` \| `XF_MATL_FLOW_DILATANCY` \| 岩石/粉末冶金 \|<br>〔### 5.2 流动法则〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLOW_DILATANCY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议） |
| 93 | **B** | `XF_MATL_INCOMPRESSIBLE` | ENUM | 07_材料本构设计.md:282<br>07_材料本构设计.md:372 | **XF 拒绝 `ν = 0.5` 本身**，改由 `XF_MATL_INCOMPRESSIBLE` 标志位走混合 u-p 单元<br>〔### 3.1 各向同性〕 | `rg -w --no-heading -n -e '\bXF_MATL_INCOMPRESSIBLE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定/缺口/没有） |
| 94 | **B** | `XF_MATL_INVARIANT` | ENUM | 07_材料本构设计.md:446<br>07_材料本构设计.md:714<br>07_材料本构设计.md:1002<br>07_材料本构设计.md:1017<br>07_材料本构设计.md:1075 | \| T9 \| 大扭转刚度失真 \| 纯剪切 + 不可压 ⇒ `σ` 应趋于 `∞`，有限元却给有限值 \| 需混合单元；XF 在本构层只报 `XF_MATL_INVARIANT` \|<br>〔### 4.3 超弹性数值陷阱〕 | `rg -w --no-heading -n -e '\bXF_MATL_INVARIANT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/待裁定/登记） |
| 95 | **B** | `XF_MATL_NONASSOC` | ENUM | 07_材料本构设计.md:480 | \| 非关联流动 \| `dλ ∂g/∂σ`，`g` 用可塑性系数 \| `XF_MATL_NONASSOC` \| 摩擦/剪切主导塑性必需 \|<br>〔### 5.2 流动法则〕 | `rg -w --no-heading -n -e '\bXF_MATL_NONASSOC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议） |
| 96 | **B** | `XF_MATL_PARAM` | ENUM | 07_材料本构设计.md:336<br>07_材料本构设计.md:650<br>07_材料本构设计.md:924<br>07_材料本构设计.md:1000<br>07_材料本构设计.md:1016<br>07_材料本构设计.md:1035<br>07_材料本构设计.md:1058<br>07_材料本构设计.md:1222<br>11_热传导与流体求解设计.md:1414 | XF 的对策：**在材料卡装载时**把上述行列式作为 `XF_MATL_PARAM` 报出，<br>〔### 3.3 正交各向异性（工程常数）〕 | `rg -w --no-heading -n -e '\bXF_MATL_PARAM\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/TBD/待裁定） |
| 97 | **B** | `XF_MATL_PLASTIC_VOL` | ENUM | 07_材料本构设计.md:481<br>07_材料本构设计.md:562 | \| 压力无关流动 \| `dε^p = dλ ∂f/∂σ`（不含 `I1`） \| `XF_MATL_PLASTIC_VOL` \| J2/Hill48 默认 \|<br>〔### 5.2 流动法则〕 | `rg -w --no-heading -n -e '\bXF_MATL_PLASTIC_VOL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议） |
| 98 | **B** | `XF_MATL_PLAS_J2` | ENUM | 07_材料本构设计.md:458 | \| **von Mises J2** \| `√(3/2 s:s) − σ_y` \| `XF_MATL_PLAS_J2` \| `σ_y` \|<br>〔### 5.1 屈服准则〕 | `rg -w --no-heading -n -e '\bXF_MATL_PLAS_J2\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 99 | **B** | `XF_MATL_PLAS_TRESCA` | ENUM | 07_材料本构设计.md:459 | \| **Tresca** \| `max\|σ_i\| − σ_y` \| `XF_MATL_PLAS_TRESCA` \| `σ_y` \|<br>〔### 5.1 屈服准则〕 | `rg -w --no-heading -n -e '\bXF_MATL_PLAS_TRESCA\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 100 | **B** | `XF_MATL_STATE_UNIT_TIME` | ENUM | 07_材料本构设计.md:632 | \| T22 \| 蠕变与塑性状态量串扰 \| 硬化变量被蠕变"污染" \| **分离状态分量**：`XF_MATL_STATE_UNIT_TIME` 的分量不参与塑性返回映射 \|<br>〔## 7. 蠕变（Bailey-Norton / Cenero-Norton）〕 | `rg -w --no-heading -n -e '\bXF_MATL_STATE_UNIT_TIME\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 101 | **B** | `XF_MATL_SUPERPLASTIC` | ENUM | 07_材料本构设计.md:725 | \| **Sellars–Cogan** \| 3 段（低/高应变速率）Larsen-Hansen 流动 \| `XF_MATL_SUPERPLASTIC` \|<br>〔## 10. 超塑性〕 | `rg -w --no-heading -n -e '\bXF_MATL_SUPERPLASTIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 102 | **B** | `XF_MATL_SUPERPLASTIC_MK` | ENUM | 07_材料本构设计.md:726 | \| **Marciniak–Kuczynski** \| 应变偏聚路径模型（邻域耦合） \| `XF_MATL_SUPERPLASTIC_MK` \|<br>〔## 10. 超塑性〕 | `rg -w --no-heading -n -e '\bXF_MATL_SUPERPLASTIC_MK\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 103 | **B** | `XF_MATL_TABLE` | ENUM | 07_材料本构设计.md:1007<br>07_材料本构设计.md:1020 | #define XF_MATL_TABLE      XF_MAKE_STATUS(XF_SEG_MATERIAL, 7)  ///< 数据表求值越域且禁止外插<br>〔#define XF_MATL_TABLE      XF_MAKE_STATU〕 | `rg -w --no-heading -n -e '\bXF_MATL_TABLE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定/本文提议/批次） |
| 104 | **B** | `XF_MATL_THERMAL_ANISO` | ENUM | 07_材料本构设计.md:772 | \| 各向异性 \| `ε_th = αᵢ(T)·ΔT`（主方向，逐分量） \| `XF_MATL_THERMAL_ANISO` \|<br>〔### 12.1 热膨胀〕 | `rg -w --no-heading -n -e '\bXF_MATL_THERMAL_ANISO\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 105 | **B** | `XF_MATL_THERMAL_ISOTROPIC` | ENUM | 07_材料本构设计.md:771 | \| 各向同性 \| `σ = C:(ε − α(T)(T−T_ref) I)` \| `XF_MATL_THERMAL_ISOTROPIC` \|<br>〔### 12.1 热膨胀〕 | `rg -w --no-heading -n -e '\bXF_MATL_THERMAL_ISOTROPIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 106 | **B** | `XF_MATL_UNSUPPORTED` | ENUM | 07_材料本构设计.md:1004<br>07_材料本构设计.md:1018 | #define XF_MATL_UNSUPPORTED XF_MAKE_STATUS(XF_SEG_MATERIAL, 5) ///< 该本构在此上下文不可用（MILD）<br>〔#define XF_MATL_UNSUPPORTED XF_MAKE_STAT〕 | `rg -w --no-heading -n -e '\bXF_MATL_UNSUPPORTED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/待裁定/登记） |
| 107 | **B** | `XF_MATL_USER_1` | ENUM | 07_材料本构设计.md:948 |     .kind         = XF_MATL_USER_1,      /* 注册时由 XF 分配 */<br>〔### 16.1 注册流程〕 | `rg -w --no-heading -n -e '\bXF_MATL_USER_1\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 108 | **B** | `XF_MATL_VTABLE` | ENUM | 07_材料本构设计.md:1008<br>07_材料本构设计.md:1021<br>07_材料本构设计.md:1058<br>07_材料本构设计.md:1174 | #define XF_MATL_VTABLE     XF_MAKE_STATUS(XF_SEG_MATERIAL, 8)  ///< 本构 vtable 契约不符<br>〔#define XF_MATL_VTABLE     XF_MAKE_STATU〕 | `rg -w --no-heading -n -e '\bXF_MATL_VTABLE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/TBD/待裁定） |
| 109 | **B** | `XF_MPC_TIE` | ENUM | 08_接触与约束设计.md:1055 | 这是 `XF_MPC_TIE`（几何 MPC），凝聚矩阵依赖几何<br>〔### 12.5 Tie / Embed / Glue〕 | `rg -w --no-heading -n -e '\bXF_MPC_TIE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 110 | **B** | `XF_PHASE_CP_TABLE` | ENUM | 11_热传导与流体求解设计.md:194 | \| **表观热容法** \| 同上，表格化 \| `XF_PHASE_CP_TABLE` \| 用户直接给表 \| 同上 \|<br>〔### 2.5 相变〕 | `rg -w --no-heading -n -e '\bXF_PHASE_CP_TABLE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 111 | **B** | `XF_PHASE_ENTHALPY` | ENUM | 11_热传导与流体求解设计.md:192 | \| **焓法** \| `H = h_l + L·f`（`f` 为液相率），`T` 由 `H` 反查 \| `XF_PHASE_ENTHALPY` \| 界面不需显式定位 \| 温度-焓关系需单值可逆；过热/过热潜热难处理 \|<br>〔### 2.5 相变〕 | `rg -w --no-heading -n -e '\bXF_PHASE_ENTHALPY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 112 | **B** | `XF_PHASE_EQ_CP` | ENUM | 11_热传导与流体求解设计.md:193 | \| **等效比热法** \| `c_p^eff = c_p + L·df/dT`（在 `[T_s, T_l]` 上） \| `XF_PHASE_EQ_CP` \| **XF 默认**；直接进 `C` 矩阵 \| 需 `f(T)` 有明确区间；相变区间需细分 \|<br>〔### 2.5 相变〕 | `rg -w --no-heading -n -e '\bXF_PHASE_EQ_CP\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 113 | **B** | `XF_RAD_SURFACE_TO_SURFACE` | ENUM | 11_热传导与流体求解设计.md:218 | \| 表面对表面 \| `q = ε σ (T₁⁴ − T₂⁴) F₁₂ A₁` \| `XF_RAD_SURFACE_TO_SURFACE` \|<br>〔### 2.6 辐射〕 | `rg -w --no-heading -n -e '\bXF_RAD_SURFACE_TO_SURFACE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定） |
| 114 | **B** | `XF_RAD_TO_AMBIENT` | ENUM | 11_热传导与流体求解设计.md:219 | \| 表面-环境 \| `q = ε σ (T⁴ − T_env⁴)` \| `XF_RAD_TO_AMBIENT` \|<br>〔### 2.6 辐射〕 | `rg -w --no-heading -n -e '\bXF_RAD_TO_AMBIENT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定） |
| 115 | **B** | `XF_SN_SRC_STANDARD` | ENUM | 14_疲劳与寿命设计.md:212 |     XF_SN_SRC_STANDARD = 0,  ///< 标准库（如 EN 1993-1-1 的细节类别，DNV 的曲线族）<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bXF_SN_SRC_STANDARD\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSnSource（其成员自然查无此物） |
| 116 | **B** | `XF_SN_SRC_TEST` | ENUM | 14_疲劳与寿命设计.md:213 |     XF_SN_SRC_TEST     = 1,  ///< 试验（本机/外部实验室）<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bXF_SN_SRC_TEST\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSnSource（其成员自然查无此物） |
| 117 | **B** | `XF_SN_SRC_THEORY` | ENUM | 14_疲劳与寿命设计.md:215 |     XF_SN_SRC_THEORY   = 3,  ///< 理论/文献（如 El Haddad 推导）<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bXF_SN_SRC_THEORY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSnSource（其成员自然查无此物） |
| 118 | **B** | `XF_SN_SRC_USER` | ENUM | 14_疲劳与寿命设计.md:216 |     XF_SN_SRC_USER     = 4   ///< 用户输入（必须显式声明置信水平）<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bXF_SN_SRC_USER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSnSource（其成员自然查无此物） |
| 119 | **B** | `XF_SN_SRC_VENDOR` | ENUM | 14_疲劳与寿命设计.md:214 |     XF_SN_SRC_VENDOR   = 2,  ///< 厂商数据（须给材料牌号与状态）<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bXF_SN_SRC_VENDOR\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSnSource（其成员自然查无此物） |
| 120 | **B** | `XF_SOLVER` | ENUM | 11_热传导与流体求解设计.md:912<br>13_优化与参数辨识设计.md:385 | （隐式 + Newton + `XF_SOLVER` 的时间步自适应），**不做显式**。<br>〔### 10.2 有限速率与预混燃烧〕 | `rg -w --no-heading -n -e '\bXF_SOLVER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 121 | **B** | `XF_SOLVER_ARCLEN_FAILED` | ENUM | 09_非线性与线性求解设计.md:1050<br>09_非线性与线性求解设计.md:1068<br>09_非线性与线性求解设计.md:1069 | \| `XF_SOLVER_ARCLEN_FAILED` \| 5 \| 弧长法交叉点求解失败（**未登记 · 留待弧长族立项**） \| SERIOUS \|<br>〔### 7.6 SOLVER 段状态码（**追加，不复用**）〕 | `rg -w --no-heading -n -e '\bXF_SOLVER_ARCLEN_FAILED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟/登记） |
| 122 | **B** | `XF_SOLVER_CUTBACK_EXHAUSTED` | ENUM | 09_非线性与线性求解设计.md:1065<br>09_非线性与线性求解设计.md:1069<br>09_非线性与线性求解设计.md:1072<br>09_非线性与线性求解设计.md:1460 |   「关键澄清」段与 §12 伪码引用的 `XF_SOLVER_CUTBACK_EXHAUSTED` **不在本表**（裁定 107 判其<br>〔### 7.6 SOLVER 段状态码（**追加，不复用**）〕 | `rg -w --no-heading -n -e '\bXF_SOLVER_CUTBACK_EXHAUSTED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟/登记） |
| 123 | **B** | `XF_SOLVER_GRADIENT_INVALID` | ENUM | 13_优化与参数辨识设计.md:285<br>13_优化与参数辨识设计.md:1115 |                               XF_SOLVER_GRADIENT_INVALID, -1, k,  /* （裁定 136：该码**尚未登记**（拟增 · 待梯度族立项）—— 登记计划见本篇 TBD-7；该码名不得对外使用）*/<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bXF_SOLVER_GRADIENT_INVALID\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 124 | **B** | `XF_STEP_STOPPED_MAXCUTBACK` | ENUM | 09_非线性与线性求解设计.md:727 | \| 超限行为 \| `TOO MANY ATTEMPTS` **错误**，整个分析中止 \| 步终止（`XF_STEP_STOPPED_MAXCUTBACK`），**已提交增量结果全部保留可读**，返回一个合法的 outcome \|<br>〔### 7.2 与 Abaqus `*STEP, INC=` 的行为对照〕 | `rg -w --no-heading -n -e '\bXF_STEP_STOPPED_MAXCUTBACK\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/TBD/登记） |
| 125 | **B** | `XF_T_ASSERT_BITWISE` | ENUM | 16_测试与验证方法学.md:96 | \| `XF_T_ASSERT_BITWISE(a, b, what)` \| 任意 POD \| T1；用于「同一输入两次跑出完全相同的场」 \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_BITWISE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在） |
| 126 | **B** | `XF_T_ASSERT_CONSERVATION` | ENUM | 16_测试与验证方法学.md:103<br>16_测试与验证方法学.md:266 | \| `XF_T_ASSERT_CONSERVATION(residual, bound, src)` \| 守恒 \| §4.3 专用 \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_CONSERVATION\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在） |
| 127 | **B** | `XF_T_ASSERT_EQ` | ENUM | 16_测试与验证方法学.md:95 | \| `XF_T_ASSERT_EQ(a, b, what)` \| 整型/枚举/句柄 \| T0 \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_EQ\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在） |
| 128 | **B** | `XF_T_ASSERT_GCI` | ENUM | 16_测试与验证方法学.md:102<br>16_测试与验证方法学.md:107 | \| `XF_T_ASSERT_GCI(gci21, gci32, ratio)` \| GCI \| 不确定度与渐近判据，§4.4 专用 \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_GCI\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在/没有） |
| 129 | **B** | `XF_T_ASSERT_INVARIANT` | ENUM | 16_测试与验证方法学.md:104 | \| `XF_T_ASSERT_INVARIANT(cond, code, why)` \| 不变式 \| 与内核 `XF_CHECK` 呼应：测试侧是「若违反则本测试失败」，内核侧是「报告 `XfStatus`」 \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_INVARIANT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在） |
| 130 | **B** | `XF_T_ASSERT_NEAR` | ENUM | 16_测试与验证方法学.md:97 | \| `XF_T_ASSERT_NEAR(a, b, tol, src)` \| 标量 \| `src` 是**必填字符串**，写 `"T3 h=1/8 p=2 C=1.0 (Tipper)"` \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_NEAR\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在） |
| 131 | **B** | `XF_T_ASSERT_NONCONVERGED` | ENUM | 16_测试与验证方法学.md:100<br>21_架构决策记录.md:452 | \| `XF_T_ASSERT_NONCONVERGED(outcome)` \| `XfStepOutcome` \| **断言"不收敛"是正确的**（不得塞进状态码，见 09 篇 §7）；同时断言 `fault` 结构非零 \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_NONCONVERGED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/不存在/登记） |
| 132 | **B** | `XF_T_ASSERT_NO_PARTIAL` | ENUM | 16_测试与验证方法学.md:105<br>16_测试与验证方法学.md:107<br>16_测试与验证方法学.md:371<br>21_架构决策记录.md:705 | \| `XF_T_ASSERT_NO_PARTIAL(outcome)` \| **XF 特有** \| 断言求解失败时解场**未被写入**（`XfMat_Solve` 契约），§4.6 与 ADR-0013 的落点 \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_NO_PARTIAL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在/没有） |
| 133 | **B** | `XF_T_ASSERT_ORDER` | ENUM | 16_测试与验证方法学.md:101<br>16_测试与验证方法学.md:107 | \| `XF_T_ASSERT_ORDER(observed, theory, tol)` \| 收敛阶 \| `\|observed − theory\| ≤ tol`，§4.2 专用 \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_ORDER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在/没有） |
| 134 | **B** | `XF_T_ASSERT_STATUS` | ENUM | 16_测试与验证方法学.md:99 | \| `XF_T_ASSERT_STATUS(expr, want)` \| `XfStatus` \| 把表达式整体包住：`XF_T_ASSERT_STATUS(XfMat_Solve(...), XF_OK)`，失败时打印实际码 + `XfStatus_Text` \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_STATUS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在） |
| 135 | **B** | `XF_T_ASSERT_ULP` | ENUM | 16_测试与验证方法学.md:98 | \| `XF_T_ASSERT_ULP(a, b, k)` \| 浮点 \| T2；内部走 bit 视图算 ulp 差，不用 `fabs(a-b)`（后者在 a≈b 时给出假通过） \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_ULP\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在） |
| 136 | **B** | `XF_T_CASE` | ENUM | 16_测试与验证方法学.md:113 | \| 声明 \| `XF_T_CASE(suite, name, tags)` \| 静态自注册；tags 供分层调度（`[num]`/`[int]`/`[fuzz]`/`[slow]`/`[stress]`） \|<br>〔### 3.2 Case：用例的生命周期〕 | `rg -w --no-heading -n -e '\bXF_T_CASE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在/登记/没有） |
| 137 | **B** | `XF_XFER_DISP_TO_FLOW` | ENUM | 12_耦合与多物理场设计.md:667 | \| 结构位移 → 流固界面 \| 结构 → 流 \| 位移映射（ALE/SI） \| `XF_XFER_DISP_TO_FLOW` \|<br>〔## 8. 多物理场载荷传递〕 | `rg -w --no-heading -n -e '\bXF_XFER_DISP_TO_FLOW\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（计划/登记） |
| 138 | **B** | `XF_XFER_FLOW_TO_THERM` | ENUM | 12_耦合与多物理场设计.md:670 | \| 流体温度 → 结构 \| 流 → 热 \| 插值 \| `XF_XFER_FLOW_TO_THERM` \|<br>〔## 8. 多物理场载荷传递〕 | `rg -w --no-heading -n -e '\bXF_XFER_FLOW_TO_THERM\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 139 | **B** | `XF_XFER_PRESSURE_LOAD` | ENUM | 12_耦合与多物理场设计.md:669 | \| 流体压力 → 结构载荷 \| 流 → 结构 \| 面力积分 \| `XF_XFER_PRESSURE_LOAD` \|<br>〔## 8. 多物理场载荷传递〕 | `rg -w --no-heading -n -e '\bXF_XFER_PRESSURE_LOAD\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 140 | **B** | `XF_XFER_STRESS_TO_FATIGUE` | ENUM | 12_耦合与多物理场设计.md:668 | \| 结构应力 → 疲劳 \| 结构 → 疲劳 \| 局部循环提取 \| `XF_XFER_STRESS_TO_FATIGUE` \|<br>〔## 8. 多物理场载荷传递〕 | `rg -w --no-heading -n -e '\bXF_XFER_STRESS_TO_FATIGUE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（计划/登记） |
| 141 | **B** | `XF_XFER_T_TO_STRUCT` | ENUM | 12_耦合与多物理场设计.md:666 | \| 表面温度场 → 热膨胀 \| 热 → 结构 \| 节点插值 \| `XF_XFER_T_TO_STRUCT` \|<br>〔## 8. 多物理场载荷传递〕 | `rg -w --no-heading -n -e '\bXF_XFER_T_TO_STRUCT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（计划/登记） |
| 142 | **B** | `XfContactGapCache` | TYPE | 08_接触与约束设计.md:568 | `XfContactGapCache` 里，两侧的力用**同一个 gap** 计算。<br>〔### 6.5 对称性处理：「阴阳判定不一致」〕 | `rg -w --no-heading -n -e '\bXfContactGapCache\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 143 | **B** | `XfContactPair` | TYPE | 08_接触与约束设计.md:550 | typedef struct XfContactPair {<br>〔### 6.5 对称性处理：「阴阳判定不一致」〕 | `rg -w --no-heading -n -e '\bXfContactPair\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（缺口/登记） |
| 144 | **B** | `XfContactSet` | TYPE | 11_热传导与流体求解设计.md:175 | （来自 `08 篇` 的 `XfContactSet`），但**状态机独立**。<br>〔### 2.4 热接触热阻〕 | `rg -w --no-heading -n -e '\bXfContactSet\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 145 | **B** | `XfCouple_Create` | FUNC | 12_耦合与多物理场设计.md:1102<br>12_耦合与多物理场设计.md:1188 | XfStatus XfCouple_Create(XfArena* arena, const XfDofMap* maps, int32_t mapNums,<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXfCouple_Create\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/待裁定/缺口） |
| 146 | **B** | `XfCouplingBlock` | TYPE | 12_耦合与多物理场设计.md:1022<br>12_耦合与多物理场设计.md:1058<br>12_耦合与多物理场设计.md:1233 |  *      物理概念。各物理层通过 `XfCouplingBlock` 回调贡献自己的块。<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXfCouplingBlock\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记/草案） |
| 147 | **B** | `XfCouplingDiag` | TYPE | 12_耦合与多物理场设计.md:1070<br>12_耦合与多物理场设计.md:1230 | typedef struct XfCouplingDiag {<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXfCouplingDiag\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记/草案） |
| 148 | **B** | `XfCplx` | TYPE | 03_数学与数值内核设计.md:399<br>03_数学与数值内核设计.md:722<br>03_数学与数值内核设计.md:733 | 本层提供 `XfCplx`（两个 `XfScalar` 的 POD）与复数版本的三对角 QL；<br>〔### 6.5 复特征值路径〕 | `rg -w --no-heading -n -e '\bXfCplx\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/拟） |
| 149 | **B** | `XfCplx2x2` | TYPE | 03_数学与数值内核设计.md:724 | typedef struct XfCplx2x2 { XfCplx m[2][2]; } XfCplx2x2;<br>〔### 12.1 类型〕 | `rg -w --no-heading -n -e '\bXfCplx2x2\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 150 | **B** | `XfDiag` | TYPE | 11_热传导与流体求解设计.md:1235<br>16_测试与验证方法学.md:128 | \| 残差突然跳一个量级 \| 数值发散 \| 发散；`XfDiag` 会先报 \| 降 `Δt`；检查边界 \|<br>〔### 14.2 残差解读表（本节是给用户的诊断手册）〕 | `rg -w --no-heading -n -e '\bXfDiag\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记/批次/没有） |
| 151 | **B** | `XfDofMap_Embed` | FUNC | 12_耦合与多物理场设计.md:1201<br>12_耦合与多物理场设计.md:1235 | \| **G3** \| 无跨 DofMap 的**子集提取**入口 \| 插值耦合需要"主节点 → 副节点"的索引映射 \| v2 增加 `XfDofMap_Embed` \|<br>〔### 14.1 与已冻结接口的缺口〕 | `rg -w --no-heading -n -e '\bXfDofMap_Embed\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/待裁定/缺口） |
| 152 | **B** | `XfDofMap_Permute` | FUNC | 12_耦合与多物理场设计.md:1200 | \| **G2** \| 无 `XfDofMap` 的**块重排/置换**入口 \| 块级置换（§3.3）无契约 \| v2 增加 `XfDofMap_Permute` \|<br>〔### 14.1 与已冻结接口的缺口〕 | `rg -w --no-heading -n -e '\bXfDofMap_Permute\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/待裁定/缺口） |
| 153 | **B** | `XfEnergyLedger` | TYPE | 10_瞬态与显式动力学设计.md:1085 | \| G-4 \| 无能量场/能量账的接口 \| `§12` 的七项无处安放 \| L9 结果模型的新增类型（`XfEnergyLedger`） \|<br>〔### 16.2 与已冻结接口的缺口〕 | `rg -w --no-heading -n -e '\bXfEnergyLedger\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 154 | **B** | `XfEpsNCard` | TYPE | 14_疲劳与寿命设计.md:1270 | \| TBD-5 \| `XfSNCard` / `XfEpsNCard` / `XfFatigueResult` 在已冻结公共头中不存在，需 B3 新增 `XF/Solver/Fatigue.h` \|<br>〔### 18.1 待裁定（TBD）〕 | `rg -w --no-heading -n -e '\bXfEpsNCard\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 155 | **B** | `XfEvalResult` | TYPE | 13_优化与参数辨识设计.md:1114 | \| TBD-6 \| `XfOptimizeSpec` / `XfEvalSink` / `XfOptimizeResult` / `XfEvalResult` / `XfIterRecord`（`§3.7`）在已冻结公共头中不存在，需 B3 新增 `XF/Solver/Optimize.h` \|<br>〔### 18.1 待裁定（TBD）〕 | `rg -w --no-heading -n -e '\bXfEvalResult\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 156 | **B** | `XfEvalSink` | TYPE | 13_优化与参数辨识设计.md:240<br>13_优化与参数辨识设计.md:323<br>13_优化与参数辨识设计.md:1114 | typedef struct XfEvalSink {<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bXfEvalSink\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 157 | **B** | `XfFieldSet` | TYPE | 05_网格与离散化设计.md:1181<br>22_接口先行与头文件冻结计划.md:247 | \| **G-05-2** \| **缺口** \| `XfMesh_DofMap(mesh, int32_t fieldSet, …)` 的 `fieldSet` **无冻结枚举**（只有裸 `int32_t`） \| 无枚举则调用方只能靠魔数；传错值只能靠"返回 `XF_NOT_IMPLEMENTED`<br>〔## 15. 缺口与冲突登记〕 | `rg -w --no-heading -n -e '\bXfFieldSet\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/待裁定） |
| 158 | **B** | `XfField_DataMut` | FUNC | 21_架构决策记录.md:1049 |    （例如 `XfField_DataMut`），或让 L0 提供"句柄 → 裸缓冲 + 长度 + 值类型 +<br>〔### ADR-0025 —— 场数据访问权下移 L0：L2 的冻结入口必须看得〕 | `rg -w --no-heading -n -e '\bXfField_DataMut\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 159 | **B** | `XfField_HaloRange` | FUNC | 05_网格与离散化设计.md:1182 | \| **G-05-3** \| 缺口 \| 无 halo 区间查询入口。`XfField_HaloExchange` 内部管理，但调用方无法知道"我的域的只读 halo 是哪段 DOF" \| 域内算法若需访问邻域 DOF（例如子结构法的 Schur 补、手工约束传递）无从下手 \| 补 `XfField_<br>〔## 15. 缺口与冲突登记〕 | `rg -w --no-heading -n -e '\bXfField_HaloRange\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/TBD/待裁定） |
| 160 | **B** | `XfField_MaxAbs` | FUNC | 09_非线性与线性求解设计.md:1593 | \| G-5 \| `Field.h` 无"按分量范数"入口（收敛判据需要**逐分量**残差的最大值，而 `XfField_Norm` 只给整体范数） \| 主导自由度诊断需在 Solver 层自建归约，绕过 `XfField_Norm` 的确定性纪律 \| 建议追加 `XfField_MaxAbs(fie<br>〔### 15.2 与已冻结接口的缺口（**需上层裁定**）〕 | `rg -w --no-heading -n -e '\bXfField_MaxAbs\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（需新增/新增/建议） |
| 161 | **B** | `XfI` | TYPE | 01_工程与代码规范.md:249 | 2. `static` 助手被 ≥2 个文件使用 ⇒ 提升到模块 `Internal/` 私有头并加 `XfI` 前缀，<br>〔## 7. 职责拆分纪律（不以大小定拆）〕 | `rg -w --no-heading -n -e '\bXfI\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 162 | **B** | `XfInterp_BsplineEval` | FUNC | 03_数学与数值内核设计.md:1059 | \| `XfInterp_BsplineEval`（三次） \| O(log n)（span 二分） \| O(1) \| \|<br>〔### 17.1 算子复杂度表〕 | `rg -w --no-heading -n -e '\bXfInterp_BsplineEval\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 163 | **B** | `XfInterp_Invert` | FUNC | 03_数学与数值内核设计.md:1060 | \| `XfInterp_Invert`（逆插值） \| O(k·n)，k ≤ 8 \| O(1) \| 投影 Newton \|<br>〔### 17.1 算子复杂度表〕 | `rg -w --no-heading -n -e '\bXfInterp_Invert\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 164 | **B** | `XfInterp_LagrangeEval` | FUNC | 03_数学与数值内核设计.md:1058 | \| `XfInterp_LagrangeEval`（n 点） \| O(n) \| O(1) \| 预计算系数则 O(n) 求值 \|<br>〔### 17.1 算子复杂度表〕 | `rg -w --no-heading -n -e '\bXfInterp_LagrangeEval\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 165 | **B** | `XfIterRecord` | TYPE | 13_优化与参数辨识设计.md:1114 | \| TBD-6 \| `XfOptimizeSpec` / `XfEvalSink` / `XfOptimizeResult` / `XfEvalResult` / `XfIterRecord`（`§3.7`）在已冻结公共头中不存在，需 B3 新增 `XF/Solver/Optimize.h` \|<br>〔### 18.1 待裁定（TBD）〕 | `rg -w --no-heading -n -e '\bXfIterRecord\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 166 | **B** | `XfMat3x4` | TYPE | 03_数学与数值内核设计.md:96 | typedef struct XfMat3x4 { double m[3][4][3]; } XfMat3x4;   /* 288 B, align 32 */<br>〔### 2.2 批量布局（SoA / SoA-of-SoA）〕 | `rg -w --no-heading -n -e '\bXfMat3x4\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 167 | **B** | `XfMatPriv` | TYPE | 04_线性代数与稀疏求解设计.md:216<br>19_开发路线图与里程碑.md:61 | struct XfMatPriv {<br>〔### 3.2 块 LDLᵀ 的超节点存储（本层性能的核心）〕 | `rg -w --no-heading -n -e '\bXfMatPriv\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（未落地） |
| 168 | **B** | `XfMat_AskOrderPerm` | FUNC | 04_线性代数与稀疏求解设计.md:1275 | \| **G-04-10** \| 缺口 \| 无 `XfMat_AskOrderPerm`（查询排序置换） \| 结果场的自由度编号 ↔ 求解编号 的回映射无入口；`15 篇` 的结果提取必须知道排序置换 \| 随 `XfMat_Sort` 一并提供 \| ✅ **已闭合**（由 `Ordering.h` 的<br>〔## 15. 缺口与冲突登记（与已冻结接口的核对）〕 | `rg -w --no-heading -n -e '\bXfMat_AskOrderPerm\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/待裁定） |
| 169 | **B** | `XfMat_RefreshPattern` | FUNC | 09_非线性与线性求解设计.md:1590 | \| G-2 \| `Sparse.h` 未声明"模式重建"入口 \| 接触面-面 tie/break 改变模式时无处告知 L2 \| 需新增 `XfMat_RefreshPattern`（**只增不改**，符合 ABI 纪律） \|<br>〔### 15.2 与已冻结接口的缺口（**需上层裁定**）〕 | `rg -w --no-heading -n -e '\bXfMat_RefreshPattern\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（需新增/新增/建议） |
| 170 | **B** | `XfMat_SetRowDomains` | FUNC | 04_线性代数与稀疏求解设计.md:1274 | \| **G-04-9** \| 缺口 \| 无域（domain）与行的归属查询/设置入口。`XfMatDesc.domainNums` 声明了域数，`XfMat_Assemble(mat, domain)` 传入域号，但**没有任何入口告诉矩阵"哪些行属于哪个域"** \| 并行装配无法落地；域内私写纪律<br>〔## 15. 缺口与冲突登记（与已冻结接口的核对）〕 | `rg -w --no-heading -n -e '\bXfMat_SetRowDomains\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/待裁定） |
| 171 | **B** | `XfMat_SolveTransposed` | FUNC | 13_优化与参数辨识设计.md:1125 | \| G-4 \| `Sparse.h` 无"对称解 + 转置解"的区分 \| 非对称耦合块的伴随需要 `Kᵀ`（`§12.2`） \| 追加 `XfMat_SolveTransposed`（追加接口） \|<br>〔### 18.2 与已冻结接口的缺口〕 | `rg -w --no-heading -n -e '\bXfMat_SolveTransposed\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 172 | **B** | `XfMat_Sort` | FUNC | 04_线性代数与稀疏求解设计.md:942<br>04_线性代数与稀疏求解设计.md:1015<br>04_线性代数与稀疏求解设计.md:1062<br>04_线性代数与稀疏求解设计.md:1266<br>04_线性代数与稀疏求解设计.md:1275 | \| B. 新增 `XfMat_Sort(mat, kind)` \| 模式建立后、装配前调用 \| 职责清晰 \| 需新公共 API（可加，ABI 只增不改） \|<br>〔### 10.2 排序的接入点（⚠ 公开头缺口）〕 | `rg -w --no-heading -n -e '\bXfMat_Sort\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 173 | **B** | `XfMath_BackwardError` | FUNC | 03_数学与数值内核设计.md:750<br>03_数学与数值内核设计.md:1015 | \| 向后误差 \| `min{ΔA : (A+ΔA)x = b}` \| `XfMath_BackwardError`（残差反推，`O(n²)`） \|<br>〔### 13.1 条件数与误差界〕 | `rg -w --no-heading -n -e '\bXfMath_BackwardError\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（草案） |
| 174 | **B** | `XfMath_ConditionEstimate` | FUNC | 03_数学与数值内核设计.md:766<br>03_数学与数值内核设计.md:1017<br>03_数学与数值内核设计.md:1062<br>03_数学与数值内核设计.md:1111 | 不足以报"精确条件数 = x"——XF 的 API 命名为 `XfMath_ConditionEstimate` 而非 `ConditionNum`，<br>〔### 13.2 条件数估计（Hager / Higham 1-范数估计）〕 | `rg -w --no-heading -n -e '\bXfMath_ConditionEstimate\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 175 | **B** | `XfMatlAnisoD` | TYPE | 07_材料本构设计.md:297 | typedef struct XfMatlAnisoD {<br>〔### 3.2 一般各向异性〕 | `rg -w --no-heading -n -e '\bXfMatlAnisoD\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 176 | **B** | `XfMatl_EvaluateStrainRateSafe` | FUNC | 07_材料本构设计.md:426 | `XfMatl_EvaluateStrainRateSafe` 通道，当 `‖ε‖ < ε_switch`（默认 `1e-6`）时<br>〔### 4.2 数值实现：多项式展开 vs 直接求导〕 | `rg -w --no-heading -n -e '\bXfMatl_EvaluateStrainRateSafe\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 177 | **B** | `XfMesh_AskDomainElems` | FUNC | 06_有限元离散与装配设计.md:1160 | \| **G-06-12** \| **契约缺口** \| 无"按域取单元列表"的入口。`XfMeshStat` 给总数，但域内单元清单不可得 \| 并行装配（§7）无法取到本域的单元；只能由 L3 内部提供 ⇒ 需公共入口 \| 补 `XfMesh_AskDomainElems(mesh, domainId<br>〔## 16. 缺口与冲突登记〕 | `rg -w --no-heading -n -e '\bXfMesh_AskDomainElems\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/待裁定/缺口） |
| 178 | **B** | `XfMesh_AskElemNodes` | FUNC | 06_有限元离散与装配设计.md:1159 | \| **G-06-11** \| **契约缺口** \| 冻结头无"单元 → 自由度"的映射入口。`XfMesh_DofMap(mesh, fieldSet, …)` 给的是**全局 DOF 映射**，不含"单元 e 的第 a 个节点对应哪些全局 DOF" \| 装配必需"由单元求 DOF"的原语；当前只<br>〔## 16. 缺口与冲突登记〕 | `rg -w --no-heading -n -e '\bXfMesh_AskElemNodes\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/待裁定） |
| 179 | **B** | `XfMesh_AskFaceAdj2` | FUNC | 05_网格与离散化设计.md:1107<br>05_网格与离散化设计.md:1183<br>05_网格与离散化设计.md:1244 | XfStatus XfMesh_AskFaceAdj2(XfMesh mesh, const int64_t** rowPtr,<br>〔### 13.1 头文件划分与新增 API〕 | `rg -w --no-heading -n -e '\bXfMesh_AskFaceAdj2\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 180 | **B** | `XfMesh_AskFaceElem` | FUNC | 21_架构决策记录.md:979 | 3. **完全不暴露（只给逐项查询接口）**：否决（接口会退化到无法装配）。逐项查询（如 `XfMesh_AskFaceElem(mesh, face, &elem, &n)`）在循环里会重复查邻接，复杂度上升。<br>〔### ADR-0023 —— 内核内部数组的只读视图外泄（零拷贝取舍）〕 | `rg -w --no-heading -n -e '\bXfMesh_AskFaceElem\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（批次） |
| 181 | **B** | `XfMesh_AskStableElemId` | FUNC | 13_优化与参数辨识设计.md:1122 | \| G-1 \| `Mesh.h` 只保证"单元节点索引 < nodeNums"，**未承诺单元号的全局稳定性** \| 密度场无法通过单元号索引回几何（`§15.1`）；跨分析（优化→复核）的场映射无标识 \| B3 追加 `XfMesh_AskStableElemId` 或明确"单元号在 Create<br>〔### 18.2 与已冻结接口的缺口〕 | `rg -w --no-heading -n -e '\bXfMesh_AskStableElemId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 182 | **B** | `XfMesh_MoveVertex` | FUNC | 13_优化与参数辨识设计.md:543<br>13_优化与参数辨识设计.md:1108<br>13_优化与参数辨识设计.md:1123 | 是新增 `XfMesh_MoveVertex`（追加接口），还是引入 `XpMesh`（新类型）。<br>〔### 5.5 形状优化〕 | `rg -w --no-heading -n -e '\bXfMesh_MoveVertex\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 183 | **B** | `XfOptimizeResult` | TYPE | 13_优化与参数辨识设计.md:1114 | \| TBD-6 \| `XfOptimizeSpec` / `XfEvalSink` / `XfOptimizeResult` / `XfEvalResult` / `XfIterRecord`（`§3.7`）在已冻结公共头中不存在，需 B3 新增 `XF/Solver/Optimize.h` \|<br>〔### 18.1 待裁定（TBD）〕 | `rg -w --no-heading -n -e '\bXfOptimizeResult\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 184 | **B** | `XfOptimizeSpec` | TYPE | 13_优化与参数辨识设计.md:1114 | \| TBD-6 \| `XfOptimizeSpec` / `XfEvalSink` / `XfOptimizeResult` / `XfEvalResult` / `XfIterRecord`（`§3.7`）在已冻结公共头中不存在，需 B3 新增 `XF/Solver/Optimize.h` \|<br>〔### 18.1 待裁定（TBD）〕 | `rg -w --no-heading -n -e '\bXfOptimizeSpec\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 185 | **B** | `XfParamSet` | TYPE | 13_优化与参数辨识设计.md:1124 | \| G-3 \| 无"设计变量绑定"的数据模型 \| 优化层要自己发明参数绑定 \| L10 组件层新增 `XfParamSet`（追加类型） \|<br>〔### 18.2 与已冻结接口的缺口〕 | `rg -w --no-heading -n -e '\bXfParamSet\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 186 | **B** | `XfPrec_Create` | FUNC | 04_线性代数与稀疏求解设计.md:1269 | \| **G-04-4** \| 缺口 \| 无预条件器选择入口。`XfSolverKind` 只描述 Krylov 方法，无 ILU/AMG 的构造与选择 \| AMG 是 3D >10⁶ DOF 的唯一可行路径，却是 04 篇的核心能力——无入口等于未实现 \| 独立 `XfPrec_*` 族 + `Xf<br>〔## 15. 缺口与冲突登记（与已冻结接口的核对）〕 | `rg -w --no-heading -n -e '\bXfPrec_Create\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/待裁定） |
| 187 | **B** | `XfQuad_GaussKronrod15` | FUNC | 03_数学与数值内核设计.md:1057 | \| `XfQuad_GaussKronrod15`（自适应 1D） \| O(1) 平均 ~45 点 \| O(1)（栈 15） \| 深度上限 32 \|<br>〔### 17.1 算子复杂度表〕 | `rg -w --no-heading -n -e '\bXfQuad_GaussKronrod15\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 188 | **B** | `XfRoot_Brent` | FUNC | 03_数学与数值内核设计.md:1061 | \| `XfRoot_Brent` \| O(k) 函数调用，k ≈ 6–12 \| O(1) \| \|<br>〔### 17.1 算子复杂度表〕 | `rg -w --no-heading -n -e '\bXfRoot_Brent\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 189 | **B** | `XfRot3x2` | TYPE | 03_数学与数值内核设计.md:467 | `XfRot3` 72 字节不是 64 的倍数，批量布局 `XfRot3x2`（2 个，共 144 B，align 64）用于双矩阵对偶（相对位姿）。<br>〔### 7.4 旋转的 SIMD 批量形式〕 | `rg -w --no-heading -n -e '\bXfRot3x2\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 190 | **B** | `XfSNCard` | TYPE | 14_疲劳与寿命设计.md:219<br>14_疲劳与寿命设计.md:1270 | typedef struct XfSNCard {<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bXfSNCard\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 191 | **B** | `XfSnSource` | TYPE | 14_疲劳与寿命设计.md:211 | typedef enum XfSnSource {<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bXfSnSource\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（批次） |
| 192 | **B** | `XfSolver_ComputeDtStable` | FUNC | 10_瞬态与显式动力学设计.md:273 | ⇒ XF 的接口是 `XfSolver_ComputeDtStable(mesh, dofMap, massKind, policy, out)`，<br>〔### 4.1 两条计算路线〕 | `rg -w --no-heading -n -e '\bXfSolver_ComputeDtStable\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 193 | **B** | `XfSolver_EstimateDt` | FUNC | 10_瞬态与显式动力学设计.md:1084 | \| G-3 \| 无"按单元类型的稳定时间步估计"入口 \| 建模期预警缺失 \| 新增 `XfSolver_EstimateDt(mesh, dofMap, out)`（**只增不改**） \|<br>〔### 16.2 与已冻结接口的缺口〕 | `rg -w --no-heading -n -e '\bXfSolver_EstimateDt\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 194 | **B** | `XfSpecial_BesselJn` | FUNC | 03_数学与数值内核设计.md:1063 | \| `XfSpecial_BesselJn`（n ≤ 4） \| O(1)（~40 flop） \| O(1) \| \|<br>〔### 17.1 算子复杂度表〕 | `rg -w --no-heading -n -e '\bXfSpecial_BesselJn\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 195 | **B** | `XfStepSinkFn` | TYPE | 09_非线性与线性求解设计.md:1589 | \| G-1 \| `XfStepSpec` 中引入了 `XfIncrCtrl` / `XfArcLenSpec` / `XfStepSinkFn` / `XfStepResult` / `XfStepKind` / `XfRampKind`，**这些类型在已冻结的公共头中尚不存在** \| 批次 B3 <br>〔### 15.2 与已冻结接口的缺口（**需上层裁定**）〕 | `rg -w --no-heading -n -e '\bXfStepSinkFn\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（需新增/新增/建议） |
| 196 | **B** | `XfStep_RunStep` | FUNC | 09_非线性与线性求解设计.md:1073 | 主路径是 `XfStep_RunStep` 返回 `XF_STEP_TERM_MAXCUTBACK`（合法的 outcome），<br>〔### 7.6 SOLVER 段状态码（**追加，不复用**）〕 | `rg -w --no-heading -n -e '\bXfStep_RunStep\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟/登记） |
| 197 | **B** | `XfSuperNode` | TYPE | 04_线性代数与稀疏求解设计.md:209<br>19_开发路线图与里程碑.md:61 | typedef struct XfSuperNode {<br>〔### 3.2 块 LDLᵀ 的超节点存储（本层性能的核心）〕 | `rg -w --no-heading -n -e '\bXfSuperNode\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（未落地/没有） |
| 198 | **B** | `XfThermalCond` | TYPE | 11_热传导与流体求解设计.md:140 | typedef struct XfThermalCond {<br>〔### 2.3 各向异性导热〕 | `rg -w --no-heading -n -e '\bXfThermalCond\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 199 | **B** | `XfThread_ForEach` | FUNC | 00_总纲与架构设计.md:409 | - ⚠ `XfThread_ForEach` 当前为单域串行执行，域级 fan-out 随 L11 落地。<br>〔### 10.1 已知未修项〕 | `rg -w --no-heading -n -e '\bXfThread_ForEach\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（尚未/未落地/登记） |
| 200 | **B** | `XfVec3Block` | TYPE | 03_数学与数值内核设计.md:99 | typedef struct XfVec3Block { XfVec3 v; } XfVec3Block;      /* 仅作类型别名，不新增存储 */<br>〔### 2.2 批量布局（SoA / SoA-of-SoA）〕 | `rg -w --no-heading -n -e '\bXfVec3Block\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 201 | **B** | `aMax` | FIELD | 11_热传导与流体求解设计.md:963 |     double aMax;          ///< 最大面面积（m²），用于 CV 源项的模态系数<br>〔### 12.1 控制体（CV）的存储：SoA，`XfField` 承载〕 | `rg -w --no-heading -n -e '\baMax\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfCvGeom（其成员自然查无此物） |
| 202 | **B** | `activePairNums` | FIELD | 08_接触与约束设计.md:953<br>08_接触与约束设计.md:963 | \| 接触对数在增量间剧烈变化 \| `activePairNums` 波动 \| 候选集参数不当 / 几何退化 \| 检查 `maxCandidates`；查 `XF_DIAG_NOTE` \|<br>〔## 11. 接触力-穿透曲线的工程准则〕 | `rg -w --no-heading -n -e '\bactivePairNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定） |
| 203 | **B** | `alphaRayleigh` | FIELD | 10_瞬态与显式动力学设计.md:154 |    XF 输出 `alphaRayleigh` / `betaRayleigh` / `equivalentDampingRatio`（在 `f_ref` 处）。<br>〔### 2.4 阻尼模型（显式与隐式共用）〕 | `rg -w --no-heading -n -e '\balphaRayleigh\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 204 | **B** | `attemptNums` | FIELD | 09_非线性与线性求解设计.md:1609 | \| **cutback 链静默吞掉时间** \| 用户以为"跑完了" \| 每次 cutback 发 `XF_DIAG_NOTE`；步末报告中必须列出 `committedIncNums` vs `attemptNums` \|<br>〔### 15.3 风险〕 | `rg -w --no-heading -n -e '\battemptNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/缺口/登记） |
| 205 | **B** | `balance` | FIELD_DECL | 07_材料本构设计.md:880 |     double balance;          ///< balance = workInput − storedEnergy − dissIncrement<br>〔### 14.4 校验的工程形式〕 | `rg -w --no-heading -n -e '\bbalance\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfMatlEnergyReport（其成员自然查无此物） |
| 206 | **B** | `betaRayleigh` | FIELD | 10_瞬态与显式动力学设计.md:154 |    XF 输出 `alphaRayleigh` / `betaRayleigh` / `equivalentDampingRatio`（在 `f_ref` 处）。<br>〔### 2.4 阻尼模型（显式与隐式共用）〕 | `rg -w --no-heading -n -e '\bbetaRayleigh\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 207 | **B** | `committedIncNums` | FIELD | 09_非线性与线性求解设计.md:1397<br>09_非线性与线性求解设计.md:1442<br>09_非线性与线性求解设计.md:1494<br>09_非线性与线性求解设计.md:1609 |  *          终止时 stepResult->committedIncNums > 0（除非宿主在首增量前终止）<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bcommittedIncNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/缺口/登记） |
| 208 | **B** | `confidencePct` | FIELD | 14_疲劳与寿命设计.md:228<br>14_疲劳与寿命设计.md:247<br>14_疲劳与寿命设计.md:1108 |     double      confidencePct; /**< 数据的置信水平（%）；缺省必须为 0 并标 UNKNOWN */<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bconfidencePct\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSNCard（其成员自然查无此物） |
| 209 | **B** | `contactForce` | FIELD | 08_接触与约束设计.md:961 | \| `contactForce` \| `XF_LOC_GP`（3 分量） \| 合力分解 \|<br>〔### 11.1 XF 输出的接触诊断量〕 | `rg -w --no-heading -n -e '\bcontactForce\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定） |
| 210 | **B** | `contactStatus` | FIELD | 08_接触与约束设计.md:952<br>08_接触与约束设计.md:962 | \| 力为负（吸力） \| `OPEN` 状态下 `f_n < 0` \| 状态机缺陷或符号约定错 \| 查 `contactStatus` 场；报 `XF_FORM_CONTACT` \|<br>〔## 11. 接触力-穿透曲线的工程准则〕 | `rg -w --no-heading -n -e '\bcontactStatus\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定） |
| 211 | **B** | `controllingModeShape` | FIELD | 10_瞬态与显式动力学设计.md:495 | 分析**最大特征值对应的模态形状**（`§4.1` 的 `controllingModeShape`）时，<br>〔### 6.7 刚体模与"零能模"的区分（诊断用）〕 | `rg -w --no-heading -n -e '\bcontrollingModeShape\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议） |
| 212 | **B** | `ddA` | FIELD | 14_疲劳与寿命设计.md:670 | da/ddA = R(Δa)      阻力曲线；K_max 与 R 曲线的交点 = 失稳点<br>〔### 8.4 R 曲线（裂纹扩展阻力）〕 | `rg -w --no-heading -n -e '\bddA\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（不存在/拟） |
| 213 | **B** | `dirValid` | FIELD | 11_热传导与流体求解设计.md:143 |     int32_t dirValid;       ///< 0 = 各向同性（direction 被忽略）<br>〔### 2.3 各向异性导热〕 | `rg -w --no-heading -n -e '\bdirValid\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfThermalCond（其成员自然查无此物） |
| 214 | **B** | `dissIncrement` | FIELD | 07_材料本构设计.md:879 |     double dissIncrement;    ///< 本步耗散增量<br>〔### 14.4 校验的工程形式〕 | `rg -w --no-heading -n -e '\bdissIncrement\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfMatlEnergyReport（其成员自然查无此物） |
| 215 | **B** | `dtOverridden` | FIELD | 10_瞬态与显式动力学设计.md:83 | > 标记 `dtOverridden=1`。登记为 `TBD-D`。<br>〔### 1.3 XF 的裁定：**不让用户手选时间步**〕 | `rg -w --no-heading -n -e '\bdtOverridden\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/TBD/登记） |
| 216 | **B** | `elasticAsymptote` | FIELD | 14_疲劳与寿命设计.md:177 | `FREE`（自由拟合）两档；材料数据卡若声明 `elasticAsymptote = true` 则默认前者。**<br>〔### 3.4 El Haddad：软材料的高周极限〕 | `rg -w --no-heading -n -e '\belasticAsymptote\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 217 | **B** | `elemFlags` | FIELD | 05_网格与离散化设计.md:97<br>05_网格与离散化设计.md:170<br>06_有限元离散与装配设计.md:130 | \| 单元 \| `elemFlags`（激活/刚体/层号/超单元） \| `uint32_t[E]` \| 4 \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\belemFlags\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/TBD/缺口） |
| 218 | **B** | `elemNode` | FIELD | 05_网格与离散化设计.md:101<br>06_有限元离散与装配设计.md:1159<br>06_有限元离散与装配设计.md:1170 | \| 连接 \| `elemNode` \| `int32_t[Σ nodeNums]` \| **4 × nodeNums** \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\belemNode\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/待裁定） |
| 219 | **B** | `energyBalanceFailed` | FIELD | 10_瞬态与显式动力学设计.md:456<br>10_瞬态与显式动力学设计.md:940<br>10_瞬态与显式动力学设计.md:947 | 并在步报告中置 `energyBalanceFailed=1`。** 这是 XF 相对多数商业软件输出格式的增量<br>〔### 6.4 虚假能量（artificial energy）诊断〕 | `rg -w --no-heading -n -e '\benergyBalanceFailed\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 220 | **B** | `equivalentDampingRatio` | FIELD | 10_瞬态与显式动力学设计.md:154 |    XF 输出 `alphaRayleigh` / `betaRayleigh` / `equivalentDampingRatio`（在 `f_ref` 处）。<br>〔### 2.4 阻尼模型（显式与隐式共用）〕 | `rg -w --no-heading -n -e '\bequivalentDampingRatio\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 221 | **B** | `faceFirst` | FIELD | 11_热传导与流体求解设计.md:964 |     int32_t faceFirst;    ///< 面邻接的 CSR 行起点（XF_LOC_CENT 下标）<br>〔### 12.1 控制体（CV）的存储：SoA，`XfField` 承载〕 | `rg -w --no-heading -n -e '\bfaceFirst\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfCvGeom（其成员自然查无此物） |
| 222 | **B** | `filterRadius` | FIELD | 13_优化与参数辨识设计.md:513 | `filterRadius = 1.5 × 平均单元尺寸`（默认），`sensitivityFilterRadius = 2.0 × 同`（`TBD`）。<br>〔### 5.3 密度滤波 vs 灵敏度滤波〕 | `rg -w --no-heading -n -e '\bfilterRadius\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 223 | **B** | `fmi2CallbackAllocateMemory` | FIELD | 12_耦合与多物理场设计.md:1162 | \| **FMU 不做 I/O** \| `fmi2CallbackAllocateMemory` 注入 XF 的 Arena \|<br>〔### 13.2 共仿真：FMU 导入导出〕 | `rg -w --no-heading -n -e '\bfmi2CallbackAllocateMemory\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 224 | **B** | `fmi2CallbackLogger` | FIELD | 12_耦合与多物理场设计.md:1161 | \| **FMU 内核禁异常** \| 与 `00 篇 §3` 一致；FMI 的 `fmi2CallbackLogger` 替代 throw \|<br>〔### 13.2 共仿真：FMU 导入导出〕 | `rg -w --no-heading -n -e '\bfmi2CallbackLogger\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 225 | **B** | `fmi2DoStep` | FIELD | 12_耦合与多物理场设计.md:1154 | \| FMI 3.0 优先 \| 3.0 的时间/event 语义复杂，而 XF 的耦合是**同步交换**（无 event）⇒ 2.0 的 `fmi2DoStep` 足够 \|<br>〔### 13.2 共仿真：FMU 导入导出〕 | `rg -w --no-heading -n -e '\bfmi2DoStep\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 226 | **B** | `fmi2GetReal` | FIELD | 12_耦合与多物理场设计.md:1163 | \| **FMU 的 `fmi2GetReal` 必须 O(1)** \| 调 `XfField_Data` 取零拷贝视图 \|<br>〔### 13.2 共仿真：FMU 导入导出〕 | `rg -w --no-heading -n -e '\bfmi2GetReal\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 227 | **B** | `fmi2Instantiate` | FIELD | 12_耦合与多物理场设计.md:1164 | \| **FMU 无静态可变状态** \| 每个 `fmi2Instantiate` 对应 XF 的一个 `XfField` 视图 \|<br>〔### 13.2 共仿真：FMU 导入导出〕 | `rg -w --no-heading -n -e '\bfmi2Instantiate\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 228 | **B** | `fmi2SetTime` | FIELD | 12_耦合与多物理场设计.md:1165 | \| **时间同步用 XF 的时钟** \| FMI 允许 master 提供 `fmi2SetTime`，XF 用它 \|<br>〔### 13.2 共仿真：FMU 导入导出〕 | `rg -w --no-heading -n -e '\bfmi2SetTime\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 229 | **B** | `frictionHeatNotCoupled` | FIELD | 10_瞬态与显式动力学设计.md:602<br>10_瞬态与显式动力学设计.md:928 |    摩擦功以**人工耗散**计入，且报告中标注 `frictionHeatNotCoupled=1`<br>〔### 7.5 摩擦与摩擦生热〕 | `rg -w --no-heading -n -e '\bfrictionHeatNotCoupled\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（没有） |
| 230 | **B** | `fvMatrix` | FIELD | 11_热传导与流体求解设计.md:1315 | \| 矩阵 \| `fvMatrix`（表达式模板） \| 内部 \| **`XfMat`（两遍装配）** \|<br>〔### 16.1 架构差异〕 | `rg -w --no-heading -n -e '\bfvMatrix\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 231 | **B** | `fvOptions` | FIELD | 11_热传导与流体求解设计.md:1311 | \| 编程模型 \| C++ 模板 + 运行时选模型（`fvOptions`/库） \| 闭源 + GUI 驱动 \| **C ABI + vtable 注册表**（`07 篇 §2.2`） \|<br>〔### 16.1 架构差异〕 | `rg -w --no-heading -n -e '\bfvOptions\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 232 | **B** | `gradKind` | FIELD | 13_优化与参数辨识设计.md:406 | **XF 的"梯度有效位"机制**：每次梯度带一个 `gradValid` 标记与 `gradKind`<br>〔### 4.5 非光滑与混合变量的难点与 XF 的处理〕 | `rg -w --no-heading -n -e '\bgradKind\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/TBD/登记） |
| 233 | **B** | `gradValid` | FIELD | 13_优化与参数辨识设计.md:406 | **XF 的"梯度有效位"机制**：每次梯度带一个 `gradValid` 标记与 `gradKind`<br>〔### 4.5 非光滑与混合变量的难点与 XF 的处理〕 | `rg -w --no-heading -n -e '\bgradValid\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/TBD/登记） |
| 234 | **B** | `gridDependenceLevel` | FIELD | 14_疲劳与寿命设计.md:419<br>14_疲劳与寿命设计.md:1289 | \| 2 \| **结果必须声明网格依赖等级**（`gridDependenceLevel`），并给出该次评估的**网格敏感度指标** \| 不同等级的寿命不可混用比较（`§5.6`） \|<br>〔### 5.4 网格依赖控制（XF 的核心方案）〕 | `rg -w --no-heading -n -e '\bgridDependenceLevel\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/缺口/登记） |
| 235 | **B** | `highCycleAsymptote` | FIELD | 14_疲劳与寿命设计.md:176 | **XF 的裁定：提供 `highCycleAsymptote = ELASTIC`（强制 b=−1）与<br>〔### 3.4 El Haddad：软材料的高周极限〕 | `rg -w --no-heading -n -e '\bhighCycleAsymptote\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟） |
| 236 | **B** | `kAmgMaxDenseCoarse` | FIELD | 04_线性代数与稀疏求解设计.md:723 | - 各向同性 48² 的 M2 **0.1770 是伪影**（`kAmgMaxDenseCoarse = 512` ×<br>〔### 7.4 AMG（本层的技术高地）〕 | `rg -w --no-heading -n -e '\bkAmgMaxDenseCoarse\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 237 | **B** | `kPrincipal` | FIELD | 11_热传导与流体求解设计.md:141 |     double kPrincipal[3];   ///< 主轴导热系数（W/(m·K)），升序<br>〔### 2.3 各向异性导热〕 | `rg -w --no-heading -n -e '\bkPrincipal\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfThermalCond（其成员自然查无此物） |
| 238 | **B** | `massBalance` | FIELD | 12_耦合与多物理场设计.md:1077<br>12_耦合与多物理场设计.md:1248 |     double    massBalance;     ///< 质量守恒残差（FSI 必填）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bmassBalance\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfCouplingDiag（其成员自然查无此物） |
| 239 | **B** | `massScaledRatioMax` | FIELD | 10_瞬态与显式动力学设计.md:1096 | \| 质量缩放掩盖"该换网格"的问题 \| 用户用缩放换速度，精度持续下降 \| 报告强制含 `massScaledRatioMax`；超 1.2 告警 \|<br>〔### 16.3 风险〕 | `rg -w --no-heading -n -e '\bmassScaledRatioMax\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/TBD/待裁定） |
| 240 | **B** | `masterFaceId` | FIELD | 08_接触与约束设计.md:551 |     int64_t masterFaceId;   ///< 被动面（面号）<br>〔### 6.5 对称性处理：「阴阳判定不一致」〕 | `rg -w --no-heading -n -e '\bmasterFaceId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfContactPair（其成员自然查无此物） |
| 241 | **B** | `materialState` | FIELD | 14_疲劳与寿命设计.md:231<br>14_疲劳与寿命设计.md:617<br>14_疲劳与寿命设计.md:1290 |     char        materialState[64]; /**< 材料状态："母材"/"焊态"/"热影响区" */<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bmaterialState\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSNCard（其成员自然查无此物） |
| 242 | **B** | `matlKind` | FIELD | 07_材料本构设计.md:1147 | \| **G4** \| `XfElemInfo` 无 `matlKind` 字段 \| 单元族不知道用什么本构（应由属性层给，非单元层） \| ✅ 非缺口：材料归属属属性层，不属单元层。**记录以免重复提出** \|<br>〔### 19.1 与已冻结接口的缺口（最高优先级）〕 | `rg -w --no-heading -n -e '\bmatlKind\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/待裁定/缺口） |
| 243 | **B** | `maxArcLen` | FIELD | 09_非线性与线性求解设计.md:1180 | \| 弧长上限 \| 用户给定或 `maxArcLen` \| 不设上限 → 弧长法在无真实极限点的线性问题上**永不终止**（它总能找到下一个平衡点） \|<br>〔### 8.4 参数与陷阱〕 | `rg -w --no-heading -n -e '\bmaxArcLen\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/登记） |
| 244 | **B** | `methodUsed` | FIELD | 14_疲劳与寿命设计.md:389 | \| 1 \| 默认 **Neuber**；当缺口半径 `r < 某阈值`（按 `K_t` 判定）时**自动切 Glinka**，并在结果中标记 `methodUsed = GLINKA` \|<br>〔### 5.3 Glinka 方法（考虑缺口半径）〕 | `rg -w --no-heading -n -e '\bmethodUsed\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（缺口） |
| 245 | **B** | `muEff` | FIELD | 08_接触与约束设计.md:965 | \| `muEff` \| `XF_LOC_GP` \| 有效摩擦系数 \|<br>〔### 11.1 XF 输出的接触诊断量〕 | `rg -w --no-heading -n -e '\bmuEff\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定） |
| 246 | **B** | `nLocal` | FIELD | 04_线性代数与稀疏求解设计.md:210<br>04_线性代数与稀疏求解设计.md:520 |     int32_t nLocal;    /**< 本超节点覆盖的行数 n_j（即消元后的局部行数）    */<br>〔### 3.2 块 LDLᵀ 的超节点存储（本层性能的核心）〕 | `rg -w --no-heading -n -e '\bnLocal\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSuperNode（其成员自然查无此物） |
| 247 | **B** | `newtonIterNums` | FIELD | 12_耦合与多物理场设计.md:1079<br>12_耦合与多物理场设计.md:1251 |     int32_t   newtonIterNums;  ///< 本步 Newton 迭代数<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bnewtonIterNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfCouplingDiag（其成员自然查无此物） |
| 248 | **B** | `overrideDt` | FIELD | 10_瞬态与显式动力学设计.md:1049<br>10_瞬态与显式动力学设计.md:1069 | \| ADR-2 \| 不提供"固定 Δt"作为默认入口，只提供上下界 \| 否决开放固定 Δt：显式 90% 的失败来自用户拍脑袋的 Δt；保留 `overrideDt` 但强制告警（`§1.3`） \|<br>〔## 15. 关键设计决策记录（ADR）〕 | `rg -w --no-heading -n -e '\boverrideDt\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增/建议/TBD） |
| 249 | **B** | `phaseDeg` | FIELD | 12_耦合与多物理场设计.md:1076<br>12_耦合与多物理场设计.md:1245 |     double    phaseDeg;        ///< 力-位移相位差（度）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bphaseDeg\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfCouplingDiag（其成员自然查无此物） |
| 250 | **B** | `polyMesh` | FIELD | 11_热传导与流体求解设计.md:1312 | \| 网格/拓扑 \| `polyMesh`（自己的一套，与 XF 的 L3 不同源） \| 内部网格 \| **复用 XF 的 L3 网格 + `XfField`** \|<br>〔### 16.1 架构差异〕 | `rg -w --no-heading -n -e '\bpolyMesh\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 251 | **B** | `posFinger` | FIELD | 07_材料本构设计.md:299<br>07_材料本构设计.md:304 |     double posFinger;    ///< 正定性指纹：min eig(D) / max eig(D)，建场时算一次<br>〔### 3.2 一般各向异性〕 | `rg -w --no-heading -n -e '\bposFinger\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfMatlAnisoD（其成员自然查无此物） |
| 252 | **B** | `rankOut` | FIELD | 21_架构决策记录.md:1522 | 6. **QR 秩亏用出参 `rankOut` 表达、分解照常成功** ⇒ 否决：秩亏 ⇒ 最小二乘解不唯一<br>〔### ADR-0031 —— 稠密族独立新头 + 裸缓冲通道（`Linalg/〕 | `rg -w --no-heading -n -e '\brankOut\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记/没有） |
| 253 | **B** | `residInterval` | FIELD | 11_热传导与流体求解设计.md:1222<br>11_热传导与流体求解设计.md:1416 | （或按用户指定的 `residInterval`）。**这是确定性与性能的显式权衡，已登记**（§18-R4）。<br>〔### 14.1 归约的确定性〕 | `rg -w --no-heading -n -e '\bresidInterval\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定/登记/没有） |
| 254 | **B** | `rowDomain` | FIELD | 04_线性代数与稀疏求解设计.md:229<br>04_线性代数与稀疏求解设计.md:967 |     int64_t*      rowDomain; /* [rowNums] 行归属域号（分布式的确定性归属，ADR-04-7） */<br>〔### 3.2 块 LDLᵀ 的超节点存储（本层性能的核心）〕 | `rg -w --no-heading -n -e '\browDomain\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（缺口/尚未/草案） |
| 255 | **B** | `rowIdx` | FIELD | 04_线性代数与稀疏求解设计.md:516 | \| 面板内是否存结构性零 \| **不存**（用 `rowIdx` 记录每列的首行号） \| 存了就是浪费：超节点的意义就是把零填掉。`rowIdx` 每列 1 个 int32，开销 < 1% \|<br>〔### 6.5b 超节点面板的物理布局（可对着看的那种图）〕 | `rg -w --no-heading -n -e '\browIdx\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/没有） |
| 256 | **B** | `rowPos` | FIELD | 04_线性代数与稀疏求解设计.md:220<br>04_线性代数与稀疏求解设计.md:239<br>06_有限元离散与装配设计.md:402 |     int32_t**     rowPos;    /* [rowNums]，列索引 → 值下标（反向索引，O(1) 定位） */<br>〔### 3.2 块 LDLᵀ 的超节点存储（本层性能的核心）〕 | `rg -w --no-heading -n -e '\browPos\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（缺口） |
| 257 | **B** | `segNums` | FIELD | 14_疲劳与寿命设计.md:221 |     int32_t     segNums;      /**< 段数（1..3） */<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bsegNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSNCard（其成员自然查无此物） |
| 258 | **B** | `segR` | FIELD | 14_疲劳与寿命设计.md:222 |     int32_t     segR[3];      /**< 段的交点循环数（严格递增，单位 10^6 次） */<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bsegR\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSNCard（其成员自然查无此物） |
| 259 | **B** | `sensitivityFilterRadius` | FIELD | 13_优化与参数辨识设计.md:513 | `filterRadius = 1.5 × 平均单元尺寸`（默认），`sensitivityFilterRadius = 2.0 × 同`（`TBD`）。<br>〔### 5.3 密度滤波 vs 灵敏度滤波〕 | `rg -w --no-heading -n -e '\bsensitivityFilterRadius\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 260 | **B** | `sigmaF` | FIELD | 14_疲劳与寿命设计.md:223 |     double      sigmaF[3];    /**< 各段疲劳强度系数（Pa，SI） */<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bsigmaF\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSNCard（其成员自然查无此物） |
| 261 | **B** | `slaveNodeId` | FIELD | 08_接触与约束设计.md:552 |     int64_t slaveNodeId;    ///< 主动节点（单个节点为一个接触对）<br>〔### 6.5 对称性处理：「阴阳判定不一致」〕 | `rg -w --no-heading -n -e '\bslaveNodeId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfContactPair（其成员自然查无此物） |
| 262 | **B** | `slopeB` | FIELD | 14_疲劳与寿命设计.md:224 |     double      slopeB[3];    /**< 各段疲劳强度指数（无量纲，负） */<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bslopeB\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSNCard（其成员自然查无此物） |
| 263 | **B** | `sourceRef` | FIELD | 14_疲劳与寿命设计.md:230<br>14_疲劳与寿命设计.md:246 |     char        sourceRef[64];/**< 来源标识（如 "EN 1993-1-1 T3.1 cat C"）恒非空 */<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bsourceRef\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSNCard（其成员自然查无此物） |
| 264 | **B** | `spd10M` | FIELD | 17_性能基准与验收.md:291 | B-08.L.spd10M        \| t_factor   \| s \| ...<br>〔# suite \| metric \| unit \| min \| median \|〕 | `rg -w --no-heading -n -e '\bspd10M\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（登记） |
| 265 | **B** | `stateFlipNums` | FIELD | 08_接触与约束设计.md:950<br>08_接触与约束设计.md:964 | \| 穿透 ≈ 0 但力高频毛刺 \| 力-时间毛刺 + `stateFlipNums` 高 \| **chatter** \| 检查 `v_reg`；必要时开接触力滤波 \|<br>〔## 11. 接触力-穿透曲线的工程准则〕 | `rg -w --no-heading -n -e '\bstateFlipNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（待裁定） |
| 266 | **B** | `stateShadowSamples` | FIELD | 07_材料本构设计.md:260 | 必须在 `commitState` 处做 F64 影子状态的抽样比对（`stateShadowSamples`，默认 1e-4），<br>〔### 2.5 状态分片与内存预算〕 | `rg -w --no-heading -n -e '\bstateShadowSamples\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/尚未/尚未实现） |
| 267 | **B** | `storedEnergy` | FIELD | 07_材料本构设计.md:878 |     double storedEnergy;     ///< 储存能（½ε:σ）<br>〔### 14.4 校验的工程形式〕 | `rg -w --no-heading -n -e '\bstoredEnergy\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfMatlEnergyReport（其成员自然查无此物） |
| 268 | **B** | `surface` | FIELD_DECL | 14_疲劳与寿命设计.md:232 |     char        surface[32];  /**< 表面处理："抛光"/"喷丸"/"热轧" */<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bsurface\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSNCard（其成员自然查无此物） |
| 269 | **B** | `threadPointId` | FIELD | 07_材料本构设计.md:122<br>08_接触与约束设计.md:554 |  *          state.n <= XF_MATL_STATE_CAP；ctx.threadPointId 在一次求值内不变<br>〔### 2.2 本构 vtable 契约（组件化即架构）〕 | `rg -w --no-heading -n -e '\bthreadPointId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfContactPair（其成员自然查无此物） |
| 270 | **B** | `threadable` | FIELD_DECL | 11_热传导与流体求解设计.md:966 |     int32_t threadable;   ///< 1 = 与壁面相邻（需壁面处理）<br>〔### 12.1 控制体（CV）的存储：SoA，`XfField` 承载〕 | `rg -w --no-heading -n -e '\bthreadable\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfCvGeom（其成员自然查无此物） |
| 271 | **B** | `unitSet` | FIELD | 05_网格与离散化设计.md:1180 | \| **G-05-1** \| **缺口** \| `XfUnitSet` 只是"声明单位"的枚举，**无单位换算入口**（无 `XfUnit_Convert`） \| 输入单位 → SI 的换算无处发生；用户以 mm 建模时，坐标被当作 m 解释 → 结果错 10³ 倍且**不报错**（这是最危险的一类<br>〔## 15. 缺口与冲突登记〕 | `rg -w --no-heading -n -e '\bunitSet\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（建议/待裁定/缺口） |
| 272 | **B** | `verMajor` | FIELD | 05_网格与离散化设计.md:950 | \| 改字段语义 / 改字节序 \| `verMajor` +1 \| **不兼容**，须重生成 \|<br>〔### 11.2 版本与兼容〕 | `rg -w --no-heading -n -e '\bverMajor\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 273 | **B** | `verMinor` | FIELD | 05_网格与离散化设计.md:948<br>05_网格与离散化设计.md:949 | \| 新增块 \| `verMinor` +1 \| 旧读程序忽略未知块 → **兼容** \|<br>〔### 11.2 版本与兼容〕 | `rg -w --no-heading -n -e '\bverMinor\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 274 | **B** | `volume` | FIELD_DECL | 11_热传导与流体求解设计.md:961 |     double volume;        ///< CV 体积（m³），由 Σ jacobian 得<br>〔### 12.1 控制体（CV）的存储：SoA，`XfField` 承载〕 | `rg -w --no-heading -n -e '\bvolume\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfCvGeom（其成员自然查无此物） |
| 275 | **B** | `weldClass` | FIELD | 14_疲劳与寿命设计.md:233<br>14_疲劳与寿命设计.md:559 |     char        weldClass[32];/**< 焊接细节等级（DBT/ISO/IIW，`§7`） */<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bweldClass\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfSNCard（其成员自然查无此物） |
| 276 | **B** | `workInput` | FIELD | 07_材料本构设计.md:877 |     double workInput;        ///< ∫σ:dε（外部功密度）<br>〔### 14.4 校验的工程形式〕 | `rg -w --no-heading -n -e '\bworkInput\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-N 正本在起草公共面**尚不存在**的新类型 XfMatlEnergyReport（其成员自然查无此物） |
| 277 | **B** | `xfForm_Rollback` | FUNC | 09_非线性与线性求解设计.md:1467<br>09_非线性与线性求解设计.md:1495 |             xfForm_Rollback(ctx);                /* 回到已提交增量末态（`§6.4`） */<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfForm_Rollback\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（拟/登记） |
| 278 | **B** | `xfLineSearch_Commit` | FUNC | 09_非线性与线性求解设计.md:375<br>09_非线性与线性求解设计.md:651 |         xfLineSearch_Commit(ctx, alpha);      /* 接受/拒绝入能量历史（`§5.3`） */<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfLineSearch_Commit\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD/待裁定/登记） |
| 279 | **B** | `xfPartialPivot` | FIELD | 03_数学与数值内核设计.md:393 | 数值上在重根附近同样不稳；行最简形配合**部分主元选主**（`xfPartialPivot`）在实践中更稳，<br>〔### 6.4 特征向量（对称 3×3）〕 | `rg -w --no-heading -n -e '\bxfPartialPivot\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（TBD） |
| 280 | **B** | `xfSolver_TestTransitionTable` | FUNC | 09_非线性与线性求解设计.md:1266 | \| 可测试 \| 状态 × 事件的转移表可被**穷举测试**（`xfSolver_TestTransitionTable`）；goto 链不能 \|<br>〔### 10.2 为什么用显式状态机而不是 goto/循环标志〕 | `rg -w --no-heading -n -e '\bxfSolver_TestTransitionTable\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | B-P 语境含规划性措辞（新增） |
| 281 | **C** | `XF_COUPLING_COUPLED` | ENUM | 11_热传导与流体求解设计.md:1066 |     XF_COUPLING_COUPLED = 3   ///< 耦合隐式（单体块，最稳最贵）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_COUPLING_COUPLED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 282 | **C** | `XF_COUPLING_ITERATIVE` | ENUM | 12_耦合与多物理场设计.md:1046 |     XF_COUPLING_ITERATIVE   = 2,  ///< 迭代强耦合（欠松弛）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXF_COUPLING_ITERATIVE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 283 | **C** | `XF_COUPLING_MONOLITHIC` | ENUM | 12_耦合与多物理场设计.md:1047 |     XF_COUPLING_MONOLITHIC  = 3   ///< 单体块强耦合（**FSI 默认**）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXF_COUPLING_MONOLITHIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 284 | **C** | `XF_COUPLING_ONE_WAY` | ENUM | 12_耦合与多物理场设计.md:1044 |     XF_COUPLING_ONE_WAY     = 0,  ///< 单向弱耦合（对角块，保持对称）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXF_COUPLING_ONE_WAY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 285 | **C** | `XF_COUPLING_PISO` | ENUM | 11_热传导与流体求解设计.md:1065 |     XF_COUPLING_PISO    = 2,  ///< PISO（瞬态 **默认**，多次正交）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_COUPLING_PISO\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 286 | **C** | `XF_COUPLING_SEQUENTIAL` | ENUM | 12_耦合与多物理场设计.md:1045 |     XF_COUPLING_SEQUENTIAL  = 1,  ///< 顺序耦合（对角块，**稳态默认**）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXF_COUPLING_SEQUENTIAL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 287 | **C** | `XF_COUPLING_SIMPLE` | ENUM | 11_热传导与流体求解设计.md:1063 |     XF_COUPLING_SIMPLE  = 0,  ///< SIMPLE（稳态，欠松弛）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_COUPLING_SIMPLE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 288 | **C** | `XF_COUPLING_SIMPLEC` | ENUM | 11_热传导与流体求解设计.md:1064 |     XF_COUPLING_SIMPLEC = 1,  ///< SIMPLEC（稳态 **默认**）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_COUPLING_SIMPLEC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 289 | **C** | `XF_FIELDSET_FLOW` | ENUM | 12_耦合与多物理场设计.md:266 |        dofMap_p = XfMesh_DofMap(mesh, XF_FIELDSET_FLOW,   &dofMap_p)   // M（单元中心）<br>〔### 3.4 全局自由度的拼装顺序〕 | `rg -w --no-heading -n -e '\bXF_FIELDSET_FLOW\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 290 | **C** | `XF_FIELDSET_STRUCT` | ENUM | 12_耦合与多物理场设计.md:264 |        dofMap_u = XfMesh_DofMap(mesh, XF_FIELDSET_STRUCT, &dofMap_u)   // 3N<br>〔### 3.4 全局自由度的拼装顺序〕 | `rg -w --no-heading -n -e '\bXF_FIELDSET_STRUCT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 291 | **C** | `XF_FIELDSET_THERMAL` | ENUM | 12_耦合与多物理场设计.md:265 |        dofMap_T = XfMesh_DofMap(mesh, XF_FIELDSET_THERMAL, &dofMap_T)  //  N<br>〔### 3.4 全局自由度的拼装顺序〕 | `rg -w --no-heading -n -e '\bXF_FIELDSET_THERMAL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 292 | **C** | `XF_FLUX_CENTRAL_2ND` | ENUM | 11_热传导与流体求解设计.md:1055 |     XF_FLUX_CENTRAL_2ND = 1, ///< 二阶中心（仅 Pe<2 时安全）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_FLUX_CENTRAL_2ND\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 293 | **C** | `XF_FLUX_HYBRID_PE` | ENUM | 11_热传导与流体求解设计.md:1056 |     XF_FLUX_HYBRID_PE = 2,   ///< **默认**：逐面按 Peclet 数自动切换<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_FLUX_HYBRID_PE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 294 | **C** | `XF_FLUX_LOW_DIFF` | ENUM | 11_热传导与流体求解设计.md:1057 |     XF_FLUX_LOW_DIFF   = 3,  ///< 低扩散格式（TDMA/Spark-Low）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_FLUX_LOW_DIFF\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 295 | **C** | `XF_FLUX_QUICKEST` | ENUM | 11_热传导与流体求解设计.md:1058 |     XF_FLUX_QUICKEST  = 4   ///< Quickest 格式<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_FLUX_QUICKEST\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 296 | **C** | `XF_FLUX_UPWIND_1ST` | ENUM | 11_热传导与流体求解设计.md:1054 |     XF_FLUX_UPWIND_1ST = 0,  ///< 一阶迎风（稳健，数值扩散大）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_FLUX_UPWIND_1ST\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 297 | **C** | `XF_LAYOUT_COLOCATED` | ENUM | 11_热传导与流体求解设计.md:1071 |     XF_LAYOUT_COLOCATED = 0,  ///< **默认**（非结构化友好）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_LAYOUT_COLOCATED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 298 | **C** | `XF_LIMIT_MC` | ENUM | 11_热传导与流体求解设计.md:1048 |     XF_LIMIT_MC           = 4,  ///< Monotonized Central<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_LIMIT_MC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 299 | **C** | `XF_LIMIT_SCHARFETTER` | ENUM | 11_热传导与流体求解设计.md:1049<br>11_热传导与流体求解设计.md:1093 |     XF_LIMIT_SCHARFETTER  = 5   ///< Scharfetter–Gummel（**扩散项强制**）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_LIMIT_SCHARFETTER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 300 | **C** | `XF_LIMIT_SUPERBEE` | ENUM | 11_热传导与流体求解设计.md:1046 |     XF_LIMIT_SUPERBEE     = 2,  ///< Superbee（最陡峭）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_LIMIT_SUPERBEE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 301 | **C** | `XF_LIMIT_UMIST` | ENUM | 11_热传导与流体求解设计.md:1047 |     XF_LIMIT_UMIST        = 3,  ///< UMIST（**默认**）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_LIMIT_UMIST\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 302 | **C** | `XF_LIMIT_UPWIND_1ST` | ENUM | 11_热传导与流体求解设计.md:1044 |     XF_LIMIT_UPWIND_1ST   = 0,  ///< 一阶迎风（兜底，永不振荡）<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_LIMIT_UPWIND_1ST\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 303 | **C** | `XF_LIMIT_VAN_LEER` | ENUM | 11_热传导与流体求解设计.md:1045 |     XF_LIMIT_VAN_LEER     = 1,  ///< Van Leer (MUSCL)<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXF_LIMIT_VAN_LEER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 304 | **C** | `XF_LINALF_ILL_COND` | ENUM | 03_数学与数值内核设计.md:1145<br>04_线性代数与稀疏求解设计.md:1160<br>04_线性代数与稀疏求解设计.md:1268<br>04_线性代数与稀疏求解设计.md:1514<br>08_接触与约束设计.md:1484<br>11_热传导与流体求解设计.md:1474<br>12_耦合与多物理场设计.md:1300<br>22_接口先行与头文件冻结计划.md:255 | \| G-04-3 / D0 / D0a / R-03-6 \| `Status.h` 线代段第三条码拼作 `XF_LINALF_ILL_COND`，与同段另两码前缀不一致，且与 `Sparse.h` 说明段自相矛盾 \| **统一为 `XF_LINALG_ILL_COND`**，头文件与全仓 6 篇文档<br>〔## 附录 A —— B2 批次冻结头缺陷的裁定结果（2026-10-11 re〕 | `rg -w --no-heading -n -e '\bXF_LINALF_ILL_COND\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-2 正本引用的是**已关闭缺陷的旧拼写**（03 篇:1145 / 04 篇:1160,1268 / 12 篇:1300 均写明「统一为 `XF_LINALG_ILL_COND`、已关闭」）；公共面真名 `XF_LINALG_ILL_COND`（include/XF/Core/Status.h:128） |
| 305 | **C** | `XF_MATL_SCRATCH_MIN` | ENUM | 07_材料本构设计.md:1130 |     void*      scratch;      ///< 定长临时缓冲（≥ XF_MATL_SCRATCH_MIN 字节）<br>〔## 18. API 草案〕 | `rg -w --no-heading -n -e '\bXF_MATL_SCRATCH_MIN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 306 | **C** | `XF_SPATIAL_CONFORMAL` | ENUM | 12_耦合与多物理场设计.md:1052 |     XF_SPATIAL_CONFORMAL   = 0,  ///< 共网格（**默认**，插值误差 0）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXF_SPATIAL_CONFORMAL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 307 | **C** | `XF_SPATIAL_INTERPOLATED` | ENUM | 12_耦合与多物理场设计.md:1053 |     XF_SPATIAL_INTERPOLATED= 1,  ///< 分区网格（最小二乘 + 守恒修正）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXF_SPATIAL_INTERPOLATED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 308 | **C** | `XF_SPATIAL_OVERSET` | ENUM | 12_耦合与多物理场设计.md:1054 |     XF_SPATIAL_OVERSET     = 2   ///< 重叠网格（v2）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXF_SPATIAL_OVERSET\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 309 | **C** | `XfCouple_AssemblePattern` | FUNC | 12_耦合与多物理场设计.md:1116 | XfStatus XfCouple_AssemblePattern(XfCoupling* coupling, XfMatDesc* desc);<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXfCouple_AssemblePattern\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 310 | **C** | `XfCouple_Converge` | FUNC | 12_耦合与多物理场设计.md:1136 | XfStatus XfCouple_Converge(XfCoupling* coupling, const XfCouplingDiag* diag);<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXfCouple_Converge\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 311 | **C** | `XfCouple_NewtonStep` | FUNC | 12_耦合与多物理场设计.md:1126 | XfStatus XfCouple_NewtonStep(XfCoupling* coupling, XfCouplingDiag* diag);<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXfCouple_NewtonStep\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 312 | **C** | `XfFlow_Conservation` | FUNC | 11_热传导与流体求解设计.md:1113 | XfStatus XfFlow_Conservation(const double* flux, XfConserveReport* report);<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXfFlow_Conservation\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 313 | **C** | `XfFlow_Create` | FUNC | 11_热传导与流体求解设计.md:1088 | XfStatus XfFlow_Create(XfArena* arena, XfMesh mesh, XfCvGeom* cvs);<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXfFlow_Create\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 314 | **C** | `XfFlow_Flux` | FUNC | 11_热传导与流体求解设计.md:1102 | XfStatus XfFlow_Flux(XfFlowScheme scheme, XfFluxLimiter limiter,<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXfFlow_Flux\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 315 | **C** | `XfFluxLimiter` | TYPE | 11_热传导与流体求解设计.md:1043 | typedef enum XfFluxLimiter {<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXfFluxLimiter\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 316 | **C** | `XfFluxScheme` | TYPE | 11_热传导与流体求解设计.md:1053 | typedef enum XfFluxScheme {<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXfFluxScheme\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 317 | **C** | `XfMatlStore_Create` | FUNC | 07_材料本构设计.md:1109 | XfStatus XfMatlStore_Create(XfArena* arena, XfMatl matl, int64_t pointNums,<br>〔## 18. API 草案〕 | `rg -w --no-heading -n -e '\bXfMatlStore_Create\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 318 | **C** | `XfOptimize_Run` | FUNC | 13_优化与参数辨识设计.md:249 | int32_t XfOptimize_Run(const XfOptimizeSpec* spec, const XfEvalSink* sink,<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bXfOptimize_Run\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 319 | **C** | `XfSolver_RunStep` | FUNC | 09_非线性与线性求解设计.md:1404 | XfStepOutcome XfSolver_RunStep(xf::SolverCtx* ctx, XfStep* step,<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bXfSolver_RunStep\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 320 | **C** | `XfSpatialCoupling` | TYPE | 12_耦合与多物理场设计.md:1051 | typedef enum XfSpatialCoupling {<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bXfSpatialCoupling\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 321 | **C** | `XfVarLayout` | TYPE | 11_热传导与流体求解设计.md:1070 | typedef enum XfVarLayout {<br>〔### 12.2 API 草案〕 | `rg -w --no-heading -n -e '\bXfVarLayout\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 322 | **C** | `accumFint` | FIELD | 10_瞬态与显式动力学设计.md:813 |         xf::accumFint(nd, N, dNdx, dSigma, &accFe);  /* 只写本域独占的 accFe */<br>〔### 10.2 单步热路径的融合〕 | `rg -w --no-heading -n -e '\baccumFint\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 323 | **C** | `colFieldSet` | FIELD | 12_耦合与多物理场设计.md:1061 |     int32_t   colFieldSet;     ///< 本块贡献的列场族（== rowFieldSet ⇒ 对角块）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bcolFieldSet\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 324 | **C** | `committedBase` | FIELD | 09_非线性与线性求解设计.md:1411 |     xfField_Clear(ctx->committedBase);           /* 上一步的末态即本步的初态 */<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bcommittedBase\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 325 | **C** | `couplingIterNums` | FIELD | 12_耦合与多物理场设计.md:1080 |     int32_t   couplingIterNums;///< 本步耦合迭代数<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bcouplingIterNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 326 | **C** | `dTime` | FIELD | 07_材料本构设计.md:1126 |     double     dTime;        ///< 本步时间增量（s）；隐式为 0 亦可<br>〔## 18. API 草案〕 | `rg -w --no-heading -n -e '\bdTime\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 327 | **C** | `evalNums` | FIELD | 13_优化与参数辨识设计.md:230 |  *  不变量: 每次迭代的评估次数计入 result->evalNums；<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bevalNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 328 | **C** | `evalShape` | FIELD | 10_瞬态与显式动力学设计.md:811 |         xf::evalShape(xi + g*3, N, dNdx);            /* 形函数求值，向量化 */<br>〔### 10.2 单步热路径的融合〕 | `rg -w --no-heading -n -e '\bevalShape\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 329 | **C** | `failStreak` | FIELD | 13_优化与参数辨识设计.md:256 |     int32_t failStreak = 0;<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bfailStreak\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 330 | **C** | `gradFallbackNums` | FIELD | 13_优化与参数辨识设计.md:287 |                 result->gradFallbackNums += 1;<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bgradFallbackNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 331 | **C** | `iterId` | FIELD | 13_优化与参数辨识设计.md:299 |         sink->report(sink->ctx, &XfIterRecord{spec->iterId, k, f, ev.violation,<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\biterId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 332 | **C** | `kCutbackFactor` | FIELD | 09_非线性与线性求解设计.md:1464 |             ctx->incSize = xf::max(ctx->incSize * xf::kCutbackFactor,<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bkCutbackFactor\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 333 | **C** | `kGrowStreak` | FIELD | 09_非线性与线性求解设计.md:1445 |             if (++streak >= xf::kGrowStreak) {   /* 连续成功 → 放大步长 */<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bkGrowStreak\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 334 | **C** | `kGrowthFactor` | FIELD | 09_非线性与线性求解设计.md:1446 |                 ctx->incSize = xf::min(ctx->incSize * xf::kGrowthFactor,<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bkGrowthFactor\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 335 | **C** | `kTauEps` | FIELD | 09_非线性与线性求解设计.md:1419 |     while (res->tauReached < 1.0 - xf::kTauEps) {<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bkTauEps\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 336 | **C** | `lastF` | FIELD | 13_优化与参数辨识设计.md:255<br>13_优化与参数辨识设计.md:304 |     double lastF = f;<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\blastF\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 337 | **C** | `massScaleFeToVel` | FIELD | 10_瞬态与显式动力学设计.md:815 |     xf::massScaleFeToVel(accFe, &accV);              /* 同一遍里累加速度 */<br>〔### 10.2 单步热路径的融合〕 | `rg -w --no-heading -n -e '\bmassScaleFeToVel\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 338 | **C** | `nnzUpperBound` | FIELD | 12_耦合与多物理场设计.md:1062 |     int32_t   nnzUpperBound;   ///< 本块的 nnz 上界（用于模式预估）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bnnzUpperBound\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 339 | **C** | `orphanNums` | FIELD | 12_耦合与多物理场设计.md:1081 |     int32_t   orphanNums;      ///< 孤儿点数（overset）<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\borphanNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 340 | **C** | `residFlow` | FIELD | 12_耦合与多物理场设计.md:1073 |     double    residFlow;       ///< ‖r_v‖/‖f_v‖<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bresidFlow\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 341 | **C** | `residStruct` | FIELD | 12_耦合与多物理场设计.md:1071 |     double    residStruct;     ///< ‖r_u‖/‖f_u‖<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bresidStruct\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 342 | **C** | `residThermal` | FIELD | 12_耦合与多物理场设计.md:1072 |     double    residThermal;    ///< ‖r_T‖/‖f_T‖<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\bresidThermal\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 343 | **C** | `rowFieldSet` | FIELD | 12_耦合与多物理场设计.md:1060 |     int32_t   rowFieldSet;     ///< 本块贡献的行场族<br>〔### 13.1 API 草案〕 | `rg -w --no-heading -n -e '\browFieldSet\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 344 | **C** | `scratchBytes` | FIELD | 07_材料本构设计.md:1131 |     int32_t    scratchBytes;<br>〔## 18. API 草案〕 | `rg -w --no-heading -n -e '\bscratchBytes\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 345 | **C** | `stateBase` | FIELD | 09_非线性与线性求解设计.md:1481<br>09_非线性与线性求解设计.md:1482 |         XF_PROPAGATE(xfField_Clone(ctx->arena, ctx->stateNew, &ctx->stateBase));<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bstateBase\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 346 | **C** | `stateNew` | FIELD | 09_非线性与线性求解设计.md:1481<br>09_非线性与线性求解设计.md:1482 |         XF_PROPAGATE(xfField_Clone(ctx->arena, ctx->stateNew, &ctx->stateBase));<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bstateNew\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 347 | **C** | `struct1M` | FIELD | 17_性能基准与验收.md:286<br>17_性能基准与验收.md:287<br>17_性能基准与验收.md:288<br>17_性能基准与验收.md:289<br>17_性能基准与验收.md:290 | B-05.L.struct1M      \| t_total    \| s \| ... \| ... \| ... \| ... \| 10 \| ...<br>〔# suite \| metric \| unit \| min \| median \|〕 | `rg -w --no-heading -n -e '\bstruct1M\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-4 基准套件编号 `B-05.L.struct1M` 的片段，不是内核名（17 篇 §4 基准表） |
| 348 | **C** | `super` | FIELD_DECL | 04_线性代数与稀疏求解设计.md:223 |     XfSuperNode*  super;     /* [superNums]                  */<br>〔### 3.2 块 LDLᵀ 的超节点存储（本层性能的核心）〕 | `rg -w --no-heading -n -e '\bsuper\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 349 | **C** | `superNums` | FIELD | 04_线性代数与稀疏求解设计.md:224 |     int64_t       superNums;<br>〔### 3.2 块 LDLᵀ 的超节点存储（本层性能的核心）〕 | `rg -w --no-heading -n -e '\bsuperNums\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 350 | **C** | `tauNext` | FIELD | 09_非线性与线性求解设计.md:1432<br>09_非线性与线性求解设计.md:1433<br>09_非线性与线性求解设计.md:1441 |         ctx->tauNext   = res->tauReached + ctx->incSize;<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\btauNext\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 351 | **C** | `tauReached` | FIELD | 09_非线性与线性求解设计.md:1413<br>09_非线性与线性求解设计.md:1419<br>09_非线性与线性求解设计.md:1432<br>09_非线性与线性求解设计.md:1441 |     res->tauReached  = 0.0;<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\btauReached\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 352 | **C** | `temperature` | FIELD_DECL | 07_材料本构设计.md:1124 |     double     temperature;  ///< 温度（K）；无温度场时为 T_ref<br>〔## 18. API 草案〕 | `rg -w --no-heading -n -e '\btemperature\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 353 | **C** | `threadId` | FIELD | 07_材料本构设计.md:1129 |     int32_t    threadId;     ///< **只作诊断**，XF 不据此分支（禁静态可变态）<br>〔## 18. API 草案〕 | `rg -w --no-heading -n -e '\bthreadId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 354 | **C** | `verifyDelta` | FIELD | 13_优化与参数辨识设计.md:310 |     result->verifyDelta = fabs(result->verify.objective - result->objective);<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bverifyDelta\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 355 | **C** | `violTol` | FIELD | 13_优化与参数辨识设计.md:268 |         if (ev.violation > spec->violTol) {<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bviolTol\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 356 | **C** | `xfDiag_Report` | FUNC | 09_非线性与线性求解设计.md:1459 |                 xfDiag_Report(XF_DIAG_ERROR, XF_SEG_SOLVER,<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfDiag_Report\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 357 | **C** | `xfField_Clear` | FUNC | 09_非线性与线性求解设计.md:1411 |     xfField_Clear(ctx->committedBase);           /* 上一步的末态即本步的初态 */<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfField_Clear\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 358 | **C** | `xfField_Clone` | FUNC | 09_非线性与线性求解设计.md:1481 |         XF_PROPAGATE(xfField_Clone(ctx->arena, ctx->stateNew, &ctx->stateBase));<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfField_Clone\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 359 | **C** | `xfForm_BeginStep` | FUNC | 09_非线性与线性求解设计.md:1410 |     XF_PROPAGATE(xfForm_BeginStep(ctx, step));   /* 建立模式（CreatePattern） */<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfForm_BeginStep\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 360 | **C** | `xfForm_Commit` | FUNC | 09_非线性与线性求解设计.md:1440 |             xfForm_Commit(ctx);                  /* 提交：写历史、算能量、输出 */<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfForm_Commit\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 361 | **C** | `xfForm_EndStep` | FUNC | 09_非线性与线性求解设计.md:1484 |     XF_PROPAGATE(xfForm_EndStep(ctx, step, res));<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfForm_EndStep\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 362 | **C** | `xfForm_SetTime` | FUNC | 09_非线性与线性求解设计.md:1433 |         xfForm_SetTime(ctx, ctx->tauNext);       /* ramp 律在此生效 */<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfForm_SetTime\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 363 | **C** | `xfOptimize_Converged` | FUNC | 13_优化与参数辨识设计.md:303 |         if (xfOptimize_Converged(spec, &lastF, &g, &ev)) break;<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bxfOptimize_Converged\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 364 | **C** | `xfOptimize_CrossCheck` | FUNC | 13_优化与参数辨识设计.md:313 |     xfOptimize_CrossCheck(spec, sink, result);<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bxfOptimize_CrossCheck\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 365 | **C** | `xfOptimize_LineSearch` | FUNC | 13_优化与参数辨识设计.md:296 |         xfOptimize_LineSearch(spec, &x, &f, &g, &ev, &k);<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bxfOptimize_LineSearch\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 366 | **C** | `xfOptimize_StepNoGrad` | FUNC | 13_优化与参数辨识设计.md:273<br>13_优化与参数辨识设计.md:288 |                 xfOptimize_StepNoGrad(spec, &x, k);   /* COBYLA 步（`§3.1`） */<br>〔### 3.7 优化控制循环的伪码（XF 的骨架）〕 | `rg -w --no-heading -n -e '\bxfOptimize_StepNoGrad\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 367 | **C** | `xfSolver_BuildFault` | FUNC | 09_非线性与线性求解设计.md:1458<br>09_非线性与线性求解设计.md:1473 |                 xfSolver_BuildFault(ctx, &res->fault);   /* `§7.3` */<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfSolver_BuildFault\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 368 | **C** | `xfStep_Terminate` | FUNC | 09_非线性与线性求解设计.md:1422<br>09_非线性与线性求解设计.md:1428<br>09_非线性与线性求解设计.md:1456<br>09_非线性与线性求解设计.md:1474 |             return xfStep_Terminate(ctx, step, res, XF_STEP_TERM_MAXCUTBACK);<br>〔## 12. 全流程伪代码（步级驱动）〕 | `rg -w --no-heading -n -e '\bxfStep_Terminate\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | C-1 全部出现都在「伪码/示意」上下文（块内标记或小节标题标记） |
| 369 | **D** | `XF_ASSERT_TRUE` | ENUM | 23_确定性与并行模型.md:121 |         XF_ASSERT_TRUE(bitwise_equal(result, baseline));   // 逐位，不是容差<br>〔## 4. 确定性验证：G8 门禁〕 | `rg -w --no-heading -n -e '\bXF_ASSERT_TRUE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 370 | **D** | `XF_BC_ADIABATIC` | ENUM | 11_热传导与流体求解设计.md:758 | \| **绝热** \| `∂T/∂n = 0` \| — \| `XF_BC_ADIABATIC` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_ADIABATIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 371 | **D** | `XF_BC_HEAT_FLUX` | ENUM | 11_热传导与流体求解设计.md:756 | \| **热通量** \| 给定 `q` 或 `q = h(T−T∞)` \| `∂T/∂n` \| `XF_BC_HEAT_FLUX` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_HEAT_FLUX\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 372 | **D** | `XF_BC_MASS_FLOW` | ENUM | 11_热传导与流体求解设计.md:747 | \| **质量流出口** \| 给定 `ṁ` \| `p`（反解） \| `XF_BC_MASS_FLOW` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_MASS_FLOW\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 373 | **D** | `XF_BC_MASS_FLOW_IN` | ENUM | 11_热传导与流体求解设计.md:750 | \| **质量流入口** \| 给定 `ṁ` 与方向 \| `p`（反解） \| `XF_BC_MASS_FLOW_IN` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_MASS_FLOW_IN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 374 | **D** | `XF_BC_OPEN_RADIATIVE` | ENUM | 11_热传导与流体求解设计.md:759 | \| **开边界（辐射）** \| 压力 + 辐射出流 \| `p` + `q_rad` \| `XF_BC_OPEN_RADIATIVE` \| 部分 \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_OPEN_RADIATIVE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 375 | **D** | `XF_BC_PERIODIC` | ENUM | 11_热传导与流体求解设计.md:752 | \| **周期** \| 两侧面 `φ_b = φ_a` \| — \| `XF_BC_PERIODIC` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_PERIODIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 376 | **D** | `XF_BC_PRESSURE_INLET` | ENUM | 11_热传导与流体求解设计.md:749 | \| **压强入口** \| 给定总压 `p₀` \| 由 `p₀` 反算 `p` \| `XF_BC_PRESSURE_INLET` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_PRESSURE_INLET\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 377 | **D** | `XF_BC_PRESSURE_OUTLET` | ENUM | 11_热传导与流体求解设计.md:746 | \| **压力出口** \| 指定静压 `p`，速度外推 \| `p` \| `XF_BC_PRESSURE_OUTLET` \| 弱（可能反流） \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_PRESSURE_OUTLET\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 378 | **D** | `XF_BC_RADIATION_WALL` | ENUM | 11_热传导与流体求解设计.md:755 | \| **辐射壁面** \| `ε` + 壁面辐射 \| `q_rad` \| `XF_BC_RADIATION_WALL` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_RADIATION_WALL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 379 | **D** | `XF_BC_SPECIES_INLET` | ENUM | 11_热传导与流体求解设计.md:754 | \| **组分入口** \| 各组分质量分数 \| `Y_i` \| `XF_BC_SPECIES_INLET` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_SPECIES_INLET\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 380 | **D** | `XF_BC_TEMPERATURE` | ENUM | 11_热传导与流体求解设计.md:757 | \| **温度** \| 给定 `T`（Dirichlet） \| `T` \| `XF_BC_TEMPERATURE` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_TEMPERATURE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 381 | **D** | `XF_BC_TIMEVARYING_INLET` | ENUM | 11_热传导与流体求解设计.md:753 | \| **非定常入口** \| `u(x,t)` 时序 \| `u` \| `XF_BC_TIMEVARYING_INLET` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_TIMEVARYING_INLET\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 382 | **D** | `XF_BC_VELOCITY_INLET` | ENUM | 11_热传导与流体求解设计.md:751 | \| **速度入口** \| 给定 `u` \| `u` \| `XF_BC_VELOCITY_INLET` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_VELOCITY_INLET\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 383 | **D** | `XF_BC_VELOCITY_OUTLET` | ENUM | 11_热传导与流体求解设计.md:748 | \| **速度出口** \| 给定速度分布 \| `u` \| `XF_BC_VELOCITY_OUTLET` \| 弱 \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_VELOCITY_OUTLET\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 384 | **D** | `XF_BC_WALL_NO_SLIP` | ENUM | 11_热传导与流体求解设计.md:742 | \| **壁面（no-slip）** \| `u = 0`，`\|T = Tw` 或绝热 \| 速度 + 温度 \| `XF_BC_WALL_NO_SLIP` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_WALL_NO_SLIP\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 385 | **D** | `XF_BC_WALL_SLIP` | ENUM | 11_热传导与流体求解设计.md:743 | \| **壁面（滑移）** \| `u·n = 0` \| 法向速度 \| `XF_BC_WALL_SLIP` \| ✔ \|<br>〔### 7.1 完整矩阵〕 | `rg -w --no-heading -n -e '\bXF_BC_WALL_SLIP\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 386 | **D** | `XF_B_BLOCK` | ENUM | 06_有限元离散与装配设计.md:693 |     double val[6][6][XF_B_BLOCK]; /**< B_pack[6][6][K]，K = ceil(3n_e/W)  */<br>〔### 9.2 vtable 定义〕 | `rg -w --no-heading -n -e '\bXF_B_BLOCK\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 387 | **D** | `XF_COUPLE_CONFORMAL` | ENUM | 12_耦合与多物理场设计.md:561 | \| **共网格（conformal）** \| 两物理场共用同一网格 \| `XF_COUPLE_CONFORMAL` \| 热-结构、多数 FSI \| **XF 默认** \|<br>〔### 7.1 三种空间耦合方式〕 | `rg -w --no-heading -n -e '\bXF_COUPLE_CONFORMAL\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 388 | **D** | `XF_COUPLE_INTERPOLATED` | ENUM | 12_耦合与多物理场设计.md:562 | \| **分区网格（partitioned / non-conformal）** \| 网格交叠区做**插值** \| `XF_COUPLE_INTERPOLATED` \| 不同物理场分辨率不同 \| ✔ v1 \|<br>〔### 7.1 三种空间耦合方式〕 | `rg -w --no-heading -n -e '\bXF_COUPLE_INTERPOLATED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 389 | **D** | `XF_COUPLE_OVERSET` | ENUM | 12_耦合与多物理场设计.md:563 | \| **重叠网格（overset/chimera）** \| 网格**交叠**，洞区由背景网格补 \| `XF_COUPLE_OVERSET` \| 相对运动、多体、ALE \| **v2** \|<br>〔### 7.1 三种空间耦合方式〕 | `rg -w --no-heading -n -e '\bXF_COUPLE_OVERSET\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 390 | **D** | `XF_EVT_ALPHA` | ENUM | 09_非线性与线性求解设计.md:1254 | \| `SOLVER_LINESEARCH` \| 臂搜索 \| `XF_EVT_ALPHA` → `UPDATE`；`XF_EVT_REJECT` → `RESIDUAL` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_ALPHA\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 391 | **D** | `XF_EVT_COMMIT` | ENUM | 09_非线性与线性求解设计.md:1251 | \| `SOLVER_CONVERGED` \| 增量收敛 \| `XF_EVT_COMMIT` → `COMMIT` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_COMMIT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 392 | **D** | `XF_EVT_FACT_DONE` | ENUM | 09_非线性与线性求解设计.md:1252 | \| `SOLVER_FACTORIZE` \| 切线装配 + 分解 \| `XF_EVT_FACT_DONE` → `SOLVE` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_FACT_DONE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 393 | **D** | `XF_EVT_READY` | ENUM | 09_非线性与线性求解设计.md:1249 | \| `SOLVER_PREDICT` \| 生成预测子 \| `XF_EVT_READY` → `RESIDUAL` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_READY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 394 | **D** | `XF_EVT_REJECT` | ENUM | 09_非线性与线性求解设计.md:1254 | \| `SOLVER_LINESEARCH` \| 臂搜索 \| `XF_EVT_ALPHA` → `UPDATE`；`XF_EVT_REJECT` → `RESIDUAL` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_REJECT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 395 | **D** | `XF_EVT_RESID_DONE` | ENUM | 09_非线性与线性求解设计.md:1250 | \| `SOLVER_RESIDUAL` \| 装配残差 + 计算判据 + 接触状态 \| `XF_EVT_RESID_DONE` → (`CONVERGED` if 收敛 else `FACTORIZE`) \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_RESID_DONE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 396 | **D** | `XF_EVT_RETRY` | ENUM | 09_非线性与线性求解设计.md:1256 | \| `SOLVER_CUTBACK` \| 切割 + 回退基线 \| `XF_EVT_RETRY` → `PREDICT` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_RETRY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 397 | **D** | `XF_EVT_SOLVE` | ENUM | 09_非线性与线性求解设计.md:1248 | \| `SOLVER_INIT` \| 初始化：校验 spec、建场、建模式 \| `XF_EVT_SOLVE` → `PREDICT` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_SOLVE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 398 | **D** | `XF_EVT_SOLVE_DONE` | ENUM | 09_非线性与线性求解设计.md:1253 | \| `SOLVER_SOLVE` \| 线性求解 \| `XF_EVT_SOLVE_DONE` → `LINESEARCH` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_SOLVE_DONE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 399 | **D** | `XF_EVT_UPDATED` | ENUM | 09_非线性与线性求解设计.md:1255 | \| `SOLVER_UPDATE` \| 更新场 + 几何 \| `XF_EVT_UPDATED` → `RESIDUAL` \|<br>〔### 10.1 状态、事件与转移〕 | `rg -w --no-heading -n -e '\bXF_EVT_UPDATED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 400 | **D** | `XF_FLOW_COUPLING_EXPLICIT_LINKS` | ENUM | 11_热传导与流体求解设计.md:594 | **XF 的地位**：`XF_FLOW_COUPLING_EXPLICIT_LINKS` 之外提供<br>〔### 4.5 耦合隐式（可选）〕 | `rg -w --no-heading -n -e '\bXF_FLOW_COUPLING_EXPLICIT_LINKS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 401 | **D** | `XF_FLOW_COUPLING_IMPLICIT` | ENUM | 11_热传导与流体求解设计.md:595 | `XF_FLOW_COUPLING_IMPLICIT`，**用于高精度稳态**（如涡轮、燃烧器定常解）。<br>〔### 4.5 耦合隐式（可选）〕 | `rg -w --no-heading -n -e '\bXF_FLOW_COUPLING_IMPLICIT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 402 | **D** | `XF_FSI_IMPLICIT` | ENUM | 12_耦合与多物理场设计.md:460 | \| **隐式 FSI**（强） \| 双向同时（含附加质量） \| `XF_FSI_IMPLICIT` \| 叶片颤振、气动弹性、活塞 \|<br>〔### 6.1 两类 FSI〕 | `rg -w --no-heading -n -e '\bXF_FSI_IMPLICIT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 403 | **D** | `XF_FSI_PRECOND_MILU` | ENUM | 12_耦合与多物理场设计.md:529 | `ILU(1)` + `AMG`（对压力块），并提供 `XF_FSI_PRECOND_MILU` 等选项。<br>〔### 6.3 附加质量（Added Mass）与稳定性〕 | `rg -w --no-heading -n -e '\bXF_FSI_PRECOND_MILU\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 404 | **D** | `XF_FSI_SEQ` | ENUM | 12_耦合与多物理场设计.md:459 | \| **顺序 FSI**（弱） \| 流体 → 结构（单向或交替） \| `XF_FSI_SEQ` \| 容器晃动、桥梁风致振动（准稳态） \|<br>〔### 6.1 两类 FSI〕 | `rg -w --no-heading -n -e '\bXF_FSI_SEQ\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 405 | **D** | `XF_MATL_CREEP_CENERO_NORTON` | ENUM | 07_材料本构设计.md:604 | \| **Cenero-Norton** \| 同上但含阈值应力 `σ_yc` 与应力依赖的激活能 \| `XF_MATL_CREEP_CENERO_NORTON` \|<br>〔## 7. 蠕变（Bailey-Norton / Cenero-Norton）〕 | `rg -w --no-heading -n -e '\bXF_MATL_CREEP_CENERO_NORTON\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 406 | **D** | `XF_MATL_CREEP_KACHANOV` | ENUM | 07_材料本构设计.md:607 | \| **Kachanov** \| `dε̇/dt = A σ^n / (1 − d)^p`（损伤耦合） \| `XF_MATL_CREEP_KACHANOV` \|<br>〔## 7. 蠕变（Bailey-Norton / Cenero-Norton）〕 | `rg -w --no-heading -n -e '\bXF_MATL_CREEP_KACHANOV\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 407 | **D** | `XF_MATL_CREEP_LARSON_MILLER` | ENUM | 07_材料本构设计.md:606 | \| **Larson-Miller 外推** \| `t_r = 10^(C1(T(C2+log t_r)))` \| `XF_MATL_CREEP_LARSON_MILLER`（仅寿命估计） \|<br>〔## 7. 蠕变（Bailey-Norton / Cenero-Norton）〕 | `rg -w --no-heading -n -e '\bXF_MATL_CREEP_LARSON_MILLER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 408 | **D** | `XF_MATL_CREEP_NORTON_BAILEY` | ENUM | 07_材料本构设计.md:603<br>07_材料本构设计.md:605 | \| **Norton-Bailey** \| `dε^cr/dt = A₀ σ^n + A₁ t σ^m`（3 段串联/并联） \| `XF_MATL_CREEP_NORTON_BAILEY` \|<br>〔## 7. 蠕变（Bailey-Norton / Cenero-Norton）〕 | `rg -w --no-heading -n -e '\bXF_MATL_CREEP_NORTON_BAILEY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 409 | **D** | `XF_MATL_DAMAGE_CHABOCHE` | ENUM | 07_材料本构设计.md:682 | \| **Chaboche 塑性损伤** \| 4 参数（含塑性蠕变交互） \| `XF_MATL_DAMAGE_CHABOCHE` \|<br>〔### 9.1 损伤族〕 | `rg -w --no-heading -n -e '\bXF_MATL_DAMAGE_CHABOCHE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 410 | **D** | `XF_MATL_DAMAGE_FIBER` | ENUM | 07_材料本构设计.md:684 | \| **纤维断裂（单向复合）** \| `D_f`，刚度按 `η` 退化 \| `XF_MATL_DAMAGE_FIBER` \|<br>〔### 9.1 损伤族〕 | `rg -w --no-heading -n -e '\bXF_MATL_DAMAGE_FIBER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 411 | **D** | `XF_MATL_DAMAGE_HASHIN` | ENUM | 07_材料本构设计.md:683 | \| **Hashin 纤维/基体/界面** \| 3 个独立损伤 + 渐进混合 \| `XF_MATL_DAMAGE_HASHIN` \|<br>〔### 9.1 损伤族〕 | `rg -w --no-heading -n -e '\bXF_MATL_DAMAGE_HASHIN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 412 | **D** | `XF_MATL_FLD_BINGHAM` | ENUM | 07_材料本构设计.md:814 | \| **Bingham** \| `τ_y` + 牛顿 \| 2 \| `XF_MATL_FLD_BINGHAM` \|<br>〔## 13. 流体输运本构（L6 流体面）〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLD_BINGHAM\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 413 | **D** | `XF_MATL_FLD_CARREAU` | ENUM | 07_材料本构设计.md:812 | \| **Carreau** \| `μ = μ_∞ + (μ_0−μ_∞)[1+(λγ̇)²]^((n−1)/2)` \| 4 \| `XF_MATL_FLD_CARREAU` \|<br>〔## 13. 流体输运本构（L6 流体面）〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLD_CARREAU\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 414 | **D** | `XF_MATL_FLD_CROSS` | ENUM | 07_材料本构设计.md:815 | \| **Cross 模型** \| 剪切变稀（高分子） \| 4 \| `XF_MATL_FLD_CROSS` \|<br>〔## 13. 流体输运本构（L6 流体面）〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLD_CROSS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 415 | **D** | `XF_MATL_FLD_HB` | ENUM | 07_材料本构设计.md:813 | \| **Herschel-Bulkley** \| `τ_y` + 幂律 \| 4 \| `XF_MATL_FLD_HB` \|<br>〔## 13. 流体输运本构（L6 流体面）〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLD_HB\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 416 | **D** | `XF_MATL_FLD_IDEAL_GAS` | ENUM | 07_材料本构设计.md:817 | \| **可压缩理想气体** \| `p = ρRT/M` \| — \| `XF_MATL_FLD_IDEAL_GAS` \|<br>〔## 13. 流体输运本构（L6 流体面）〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLD_IDEAL_GAS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 417 | **D** | `XF_MATL_FLD_NEWTONIAN` | ENUM | 07_材料本构设计.md:810 | \| **牛顿流体** \| `τ = 2μD`（`D` 为变形率张量） \| `μ(T,p)` \| `XF_MATL_FLD_NEWTONIAN` \|<br>〔## 13. 流体输运本构（L6 流体面）〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLD_NEWTONIAN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 418 | **D** | `XF_MATL_FLD_POWERLAW` | ENUM | 07_材料本构设计.md:811 | \| **幂律（Ostwald-de Waele）** \| `τ = K·2D^n` 或 `K·(2D)^(n−1)·2D` \| `n, K(T)` \| `XF_MATL_FLD_POWERLAW` \|<br>〔## 13. 流体输运本构（L6 流体面）〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLD_POWERLAW\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 419 | **D** | `XF_MATL_FLD_REAL_GAS` | ENUM | 07_材料本构设计.md:818 | \| **真实气体** \| `p = ρZ(T,p)RT/M` \| Z 表/EOS \| `XF_MATL_FLD_REAL_GAS` \|<br>〔## 13. 流体输运本构（L6 流体面）〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLD_REAL_GAS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 420 | **D** | `XF_MATL_FLD_TABLE` | ENUM | 07_材料本构设计.md:816 | \| **广义牛顿（表驱动）** \| `μ(γ̇)` 数据表 \| 表 \| `XF_MATL_FLD_TABLE` \|<br>〔## 13. 流体输运本构（L6 流体面）〕 | `rg -w --no-heading -n -e '\bXF_MATL_FLD_TABLE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 421 | **D** | `XF_MATL_HARD_CALCOMANI` | ENUM | 07_材料本构设计.md:564 | \| T17 \| 循环硬化缺 Rausch 模型 \| 循环应力-应变不符 \| 提供 `XF_MATL_HARD_CALCOMANI`（循环硬化，含动态硬化） \|<br>〔### 5.5 塑性数值陷阱〕 | `rg -w --no-heading -n -e '\bXF_MATL_HARD_CALCOMANI\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 422 | **D** | `XF_MATL_HYPER_ARRUDA_BOYCE` | ENUM | 07_材料本构设计.md:395 | \| Arruda-Boyce \| `Σ C_i/(m_i)(I1^{m_i}−1)` \| 2N \| `XF_MATL_HYPER_ARRUDA_BOYCE` \| 纤维增强橡胶，可压缩性好 \|<br>〔### 4.1 势能函数族〕 | `rg -w --no-heading -n -e '\bXF_MATL_HYPER_ARRUDA_BOYCE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 423 | **D** | `XF_MATL_HYPER_GENT` | ENUM | 07_材料本构设计.md:646 | \| **Gent / Thomas**（橡胶） \| Gent：`W = Σ C_i (λ^i − 1)/i`；Thomas：`W = G₀/2[(J_m−1)/J_m]² + 2G₀(I1−3)` \| `XF_MATL_HYPER_GENT` / `_THOMAS` \|<br>〔## 8. 粘弹性（广义 Maxwell / Prony）〕 | `rg -w --no-heading -n -e '\bXF_MATL_HYPER_GENT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 424 | **D** | `XF_MATL_HYPER_MOONEY_RIVLIN` | ENUM | 07_材料本构设计.md:393 | \| Mooney-Rivlin \| `C10(I1−3) + C01(I2−3) + C11(I1−3)(I2−3)` \| 3 \| `XF_MATL_HYPER_MOONEY_RIVLIN` \| 橡胶工业标准 \|<br>〔### 4.1 势能函数族〕 | `rg -w --no-heading -n -e '\bXF_MATL_HYPER_MOONEY_RIVLIN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 425 | **D** | `XF_MATL_HYPER_NEO_HOOKEAN` | ENUM | 07_材料本构设计.md:392 | \| Neo-Hookean \| `C1(I1−3) + C2(I2−3) + C3(I3−1)` \| 2–3 \| `XF_MATL_HYPER_NEO_HOOKEAN` \| 通用软材料基线 \|<br>〔### 4.1 势能函数族〕 | `rg -w --no-heading -n -e '\bXF_MATL_HYPER_NEO_HOOKEAN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 426 | **D** | `XF_MATL_HYPER_OGDEN` | ENUM | 07_材料本构设计.md:394 | \| Ogden (1–6 阶) \| `Σ C_i/(m_i)(I1^{m_i}+I2^{m_i}−2)` \| 2N \| `XF_MATL_HYPER_OGDEN` \| 高应变率橡胶 \|<br>〔### 4.1 势能函数族〕 | `rg -w --no-heading -n -e '\bXF_MATL_HYPER_OGDEN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 427 | **D** | `XF_MATL_HYPER_STVK` | ENUM | 07_材料本构设计.md:397 | \| St. Venant-Kirchhoff \| `E/2(ε:E:ε)` \| 2 \| `XF_MATL_HYPER_STVK` \| 小应变退化校验（**单元测试专用**） \|<br>〔### 4.1 势能函数族〕 | `rg -w --no-heading -n -e '\bXF_MATL_HYPER_STVK\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 428 | **D** | `XF_MATL_HYPER_YEOH` | ENUM | 07_材料本构设计.md:396 | \| Yeoh \| `Σ C_i0(I1−3)^i` \| 3 \| `XF_MATL_HYPER_YEOH` \| 扭转疲劳寿命预测 \|<br>〔### 4.1 势能函数族〕 | `rg -w --no-heading -n -e '\bXF_MATL_HYPER_YEOH\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 429 | **D** | `XF_MATL_PLAS_BARLAT` | ENUM | 07_材料本构设计.md:463 | \| **Barlat** \| 多个线性化二次准则（L0/L1/L2/L3…） \| `XF_MATL_PLAS_BARLAT*` \| `c̄[6..12]` \|<br>〔### 5.1 屈服准则〕 | `rg -w --no-heading -n -e '\bXF_MATL_PLAS_BARLAT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 430 | **D** | `XF_MATL_PLAS_DP` | ENUM | 07_材料本构设计.md:460 | \| **Drucker-Prager** \| `√J2 + α·I1 − k` \| `XF_MATL_PLAS_DP` \| `α, k` \|<br>〔### 5.1 屈服准则〕 | `rg -w --no-heading -n -e '\bXF_MATL_PLAS_DP\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 431 | **D** | `XF_MATL_PLAS_HILL48` | ENUM | 07_材料本构设计.md:461 | \| **Mises-Hill48** \| `√(F(σ−R)²G(σ−R)²H(σ−R)²) − σ_y` \| `XF_MATL_PLAS_HILL48` \| `σ_y, R[6]` \|<br>〔### 5.1 屈服准则〕 | `rg -w --no-heading -n -e '\bXF_MATL_PLAS_HILL48\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 432 | **D** | `XF_MATL_PLAS_HILL49` | ENUM | 07_材料本构设计.md:462 | \| **Hill49** \| 48 + 法向应力项 `β` \| `XF_MATL_PLAS_HILL49` \| `+β` \|<br>〔### 5.1 屈服准则〕 | `rg -w --no-heading -n -e '\bXF_MATL_PLAS_HILL49\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 433 | **D** | `XF_MATL_THERMAL_LOG_INTERP` | ENUM | 07_材料本构设计.md:799 | 在这个区间误差巨大。XF 提供 `α(T)` 表的**对数插值**选项（`XF_MATL_THERMAL_LOG_INTERP`），<br>〔### 12.2 热软化与温度相关〕 | `rg -w --no-heading -n -e '\bXF_MATL_THERMAL_LOG_INTERP\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 434 | **D** | `XF_MATL_UMAT_BRIDGE` | ENUM | 07_材料本构设计.md:977 | 提供 `XF_MATL_UMAT_BRIDGE`：把 XF 上下文适配到 Abaqus UMAT 签名<br>〔### 16.4 UMAT 兼容入口〕 | `rg -w --no-heading -n -e '\bXF_MATL_UMAT_BRIDGE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 435 | **D** | `XF_MATL_VISCOELASTIC_BERGMAN` | ENUM | 07_材料本构设计.md:647 | \| **Bergman（热塑性）** \| Schapery + 温度相关函数 \| `XF_MATL_VISCOELASTIC_BERGMAN` \|<br>〔## 8. 粘弹性（广义 Maxwell / Prony）〕 | `rg -w --no-heading -n -e '\bXF_MATL_VISCOELASTIC_BERGMAN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 436 | **D** | `XF_MATL_VISCOELASTIC_PRONY` | ENUM | 07_材料本构设计.md:643 | \| **广义 Maxwell（Prony）** \| `G(t) = G_∞ + Σ Gᵢ exp(−t/τᵢ)` \| `XF_MATL_VISCOELASTIC_PRONY` \|<br>〔## 8. 粘弹性（广义 Maxwell / Prony）〕 | `rg -w --no-heading -n -e '\bXF_MATL_VISCOELASTIC_PRONY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 437 | **D** | `XF_MATL_VISCOELASTIC_SCHAPERY` | ENUM | 07_材料本构设计.md:645 | \| **Schapery** \| `s_{ij} = g₀(t)ε_{ij} + ∫ h(t−τ)[2g₁ε + g₂ε:ε]dτ` \| `XF_MATL_VISCOELASTIC_SCHAPERY` \|<br>〔## 8. 粘弹性（广义 Maxwell / Prony）〕 | `rg -w --no-heading -n -e '\bXF_MATL_VISCOELASTIC_SCHAPERY\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 438 | **D** | `XF_MATL_VISCO_NORTON` | ENUM | 07_材料本构设计.md:577 | \| **Norton** \| `dε^p = A σ^n exp(−Q/RT)`（幂律蠕变见 §7） \| `XF_MATL_VISCO_NORTON` \|<br>〔## 6. 粘塑性（Perzyna / Norton）〕 | `rg -w --no-heading -n -e '\bXF_MATL_VISCO_NORTON\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 439 | **D** | `XF_MATL_VISCO_PERZYNA` | ENUM | 07_材料本构设计.md:576 | \| **Perzyna** \| `dε^p = γ ⟨f/σ_y⟩^m ∂f/∂σ` \| `XF_MATL_VISCO_PERZYNA` \|<br>〔## 6. 粘塑性（Perzyna / Norton）〕 | `rg -w --no-heading -n -e '\bXF_MATL_VISCO_PERZYNA\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 440 | **D** | `XF_MATL_VISCO_PERZYNA_T` | ENUM | 07_材料本构设计.md:578 | \| **含温度的 Perzyna** \| `γ(T) = γ0 exp(−Q/RT)` \| `XF_MATL_VISCO_PERZYNA_T` \|<br>〔## 6. 粘塑性（Perzyna / Norton）〕 | `rg -w --no-heading -n -e '\bXF_MATL_VISCO_PERZYNA_T\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 441 | **D** | `XF_MULTIPHASE_AEM` | ENUM | 11_热传导与流体求解设计.md:803 | \| **任意欧拉（AEM）** \| 有限元框架内的多相（ Hughes 形式） \| `XF_MULTIPHASE_AEM` \| 单网格（**单元**混合） \| 通用 \| 需要专门的稳定性理论 \|<br>〔## 8. 多相流〕 | `rg -w --no-heading -n -e '\bXF_MULTIPHASE_AEM\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 442 | **D** | `XF_MULTIPHASE_DEM` | ENUM | 11_热传导与流体求解设计.md:802 | \| **DEM** \| 纯颗粒（软/硬球） \| `XF_MULTIPHASE_DEM` \| — \| 颗粒床、料仓 \| 粒子数巨大 \|<br>〔## 8. 多相流〕 | `rg -w --no-heading -n -e '\bXF_MULTIPHASE_DEM\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 443 | **D** | `XF_MULTIPHASE_DPM` | ENUM | 11_热传导与流体求解设计.md:801 | \| **DPM**（欧拉-拉格朗日） \| 离散相用粒子追踪，连续相在欧拉网格 \| `XF_MULTIPHASE_DPM` \| 单网格 + 粒子 \| 颗粒、液滴、喷雾 \| 稀相假设 \|<br>〔## 8. 多相流〕 | `rg -w --no-heading -n -e '\bXF_MULTIPHASE_DPM\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 444 | **D** | `XF_MULTIPHASE_EULER` | ENUM | 11_热传导与流体求解设计.md:799 | \| **Euler 多相** \| 每相独立 `u, p, α`，相间耦合源 \| `XF_MULTIPHASE_EULER` \| 单网格 \| 汽-液、颗粒流 \| 网格极多（`N_phases²`） \|<br>〔## 8. 多相流〕 | `rg -w --no-heading -n -e '\bXF_MULTIPHASE_EULER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 445 | **D** | `XF_MULTIPHASE_VOF` | ENUM | 11_热传导与流体求解设计.md:798 | \| **VOF** \| 混合物模型：`α` 为体积分数输运 \| `XF_MULTIPHASE_VOF` \| 单网格 \| 自由面、晃动 \| 无相间相对速度 \|<br>〔## 8. 多相流〕 | `rg -w --no-heading -n -e '\bXF_MULTIPHASE_VOF\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 446 | **D** | `XF_MULTIPHASE_VOF_ALE` | ENUM | 11_热传导与流体求解设计.md:800 | \| **ALE / VOF for ALE** \| 带网格移动 \| `XF_MULTIPHASE_VOF_ALE` \| 动网格 \| 自由面 + 动边界 \| 同 VOF \|<br>〔## 8. 多相流〕 | `rg -w --no-heading -n -e '\bXF_MULTIPHASE_VOF_ALE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 447 | **D** | `XF_RAD_ENCLOSURE` | ENUM | 11_热传导与流体求解设计.md:220 | \| 黑体腔 \| 多个内表面互相辐射，求解辐射网络 \| `XF_RAD_ENCLOSURE` \|<br>〔### 2.6 辐射〕 | `rg -w --no-heading -n -e '\bXF_RAD_ENCLOSURE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 448 | **D** | `XF_RAD_PARTICIPATING` | ENUM | 11_热传导与流体求解设计.md:221 | \| 参与介质 \| 体积辐射（`κ = 4πn'`） \| `XF_RAD_PARTICIPATING` \|<br>〔### 2.6 辐射〕 | `rg -w --no-heading -n -e '\bXF_RAD_PARTICIPATING\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 449 | **D** | `XF_RESTART_CONT` | ENUM | 09_非线性与线性求解设计.md:199 | \| `XF_RESTART_CONT` \| 步末停在**末构型**，下一步从该构型起 \| 默认 \| `spec.restart = 0` \|<br>〔### 2.4 步重启（step restart）的三种形态〕 | `rg -w --no-heading -n -e '\bXF_RESTART_CONT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 450 | **D** | `XF_RESTART_END` | ENUM | 09_非线性与线性求解设计.md:198 | \| `XF_RESTART_END` \| 步末回到**初始构型**，保留状态变量 \| 预紧（prestress）步 \| `spec.restart = 1` \|<br>〔### 2.4 步重启（step restart）的三种形态〕 | `rg -w --no-heading -n -e '\bXF_RESTART_END\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 451 | **D** | `XF_RESTART_INC` | ENUM | 09_非线性与线性求解设计.md:200 | \| `XF_RESTART_INC` \| 从步内第 `n` 增量恢复（检查点） \| 交互/长作业 \| `XfStep_Restart(step, inc)` \|<br>〔### 2.4 步重启（step restart）的三种形态〕 | `rg -w --no-heading -n -e '\bXF_RESTART_INC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 452 | **D** | `XF_SOURCE_BODY_FORCE` | ENUM | 11_热传导与流体求解设计.md:929 | \| 体积力 \| `S_u = f(x,t)` \| `XF_SOURCE_BODY_FORCE` \|<br>〔## 11. 源项与自定义源〕 | `rg -w --no-heading -n -e '\bXF_SOURCE_BODY_FORCE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 453 | **D** | `XF_SOURCE_HEAT` | ENUM | 11_热传导与流体求解设计.md:931 | \| 能量源（发热） \| `q''' (x,t)` \| `XF_SOURCE_HEAT` \|<br>〔## 11. 源项与自定义源〕 | `rg -w --no-heading -n -e '\bXF_SOURCE_HEAT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 454 | **D** | `XF_SOURCE_MASS` | ENUM | 11_热传导与流体求解设计.md:930 | \| 质量源（汇/源） \| `ṁ''' (x,t)` \| `XF_SOURCE_MASS` \|<br>〔## 11. 源项与自定义源〕 | `rg -w --no-heading -n -e '\bXF_SOURCE_MASS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 455 | **D** | `XF_SOURCE_RADIATION` | ENUM | 11_热传导与流体求解设计.md:933 | \| 辐射源 \| 由 §2.6 的辐射网络计算 \| `XF_SOURCE_RADIATION` \|<br>〔## 11. 源项与自定义源〕 | `rg -w --no-heading -n -e '\bXF_SOURCE_RADIATION\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 456 | **D** | `XF_SOURCE_SPECIES` | ENUM | 11_热传导与流体求解设计.md:932 | \| 组分源（反应/注入） \| `S_i (x,t)` \| `XF_SOURCE_SPECIES` \|<br>〔## 11. 源项与自定义源〕 | `rg -w --no-heading -n -e '\bXF_SOURCE_SPECIES\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 457 | **D** | `XF_SOURCE_USER` | ENUM | 11_热传导与流体求解设计.md:934 | \| **用户自定义** \| vtable 回调 \| `XF_SOURCE_USER` \|<br>〔## 11. 源项与自定义源〕 | `rg -w --no-heading -n -e '\bXF_SOURCE_USER\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 458 | **D** | `XF_STEP_REJECTED` | ENUM | 07_材料本构设计.md:888 | 不是「内核没能把活干完」。XF 的做法是 `XF_DIAG_ERROR` + 分析步标记 `XF_STEP_REJECTED`，<br>〔### 14.4 校验的工程形式〕 | `rg -w --no-heading -n -e '\bXF_STEP_REJECTED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 459 | **D** | `XF_TANGENT_UNSPECIFIED` | ENUM | 09_非线性与线性求解设计.md:238 | \| `K_material` \| 本构一致切线（隐式算法）/ 不一致切线（`XF_TANGENT_UNSPECIFIED`） \| L6 \| 不一致切线每步只算一次但需更多迭代 \|<br>〔### 3.2 切线刚度〕 | `rg -w --no-heading -n -e '\bXF_TANGENT_UNSPECIFIED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 460 | **D** | `XF_THERMAL_CONTACT_CONVECTION` | ENUM | 11_热传导与流体求解设计.md:171 | \| **热接触对流** \| `XF_THERMAL_CONTACT_CONVECTION` \| `q = h·(T_a − T_b)` \|<br>〔### 2.4 热接触热阻〕 | `rg -w --no-heading -n -e '\bXF_THERMAL_CONTACT_CONVECTION\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 461 | **D** | `XF_THERMAL_CONTACT_PAIRED` | ENUM | 11_热传导与流体求解设计.md:172 | \| **热接触 + 力学接触** \| `XF_THERMAL_CONTACT_PAIRED` \| 与力学接触对同步 \|<br>〔### 2.4 热接触热阻〕 | `rg -w --no-heading -n -e '\bXF_THERMAL_CONTACT_PAIRED\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 462 | **D** | `XF_THERMAL_CONTACT_PERFECT` | ENUM | 11_热传导与流体求解设计.md:169 | \| **理想接触** \| `XF_THERMAL_CONTACT_PERFECT` \| `T_a = T_b`（`R_c = 0`）——**XF 默认** \|<br>〔### 2.4 热接触热阻〕 | `rg -w --no-heading -n -e '\bXF_THERMAL_CONTACT_PERFECT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 463 | **D** | `XF_THERMAL_CONTACT_RESISTANCE` | ENUM | 11_热传导与流体求解设计.md:170 | \| **有限热阻** \| `XF_THERMAL_CONTACT_RESISTANCE` \| `R_c` 用户给或由 `k_c` 推 \|<br>〔### 2.4 热接触热阻〕 | `rg -w --no-heading -n -e '\bXF_THERMAL_CONTACT_RESISTANCE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 464 | **D** | `XF_THERMAL_INTEG_CRANK_NICOLSON` | ENUM | 11_热传导与流体求解设计.md:127 | XF 的处置：`XF_THERMAL_INTEG_CRANK_NICOLSON` 存在但需要显式开启，<br>〔### 2.2 时间积分格式对比〕 | `rg -w --no-heading -n -e '\bXF_THERMAL_INTEG_CRANK_NICOLSON\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 465 | **D** | `XF_TS_CONTACT_HEAT` | ENUM | 12_耦合与多物理场设计.md:397 | \| **结构 → 热** \| 接触功作为热源 \| `XF_TS_CONTACT_HEAT` \| ✔ 可选（默认开） \|<br>〔### 5.1 三个耦合方向〕 | `rg -w --no-heading -n -e '\bXF_TS_CONTACT_HEAT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 466 | **D** | `XF_TS_FRICTION_HEAT` | ENUM | 12_耦合与多物理场设计.md:398 | \| **结构 → 热** \| 摩擦功作为热源 \| `XF_TS_FRICTION_HEAT` \| ✔ 可选（默认开） \|<br>〔### 5.1 三个耦合方向〕 | `rg -w --no-heading -n -e '\bXF_TS_FRICTION_HEAT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 467 | **D** | `XF_TS_PLANTIC_HEAT` | ENUM | 12_耦合与多物理场设计.md:396 | \| **结构 → 热** \| 塑性耗散作为热源 `q''' = σ:ε̇^p` \| `XF_TS_PLANTIC_HEAT` \| ✔ 可选（默认开） \|<br>〔### 5.1 三个耦合方向〕 | `rg -w --no-heading -n -e '\bXF_TS_PLANTIC_HEAT\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 468 | **D** | `XF_TS_THERMAL_STRAIN` | ENUM | 12_耦合与多物理场设计.md:395 | \| **热 → 结构** \| `T` 场作为热应变加载 \| `XF_TS_THERMAL_STRAIN` \| ✔ **总是** \|<br>〔### 5.1 三个耦合方向〕 | `rg -w --no-heading -n -e '\bXF_TS_THERMAL_STRAIN\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 469 | **D** | `XF_TURB_DES` | ENUM | 11_热传导与流体求解设计.md:666 | \| **混合 RANS/LES** \| **DES** \| `XF_TURB_DES` \| 2 \| 分离流（工程默认） \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_DES\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 470 | **D** | `XF_TURB_GE` | ENUM | 11_热传导与流体求解设计.md:660 | \| **RANS** \| 广义 `k`-ε（`G` 交叉扩散） \| `XF_TURB_GE` \| 3 \| 高剪切 \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_GE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 471 | **D** | `XF_TURB_IDDES` | ENUM | 11_热传导与流体求解设计.md:667 | \| **混合 RANS/LES** \| **IDDES** \| `XF_TURB_IDDES` \| 2 \| 复杂几何（工程默认） \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_IDDES\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 472 | **D** | `XF_TURB_KE_RNG` | ENUM | 11_热传导与流体求解设计.md:656 | \| **RANS** \| `k`-ε RNG / realizable \| `XF_TURB_KE_RNG` \| 2 \| 强曲率 \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_KE_RNG\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 473 | **D** | `XF_TURB_KE_STD` | ENUM | 11_热传导与流体求解设计.md:655 | \| **RANS** \| `k`-ε 标准 \| `XF_TURB_KE_STD` \| 2 \| 自由剪切 \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_KE_STD\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 474 | **D** | `XF_TURB_KW_STD` | ENUM | 11_热传导与流体求解设计.md:657 | \| **RANS** \| `k`-ω 标准 \| `XF_TURB_KW_STD` \| 2 \| 近壁流 \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_KW_STD\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 475 | **D** | `XF_TURB_LES_DK` | ENUM | 11_热传导与流体求解设计.md:664 | \| **LES** \| **动态-kinematic（DK）** \| `XF_TURB_LES_DK` \| 1 \| **XF 默认**（更稳） \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_LES_DK\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 476 | **D** | `XF_TURB_LES_DYNAMIC` | ENUM | 11_热传导与流体求解设计.md:663 | \| **LES** \| **动态 Smagorinsky（DSM）** \| `XF_TURB_LES_DYNAMIC` \| 1（局部涡黏） \| 标量不变（CLI） \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_LES_DYNAMIC\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 477 | **D** | `XF_TURB_LES_FSM` | ENUM | 11_热传导与流体求解设计.md:665 | \| **LES** \| **局部强迫松弛（FSM）** \| `XF_TURB_LES_FSM` \| — \| 抗数值耗散 \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_LES_FSM\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 478 | **D** | `XF_TURB_LES_SMAG` | ENUM | 11_热传导与流体求解设计.md:661 | \| **LES** \| Smagorinsky \| `XF_TURB_LES_SMAG` \| — \| 需细网格 \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_LES_SMAG\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 479 | **D** | `XF_TURB_LES_WALE` | ENUM | 11_热传导与流体求解设计.md:662 | \| **LES** \| **WALE（Wall-Aware）** \| `XF_TURB_LES_WALE` \| — \| **XF 默认 LES**（壁面模型） \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_LES_WALE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 480 | **D** | `XF_TURB_RSM` | ENUM | 11_热传导与流体求解设计.md:659 | \| **RANS** \| 雷诺应力（线性/二次） \| `XF_TURB_RSM` \| 6（或 7） \| 强各向异性（旋转、弯曲） \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_RSM\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 481 | **D** | `XF_TURB_SA` | ENUM | 11_热传导与流体求解设计.md:654 | \| **RANS** \| Spalart–Allmaras \| `XF_TURB_SA` \| 1 \| 航空外部流（最省） \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_SA\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 482 | **D** | `XF_TURB_WMLES` | ENUM | 11_热传导与流体求解设计.md:668 | \| **混合 RANS/LES** \| **WMLES**（壁面模型化 LES） \| `XF_TURB_WMLES` \| 2 \| 近壁分离（XF 差异化候选） \|<br>〔### 6.1 全谱〕 | `rg -w --no-heading -n -e '\bXF_TURB_WMLES\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 483 | **D** | `XF_T_ASSERT_TRUE` | ENUM | 16_测试与验证方法学.md:94 | \| `XF_T_ASSERT_TRUE(cond, why)` \| 纯谓词 \| 唯一允许的布尔断言形态；**空断言被 `L008` 判红** \|<br>〔### 3.1 Assert：断言族与容差语义〕 | `rg -w --no-heading -n -e '\bXF_T_ASSERT_TRUE\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 484 | **D** | `XF_XFER_RADIATION` | ENUM | 12_耦合与多物理场设计.md:671 | \| 辐射场 → 表面 \| 辐射 → 热 \| 面力 \| `XF_XFER_RADIATION` \|<br>〔## 8. 多物理场载荷传递〕 | `rg -w --no-heading -n -e '\bXF_XFER_RADIATION\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 485 | **D** | `XfCvGeom` | TYPE | 11_热传导与流体求解设计.md:960<br>11_热传导与流体求解设计.md:975 | typedef struct XfCvGeom {<br>〔### 12.1 控制体（CV）的存储：SoA，`XfField` 承载〕 | `rg -w --no-heading -n -e '\bXfCvGeom\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 486 | **D** | `XfDerived_Spec` | FUNC | 15_后处理与结果模型设计.md:63 | XF 的契约：`XfDerived_Spec` 必须携带 `interpMode`（积分点/节点/单元）、<br>〔### 2.3 派生量的口径必须显式〕 | `rg -w --no-heading -n -e '\bXfDerived_Spec\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 487 | **D** | `XfElemB` | TYPE | 06_有限元离散与装配设计.md:692 | typedef struct XfElemB {<br>〔### 9.2 vtable 定义〕 | `rg -w --no-heading -n -e '\bXfElemB\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 488 | **D** | `XfForm_RigidDomain` | FUNC | 08_接触与约束设计.md:94 | XF 的对策：`XfForm_RigidDomain` 允许 `keepStrainOutput = 1`<br>〔### 2.2 为什么把「刚体域」单列而不是当成 RBE 的特例〕 | `rg -w --no-heading -n -e '\bXfForm_RigidDomain\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 489 | **D** | `XfIntv` | TYPE | 03_数学与数值内核设计.md:78 | \| `XfIntv` \| 32 \| 8 \| `double lo,hi` \| 一维区间（容差域/参数域） \|<br>〔### 2.1 POD 值类型表〕 | `rg -w --no-heading -n -e '\bXfIntv\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 490 | **D** | `XfLoadRamp` | TYPE | 09_非线性与线性求解设计.md:97 | ### 2.2 步的载荷模型：`XfLoadRamp`<br>〔### 2.2 步的载荷模型：`XfLoadRamp`〕 | `rg -w --no-heading -n -e '\bXfLoadRamp\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 491 | **D** | `XfMat4` | TYPE | 03_数学与数值内核设计.md:77 | \| `XfMat4` \| 128 \| 16 \| `double m[4][4]` 行主序 \| 齐次变换（刚体运动） \|<br>〔### 2.1 POD 值类型表〕 | `rg -w --no-heading -n -e '\bXfMat4\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 492 | **D** | `XfMath_ConditionNum1` | FUNC | 03_数学与数值内核设计.md:748 | \| 条件数 \| `κ(A) = ‖A‖ · ‖A⁻¹‖` \| `XfMath_ConditionNum1`（1-范数，`O(n³)`，仅小矩阵） \|<br>〔### 13.1 条件数与误差界〕 | `rg -w --no-heading -n -e '\bXfMath_ConditionNum1\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 493 | **D** | `XfMath_Gamma` | FUNC | 03_数学与数值内核设计.md:751 | \| γ_k \| `γ_k = kε/(1 − kε)` \| `XfMath_Gamma(k)` 常量函数（用于误差传播推导） \|<br>〔### 13.1 条件数与误差界〕 | `rg -w --no-heading -n -e '\bXfMath_Gamma\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 494 | **D** | `XfMatlEnergyReport` | TYPE | 07_材料本构设计.md:876 | typedef struct XfMatlEnergyReport {<br>〔### 14.4 校验的工程形式〕 | `rg -w --no-heading -n -e '\bXfMatlEnergyReport\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 495 | **D** | `XfMesh_AskNodeCoordsAoS` | FUNC | 05_网格与离散化设计.md:145 | （`XfMesh_AskNodeCoordsAoS`，在热路径外调用一次）。<br>〔### 2.3 为什么 SoA 而不是 AoS（量化）〕 | `rg -w --no-heading -n -e '\bXfMesh_AskNodeCoordsAoS\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 496 | **D** | `XfMesh_Transform` | FUNC | 05_网格与离散化设计.md:786 | ⚠ **变换后必做清单**（XF 的 `XfMesh_Transform` 后置不变量）：<br>〔### 10.1 一般变换〕 | `rg -w --no-heading -n -e '\bXfMesh_Transform\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 497 | **D** | `XfMpc_AskReaction` | FUNC | 08_接触与约束设计.md:232 | XfStatus XfMpc_AskReaction(XfMpcSet* mpc, const double* u, double* lambda);<br>〔### 3.6 静力凝聚下的约束反力回代〕 | `rg -w --no-heading -n -e '\bXfMpc_AskReaction\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 498 | **D** | `XfRegistry` | TYPE | 07_材料本构设计.md:971 | **XF 的裁决**：注册表由 `L10 Component` 层的 `XfRegistry` 拥有，<br>〔### 16.3 注册表线程安全〕 | `rg -w --no-heading -n -e '\bXfRegistry\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 499 | **D** | `XfSolver_Run` | FUNC | 12_耦合与多物理场设计.md:946 |               │  XfSolver_Run(job)                           │<br>〔## 12. 耦合求解流程图〕 | `rg -w --no-heading -n -e '\bXfSolver_Run\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 500 | **D** | `XfSourceUser` | TYPE | 11_热传导与流体求解设计.md:944 | **用户源项的表达**：`XfSourceUser` 提供一个 vtable，<br>〔## 11. 源项与自定义源〕 | `rg -w --no-heading -n -e '\bXfSourceUser\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 501 | **D** | `XfTensor_EigenSpectral33` | FUNC | 03_数学与数值内核设计.md:314 | \| `XfTensor_EigenSpectral33` \| 见 §6 \| 主值分解 \|<br>〔### 5.3 张量算子族〕 | `rg -w --no-heading -n -e '\bXfTensor_EigenSpectral33\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 502 | **D** | `XfVec3x4` | TYPE | 03_数学与数值内核设计.md:86 | 需要 SIMD 对齐时用 `XfVec3x4`（4 个连续 vec3，人工补 8 字节）——**在批量层补齐，不在元素层补齐**。<br>〔### 2.1 POD 值类型表〕 | `rg -w --no-heading -n -e '\bXfVec3x4\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 503 | **D** | `XfVec4` | TYPE | 03_数学与数值内核设计.md:72 | \| `XfVec4` \| 32 \| 32 \| `double v[4]` \| 四维齐次坐标（投影/透视变换） \|<br>〔### 2.1 POD 值类型表〕 | `rg -w --no-heading -n -e '\bXfVec4\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 504 | **D** | `confidenceKnown` | FIELD | 14_疲劳与寿命设计.md:247 | \| 6 \| `confidencePct == 0` ⇒ 置 `confidenceKnown = 0`，报告中标注"置信水平未知" \| 警告 \|<br>〔### 3.5 S-N 数据卡格式（XF 的定义）〕 | `rg -w --no-heading -n -e '\bconfidenceKnown\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 505 | **D** | `dHdlam` | FIELD | 07_材料本构设计.md:978 | （`props[64]` + `statev[64]` + `dHdlam`）。**明确标注为兼容层而非主路径**：<br>〔### 16.4 UMAT 兼容入口〕 | `rg -w --no-heading -n -e '\bdHdlam\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 506 | **D** | `dSigma` | FIELD | 10_瞬态与显式动力学设计.md:819 | **为什么 `dSigma` 不写进场向量**：`Field.h` 文件头已给出决定性论据——<br>〔### 10.2 单步热路径的融合〕 | `rg -w --no-heading -n -e '\bdSigma\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 507 | **D** | `dtSearchSteps` | FIELD | 10_瞬态与显式动力学设计.md:321 | 只在报告中记录 `dtSearchSteps` 与最终 `dt`。<br>〔### 4.4 子循环与时间步搜索〕 | `rg -w --no-heading -n -e '\bdtSearchSteps\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 508 | **D** | `dtUsed` | FIELD | 10_瞬态与显式动力学设计.md:306 | dtUsed = dtStable · safetyFactor · dtUserScale<br>〔### 4.3 时间步安全系数策略〕 | `rg -w --no-heading -n -e '\bdtUsed\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 509 | **D** | `dtUserScale` | FIELD | 10_瞬态与显式动力学设计.md:312<br>10_瞬态与显式动力学设计.md:1010 | \| `dtUserScale` \| 1.0 \| 用户可下调（例如接触很刚时），**不提供上调入口**（`§1.3`） \|<br>〔### 4.3 时间步安全系数策略〕 | `rg -w --no-heading -n -e '\bdtUserScale\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 510 | **D** | `edgeElemPtr` | FIELD | 05_网格与离散化设计.md:108 | \| 边 \| `edgeElemPtr` + `edgeElem` \| CSR \| 4×(E_e + Σcnt) \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\bedgeElemPtr\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 511 | **D** | `edgeNode` | FIELD | 05_网格与离散化设计.md:107 | \| 边 \| `edgeNode` \| `int32_t[2E_e]` \| 8 \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\bedgeNode\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 512 | **D** | `elemDomainId` | FIELD | 05_网格与离散化设计.md:98 | \| 单元 \| `elemDomainId` \| `int32_t[E]` \| 4 \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\belemDomainId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 513 | **D** | `elemMaterialId` | FIELD | 05_网格与离散化设计.md:95 | \| 单元 \| `elemMaterialId` \| `int32_t[E]` \| 4 \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\belemMaterialId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 514 | **D** | `elemNodePtr` | FIELD | 05_网格与离散化设计.md:100 | \| 连接 \| `elemNodePtr` \| `int64_t[E+1]` \| 8 \| 8 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\belemNodePtr\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 515 | **D** | `elemSectionId` | FIELD | 05_网格与离散化设计.md:96 | \| 单元 \| `elemSectionId` \| `int32_t[E]` \| 4 \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\belemSectionId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 516 | **D** | `energyBalanceMaxError` | FIELD | 10_瞬态与显式动力学设计.md:946 | 2. **步末**必须给出 `energyBalanceMaxError`（总不守恒量的最大值及其步号）；<br>〔### 12.4 XF 的强制输出纪律〕 | `rg -w --no-heading -n -e '\benergyBalanceMaxError\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 517 | **D** | `energyRelease` | FIELD | 07_材料本构设计.md:705 | 2. **带能量核算**：删除时把该单元的 `W` 记入 `XfConvergeFault.energyRelease`，<br>〔### 9.2 单元删除准则（XF 的损伤落地方式）〕 | `rg -w --no-heading -n -e '\benergyRelease\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 518 | **D** | `envFactor` | FIELD | 14_疲劳与寿命设计.md:956 | \| 2 \| FPM 的**专有加速因子**作为**数据卡输入**（`envFactor` / `timeAccelFactor`），由用户提供并声明来源 \| 不复制专有算法，但**兼容其工作流** \|<br>〔### 11.2 时间加速公式〕 | `rg -w --no-heading -n -e '\benvFactor\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 519 | **D** | `errorEstimate` | FIELD | 16_测试与验证方法学.md:341 | \| 后验估计 \| 非线性层在每个增量步用 `residRelative` 与残差型不等式给位移增量的**后验误差上界**，写入 `XfConvergeFault.errorEstimate`（字段待 09 篇 §7 冻结） \|<br>〔### 4.6 求解器残差与误差的可控性〕 | `rg -w --no-heading -n -e '\berrorEstimate\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 520 | **D** | `fFriction` | FIELD | 08_接触与约束设计.md:1112 | \| `fFriction` \| `f_t` \| GP 场（3 分量） \|<br>〔### 14.1 接触力的输出契约〕 | `rg -w --no-heading -n -e '\bfFriction\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 521 | **D** | `fNormal` | FIELD | 08_接触与约束设计.md:1111 | \| `fNormal` \| `f_n·n` \| GP 场（3 分量） \|<br>〔### 14.1 接触力的输出契约〕 | `rg -w --no-heading -n -e '\bfNormal\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 522 | **D** | `faceElemCount` | FIELD | 05_网格与离散化设计.md:104 | \| 面 \| `faceElemCount` \| `uint8_t[F]` \| 1 \| 1 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\bfaceElemCount\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 523 | **D** | `faceElemIdx` | FIELD | 05_网格与离散化设计.md:82<br>05_网格与离散化设计.md:105 | ⚠ `faceElemIdx` 用**定宽 2**而非 CSR 变体：非流形面（>2 个单元）是**错误而非常态**，<br>〔### 2.1 四张表 + 两张邻接表（全貌）〕 | `rg -w --no-heading -n -e '\bfaceElemIdx\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 524 | **D** | `faceNode` | FIELD | 05_网格与离散化设计.md:103 | \| 面 \| `faceNode` \| `int32_t[8F]` \| **32** \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\bfaceNode\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 525 | **D** | `faceNodeCount` | FIELD | 05_网格与离散化设计.md:102 | \| 面 \| `faceNodeCount` \| `uint8_t[F]` \| 1 \| 1 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\bfaceNodeCount\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 526 | **D** | `faceNormal` | FIELD | 05_网格与离散化设计.md:106 | \| 面 \| `faceNormal`（缓存，仅边界面与后处理用） \| `float[3F]` \| 12 \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\bfaceNormal\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 527 | **D** | `gainRatio` | FIELD | 13_优化与参数辨识设计.md:776 | gainRatio = (实际下降) / (二次模型预测下降)<br>〔### 10.2 最小二乘族〕 | `rg -w --no-heading -n -e '\bgainRatio\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 528 | **D** | `keepStrainOutput` | FIELD | 08_接触与约束设计.md:94 | XF 的对策：`XfForm_RigidDomain` 允许 `keepStrainOutput = 1`<br>〔### 2.2 为什么把「刚体域」单列而不是当成 RBE 的特例〕 | `rg -w --no-heading -n -e '\bkeepStrainOutput\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 529 | **D** | `nBlocks` | FIELD | 06_有限元离散与装配设计.md:381 | ✅ 批量布局：B_pack[6][6][nBlocks]，其中 nBlocks = 3n_e / AVX_width<br>〔### 5.2 批量布局（B 矩阵的 SoA）〕 | `rg -w --no-heading -n -e '\bnBlocks\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 530 | **D** | `nFaces` | FIELD | 01_工程与代码规范.md:204 | \| 局部变量 \| 小驼峰；循环变量在最小作用域声明 \| `nFaces`、`tolLocal` \|<br>〔## 4. 命名规范〕 | `rg -w --no-heading -n -e '\bnFaces\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 531 | **D** | `nodeFlags` | FIELD | 05_网格与离散化设计.md:91 | \| 节点 \| `nodeFlags` \| `uint32_t[N]` \| 4 \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\bnodeFlags\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 532 | **D** | `nodeLocalIdx` | FIELD | 05_网格与离散化设计.md:93 | \| 节点 \| `nodeLocalIdx`（域内局部号） \| `int32_t[N]` \| 4 \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\bnodeLocalIdx\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 533 | **D** | `nodeRegionId` | FIELD | 05_网格与离散化设计.md:92 | \| 节点 \| `nodeRegionId` \| `int32_t[N]` \| 4 \| 4 \|<br>〔### 2.2 SoA 字段表与字节数（HEX8 基准）〕 | `rg -w --no-heading -n -e '\bnodeRegionId\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 534 | **D** | `pathDependentFatigue` | FIELD | 14_疲劳与寿命设计.md:530 | \| **Xu 准则** \| 用**应力路径的旋转角度**修正临界平面判据 \| 中–高 \| 提供（`pathDependentFatigue = XU`） \|<br>〔### 6.5 路径相关疲劳（Xu 准则）〕 | `rg -w --no-heading -n -e '\bpathDependentFatigue\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 535 | **D** | `preflightMask` | FIELD | 10_瞬态与显式动力学设计.md:1004 | 有经验的用户，故提供 `preflightMask` 位掩码逐项选择。<br>〔### 13.2 显式分析的建模准备清单（XF 的输入校验）〕 | `rg -w --no-heading -n -e '\bpreflightMask\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 536 | **D** | `reuseCouplingTangent` | FIELD | 12_耦合与多物理场设计.md:446 | **如果用户关掉了耦合块的更新**（`reuseCouplingTangent`），<br>〔### 5.3 单体块热-结构的耦合块（线性情形）〕 | `rg -w --no-heading -n -e '\breuseCouplingTangent\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 537 | **D** | `searchRadius` | FIELD | 08_接触与约束设计.md:490 | \| `searchRadius` \| `10 × tol_gap` \| 第一级包围盒膨胀 \|<br>〔### 6.2 候选对的生成（三级剪枝）〕 | `rg -w --no-heading -n -e '\bsearchRadius\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 538 | **D** | `sepDist` | FIELD | 08_接触与约束设计.md:1114 | \| `sepDist` \| `∫ ġ_n⁺ dt`（分离距离积分） \| GP 场 \|<br>〔### 14.1 接触力的输出契约〕 | `rg -w --no-heading -n -e '\bsepDist\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 539 | **D** | `sinkCtx` | FIELD | 09_非线性与线性求解设计.md:190 |     void*       sinkCtx;      /**< 回调上下文，回调期有效 */<br>〔### 2.3 步类型与几何非线性〕 | `rg -w --no-heading -n -e '\bsinkCtx\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 名字在公共面**存在**（include/XF/Core/Diag.h 的 `sink` 同族），但正本挂在 `XfStepSpec` 上 ⇒ 归属错 |
| 540 | **D** | `slipDist` | FIELD | 08_接触与约束设计.md:1113 | \| `slipDist` \| `∫\\|v_t\\| dt` \| GP 场 \|<br>〔### 14.1 接触力的输出契约〕 | `rg -w --no-heading -n -e '\bslipDist\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 541 | **D** | `testPresets` | FIELD | 24_安全与健壮性设计.md:163 | \| 7 \| **`enable_testing()` 缺失** \| 配置成功、构建成功、`ctest` 报 **`No tests were found!!!`** 而**不失败** \| 顶层显式调用并注释说明；`testPresets` 设 `noTestsAction: "error"` \|<br>〔### 8.2 XF 自己踩过的四次假绿（2026-10-11 首次构建实录）〕 | `rg -w --no-heading -n -e '\btestPresets\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 542 | **D** | `timeAccelFactor` | FIELD | 14_疲劳与寿命设计.md:956 | \| 2 \| FPM 的**专有加速因子**作为**数据卡输入**（`envFactor` / `timeAccelFactor`），由用户提供并声明来源 \| 不复制专有算法，但**兼容其工作流** \|<br>〔### 11.2 时间加速公式〕 | `rg -w --no-heading -n -e '\btimeAccelFactor\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 543 | **D** | `timeShift` | FIELD | 07_材料本构设计.md:644 | \| **时温等效（WLF）** \| `a_T = 10^(-C1(T−T0)/(C2+T−T0))`，`G(T,t) = G(T_ref, t/a_T)` \| 粘弹性族的 `timeShift` 字段 \|<br>〔## 8. 粘弹性（广义 Maxwell / Prony）〕 | `rg -w --no-heading -n -e '\btimeShift\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 544 | **D** | `tolLocal` | FIELD | 01_工程与代码规范.md:204 | \| 局部变量 \| 小驼峰；循环变量在最小作用域声明 \| `nFaces`、`tolLocal` \|<br>〔## 4. 命名规范〕 | `rg -w --no-heading -n -e '\btolLocal\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 545 | **D** | `userScale` | FIELD | 08_接触与约束设计.md:948 | \| 穿透 2%–10% `h_c` \| 肉眼可见凹陷 \| `k` 略小或接触面积估计偏小 \| 上调 `c_hunt` 或 `userScale` \|<br>〔## 11. 接触力-穿透曲线的工程准则〕 | `rg -w --no-heading -n -e '\buserScale\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 546 | **D** | `userSeed` | FIELD | 13_优化与参数辨识设计.md:805 | 用户可用不同 `userSeed` 做真正的统计采样（那是有意为之的随机性，<br>〔### 10.3 贝叶斯参数反演〕 | `rg -w --no-heading -n -e '\buserSeed\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 547 | **D** | `xNewton` | FIELD | 03_数学与数值内核设计.md:696 |   xNewton = x − f/df<br>〔### 11.3 保护性 Newton（带二分回退）〕 | `rg -w --no-heading -n -e '\bxNewton\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 548 | **D** | `xfConv_Accept` | FUNC | 09_非线性与线性求解设计.md:349 |         if (iter > 1 && xfConv_Accept(ctx, ratio)) {<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfConv_Accept\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 549 | **D** | `xfConv_Fault` | FUNC | 09_非线性与线性求解设计.md:356<br>09_非线性与线性求解设计.md:366 |             return xfConv_Fault(ctx, XF_CONV_F_TANGENT_SINGULAR, ...);<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfConv_Fault\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 550 | **D** | `xfConv_Ratios` | FUNC | 09_非线性与线性求解设计.md:347 |         xfConv_Ratios(ctx, &ratio);        /* 经 XfField_Norm，保证归约顺序确定 */<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfConv_Ratios\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 551 | **D** | `xfForm_AssembleResidual` | FUNC | 09_非线性与线性求解设计.md:342 |         XF_PROPAGATE(xfForm_AssembleResidual(ctx, inc, &du, ctx->R));<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfForm_AssembleResidual\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 552 | **D** | `xfForm_AssembleTangent` | FUNC | 09_非线性与线性求解设计.md:354 |         XF_PROPAGATE(xfForm_AssembleTangent(ctx, inc, ctx->K));<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfForm_AssembleTangent\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 553 | **D** | `xfForm_Predictor` | FUNC | 09_非线性与线性求解设计.md:334 |     if (xfForm_Predictor(ctx, inc, &du) != XF_OK) {<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfForm_Predictor\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 554 | **D** | `xfForm_UpdateGeometry` | FUNC | 09_非线性与线性求解设计.md:373 |             xfForm_UpdateGeometry(ctx, du);   /* 全拉格朗日：改坐标与雅可比 */<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfForm_UpdateGeometry\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 555 | **D** | `xfForm_UpdateState` | FUNC | 09_非线性与线性求解设计.md:371 |         xfForm_UpdateState(ctx, alpha, du);<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfForm_UpdateState\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 556 | **D** | `xfMat_Factorize` | FUNC | 09_非线性与线性求解设计.md:355 |         if (xfMat_Factorize(ctx->K, &ctx->opts.solver, &ctx->rep) != XF_OK) {<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfMat_Factorize\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 557 | **D** | `xfMat_Solve` | FUNC | 09_非线性与线性求解设计.md:360 |         XF_PROPAGATE(xfMat_Solve(ctx->K, ctx->R, du, &ctx->opts.solver, &ctx->rep));<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfMat_Solve\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 558 | **D** | `xfMat_Zero` | FUNC | 09_非线性与线性求解设计.md:341 |         XF_PROPAGATE(xfMat_Zero(ctx->K));<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfMat_Zero\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |
| 559 | **D** | `xfSolver_SolveInc` | FUNC | 09_非线性与线性求解设计.md:330<br>09_非线性与线性求解设计.md:1436 | XfStepOutcome xfSolver_SolveInc(xf::SolverCtx* ctx, XfStep* step, int64_t inc)<br>〔### 3.5 全流程伪代码〕 | `rg -w --no-heading -n -e '\bxfSolver_SolveInc\b' include src` | （stdout 为空，rg 退出码 1 ⇒ include/ 与 src/ 两处均无匹配） | 无规划/伪码/断言标记 ⇒ 需人工裁 |

<!-- build/_w18_table.py 的机器输出到此结束 -->

---

## 3.5 A 类重点（人工逐条核实）

> §3.4 的清单是**逐条**的（559 行，每行带位置 + 命令 + 真实输出）。
> 本节把 A 类 42 个名**按缺陷族**归并，给出每族的**根因**与**真实名**。A 类清单行的完整逐条证据仍在 §3.4。

### A-1（最严重，20 个名）—— `09 篇 §2.3` 内嵌的 `Step.h` 块与公共面 `XfStepSpec` / `XfStepKind` **全面不符**

- **位置**：`txt/XF/09_非线性与线性求解设计.md:118-192`（代码块 118 行起）。
- **为什么判 A（不是 C）**：块内**没有**任何"伪码/示意/示例"标记；它自称
  `*  文件:   Step.h`、`*  导出:   XfStep、XfStepSpec、XfStepKind、XfRampKind、XfStep_Create、…`、
  `*  变更:  2026-10-11  rev1  初版（与接口先行批次 B3 Solver 契约同步）`
  ⇒ 读者会**当成冻结公共头**。
- **事实 ①**：`include/XF/Solver/Step.h` **不存在**（公共面该文件在 `include/XF/Solver/Analysis.h`）。
- **事实 ②**：`XfStepSpec` 块内 **24** 个成员，公共面 `include/XF/Solver/Analysis.h:100-112`
  的 `XfStepSpec` 里**无对应的 20 个**：
  `arcLen, contactTol, dispCtrlDof, dispTol, energyTol, forceTol, incrCtrl, initIncSize,
  lineSearch, maxIncNums, maxIncSize, maxIterNums, minIncSize, nlgeom, pseudoRate, restart,
  sink, sinkCtx, solver, timePeriod`；
  公共面另有 **8** 个成员块里没有：`_pad0, incInitial, incMax, incMin, rampTable, stepTime, tablePairs, tauEnd`。
- **事实 ③**：`XfStepKind` 块内 **9/9** 个枚举量全错 —— 块里写 `XF_STEP_STATIC` 等，
  公共面真名是 `XF_STEPKIND_STATIC` … `XF_STEPKIND_FATIGUE`（`Analysis.h:78-85`）。
- **可推定的真名**：`maxIncNums→incMax`、`initIncSize→incInitial`、`minIncSize→incMin`、
  `XF_STEP_STATIC→XF_STEPKIND_STATIC`、`XF_STEP_MODAL→XF_STEPKIND_MODAL`、
  `XF_STEP_TRANSIENT→XF_STEPKIND_TRANSIENT`、`XF_STEP_THERMAL→XF_STEPKIND_HEAT`、
  `XF_STEP_FLUID→XF_STEPKIND_FLUID`、`XF_STEP_OPTIMIZE→XF_STEPKIND_OPTIMIZE`、
  `XF_STEP_FATIGUE→XF_STEPKIND_FATIGUE`；`XF_STEP_BUCKLING` / `XF_STEP_EXPLICIT` 在公共面
  **无对应**（显式归入 `XF_STEPKIND_TRANSIENT`）。
- **复跑**：`python3 build/_w18_hdrblocks.py`（输出见 `build/_w18_hdrblocks.txt`）。

### A-2（8 个名）—— `08 篇 §18.2` 结构体草案的成员在公共面无对应

`eEffective, edgeExact, filterTauRatio, gEffective, maxLagrangeIter, refArea, refSize, sliDistance`
（`08 篇:1275,1297,1298,1300,1306,1307,1308,1309`）。该类型公共面尚不存在 ⇒ 属"正本起草新结构"，
但因它**未标伪码**且与 `§18.2` 的规范表述并读，读者会当成现行契约 ⇒ 判 A（真实名待裁）。

### A-3（5 个名 / **29 行 / 6 篇**）—— `XfFieldKind` / `XF_FIELD_*` 家族：**对公共面的事实断言为假**

- 正本 `10 篇:1083` 逐字：「`XfFieldKind` 已有 `XF_FIELD_F32`（`Field.h`），但**没有接口声明"同一场在一次分析内 dtype 不可切换"**」。
- 公共面实测：`include/XF/Core/Entity.h:63-67` ⇒ 类型是 **`XfValueKind`**，枚举量是
  **`XF_VALUE_F64` / `XF_VALUE_F32` / `XF_VALUE_I32` / `XF_VALUE_BOOL`**。
  `include/XF/Field/Field.h:90` 的字段类型写的是 `XfValueKind kind;`。
- ⇒ 正本把**公共面根本没有的类型名**当成"已有"来引用，且把 4 个**不存在的枚举量**当真实名。
- 影响行数（`rg -c` 实测）：

```
txt/XF/10_瞬态与显式动力学设计.md:8
txt/XF/07_材料本构设计.md:1
txt/XF/08_接触与约束设计.md:5
txt/XF/11_热传导与流体求解设计.md:7
txt/XF/04_线性代数与稀疏求解设计.md:3
txt/XF/21_架构决策记录.md:2
  命中行总数: 29
```

### A-4（1 个名）—— `meanStressCorrected`：与已知实例**同族**的第二个样板

- `txt/XF/14_疲劳与寿命设计.md:283` 逐字：`（`meanStressCorrected` 位）。`
- 公共面真名：**`meanStressAvail`**（`include/XF/Solver/Fatigue.h:234`，`uint32_t` 位掩码：
  bit0=Goodman · bit1=Gerber · bit2=Soderberg）。
- ⚠ **语义也不同**：正本要的是"是否做了平均应力修正"的**单一位**；`meanStressAvail` 是"哪几档**可算**"的掩码。
  ⇒ **名与语义都需负责人裁**（不能只改名了事）。

### A-5（3 个名）—— 本构 vtable 契约表用了不存在的状态缓冲名

`07 篇:139,143` 逐字：
`| 5 | `stress` | ✔ | 应力更新（**必须更新状态到 `outState`**） | 必填 |`、
`| 9 | `rollbackState` | ◐ | 从 `trialState` 回退；空指针表示 `outState=inState` | 直拷 |`
公共面真名：`out` / `in`（`include/XF/Material/MaterialModel.h:187`，`XfMatlStressFn` 形参）、
`trial`（`MaterialModel.h:241`，`XfMatlRollbackFn` 形参）。

### A-6（1 个名）—— `XfDominantDof.fieldId`

`09 篇:854`：`int32_t fieldId;    /**< 所属场（结构位移/温度/速度…） */`
公共面 `include/XF/Solver/Convergence.h:163-169` 的成员是 `dofId / domain / comp / elemId / gpId` ⇒ **无 `fieldId`**。

### A-7（1 个名）—— `XfMatlStore.kindX32`

`07 篇:242`：`int32_t   kindX32;       ///< XF_FIELD_F64 / F32（显式大网格用 F32）`
公共面 `include/XF/Material/MaterialModel.h:130-135` 的成员是 `arena / desc / plane / pointNums` ⇒ **无 `kindX32`**。

### A-8（2 个名）—— RBE 类型的"XF 内核名"

`08 篇:268` 逐字：`**XF 内核名**：`XF_RBE_TYPE_1`；实现在 `xf::form::RBE1Condense`。`
`08 篇:285` 逐字：`**XF 内核名**：`XF_RBE_TYPE_2`；`cond(T) > 1e8` ⇒ `XF_FORM_MPC_RANK`。`
公共面真名：**`XF_RBE1` / `XF_RBE2` / `XF_RBE3`**（`include/XF/Form/Constraint.h:81-85`，枚举类型 `XfRbeType`）。

### A-9（1 个名）—— 笔误：`XF_MAT_INDICICATED`

`05 篇:373` 逐字：`**XF 的约束承载方式**：由 `04 篇` 的 `XF_MAT_INDICICATED`/`XF_MAT_GENERAL` 矩阵 + 静力凝聚`
公共面真名：**`XF_MAT_INDICATED`**（`include/XF/Linalg/Sparse.h:261`）—— 文档**多写了一个 `C`**，
照抄编译不过。

---

## 3.6 A2 类：名字**存在**但被正本挂到了**另一个结构体**上（8 个名，判 D）

> 这是 §1.5 的 D 类里最值得单列的一族：**名字在公共面存在**（不属"查无此物"口径），
> 但正本把它挂在 `XfStepSpec` 上 ⇒ 读者写 `spec.forceTol` 仍然编译不过。

| 名字 | 正本挂载处 | 公共面真实归属 | 公共面位置 |
|---|---|---|---|
| `forceTol` | `09 篇:176` `XfStepSpec` | `XfNewtonConfig::forceTol` | `include/XF/Solver/Nonlinear.h:103` |
| `dispTol` | `09 篇:177` `XfStepSpec` | `XfNewtonConfig::dispTol` | `include/XF/Solver/Nonlinear.h:104` |
| `energyTol` | `09 篇:178` `XfStepSpec` | `XfNewtonConfig::energyTol` | `include/XF/Solver/Nonlinear.h:105` |
| `lineSearch` | `09 篇:185` `XfStepSpec` | `XfNewtonConfig::lineSearch` | `include/XF/Solver/Nonlinear.h:108` |
| `arcLen` | `09 篇:186` `XfStepSpec` | `XfNewtonConfig::arcLen` | `include/XF/Solver/Nonlinear.h:109` |
| `maxIterNums` | `09 篇:171` `XfStepSpec` | 源内局部命名 | `src/Solver/Transient/Transient.cpp` 等 |
| `solver` | `09 篇:187` `XfStepSpec` | 公共面多处同名 | 多处 |
| `sink` | `09 篇:189` `XfStepSpec` | `include/XF/Core/Diag.h` | — |

⇒ **订正方向与 A-1 相同**（正本该段整体与公共面 `XfStepSpec` 不符），但**取证口径不同**
（名字全局存在），故单列，不混入 A 类的"查无此物"计数。

---

## 3.7 内嵌"公共头块"全清单（8 块）

`build/_w18_hdrblocks.py` 的实测输出（逐字）：

```
01_工程与代码规范.md:105-130   自称文件=Mem.cpp              伪码标记=False  include/ 中存在=**否**

06_有限元离散与装配设计.md:643-675  自称文件=ElemVtable.h          伪码标记=True   include/ 中存在=**否**

07_材料本构设计.md:96-128  自称文件=Matl.h               伪码标记=True   include/ 中存在=**否**

08_接触与约束设计.md:1205-1239  自称文件=Contact.h            伪码标记=True   include/ 中存在=include/XF/Form/Contact.h

09_非线性与线性求解设计.md:118-192  自称文件=Step.h               伪码标记=False  include/ 中存在=**否**
   enum   XfStepKind                 块内成员  9；公共面无对应的  9 个: XF_STEP_BUCKLING, XF_STEP_EXPLICIT, XF_STEP_FATIGUE, XF_STEP_FLUID, XF_STEP_MODAL, XF_STEP_OPTIMIZE, XF_STEP_STATIC, XF_STEP_THERMAL, XF_STEP_TRANSIENT
                                     公共面另有  8 个成员未在块中列出: XF_STEPKIND_COUPLED, XF_STEPKIND_FATIGUE, XF_STEPKIND_FLUID, XF_STEPKIND_HEAT, XF_STEPKIND_MODAL, XF_STEPKIND_OPTIMIZE, XF_STEPKIND_STATIC, XF_STEPKIND_TRANSIENT
   struct XfStepSpec                 块内成员 24；公共面无对应的 20 个: arcLen, contactTol, dispCtrlDof, dispTol, energyTol, forceTol, incrCtrl, initIncSize, lineSearch, maxIncNums, maxIncSize, maxIterNums, minIncSize, nlgeom, pseudoRate, restart, sink, sinkCtx, solver, timePeriod
                                     公共面另有  8 个成员未在块中列出: _pad0, incInitial, incMax, incMin, rampTable, stepTime, tablePairs, tauEnd

09_非线性与线性求解设计.md:744-796  自称文件=Converge.h           伪码标记=False  include/ 中存在=**否**
   enum   XfStepOutcome              块内成员  8；公共面无对应的  0 个

11_热传导与流体求解设计.md:1008-1039  自称文件=Flow.h               伪码标记=True   include/ 中存在=**否**

12_耦合与多物理场设计.md:1009-1039  自称文件=Coupling.h            伪码标记=True   include/ 中存在=**否**

代码块总数: 388
```

**读法**：
- **8 块**里 **6 块**带伪码标记 ⇒ 归 C（不是缺陷）。
- **2 块不带标记**：`09 篇:118-192`（`Step.h`）与 `09 篇:744-796`（`Converge.h`）。
- `Step.h` 块 ⇒ **A-1**（见 §3.5）。
- `Converge.h` 块 ⇒ 枚举 `XfStepOutcome` 的 **8 个成员与公共面逐字一致**
  （`include/XF/Solver/Convergence.h:105-114`）⇒ **不是名字缺陷**， ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文未声明行号基线（此处按本文末次落库 commit `910a9a3` 实测）；成稿时该行号区间指向枚举 `XfStepOutcome` 的整块定义（`typedef enum` 至闭合花括号，含 8 个成员），至 HEAD 该区间**仍落在同一块**（仅底层类型改为 `: int`，8 个成员与取值未变）⇒ **本行结论不变，请按符号名 `XfStepOutcome` 核对**。
  只是**自称的文件名错**（真名 `Convergence.h`）⇒ 判 **D**（是否订正文件名待裁）。

---

## 4. 计数与口径核对

### 4.1 同一份扫描的**六种口径**（全部同时给出，不挑好看的报）

| 口径 | 定义 | 数值 |
|---|---|---|
| ① 唯一标识符去重数 | 对**名字**去重（`by` 字典的键数） | **578** |
| ② 唯一 (文件,行,名字) | 同一行同一名字只算一次 | **799** |
| ③ 唯一 (文件,行) | 同一行的多个名字合并为一行 | **758** |
| ④ 原始候选条数 | 行×形态×名字（形态之间不合并） | **1139** |
| ⑤ 工具级排除后剩余唯一名 | ① − 工具级排除 19 个 | **559** |
| ⑥ 清单表行数 | 逐行计（每行带全部位置） | **758** |

**口径差异的来源（逐条解释）**：
- ① → ②：同一名字在多行出现（如 `XF_FIELD_F32` 跨 6 篇）⇒ ② 更大。
- ② → ③：同一行有多个名字（如 `09 篇:181` 一行 struct 声明）⇒ ③ 更小。
- ③ → ④：同一行被**多个形态**命中（如 `XF_STEP_STATIC` 同时被 P11 枚举常量形态与 P4a 反引号形态命中）⇒ ④ 更大。
- ⑤ = ① − 19（工具级排除，见 §1.6）。
- ⑥ = ③：两者在本次数据上**恰好相等** —— 因为本次**每行至多命中一个**缺失名
  （正本的 struct 草案是「一行一个成员」排布）。**这是巧合，不是恒等式**；
  若正本改成一行写多个成员，⑥ 会大于 ③。

### 4.2 分类计数（**按唯一名**；括号内为清单行数）

| 分类 | 唯一名 | 清单行 | 占比（按 ⑤ 559 计） |
|---|---|---|---|
| **A 真缺陷** | **42** | 84 | 7.5% |
| **B 设计预留** | 238 | 364 | 42.6% |
| **C 伪码占位** | 88 | 113 | 15.7% |
| **D 待定** | 191 | 197 | 34.2% |
| 合计（清单） | **559** | **758** | 100% |
| （工具级排除，不计入清单） | 19 | — | — |

### 4.3 与另一种"数法"的对照（`grep -c` 口径）

对 A 类里影响面最大的 A-3 家族，`rg -c`（**按命中行数**）与本单的"唯一名"口径差很多：

```
txt/XF/10_瞬态与显式动力学设计.md:8
txt/XF/07_材料本构设计.md:1
txt/XF/08_接触与约束设计.md:5
txt/XF/11_热传导与流体求解设计.md:7
txt/XF/04_线性代数与稀疏求解设计.md:3
txt/XF/21_架构决策记录.md:2
  命中行总数: 29
```

⇒ **同一族缺陷**：`rg -c` 口径 = **26 行**（上面 6 个数之和），
`rg -o | wc -l` 口径 = **29**（行内重复出现也计），
本单"唯一名"口径 = **5**。**三个数字都对，口径不同** ⇒ 报告时必须带上口径。

### 4.4 已知实例 `meanStressCorrection` 在各口径下的数

| 口径 | 数值 |
|---|---|
| 当前正本 `txt/` 里的命中行数 | **0**（`rg` exit=1） |
| 历史文本（`fatigue_result_struct_design.md:171`）里的命中行数 | **1** |
| 本单清单里该名的唯一名计数 | **0**（已被裁定 192 订正，不在清单中） |

---

## 5. 结论

### 5.1 直接回答

> **「正本里到底有没有"内核不存在的名字"？」**
>
> **有。** 公共面（`include/` + `src/`）**两处都查不到**的内核名共 **42 个**
> （口径①：唯一名去重；清单行 **84** 行），
> 分布在我们提议的 9 个缺陷族（§3.5），最严重的是 **A-1**：
> `09 篇:118-192` 那段**未标伪码**的自称公共头 `Step.h`，
> 其 `XfStepSpec` **20/24 个成员**、`XfStepKind` **9/9 个枚举量**与公共面不符。

### 5.2 最严重的是哪一处

**`txt/XF/09_非线性与线性求解设计.md:118-192`**。

理由（按"误导性"排）：

1. 它**没有**伪码/示意标记 ⇒ 读者不会当它是示意。
2. 它**自称**是冻结公共头（`*  文件: Step.h` / `*  导出: …` / `*  变更: … 与接口先行批次 B3 Solver 契约同步`）⇒ 读者会当它是契约。
3. 它**与真实公共面同名同型**（`XfStepSpec`、`XfStepKind`）⇒ 读者查头文件时**会找到同名的东西**，
   但**字段完全不一样** ⇒ 比"查无此名"更坑：**它看起来是对的**。
4. 后果是**编译期硬失败**（`spec.minIncSize` / `spec.nlgeom` / `XF_STEP_STATIC` 全都不是公共面成员），
   而正本"看起来"是可执行的。

**次严重**：**A-3 家族**（`XfFieldKind` / `XF_FIELD_*`，29 行 / 6 篇）——
因为它在正本里是**一句事实断言**（"`XfFieldKind` 已有 `XF_FIELD_F32`（`Field.h`）"），
读者信以为真后**不会再去查**，比"名字写错"更隐蔽。

**第三**：**A-4**（`meanStressCorrected`）—— 与已知实例 `meanStressCorrection` **同族**的第二个样板，
说明 `14 篇` 的"结果位命名"没有统一口径，值得连同 A-1 一起订。

### 5.3 未解决 / 存疑项（需负责人裁）

| # | 存疑项 | 为何本单裁不了 |
|---|---|---|
| 1 | **D 类 191 个名**（含 `XF_BC_*` 15 个、`XF_TURB_*` 13 个、`XF_MULTIPHASE_*` 7 个、`XF_MATL_*` 模型族码等） | 它们多是**尚未实现族**的状态/模型标识码，正本在"描述未来"。判 B 还是 D 取决于负责人对"正本是否允许未落地名"的统一口径。**本单按 §1.5 的规则给了 B/D，但这条线是口径问题不是事实问题。** |
| 2 | **A-4 的语义差**：`meanStressCorrected`（单一位"是否做了修正"）vs `meanStressAvail`（3 位掩码"哪几档可算"） | **改名字不能改语义**。需要负责人定：加新位、改语义、还是改口径。**本单不代裁。** |
| 3 | **`09 篇:744-796` 的 `Converge.h` 文件名**（真名 `Convergence.h`） | 枚举成员**全对**，只是文件名错。属"文件名不是名字"—— 是否订正、是否值得单开缺陷，请负责人定。 |
| 4 | **A-2 的 8 个成员**（`08 篇 §18.2`）真名 | 该结构公共面尚不存在 ⇒ **没有真名可推定**，只能裁"是否属 B（规划中）"。 |
| 5 | **§1.3 的宽松侧**：token 集合含注释与字符串 ⇒ 会**漏报**"名字只在公共面注释里出现"的情况 | 这是**刻意**选的保守侧（宁可漏不可假），但它意味着**本单不是完备普查**。若要完备，需再做一轮"注释剥离后重查"。 |
| 6 | **`08 篇 §15.1` 的 FORM 段 6 个码**（`XF_FORM_MPC_RANK` 等） | 该块**自带**两处规划标记（§15.1 标题「**新增** FORM 段状态码」、块首「`XF/Core/Status.h` **追加段**（批次 C1 冻结时并入）」、块末「⚠ **序列 1–6 是本文提议**，尚未进入公共头，须经批次 C1 评审」）⇒ 本单判 **B**。但这些码**将来必须落到公共面** ⇒ 是否要在正本里**预留标记**、还是等批次 C1 落地后**再写**，属体例问题，请负责人定。 |
| 7 | **C 类的边界**：`xfStep_Terminate` / `xfConv_Fault` 等 `xf*_` 内部入口 | 它们在 `09 篇 §3.5/§12` 的伪码块里 ⇒ C。但 `xf*_` 前缀是**实现层内部命名**（不是公共面）——正本用它们做伪码是否合适，是**正本体例**问题。 |

### 5.4 建议的下一步（**仅建议，未执行**）

1. **先裁 A-1**（`09 篇 §2.3` 整段）：要么把该块标成"设计草案"、要么按公共面 `Analysis.h` 重写。
   这是**单点收益最大**的一处。
2. **再裁 A-3 家族**（6 篇 29 行）：统一改成 `XfValueKind` / `XF_VALUE_*`。
3. **A-4 + A-5 + A-6 + A-7 + A-8 + A-9**：逐条小改，量小。
4. **D 类 191 个**：先定"正本是否允许未落地名"的统一口径，再一次性过。
5. **量具落地**：把 `build/_w18_audit.py` 的 12 个形态 + `build/_w18_hdrblocks.py` 的 P12 对账
   接成**门禁**（每次改正本就跑一遍），比"事后普查"便宜。

---

## 6. 复跑步骤（WSL，工作目录 `/mnt/e/MiniMax/XF`）

```bash
# 0) 环境自检
python3 --version && rg --version | head -1

# 1) 量具自检（含 2 个阴性对照 + 1 个阳性对照）
python3 build/_w18_audit.py --selftest

# 2) 阳性对照：对历史文本跑同一套判据
sed -n '171p' docs/DEFECTS/evidence/fatigue_result_struct_design.md > build/_w18_hist.txt
python3 build/_w18_audit.py --text build/_w18_hist.txt

# 3) 已知实例在当前正本里的存在性
bash build/_w18_hist_check.sh

# 4) 内嵌"公共头块"与公共面逐字段对账（P12 形态）
python3 build/_w18_hdrblocks.py

# 5) 公共面命名风格实测（§1.4 的依据）
python3 build/_w18_style.py

# 6) 全量普查 + 分类
python3 build/_w18_final.py

# 7) 生成清单（§3.4）
python3 build/_w18_table.py

# 8) 一次性自检 + 阳性对照 + 阴性对照 + rg 等价抽查（§2 的全部真实输出）
bash build/_w18_selfcheck.sh
```

**本单产出的机器件**（均在 `build/`，`build/` 已被 gitignore ⇒ 不进仓库）：

| 文件 | 内容 |
|---|---|
| `build/_w18_audit.py` | 形态枚举 + 公共面索引 + 自检（判据实现） |
| `build/_w18_style.py` | 公共面命名风格实测（§1.4 依据） |
| `build/_w18_hdrblocks.py` | P12：内嵌公共头块 ↔ 公共面逐字段对账 |
| `build/_w18_final.py` | 分类器 + 人工裁定覆盖表 |
| `build/_w18_table.py` | 清单生成器（§3.4） |
| `build/_w18_table.md` / `.tsv` | 清单（可读 / 机读） |
| `build/_w18_hist.txt` | 阳性对照素材（历史文本） |
| `build/_w18_selfcheck.sh` / `_w18_hist_check.sh` / `_w18_counts.sh` / `_w18_probe*.sh` | 复跑与取证脚本 |

---

## 7. 越权声明

- **写面**：本单**只**写了 `docs/DEFECTS/evidence/doc_fake_field_name.md`（本文件）。
- **未改**：`txt/**`（本单是审计，订正由负责人另行裁定）、`include/**`、`src/**`、`tests/**`、
  `tools/**`、`cmake/**`、`docs/DEFECTS/D-10-dense-rulings.md`、`docs/BACKLOG/queue.json`。
- **未执行**：`git add` / `git commit` / `git push`。
- **未执行**：`git checkout` / `git stash` / `git restore` / `git clean`
  （同仓有并发组员的在途改动，**一律不碰**）。
- **临时件**全部落 `build/`（已被 gitignore）；仓库根**无垃圾**。
- **别人在写的证据文件**（`docs/DEFECTS/evidence/` 下其它 `*.md`）**一个都没碰**。
