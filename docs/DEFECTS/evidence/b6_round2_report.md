# 批 6 第二阶段 · 第一轮 ·「B1 档文档补 HEAD 现状说明」落盘交付

> **性质**：**落盘交付件**（**只补说明 · 不改指 · 不改原行号 · 不改原结论 · 不删原引用**）。
> **写面**：**3 个文件** = `docs/DEFECTS/evidence/convergence_pure_impl.md` · `docs/DEFECTS/evidence/convergence_rule_gaps.md` · 本报告（`docs/DEFECTS/evidence/b6_round2_report.md`）。**未触碰**登记册 `hdr_line_ref_audit.md` / `D-10-dense-rulings.md` / `queue.json` / `inflight_allowlist.txt` / `include/**` / `src/**` / `tests/**` / `tools/**`。
> **依据**：裁定 247 ②（口径）· 裁定 247 ④（**只对 GONE / DEFORMED 补说明**；`AT_SAME_LINE` 不补）· 裁定 240 ①（取证快照**只补说明、不改行号**）· 批 6 第一阶段范围实测件 `doc_line_ref_b6_scope.md` §2（候选集清单）· §4（B1/B2 判定）。
> **观测时点**：HEAD = `d5a07d9`（2026-10-24 · WSL 实测）· `include/XF/Solver/Convergence.h` **280 行**（工作树与 HEAD blob **md5 一致** `45b866f1…` ⇒ 同一内容）。
> ⚠ **规模口径更正**：派工单写「共 6 处」；按范围实测件 §2 的**处数**口径，实为 **6 组 / 7 处**（`convergence_rule_gaps.md` **5 组 / 6 处** + `convergence_pure_impl.md` **1 组 / 1 处**）⇒ 本轮**按 7 处全覆盖**落盘（理由见 §5-①）。
> ⚠ **git 纪律**：本轮**未执行任何 git 写操作**（无 `add` / `commit` / `push` / `restore` / `checkout` / `stash` / `clean` / `reset`）；全部 git 调用均为只读（`status` / `log` / `show` / `diff --numstat` / `rev-parse`）。

---

## 0. 一句话结论

**7 处**陈旧行号引用全部补上「HEAD 现状说明」；**原引用逐字未动、原结论未动、行号一处未改**；说明句**追加在原行尾部 ⇒ 两份文档行数不变（505 / 323 行）⇒ 本轮不移动任何行号、不制造新的陈旧引用**；落盘前后**普查读数逐字节相同**（命中数 4 项 + 6 个处置桶 + 57 行逐处明细全部无变化）—— 这是**设计使然**：本批处置是「补说明」，**机械的 GONE / DEFORMED 存量按裁定原样保留**（B1 档不改指）。

---

## 1. 基线实测（说明句里「当时指向 X」是怎么定出来的）

补写句要同时说清「当时指向 X」与「现在指向 Y」，**「X」必须实测**。两份文档的基线都不是提交态，逐一实测如下。

### 1.1 `convergence_rule_gaps.md` · 基线 = 自述 `b88f1da` **+ 并行写者插入的 rev3 变更记录（7 行）**

- 文档自述（文件头）：「**快照**：2026-10-20 12:48–13:40 (+08:00) … HEAD = `b88f1da`」+「⇒ **本报告的行号以 §10.3 自证脚本运行时刻为准**」⇒ 自述基线 `b88f1da`，但**行号取自 §10.3 脚本运行时刻的工作树**（文档自己声明「成稿期间被他人并发改动」）。
- **实测重建**：`b88f1da` 头文件（214 行）**插入 HEAD 的 rev3 变更记录（7 行，落在 rev2 记录之后）** ⇒ 重建态 222 行。重建态的锚点**逐条**与本文自身 15+ 处引用吻合：

