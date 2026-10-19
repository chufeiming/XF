# D-07 — Krylov 族（`Linalg/Iter.h`）的契约裁定（2026-10-20）

> **来源**：`docs/DEFECTS/evidence/iter_contract_cases.md`（ITER-USE-CASE 组员，70 KB，33 条用例、
> 9 类独立 oracle、11 处冲突、8 条未决项）。
> **裁定人**：项目负责人。**组员无权改判据**；本文件每一条都是负责人裁定。
> **本文件不改任何公共头**（`Linalg/Iter.h` 的起草是下一步的负责人活；本文件先定口径）。

---

## 裁定 0（先定一条**事实**，它决定了后面全部）：**公共结构的字段进 ABI 快照**

`tools/abi.py` 的 `FIELD_RE` 记录**公共结构体的字段**，`ENUM_RE` 记录**枚举的成员**。
⇒ **给已冻结的公共结构体追加字段、或给已冻结的公共枚举追加成员，
都会改变 ABI 快照条目** ⇒ 违反「已冻结头只增不改」
（`Sparse.h` rev3 自述的纪律：**快照一旦入库打 tag，再动既有结构体即为破坏性变更**）。

⚠ 这条事实**否掉了一个看起来很自然的方案**：给 `XfPrecondVtable` 末尾追加 `applyRaw` 槽
（`Precond.h` 头注甚至写着"末尾只追加、老实现填 NULL 即可"）——**那恰恰是破坏性变更**。
⇒ `Precond.h` 头注的"末尾只追加"承诺**本身与 `structSize` 严格相等门不自洽**
（结构体一增长 ⇒ 旧表 `structSize` 不等 ⇒ **当场被拒**），
⇒ 该头注必须订正（裁定 3）。

---

## 裁定 1（C-4 + C-1 + 裁定 0）：**0.1.0 的 PCG 只支持内置预条件器**

### 决策
`XfIter_Solve` 的 `precond` 参数**只接受 XF 内置的预条件器族**
（`ILU0` / `ILUK` / `ILUT` / `IC` / `JACOBI`），经**层内私有头**新增的裸缓冲施加函数调用
（`src/Linalg/LinalgInternal.h` 增一组 `XfPrec_ApplyRaw*` 声明）⇒
**公共面零变化、ABI 快照零变化**。

### 代价（明写，不藏）
- **用户自定义预条件器（vtable 通道）暂不支持 PCG** ⇒ 登记为后续项 **ITER-VTABLE2**：
  届时**新建** `include/XF/Linalg/PrecondRaw.h`（承载 vtable v2：追加 `applyRaw` 槽）
  ⇒ 符合 ADR-0016「新增入口一律新建头」⇒ ABI 只增不改。
- 为什么值得：**现在动 vtable = 破坏性变更**（裁定 0）；而"用户 vtable 通道"是
  **插件化生态**的能力，不是 0.1.0 的必需项。
- 另附一条同源结论（组员 C-1）：`Backend.h` 的后端槽签名**冻结在 `XfSolverOpts`/
  `XfSolveReport` 上、带不了预条件器** ⇒ **Krylov 不走后端登记表**（0.1.0 走内建 PCG）
  ⇒ `XF_LINALG_NO_BACKEND` / `XF_LINALG_BACKEND_CAP` **不进** `Iter.h` 的失败矩阵。

---

## 裁定 2（C-2）：**vtable 门语义 = 方案 A**（严格相等门 + version 1→2 + 解引用点防御）

**方向**（为后续项 ITER-VTABLE2 定调，本里程碑不动）：

| 方案 | 内容 | 裁定 |
|---|---|---|
| **A** | 保留**严格相等门**（`structSize == sizeof`、`version == kVtableVersion`）；新增槽时把 `kVtableVersion` 由 1 提到 2 ⇒ **v1 表在登记时被大声拒绝**（`XF_BAD_PARAM`）；**再在唯一解引用新槽的函数里加一道防御**（`version < 2` ⇒ 不读） | ✅ **采纳** |
| B | 门放宽为"区间 + 布局长度"（接受 v1/v2） | ❌ 否决 |
| C | 不动门，`version` 只作文档 | ❌ 否决 |

**为什么否决 B**：B 的"v1 继续可用"换来的不是兼容，是**晚期失败**——
一个 v1 插件在 Krylov 路径上**没有新槽** ⇒ 它要么根本不能用于该路径
（那"继续可用"只对旧路径有意义），要么被**静默地**走旧通道
（而旧通道对 Krylov 的工作向量不适用 ⇒ **静默错误**）。
**XF 的纪律是"大声拒绝"优于"静默降级"**（`Sparse.h` 的 `structSize` 门同款）。
**为什么否决 C**：`version` 会变成纯文档字段 ⇒ 门形同虚设 ⇒ 下一个版本变更又要重新吵一遍。

