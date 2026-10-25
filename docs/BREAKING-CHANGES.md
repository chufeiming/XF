# XF 0.1.0 → 0.2.0 破坏性变更公告

> **状态**：首版草案
> **基准 commit**：`907b1b1139f88c1cd1efdaa301902e2f85769254`
> **台账**：`docs/DEFECTS/D-10-dense-rulings.md`（下称「台账」）
> **面向读者**：在 XF 之外写宿主代码的工程师（调用 `XF_*` 公共入口、依赖返回码语义者）。
>
> **引用口径**：每条依据给出「**裁定号**（稳定锚点）+ **基线行号**（该 commit 下的行号，仅作辅助定位）+ **原话摘录**」。
> ⚠ 台账行号会随台账演进漂移 ⇒ **以裁定号为准**。复现方式：
> `git show 907b1b1139f88c1cd1efdaa301902e2f85769254:docs/DEFECTS/D-10-dense-rulings.md`
>
> **验证命令约定**：命令在仓库根执行；`<build>` 指 XF 的构建目录（CMake 预设 `dev` ⇒ `build/dev`）。

---

## 0. 总览：这次变更影响哪几类宿主

0.1.0 → 0.2.0 一共影响 **四类宿主**：

| 类别 | 条目 | 一句话 |
|---|---|---|
| **返回值语义变化** | **B-1**、**B-5** | 某些失败码的**严重级或存在性**变了 ⇒ 宿主按旧码分流（尤其把 MILD 当「可忽略的降级」）的逻辑**必须重写**。 |
| **契约形状变化** | **B-2**、**B-3** | 宿主**自己提供的回调 / 能力表**的形状被迫改写 ⇒ 旧写法会被**当场大声拒绝**（不会静默跑偏），但不改就一定失败。 |
| **路径与符号变化** | **B-4**、**B-6** | 公共类型的**所在头路径**会变 ⇒ 但**计划中、尚未执行**（B-6 随 0.2.0 同批 ⇒ **对宿主零破坏**：0.2.0 尚未发布）⇒ ⇒ **受影响者现在不必动**。 |
| **工作流影响** | **B-0** | 公共契约**没有变** ⇒ 宿主**无需改任何代码**；但依赖「改字段类型 / 维数不判红」这一宽松性的**工具链与流程**会开始判红。 |

**按「我要做多少事」读**：

- 只改**判断逻辑**（不动接口）⇒ 看 **B-1**、**B-5**；
- 必须改**自己的实现** ⇒ 看 **B-2**（预条件器能力表）、**B-3**（耦合回调）；
- **现在什么都不用做** ⇒ 看 **B-4**（计划中）；
- 只影响**流程 / 工具链** ⇒ 看 **B-0**；
- **要改 #include 路径** ⇒ 看 **B-6**（疲劳族循环历程载体下沉 · 0.2.0 同批 ⇒ 零破坏）。

> ⚠ 本公告只写**已取证的**七条。台账里其余条款（`RESERVED` 码、门禁治理、内部实现接线）**不构成宿主侧契约变化**，故不在此列。

---

## B-0｜ABI 门禁的基线格式强化（`FL` 采集口径 rev2）

**性质**：**不是公共契约变更** ⇒ 宿主**无需改任何代码**。
本条改的是 XF 仓内 G5 门禁（`tools/abi.py`）的**基线文本格式**与**检出能力**。

### 怎么坏

**宿主不会因为本条而坏**（公共面没动）。受影响的是**依赖门禁宽松性**的工作流：

- **旧口径（rev1）**：`FL` 条目**只记字段名** ⇒ 改**字段类型**、改**数组维数**、改**字段尾随行注释**这三类，**门禁看不见**。
- **新口径（rev2）**：`FL <名字> <类型>[<维数>] ///< <尾随注释>` ⇒ 这三类**现在会判红**。
- 实测四类新检出（旧 → 新）：改**类型** `int32_t→double` **绿 → 红**（`[字段·类型变化]`）· 改**维数** `[64]→[65]` **绿 → 红**（`[字段·维数变化]`）· 改**尾随注释** **绿 → 红**（`[字段·尾随注释变化]`）· 枚举型 `int32_t→XfEventKind` **绿 → 红**。
- **没有放松任何一项**：改名 / 顺序交换 / 增字段 / 删字段**仍判红**（且新版给出更准的类别标签，不再「打印 0 行」）。
- ⚠ **负控成立，但适用范围被 rev2 收窄**：**只有「字段行之外」的散文仍判绿**。
  - ✅ **仍绿**（实测 rc=0）：改**文档块**散文（A8）· 改**文件头说明段**散文（A9）· 改**非头文件**（A12）。
  - ❌ **判红**（实测 rc=1）：改**字段行**上的 `///<` 注释（A11 · rev2 **设计如此**）· 把字段行的 `///<` **换成** `/* 块注释 */`（A10 · 被记的注释消失）· 在字段行的 `///<` **之后追加** `/* 块注释 */`（A10b · 块注释被**吸进**被记的注释文本）。
  - ⇒ rev2 后 **1242 / 1242 条字段行都带 `///<`**（实测）⇒ ⇒ **「可自由改写的散文」只剩字段行之外的那一部分**。
  - ⇒ 精确表述：「块注释不记」只对「**独立的**块注释（不跟在 `///<` 之后）」成立。
- ⚠ **附带效应 ①**：改**字段尾随行注释**现在**也算** ABI 变更 ⇒ 任何**批量改注释**的脚本（格式化、拼写订正）都会撞红。
- ⚠ **附带效应 ②**：基线**体积 +67.9 %**（**基准 commit `907b1b1` 下**实测 **100 825 → 169 329 B**，增量 **+68 504 B**）⇒ 宿主若**自己拉取 / 缓存 / 分发**这份基线文本，下载与解析成本上升。
  其中 **56 335 B**（rev2 `FL` 段的 **68.3 %**）是**尾随注释** ⇒ ⇒ **若日后要瘦身，尾随注释是唯一的大头**（它承载的是治理成本、不是检出力）⇒ ⚠ **本公告按现状记**（末行「复审实测」为准）。
  ⇒ ⚠ **体积不是契约**：基线体积**随采集口径演进而变**（`rev3`「维数记解析值」落地后为 **169 371 B**）⇒ ⇒ **现行体积以 `wc -c docs/ABI/XF_0.2.0-abi.txt` 为准** ⇒ ⇒ 宿主**不要**把任何一次体积值当固定契约来缓存/分发策略。
- ⚠ **附带效应 ③**（诊断质量）：**48.8 % 的字段行（606/1242）没有 owner**（即**字段名在整个基线里不唯一** ⇒ 共 141 个名字被多个结构体共用）⇒ 改名 / 删除会被**同名项顶替** ⇒ 判红时**诊断为空**（工具打印 0 行）⇒ 这是**独立的诊断缺陷**，已登记为 `ABI-FL-OWNER-DIAG`，**尚未修** ⇒ 宿主若靠门禁输出定位问题，需知道这一条。
  ⇒ 反过来：**名字唯一、可直接定位的字段行 = 636 / 1242（51.2 %）**。

> **台账依据**
> - 裁定 149（L3568 采集口径）：「`FL <名字> <类型>[<维数>] ///< <尾随注释>` ⇒ **名字放最前**（rev1 唯一记的东西 ⇒ 放首位即「不可能因改格式而丢名字」）」
> - 裁定 149（L3570 四条新增检出）：「改**类型** `int32_t→double` ⇒ 绿 → **红**（`[字段·类型变化]`）· 改**维数** `[64]→[65]` ⇒ 绿 → **红**（`[字段·维数变化]`）· 改**尾随注释** ⇒ 绿 → **红**（`[字段·尾随注释变化]`）· 枚举型 `int32_t→XfEventKind` ⇒ 绿 → **红**」
> - 裁定 149（L3571 不放松 + 负控）：「**负控**：改散文 `@note` 块注释 ⇒ **绿**；改无关文件 ⇒ **绿**」
> - 裁定 149（L3572 体积）：「实测 **100 825 → 168 141 B（+66.7 %）**」⇒ ⚠ **该数字经复核后订正**（见下方「复审实测」行）⇒ **实测应为 100 825 → 169 329 B（+67.9 %）**
> - 裁定 149（L3569 迁移）：「旧 **1232** → 新 **1232**（一对一）⇒ 名字序列 `cmp` **逐条相同**、顺序守恒、不删不合并」
> - 裁定 148（L3552 自订正 B）：「现状 `FL` **根本没有冻结字段类型**（改类型门禁**判绿**……数组维数 `[64] → [65]` ⇒ `sizeof` **120 → 128**）⇒ ⇒ **改口径是「净增 3 类检出、0 项放松」**」
> - 裁定 148（L3557 诊断缺陷）：「⚠ **48.1% 的字段行（593/1232）没有 owner** ⇒ 改名/删除被**同名项顶替** ⇒ ⇒ 判红时**诊断为空**（工具打印 0 行）⇒ ⇒ 这是**独立的诊断缺陷**（不是检测缺陷）⇒ ⇒ **目前无任何登记** ⇒ ⇒ 新登记 `ABI-FL-OWNER-DIAG`」
> - **复审实测**（`docs/DEFECTS/evidence/abi_layout_fingerprint.md` §④.3 / §④.4 · 六例受控变异）：负控 A8/A9/A12 **rc=0**；A10/A10b/A11 **rc=1** ⇒ ⇒ 「改散文仍判绿」**只对字段行之外的散文成立** · 基线实测 **169 329 B / 2641 行 / `FL` 1242 条** · 尾随注释占 **56 335 B**（rev2 `FL` 段 **68.3 %**）· **无 owner 606 / 1242（48.8 %）**、可定位 **636（51.2 %）**
>
> ⚠ **一处方向性读反的订正**：复审报告 §⑤ / §③.4 把 **606** 条读成「owner 化后**可定位**的行数」⇒ 实为「**当前无 owner**的行数」（可定位的是 **636** 条）⇒ **方案 H 的收益量级不变（新增可定位 606 条 = 48.8 %）**，但表述方向已订正 ⇒ 本公告按**实测口径**记；复审报告原文保留作考古线索。