| 本文引用 | 重建态实测内容 | 与本文自述是否吻合 |
|---|---|---|
| 枚举块 83-99 | `typedef enum XfConvergeFaultCode {` … `} XfConvergeFaultCode;` | ✅ 本文称其「定义了 14 个故障类别」 |
| 枚举成员 86 / 87 / 88 | `XF_CONV_F_DISP_CORRECTION` / `XF_CONV_F_ENERGY` / `XF_CONV_F_CONTACT_STATE` | ✅ |
| 枚举成员 93 / 97 | `XF_CONV_F_ARCLEN = 9,  ///< 弧长法约束交叉点求解失败` / `XF_CONV_F_ITER_LIMIT = 13` | ✅ |
| 接触模式块 102-109 | `typedef enum XfContactFaultMode {` … `} XfContactFaultMode;` | ✅ |
| `XfDominantDof` 129-135 | `typedef struct XfDominantDof {` … `} XfDominantDof;` | ✅ |
| `XfConvergeFault` 138-157 | `typedef struct XfConvergeFault {` … `} XfConvergeFault;` | ✅ |
| 字段 142 / 147 / 148 / 149 / 151 / 155 / 156 | `action` / `maxIterNums` / `cutbackCount` / `residRatio` / `incSize` / `contactPairNums` / `actionHint` | ✅ |
| 头文件 rev2 记录 41 | `*      2026-10-20  rev2  **失败矩阵块的码列整表归一为全名**（XF_ 前缀…` | ✅ 本文称其为「先例」 |

⇒ **结论**：本文行号对应的是「**rev3 态**」，不是 `b88f1da` 本身（`b88f1da` 的同块在 76-92）。**该 rev3 态从未被提交 ⇒ 只能用「`b88f1da` + 插入 7 行」重建**（复算命令见 §6-⑤ 的 `probe_recon2.sh`）。

### 1.2 `convergence_pure_impl.md` · 基线 = 成稿时刻 = 头文件历史态 `1a56bfc`

- 文档自述（末行）：「⇒ **本报告的行号以成稿时刻为准**」⇒ **无 commit 号**。
- **实测**：遍历 `include/XF/Solver/Convergence.h` 的提交历史，头文件存在一个**枚举块落在 70-86、`XfDominantDof` 落在 116-122** 的状态 ⇒ 即 `1a56bfc` / `a3b4f5e` / `d0673da` 三个提交共享的状态（208 行）。
- **交叉验证**：本文自身两处引用 —— 枚举块「70-86」与 `XfDominantDof`「116-122」—— **在该状态下逐字命中**（`typedef enum XfConvergeFaultCode {` / `typedef struct XfDominantDof {`）⇒ 基线判定成立。

### 1.3 HEAD 现状锚点（`Convergence.h` @ `d5a07d9`，实测）

| 锚点 | HEAD 实测 |
|---|---|
| 失败矩阵块头注行 41 | ` *          XfSolver_NextAction、XfSolver_FaultText`（文件头『导出』清单末行） |
| rev3/rev4 变更记录区 70-86 | 变更记录散文 + `#ifndef XF_SOLVER_CONVERGENCE_H` / `#define` / `#include "XF/Core/Status.h"` / `#include "XF/Core/Handle.h"` |
| include 区 93 | `#include "XF/Core/Handle.h"` |
| 宏与步进枚举 102-109 | `#define XF_CONV_MAX_DOF 8` + `typedef enum XfStepOutcome : int {` 及其前 4 个成员 |
| 失败准则枚举头 116-122 | `/// 不收敛的失败准则类别（**枚举只追加，不改值**）` + `typedef enum XfConvergeFaultCode : int {` + `XF_CONV_F_NONE` / `FORCE_RESIDUAL` / `DISP_CORRECTION` / `ENERGY` / `CONTACT_STATE` |
| 失败准则枚举整块 117-133 | `typedef enum XfConvergeFaultCode : int {` … `} XfConvergeFaultCode;`（14 类别 + `XF_CONV_F_NONE`） |
| `XF_CONV_F_ARCLEN` 成员 | `    XF_CONV_F_ARCLEN            = 9,  ///< 弧长法约束交叉点求解失败` |
| 接触失败模式整块 136-143 | `typedef enum XfContactFaultMode : int {` … `} XfContactFaultMode;`（6 成员） |
| `XfDominantDof` 整块 163-169 | `typedef struct XfDominantDof {` … `} XfDominantDof;`（5 字段） |