**A 的代价（登记）**：`kVtableVersion` 1→2 是**一次破坏性变更**（v1 表被拒）——
XF 现在**没有任何插件**（只有内置 ILU/IC 等）⇒ **当下破坏成本为零**；
且拒绝是**大声的**（`XF_BAD_PARAM` + 诊断文本）⇒ 插件作者立刻知道要升级。

---

## 裁定 3（C-8）：订正 `Precond.h` 的 vtable 头注（"末尾只追加"是错的话）

原文承诺"末尾只追加…老实现填 NULL 即可"，但 `structSize` 严格相等门让**结构体一增长
旧表即被拒** ⇒ 插件作者会按旧文写出**装不进去**的表。
⇒ 头注必须改成：**「结构体增长 ⇒ 旧 vtable 的 `structSize` 不等 ⇒ 被登记拒绝
（`XF_BAD_PARAM`，大声拒绝，不是静默）；`version` 是布局版本，登记与取用都要求严格相等」**。
（纯文档修正，接口与 ABI 不动。）

---

## 裁定 4（C-3）：降级原因**用新头自己的枚举**，不给 `Backend.h` 的冻结枚举追加成员

`XfFallbackReason`（`Backend.h`，冻结）没有"迭代路径上预条件器失效"的成员；
而**追加枚举成员同样会改 ABI 快照条目**（裁定 0 的 `ENUM_RE`）⇒ 不可行。
⇒ `Iter.h` **自定义** `XfIterFallbackReason`（新头 ⇒ 新 ABI 条目 ⇒ 只增不改），
**并在头注写明它与 `Backend.h` 的 `XfFallbackReason` 的对应关系**（两份词汇的代价是明写的）。

---

## 裁定 5（C-5 / C-9）：本族**不用** `XF_LINALG_ILL_COND`，错配一律 `XF_LINALG_SHAPE`

- `ILL_COND` 的严重级是 **FATAL**（`Status.h` L2 #3，裁定 3 已定）⇒
  "矩阵不是 SPD"用它 ⇒ 调用方**丢弃整个 Analysis** ⇒ **惩罚过重**。
- ⇒ 本族用 `XF_LINALG_SHAPE`（形状/前提不符）表达"非 SPD / 长度不符 / `valueKind` 错配"；
  **不新增状态码**。
- ⚠ **口径分叉登记**：这与 `Sparse.h` 的口径（对称性声明与结构矛盾 ⇒ `ILL_COND`）**不同**
  ⇒ 必须在 `Iter.h` 头注**显式写明分界**（`ILL_COND` = 解不可信；`SHAPE` = 前提不符、调用方改输入即可）。

---

## 裁定 6（C-7 / C-6 / C-11）：三条口径
- `Iter.h` **只 include `Core/Status.h`**，**不重复定义**任何状态码
  （`XF_LINALG_PRECOND_APPLIC` 已在 `Precond.h` 与 `Status.h` 双定义 ⇒ 不再扩第三层）。
- `XfIterReport` 与 `XfSolveReport` 的同名字段（`status`/`iterNums`/`fallback`/
  `residNorm`/`residRelative`）**口径逐字对齐**；`XfIterReport` **不带**
  `factorBytes`/`factorNums`（那是直解专属指标）。
- 裸缓冲施加**允许 in-place**（与 `XfPrecond_Apply` 同口径）⇒ 注释里写死。

---

## 裁定 7（§6 未决项 2/3/4/6/7/8）：逐条定调

| # | 事项 | 裁定 |
|---|---|---|
| 2 | `XfIterOpts` 带不带 `kind` | **带**（`XfSolverKind` 是跨族共享的算法族词汇，`Backend.h` 也在用） |
| 3 | 「是否复用上一解」是否与 `initPolicy` 合并 | **合并**（否则 G10 判"读了不用"红） |
| 4 | `iterativeTol` 的量纲 | **相对残差**（照 D-05 裁定 5）⇒ 字段注释必须写明是**相对**残差容差 |
| 6 | 非 SPD / 长度 / 值型错配的码 | `XF_LINALG_SHAPE`（**不新增码**，见裁定 5） |
| 7 | 失败时 `report` 写不写 | **不写**（与 `Sparse.h`「失败不写出参」一致） |
| 8 | 新头的实现/桩与冻结头**同批出** | **同批出**（否则 G11（桩同步）与 P005/P006 会长期红）⇒ 我冻结 `Iter.h` 后**立刻**派工实现 + 生成桩 |

---

## 附：负责人对 ABI 事实的独立核验

`tools/abi.py` 的正则（负责人亲自读）：
- `FIELD_RE = r"^\s{4}(?:int32_t|int64_t|...|Xf\w+|const \w+\*?)\s+\**(\w+)\s*(?:\[|;)"` ⇒ **公共结构体的字段进快照**；
- `ENUM_RE = r"typedef\s+enum\s+(\w+)\s*\{(.*?)\}\s*\1\s*;"` ⇒ **枚举成员进快照**。

⇒ 裁定 0 成立 ⇒ 上述全部裁定均建立在"**公共面零变化**"之上。
