# L8 ↔ L9 层依赖冲突：`XfCycleSpectrum` 的落位（裁定 138）

> **D-10 裁定 138 裁定依据**（2026-10-21）· 证据全部为本轮**实测**（WSL Ubuntu-26.04）。
> 基准 commit 见各条「证据」行。

## 1. 冲突陈述

- 循环历程载体 `XfCycleSpectrum` 落在 **L9**（`include/XF/Post/Result.h` rev4）——
  依据是 `14 篇` G-1 缺口表逐字写的「**L9 结果模型新增 `XfCycleSpectrum`（追加类型）**」。
- 预想的**消费方**是 **L8** 疲劳族（`include/XF/Solver/Fatigue.h` 的 `XfFatigue_Life` 主入口）。
- L8 头 include L9 头 ⇒ **向上依赖** ⇒ `tools/depscan.py` 的 **D001 判红**。

## 2. 实测（负责人亲自复核 · 不采信组员转述）

| 项 | 实测 |
|---|---|
| `depscan.py` 的 D001 判据 | `if dlayer > own` ⇒ **L8 依赖 L9 判红** |
| L8 头 include `XF/Post/` 的处数 | **0**（`grep -rn 'XF/Post/' include/XF/Solver/`） |
| `xf_solver` 的链接 | `xf_linalg xf_mesh xf_field xf_core` ⇒ **不链 `xf_post`** |
| `xf_post` 的链接 | `xf_math xf_mesh xf_field xf_core` ⇒ **不链 `xf_solver`** |
| `Fatigue.h` 的 6 个入口里**有循环历程输入**的 | **0 个**（取证组员实测：族侧接线实为「从零写族」） |

⇒ ⇒ **冲突今日未显现**，且**今天没有消费方** ⇒ 冲突是**条件性**的：
只在「给 `XfFatigue_Life` 加循环历程输入」那一刻才成立 ⇒ ⇒ 而那一步
**本身就是公共面变更**，且**已被** `FATIGUE-FAMILY-RULING`（裁定 138 的前置）阻塞。

## 3. 三个候选方案的裁定

### (a) **载体下沉到 L8** —— ✅ **采纳**

新建公共头 `include/XF/Solver/CycleSpectrum.h` 承载 `XfCycleSpectrum` +
`XfCycleSpectrumKind` + `XfCycleCountMethod`；`include/XF/Post/Result.h`
改为 **include** 它 ⇒ **L9 → L8 是向下依赖（允许）** ⇒
- `Fatigue.h`（L8）include 它 ⇒ **L8 → L8（层内）** ⇒ 允许；
- **单一真源保持**（只有一份类型定义，**没有第二份表示**）；
- 结果模型侧**照旧持有该类型** ⇒ 对宿主/结果库的**语义零变化**。

### (b) `Fatigue.h` 用 L8 本地表示承载循环历程 —— ❌ **否决**

⇒ 那是**同一件事的第二份表示** ⇒ 违反「唯一实现 / 不引入第二真源」纪律 ⇒
且要长期维护两套转换 + 一致性校验。

### (c) 让 L8 收 `void*` + 长度 —— ❌ **否决**

⇒ 破坏类型安全；与 XF 公共面「不透明类型只经指针传递」的纪律冲突；
且**等于把责任推给调用方**（调用方要自己知道内存布局）⇒ 不可接受。

## 4. 执行时机（裁定）

⇒ **不立即下沉** ⇒ 与**批 C**（`XfFatigue_Life` 的公共面变更）**合一批**执行。

**理由**：① 避免为「将来」提前动公共面；② 批 C 本来就要改 `Fatigue.h`
（加循环历程输入）⇒ ⇒ **两个公共面变更合成一批 ⇒ ABI 一次重基线**
⇒ ⇒ 破坏性变更批次从 2 次降到 1 次。

