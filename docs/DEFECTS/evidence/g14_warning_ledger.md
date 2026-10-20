# G14 门禁告警台账（51 处：W002 42 + W003 9）

> **本文件是 G14（`tools/failmatrix.py`）首次实跑结果的落档台账**。
> 逐条写明：文件:行 · 规则码 · 问题是什么 · 分类 · 消零条件 · 责任项。
> **本项只出方案，不改任何公共头**（`include/XF/**` / `src/**` / `tests/**` / `tools/**` 零改动）。

---

## 0. 元信息与复现

| 项 | 值 |
|---|---|
| 数据源 | `build/g14-ledger/raw_run.txt`（**门禁真实输出逐行落盘，非手抄**） |
| 复现命令 | `python3 tools/failmatrix.py --root .`（WSL 的 Python 3.14.4；Windows 侧 `python`/`python3` 仅是 Microsoft Store 桩，退出码 9009，不可用于复现） |
| 门禁汇总行（原文） | `扫描 61 个公共头（33 个含失败矩阵块 / 28 个无块）/ 状态码登记表 59 码 / 实现文件 12 个` |
| 门禁汇总行（原文） | `发现 0 处违规（0）；告警 51 处（W002 42、W003 9）；登记 0 处（别名 0 项）` |
| 与负责人实测 | **逐字一致**（0 违规 / 51 告警 / W002 42 + W003 9 / 0 登记） |
| 取证脚本 | `build/g14-ledger/{analyze,dump_matrix,calibrate,bucket,fixlist,merge_edits}.py`（只读脚本 + 产物，全部落 `build/`） |
| 中间产物 | `build/g14-ledger/{raw_run.txt, crosscheck.txt, matrix_dump.txt, calibrate.txt, w002_buckets.txt, fixlist.txt, merge_edits.txt}` |

**逐条 51 处的 `文件:行` 均由门禁输出直接给出**（W002 全部定位到 `include/XF/Core/Status.h` 的段内码定义行；W003 全部定位到 `src/**.cpp` 的 `return` 行）——**无一条"未能定位"**。个别条目的**归属头**存在工具口径失真（见 §4 注记与 §8），但**定位行号本身是实的**。

---

## 1. 结论：A / B / C 三类各多少条

| 规则 | 条数 | **A 类（可安全消零）** | **B 类（需实现侧/头侧配合）** | **C 类（有意保留）** |
|---|---|---|---|---|
| **W002**（段内码未被任何矩阵引用） | 42 | **15** | **16** | **11** |
| **W003**（实现返回的码不在其公共头矩阵里） | 9 | **4** | **5** | 0 |
| **合计** | **51** | **19** | **21** | **11** |

**A 类 19 条 ⇒ 落到 40 个公共头矩阵行、55 个「码 → 矩阵行」追加、16 个不同的码**（其中 39 行 / 54 个追加源自 W002 的 15 个码；1 行 / 1 个追加源自 W003 的 `XF_LINALG_SINGULAR`）。全部是**纯注释/失败矩阵文本改动 ⇒ ABI 中性**（依据见 §2.3）。

**一句话**：**51 处告警里，19 处今天就能用「补矩阵文本」消掉（不碰任何结构体字段与枚举成员）；21 处必须先有负责人裁定或补建头级矩阵块；11 处是段内预留码，本来就不该消。**

---

## 2. 判定口径

### 2.1 分类判据（可复核，逐条可回溯）

| 类 | 判据 | 本仓取证方式 |
|---|---|---|
| **A** | 该码已被**公共头的 Doxygen 块（逐入口 `@return`）明文承诺给某个入口**，且该头**有**失败矩阵块 ⇒ **矩阵表漏列** ⇒ 补矩阵文本即消零 | 脚本把每个矩阵行的入口名与该入口的 Doxygen 块配对，取块内 `XF_*` 码集合 |
| **B** | ① 该码已被 Doxygen 块承诺，但**宿主头没有矩阵块**（G14 不覆盖该头）⇒ 消零须先给该头建矩阵块；或 ② 实现与头的落差需**改实现/改既有冻结头** | 同上 + `parse_matrix` 返回 0 行的头清单 |
| **C** | **没有任何公共头的 Doxygen 块承诺该码**（只在 `Core/Status.cpp` 的文本表里出现）⇒ 段内预留码 | 全头全文扫描（排除 `Core/Status.h` 自身的定义行） |

### 2.2 关键事实（决定了 A 类为何成立）

1. **"矩阵列了实现不返的码"是 XF 既有做法，不是新问题。**
   实测：本仓已有 **4 个码**在矩阵里列着、但**任何实现都不返**——
   `XF_LINALG_EIGEN_REALITY` / `XF_LINALG_EIGEN_BASIS`（`Linalg/Eigen.h:332`，入口 `XfEigen_Solve`）、
   `XF_LINALG_ILL_COND`（`Linalg/Oper.h:379`，入口 `XfMat_CheckSymmetry`）、
   `XF_LINALG_NO_BACKEND`（`Linalg/Backend.h:365`，入口 `XfBackend_Select`）。
   ⇒ **"矩阵承诺了一个尚未落地的码"在 XF 是被接受的形态** ⇒ A 类补写只是让**矩阵追平同一份头里已有的 `@return` 散文**，不新增任何承诺。
2. **骨架期矩阵是占位符。** 33 个有矩阵块的头里，`IO/*` `Form/*` `Field/Boundary.h` `Material/*` `Post/*` `Runtime/*` `Solver/*` `Comp/Registry.h` `Math/Tensor.h` 的码列一律是
   `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW` —— 那是**入口未落地时的占位**，而同一头的 `@return` 散文早已写明该入口将来会返哪些码。⇒ **矩阵落后于散文**。
3. **A 类里有 2 行是"实现已经返了、只有矩阵落后"**：`Math/Tensor.h:260`（`XfEigen_Symmetric3`）与 `:263`（`XfQuat_Normalize`）——
   实现见 `src/Math/Tensor/Tensor.cpp:225`（返 `XF_MATH_NO_CONVERGE`）与 `:768`（返 `XF_MATH_SINGULAR`），散文见 `Tensor.h:163-164` 与 `:204-205`。**三处（实现/散文/矩阵）只差矩阵。**
4. **A 类另有 37 行属"散文已承诺、模块仍是 Stub"**：IO / Form / Field / Material / Post / Runtime / Solver / Comp 八个域的实现全是 `Stub.cpp`（恒返 `XF_NOT_IMPLEMENTED`）⇒ 补写后矩阵仍**不与当前实现矛盾**（模块本来就未落地），且**补写后矩阵与散文自洽**。

### 2.3 ABI 中性依据（实测 `tools/abi.py`）

`tools/abi.py` 自己的文件头写着：**「快照内容只取签名与枚举，不取注释」**（`tools/abi.py:20-22`）。其三条判据是：

- `SIG_RE`（`tools/abi.py:32`）只抓 **函数声明行**；
- `ENUM_RE`（`tools/abi.py:33`）抓 **`typedef enum X { … } X;` 整块**；
- `FIELD_RE`（`tools/abi.py:34`）抓 **结构体字段行**。

⇒ **补失败矩阵表单元 / 补 `@return` 散文**：不动任何函数签名、不动任何枚举体、不动任何结构体字段 ⇒ **ABI 快照逐字不变**。
⚠ **但**：改**既有枚举成员的行内注释**会改 `ENUM_RE` 命中的整块 ⇒ **破坏性变更**。**本台账的 A 类清单里没有任何一条改 `Core/Status.h` 的 `#define … ///<` 行**（`Status.h` 全文零改动），故不触此雷。