---

## 2. 逐处对照表（**6 组 / 7 处**）

| 位置（文档 + 章节/上下文） | 原引用（逐字） | HEAD 实测到的现状（被测文件内容逐字） | 补写后的说明句（逐字） | 判断依据 |
|---|---|---|---|---|
| `convergence_rule_gaps.md` §2「G10」条 · 「**对调用方的影响**」行 | `Convergence.h:93` | HEAD 该行 = `#include "XF/Core/Handle.h"`；被指对象 `XF_CONV_F_ARCLEN = 9,  ///< 弧长法约束交叉点求解失败` 现存于枚举 `XfConvergeFaultCode`（HEAD 第 127 行） | ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `d5a07d9`）**：本文行号以 §10.3 自证脚本运行时刻为准；成稿时该行号指向枚举 `XfConvergeFaultCode` 的成员 `XF_CONV_F_ARCLEN`（注记「弧长法约束交叉点求解失败」，取值 9），至 HEAD 该行号已落在 `#include "XF/Core/Handle.h"` 一行，而该成员仍在枚举内（取值与注记均未变）⇒ **本行结论不变，请按符号名 `XF_CONV_F_ARCLEN` 核对**。 | 重建态（§1.1）第 93 行 = `XF_CONV_F_ARCLEN = 9`；HEAD 同号 = include 行 ⇒ **指针已失效、语义对象仍在** |
| `convergence_rule_gaps.md` §5.3 表 · `ARCLEN` 行 · 「语义（引冻结头）」格 | `Convergence.h:93` | 同上（同一引用、同一处置 ⇒ 说明句同文） | ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `d5a07d9`）**：本文行号以 §10.3 自证脚本运行时刻为准；成稿时该行号指向枚举 `XfConvergeFaultCode` 的成员 `XF_CONV_F_ARCLEN`（注记「弧长法约束交叉点求解失败」，取值 9），至 HEAD 该行号已落在 `#include "XF/Core/Handle.h"` 一行，而该成员仍在枚举内（取值与注记均未变）⇒ **本行结论不变，请按符号名 `XF_CONV_F_ARCLEN` 核对**。 | 同上 |
| `convergence_rule_gaps.md` §3.4「丙」· 「**改动清单**」下「**公共面**」条目 | `Convergence.h:41` | HEAD 该行 = ` *          XfSolver_NextAction、XfSolver_FaultText`；被指的 rev2 记录行现落在 HEAD 第 48 行（内容中「本块」行区间已随头文件增长而更新） | ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `d5a07d9`）**：本文行号以 §10.3 自证脚本运行时刻为准；成稿时该行号指向该头文件头『变更』段的 rev2 记录行（`2026-10-20 rev2 **失败矩阵块的码列整表归一为全名**…`），至 HEAD 该行号已落在文件头『导出』清单末行（`XfSolver_NextAction、XfSolver_FaultText`），而 rev2 记录仍在『变更』段（其所述码列行区间已随该头增长而更新）⇒ **『纯注释改动 ⇒ ABI 零漂移』这一先例仍然成立，请按 rev 标识而非行号核对**。 | 重建态（§1.1）第 41 行 = rev2 记录首行；HEAD 第 48 行仍是该记录 ⇒ **行号漂移、先例本身未失效** |
| `convergence_rule_gaps.md` §5.1「应当补规则吗」· 理由第 1 条 | `Convergence.h:83-99` | HEAD 该区间 = 变更记录 rev2 说明尾部 + include 守卫 + `#include` 块 + `extern "C"` 开关；失败准则枚举整块现落在 HEAD 117-133 | ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `d5a07d9`）**：本文行号以 §10.3 自证脚本运行时刻为准；成稿时该行号区间指向枚举 `XfConvergeFaultCode` 的整块定义（`typedef enum` 至闭合花括号，含 14 个故障类别 + `XF_CONV_F_NONE`），至 HEAD 该区间已落在文件头『变更』段 rev2 说明尾部与 include 守卫 / `#include` 块，而该枚举仍在文件更靠后处（`typedef enum XfConvergeFaultCode : int {` 起，取值与顺序未变）⇒ **本条结论不变，请按符号名核对**。 | 重建态（§1.1）83-99 = 枚举整块；HEAD 该区间 = 头部散文 ⇒ **整块已不在该区间** |
| `convergence_rule_gaps.md` §5.3 表 · `CONTACT_STATE` 行 · 「关键约束 / 冲突点」格 | `Convergence.h:102-109` | HEAD 该区间 = `#define XF_CONV_MAX_DOF 8` + 空行 + `/// 步进结果（**这是步的合法结局，不是错误码**）` + `typedef enum XfStepOutcome : int {` + 4 个成员；接触失败模式枚举整块现落在 HEAD 136-143 | ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `d5a07d9`）**：本文行号以 §10.3 自证脚本运行时刻为准；成稿时该行号区间指向枚举 `XfContactFaultMode` 的整块定义（`typedef enum` 至闭合花括号，含 `XF_CMODE_NONE` … `XF_CMODE_NO_TRANSFER` 共 6 个接触失败模式），至 HEAD 该区间已落在宏 `XF_CONV_MAX_DOF` 与枚举 `XfStepOutcome` 的开头，而 `XfContactFaultMode` 枚举仍在文件更靠后处（`typedef enum XfContactFaultMode : int {` 起，成员未变）⇒ **本行结论不变，请按符号名核对**。 | 重建态（§1.1）102-109 = 接触模式枚举整块（8 行，逐字吻合）；HEAD 该区间 = 宏 + 步进枚举头 ⇒ **整块已不在该区间** |
| `convergence_rule_gaps.md` §8 未决项表 · 第 10 项 · 「事项」格 | `Convergence.h:70-86` | HEAD 该区间 = 变更记录 rev3/rev4 散文 + include 守卫 + 前两条 `#include`；失败准则枚举整块现落在 HEAD 117-133 | ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `d5a07d9`）**：本处行号区间是**转录** D-10 的旧引用（rev3 之前指向枚举 `XfConvergeFaultCode` 的整块定义）；至 HEAD 该区间已落在文件头『变更』段 rev4 记录与 include 守卫 / `#include` 块，而该枚举仍在文件更靠后处（`typedef enum XfConvergeFaultCode : int {` 起）⇒ **本行『已随 rev3 漂移』的登记至今仍成立（漂移尚未终止），请按符号名核对**。 | 该行本身**已登记过漂移**（本文称「当前对应 83-99」，重建态实测 83-99 = 枚举整块 ✅）；HEAD 侧漂移**继续** ⇒ 登记结论仍成立 |
| `convergence_pure_impl.md` §4.2 表 · `G2` 行 · 「冻结头的事实」格 | `Convergence.h:116-122` | HEAD 该区间 = `/// 不收敛的失败准则类别（**枚举只追加，不改值**）` + `typedef enum XfConvergeFaultCode : int {` + `XF_CONV_F_NONE` / `FORCE_RESIDUAL` / `DISP_CORRECTION` / `ENERGY` / `CONTACT_STATE`；`XfDominantDof` 整块现落在 HEAD 163-169（5 字段未变） | ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `d5a07d9`）**：本文行号以成稿时刻为准；成稿时该行号区间指向结构体 `XfDominantDof`（`dofId` / `domain` / `comp` / `elemId` / `gpId` 五字段，**无值字段**），至 HEAD 该区间已落在枚举 `XfConvergeFaultCode` 的开头（`typedef enum XfConvergeFaultCode : int {` 起），而 `XfDominantDof` 结构体仍在文件中（`typedef struct XfDominantDof {` 起，五字段未变）⇒ **本行结论不变，请按符号名核对、勿按行号**。 | 成稿时刻（§1.2）116-122 = `XfDominantDof` 整块（逐字吻合）；HEAD 同号 = 枚举头 ⇒ **指针已失效、结构体本身未变** |

