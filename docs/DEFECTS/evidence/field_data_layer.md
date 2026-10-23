<!--
  文件:   docs/DEFECTS/evidence/field_data_layer.md
  模块:   docs/DEFECTS/evidence（缺陷证据快照）
  职责:   队列项 `ARCH-FIELD-DATA-LAYER` 的**调研结论**（纯调研 · 未改任何实现）：
          `XfField_Data` 的层归属测绘 · 两条候选方案 · ABI 判定 · 建议与反向风险
          ⚠ **只出建议 + 依据 + 反向风险，架构裁定权在负责人**
  版权:   Copyright (c) 2026 XF Project, Apache-2.0
  说明:
      本件**推翻**了本项的登记前提（详见 §2）：盘上**不存在**「声明在 L0、实现在 L4」
      的错位 —— `XfField_Data` 的**声明与实现同在 L4**。本项真正要处置的是
      **散文漂移**（不变量 12「诚实优先于体面」），不是架构错位。
      ⇒ ⇒ 建议方案 B（维持现状 + 订正 3 处散文/台账）⇒ ⇒ **不动公共头**
      ⇒ ⇒ **不触发 ABI 重基线** ⇒ ⇒ **不推迟 `ELEM-BEAM-CONTRACT-BATCH` 合批窗口**。

      ⚠ **读范围偏离声明（诚实披露）**：本单 readScope 只列 5 处。为完成交付项
      ①（调用点清单）、③（ABI 判定）、④（ADR-0025 口径），另做了以下**窄范围**
      grep / 窄读（**均未通读大文件**）：
        · `include/XF/Field/Field.h`（grep 命中声明行 + 头注散文）
        · `docs/ABI/XF_0.2.0-abi.txt`（grep + 窄读 79-83 / 318-322）
        · `docs/BACKLOG/queue.json`（窄读本项 7439-7461 + `ELEM-BEAM-CONTRACT-BATCH`）
        · `txt/XF/21_架构决策记录.md`（grep「XfField_Data」，未通读）—— ADR-0025/0026 正文
        · `txt/XF/22_…冻结计划.md`（grep，未通读）· `txt/XF/18_…覆盖矩阵.md`（grep，未通读）
        · `tests/CMakeLists.txt`（窄读 40-61）· `tests/Unit/Field/TestFieldCore.cpp`（grep）
        · `tools/depscan.py` / `tools/gen_stub.py` / `tools/abi.py`（grep + 窄读，判据语义）
        · `docs/DEFECTS/evidence/README.md`（读前 30 行，体例）· `doc_fake_field_name.md`（grep）
-->

# ARCH-FIELD-DATA-LAYER —— `XfField_Data` 层归属调研

> **性质**：纯调研（未改任何 `src/` · `include/` · `tests/` · `CMakeLists.txt`）· 架构级 ⇒ **建议由负责人裁定**。
> **实测日期**：2026-10-23（WSL `/mnt/e/MiniMax/XF`）· 行号以当日盘面为准，复算命令见 §8。

---

## §0 结论摘要

| 项 | 结论 |
|---|---|
| ★ 本单前提 | **不成立** —— 盘上**不存在**「`XfField_Data` 声明在 L0、实现在 L4」的错位（§2） |
| 实际状态 | 声明（`include/XF/Field/Field.h:126`，L4）与实现（`src/Field/Field/FieldCore.cpp:64`，`xf_field` target，L4）**同层 ⇒ 自洽** |
| 真正待处置 | **散文漂移**（3 处）：D-10 裁定 218 ③「事实」栏 · `FieldCore.cpp:55-57` 头注 · `queue.json` 本项标题与备注 |
| 建议 | **方案 B（承认属 L4 = 维持现状 + 订正散文/台账）** |
| 公共面变更 | **零**（不动任何公共头）⇒ ⇒ 不触 ADR-0016 |
| ABI 重基线 | **不触发**（实测 `abi.py --check` rc=0，快照一致）⇒ ⇒ **不推迟 `ELEM-BEAM-CONTRACT-BATCH` 合批窗口** |
| 本单真实产出 | 一份**依据链**（让负责人 30 秒内复核「前提为何不成立」）+ 一份**订正清单** |

---

## §1 现状测绘（交付项 ①）

### 1.1 声明 · 实现 · target · 依赖方向