### 2.4 与既有裁定的对齐（不是缺陷的那些，不要当缺陷）

- ⚠ **D-10 裁定 41 / 42 的跨族码义分叉（稀疏 `ILL_COND` vs 稠密 `SHAPE`；稠密 `tol <= 0` 取默认 2⁻²⁶ 而稀疏仍拒）**——
  经核对，**本 51 处告警中无一涉及这两个分叉**：`XF_LINALG_ILL_COND` 与 `XF_LINALG_SHAPE` **都已被矩阵引用**（`Oper.h:379` / `Dense.h:521` 等）⇒ 不在 W002 名单里；`tol` 口径与状态码无关。**故那两处分叉既不是本台账的 A/B/C 任一类，也不受本台账影响。**
- **D-08 裁定 16**（既有头失败矩阵漏写 ⇒ 登记为缺陷项）已由 `FAILMATRIX-01` / `FAILMATRIX-01A` **执行完毕并关闭**（`docs/BACKLOG/queue.json`）⇒ **本台账的 B 类必须另立新队列项**，不得挂回已关闭项。
- **D-08 裁定 30**（`Oper.h` 按实现事实补齐，双层补写）= 本台账 A 类的**方法论先例**：按实现取数路径逐条补 `@return` + 汇总矩阵，纯注释、ABI 零变化。
- **D-08 裁定 31**（`XfPrecond_Apply` 撤回归一）= `Precond.h` rev5 已把 `XF_STALE_HANDLE` 列入矩阵与 `@return`；**本台账 W003 的 Precond 两处是同一条公共入口上**的**另一码**（`XF_LINALG_SINGULAR`），处理路径相同。

---

## 3. W002 逐条台账（42 条）

> 规则：**段内码未被任何入口失败矩阵引用**。全部定位在 `include/XF/Core/Status.h` 的 `#define` 行。

### 3.1 A 类（15 条）—— 矩阵漏列，散文已承诺

| # | 文件:行 | 规则 | 码（段/序号） | 问题是什么 | 分类 | 消零条件 | 责任项 |
|---|---|---|---|---|---|---|---|
| W002-01 | `include/XF/Core/Status.h:107` | W002 | `XF_IO_NO_STREAM`（CORE 8） | 头已承诺：`IO/Stream.h:114-115`（"未注册返回 `XF_IO_NO_STREAM`"，且"所有 IO 入口返回"）、`IO/MeshIO.h:127`、`IO/ModelIO.h:114`；`IO/Stream.h` 矩阵 `XfStream_Register`/`XfStream_Open` 行未列 | **A** | `IO/Stream.h:215-216`、`IO/MeshIO.h:156`、`IO/ModelIO.h:142` 四行补该码 | `G14-A` |
| W002-02 | `include/XF/Core/Status.h:234` | W002 | `XF_IO_OPEN_FAILED`（IO 1） | 头已承诺：`IO/Stream.h:127-128`、`Comp/Registry.h:142`、`Runtime/Session.h:145`；三个头的矩阵对应行未列 | **A** | `IO/Stream.h:216`、`Comp/Registry.h:204`、`Runtime/Session.h:193` 三行补该码 | `G14-A` |
| W002-03 | `include/XF/Core/Status.h:235` | W002 | `XF_IO_WRITE_FAILED`（IO 2） | 头已承诺：`IO/Stream.h:78,155`、`IO/MeshIO.h:108`、`IO/ModelIO.h:96`、`IO/ResultIO.h:121,134`、`Runtime/Session.h:130`；对应矩阵行未列 | **A** | `IO/Stream.h:218`、`IO/MeshIO.h:155`、`IO/ModelIO.h:141`、`IO/ResultIO.h:156-157`、`Runtime/Session.h:192` 六行补该码 | `G14-A` |
| W002-04 | `include/XF/Core/Status.h:236` | W002 | `XF_IO_MALFORMED`（IO 3） | 头已承诺：`IO/MeshIO.h:128`、`IO/ModelIO.h:115`、`Runtime/Session.h:146,161`；对应矩阵行未列 | **A** | `IO/MeshIO.h:156`、`IO/ModelIO.h:142`、`Runtime/Session.h:193-194` 四行补该码 | `G14-A` |
| W002-05 | `include/XF/Core/Status.h:237` | W002 | `XF_IO_BOMB`（IO 4） | 头已承诺：`IO/Stream.h:17,128,142,155`、`IO/MeshIO.h:109,128`、`IO/ModelIO.h:97,117`；对应矩阵行未列 | **A** | `IO/Stream.h:216-218`、`IO/MeshIO.h:155-156`、`IO/ModelIO.h:141-142` 七行补该码 | `G14-A` |
| W002-06 | `include/XF/Core/Status.h:238` | W002 | `XF_IO_UNSUPPORTED`（IO 5） | 头已承诺：`IO/Stream.h:168,178`、`IO/MeshIO.h:130`、`IO/ResultIO.h:106`；对应矩阵行未列 | **A** | `IO/Stream.h:219-220`、`IO/MeshIO.h:156`、`IO/ResultIO.h:155` 四行补该码 | `G14-A` |
| W002-07 | `include/XF/Core/Status.h:116` | W002 | `XF_MATH_SINGULAR`（MATH 1） | 头已承诺：`Math/Tensor.h:204-205`（`XfQuat_Normalize`）**且实现已返**（`src/Math/Tensor/Tensor.cpp:768`）；另有 `Form/Constraint.h:190`、`Solver/Optimization.h:190` 承诺 | **A** | `Math/Tensor.h:263`、`Form/Constraint.h:233`、`Solver/Optimization.h:223` 三行补该码 | `G14-A` |
| W002-08 | `include/XF/Core/Status.h:117` | W002 | `XF_MATH_NO_CONVERGE`（MATH 2） | 头已承诺：`Math/Tensor.h:163-164`（`XfEigen_Symmetric3`）**且实现已返**（`src/Math/Tensor/Tensor.cpp:225`、`src/Math/Quadrature/Quadrature.cpp:432`）；另有 `Post/Result.h:177`、`Solver/Fluid.h:187`、`Solver/Optimization.h:147` 承诺 | **A** | `Math/Tensor.h:260`、`Post/Result.h:203`、`Solver/Fluid.h:218`、`Solver/Optimization.h:220` 四行补该码 | `G14-A` |
| W002-09 | `include/XF/Core/Status.h:130` | W002 | `XF_MESH_NOT_FOUND`（MESH 1） | 头已承诺：`Field/Boundary.h:111,141`、`Form/Assembly.h:116`、`Form/Constraint.h:122,138,171,206`、`Form/Contact.h:128`、`Solver/Analysis.h:166`（"步不是网格实体，故复用该码"）；9 个矩阵行未列 | **A** | `Field/Boundary.h:165,167`、`Form/Assembly.h:191`、`Form/Constraint.h:229,230,232,234`、`Form/Contact.h:239`、`Solver/Analysis.h:228` 九行补该码 | `G14-A` |
| W002-10 | `include/XF/Core/Status.h:131` | W002 | `XF_MESH_DUPLICATE`（MESH 2） | 头已承诺：`Form/Constraint.h:107`（`XfConstraint_AddSpc`，"返回 `XF_MESH_DUPLICATE` 且不添加"）；矩阵未列 | **A** | `Form/Constraint.h:228` 补该码 | `G14-A` |
| W002-11 | `include/XF/Core/Status.h:132` | W002 | `XF_MESH_DEGENERATE`（MESH 3） | 头已承诺：`IO/MeshIO.h:129`、`Solver/Fluid.h:171`；另 `Mesh/Quality.h:198,217,237`、`Mesh/Mesh.h:196,243`、`Mesh/Repair.h:148,154`（宿主头无矩阵块 ⇒ 归 B 类，见 W002-26 起） | **A** | `IO/MeshIO.h:156`、`Solver/Fluid.h:217` 两行补该码 | `G14-A` |
| W002-12 | `include/XF/Core/Status.h:133` | W002 | `XF_MESH_NON_MANIFOLD`（MESH 4） | 头已承诺：`IO/MeshIO.h:129`；另 `Mesh/Mesh.h:196`、`Mesh/Repair.h:149`、`Mesh/Sew.h:164`（宿主头无矩阵块 ⇒ 归 B 类） | **A** | `IO/MeshIO.h:156` 补该码 | `G14-A` |
| W002-13 | `include/XF/Core/Status.h:221` | W002 | `XF_MATL_STATE_INVALID`（MATERIAL 1） | 头已承诺：`Material/Damage.h:114,155`、`Material/Plasticity.h:23,151,192`；对应矩阵行未列 | **A** | `Material/Damage.h:194`、`Material/Plasticity.h:237` 两行补该码 | `G14-A` |
| W002-14 | `include/XF/Core/Status.h:222` | W002 | `XF_MATL_YIELD`（MATERIAL 2） | 头已承诺：`Material/Plasticity.h:192`；对应矩阵行未列 | **A** | `Material/Plasticity.h:237` 补该码 | `G14-A` |
| W002-15 | `include/XF/Core/Status.h:103` | W002 | `XF_WRONG_DOMAIN`（CORE 4） | 头已承诺：`IO/Stream.h:203`、`Runtime/Session.h:103`、`Form/Constraint.h:190`（另 `Core/Handle.h:70` 注记，宿主头无矩阵块）；对应矩阵行未列 | **A** | `IO/Stream.h:223`、`Runtime/Session.h:190`、`Form/Constraint.h:233` 三行补该码 | `G14-A` |