★ **说明句的共同纪律**：**句中不含任何新行号**（无「见第 N 行」式表述）⇒ 现状一律用**符号名 / 枚举名 / 结构体名 / 头文件段落名 / rev 标识**表述；**基线与 HEAD 现状两句分写**，读者可看出「当时指向 X、现在指向 Y」。

---

## 3. 落盘前 / 落盘后普查读数（同一口径 · 同一命令）

**口径**（与范围实测件 §1 对齐）：范围 = `docs/DEFECTS/evidence/` 全目录递归 · 文件 = `.md` + `.tsv` · 引用形态 = `(?<![A-Za-z0-9_./-])((?:[A-Za-z0-9_./-]*)?(?:Sparse|Convergence)\.h):(\d+)(?:-(\d+))?` · 排除 = 登记册 `hdr_line_ref_audit.md` 中以 `## 14.` 开头的段标题起至文末（按**行内容**定位）· 基线 = 文档自述基线 commit，否则该文档末次落库 commit。

| 读数项 | 落盘**前** | 落盘**后** | 差 |
|---|---:|---:|---:|
| 命中数（`.md` + `.tsv`，排除登记册 §14+） | **307** | **307** | 0 |
| 命中数（仅 `.md`） | **281** | **281** | 0 |
| 命中数（`.md` + `.tsv`，仅已跟踪） | **281** | **281** | 0 |
| 命中数（仅 `.md`，仅已跟踪） | **255** | **255** | 0 |
| `GONE` | **39** | **39** | 0 |
| `DEFORMED_EXISTS` | **29** | **29** | 0 |
| `AT_SAME_LINE` | **155** | **155** | 0 |
| `MOVED_UNIQUE` | **82** | **82** | 0 |
| `MOVED_AMBIG` | **1** | **1** | 0 |
| `OOB` | **1** | **1** | 0 |
| `GONE` + `DEFORMED_EXISTS` | **68** | **68** | 0 |
| 两份目标文档的引用行明细 | 57 行 | 57 行（**逐字节相同**，含行号与被引串） | 0 |
| **含本报告文件的全量读数（参考）** | — | 命中数 `.md`+`.tsv` **314** · `.md` only **288** · **仅已跟踪口径 281 / 255 均不变**（本报告未跟踪）· `GONE` **39 不变** · `DEFORMED_EXISTS` **29 不变** · `AT_SAME_LINE` 155 → **162** | 命中 **+7**（本报告内 7 处原引用串镜像）· **GONE / DEFORMED 变化 = 0** |