### 怎么改

1. **公共代码：不用改。**
2. **若你的流程里有「自动改字段类型 / 数组维数」的步骤** ⇒ 把它从「直接合入」改成「**改完必须重基线 + 逐条核对**」：这类改动现在**会判红**。
3. **若你的流程里有「批量改尾随注释」的步骤** ⇒ 同上 —— 但要分**两类**：
   - **字段行上的尾随 `///<` 注释** ⇒ **进契约** ⇒ 批量改会**判红**（⚠ 实测：连「把 `///<` **换成** `/* */`」「在 `///<` **之后追加** `/* */`」也判红 —— 后者是因为块注释被**吸进**被记的注释文本）；
   - **字段行之外的散文**（文档块 / 文件头说明段 / 非头文件）⇒ **不进契约** ⇒ 改写**判绿** ⇒ `@note` 块注释不受影响。
4. **若你的工具按 `FL` 行解析基线** ⇒ 改用新格式解析；或**改用「名字」定位** ⇒ rev2 **把名字放在最前**且迁移是**一对一**（名字序列 `cmp` 逐条相同、顺序守恒）⇒ **按名字比对的逻辑仍然可用**。
5. **若你缓存 / 分发这份基线文本** ⇒ 注意体积**显著增长**（基准 commit `907b1b1` 下实测 **100 825 → 169 329 B = +67.9 %**）⇒ ⇒ ⚠ 且**体积随口径演进而变** ⇒ **现行值以 `wc -c docs/ABI/XF_0.2.0-abi.txt` 为准**，**不要**把某一次的值当固定契约。
6. **不要**依赖「改字段类型 / 维数不判红」这个宽松性做任何**自动合入**决策。

> ⚠ **宿主侧的具体迁移动作（缓存策略、流水线改法）待裁定。**
> **出处**：台账裁定 148 / 149 全部面向 **XF 仓内**门禁与基线，**未对外部宿主**提出任何迁移动作 ⇒ 故宿主侧怎么做**没有台账明文**，上面第 2~6 条是由台账事实直接推出的**可执行做法**，不依赖未裁定的决策。

### 怎么验证

1. **XF 侧门禁仍绿**（实测于基准 commit）：
   ```
   python3 tools/abi.py --check --root .
   # 实测输出：abi: 快照一致（版本 0.2.0，2641 行 / 2179 条条目）
   ```
2. **rev2 的三类新检出有反例锁**（实测）：
   ```
   python3 tests/Unit/Gate/TestAbiFieldType.py
   # 实测输出：TestAbiFieldType: 正控 10 条 / 负控 2 条 · asserts=31 failed=0
   ```
3. **宿主自证（受控变异，三红一绿）**：在自己的镜像头上改一个字段的**类型**、一个数组的**维数**、一个字段的**尾随行注释**，分别跑 `python3 tools/abi.py --check --root .`
   ⇒ 三次**都必须红**，并分别打印 `[字段·类型变化]` / `[字段·维数变化]` / `[字段·尾随注释变化]`；再改一处 `@note` **块注释** ⇒ **必须绿**。
4. **名字序列守恒自证**：
   ```
   grep '^FL ' docs/ABI/XF_0.2.0-abi.txt | awk '{print $2}'
   ```
   ⇒ 迁移前后应**逐条相同**（基线 commit 实测 `FL` 共 **1242** 条；台账裁定 149 记的 1232 条是 `PrecondRaw` v2 追加 10 个 `FL` 字段**之前**的数字）。

---

## B-1｜`Oper` 层三处值型错配的返回码升为 `XF_LINALG_SHAPE`（严重级变化）

**性质**：**返回值语义变化** ⇒ 宿主**不用改接口**，但**必须改判断逻辑**。

### 怎么坏

- **触发条件**：**矩阵或场的数据段值型不是 F64**（XF 的数值通道只吃 F64；`XF_VALUE_F32` 是 L0 登记的合法值型）。
- **旧行为**：返 `XF_NOT_IMPLEMENTED` —— 严重级 **MILD**，语义是「**可忽略的降级**」。
- **新行为**：返 `XF_LINALG_SHAPE` —— 严重级 **SERIOUS**，语义是「**操作失败：数据未产生，模型状态完好可重试**」。
- ⇒ **宿主若把 MILD 当「可忽略」处理**（记一条 warning 后继续走降级路径、或用 `severity == MILD` 分流）⇒ **现在这条路径会落到 SERIOUS 分支** ⇒ 宿主**必须重新评估**：同一个物理错误（值型不匹配）现在与「长度错配」**同码**、同样要求处置。
- **只有值型错配这一类变了**：**长度错配的 5 条路径未动**（本来就报 `XF_LINALG_SHAPE`）。
- **波及的公共入口**：失败矩阵块里的 **8 个入口** —— `XfMat_SpMV` · `XfMat_MulVec` · `XfMat_MulVecBlock` · `XfMat_SpMVBlock` · `XfMat_SpMVTranspose` · `XfVec_Axpy` · `XfVec_Scal` · `XfVec_Dot`（裁定 145 的原话是「**8 个入口行**删 `XF_NOT_IMPLEMENTED`」）。
  **不**走数值通道的入口（如 `XfMat_ProbeSymmetry`）**不**返该码 —— 其头注明写「**本入口不检查矩阵的数值值型**……⇒ **不返 `XF_LINALG_SHAPE`（值型错配码）**」。
- ⚠ **MILD 不等于成功**：`XF_SUCCEEDED(XF_NOT_IMPLEMENTED)` 本来就是**假** ⇒ 旧宿主若用 `XF_SUCCEEDED` 判成功，本来就判错；现在变的只是**严重级**，成功判定行为不变。

> **台账依据**
> - 裁定 145（L3511 验收实测）：「三处值型错配（`AcquireMatView` / `AcquireVecView` / `AcquireVecViewMut`）的码由 `XF_NOT_IMPLEMENTED` 改为 **`XF_LINALG_SHAPE`** ⇒ 理由：值型错配是**调用方前提不满足**（与长度错配同处置路径），而 `XF_NOT_IMPLEMENTED` 是 **MILD**「可忽略的降级」⇒ ⇒ ⇒ **变严**（调用方须更重视）⇒ **长度错配的 5 条路径未动**」
> - 裁定 145（标题 L3508）：「`XF_NOT_IMPLEMENTED`/MILD → `XF_LINALG_SHAPE`/SERIOUS ⇒ **变严**」
> - 公共头 `include/XF/Linalg/Oper.h`（L142–144）：「值型错配**原口径**报 `XF_NOT_IMPLEMENTED`（**MILD** = 可忽略的降级）⇒ 语义与实情不符（能力并非未实现，是调用方传错了值型）⇒ 与长度错配同码 = **变严**（`XF_LINALG_SHAPE` = **SERIOUS**）」
> - 公共头 `include/XF/Core/Status.h`（L65–66 严重级定义 · L107 `XF_NOT_IMPLEMENTED` 为 MILD 级 · L249–250「MILD 不等于成功」）

### 怎么改

1. **列出宿主里所有按严重级分流的分支**（`grep -rn 'XF_SEV_MILD\|XF_NOT_IMPLEMENTED' <宿主源码>/`）⇒ 把**值型错配**从「可忽略」里摘出来，改为**显式处理 `XF_LINALG_SHAPE`** —— 与长度错配**同等处置**：中止本次计算，提示用户检查矩阵 / 场的数据段值型。
2. **宿主侧自己做前置值型检查**（推荐）⇒ 保持它：XF 侧**不代为转换** F32 → F64（把 F32 段当 `double` 读会得到**静默错误**的乘积）。
3. **不要用 `XF_SUCCEEDED` 判成功**（见上）。

### 怎么验证

1. **XF 侧单测**（裁定 145 记录：断言有牙 —— 反向验证「只把三处退回旧码 ⇒ `unit_linalg_oper` **asserts=355 failed=10**」，且**既有断言一条未改未放宽**）：
   ```
   ctest --test-dir build/dev -R unit_linalg_oper --output-on-failure
   ```
2. **宿主自证（构造一次值型错配）**：建一个 `XF_VALUE_F32` 的数据段场，传给 `XfMat_SpMV`（或任一数值通道入口）
   ⇒ 断言返回 **`XF_LINALG_SHAPE`**，且 `XfStatus_Severity(status) == XF_SEV_SERIOUS`（**不是** `XF_SEV_MILD`）。
   **这条断言就是宿主自己的回归测试。**
3. **确认分流表已改**：对第 1 步列出的每个使用点逐个确认「值型错配」不再走可忽略分支。

---

## B-2｜`PrecondRaw` v2：v1 的场级 `apply` 槽强制 `NULL`（取舍：保证逐位相同，而非兼容）