⇒ ⇒ 在此之前：`Post/Result.h` rev4 的类型落位**不动**（保持 L9）⇒
⚠ **反向风险**：此期间任何按 rev4 落位（L9）的实现都要在批 C 返工 ⇒ 已登记。

## 5. ⚠ 本轮新核的两条 ABI 事实（我起草时先写错了一处 ⇒ 复核后订正）

### 5.1 ABI 基线**按头分组** ⇒ 类型换头**不是**「快照逐字不变」

`docs/ABI/XF_0.2.0-abi.txt` 用 `# include/XF/<头>` **注释行**给条目分组 ⇒ ⇒
类型换头 ⇒ **`FN`/`EN`/`FL` 条目逐字不动**，但**分组头注释改变** ⇒ ⇒
基线**必须同批重基线**（**条目数与条目内容不变**，仅分组变）。

⇒ ⇒ **不构成**「破坏性变更」⇒ 但**不得**据此说「ABI 快照逐字不变」
⇒ ⇒ **我起草时先写成了后者 ⇒ 复核后订正**（本节即为其订正）。

### 5.2 `EN` 条目**含枚举成员的尾随注释** ⇒ **注释也是契约**

实测条目形如：

```
EN XfCycleSpectrumKind.///< **未声明**（0 不代表"默认"；同 `Post/Derived.h` 纪律）
```

⇒ ⇒ ⇒ **冻结头的枚举成员尾随注释是 ABI 条目的一部分** ⇒ ⇒
**改枚举成员的尾随注释 = ABI 变更** ⇒ ⇒ ⇒
冻结头里**只能改文档块**（`@brief` / `@note` / 盒式头散文），
**不能改枚举成员行**。

⇒ ⇒ 本轮 `Result.h` rev4 的改动**全部落在文档块与盒式头** ⇒ ⇒
`abi --check` **2626 条一致**即为证。

⇒ ⇒ **登记**：`ABI-ENUM-COMMENT-IN-SNAPSHOT`（此前未在台账写明 ⇒ 纪律缺口）。

## 6. 下沉施工清单（供批 C 批次使用）

1. 新建 `include/XF/Solver/CycleSpectrum.h`（盒式头 8 字段 · 行宽 ≤ 120 ·
   第 5–40 行注释 ≤ 100 · `structSize` 首字段 · **不带 `status`**）；
2. `include/XF/Post/Result.h` 删除该类型的定义（rev4 → rev5 · **纯散文 + 类型搬移**）
   并改为 include 新头 ⇒ **导出清单**少 3 个符号 ⇒ `plancheck` **P005/P006 双向**
   须同步（**改标题 ⇒ 门禁对三块表失明** ⇒ 只改清单、**保留块标题**）；
3. `include/XF/Solver/Fatigue.h` include 新头 ⇒ L8 侧可用；
4. `tests/Unit/Post/TestResultModel.cpp` 的 include 同步（**断言数应不变** ⇒
   若变 ⇒ 说明搬移改了什么 ⇒ 必须查清）；
5. `docs/ABI/XF_0.2.0-abi.txt` **同批**重基线（条目数不变、**分组**变）；
6. `docs/DEFECTS/evidence/family_name_list.md` 的族表块**重生成**（族/成员归属的头变了
   ⇒ 族表行里的**头路径列**会变 ⇒ 必须重生成 ⇒ 不可手改）；
7. ⚠ `include/XF/Solver` 目录扇出 **16 → 17** 个文件（软阈 12 · 只告警）⇒
   与目录树治理一并处置（**不夹带**进本批）。

**关联**：`include/XF/Post/Result.h`（rev4）· `include/XF/Solver/Fatigue.h` ·
`tools/depscan.py`（D001）· `tools/abi.py` · `txt/XF/14_疲劳与寿命设计.md`（G-1）·
`docs/DEFECTS/evidence/fatigue_family_wiring.md`（925 行）· `docs/BACKLOG/queue.json`。