### 3.2 B 类（16 条）—— 宿主头**无矩阵块**，消零须先建块

> 共同事实：这 16 个码都**已被公共头的 Doxygen 块明文承诺**给某个入口，但那个入口所在的头**没有**「入口失败矩阵」块 ⇒ G14 不覆盖它（覆盖缺口 ①：61 个头里 28 个无块）⇒ **矩阵里无处可列**。

| # | 文件:行 | 规则 | 码（段/序号） | 问题是什么 | 分类 | 消零条件 | 责任项 |
|---|---|---|---|---|---|---|---|
| W002-16 | `include/XF/Core/Status.h:138` | W002 | `XF_ELEM_TYPE_MISMATCH`（ELEM 1） | 承诺处 `Mesh/Topology.h:79`（`XfMesh_ElemNodes`）——该头**无矩阵块** | **B** | 给 `Mesh/Topology.h` 建失败矩阵块并列入该码 | `G14-NOMATRIX-HEAD` |
| W002-17 | `include/XF/Core/Status.h:139` | W002 | `XF_ELEM_JACOBIAN`（ELEM 2） | 承诺处 `Elem/Eval.h:189,246`、`Mesh/Quality.h:259` —— 两头**均无矩阵块** | **B** | 给 `Elem/Eval.h`、`Mesh/Quality.h` 建块并列入 | `G14-NOMATRIX-HEAD` |
| W002-18 | `include/XF/Core/Status.h:140` | W002 | `XF_ELEM_NOT_SUPPORTED`（ELEM 3） | 承诺处 `Elem/ElemKernel.h:350`、`Elem/Eval.h:177,198,245,263,278,293,322,339` —— **无矩阵块** | **B** | 给 `Elem/ElemKernel.h`、`Elem/Eval.h` 建块并列入 | `G14-NOMATRIX-HEAD` |
| W002-19 | `include/XF/Core/Status.h:189` | W002 | `XF_FIELD_PERM_NOT_BIJECTIVE`（FIELD 1） | 承诺处 `Field/DofReorder.h:154,236` —— **无矩阵块** | **B** | 给 `Field/DofReorder.h` 建块并列入 | `G14-NOMATRIX-HEAD` |
| W002-20 | `include/XF/Core/Status.h:190` | W002 | `XF_FIELD_PERM_VERIFY_FAILED`（FIELD 2） | 承诺处 `Field/DofReorder.h:172,187,237` —— **无矩阵块** | **B** | 同上 | `G14-NOMATRIX-HEAD` |
| W002-21 | `include/XF/Core/Status.h:191` | W002 | `XF_FIELD_SUBSET_INVALID`（FIELD 3） | 承诺处 `Field/DofReorder.h:259,280,343,365` —— **无矩阵块** | **B** | 同上 | `G14-NOMATRIX-HEAD` |
| W002-22 | `include/XF/Core/Status.h:192` | W002 | `XF_FIELD_RANK_MISMATCH`（FIELD 4） | 承诺处 `Field/DofReorder.h:300` —— **无矩阵块** | **B** | 同上 | `G14-NOMATRIX-HEAD` |
| W002-23 | `include/XF/Core/Status.h:193` | W002 | `XF_FIELD_DOFMAP_STALE`（FIELD 5） | 承诺处 `Field/DofReorder.h:260,319,341,388` —— **无矩阵块** | **B** | 同上 | `G14-NOMATRIX-HEAD` |
| W002-24 | `include/XF/Core/Status.h:194` | W002 | `XF_FIELD_WEIGHT_ROW`（FIELD 6） | 承诺处 `Field/DofReorder.h:367` —— **无矩阵块** | **B** | 同上 | `G14-NOMATRIX-HEAD` |
| W002-25 | `include/XF/Core/Status.h:172` | W002 | `XF_MESH_NOT_PARTITIONED`（MESH 5） | 承诺处 `Mesh/Topology.h:232` —— **无矩阵块** | **B** | 给 `Mesh/Topology.h` 建块并列入 | `G14-NOMATRIX-HEAD` |
| W002-26 | `include/XF/Core/Status.h:173` | W002 | `XF_MESH_DOF_MISMATCH`（MESH 6） | 承诺处 `Mesh/Topology.h:255` —— **无矩阵块** | **B** | 同上 | `G14-NOMATRIX-HEAD` |
| W002-27 | `include/XF/Core/Status.h:174` | W002 | `XF_MESH_NOT_SEWN`（MESH 7） | 承诺处 `Mesh/Sew.h:183,196,213,228,244`、`Mesh/Repair.h:161` —— **均无矩阵块** | **B** | 给 `Mesh/Sew.h`、`Mesh/Repair.h` 建块并列入 | `G14-NOMATRIX-HEAD` |
| W002-28 | `include/XF/Core/Status.h:175` | W002 | `XF_MESH_NOT_CONFORMING`（MESH 8） | 承诺处 `Mesh/Sew.h:164` —— **无矩阵块** | **B** | 给 `Mesh/Sew.h` 建块并列入 | `G14-NOMATRIX-HEAD` |
| W002-29 | `include/XF/Core/Status.h:176` | W002 | `XF_MESH_BAD_ORIENTATION`（MESH 9） | 承诺处 `Mesh/Sew.h:165` —— **无矩阵块** | **B** | 同上 | `G14-NOMATRIX-HEAD` |
| W002-30 | `include/XF/Core/Status.h:118` | W002 | `XF_MATH_DOMAIN`（MATH 3） | 承诺处 `Solver/Fatigue.h:203`（"**不是错误**：外推段本就不该用"）—— `Solver/Fatigue.h` **无矩阵块** | **B** | 给 `Solver/Fatigue.h` 建块并列入 | `G14-NOMATRIX-HEAD` |
| W002-31 | `include/XF/Core/Status.h:154` | W002 | `XF_LINALG_BACKEND_CAP`（LINALG 9） | 承诺处 `Linalg/Sparse.h:290`（`XfMat_Solve`）—— `Linalg/Sparse.h` **无矩阵块**；且该处明写「⚠ **两者本层当前不可达**：本层无后端注册表 ⇒ 实现从不返回这两个码；**保留**以备后端接入后的语义，删属改契约，须走 minor 提升 + 接口评审」 | **B** | 给 `Linalg/Sparse.h` 建块并列入（该码属**契约预留**，建块时应保留"当前不可达"标注） | `G14-SPARSE-MATRIX` |