**证据（逐字节）**：`build/b6r2/before.txt` 与 `build/b6r2/after.txt` **除首行 MODE 自述行外逐字节相同** ⇒ 去掉 MODE 行后二者 **md5 同为 `574a2e151e5591b759037a9f850eb0fd`**；`diff` 输出为空。

**★ 为什么读数「没变」是正确结果**：本批处置 = **补说明、不改指**（裁定 247 ④ + B1 档）⇒ 被引串**一个字符未动** ⇒ 机械的 `GONE` / `DEFORMED` **存量按设计原样保留**；本批消除的是**读者被误导的概率**，不是计数器。若期望 `GONE` 下降，须走「改指」批次（B1 档不可）。

**★ 「改动前」是怎么取的**：`--use-head-copies` 模式让量具对**被修改过的文档改读 HEAD 版本**（只读 `git show`，**不改工作树、不做任何 git 写操作**）⇒ 改动前的读数 = 本轮落盘前那棵树（其余文件同一棵树、同一命令）。

**★ 命中数与范围实测件记录的差异（诚实披露）**：范围实测件（批 6 第一阶段）记录 282 / 281 / 255；本轮实测 307 / 281 / **255** ⇒ 「仅 `.md` + 仅已跟踪 + 排除 §14+」这一口径**逐位复现 255** ✅，而 `.md`+`.tsv` 全量口径上移 **+25**，原因是**测量时刻**该目录新增了 5 份未跟踪证据文件（`doc_line_ref_b6_scope.md` / `cov_anchor_gate.md` / `cov_anchor_remap.md` / `flops_model_note.md` / `mesh_create_callers.md`），其中范围实测件自身即含大量 `Convergence.h:N` 引用串 ⇒ **未跟踪文件集合是活集合**，任何全量读数必须标注测量时刻。