| 维度 | 实测事实 | 证据 |
|---|---|---|
| **声明位置** | **L4**：`include/XF/Field/Field.h:126` —— `XfStatus XfField_Data(XfField field, const void** data);` | grep（`XfField_Data` 命中 4 处：`:36` `:41` `:56` `:126`，`:126` 是唯一定义处） |
| **L0 公共头导出** | `include/XF/Core/Field.h` 导出 **4** 个入口：`XfField_View`(`:79`) · `XfField_ViewMut`(`:99`) · `XfField_BindData`(`:119`) · `XfField_UnbindData`(`:128`) ⇒ ⇒ **不含 `XfField_Data`** | 全文读（134 行） |
| **L0 头里的 `XfField_Data`** | **唯一 1 处是散文**，且内容恰好是「它住在 L4」：`:15-17`「而取数器 `XfField_Data` 住在 L4（`include/XF/Field/Field.h`）⇒ L2 include 它就是**依赖向上**」 | grep + 全文读 |
| **实现位置** | `src/Field/Field/FieldCore.cpp:64-69`（**该文件只实现这一个函数**） | 全文读（71 行） |
| **实现所属 target** | `xf_field`（`src/CMakeLists.txt:200-205` SOURCES 含 `Field/Field/FieldCore.cpp`；`:207` `XF_LAYER=4`） | grep |
| **L0 侧对应实现** | `src/Core/Service/Field.cpp`（`xf_core`，`src/CMakeLists.txt:49`；`:54` `XF_LAYER=0`）—— 实 `XfField_View`(`:222`) · `ViewMut`(`:256`) · `BindData`(`:290`) · `UnbindData`(`:305`) | grep |
| **依赖方向** | `target_link_libraries(xf_field PUBLIC xf_mesh xf_core)`（`:206`）⇒ ⇒ **L4 → L0 向下，合法**；**反向不存在** | grep |
| **层号事实源** | `tools/depscan.py` 的 `LAYERS` 表（`:17-20` 明写「层号表的唯一事实源是本文件的 `LAYERS`，不是 include 目录名」）⇒ ⇒ `src/Core/Service/` 归 L0 靠表而非目录名 | grep |
| **D001 判据** | 「依赖向上（dep 属 L{dlayer} > 本文件 L{own}）」⇒ ⇒ **L0 的源文件 include L4 的头 ⇒ 判红**（`tools/depscan.py:99-104`） | grep |
| **ABI 基线归属** | `docs/ABI/XF_0.2.0-abi.txt:320-322`：`# include/XF/Field/Field.h` 段内 `FN XfStatus XfField_Data(XfField field, const void** data);` ⇒ ⇒ **基线也把它归在 L4**；L0 段（`:79-83`）4 个 `FN`，**无 `XfField_Data`** | grep |
| **ADR 正文口径** | ADR-0025 **背景**（`txt/XF/21_…:1027`）：「`XfField` 的数据访问器 `XfField_Data` **只存在于 L4**（`include/XF/Field/Field.h:111`）」；ADR-0026 **通道表**（`:1129`）：检查通道 = 「`XfField_Data`（**L4，转发**）」，计算通道 = 「`XfField_ViewMut`（L0）」 | grep |
| **22 篇台账口径** | B-14（`txt/XF/22_…:285`）已闭合，落点写明「L4 转发 `include/XF/Field/Field.h:126` `XfField_Data`」⇒ ⇒ **台账与盘面一致** | grep |
| **18 篇口径** | F9-01（`txt/XF/18_…:468`）把 `XfField_Data` 与 `XfFieldSpec`/`XfField_Create` **并列**（同属场族契约行）⇒ ⇒ **未被单列为 L0 入口** | grep |

### 1.2 它实际被谁调用（grep 调用点清单）

| 调用点 | 位置 | 性质 |
|---|---|---|
| **定义** | `src/Field/Field/FieldCore.cpp:64` | 唯一实现（转发 `XfField_View`，`:68`） |
| **单元测试（唯一调用方）** | `tests/Unit/Field/TestFieldCore.cpp` —— **11 处** `XfField_Data(` 调用（`:67 :85 :87 :88 :90 :92 :102 :104 :106 :170 :174`） | 行为锚（迁正前后不变） |
| **测试接线** | `tests/CMakeLists.txt:51-52` `xf_tests_field_core` 链 `xf_field`；`:48-50` 注释明写「本套件**依赖 L4** ⇒ 与 `xf_tests_field_view`（只依赖 L0）是**两条不同的通道**，不可合并」 | ⇒ 测试面**已按 L0/L4 分两条** |
| **生产代码调用方** | **零** —— `src/` 内除定义自身外**无任何调用**（`grep` 覆盖 `src/` 全树） | ⇒ 冻结面里的**窄接口**，当前**无生产使用者** |