### 3.3 C 类（11 条）—— 段内预留码，**有意保留**

> 共同事实：**没有任何公共头的 Doxygen 块承诺这些码**（全仓只在 `Core/Status.cpp` 的文本表 `case XF_…:` 里出现）⇒ 它们是**段内预留序号**，G14 的 W002 文案本身就写着「可能是为未来能力预留的段内码，**不是缺陷**」。

| # | 文件:行 | 规则 | 码（段/序号） | 为什么是 C 类（不消零的理由） | 分类 | 消零条件 | 责任项 |
|---|---|---|---|---|---|---|---|
| W002-32 | `include/XF/Core/Status.h:202` | W002 | `XF_CONSTRAINT_RANK_DEFICIENT`（FORM 1） | L7 约束域**无任何公共头承诺**它；`Form/Constraint.h` 有矩阵块但**码列里没有它**，实现侧（`src/Form/Constraint/Stub.cpp`）恒返 `XF_NOT_IMPLEMENTED` ⇒ 纯预留 | **C** | 约束秩亏判据落地（能真返该码）且 `Form/Constraint.h` 把它列进矩阵 | `G14-C-RESERVED`（登记） |
| W002-33 | `include/XF/Core/Status.h:203` | W002 | `XF_CONSTRAINT_CONFLICT`（FORM 2） | 同上（约束相互矛盾，SPC 与 Dirichlet 异值并存） | **C** | 同上 | `G14-C-RESERVED`（登记） |
| W002-34 | `include/XF/Core/Status.h:204` | W002 | `XF_CONTACT_PENETRATION`（FORM 3） | L7 接触域**无任何公共头承诺**它（`Form/Contact.h` 的码列与散文都没有）；实现为 Stub ⇒ 纯预留 | **C** | 穿透判据落地且列入 `Form/Contact.h` 矩阵 | `G14-C-RESERVED`（登记） |
| W002-35 | `include/XF/Core/Status.h:205` | W002 | `XF_CONTACT_CHATTER`（FORM 4） | 同上（接触状态抖动） | **C** | 同上 | `G14-C-RESERVED`（登记） |
| W002-36 | `include/XF/Core/Status.h:206` | W002 | `XF_CONTACT_FRICTION_STATE`（FORM 5） | 同上（摩擦状态振荡） | **C** | 同上 | `G14-C-RESERVED`（登记） |
| W002-37 | `include/XF/Core/Status.h:177` | W002 | `XF_MESH_SYMMETRY_BROKEN`（MESH 10） | `Status.h:177` 自己写「详见 `Symmetry.h`」，但 **`Mesh/Symmetry.h` 的散文只提 `XF_MESH_DEGENERATE`，从未提它** ⇒ 纯预留（连"承诺"都还没有） | **C** | 对称性五项校验落地并列入 `Mesh/Symmetry.h` | `G14-C-RESERVED`（登记） |
| W002-38 | `include/XF/Core/Status.h:211` | W002 | `XF_SOLVER_NO_CONVERGE`（SOLVER 1） | **制度性留空**：`Status.h:211-212` 自己写着「迭代达上限仍未满足准则（数值结果，非内核失败）… 细节走 `XfConvergeFault`，**不入状态码**（`00 篇 §1.1`）」⇒ XF「数值失败与状态码严格分离」的总纲**要求**它不被使用 | **C** | 制度变更（`00 篇 §1.1` / `09 篇 §7` 改口径）才可能启用 ⇒ **不消零** | `G14-C-RESERVED`（登记） |
| W002-39 | `include/XF/Core/Status.h:213` | W002 | `XF_SOLVER_STEP_CUTBACK_MAX`（SOLVER 2） | 步长二分上限判据尚未落地（L8 非线性/弧长族未实现，实现为 Stub） | **C** | 非线性步长控制落地且列入 `Solver/Nonlinear.h` 矩阵 | `G14-C-RESERVED`（登记） |
| W002-40 | `include/XF/Core/Status.h:214` | W002 | `XF_SOLVER_SNAPBACK`（SOLVER 3） | 弧长法 snap-back 判据尚未落地 | **C** | 同上 | `G14-C-RESERVED`（登记） |
| W002-41 | `include/XF/Core/Status.h:215` | W002 | `XF_SOLVER_ENERGY_DIVERGE`（SOLVER 4） | 能量平衡发散判据尚未落地 | **C** | 同上 | `G14-C-RESERVED`（登记） |
| W002-42 | `include/XF/Core/Status.h:216` | W002 | `XF_SOLVER_COUPLE_NOT_CONV`（SOLVER 5） | 耦合不收敛判据尚未落地（`Solver/Coupled.h` **无矩阵块**，且散文只复用 `XF_MATH_NO_CONVERGE`） | **C** | 耦合判据落地并列入 `Solver/Coupled.h` 矩阵 | `G14-C-RESERVED`（登记） |

---

## 4. W003 逐条台账（9 条）

> 规则：**实现返回的码未出现在其公共头矩阵里**。全部定位到 `src/**.cpp` 的 `return XF_…;` 行。
> ⚠ **工具口径失真（覆盖缺口 ②）**：W003 的比较对象是「实现文件 × 其 include 的**有矩阵块**的公共头」的并集 ⇒ **归错头**、**无法定位到具体入口**。下表已逐条改判到**真正的公共入口**。