---

## 4. 自查清单（逐条打勾）

- [x] **纯插入证明（机器核验）**：7 处说明句**删除后必须逐字还原旧行** —— 逐处比对结果 **7/7 `逐字还原=True`**，且**原引用串逐字仍在**（7/7）、**表格列数不变**（3→3 · 0→0 · 5→5 · 7→7）、**说明句内新行号引用 = 0/7** ⇒ `ALL_OK = True`（复算：`bash build/b6r2/verify_delivery.sh`）。
- [x] **未改行号**：7 处原有行号引用**逐字保留**（`git diff --numstat` = `1 1` / `6 6` ⇒ **只动了 7 行**，无其它行改动；§3 的 57 行明细前后逐字节相同）。
- [x] **未改既有结论**：7 条说明句均以「**本行/本条结论不变**」收尾，未删改任何原有散文、表格单元或结论。
- [x] **未删原有引用**：原引用串原样留在原位，说明句**追加在其后**（表格内追加于同一格、列表内追加于同一条目行末）。
- [x] **说明句内无新行号**：7 句均以符号名 / 枚举名 / 结构体名 / 头文件段落名 / rev 标识表述现状；**无**「见第 N 行」式表述；**无** `Convergence.h:N` 新引用串（⇒ 本轮新增命中数 = 0，见 §3）。
- [x] **每处补写前实测**：7 处的「当时指向 X」由重建态（§1.1，15+ 锚点逐条吻合）与头文件历史态（§1.2）实测确定；「现在指向 Y」由 HEAD 实际文件内容逐字确定（§1.3）。
- [x] **编码**：两份目标文档 + 本报告均 **UTF-8 无 BOM**（首 3 字节非 `EF BB BF`）· **LF 行尾**（CR 计数 = 0）· **U+FFFD 计数 = 0**（实测见 §6-⑤）。
- [x] **表格列数一致**：新增内容**全部追加在既有行/既有格内**（不新增表格行 ⇒ **列数天然不变**）；说明句内**无裸竖线**（`|` 计数 = 0），故无转义需求。**机器核验**（`python3 build/b6r2/table_check.py`）：两份目标文档与本报告的「块列数不一致处」为 **6 / 0 / 0**，其中那 6 处（`convergence_rule_gaps.md` 的既有块）在 **HEAD 基线上逐条相同** ⇒ **本轮新引入 = 0**（既存项，非本轮造成）。
- [x] **行数不变**：两份目标文档落盘前后行数均不变（`convergence_rule_gaps.md` 505 行 / `convergence_pure_impl.md` 323 行）⇒ **不移动任何行号**（与范围实测件 §6-④ 的风险相反：本轮**不制造**新的陈旧引用）。
- [x] **规模上限**：单轮 **2 个文件**（+1 报告）· 单文件**增量 0 行**（全部为行内追加）⇒ 远低于「单文件 ≤ 300 行」。
- [x] **写面纯净**：`git status --porcelain` 中本轮只新增/修改 **3 个 own 面文件**；未触碰登记册 / `D-10-dense-rulings.md` / `queue.json` / `inflight_allowlist.txt` / `include/**` / `src/**` / `tests/**` / `tools/**`。
- [x] **无 git 写操作**：未执行 `add` / `commit` / `push` / `restore` / `checkout` / `stash` / `clean` / `reset`（仅只读 `status` / `log` / `show` / `diff --numstat` / `rev-parse`）。
- [x] **量具不进仓**：普查与探针脚本全部落在 `build/b6r2/`（`build/` 已 gitignore）⇒ 不新增仓内文件；与范围实测件同做法。

---

## 5. 未能实测 / 存疑 / 未完成（**不掩盖**）