**对照（L0 通道的真实使用者）**：`XfField_View` / `XfField_ViewMut` 被 **L2 六个文件 + L8 一个文件**调用 —— `Linalg/Oper/Oper.cpp:190,214` · `Linalg/Solve/Solve.cpp:1380,1390` · `Linalg/Iter/Iter.cpp:401,408` · `Linalg/Iter/IterKrylov.cpp:899,906` · `Linalg/Precond/PrecondRaw.cpp:217,223` · `Linalg/Precond/Precond.cpp:3888,3892` · `Solver/Coupled/CoupledFault.cpp:257,274`；`XfField_BindData`/`UnbindData` 被 `Linalg/Eigen/EigenAsym.cpp:318-319,327-328` 调用。
⇒ ⇒ **上层要的是 L0 的双通道（带长度 / 值类型 / 可写），不是 L4 的窄指针接口**。

### 1.3 它的数据来源（L0 语义）

- **唯一真相源 = L0 的登记表**：`XfField_BindData` 是「句柄 → 数据段」的**唯一写入点**（`include/XF/Core/Field.h:26-27,103-120`）；**拥有层（L4）**建场时登记、销场时注销。L0 无实体注册表 ⇒ 光有句柄不够 ⇒ 必须有映射（`:23-27`）。
- **登记表实现**：`src/Core/Service/Field.cpp` —— 固定容量 4096 条的开放寻址表 + 反向移位删除（不留墓碑）+ 自旋锁（ADR-0025 落地表，`21 篇:1094`）。
- **`XfField_Data` 的语义**：`FieldCore.cpp:64-69` —— **只转发指针**；长度与值类型由 L0 的 `XfField_View` 一并给出，但该入口的**冻结签名**没有这两个出参 ⇒ 传 `nullptr`。
- **生命周期**：视图随场销毁而失效（`Core/Field.h:34,74`）；解绑后再取数 ⇒ `XF_STALE_HANDLE`。
- **生产现状**：`XfField_Create`/`XfField_Destroy` 仍是桩 ⇒ **生产路径上尚无场被登记** ⇒ L2 句柄级入口此时返回 `XF_STALE_HANDLE`（**如实登记，非伪成功**，`FieldCore.cpp:21-27`）。

---

## §2 ★ 前提核对：任务简报 / D-10 裁定 218 ③ 与盘上事实的差异

**本项登记的前提**（`docs/BACKLOG/queue.json:7440`）：「`XfField_Data` 的**层归属错位** —— 声明在 `include/XF/Core/Field.h`（**L0**）而实现在 `src/Field/Data/Field.cpp`（**L4** `xf_field` target）」。
**盘上事实**：声明在 `include/XF/Field/Field.h:126`（**L4**），实现在 `src/Field/Field/FieldCore.cpp:64`（**L4** target）⇒ ⇒ **同层 ⇒ 无错位**。

**三条相互独立的反证**（任一条即可推翻前提）：

1. `include/XF/Core/Field.h` **全文 134 行**逐行读完，**无 `XfField_Data` 的声明**（导出 4 个入口，`:43` 导出清单亦不含它）；该文件里唯一 1 处 `XfField_Data` 是**散文**，且说的是「**它住在 L4**」（`:15-17`）。
2. ABI 基线 `docs/ABI/XF_0.2.0-abi.txt:320-322` 把 `FN … XfField_Data(…)` 归在 `# include/XF/Field/Field.h` **段内**（L0 段 `:79-83` 不含它）。
3. ADR 正文与冻结台账**都**说它在 L4：ADR-0025 背景（`21 篇:1027`）「**只存在于 L4**」；ADR-0026 通道表（`21 篇:1129`）「`XfField_Data`（**L4，转发**）」；22 篇 B-14（`:285`）「L4 转发 `include/XF/Field/Field.h:126`」。

**错判的来源（两个候选，均为「草案/能力」被读成「入口归属」）**：

- **来源 A（最可能）**：ADR-0025 **决策 1 的草案签名**（`21 篇:1044`）写的是
  `XfField_Data(XfField, const void** data, int64_t* nums, int32_t* valueKind)` ——
  **落地时改名并拆为两通道**（`21 篇:1093`：L0 入口实为 `XfField_View` + `XfField_ViewMut`；且 `XfField_DataMut` 这个草案名**至今不存在**，`docs/DEFECTS/evidence/doc_fake_field_name.md:543` 已把它记为「设计资料里的假名」）。
  ⇒ ⇒ 事后把 **ADR 的草案**当成**落地**来读，就会得出「`XfField_Data` 在 L0」。