| # | 文件:行 | 规则 | 实现的码 | 真相在哪 / 问题是什么 | 分类 | 消零条件 | 责任项 |
|---|---|---|---|---|---|---|---|
| W003-01 | `src/Linalg/Precond/Precond.cpp:656` | W003 | `XF_LINALG_SINGULAR` | **头漏写**（非实现越界）：`ApplyIlu` 的 ILU 因子出现**零主元** ⇒ 该码经 `XfPrecond_Apply`（`Precond.cpp:2457-2458` → `:2460` 原样透传）**直达公共调用方**；`Precond.h` 的 `XfPrecond_Apply` 矩阵行（`Precond.h:382-383`）与 `@return`（`Precond.h:238-240`）**都没提它**。旁证：`src/Linalg/Iter/Iter.cpp:147-153` 明写"预条件层可能返回 `XF_LINALG_SINGULAR` … 该码**不在** `Iter.h` 的失败矩阵里 ⇒ 归一为 `XF_LINALG_PRECOND_APPLIC`（…而**不是**原样透传（透传会让调用方收到契约外的码））" ⇒ **项目自己的口径就是"契约外透传是坏事"** | **A** | `Precond.h:382-383` 矩阵行 + `Precond.h:238-240` 的 `@return`/`@retval` **双层**补 `XF_LINALG_SINGULAR`（依 D-08 裁定 30 体例） | `G14-PRECOND-SINGULAR` |
| W003-02 | `src/Linalg/Precond/Precond.cpp:679` | W003 | `XF_LINALG_SINGULAR` | 同上（`ApplyIc` 的**零对角元** ⇒ IC 预条件器奇异）⇒ 与 W003-01 同一入口、同一处编辑 | **A** | 同上（**同一处编辑同时消零 W003-01 与 W003-02**） | `G14-PRECOND-SINGULAR` |
| W003-03 | `src/Linalg/Solve/Solve.cpp:366` | W003 | `XF_LINALG_SINGULAR` | **头漏写 + 工具归错头**：该 `return` 在 `Eliminate()`（`Solve.cpp:357`）⇒ 属稀疏直解路径 `XfMat_Factorize` / `XfMat_Solve`，其公共头是 **`Linalg/Sparse.h`（无矩阵块）**；`Linalg/Sparse.h:287` 的 `@return` **已明文承诺**「直解遇零/近零主元返回 `XF_LINALG_SINGULAR`（rev4 补入本矩阵）」⇒ **散文已就位、只缺矩阵块**。告警把它记到 `Ordering.h` 名下是工具口径失真 | **B** | 给 `Linalg/Sparse.h` 建**整块**失败矩阵（含 `XfMat_Solve` / `XfMat_Factorize` 两行，按其 `@return` 散文逐条落码） | `G14-SPARSE-MATRIX` |
| W003-04 | `src/Linalg/Solve/Solve.cpp:370` | W003 | `XF_LINALG_SINGULAR` | 同上（**数值**主元近零）⇒ 同一处编辑 | **B** | 同上 | `G14-SPARSE-MATRIX` |
| W003-05 | `src/Linalg/Solve/Solve.cpp:920` | W003 | `XF_INVALID_DATA` | **头漏写**：稀疏装配发现「结构与模式不符（内部一致性）」⇒ 返 `XF_INVALID_DATA`（`Status.h:106`「数据不变量被破坏（内部一致性检查失败）」）。⚠ **`Linalg/Sparse.h` 的 `@return` 从头到尾没提它**（散文只列了 `BAD_PARAM`/`NO_CONVERGE`/`SINGULAR`/`FILL_EXCEED`/`NO_BACKEND`/`BACKEND_CAP`/`STALE_HANDLE`/`ILL_COND`/`NOT_IMPLEMENTED`/`OOM`/`SHAPE`）⇒ **既是矩阵漏写、也是散文漏写**。另需裁定：*"内部一致性失败"* 是否属**公共契约**（`XF_INVALID_DATA` 是公共 Core 段码，且 `Backend.h:364` 已在矩阵里列过它 ⇒ 公共面已承认这类码对外可见） | **B** | 负责人先裁定"内部一致性失败是否对公共调用方可见"；若可 ⇒ `Sparse.h` 的 `@return` + 矩阵**双层**补 `XF_INVALID_DATA`；若不可 ⇒ **改实现**（改返 `XF_BAD_PARAM` 或 `XF_LINALG_SHAPE`）并同步改冻结测试断言 | `G14-SPARSE-MATRIX`（含裁定子项） |
| W003-06 | `src/Linalg/Solve/Solve.cpp:928` | W003 | `XF_INVALID_DATA` | 同上（另一处分派槽查找失败）⇒ 同一处编辑 | **B** | 同上 | `G14-SPARSE-MATRIX`（含裁定子项） |
| W003-07 | `src/Linalg/Solve/Solve.cpp:950` | W003 | `XF_STALE_HANDLE` | **头漏写 + 工具归错头**：`Decompose()`（`Solve.cpp:943`）取不到 Arena（句柄失效）⇒ 返 `XF_STALE_HANDLE`；`Linalg/Sparse.h:292` 的 `@return` **已明文承诺**「矩阵/场句柄失效返回 `XF_STALE_HANDLE`」⇒ 散文已就位、只缺矩阵块。⚠ 旁证：**同层同错同码**已由 D-08 裁定 30/31 在 `Oper.h` / `Precond.h` 落地 ⇒ `Sparse.h` 侧补齐是**归队**，不是新语义 | **B** | 同 W003-03（`Linalg/Sparse.h` 建整块矩阵） | `G14-SPARSE-MATRIX` |
| W003-08 | `src/Math/Tensor/Tensor.cpp:225` | W003 | `XF_MATH_NO_CONVERGE` | **头漏写**（非实现越界）：QL 迭代超 64 步 ⇒ 返 `XF_MATH_NO_CONVERGE`；同一头 `Math/Tensor.h:163-164` 的 `@return` **已明文承诺**（"QL 迭代超上限返回 `XF_MATH_NO_CONVERGE` 且不写出参"）⇒ **实现/散文一致，只有矩阵落后** | **A** | `Math/Tensor.h:260` 矩阵行补 `XF_MATH_NO_CONVERGE`（**与 W002-08 是同一处编辑** ⇒ 一处消两条） | `G14-A` |
| W003-09 | `src/Math/Tensor/Tensor.cpp:768` | W003 | `XF_MATH_SINGULAR` | **头漏写**：`XfQuat_Normalize` 模长为零 ⇒ 返 `XF_MATH_SINGULAR`；`Math/Tensor.h:204-205` 的 `@return` **已明文承诺** ⇒ 同上 | **A** | `Math/Tensor.h:263` 矩阵行补 `XF_MATH_SINGULAR`（**与 W002-07 同一处编辑**） | `G14-A` |

### 4.1 W003 的"实现越界"判定汇总

**9 条中 0 条判为"实现越界"**，全部是**头漏写**（含 5 条被工具归错头）。理由：

- 这 9 个码（`XF_LINALG_SINGULAR` / `XF_INVALID_DATA` / `XF_STALE_HANDLE` / `XF_MATH_NO_CONVERGE` / `XF_MATH_SINGULAR`）**都是公共状态面上已登记的码**，不是"层内接缝的内部码"；
- 其中 8 个**已被同层或邻层的公共矩阵列过**（`Dense.h:516,519,520,522`、`Eigen.h:334`、`Oper.h:379`、`Backend.h:364`、`Iter.h:162-164`）⇒ 它们**本来就是公共契约的一部分**，某层不列是**该层的漏写**，不是实现的越权；
- 唯一"散文也没提"的是 `XF_INVALID_DATA`（W003-05/06）⇒ 已单列为**需裁定的子项**（改头 or 改实现），不预判。

---

## 5. A 类可执行改法清单（交负责人批量执行）

> **执行口径**：只改**失败矩阵表的码列单元**与（Precond 一处）**`@return` 散文**；
> **不动**任何函数签名、枚举体、结构体字段 ⇒ **ABI 快照逐字不变**（`tools/abi.py` 依据见 §2.3）。
> **统一用全名**（`XF_IO_BOMB` 等）而非短名：短名会触发门禁的**短名消歧**（`SINGULAR` 同时匹配 `XF_MATH_SINGULAR` 与 `XF_LINALG_SINGULAR` ⇒ F002 判红）。
> ⚠ **4 行折行**：下表标 ⚠ 的 4 行加码后会超 120 列硬限（`tools/lint.py:183` L003）⇒ **须折成续行**；门禁的矩阵解析器**支持续行**（无入口名的行上的码归到上一行，见 `tools/failmatrix.py:346-354`）⇒ 折行不破坏 G14 解析。
> ⚠ **列宽**：这批"骨架期"矩阵的码列本来就**不与分隔线对齐**（分隔线码列宽 27，码列内容宽 39）⇒ 追加码只延长该行，**不需要重排分隔线**；出参列自然右移。