**性质**：**契约形状变化** ⇒ 宿主**必须改写自己的预条件器实现**。
⚠ 这是**取舍**：XF 取「**保证**裸通道与场级通道逐位相同」，而非「兼容旧写法」。代价由使用者承担。

### 怎么坏

- 宿主若用**用户自定义预条件器（USER 族）**，现在要用 **v2 能力表** `XfPrecondVtableV2`。
- v2 表里 **`apply` 槽（v1 遗留的场级施加槽）必须置 `NULL`** ⇒ 宿主若照旧在 `apply` 里填自己的场级实现 ⇒ 登记时**当场被拒**：`XF_BAD_PARAM`（**大声拒绝**，不是静默忽略、不是「填了也不被调用」）。
- **为什么是取舍**：保留一个「填了也不被调用」的槽是**静默陷阱**；且**只有**强制 `apply == NULL`，「裸通道与场级通道**逐位相同**」才是**内核可保证**的事实（否则退化为用户侧约定、内核无从保证）。
- **连带 ①（迭代路径）**：**v2** 的 USER 族**现在可预条件**；**v1 布局**的 USER 族由**接缝自身**返 `XF_NOT_IMPLEMENTED`（MILD）⇒ **同一码、同样明确失败** ⇒ **绝不静默降级**。
- **连带 ②（ABI）**：**只增不改** —— v2 的前 10 个字段与 v1 **逐字同构**（同名、同序、同型）⇒ 快照里 v1 条目**一个没动**（实测 **0 删除**）⇒ 旧二进制仍可链接。

> **台账依据**
> - 裁定 145（L3514 附属裁定 ②）：「**v1 的场级 `apply` 槽在 v2 中强制 `NULL`** ⇒ **采纳** ⇒ 理由：保留一个「填了也不被调用」的槽是**静默陷阱**；且**只有**强制 `apply == NULL`，「裸通道与场级通道**逐位相同**」才是**内核可保证**的事实（否则退化为用户侧约定、内核无从保证）⇒ ⇒ **我取「保证」而非「兼容」**。⇒ ⚠ **反向风险登记**：v1→v2 的用户须把场级实现**改写**为裸通道实现 ⇒ 这是本次取舍的代价」
> - 裁定 147（L3537 公共面冻结）：「`applyRaw` ＝ **必填**（v1 的可空槽每个都有「缺席时的良定义」，`applyRaw` 没有 ⇒ 唯一兜底是「不预条件」⇒ **静默降级迭代** ⇒ 不可接受）· v1 的场级 `apply` 槽在 v2 中**强制 NULL**」
> - 裁定 147（L3539 迭代侧接线）：「**v1 布局**的 USER 族由**接缝自身**返 `XF_NOT_IMPLEMENTED`（MILD）⇒ ⇒ **同一码、同样明确失败** ⇒ ⇒ **绝不静默降级**」
> - 公共头 `include/XF/Linalg/PrecondRaw.h`（L35–37「v2 登记时**强制** `apply == NULL`（否则 `XF_BAD_PARAM`，当场大声拒绝）」· L109 `apply` 槽注「**v1 遗留槽：v2 中必须为 NULL**」· L113 `applyRaw` 槽注「**v2 新增：裸缓冲施加（必填）**」· L121 登记前置条件「`build` 与 `applyRaw` 必填，`apply` 须为 NULL」）

### 怎么改

1. **把宿主的能力表升级到 v2**：`version = XF_LINALG_PRECONDRAW_VTABLE_VERSION`（= 2）· `kind = XF_PRECOND_USER` · `build` **必填** · **`applyRaw` 必填** · **`apply` 置 `NULL`**。
2. **把原来写在 `apply`（场级）里的逻辑改写为裸缓冲实现**：签名 `int32_t (*)(void* ctx, const double* r, double* z, int64_t n)`（`XfPrecondApplyRawFn`）—— 在**裸缓冲**上做你的预条件。
3. **场级调用照旧用你的实现**：场级通道（`XfPrecondRaw_ApplyField`）现在**由裸通道派生**（同源：同一个 `applyRaw` 槽、同一份数值、同一次运算）⇒ **不需要再写第二份场级实现** ⇒ 保证「`applyRaw` 是唯一真源」。
4. **不要**保留「填了也不被调用」的 `apply` ⇒ 登记会当场返 `XF_BAD_PARAM`。

### 怎么验证

1. **XF 侧单测**（裁定 147 实测：`asserts=85 failed=0`；ASan+UBSan 复跑同样 85/0、零报告零泄漏）：
   ```
   ctest --test-dir build/dev -R unit_linalg_precond_raw --output-on-failure
   ```
2. **宿主自证三条断言**（逐条加进宿主自己的测试）：
   - ① 用 v2 表、**`apply` 非 NULL** ⇒ 登记 / 调用返 **`XF_BAD_PARAM`**（当场大声拒绝）；
   - ② 用 v2 表、**`apply == NULL`**、实现了 `applyRaw` ⇒ `XfPrecondRaw_Apply`（裸）与 `XfPrecondRaw_ApplyField`（场级）**结果逐位相同**（这是内核在 v2 下**保证**的性质）；
   - ③ 用 **v1** 表（`version = 1`）⇒ 返 **`XF_BAD_PARAM`**（版本不符），且**不被越界读取**（ASan 干净）。

---

## B-3｜耦合族：旧入口 `XfCoupled_Solve` 冻结为「非规范」，规范路径为 `XfCoupled_SolveFault`

**性质**：**契约形状变化** ⇒ 宿主**自己的耦合回调**要改写。
**旧入口没有消失**（ABI 兼容、可编译可链接）⇒ 继续用它**不会编译坏、也不会静默算错**，但**拿不到子问题级的故障类别**。

### 怎么坏

- 旧入口已被**冻结为「非规范」**：**不再允许表达 fault** ⇒ 过渡期**唯一规范路径**是 `XfCoupled_SolveFault`。
- **回调契约不同** ⇒ 旧回调的写法在新路径上不成立：

| | 旧入口 `XfCoupled_Solve` | 规范路径 `XfCoupled_SolveFault` |
|---|---|---|
| 回调 typedef | `XfBlockSolveFn` = `int32_t (*)(void* ctx, XfField* fields, XfField* out)` | `XfCoupledBlockFn` = `XfStatus (*)(void* ctx, const XfField* fields, XfField* out, int32_t subProblemId, XfCoupledFaultReport* report)` |
| 失败表达 | 回调返 `int32_t` ⇒ **段信息已丢** ⇒ 父层拿不到子问题自判的故障类别 ⇒ **本入口的故障由父层自产** | 回调把故障**带出**进 `report`（`status` / `code` / `action` / `subProblemId`）⇒ 父层**只转发**、**不臆断** |
| 子问题标识 | 旧回调**无**子问题标识 ⇒ 父层**无从按子问题分派** ⇒ 子问题序列由回调内部承担 | `subProblemId` **由父层告知**、原样回填进报告 |
| 别名 | 旧回调**允许**出参与输入同一数组（就地更新） | **不得别名** ⇒ **调用方须备两份缓冲**（迁移注意） |
| 数值失败的读法 | 返 **`XF_OK`**（判定与故障写进 `ctx`）⇒ 宿主**必须**读判定 | 同左；**另有**只读入口 `XfCoupled_AskFaultReport` 读回调报告（含 `subProblemId` 与确切 `status`） |

- ⇒ **继续用旧入口的代价**：**故障类别由父层自产**（不臆断子问题的物理原因）⇒ 诊断质量降级；且耦合迭代参数（`subIter` / `relaxFactor` / `convResid`）旧入口**只做取值域校验、不消费** ⇒ 场间收敛判据与场间欠松弛**由规范路径承担** ⇒ **旧入口上设了这些参数却以为生效，是错的**。
- 补充背景：0.1.0 时旧入口**恒返 `XF_NOT_IMPLEMENTED`**（是桩）⇒ 0.2.0 起它**真实落地**（可用了），但**仍是非规范路径**。

> **台账依据**
> - 裁定 79（L2043 D5）：「**旧路径冻结为「非规范」**（保留 ABI 兼容，但**不再允许表达 fault**）⇒ 过渡期**唯一规范路径**是新的 ⇒ 否则通道等于没建」
> - 裁定 79（L2044 D6）：「**故障类别由生产方（子问题）给**……⇒ **不接受父层臆断**」
> - 裁定 129（L3212 C1）：「本入口**没有独立的子问题上下文通道** ⇒ 父层**原样透传**（**与旧入口 `XfCoupled_Solve` 的旧回调同款**）⇒ 「回调**不能**写层内上下文的故障槽」由**结构保证**降级为**契约纪律**」
> - 裁定 137（L3364 / L3370 / L3374）：「耦合族**旧入口** `XfCoupled_Solve` 真实化落地（接线 + **部分摘桩**）」；「实测 `Solver/Coupled.h` 声明 10 / 真实 1 / 桩 9」
> - 裁定 130（L3250，0.1.0 时的旧入口状态）：「旧入口今天恒返 `XF_NOT_IMPLEMENTED`」
> - 裁定 132（L3278）：耦合族算法侧落地 ⇒ 三个算法参数（`subIter` / `relaxFactor` / `convResid`）**真消费**（**在规范路径上**）
> - 公共头 `include/XF/Solver/Coupled.h`（L238 标题「求解一个耦合增量（**旧入口 · 非规范路径**）」· L256–261 诚实边界「旧回调返回 `int32_t` ⇒ **段信息已丢** ⇒ …… ⇒ **规范路径**是 `Solver/CoupledFault.h` 的 `XfCoupled_SolveFault`」· L267–268 warning「耦合残差不收敛时**本入口返的是 XF_OK 而非失败码** ⇒ 调用方**必须**读判定」）
> - 公共头 `include/XF/Solver/CoupledFault.h`（L36–37「**旧路径非规范**」· L155–157 迁移注意「**与旧入口 `XfCoupled_Solve` 的旧回调不同**（旧的 `XfBlockSolveFn` 允许出参与输入同一数组、就地更新）⇒ 新路径**不得别名** ⇒ 调用方须备两份缓冲（**迁移注意**）」· L209–210「旧入口**保留**（ABI 兼容）但**非规范**」）