- **来源 B**：实现文件头注「**取数能力**随 ADR-0025 下移 L0（`XF/Core/Field.h`）」⇒ ⇒ 这句描述的是**能力**（句柄→裸数据段的解析与登记，在 L0，**是真的**），不是**入口归属**；与 `XfField_Data` 属 L4（**也是真的**）并存 ⇒ ⇒ 两句都真，被读成一句。

**⇒ 结论**：本项**不需要架构裁决**；需要的是**散文订正**（不变量 12「诚实优先于体面」：公共头与台账散文必须描述**实现的事实**，不是意图）。这与 D-10 裁定 220 ⑩ 的先例同族：**负责人自己的归因被自己的实测证伪时，新增一条裁定订正，历史裁定行不改写**。

**须连带订正的 3 处（含本项自身）**：

| # | 位置 | 现文 | 性质 |
|---|---|---|---|
| 1 | `docs/DEFECTS/D-10-dense-rulings.md:4619`（裁定 218 ③「**事实**」栏） | 「其声明在 `include/XF/Core/Field.h`（L0 底座）⇒ ⇒ **实现位置与声明层次错位**」 | **事实错误**（须新增变更记录订正，历史行不改写） |
| 2 | `src/Field/Field/FieldCore.cpp:55-57`（头注变更记录） | 「⚠ **层归属错位不在本单裁决**：`XfField_Data` 的声明在 L0（`XF/Core/Field.h`）而实现在 L4」 | **散文漂移**（源文件自身陈述了假事实） |
| 3 | `docs/BACKLOG/queue.json:7440`（本项 title）· `:6856`（`CLEANUP-ORPHAN-DATA-STUB` 备注） | 同款错误表述 | **前提失效**（本项可结案为「前提不成立 ⇒ 转散文订正」） |

**另发现 2 处**（顺带订正，**均属散文、不涉公共面语义**）：
- `21 篇:1095`（ADR-0025 落地表）写「真实实现落 `src/Field/Data/Field.cpp`」⇒ ⇒ **路径已过时**（本轮已迁到 `src/Field/Field/FieldCore.cpp`）。
- `21 篇:1028` 引用 `include/XF/Field/Field.h:111` ⇒ ⇒ **行号已漂移**（现为 `:126`，该头 rev3 增依赖所致）。

---

## §3 候选方案（交付项 ②）

> **两条方案的共同前提**：ADR-0016「已冻结头只增不改」；`include/XF/Field/Field.h` 属 **B2 已冻结**接缝契约（`22 篇:64,92,389`）⇒ ⇒ **从该头移走任何声明都是破坏性变更**。
> **共同工具口径**：`tools/abi.py` 的快照按公共头 `sorted(rglob("*.h"))` 逐头分组生成（`:325-327`）；`--check` 先判 `old == cur` 才 rc=0（`:1196-1197`），不等即打印差异并 `return 1`（`:1228`）⇒ ⇒ **声明换头 ⇒ `FN` 行换段 ⇒ 文本变 ⇒ rc=1 ⇒ 须 `--accept --force` 重基线**（默认拒绝覆盖已存在基线）。

### 3.1 方案 A：归位 L0

**A0（任务简报设想：实现搬进 `xf_core`，公共头不动）⇒ ❌ 不可行**

- **改法**：`src/Field/Field/FieldCore.cpp` → `xf_core`（如 `src/Core/Service/Field.cpp`），**声明仍在 L4 头**。
- **不可行的原因（硬约束）**：L0 的实现文件必须 `#include "XF/Field/Field.h"` 才能看到声明 ⇒ ⇒ **L0 文件依赖 L4 头 ⇒ `depscan` D001 判红**（`tools/depscan.py:99-104`：「依赖向上」）。
- **绕法（不建议）**：在 L0 源文件里写本地 `extern "C"` 影子声明 ⇒ ⇒ 产生**第二份声明真相**，违反「公共头是唯一声明处」，且与 `tools/ghostapi.py` 族的判定原则相悖 ⇒ ⇒ **判据只许变严，不走此路**。
- ⇒ ⇒ **A0 是「公共头不动」与「实现归位 L0」的矛盾体** ⇒ 真正的归位必须连声明一起搬（即 A1）。

**A1（可行，但须动公共头）**