### 5.1 矩阵行改法（39 行，源自 W002；每行给出"现 → 新"）

| # | 文件:行 | 入口 | 追加的码 | 改后码列 |
|---|---|---|---|---|
| A-01 | `include/XF/Comp/Registry.h:204` | `XfReg_LoadPlugin` | `XF_IO_OPEN_FAILED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_OPEN_FAILED` |
| A-02 | `include/XF/Field/Boundary.h:165` | `XfBoundary_Add` | `XF_MESH_NOT_FOUND` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MESH_NOT_FOUND` |
| A-03 | `include/XF/Field/Boundary.h:167` | `XfBoundary_Symmetry` | `XF_MESH_NOT_FOUND` | 同上 |
| A-04 | `include/XF/Form/Assembly.h:191` | `XfAssembly_ElemNodes` | `XF_MESH_NOT_FOUND` | 同上 |
| A-05 | `include/XF/Form/Constraint.h:228` | `XfConstraint_AddSpc` | `XF_MESH_DUPLICATE` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MESH_DUPLICATE` |
| A-06 | `include/XF/Form/Constraint.h:229` | `XfConstraint_AddLinearMpc` | `XF_MESH_NOT_FOUND` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MESH_NOT_FOUND` |
| A-07 | `include/XF/Form/Constraint.h:230` | `XfConstraint_AddRigidRegion` | `XF_MESH_NOT_FOUND` | 同上 |
| A-08 | `include/XF/Form/Constraint.h:232` | `XfConstraint_ChooseMethod` | `XF_MESH_NOT_FOUND` | 同上 |
| A-09 | `include/XF/Form/Constraint.h:233` | `XfConstraint_Apply` | `XF_MATH_SINGULAR` + `XF_WRONG_DOMAIN` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MATH_SINGULAR / XF_WRONG_DOMAIN` |
| A-10 | `include/XF/Form/Constraint.h:234` | `XfConstraint_AskReaction` | `XF_MESH_NOT_FOUND` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MESH_NOT_FOUND` |
| A-11 | `include/XF/Form/Contact.h:239` | `XfContact_AddPair` | `XF_MESH_NOT_FOUND` | 同上 |
| A-12 | `include/XF/IO/MeshIO.h:155` | `XfMeshIO_Write` | `XF_IO_BOMB` + `XF_IO_WRITE_FAILED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_BOMB / XF_IO_WRITE_FAILED` |
| A-13 ⚠ | `include/XF/IO/MeshIO.h:156` | `XfMeshIO_Read` | `XF_IO_BOMB` + `XF_IO_MALFORMED` + `XF_IO_NO_STREAM` + `XF_IO_UNSUPPORTED` + `XF_MESH_DEGENERATE` + `XF_MESH_NON_MANIFOLD` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_BOMB / XF_IO_MALFORMED / XF_IO_NO_STREAM / XF_IO_UNSUPPORTED / XF_MESH_DEGENERATE / XF_MESH_NON_MANIFOLD`（**须折行**） |
| A-14 | `include/XF/IO/ModelIO.h:141` | `XfModelIO_Write` | `XF_IO_BOMB` + `XF_IO_WRITE_FAILED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_BOMB / XF_IO_WRITE_FAILED` |
| A-15 ⚠ | `include/XF/IO/ModelIO.h:142` | `XfModelIO_Read` | `XF_IO_BOMB` + `XF_IO_MALFORMED` + `XF_IO_NO_STREAM` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_BOMB / XF_IO_MALFORMED / XF_IO_NO_STREAM`（**须折行**） |
| A-16 | `include/XF/IO/ResultIO.h:155` | `XfResultIO_Open` | `XF_IO_UNSUPPORTED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_UNSUPPORTED` |
| A-17 | `include/XF/IO/ResultIO.h:156` | `XfResultIO_WriteStep` | `XF_IO_WRITE_FAILED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_WRITE_FAILED` |
| A-18 | `include/XF/IO/ResultIO.h:157` | `XfResultIO_Close` | `XF_IO_WRITE_FAILED` | 同上 |
| A-19 | `include/XF/IO/Stream.h:215` | `XfStream_Register` | `XF_IO_NO_STREAM` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_NO_STREAM` |
| A-20 ⚠ | `include/XF/IO/Stream.h:216` | `XfStream_Open` | `XF_IO_BOMB` + `XF_IO_NO_STREAM` + `XF_IO_OPEN_FAILED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_BOMB / XF_IO_NO_STREAM / XF_IO_OPEN_FAILED`（**须折行**） |
| A-21 | `include/XF/IO/Stream.h:217` | `XfStream_Read` | `XF_IO_BOMB` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_BOMB` |
| A-22 | `include/XF/IO/Stream.h:218` | `XfStream_Write` | `XF_IO_BOMB` + `XF_IO_WRITE_FAILED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_BOMB / XF_IO_WRITE_FAILED` |
| A-23 | `include/XF/IO/Stream.h:219` | `XfStream_Seek` | `XF_IO_UNSUPPORTED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_UNSUPPORTED` |
| A-24 | `include/XF/IO/Stream.h:220` | `XfStream_Tell` | `XF_IO_UNSUPPORTED` | 同上 |
| A-25 | `include/XF/IO/Stream.h:223` | `XfStream_SetLimits` | `XF_WRONG_DOMAIN` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_WRONG_DOMAIN` |
| A-26 | `include/XF/Material/Damage.h:194` | `XfDamage_Evolve` | `XF_MATL_STATE_INVALID` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MATL_STATE_INVALID` |
| A-27 | `include/XF/Material/Plasticity.h:237` | `XfPlastic_ReturnMap` | `XF_MATL_STATE_INVALID` + `XF_MATL_YIELD` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MATL_STATE_INVALID / XF_MATL_YIELD`（行宽 **120 = 硬限上限**，建议仍折行留余量） |
| A-28 | `include/XF/Math/Tensor.h:260` | `XfEigen_Symmetric3` | `XF_MATH_NO_CONVERGE` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MATH_NO_CONVERGE`（**同时消 W003-08**） |
| A-29 | `include/XF/Math/Tensor.h:263` | `XfQuat_Normalize` | `XF_MATH_SINGULAR` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MATH_SINGULAR`（**同时消 W003-09**） |
| A-30 | `include/XF/Post/Result.h:203` | `XfResult_AskExtreme` | `XF_MATH_NO_CONVERGE` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MATH_NO_CONVERGE` |
| A-31 | `include/XF/Runtime/Session.h:190` | `XfSession_RegisterJob` | `XF_WRONG_DOMAIN` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_WRONG_DOMAIN` |
| A-32 | `include/XF/Runtime/Session.h:192` | `XfSession_SaveCheckpoint` | `XF_IO_WRITE_FAILED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_WRITE_FAILED` |
| A-33 ⚠ | `include/XF/Runtime/Session.h:193` | `XfSession_AskCheckpoint` | `XF_IO_MALFORMED` + `XF_IO_OPEN_FAILED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_MALFORMED / XF_IO_OPEN_FAILED`（**须折行**） |
| A-34 | `include/XF/Runtime/Session.h:194` | `XfSession_Restart` | `XF_IO_MALFORMED` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_IO_MALFORMED` |
| A-35 | `include/XF/Solver/Analysis.h:228` | `XfAnalysis_AskStep` | `XF_MESH_NOT_FOUND` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MESH_NOT_FOUND` |
| A-36 | `include/XF/Solver/Fluid.h:217` | `XfFluid_BuildCells` | `XF_MESH_DEGENERATE` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MESH_DEGENERATE` |
| A-37 | `include/XF/Solver/Fluid.h:218` | `XfFluid_Solve` | `XF_MATH_NO_CONVERGE` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MATH_NO_CONVERGE` |
| A-38 | `include/XF/Solver/Optimization.h:220` | `XfOpt_Solve` | `XF_MATH_NO_CONVERGE` | 同上 |
| A-39 | `include/XF/Solver/Optimization.h:223` | `XfSurrogate_Build` | `XF_MATH_SINGULAR` | `XF_BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW / XF_MATH_SINGULAR` |