### 怎么改

1. **新写或改造耦合回调** ⇒ 用 `XfCoupledBlockFn` + `XfCoupled_SolveFault`（新头 `XF/Solver/CoupledFault.h`）：
   - 回调签名换成 `XfStatus (*)(void*, const XfField*, XfField*, int32_t subProblemId, XfCoupledFaultReport*)`；
   - **失败时把故障写进 `report`**：`structSize` 须 == `sizeof(XfCoupledFaultReport)`；`code` / `action` 是**你在故障现场的自判值**（父层不翻译、不改写）；`status` 是**你返回的确切码**；`subProblemId` **原样回填**；
   - **白名单只有两个码**：`XF_MATH_NO_CONVERGE`（数学段「算不动」）与 `XF_LINALG_NO_CONVERGE`（线代段「迭代未达容差」）；**白名单外的码原样透传**（父层走内核失败路径：返状态码、**不写槽**）⇒ 不猜。
2. **备两份缓冲**：`out` **不得**与 `fields` 指向同一数组（旧回调允许就地更新；新路径不允许，别名会让 `const` 承诺失效）。
3. **数值失败时不要只看返回码**：两条路径都是**数值失败返 `XF_OK`**、判定与故障写进 `ctx` ⇒ 宿主**必须**用 `XfSolver_AskVerdict` **成对**读回判定与故障；并可用 `XfCoupled_AskFaultReport` 读回调报告。
4. **失败后 `fields` 不可信**：回调中途失败 ⇒ 场数组可能**半更新** ⇒ 调用方须**整族重解**（XF **不引入**半吊子回滚）。
5. **旧入口要不要保留** ⇒ 保留是允许的（ABI 兼容）且**可以继续用**；但它**不再能表达 fault** ⇒ 若宿主需要子问题级诊断，就迁到新路径。

### 怎么验证

1. **XF 侧单测**：
   ```
   ctest --test-dir build/dev -R "unit_solver_coupledfault|unit_solver_coupled" --output-on-failure
   ```
2. **宿主自证三条断言**：
   - ① 旧入口**仍可编译链接**（ABI 兼容）⇒ 断言调用 `XfCoupled_Solve` **不报链接错**；
   - ② 新路径下，让回调返回**白名单内的** `XF_MATH_NO_CONVERGE` 并填好 `report` ⇒ 断言 `XfCoupled_SolveFault` 返 `XF_OK`，且经 `XfCoupled_AskFaultReport` 读回的 `status` == 你返回的确切码、`subProblemId` == 父层告知的子问题号（**这正是旧路径拿不到的东西**）；
   - ③ 让回调返回**白名单外的码**（如 `XF_BAD_PARAM`）⇒ 断言 `XfCoupled_SolveFault` **原样透传**该码且**不写槽**。

---

## B-4｜【计划中，尚未执行】循环历程载体 `XfCycleSpectrum` 计划下沉到 L8

> ⚠ **状态：计划中、尚未执行** ⇒ **受影响者现在不必动。**
> 实测：目标头 `include/XF/Solver/CycleSpectrum.h` **当前不存在**；`XfCycleSpectrum` 仍住在 L9 的 `include/XF/Post/Result.h`（rev4）。

### 怎么坏

- **现在不会坏**（下沉尚未执行）。冲突本身也是**条件性**的：载体在 **L9**、消费方（疲劳族）在 **L8** ⇒ `depscan` 判「依赖向上」；但实测 **L8 头 include `XF/Post/` 今 0 处**，且 `Fatigue.h` 的 6 个入口**无一**有循环历程输入 ⇒ **今天没有消费方** ⇒ 冲突**今日未显现**。
- **将来（批 C 落地时）会怎么变**：
  - 新建 `include/XF/Solver/CycleSpectrum.h` ⇒ `Result.h` **include 它** ⇒ 依赖方向变成 L9→L8（**向下，允许**）⇒ **单一真源保持**，结果模型侧**语义零变化**；
  - ⚠ **ABI 基线必须同批重基线**：`abi.txt` 用 `# include/XF/<头>` 注释行**按头分组** ⇒ 类型换头 ⇒ `FN`/`EN`/`FL` **条目逐字不动**、但**分组头注释改变** ⇒ **不构成**破坏性变更，但**不得**据此说「快照逐字不变」；
  - 连带：`Result.h` 导出清单少 3 个符号 ⇒ `plancheck` P005/P006 双向须同步（**只改清单、保留块标题**）；族表 `family_name_list.md` **必须重生成**（含头路径列）；`include/XF/Solver` 扇出 16 → 17。
- ⇒ **对宿主**：若宿主**继续** `#include "XF/Post/Result.h"` ⇒ 下沉后**仍可见**（`Result.h` 转引）⇒ 不用改。
  **只有**在头路径上写死 `XF/Solver/CycleSpectrum.h`（或自己复制了一份等价结构体）⇒ 届时要改。

> **台账依据**
> - 裁定 138（L3391 方案 a）：「**(a) 载体下沉到 L8**（新建 `include/XF/Solver/CycleSpectrum.h` ⇒ `Result.h` include 它 ⇒ **L9→L8 向下依赖，允许** ⇒ **单一真源保持**，结果模型侧语义零变化）**采纳**」；(b)（`Fatigue.h` 用 L8 本地表示）**否决**（「那是**同一件事的第二份表示** ⇒ 违反「无第二真源」纪律」）
> - 裁定 138（L3392 执行时机）：「**不立即下沉** ⇒ 与**批 C**（`XfFatigue_Life` 的公共面变更）**合一批** ⇒ …… ⇒ ⚠ **反向风险**：此期间任何按 rev4（L9）落位的实现都要在批 C 返工 ⇒ 已登记」
> - 裁定 138（L3393 ABI 事实）：「我原写「载体下沉 ⇒ **ABI 快照逐字不变**」⇒ **实测不成立** —— …… ⇒ **基线必须同批重基线**（**条目数与内容不变**，仅分组变）⇒ ⇒ **不构成**破坏性变更，但**不得**据此说「快照逐字不变」」
> - 裁定 138（L3395 连带清单）：「`Result.h` 导出清单少 3 个符号 ⇒ `plancheck` **P005/P006 双向**须同步 …… · `family_name_list.md` 族表块**必须重生成** …… · `include/XF/Solver` 目录扇出 **16 → 17**」
> - 裁定 137（L3377 裁定 ④）：「**我独立复现**：`depscan.py` 的 `dlayer > own` 判红 · L8 头 include `XF/Post/` **今 0 处** …… ⇒ ⇒ **冲突今日未显现**」

### 怎么改

1. **现在：什么都不用做。**
2. **若你今天就要引用 `XfCycleSpectrum`** ⇒ **继续 `#include "XF/Post/Result.h"`**（下沉后该头会转引新头）⇒ 这是**在两个时点都成立**的写法。
3. **若你已经按 L9 落位写了实现**（把头路径写死、或把类型编进了自己的结构体）⇒ 批 C 时**要返工**（台账已登记这条反向风险）⇒ 建议现在就不要把头路径写死。
4. **不要自己另建一份 `XfCycleSpectrum` 的等价结构体** ⇒ 那是「第二真源」，XF 已在裁定 138 里以「单一真源保持」为由否决了同类方案。

### 怎么验证

1. **现在（确认还没下沉）**：
   ```
   test -f include/XF/Solver/CycleSpectrum.h && echo 已下沉 || echo 尚未下沉
   ```
   ⇒ 现在应输出「**尚未下沉**」。
2. **批 C 落地后（确认下沉已完成、且宿主可见性没丢）**：
   ```
   grep -n 'CycleSpectrum.h' include/XF/Post/Result.h      # 期望：有命中（转引）
   ctest --test-dir build/dev -R unit_post_resultmodel --output-on-failure
   python3 tools/abi.py --check --root .                    # 期望：快照一致（基线已同批重基线）
   ```
3. **宿主自证**：把引用 `XfCycleSpectrum` 的编译单元**只保留** `#include "XF/Post/Result.h"` ⇒ 重新编译 ⇒ 应**零改动通过**（这就是「受影响者现在不必动」的判定方法）。

> ⚠ **批 C 批次里宿主侧的具体迁移动作待裁定。**
> **出处**：台账裁定 138 给的是**XF 侧**的下沉方案与连带清单，**未对外部宿主**给出迁移动作；上面第 2~4 条是**现在就可执行**的做法（「继续用 `XF/Post/Result.h`」有裁定 138 的转引设计作依据），批 C 落地时的具体改法**需另行裁定**。

---

## B-5｜`Fatigue.h` rev4：值型错配码 `XF_INVALID_DATA` 新增进失败矩阵

**性质**：**返回值语义变化** ⇒ 宿主**不用改接口**，但**必须改失败类别判定**。

### 怎么坏