**① 规模口径与派工单不符（已按更全的一侧落盘）**：派工单写「共 6 处（`convergence_rule_gaps.md` 5 处 + `convergence_pure_impl.md` 1 处）」；范围实测件 §2 与本轮实测均为 **6 组 / 7 处**（`convergence_rule_gaps.md` 6 处：组 19 占 2 处，其余 4 组各 1 处）。本轮**按 7 处全覆盖**（同一引用在两处出现 ⇒ 两处都要补，否则其中一处仍误导读者）；若负责人只批准 6 处，**可撤的最小单位 = 组 19 的第 2 处**（§5.3 表 `ARCLEN` 行的说明句）。

**② 本轮量具与登记册 §14.3 的聚合数不可直接比**：本轮量具给出 `GONE 39` / `DEFORMED_EXISTS 29`（当前树），登记册 §14.3 自报 `GONE 24`（或 §14.2 口径 26）/ `DEFORMED_EXISTS 11` ⇒ 差异来自三处：① **树状态**不同（新增 5 份未跟踪证据文件）② **HEAD** 不同（登记册测于 `9ab368b` / `49ced41`，本轮测于 `d5a07d9`）③ **基线与判据**不同（本轮：文档自述基线 commit，否则末次落库 commit；标识符序列判据要求**连续**）。**逐处桶级比对（本轮 7 处 vs 登记册 §14.2）**：**5 处桶级一致**，**2 处落在 `GONE` ↔ `DEFORMED_EXISTS` 边界**——`convergence_pure_impl.md` 的 `116-122`（本轮量具判 `GONE`，登记册判 `DEFORMED_EXISTS`：枚举底层类型落地在标识符流中插入了 `int` token ⇒ 本轮量具的**连续性**判据判不出）与 `convergence_rule_gaps.md` 的 `41`（本轮判 `DEFORMED_EXISTS`，登记册判 `GONE`：rev2 记录行的行区间数字变了 ⇒ 本轮量具的**标识符序列**判据判得出）。⇒ **两处都是「判据分界」差异，不是事实差异**（两处均一致认定「指针已失效」）。**未裁定**：以谁的判据为准 ⇒ 交负责人。

**③ `convergence_rule_gaps.md` 的 §10.3 测量时刻是未提交工作树态**：该态**无 commit 可查** ⇒ 只能用「`b88f1da` + 插入 HEAD 的 rev3 变更记录（7 行）」重建，并用本文自身 15+ 处引用交叉验证（全部吻合）。⇒ **该基线是重建态、非提交态**；若后续该头再改，重建态须重做。

**④ `convergence_pure_impl.md` 的基线无 commit 号**：只能实测到「与之一致的历史态」=`1a56bfc` 等三提交共享态（该态下枚举 70-86、`XfDominantDof` 116-122）⇒ **不能证明成稿时刻恰为该提交**，只能说「与本文两处引用逐字吻合的最早一致态」。

**⑤ 未做的事（按职责边界，非遗漏）**：**未改指**任何一处引用（B1 档裁定禁止）· **未在登记册追加 §16**（负责人写面）· **未 `git add` / `commit`**（负责人统一做）· **未核 `include/**` 之外的其它被引文件**（本轮 7 处全部指向 `Convergence.h`，`Sparse.h` 不在本轮范围）· **未重跑仓内门禁**（本轮只改 `.md` 散文，不触代码面；门禁由负责人统一跑）。

**⑥ 本报告文件自身带入 7 处「原引用串镜像」命中**：交付要求「原引用（逐字）」⇒ 报告内逐字引用了 **7 个**被引串（各 1 处，`93` 出现 2 次）⇒ 全库命中数 **+7**。**实测这 7 处被归入 `AT_SAME_LINE`（155 → 162），`GONE` / `DEFORMED_EXISTS` 计数不变（39 / 29）** ⇒ **不新增任何缺陷**（原因：报告自述基线即当前 HEAD ⇒ 镜像引用指向的仍是同一内容）。§3 的主读数**均已排除本报告**（`--exclude b6_round2_report.md`），以便与落盘前同口径可比。