### 5.2 额外的 A 类改法（1 处矩阵行 + 1 处散文，源自 W003）

| # | 文件:行 | 改什么 | 改成什么 |
|---|---|---|---|
| A-40 | `include/XF/Linalg/Precond.h:382-383` | `XfPrecond_Apply` 矩阵行的码列 | 现：`BAD_PARAM / STALE_HANDLE /` + 续行 `LINALG_SHAPE / OVERFLOW` → 改为在码列中**追加 `LINALG_SINGULAR`**（全名 `XF_LINALG_SINGULAR` 更稳；短名 `SINGULAR` 会歧义）。建议码列：`BAD_PARAM / STALE_HANDLE / LINALG_SHAPE / LINALG_SINGULAR / OVERFLOW`（`Precond.h` 头部无 `XF_MATH_SINGULAR`，短名 `SINGULAR` 在本头**只**匹配 `XF_LINALG_SINGULAR` ⇒ 不歧义，但用全名更一致） |
| A-41 | `include/XF/Linalg/Precond.h:238-240` | `XfPrecond_Apply` 的 `@return`（**双层补写**，D-08 裁定 30 体例） | 现：`@return XF_OK；参数非法返回 XF_BAD_PARAM；**场未绑定数据段返回 `XF_STALE_HANDLE`**；**长度/值型错配返回 `XF_LINALG_SHAPE`**；数值出现非有限值返回 XF_OVERFLOW。` → 追加一句：**「ILU/IC 族因子出现零主元/零对角元返回 `XF_LINALG_SINGULAR`（不写出参）」**（依据：`src/Linalg/Precond/Precond.cpp:656` 与 `:679`；可仿 `Precond.h:241-249` 的 `@retval` 体例加一条 `@retval XF_LINALG_SINGULAR …`） |

> ⚠ **`Precond.h` 是 rev5 冻结头**（D-08 裁定 30 / 31 改过它）⇒ 按既有纪律，**执行前须由负责人落一条 `docs/DEFECTS/` 裁定**（体例：裁定 30「按实现事实补齐（双层漏写，ABI 中性）」）。**本项只出方案，不改头。**

### 5.3 A 类执行后的预期门禁变化

- **W002 42 → 27**（15 条消零：15 个码全部被至少一个矩阵行引用 ⇒ 不再触发 W002）；
- **W003 9 → 5**（W003-01/02 由 A-40+A-41 消零；W003-08/09 由 A-28/A-29 消零）；
- **W002 剩 27 = B 类 16 + C 类 11**，**W003 剩 5 = B 类 5**；
- **违规仍 0**（补全名码不会触发 F001 悬空码 / F002 短名歧义 / F003 无归属码行）；
- ⚠ **C 类 11 条 W002 仍会照常打印**（当前工具无消音机制，见 §7.1）⇒ 预期汇总行为
  `发现 0 处违规（0）；告警 32 处（W002 27、W003 5）；登记 0 处` ⇒ **除非**同时采纳 §7.1 方案 ②（工具加 `RESERVED` 表），否则「告警 32」会是常态，不是回归。

---

## 6. B 类责任项（21 条 → 3 个队列项）

| 责任项（**建议新 ID，须由负责人建入 `docs/BACKLOG/queue.json`**） | 覆盖告警 | 范围 | 消零条件 |
|---|---|---|---|
| **`G14-SPARSE-MATRIX`** | W003-03、04、05、06、07 + W002-31（6 条） | 给 `include/XF/Linalg/Sparse.h` 建**整块**「入口失败矩阵」（`XfMat_Solve` / `XfMat_Factorize` 等），**按其 `@return` 散文逐条落码**（散文已含 `SINGULAR` / `STALE_HANDLE` / `NO_BACKEND` / `BACKEND_CAP` / `ILL_COND` / `FILL_EXCEED` / `NO_CONVERGE` / `NOT_IMPLEMENTED` / `OOM` / `SHAPE`）⇒ 一次建块即消 5 条 W003 | 建块完成且逐行与实现对账 ⇒ 5 条 W003 消零 |
| **`G14-NOMATRIX-HEAD`** | W002-16 ~ W002-30（15 条） | 给 8 个**无矩阵块**的头建块：`Mesh/Topology.h`、`Mesh/Sew.h`、`Mesh/Repair.h`、`Mesh/Quality.h`、`Elem/Eval.h`、`Elem/ElemKernel.h`、`Field/DofReorder.h`、`Solver/Fatigue.h` | 每头建块并把已承诺的码列入 ⇒ 15 条消零 |
| **`G14-PRECOND-SINGULAR`** | W003-01、02（2 条） | `include/XF/Linalg/Precond.h` 的 `XfPrecond_Apply` 矩阵行 + `@return` **双层**补 `XF_LINALG_SINGULAR`（= §5.2 的 A-40 / A-41） | 负责人落裁定后执行 ⇒ 2 条消零 |

> **`G14-SPARSE-MATRIX` 内含一个待裁定子项**：`XF_INVALID_DATA`（W003-05/06）——「内部一致性失败」是否对公共调用方可见？
> 两条路：① 头侧补（`Sparse.h` 的 `@return` + 矩阵补 `XF_INVALID_DATA`，与 `Backend.h:364` 的既有先例一致）⇒ 公开契约变宽；② 实现侧改（改返 `XF_BAD_PARAM` 或 `XF_LINALG_SHAPE`）⇒ 与「同层同错同码」（D-06 裁定 4）一致，但**要改既有冻结测试断言** ⇒ 须走「判据变更由负责人裁定并落 `docs/DEFECTS/`」的流程。
> **本台账不预判**，列为待裁项。

---

## 7. C 类说明（11 条 ⇒ 1 个台账登记项 + 1 个工具侧待裁项）

**C 类不是"没管"，而是"管过了，结论是保留"。** §3.3 已逐条写明**为什么现在不是缺陷**与**什么时候必须消零**。

### 7.1 ⚠ 一个必须说清的工具事实：**当前 `failmatrix.py` 没有为 C 类提供消音机制**

`tools/failmatrix.py` 的 W002 判定是**无条件**的（`tools/failmatrix.py:515-524`）：登记表里的码只要没被任何矩阵行引用，就逐条打印 W002 —— **没有登记表、没有豁免表、没有开关**。

而该工具唯一的登记机制 `ALIASES`（`tools/failmatrix.py:151-152`，当前 **0 项**）服务的是**另一个对象**：**公共状态面上根本不存在的短名**（悬空短名的替身解释）。C 类这 11 个码**都在 `Core/Status.h` 的登记表里**（是真实存在的公共码）⇒ **它们无法用 `ALIASES` 消音**。

⇒ **诚实的结论**：这 11 条 W002 **今天无法在工具侧消音**（除非改 `tools/`，那是负责人裁定的工具侧动作）。治理手段只有两条，都需要负责人拍板：