- `Fatigue.h` rev4 起，`XfFatigue_Damage` 的失败矩阵**多了一个码** `XF_INVALID_DATA`。
- **触发场景**：**曲线不自洽** —— 曲线上的 `logN[]` **非严格递减** ⇒ 返 `XF_INVALID_DATA` 且**不写出参**。
- ⇒ **宿主若按失败矩阵穷举失败类别**（switch 分支 / 码集合白名单）⇒ 多了一个**原先不存在**的分支：
  - 若宿主把「不在已知集合里的码」当**未知码**吞掉（打日志后继续）⇒ 现在会**静默吞掉一次「数据不变量被破坏」**；
  - 若宿主把 `XF_INVALID_DATA` 归到「参数非法」那一类 ⇒ **语义错位**：`XF_INVALID_DATA` = **数据不变量被破坏**（内部一致性检查失败），**不是**参数非法。
- **语义区分**（XF 的共同纪律）：`XF_MATH_DOMAIN` = **曲线外推**（**不是错误**）· `XF_INVALID_DATA` = **数据不变量被破坏** ⇒ 两者**不可混为一谈**。
- **只有多了一个码**：`XF_BAD_PARAM` / `XF_MATH_DOMAIN` / `XF_NOT_IMPLEMENTED` 的既有行为**未变**。

> **台账依据**
> - 裁定 142（L3466 失败矩阵块）：「① **失败矩阵块**：`XfFatigue_Damage` 行**加 `XF_INVALID_DATA`**（裁定 139 的 G-13）⇒ 码列撑破 ⇒ **整块几何重排**（码列宽 58 → 68 · 出参列 88 → 98 · **块标题一字未动** ⇒ 改标题会让门禁对三块表失明）⇒ `matrix_geom` **0 违规**」
> - 裁定 142（L3468 共同纪律 ③）：「共同纪律新增 `XF_INVALID_DATA` 的释义（**数据**问题 ≠ 参数非法 ⇒ 独立成码）」
> - 裁定 142（L3472）：「组员实测 `XF_INVALID_DATA` **不在**冻结头矩阵 ⇒ `failmatrix` W003 **+1**（只告警）⇒ ⇒ 这正是**本裁定要求同批加码**的原因（裁定 90：块 + 码 + 散文三者同批 ⇒ 否则头与实现失同步）⇒ ⇒ 已加 ⇒ W003 回落」
> - 裁定 139（标题 L3401，G-13）：「**G-13 采乙**（求值层校验）」
> - 公共头 `include/XF/Solver/Fatigue.h`（L275 矩阵行「`XfFatigue_Damage`　XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MATH_DOMAIN / **XF_INVALID_DATA**　保持原值」· L296 释义「`XF_INVALID_DATA` = **数据不变量被破坏**（`XfFatigue_Damage`）」· L246 / L258 触发条件「**不自洽**（`logN[]` 非严格递减）返回 XF_INVALID_DATA 且不写出参」）

### 怎么改

1. **把 `XF_INVALID_DATA` 纳入宿主的失败类别判定**（与 `XF_BAD_PARAM` / `XF_MATH_DOMAIN` / `XF_NOT_IMPLEMENTED` 并列）。
2. **处置语义**：它是**宿主侧数据的问题**（谱 / 曲线不自洽）⇒ 应当**报错并让用户修数据**，**不是**可忽略的降级、也**不是**「按外推处理」。
3. **顺手检查兜底分支**：若宿主有「码不在已知集合 ⇒ 当作未知 ⇒ 忽略」这种兜底 ⇒ 它会把这条变成**静默漏判**，必须改。

### 怎么验证

1. **XF 侧单测**（裁定 142 实测：`asserts=103 failed=0`，**4 组隔离变异每组单独判红** ⇒ 没有空证明）：
   ```
   ctest --test-dir build/dev -R unit_solver_fatigue --output-on-failure
   ```
2. **失败矩阵一致性**（裁定 142：加码后 `failmatrix` W003 回落 ⇒ 头与实现同步）：
   ```
   python3 tools/failmatrix.py --root .     # 期望：0 违规（只余 W001–W005 告警与登记说明）
   ```
3. **宿主自证**：构造一条**不自洽**的曲线（`logN[]` 非严格递减）传给 `XfFatigue_Damage`
   ⇒ 断言返回 **`XF_INVALID_DATA`**（**不是** `XF_MATH_DOMAIN`、**不是** `XF_BAD_PARAM`），且**出参未被写出**（保持原值）。

---

## B-6｜疲劳族**循环历程载体下沉**：`XfCycleSpectrum` 从 `XF/Post/Result.h` 移到新公共头 `XF/Solver/CycleSpectrum.h`

**性质**：**契约形状变化**（**头路径变更**）⇒ 宿主 `#include` **要改一行**。
⚠ **但对宿主零破坏**：**0.2.0 尚未发布**（本次变更与 0.2.0 同批）⇒ ⇒ **没有任何已发布的宿主**会因此破裂 ⇒ ⇒ ⇒ **此刻改 = 零成本**（⇒ 若等到 0.2.0 发布后再改 ⇒ 就是一次**破坏性变更** ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **这就是「时机」的代价**）。

### 怎么坏

- `XfCycleSpectrum` / `XfCycleSpectrumKind` / `XfCycleCountMethod` 三个类型**逐字搬移**到新公共头
  `include/XF/Solver/CycleSpectrum.h` ⇒ ⇒ **类型名、字段名、字段类型、字段顺序、维数**全部**一字未改**
  ⇒ ⇒ ⇒ **ABI 层面是「换头」不是「改形」**（`FL` 族表现为 28 条消失 + 28 条新增，**同名同型同序**）。
- 宿主的 `#include "XF/Post/Result.h"` **不再**提供这三个类型 ⇒ ⇒ 只 include `Result.h` 而**用了**它们的代码
  ⇒ ⇒ **编译期即报「未声明」**（不是运行期行为变化）⇒ ⇒ ⇒ **编译期可见、不会静默算错**。
- `Post/Result.h` **仍然** `#include "XF/Solver/CycleSpectrum.h"` ⇒ ⇒ ⇒ 只 include `Result.h` 的宿主**照常编译**
  ⇒ ⇒ ⇒ **只有「显式写了 `XfCycleSpectrum`」的代码才需要改 include**。

### 怎么改

1. 凡是**直接用到** `XfCycleSpectrum` / `XfCycleSpectrumKind` / `XfCycleCountMethod` 的源文件：
   把 `#include "XF/Post/Result.h"` **补一行** `#include "XF/Solver/CycleSpectrum.h"`。
2. **不要**删掉 `Result.h` 的 include（它仍然可用；只是不再**直接**提供那三个类型）。
3. ⚠ **`XF/Solver/Fatigue.h` 的 `XfFatigueLoad.spectrum` 是 `const XfCycleSpectrum*`**（新增公共指针槽位）
   ⇒ ⇒ **`docs/ABI/XF_0.2.0-abi-ptr.txt` 已同批重基线**（新增 1 个公共指针槽位）⇒ ⇒ 若你的工具按该基线解析公共指针契约 ⇒ ⇒ **须同步取用新基线**。

### 怎么验证

1. XF 侧：`ctest --test-dir build/dev -R "unit_solver_fatigue|unit_post_resultmodel" --output-on-failure` ⇒ 全绿。
2. 宿主自证：① 全文搜索 `XfCycleSpectrum` 的用法 ⇒ ⇒ 每一处所在文件**要么**已 include 新头、**要么**只通过 `Result.h` 间接可见
   ⇒ ⇒ ② 重新编译 ⇒ ⇒ **不得**出现「未声明」类错误。

---

## 自检清单（宿主可逐条打勾）

> 每项都带**可跑的**验证方法。命令在 XF 仓库根执行；宿主自测项请加进宿主自己的测试套件。