| 维度 | 内容 |
|---|---|
| **改法** | ① `include/XF/Core/Field.h`（L0，**增**声明 ⇒ ADR-0016 合规）增 `XfField_Data`；② `include/XF/Field/Field.h`（L4，**删**声明 ⇒ **破 ADR-0016**）移除；③ 实现并入 `src/Core/Service/Field.cpp`（**跟 L0 既有惯例**，见下）；④ `src/Field/Field/FieldCore.cpp` 只余散文或删除 ⇒ ⇒ 须重跑 `gen_stub.py`（`src/Field/Field/Stub.cpp` 仍需留其余 7 桩；实测 `XfField_Data` **不在**生成桩里 ⇒ `src/` 内它只出现在 `FieldCore.cpp`） |
| **落位惯例（实测）** | L0 是 `include/XF/Core/*.h`（7 个）↔ `src/Core/Service/*.cpp`（7 个）**一一对应** ⇒ ⇒ **不要新造 `src/Core/Field/`**；`tools/plancheck.py` 无「镜像」字样 ⇒ 落位由「同名双份定义」这一硬伤约束（`gen_stub.py` 按**构建成员**判「真实实现」，`:526-543`） |
| **依赖方向** | L0 实现只用 L0 的 `XfField_View` + L0 的 `XfField` 句柄类型 ⇒ ⇒ **零新增层依赖**，**不触发反向依赖**；L4→L0 方向不变 |
| **影响面** | 公共面 **+1 −1**；`xf_core` SOURCES 不变（文件已在 L0 惯例目录）；`xf_field` 少一个实现文件 ⇒ ⇒ `xf_field` 的 SOURCES 换源须**原子**（沿用 `CLEANUP-ORPHAN-DATA-STUB` 的纪律）；测试：`unit_field_core` 改链 `xf_core`（不再依赖 L4）；`unit_field_view` 与它**仍不可合并**（前者测 L0 登记语义，后者测转发） |
| **ABI 影响** | **触发重基线**：声明换头 ⇒ 快照 `FN` 行换段 ⇒ `abi.py --check` rc=1 ⇒ 须 `--accept --force`；**符号集合不变**（签名逐字相同），变的是**归属头段** ⇒ ⇒ 且删除动作本身进 `BREAKING-CHANGES` |
| **迁移步骤** | 公共头**双改同一提交** → 实现搬移 → `gen_stub.py --check` → `abi.py --accept --force` → `depscan.py` → 全量 ctest → `22 篇` B1/B2 同步（**`Core/Field.h` 目前不在 B1 列表**，`22 篇:91`）→ `21 篇` ADR-0025/0026 口径同步 → `18 篇` F9-01 同步 |
| **回滚方案** | 声明搬回 L4 头 + 实现搬回 `src/Field/Field/FieldCore.cpp` + **再次 `--accept` 重基线** ⇒ ⇒ **回滚不是零成本**（要再改一次快照） |
| **反向风险** | ① **破 ADR-0016**：从已冻结 B2 头**删除**公开入口 ⇒ 须负责人明确批准 + 升 minor；② ★ **侵蚀 ADR-0026 的双通道分域**：把「只读窄接口」（无长度/值类型）上移到 L0 ⇒ ⇒ 会诱导 L2/上层改用它 ⇒ ⇒ 丢掉 `ViewMut` 的**可写**通道 ⇒ ⇒ 与 ADR-0023/0026 的看守（L015 + 单测）语义打架；③ 22 篇 B-14 的「✅ 已闭合」落点行号全变；④ 回滚成本高（两次重基线） |

### 3.2 方案 B：承认它属 L4（= 维持现状 + 订正散文/台账）