| 方案 | 内容 | 代价 | 建议 |
|---|---|---|---|
| **① 台账登记（本项已做）** | 本文件 §3.3 逐条给出分类 + 消零条件 + 责任项；11 条**每次运行照常打印** | G14 输出里长期有 11 条告警（噪音） | **采纳为下限**（至少"有人管"了） |
| **② 给工具加「段内预留码」登记表** | 照 `ALIASES` 的同款纪律新增 `RESERVED` 表：登记项**每次运行照常打印**、汇总里**单列计数**、`--strict` **令其判红**、**删掉登记行即恢复告警**（判据在表里，不在代码里）；登记理由必须写清「为什么现在不是缺陷」与「什么时候必须消零」 | 改 `tools/failmatrix.py`（**不在本项路权内**） | **建议负责人裁定**：这是 G14 从"只打印不落档"走向"逐条有主人"的关键一步——**没有它，C 类 11 条会永久以裸告警形态刷屏，久了就是第二个"没人管"** |

> ⚠ **方案 ② 是工具侧改动，不在本项路权内**（`tools/**` 不可写）⇒ 本项**只提出建议，不实现**。

### 7.2 C 类登记项

| 责任项 | 覆盖 | 为什么不是缺陷 | 消零条件 |
|---|---|---|---|
| **`G14-C-RESERVED`** | W002-32 ~ W002-42（11 条） | 11 个码**没有任何公共头的 Doxygen 块承诺** ⇒ 没有"承诺未兑现"的契约缺口；所属域（FORM 约束/接触、Mesh 对称性、SOLVER 步长/弧长/能量/耦合）**尚未落地**（实现为 `Stub.cpp`）；其中 5 个 SOLVER 码更是 **`00 篇 §1.1`「数值失败与状态码严格分离」总纲的直接产物**（`Status.h:211-212` 自己写明"细节走 `XfConvergeFault`，**不入状态码**"）⇒ **按制度就不该被任何入口返回** | 相应能力落地且该码被列入对应头的矩阵 ⇒ 登记项自动失效 |

---

## 8. 未能定位 / 存疑条目

**「未能定位」：0 条。** 51 处全部有门禁给出的 `文件:行`。

**存疑 / 需负责人裁定的 4 项**（台账已按证据给出倾向，但不下终局判断）：

| # | 事项 | 存疑点 | 本台账的倾向 | 证据 |
|---|---|---|---|---|
| S-1 | `XF_INVALID_DATA`（W003-05/06） | 「内部一致性检查失败」属**内核内部**语义，是否该让**公共调用方**看见？ | 倾向**头侧补**（`Backend.h:364` 已在矩阵里列过 `XF_INVALID_DATA` ⇒ 公共面已承认它对外可见） | `src/Linalg/Solve/Solve.cpp:920,928`；`include/XF/Linalg/Backend.h:364`；`include/XF/Core/Status.h:106` |
| S-2 | A 类 37 行属"散文已承诺、模块仍是 Stub" | 补写后，矩阵会列出**当前实现永不返回**的码（模块未落地）⇒ 算不算"矩阵过度承诺"？ | 倾向**补**：本仓已有 4 个同类先例（`EIGEN_REALITY` / `EIGEN_BASIS` / `ILL_COND` / `NO_BACKEND` 在矩阵里、实现不返），且 FAILMATRIX-01A 的验收标准已把"矩阵列了码但实现从不返"列为**须清**的同类项 ⇒ 补写是让矩阵**追平散文**（散文才是契约），不是新增承诺 | `include/XF/Linalg/Eigen.h:332`、`Oper.h:379`、`Backend.h:365`；`docs/BACKLOG/queue.json` 的 `FAILMATRIX-01A` notes |
| S-3 | `XF_LINALG_BACKEND_CAP`（W002-31） | `Linalg/Sparse.h:290` 明写「**保留**以备后端接入后的语义，**删属改契约，须走 minor 提升 + 接口评审**」⇒ 本条是否根本**不该**进任何矩阵？ | 倾向**保留在 `Sparse.h` 的散文里、但矩阵建块时按"当前不可达"标注列入**（与同段 `NO_BACKEND` 同款处理）⇒ W002 消零靠**列**不靠删 | `include/XF/Linalg/Sparse.h:289-292`；`include/XF/Linalg/Backend.h:365` |
| S-4 | W003 的**归属头失真**（W003-03/04/07） | 门禁把 `Solve.cpp` 的 3 处告警记在 `Ordering.h` 名下，而真相宿主是 `Linalg/Sparse.h`（无矩阵块） | 判定为**工具口径失真**（覆盖缺口 ②），非实现越界；修法是**给 `Sparse.h` 建块**，不是改 `Ordering.h` | `tools/failmatrix.py:62-64`（自述覆盖缺口 ②）；`include/XF/Linalg/Sparse.h:287,292` |

**另记两条工具侧事实（不属 51 处，但影响台账的可维护性）**：

- **W002 的语义是"任何矩阵都没引用"**，而 XF 的失败矩阵存在**两种形态**：**汇总矩阵表**（33 个头有）+ **逐入口 `@return` 散文**（全部头有）。G14 **只对账汇总表**（`tools/failmatrix.py:67-71` 自述覆盖缺口 ④：正文抽码会把否定句读成"该返这个码" ⇒ 假红）⇒ **散文与矩阵的一致性至今无人机器化**。本台账 §5 的 19 条 A 类，正是这个缺口的**人工兑现**。
- **`Linalg/Sparse.h` 是最刺眼的一个**：它的 rev4 / rev5 变更记录（`Sparse.h:71-96`）都写着"补齐 / 补写 `XfMat_Solve` / `XfMat_Factorize` 的**失败矩阵**"，但**该头至今没有「入口失败矩阵」块** ⇒ 当时的"矩阵"实际是 `@return` 散文 ⇒ **G14 看不见它**，5 条 W003 因此被记到 `Ordering.h` 头上。

---

## 9. 复验方法（负责人执行 A 类后）

1. `python3 tools/failmatrix.py --root .` ⇒ 预期 **违规 0** / **告警 32**（W002 27 + W003 5）/ **登记 0**
   （C 类 11 条仍在告警里，见 §5.3 与 §7.1；若同时采纳工具侧 `RESERVED` 表，则变为 **告警 21**（W002 16 + W003 5）/ **登记 11**）。
2. `python3 tools/abi.py --check` ⇒ **ABI 快照逐字不变**（A 类只改注释与矩阵文本 ⇒ `SIG_RE`/`ENUM_RE`/`FIELD_RE` 命中集合不变）。
3. `python3 tools/lint.py --root .` ⇒ **0 处**（重点复验 4 个折行行 ≤ 120 列；`tools/lint.py:183`）。
4. `python3 tools/plancheck.py --root .` ⇒ **0 处**（头形状/盒式头位置未动）。
5. `python3 tools/failmatrix.py --root . --strict` ⇒ 当前 `--strict` 只让 `ALIASES` 登记项判红（`tools/failmatrix.py:635-636`），**C 类 11 条不受影响** ⇒ 采纳 §7.1 方案 ② 后，才谈得上"登记项被 `--strict` 判红 ⇒ 确认登记是待裁项而非已批准豁免"。

---

## 10. 变更记录

| 日期 | rev | 内容 |
|---|---|---|
| 2026-10-20 | rev1 | 初版：G14 首次实跑 51 处告警（W002 42 / W003 9）逐条落台账；分类 A 19 / B 21 / C 11；出 A 类可执行改法清单（40 个矩阵行 + 1 处散文）；**并指出 C 类 11 条在当前工具下无法消音**（§7.1）。**公共头 / 实现 / 测试 / 工具零改动** |