| # | 检查项 | 可跑的验证方法 |
|---|---|---|
| ☐ 1 | 我已列出宿主里**所有按严重级分流**的分支（`grep -rn 'XF_SEV_MILD\|XF_NOT_IMPLEMENTED' <宿主源码>/`），且其中**没有**「值型错配走可忽略路径」的残留 | 第 1 项的 `grep` + 清单 2 的断言（B-1） |
| ☐ 2 | 我有一条**值型错配**的回归断言：F32 数据段场 ⇒ 返 `XF_LINALG_SHAPE` 且 severity == `XF_SEV_SERIOUS` | 宿主自测；XF 侧 `ctest --test-dir build/dev -R unit_linalg_oper --output-on-failure` |
| ☐ 3 | 我的预条件器能力表**已是 v2**：`version == XF_LINALG_PRECONDRAW_VTABLE_VERSION`、`applyRaw` 已实现、**`apply` 已置 `NULL`** | 宿主自证 ①（`apply` 非 NULL ⇒ 期望 `XF_BAD_PARAM`）；XF 侧 `ctest --test-dir build/dev -R unit_linalg_precond_raw --output-on-failure` |
| ☐ 4 | 我的裸通道与场级通道**结果逐位相同**（只有 `applyRaw` 一份实现） | 宿主自证 ②（`XfPrecondRaw_Apply` vs `XfPrecondRaw_ApplyField` 逐位相同） |
| ☐ 5 | 我知道 v1 表在迭代路径上会返 `XF_NOT_IMPLEMENTED`（**不静默降级**）⇒ 我要么迁到 v2，要么明确接受这个失败 | 宿主自证 ③（v1 表 ⇒ 期望 `XF_BAD_PARAM`，ASan 干净） |
| ☐ 6 | 我的耦合回调**已迁到 `XfCoupledBlockFn`**，失败时**写 `report`**（`status` / `code` / `action` / `subProblemId`） | 宿主自证 ②（经 `XfCoupled_AskFaultReport` 读回确切 `status` 与 `subProblemId`）；XF 侧 `ctest --test-dir build/dev -R "unit_solver_coupledfault\|unit_solver_coupled" --output-on-failure` |
| ☐ 7 | 我的耦合回调**不用别名**（`out` 与 `fields` 不指向同一数组）⇒ 我备了**两份缓冲** | 代码走查（`out` 与 `fields` 的来源数组） |
| ☐ 8 | 耦合**数值失败**时我**读了判定**（`XfSolver_AskVerdict`），没有只看返回码（数值失败返的是 `XF_OK`） | 代码走查：返回码判 `XF_OK` 不足以代表「算完」 |
| ☐ 9 | 耦合失败后我**整族重解**（`fields` 可能半更新 ⇒ 不可信） | 代码走查：失败分支是否重置场数组并重解 |
| ☐ 10 | 我把 `XF_INVALID_DATA` **纳入了失败类别**（不再当未知码吞掉） | 宿主自证（不自洽曲线 ⇒ 期望 `XF_INVALID_DATA` 且出参保持原值）；XF 侧 `ctest --test-dir build/dev -R unit_solver_fatigue --output-on-failure` + `python3 tools/failmatrix.py --root .` |
| ☐ 11 | 我**没有**依赖「改字段类型 / 维数 / 尾随注释不判红」这一宽松性；若有自动改类型 / 改注释的步骤，已改成「改完重基线 + 逐条核对」 | 受控变异：改类型 / 维数 / 尾随注释 ⇒ 三次都**红**；改 `@note` 块注释 ⇒ **绿**；`python3 tests/Unit/Gate/TestAbiFieldType.py`（实测 asserts=31 failed=0） |
| ☐ 12 | 我**按名字**（不是按行号 / 按列位）解析 `FL` 基线（名字守恒 ⇒ 按名字比对的逻辑仍可用） | `grep '^FL ' docs/ABI/XF_0.2.0-abi.txt \| awk '{print $2}'` 迁移前后逐条相同 |
| ☐ 13 | 引用 `XfCycleSpectrum` 时我**只** include `"XF/Post/Result.h"`（不写死尚未存在的头路径、不自建第二真源） | `test -f include/XF/Solver/CycleSpectrum.h` ⇒ 当前应「不存在」；`ctest --test-dir build/dev -R unit_post_resultmodel --output-on-failure` |
| ☐ 14 | **全量回归**：XF 侧全部用例绿 | `ctest --test-dir build/dev --output-on-failure` |

---

## 附：证据与复现

- **基准 commit**：`907b1b1139f88c1cd1efdaa301902e2f85769254`
- **台账**：`docs/DEFECTS/D-10-dense-rulings.md`
  复现：`git show 907b1b1139f88c1cd1efdaa301902e2f85769254:docs/DEFECTS/D-10-dense-rulings.md`
- **本公告引用的裁定**：
  - B-0 ⇒ 裁定 148、裁定 149
  - B-1 ⇒ 裁定 145
  - B-2 ⇒ 裁定 145、裁定 147
  - B-3 ⇒ 裁定 79、裁定 129、裁定 132、裁定 137
  - B-4 ⇒ 裁定 137、裁定 138
  - B-5 ⇒ 裁定 139、裁定 142
- **本公告实测过的命令**（均在基准 commit 上跑过）：
  - `python3 tools/abi.py --check --root .` ⇒ 「abi: 快照一致（版本 0.2.0，2641 行 / 2179 条条目）」
  - `python3 tests/Unit/Gate/TestAbiFieldType.py` ⇒ 「正控 10 条 / 负控 2 条 · asserts=31 failed=0」
  - `grep -c '^FL ' docs/ABI/XF_0.2.0-abi.txt` ⇒ 1242（台账裁定 149 记 1232，其后 `PrecondRaw` v2 追加 10 个 `FL` 字段）
  - `test -f include/XF/Solver/CycleSpectrum.h` ⇒ **不存在**（B-4 尚未下沉）
- ⚠ 未在本机实跑的：`ctest` 各项（**本机无已配置的 CMake 构建目录**；`build/` 是多组员共享暂存区）⇒ 清单里 ctest 命令的**预期结论取自台账记录的实测数字**（已逐条标注出处）。

---

## B-7｜公共枚举**固定底层类型**（**92** 个枚举 / **47** 个公共头）：底层类型由 `unsigned int` 变为 `int`

**性质**：**契约语义变化**（**ABI 快照零漂移**，但**类型语义变了**）⇒ ⇒ **宿主零改动即可编译**，但**有一类用法会改变行为**。
⚠ **关键**：本条是「**ABI 基线不是契约的完整表达**」的第一个实例 —— 快照**逐字节不变**（**2688 行 / 2213 条条目**，实测零漂移）⇒ 但**枚举的底层类型变了** ⇒ ⇒ ⇒ **只盯 ABI 快照的门禁看不出这一条**。

### 怎么坏

- 92 个公共枚举全部由「C 风格 `typedef enum`（底层类型由实现选定，GCC 选 `unsigned int`）」改为「**固定底层类型 `int`**」⇒ ⇒ 成员**值一字未改** · `sizeof` **4 字节不变** · `alignof` 不变 · `decltype(枚举成员)` **不变**（仍是该枚举类型）⇒ ⇒ ⇒ **ABI 快照逐字节不变**。
- ⇒ **但**：枚举值**转成整型时的符号性**变了 ⇒ 宿主若把枚举值当作 `unsigned` 打印 / 哈希 / 存盘 ⇒ **高位为 1 时结果不同**（原 `4294967295` ⇒ 现 `-1`）⇒ ⇒ **本条唯一真实的破坏面**。
- ⇒ 另有一处**受益**：越界枚举值的读取（如产品「有意读越界值以判负路径并返回 `XF_BAD_PARAM`」）在 C++ 里**从 UB 变为良定义**（值落在底层类型 `int` 的范围内）⇒ ⇒ UBSan 的 `enum` 检查**不再报错** ⇒ ⇒ 本仓的 **10** 个 UBSan 红灯**实测归零**（asan-ubsan 构型 ctest **68/68** 且 `runtime error` 总数 **0**）。

### 怎么改

1. **绝大多数宿主零改动** ⇒ 重新编译即可。
2. ⚠ 若宿主有「把枚举值当无符号数用」的代码（打印 / 哈希 / 序列化 / 位运算）⇒ **显式转成 `uint32_t` 或 `int64_t`** 再用 ⇒ 不要依赖枚举的隐式整型提升结果。
3. ⚠ 若宿主**自己**定义了与 XF 枚举同名的 C 枚举 ⇒ 保持 C 兼容性无碍；但若宿主要**读取** XF 枚举的底层类型 ⇒ 注意 C11 下固定底层类型属编译器扩展（`-pedantic-errors` 会拒）⇒ 本仓**未承诺**严格 ISO-C11 干净性（见 `txt/XF/21_架构决策记录.md:894` 的就地精确化旁注）。

### 怎么验证

1. XF 侧：`ctest --test-dir build/dev`（**68/68**）+ `ctest --test-dir build/asan-ubsan`（**68/68**，`runtime error` 总数 **0**）。
2. 宿主自证：搜索「枚举值 → 整数」的隐式用法 ⇒ 逐处确认是否需要显式定宽转换。

**关联**：D-10 裁定 **198**（施工裁定）· 裁定 **199**（引用面保护协议）· 裁定 **201**（正本伪码名清单外的新发现）· `docs/DEFECTS/evidence/enum_fixed_underlying_type.md`（**750 行** · 隔离树原型与 96 条清单）。


## B-8｜`include/XF/Solver` **目录搬迁**（**计划中 · 尚未执行**）：17 个头按 **6 个子目录**重组

**性质**：**公共面路径变更 = 破坏性**（下游 `#include "XF/Solver/X.h"` 全部要改）⇒ ⇒ 但 **0.2.0 尚未发布 ⇒ 对宿主零破坏**（沿用 B-6 的口径）。
**状态**：**计划已定，尚未执行** ⇒ 本条是**登记公告**，不是变更记录；搬迁落地后本条须**追加**「已执行」的状态变更记录（**历史行不改写**）。

### 新旧路径对照表（**17 行** · 搬迁的**唯一**读者可反查兜底）