**⑦ 并行写者观测（非本轮造成，仅记录）**：测量期间 `docs/DEFECTS/D-10-dense-rulings.md` 处于**已修改**状态（工作树 1 306 391 字节，既不等于负责人所述落库后 1 306 423，也不等于落库前 1 278 064；`git status` 显示 `MM` = **已暂存 + 未暂存**并存），`docs/BACKLOG/queue.json` 亦为已修改 ⇒ 疑似被部分回退或再次编辑；**本轮未触碰这两个文件，也未执行任何 git 写操作（含 `git add`）**，按纪律**只报告、不回退**。

---

## 6. 复算命令全文（WSL；Windows 侧 `python` 不可用）

```bash
# 0) 前提
cd /mnt/e/MiniMax/XF

# ① 落盘前读数（被修改过的文档改读 HEAD 版本；只读 git show，不改工作树）
python3 build/b6r2/survey.py --use-head-copies --exclude b6_round2_report.md > build/b6r2/before.txt 2>&1

# ② 落盘后读数（工作树）
python3 build/b6r2/survey.py --exclude b6_round2_report.md > build/b6r2/after.txt 2>&1

# ③ 逐字节比对（唯一差异应是首行 MODE 自述行）
diff -u build/b6r2/before.txt build/b6r2/after.txt        # 期望：仅第 1 行 MODE
tail -n +2 build/b6r2/before.txt > /tmp/b2.txt
tail -n +2 build/b6r2/after.txt  > /tmp/a2.txt
diff -u /tmp/b2.txt /tmp/a2.txt && echo IDENTICAL         # 期望：IDENTICAL
md5sum /tmp/b2.txt /tmp/a2.txt                             # 期望：两者同为 574a2e151e5591b759037a9f850eb0fd

# ④ 一次性跑完「前 → 后 → 比对」
bash build/b6r2/run_before_after.sh

# ④' 落盘后**含本报告文件**的全量读数（§3 参考行）
python3 build/b6r2/survey.py

# ④'' 交付自检（纯插入证明 · 编码 · 行数 · 写面）
bash build/b6r2/verify_delivery.sh

# ⑤ 头文件历史态 / 重建态 / 目标行与 HEAD 区间逐字锚点
bash build/b6r2/probe_hist2.sh      # 逐 commit 打印关键符号位置
bash build/b6r2/probe_recon2.sh      # 重建 rev3 态并复核 15+ 锚点
bash build/b6r2/probe_sites.sh       # 目标行逐字 + HEAD 各被引区间逐字
bash build/b6r2/probe_wt.sh          # 工作树 vs HEAD blob（md5 / CR / BOM）

# ⑥ 编码与行数自检
for f in docs/DEFECTS/evidence/convergence_rule_gaps.md \
         docs/DEFECTS/evidence/convergence_pure_impl.md \
         docs/DEFECTS/evidence/b6_round2_report.md; do
  printf '%s lines=%s CR=%s ' "$f" "$(wc -l < "$f")" "$(grep -c $'\r' "$f")"
  printf 'BOM=%s FFFD=%s\n' "$(head -c 3 "$f" | od -An -tx1 | tr -d ' ')" "$(grep -c $'\xef\xbf\xbd' "$f")"
done

# ⑦ 写面纯净度（只读）
git -c core.quotePath=false status --porcelain
```

**量具指纹**（可核对所用脚本未被替换）：`build/b6r2/survey.py` md5 = `a6ac3c99c6381d6aafac3e155d30ec0c` · `before.txt` md5 = `1f5a5d4f5918b714f5ab13600a30aa41` · `after.txt` md5 = `2cd20b6ce4b47eb3228884748d6158ce`（二者首行 MODE 不同，去掉该行后同为 `574a2e151e5591b759037a9f850eb0fd`）。

**量具源码位置**：`build/b6r2/`（`build/` 已 gitignore ⇒ **不进仓**，与范围实测件 `build/b6scope/` 同做法；脚本为一次性量具，可按 §3 口径与 §6-① 命令重建）。