| 维度 | 内容 |
|---|---|
| **改法** | **不动任何代码与公共头**；只订正 §2 表中的 3 处（含本项自身）+ §2 末尾 2 处顺带项（`21 篇` 的路径/行号）。另可在 `include/XF/Field/Field.h` 头注补一句「L0 提供能力与登记（`Core/Field.h`），L4 提供业务窄接口 `XfField_Data`」以防再犯 |
| **影响面** | **公共面零变更** ⇒ 零 ABI 变更 ⇒ 零 `gen_stub` 变更 ⇒ 零测试接线变更 ⇒ 只改散文/台账 ⇒ ⇒ **不进 `ELEM-BEAM-CONTRACT-BATCH` 合批窗口** |
| **ABI 影响** | **无**：`docs/ABI/XF_0.2.0-abi.txt:322` 的 `FN` 行逐字不变 ⇒ `abi.py --check` 仍 rc=0（实测：快照一致，版本 0.2.0，2688 行 / 2213 条条目） |
| **迁移步骤** | 改散文/台账（**同一提交**，5 处）→ `python3 tools/lint.py --root .`（散文格式）→ `python3 tools/ruling_ref_check.py --root .`（台账引用不悬空）→ `python3 tools/depscan.py --root .`（确认仍 0 处）→ `python3 tools/abi.py --check --root .`（确认仍 rc=0）→ 本项结案（前提不成立 ⇒ 转「散文订正」小单） |
| **回滚方案** | `git revert` 单提交；**零快照影响**（ABI 逐字节不变）⇒ ⇒ 回滚成本 ≈ 0 |
| **反向风险** | ① 「承认属 L4」若被**误读**成「L0 没有取数能力」⇒ ⇒ 必须在同一处同时写明 L0 的双通道（`View`/`ViewMut`/`BindData`）才是能力侧 ⇒ 否则同类错判会再犯；② `XfField_Data` 是冻结面里的**零生产调用方**窄接口 ⇒ 长期看是「冻结面里的死入口」⇒ 若将来要删，须走 ADR-0016 的正式弃用流程（**不在本项范围**）；③ 散文订正属「**台账的变更记录**」（历史行不改写）⇒ 体例须照裁定 220 ⑩ 办 ⇒ ⇒ 台账 diff 稍大 |

---

## §4 ★ ABI 判定（交付项 ③）

**问：是否触发 ABI 重基线？⇒ 会推迟 `ELEM-BEAM-CONTRACT-BATCH` 的合批窗口多久？**

| 方案 | 触发重基线？ | 依据 |
|---|---|---|
| **B（建议）** | **否** | 公共头零变更 ⇒ 快照逐字节不变 ⇒ `abi.py --check` rc=0（**实测**：快照一致 · 0.2.0 · 2688 行 / 2213 条条目） |
| A0（简报设想） | 不适用 | 不可行（D001 判红），见 §3.1 |
| A1（真·归位 L0） | **是** | 声明换头 ⇒ `FN` 行换段 ⇒ `old != cur` ⇒ rc=1 ⇒ 须 `--accept --force`（`tools/abi.py:1196-1197,1228`） |

**合批窗口的影响（定性可判，定量不可得）**：

- 方案 B ⇒ ⇒ **不推迟** ⇒ 队列表「若结论是『归位 L0 且需动 `include/XF/Core/Field.h`』⇒ ⇒ **必须并入该合批窗口** ⇒ ⇒ **本项结论会推迟该合批**」这条**前提不成立** ⇒ ⇒ **前提性风险解除**。
- 方案 A1 ⇒ ⇒ 该合批项 `ELEM-BEAM-CONTRACT-BATCH`（`queue.json:7370-7372`）**本身就要做一次 ABI 重基线 + BREAKING-CHANGES + minor 0.2.0→0.3.0** ⇒ ⇒ A1 的重基线是**搭车**（不新增一次重基线），但**公共头删除 + BREAKING-CHANGES 条目 + 22/18/21 篇同步**要落在同一批 ⇒ ⇒ **该批工作量增加**。
- ⚠ **「推迟多久」的具体时长：不可得** —— ① 仓库**无**「合批窗口」的排期日历；② 该合批项当前 `status = "blocked"`（`queue.json:7372`）⇒ ⇒ **本项不构成它的关键路径** ⇒ ⇒ 只能给定性结论（方案 B ⇒ 不推迟）。

---

## §5 建议（交付项 ④）

**建议：采纳方案 B —— 承认 `XfField_Data` 属 L4（现状即自洽），并把本项结案为「前提不成立 ⇒ 转『散文订正 + 台账订正』」；不改任何公共头、不跨 target。**

**三条最强依据**：