| # | 旧路径 | 新路径 | 子目录头数 |
|---|---|---|---|
| 1 | `include/XF/Solver/Analysis.h` | `include/XF/Solver/core/Analysis.h` | core = 3 |
| 2 | `include/XF/Solver/Convergence.h` | `include/XF/Solver/core/Convergence.h` | core = 3 |
| 3 | `include/XF/Solver/LayerCtx.h` | `include/XF/Solver/core/LayerCtx.h` | core = 3 |
| 4 | `include/XF/Solver/Fault.h` | `include/XF/Solver/fault/Fault.h` | fault = 2 |
| 5 | `include/XF/Solver/FaultText.h` | `include/XF/Solver/fault/FaultText.h` | fault = 2 |
| 6 | `include/XF/Solver/Explicit.h` | `include/XF/Solver/algo/Explicit.h` | algo = 4 |
| 7 | `include/XF/Solver/Nonlinear.h` | `include/XF/Solver/algo/Nonlinear.h` | algo = 4 |
| 8 | `include/XF/Solver/Optimization.h` | `include/XF/Solver/algo/Optimization.h` | algo = 4 |
| 9 | `include/XF/Solver/Transient.h` | `include/XF/Solver/algo/Transient.h` | algo = 4 |
| 10 | `include/XF/Solver/Coupled.h` | `include/XF/Solver/coupled/Coupled.h` | coupled = 2 |
| 11 | `include/XF/Solver/CoupledFault.h` | `include/XF/Solver/coupled/CoupledFault.h` | coupled = 2 |
| 12 | `include/XF/Solver/Fluid.h` | `include/XF/Solver/physics/Fluid.h` | physics = 3 |
| 13 | `include/XF/Solver/Heat.h` | `include/XF/Solver/physics/Heat.h` | physics = 3 |
| 14 | `include/XF/Solver/Spectral.h` | `include/XF/Solver/physics/Spectral.h` | physics = 3 |
| 15 | `include/XF/Solver/Fatigue.h` | `include/XF/Solver/fatigue/Fatigue.h` | fatigue = 3 |
| 16 | `include/XF/Solver/FatigueCurve.h` | `include/XF/Solver/fatigue/FatigueCurve.h` | fatigue = 3 |
| 17 | `include/XF/Solver/CycleSpectrum.h` | `include/XF/Solver/fatigue/CycleSpectrum.h` | fatigue = 3 |

⇒ **每个子目录 ≤4 头**（最大 `algo/` 恰 **4** ⇒ **余量 0** ⇒ 再加一个头就必须再切）。
⚠ **第 17 行是本轮新裁**：`CycleSpectrum.h` 是在裁定 138/181「载体下沉」后才落到 `include/XF/Solver/` 的 ⇒ **裁定 180 的定案名单未覆盖它** ⇒ 归属裁为 **`fatigue/`**（依据：裁定 138/181 的语境即疲劳族载体下沉 · `Fatigue.h` 直接 include 它 · `Post/Result.h` 也 include 它 ⇒ 它是**疲劳族的输入载体**；且**保持裁定 180 的「6 个子目录」不变** ⇒ 不新增第 7 个目录）⇒ 详见 `D-10` 裁定 **259**。

### 影响面（**实测** · 口径 + 复算命令 · **以实测为准**）

| 项 | 实测值 | 口径与复算命令 |
|---|---|---|
| 平铺形态 `#include` 指令 | **155** | `grep -rn 'XF/Solver/[A-Za-z0-9_]*\.h' include src tests tools/verify \| wc -l`（⚠ 输出含 **1** 条 `tests/Unit/Gate/__pycache__/*.pyc` 的「binary file matches」告警 ⇒ 文本命中 **154**） |
| 17 个头的 include 守卫行 | **34** | `grep -rn -e '^#ifndef XF_SOLVER' -e '^#define XF_SOLVER' include/XF/Solver \| wc -l`（= 17 头 × 2 行：`#ifndef` + `#define`） |
| `include/XF/Solver` 现状 | **17 头 / 4224 行** | `ls include/XF/Solver/*.h \| wc -l` · `cat include/XF/Solver/*.h \| wc -l` |
| 文档里的 `XF/Solver/` 路径提及 | **1799** | `grep -rn 'XF/Solver/' docs txt \| wc -l`（`docs/DEFECTS` **1496** · `docs/BACKLOG` **229** · `docs/BREAKING-CHANGES.md` **16** · `txt/XF` **12**） |
| ABI 基线 | **5** 份 | `ls -1 docs/ABI/*.txt \| wc -l`（`-abi` / `-abi-ptr` / `-family-name` / `-handle-outdepth` / `-typedef-prose`） |

⚠ **计划件 `docs/DEFECTS/evidence/solver_header_fanout_plan.md` 里的同项数字与上表不一致**（该件写 123 / 51 / 17 头 4179 行 / 389）⇒ ⇒ **两者口径不同 + 行数已随头变更漂移** ⇒ ⇒ **以本表的实测值为准**（口径已写明 + 复算命令可重跑）⇒ ⇒ 该计划件的对应数字**不得**被当作判据引用（会过期的数字写进判据 = 自造缺陷）。

### 为什么必须**单批原子**（**中途态比不做更危险**）

- `tools/failmatrix.py` 按 `.cpp` 的 **include 路径**绑定头 ⇒ 头与 `.cpp` 不同步时**读数静默变成垃圾**（不报错、不判红、只是失真）。
- 17 个头的 **include 守卫名按路径派生** ⇒ 头一动 ⇒ **守卫必须同批改名** ⇒ 漏做 ⇒ `tools/plancheck.py` 判 **P003 红灯 17 处** ⇒ 而**编译器不会报错**（旧守卫名仍合法）⇒ ⇒ 只能靠门禁兜住。
- ⇒ ⇒ **搬迁不可再切分**：可分批的只有**不触碰公共头**的前后置工作（M0 登记 / M2 文档回写 / M3 收口）⇒ ⇒ **M1 是唯一的公共面变更批次**。

### 怎么改（给下游宿主）

- **0.2.0 未发布** ⇒ 宿主**零改动**即可（无已发布宿主依赖旧路径）⇒ ⇒ 本条是**前置登记**，不是迁移指南。
- 若宿主有**自行引用 `XF/Solver/*.h`** 的代码 ⇒ 搬迁落地后按上表改路径 ⇒ ⇒ 届时本条须追加「已执行 + 生效版本」。

### 怎么验证

1. XF 侧：`cmake --preset dev && cmake --build build/dev && ctest --test-dir build/dev`（**全量**）。
2. 门禁全量：`abi.py --check` · `abi_ptr.py --check` · `handle_outdepth.py --check` · `typedef_prose.py --check` · `family_name.py --check` · `gen_stub.py --check` · `depscan.py`（D003 应**归零**）· `failmatrix.py` · `plancheck.py`（**P003 须零命中**）· `lint.py` · `dispatch.py --check`。
3. 旧平铺形态**零命中**：`grep -rn 'XF/Solver/[A-Za-z0-9_]*\.h' include src tests tools/verify`（新路径含 `/` 不被此式匹配）。

**关联**：`D-10` 裁定 **180**（6 子目录定案 · 名单写成时为 16 头）· 裁定 **259**（`CycleSpectrum.h` 归属 + 行数订正 + 不对称裁定）· 裁定 **137 / 138 / 138 / 181**（载体下沉）· 裁定 **206**（include 侧 6 簇 vs `src/Solver` 15 族的**不对称** ⇒ 判为**设计意图**，不追平）· `docs/DEFECTS/evidence/solver_header_fanout_plan.md`（**M0–M3** 分批方案 · §2.2 归属表 · §2.3 待裁点 · §5 施工建议）· `docs/DEFECTS/evidence/solver_dir_asymmetry.md` · `docs/BACKLOG/queue.json`（队列项 `SOLVER-HEADER-FANOUT`）。
### 状态变更记录 · **2026-10-24** · **已执行**（单批原子 · 批 M1）

> 本节为**追加**（**上文历史行逐字不改写**）· 依据 B-8 首段的约定（「搬迁落地后本条须**追加**『已执行』的状态变更记录」）。

- **执行**：`include/XF/Solver/` 的 **17 个公共头**按 **6 个子目录**重组落地（**单批原子** · 一次搬完 · 中途未提交）⇒ **上表 17 行新旧路径逐字有效**（旧路径已不存在）。
- **同批四件不可切分**（全部一次到位）：① 搬头 **17** 个 · ② include 守卫改名 **51 行**（17 头 × 3 行 ⇒ 路径派生名 `XF_SOLVER_<簇>_<NAME>_H`）· ③ `#include` 指令改写 **122 处 / 46 文件** · ④ 重基线 **5 份** ABI 基线 + `docs/DEFECTS/evidence/family_name_list.md` §5.2 机器可读族表块（**494 行**，其中 **169 行**为 Solver 族行）。
- **实测规模**（**口径 · 复算命令**三件套）：

| 项 | 实测值 | 口径与复算命令 |
|---|---|---|
| `#include` 指令改写 | **122 处 / 46 文件** | 口径 = **仅 17 个公共头名**的 `#include "XF/Solver/<簇>/<Name>.h"` 指令 · 扫 `include/ src/ tests/ tools/` 的 `.h`/`.cpp`；**三个独立口径同值**（仅 17 头名 / 任意 `XF/Solver/` / 任意 `Solver/` ⇒ 均 122/46）⇒ 复算：`grep -rn -E '^\s*#\s*include\s*"XF/Solver/[a-z]+/[A-Za-z0-9_]+\.h"' --include=*.h --include=*.cpp include src tests tools` |
| include 守卫改名 | **51 行**（17 × 3） | `#ifndef` 17 + `#define` 17 + `#endif /* … */` 17；复算：`grep -rh -E '^#(ifndef\|define) XF_SOLVER_[A-Z0-9_]+_H$' include/XF/Solver`（34 行）与 `grep -rh -E '^#endif /\* XF_SOLVER_[A-Z0-9_]+_H \*/$' include/XF/Solver`（17 行） |
| 旧平铺形态**代码面**零命中 | **0** | 复算：`grep -rn -E '^\s*#\s*include\s*"XF/Solver/[A-Za-z0-9_]*\.h"' --include=*.h --include=*.cpp include src tests tools` |
| ABI 条目数 | **2213 条零变化**（FL 1262 / FN 450 / EN 501）· 快照仍 **2688 行** · 公共头仍 **69** 个 | 复算：`python3 tools/abi.py --check --root .` ⇒「快照一致（版本 0.2.0，2688 行 / 2213 条条目）」；**变化的只有 17 条 `# <路径>` 标记行**（排序后逐行差 = **34 行 = 17 删 + 17 增**，条目文本逐字不变 ⇒ 印证裁定 191 判定 ②） |
| 生成桩重生成 | **5 个**（`src/Solver/{Coupled,Explicit,Fatigue,Nonlinear,Optimization}/Stub.cpp`） | 复算：`python3 tools/gen_stub.py --check --root .` ⇒「桩同步问题 0 处」；**桩目标目录按文件名派生 ⇒ 桩未挪位** |
| `depscan` D003 扇出软阈 | **归零**（搬迁前 1 处告警 ⇒ 搬迁后 0 处） | 复算：`python3 tools/depscan.py --root .`（**常规档** · **未用** `--strict`） |

- **门禁与测试**（**实测** · 独立构建目录 `/tmp/xf-m1/build` · 全量）：编译 **218/218 目标 · 零 warning 零 error**（旗串含 -Wall -Wextra -Werror -Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion（缺：无））· ctest **100% tests passed, 0 tests failed out of 112（359.90 sec）** · 门禁全量（**全部常规档** · **未用** `--strict`）rc = abi=0 · abi_ptr=0 · depscan=0 · dispatch=0 · failmatrix=0 · family_name=0 · gen_stub=0 · handle_outdepth=0 · lint=0 · plancheck=0 · prose_matrix_check=0 · typedef_prose=0 · xref_anchor=0。
- **下游（不在本批）**：文档路径回写（`txt/XF/**` 与历史证据件里的旧路径提及）**不在本批** ⇒ 归独立批 `SOLVER-DOC-PATH-REWRITE`（队列项 · `blockedBy: SOLVER-HEADER-FANOUT`）⇒ **本条落地后仓内仍存旧路径提及（文档面）**，读者按**上表**反查。

---

## B-9｜梁族公共面：网格**多族**模型 + 族参数 + 显式连接表长度（0.2.0 → 0.3.0）

**性质**：**公共契约变更**（函数签名变 + 结构体变大 + 新公共头）⇒ 宿主**必须改代码并重编**。
**依据**：队列项 `ELEM-BEAM-CONTRACT-BATCH` · D-10 裁定 **251**（族参数 + 显式长度必须同窗）
与 **254**（签名形态 = 另立拓扑族枚举 + 显式连接表长度；退出条件 = A + B）。

### 怎么坏

- ★ **`XfMesh_Create` 的签名变了**（**6 参 → 8 参 · 净增 2**；**新增形参 3**：
  块数 `blockNums` / 块数组 `blocks` / 显式连接表长度 `elemsLen`；
  **移除**原 `elemNums` ⇒ 单元数改由 `blocks[i].elemNums` 给出）：
  - 旧：`XfStatus XfMesh_Create(XfArena*, int64_t nodeNums, const double* coords, int64_t elemNums, const int32_t* elems, XfMesh*)`
  - 新：`XfStatus XfMesh_Create(XfArena*, int64_t nodeNums, const double* coords, int64_t blockNums, const XfElemBlock* blocks, int64_t elemsLen, const int32_t* elems, XfMesh*)`
  - ⇒ 旧调用点**编译失败** ⇒ 这是**好事**：失败落在**编译期**，不落在运行期。
  - ⇒ 语义变化：网格**不再是单族模型**；每块的「求值族 + 拓扑族 + 每单元节点数 + 块内单元数 + 连接表偏移」由调用方**显式给出**；
    **连接表长度**由 `elemsLen` **显式给出** ⇒ 「长度不符」从此**可判定**。
- ★★ **`XfElemGeom` 变大**（末尾追加 `const void* section`）⇒ 旧宿主若仍按 **48 字节**分配该结构 ⇒
  **栈 / 堆缓冲区溢出** ⇒ **本批最高危的一条** ⇒ 必须**全仓单次重编**（旧二进制 + 新库混用 ⇒ 静默越界）。
- **新增公共头** `XF/Elem/Beam.h`（`XfBeamModel` / `XfBeamSection`）⇒ 宿主若要读梁截面参数须**显式 include**。
- **新枚举族** `XfElemFamily`（**拓扑族**）+ **新结构** `XfElemBlock`（**单元块描述**）⇒ 公共面新增两类符号。
- **`XF_ELEM_BEAM2 = 23`**（**只追加**）⇒ 取值域 0..22 的现值**一个不动**；`XF_ELEM_MAX_NODE` **不提升**（仍 24）。
- **`XF_ELEM_LINE` 的尾随注释**去掉「梁」二字（梁已另立族）⇒ **仅注释**，不影响二进制，但**ABI 快照条目变更**。
- ★ **静态描述表的一处取值订正 + 一处口径改判**：
  - `XF_ELEM_TRI2` 的每单元节点数 **3 → 2**（契约面尾注「二节点三角形」）⇒
    **取值变了** ⇒ 宿主若读 `XfElem_AskInfo` ⇒ 这一项看到的值**变了**；
  - ★ **`dim` 字段的口径由「嵌入维数」改判为「族的几何维数（0/1/2/3）」**
    （负责人裁定 **264**）⇒ 依据 = 雅可比单位恒为 `m^dim`（`XfElemPoint.jacobian`）
    ⇒ 壳/面族必须是 **2**、杆/梁族必须是 **1** ⇒ 与「嵌入」读法**互斥**
    ⇒ ⇒ **契约面尾注释随之改写**（ABI 尾注释即契约 ⇒ 本批重基线）；
    - ⇒ ★ **各族的 `dim` 取值一个不变**（`POINT` 0 · `LINE` 1 · 面族 2 · 固体 3）
      ⇒ **宿主读到的数不变**，但**解释规则变了**：若你的代码曾按「嵌入维数」读
      `dim`（例如拿它判断「族是否在 3D 中」）⇒ **该解释已作废** ⇒ 请改读
      「族的几何维数」。
- **`XfElem_Register` 的 `structSize` 判据放宽为「向前兼容」**：
  - `< sizeof(XfElemVtable)` ⇒ **按自带长度截断后接受**（旧插件不再被拒）；
  - `> sizeof(XfElemVtable)` ⇒ **`XF_BAD_PARAM`**（本版本读不懂未来版本的表 ⇒ 拒绝优于误读）；
  - ⇒ **必填槽仍逐槽校验**（短表缺必填槽照样被拒）⇒ 本条**不放宽**任何其它判据。

### 怎么改

1. 调用 `XfMesh_Create` 的宿主：改传**单元块数组**（`XfElemBlock`）与**显式连接表长度**（`elemsLen`）。
   `XfElemBlock.family` 须等于该 `type` 的**规范拓扑族**（库内权威，不符即 `XF_BAD_PARAM`）。
2. 填 `XfElemGeom` 的宿主：**结构体变大** ⇒ **必须重编**（**不得**与新库混用旧二进制）。
3. 读 `XfElem_AskInfo` 的宿主：复核 `TRI2`（节点数 **2**）的取值；`dim` 的
   **取值未变**但**口径已改判**为「族的几何维数（0/1/2/3）」（裁定 264）⇒
   **不得**再按「嵌入维数」解释它。
4. 自带 vtable 的族插件：短表**现在可注册**；但 `structSize` **不得**大于 `sizeof(XfElemVtable)`。
5. ⚠ **缺口 C 不承诺**：**混合族网格**的**拓扑面成立、可解面不成立**（同一网格内不同族要求不同节点自由度宽度 ⇒ 自由度映射无定义）。

### 怎么验证

1. `cmake --preset dev && cmake --build build/dev && ctest --test-dir build/dev`（**全量**）。
2. `python3 tools/abi.py --check --root .`（ABI 基线已随 **0.3.0** 重基线；基线路径**由 `XF_VERSION_*` 宏派生** ⇒ 提 minor 即换路径）。
3. `python3 tools/lint.py --root .` · `plancheck.py --root .` · `depscan.py --root .`（**常规档**）。

### 关联

`docs/BACKLOG/queue.json`（队列项 `ELEM-BEAM-CONTRACT-BATCH`）·
`docs/DEFECTS/evidence/elem_family_param_prep.md`（准备批逐族清单 · 公共面待改点 14 条）·
`docs/DEFECTS/evidence/elem_beam_contract_proposal.md`（梁族契约提案）·
D-10 裁定 **251** / **254** · `include/XF/Mesh/Mesh.h` rev6 · `include/XF/Elem/ElemKernel.h` rev3。

### 状态变更记录 · **2026-10-25** · **准备批落地**（隔离副本 · 未提交）

- **落地范围**：公共面（`Mesh.h` / `ElemKernel.h` / `XF.h` / 新头 `Elem/Beam.h`）+ 实现面
  （`MeshCore.cpp` / `MeshFamily.cpp` / `MeshValidate.cpp` / `ElemInfo.cpp` / `ElemKernelCore.cpp`）
  + 测试面 + ABI 基线重基线（**0.3.0** 路径）+ 版本三元组（`XF_VERSION_MINOR` 2 → 3）。
- **窗口退出条件（A + B）兑现**：① 长度不符 → `XF_BAD_PARAM` · ② 退化 → `XF_MESH_DEGENERATE` ·
  ③ 索引越界 → `XF_BAD_PARAM` · ④ 非流形 → `XF_MESH_NON_MANIFOLD`（**仅对边模板可判定的族**）。
- **提交**：**由负责人统一执行**（本批**未** `git add` / **未** `git commit`）。