1. **盘上事实：错位不存在。** 声明（`include/XF/Field/Field.h:126`，L4）与实现（`src/Field/Field/FieldCore.cpp:64`，`xf_field` target，L4）**同层**；`include/XF/Core/Field.h` 全文 134 行**无该声明**（其唯一 1 处提及是散文，且明说「住在 L4」）；ABI 基线 `:320-322`、22 篇 B-14、ADR-0025 背景与 ADR-0026 通道表**四路旁证一致**。⇒ ⇒ **要裁决的对象不存在**。
2. **错判来源可定位，且 ADR 已给出正确分层口径。** ADR-0025 的**决策 1 是草案**（`21 篇:1044` 拟叫 `XfField_Data`），**落地时改名并拆成 L0 双通道**（`21 篇:1093`）；ADR-0026 明确「检查通道 = `XfField_Data`（**L4，转发**）/ 计算通道 = `XfField_ViewMut`（**L0**）」（`:1129`）⇒ ⇒ **现行正本口径本就把它定位在 L4** ⇒ ⇒ 本项实为**散文漂移**（不变量 12），不是架构缺口。
3. **代价不对称，且 A 的真实收益 ≈ 0。** B = 零公共面变更 / 零 ABI 漂移 / 不推迟合批 / 回滚近零成本；A1 = **删除冻结 B2 头的公开入口**（破 ADR-0016）⇒ 一次重基线 + 一次 BREAKING-CHANGES + 三篇台账同步 ⇒ ⇒ 且 A 唯一能带来的收益「让 L2 能调 `XfField_Data`」**已被 ADR-0026 的 L0 双通道满足**（实测：L2 六个文件 + L8 一个文件全部走 `XfField_View`/`ViewMut`；`XfField_Data` 的生产调用方 = **零**）⇒ ⇒ **不划算**。

**什么条件下应改选方案 A1**（任一成立即重新评估）：

- 负责人决定让 `XfField_Data` 成为**上层可直接调用的正式窄接口**（而非只保留 L0 双通道）⇒ 则须 A1，并接受：冻结头删除（ADR-0016 例外批准 + 升 minor）+ ABI 重基线 + 并入合批窗口。
- `XfField_Data` 的语义要**扩展**（如加入长度 / 值类型出参）⇒ 那它更像 L0 能力而非 L4 窄接口 ⇒ 此时才值得上移，且**上移应做成 L0 新入口（只增不删，旧入口留作弃用转发）**，而不是「搬家」。
- 出现「必须用旧签名、不可用 `View`/`ViewMut`」的硬需求（如既有外部代码只认 `XfField_Data(const void**)`）⇒ 同上，代价相同。

**顺带提示（不在本单范围，供负责人择期处理）**：`include/XF/Core/Field.h:110-111` 写「`XfField_BindData` **只应由拥有层（L4 Field）调用**」，而实测 `src/Linalg/Eigen/EigenAsym.cpp:318-319,327-328`（**L2**）在调用它 ⇒ ⇒ 散文与实践有落差（该文件语境未读 ⇒ 可能是自测夹具）⇒ 建议另立小单核对，不在本项。

---

## §6 对既有裁决的影响面（交付项 ⑤）

- **队列表的前提性风险解除**：`ARCH-FIELD-DATA-LAYER` 的 notes 写「若结论是『归位 L0 且需动 `include/XF/Core/Field.h`』⇒ ⇒ 那是公共面变更 ⇒ ⇒ **必须并入 `ELEM-BEAM-CONTRACT-BATCH` 的合批窗口**（**不得**单独落）⇒ ⇒ **本项结论会推迟该合批**」⇒ ⇒ **本项结论为方案 B ⇒ 前件不成立 ⇒ 不进合批窗口、不推迟合批** ⇒ ⇒ 建议负责人把本项 **结案为「前提不成立」**，并把订正工作拆成一个**只改散文/台账**的小单（**不跨 target、不动公共头** ⇒ ⇒ **不进合批窗口**）。
- **须连带订正的既有裁决 / 登记（5 处）**：
  1. `docs/DEFECTS/D-10-dense-rulings.md:4619` —— 裁定 218 ③ 的「**事实**」栏（**不得改写历史行** ⇒ 按体例**新增一条变更记录**并在同处标注订正，参照裁定 220 ⑩ 的做法）。
  2. `src/Field/Field/FieldCore.cpp:55-57` —— 实现文件头注的错位陈述。
  3. `docs/BACKLOG/queue.json:7440` —— 本项 title（前提失效 ⇒ 建议结案并改写）。
  4. `docs/BACKLOG/queue.json:6856` —— `CLEANUP-ORPHAN-DATA-STUB` 备注里的同款表述（**已完成项的历史备注** ⇒ 视体例决定是否只在 D-10 侧统一订正，避免改写已结案项的记录）。
  5. `txt/XF/21_架构决策记录.md:1095`（实现路径过时）+ `:1028`（行号过时）—— 顺带订正。
- **不需改的**：`include/XF/Core/Field.h`（内容正确，唯一 1 处提及反而是正确陈述）· `include/XF/Field/Field.h`（声明位置正确）· `docs/ABI/*`（归属正确）· `22 篇` B-14（结论与落点均正确；仅当采纳 A1 才需同步）· `18 篇` F9-01（并列写法正确）。
- ⚠ **本件尚未登记进 `docs/DEFECTS/evidence/README.md` 的索引表** —— 该文件**不在本单 `owns` 范围**（`owns` 仅 `docs/DEFECTS/evidence/field_data_layer.md`）⇒ ⇒ **请负责人在本项结案时一并登记**（索引体例：文件名 / 一句话主题 / 对应裁定编号 / 状态）。

---

## §7 不可得项（诚实登记）

| # | 不可得的内容 | 为什么不可得 |
|---|---|---|
| 1 | **本单前提的「原始实测出处」** —— 即「声明在 L0」这一判断**究竟由谁、何时、依据哪一行**作出 | 仓内只有**结果**（D-10 裁定 218 ③ 的事实栏），无**判据链**；§2 给出的是**最可能来源的推断**（ADR-0025 草案签名 / 头注「能力」措辞），**未实测**哪一处是实际来源 |
| 2 | **合批窗口的推迟时长（定量）** | 仓库无「合批窗口」排期日历；且 `ELEM-BEAM-CONTRACT-BATCH` 当前 `status = "blocked"` ⇒ 只能定性 |
| 3 | **A1 的实际工时与回归面** | 未做 A1 的副本实验（本单**不改任何实现**）⇒ 迁移步骤为**依据判据推演**，非实测工时 |
| 4 | `18 篇` F9-01 行的**列义**（第 4 列 `B4` 指什么） | 18 篇不在 readScope，只 grep 命中一行 ⇒ 未通读 ⇒ 不对其列义下结论（只断言：**它未把 `XfField_Data` 单列为 L0 入口**） |
| 5 | `src/Linalg/Eigen/EigenAsym.cpp` 中 `XfField_BindData` 调用的**用途语境** | 该文件不在 readScope ⇒ 是否为自测夹具待确认（见 §5 末段提示） |
| 6 | **`xref_anchor`（跨文档锚点普查）能否证明本件的 ~40 处 `file:line` 引用无漂移** | **工具按设计不适用**：其读数取自 `--commit` 钉住 commit 的 **git 对象**（`--help`：「读数取自 `--commit` 钉住 commit 的 git 对象 ⇒ **与工作树无关**」）⇒ ⇒ 本件**未提交** ⇒ ⇒ 不在扫描面 ⇒ ⇒ 本轮运行（commit `265be116`）**未覆盖本件** ⇒ ⇒ 该项判定**不可得**，须在本件提交后复跑（见 §8 ⑦） |

---

## §8 复算命令（WSL；仓根 `/mnt/e/MiniMax/XF`）

```bash
# ① 声明点（应只命中 L4 头的 :126 定义行 + 散文）
grep -n 'XfField_Data' include/XF/Field/Field.h include/XF/Core/Field.h

# ② 实现点与调用点（src 内应只命中 FieldCore.cpp；tests 内 11 处）
grep -rn 'XfField_Data' src/ tests/

# ③ 依赖方向（xf_field → xf_core）
grep -n 'xf_add_library(xf_core\|xf_add_library(xf_field\|target_link_libraries(xf_field' src/CMakeLists.txt

# ④ 门禁（本轮实测：dispatch rc=0 · depscan rc=0（0 处违规 + 1 处 D003 软阈告警）· abi rc=0）
python3 tools/dispatch.py --check
python3 tools/depscan.py --root .
python3 tools/abi.py --check --root .

# ⑤ ADR-0025 / ADR-0026 的层归属口径
grep -n 'XfField_Data' txt/XF/21_架构决策记录.md

# ⑥ 22 篇 B-14 落点
grep -n 'XfField_Data' txt/XF/22_接口先行与头文件冻结计划.md
```

```bash
# ⑦ 锚点普查（**须在本件提交后**再跑：该工具读数取自 --commit 钉住的 git 对象 ⇒ 跑工作树无效）
python3 tools/xref_anchor.py --root .            # 默认档（登记类只登记 ⇒ rc=0）
python3 tools/xref_anchor.py --root . --no-drift # 快档（跳过 X003 漂移判定）
```

---

## §9 变更记录

| 版本 | 日期 | 内容 |
|---|---|---|
| rev1 | 2026-10-23 | 初版（队列项 `ARCH-FIELD-DATA-LAYER` · 纯调研）：现状测绘 · 前提核对（**推翻登记前提**）· 方案 A（A0 不可行 / A1 代价大）与方案 B · ABI 判定 · 建议与反向风险 · 5 处订正清单。**未改任何 `src/` · `include/` · `tests/` · `CMakeLists.txt`** |
