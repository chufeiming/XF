# G14-B 批次：B 类 21 条的逐条处置提案（只出方案，零改动）

> **本文件只出提案**：`include/**` / `src/**` / `tests/**` / `tools/**` **一个字都未改**。
> 全部临时脚本与沙盘产物落 `build/g14b_*`、`build/g14b_sim*/`（仓库根零临时文件）。
> 上游台账：`docs/DEFECTS/evidence/g14_warning_ledger.md`（A 19 / B 21 / C 11）。
> 体例参照：D-08 **裁定 30**（双层补写，ABI 中性）、D-10 **裁定 37/38/39**。

---

## 0. 元信息与复现

| 项 | 值 |
|---|---|
| 快照时间 | 2026-10-20 10:2x（**工作区有并行写者**：见 §7.4，行号以本文件成稿时为准） |
| 复现命令 | `wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/failmatrix.py --root ."`（Windows 侧 `python` 仅 Microsoft Store 桩，退出码 9009） |
| 实跑门禁四元组 | **违规 0 · 告警 18（W002 15 + W003 3）· 登记 11** |
| 沙盘验证 | `build/g14b_sim.py`（把本提案的 8 个新矩阵块套到**仓库副本**上再跑门禁）；`build/g14b_sim_b.py`（变体 B） |
| 沙盘工具 | `build/g14b_side.py`（对沙盘跑 `lint` / `plancheck` / `abi`） |

**本批与上游台账的对应关系（重要）**：台账的 B 类 21 条 = **W002 16 条 + W003 5 条**。
其中 **6 条（W002-31 + W003-03~07）已由 D-10 裁定 151 执行完毕**（`Linalg/Sparse.h` 新建矩阵块，
成果在 `Sparse.h` 工作树里，rev7/rev8）⇒ **本提案的净增量是 15 条**（W002-16~30）。

---

## 1. 结论速览

### 1.1 判定分布（21 条 + 1 条散文差异）

| 判定 | 条数 | 清单 |
|---|---|---|
| **实现应改** | **0** | **无一条要求改实现行为**（理由见 §3 开头「共同事实」+ §4.1） |
| **契约应补**（实现是对的、头漏写） | **21（全部）** | W002-16~31（16 条）+ W003-03~07（5 条） |
| └ 其中带**「有意保留」子判定** | 2 | **W002-17** 的 `Mesh/Quality.h` 子项（明文拒绝引用，**D001**）；**W002-31** 的 `XF_LINALG_BACKEND_CAP`（本层不可达 ⇒ 列入时须标「当前不可达」） |
| └ 其中带**「争议留档」** | 2 | **W003-05 / W003-06** 的 `XF_INVALID_DATA` 公共面可见性 —— 裁定 151 ② 已判「可见」，本批只提复核（§6.1） |
| 散文差异（裁定 151 ⑥） | **1** | `Sparse.h` 的 `XfMat_Data`/`Zero`/`Nnz` 三入口 ⇒ **已在 `G14-SPARSE-DOC` 在途**，本批只报不改（§5） |

> **一句话**：**21 条里 0 条要求动实现**。全部是「宿主头没有失败矩阵块 ⇒ 矩阵无处可列」的**覆盖缺口**，
> 消解手段是**给 8 个宿主头新建矩阵块**（纯注释、ABI 中性），**副作用实测为零**（§4）。
> 另加的 1 条散文差异**已由并行批次在途处理**，本批不重复动。

### 1.2 沙盘实测的四元组变化

| 变体 | 违规 | W002 | W003 | 登记 | W001 |
|---|---|---|---|---|---|
| 现状（基线） | 0 | 15 | 3 | 11 | 0 |
| **变体 A**（列 `XF_ELEM_GEOM_MISMATCH`） | **0** | **0** | 3 | 11 | **+8** |
| **变体 B**（不列 `XF_ELEM_GEOM_MISMATCH`） | **0** | **0** | 3 | 11 | 0 |

⇒ **W002 15 → 0**（15 条全消）、**W003 3 → 3**（**不新增**，桩跳过机制见 §3.4）、
**登记 11 → 11**（C 类不动）、**违规恒 0**。
变体 A 的 **+8 条 W001** 是 `XF_ELEM_GEOM_MISMATCH` 未归档进 `Core/Status.h` 触发（§6.2）。

---

## 2. 三类判定的**本批口径**

| 判定 | 判据 | 本批如何落到具体一行 |
|---|---|---|
| **实现应改** | 头是对的、实现越界 | **本批 0 条** |
| **契约应补** | 实现是对的、头漏写 | 宿主头**新建**「入口失败矩阵」块，把该入口 `@return` 已承诺的码**落进矩阵** |
| **有意保留** | 码存在但当前不可达 / 段内预留 / 明文拒绝引用 | 写明**为何不消零**与**消零条件** |

**「码列口径」（本批统一，全 8 个块一致）**：

1. 码列 = 该入口 `@return` **明文承诺**的失败码 **∪** `{XF_NOT_IMPLEMENTED}`（桩当前的**实际**返回，见 §3.4）；
2. **不列** `@return` 未承诺的码（尤其 `XF_OVERFLOW`）⇒ 同 D-10 裁定 151 ④ 对 `Sparse.h` 的处置
   （「列了即**假契约**」）；⚠ 这与骨架期占位矩阵 `BAD_PARAM / NOT_IMPLEMENTED / OVERFLOW` 的写法**有意不同**
   ——占位矩阵是**尚未落地时的模板**，本批的块是**已写定契约的入口** ⇒ 追平散文，不追平模板；
3. **一律用全名**（`XF_ELEM_TYPE_MISMATCH` 而非 `ELEM_TYPE_MISMATCH`）⇒ 避开门禁的短名消歧
   （`tools/failmatrix.py:488-514`）；实测两种写法都不产生 F002，但全名更稳；
4. 块内**不出 `XF_OK`**（失败矩阵只列失败码，`tools/failmatrix.py:635-640` 会对 `XF_OK` 告警 W004）；
5. 块内**不得出现非状态码的标识符**（`XF_EVAL_BIT_*` / `XF_ELEM_CAP_*` / `XF_QG_Q*` / `XF_VALUE_BOOL` /
   `XF_ELEM_JACOBIAN_TOL` / `XF_DIAG_INFO` / `XF_DOF_SPLIT_ROW_OWNER`）—— 它们**会被门禁当成码**
   ⇒ 触发 **F001 悬空码判红**（`tools/failmatrix.py:610-616`）。⚠ 本批的块**已逐块排除**这 8 类误命中。

---

## 3. 逐条处置提案

> **共同事实（决定了大半条目的判定）**：B 类 15 条的宿主头，其实现**全部**是
> `tools/gen_stub.py` 生成的桩（带 `XF_STUB_GENERATED` 哨兵），**恒返 `XF_NOT_IMPLEMENTED`**
> （例：`src/Mesh/Topology/Stub.cpp:43`、`:49`、…；`src/Solver/Fatigue/Stub.cpp:42`、…）。
> ⇒ 这 15 个码**当前都不可达**；但**不可达不是缺陷**——XF 已有 4 个「矩阵列了、实现从不返」的
> 同类先例（`Linalg/Eigen.h:332` 的 `EIGEN_REALITY`/`EIGEN_BASIS`、`Linalg/Oper.h:379` 的 `ILL_COND`、
> `Linalg/Backend.h:365` 的 `NO_BACKEND`）⇒ **矩阵追平散文**是既有做法。

### 3.1 W002-16 ~ W002-18：Elem 族（3 条，宿主 2 头）

| # | 段内码（`Core/Status.h`） | 公共头承诺处（`文件:行`） | 实现实际 | 判定 | 处置 |
|---|---|---|---|---|---|
| **W002-16** | `XF_ELEM_TYPE_MISMATCH`（ELEM 1，`Status.h:138`） | `Mesh/Topology.h:90`（`XfMesh_ElemNodes` 的 `@return`） | `src/Mesh/Topology/Stub.cpp:43` 恒返 `XF_NOT_IMPLEMENTED` | **契约应补** | `Mesh/Topology.h` 新建矩阵块，`XfMesh_ElemNodes` 行**加** `XF_ELEM_TYPE_MISMATCH` |
| **W002-17** | `XF_ELEM_JACOBIAN`（ELEM 2，`Status.h:139`） | `Elem/Eval.h:199`（`XfElem_Evaluate`）、`Elem/Eval.h:246`（`XfElem_Stiffness`） | `src/Elem/Eval/Stub.cpp` 恒返 `XF_NOT_IMPLEMENTED` | **契约应补**（`Elem/Eval.h`）<br>**有意保留**（`Mesh/Quality.h` 子项，见下） | `Elem/Eval.h` 新建块，`XfElem_Evaluate` / `XfElem_Stiffness` 行**加** `XF_ELEM_JACOBIAN` |
| **W002-18** | `XF_ELEM_NOT_SUPPORTED`（ELEM 3，`Status.h:140`） | `Elem/Eval.h:177,198,245,263,278,293,322,339`；`Elem/ElemKernel.h:350`（`XfElem_CheckCaps`） | `src/Elem/Eval/Stub.cpp`、`src/Elem/ElemKernel/Stub.cpp` 恒返 `XF_NOT_IMPLEMENTED` | **契约应补**（两头） | `Elem/Eval.h` + `Elem/ElemKernel.h` 新建块，相应行**加** `XF_ELEM_NOT_SUPPORTED` |

> ⚠ **台账 W002-17 的一处订正**：台账把 `Mesh/Quality.h:259` 列为「承诺处」——**它不是承诺，是明文拒绝**：
> `Mesh/Quality.h:260-261` 写「`05 篇 §8.4` 把该情形记为 `XF_ELEM_JACOBIAN`…**本层刻意不引用它**：
> L3 引用 L5 的宏即构成依赖向上（**D001**）…判定码由拥有单元有效性判据的 L5 给出」。
> ⇒ **`Mesh/Quality.h` 的块里不得列 `XF_ELEM_JACOBIAN`**（列了就违反 D001）。**消零条件**：`Elem/Eval.h`
> 的块列出该码 ⇒ W002-17 消零（**不需要** Quality.h 参与）。

### 3.2 W002-19 ~ W002-24：Field 族（6 条，宿主 1 头）

宿主头 `include/XF/Field/DofReorder.h`（**无矩阵块**）⇒ 6 个 FIELD 码**全在同一个块里消零**。

| # | 段内码（`Core/Status.h`） | 公共头承诺处（`文件:行`） | 判定 | 处置（矩阵行 → 追加的码） |
|---|---|---|---|---|
| **W002-19** | `XF_FIELD_PERM_NOT_BIJECTIVE`（FIELD 1，`Status.h:189`） | `DofReorder.h:154`（`XfDofPerm_Build`）、`:236`（`XfDofPerm_Remap`） | **契约应补** | `XfDofPerm_Build`、`XfDofPerm_Remap` 两行**加**该码 |
| **W002-20** | `XF_FIELD_PERM_VERIFY_FAILED`（FIELD 2，`Status.h:190`） | `DofReorder.h:172`（`XfDofPerm_Verify`）、`:187`（`XfDofPerm_Map`）、`:237`（`XfDofPerm_Remap`） | **契约应补** | `XfDofPerm_Verify`、`XfDofPerm_Map`、`XfDofPerm_Remap` 三行**加**该码 |
| **W002-21** | `XF_FIELD_SUBSET_INVALID`（FIELD 3，`Status.h:191`） | `DofReorder.h:259`（`XfDofSubset_Remap`）、`:280`（`XfDofSubset_Split`）、`:365`（`XfDofSubset_Weights`）；**`:343` 是 `@note` 不是 `@return`**（见 §7.1） | **契约应补** | `XfDofSubset_Remap` / `_Split` / `_Weights` 三行**加**该码；`XfDofSubset_MergeField` 行**可加可不加**（见 §5.2 的双层补写建议） |
| **W002-22** | `XF_FIELD_RANK_MISMATCH`（FIELD 4，`Status.h:192`） | `DofReorder.h:300`（`XfDofSubset_Independent`） | **契约应补** | `XfDofSubset_Independent` 行**加**该码 |
| **W002-23** | `XF_FIELD_DOFMAP_STALE`（FIELD 5，`Status.h:193`） | `DofReorder.h:260`（`XfDofSubset_Remap`）、`:319`（`XfDofSubset_ExtractField`）、`:341`（`XfDofSubset_MergeField`）、`:388`（`XfDofSubset_CheckSync`） | **契约应补** | 上列 4 行**加**该码 |
| **W002-24** | `XF_FIELD_WEIGHT_ROW`（FIELD 6，`Status.h:194`） | `DofReorder.h:367`（`XfDofSubset_Weights`） | **契约应补** | `XfDofSubset_Weights` 行**加**该码 |

### 3.3 W002-25 ~ W002-30：Mesh / Solver 族（6 条，宿主 4 头）

| # | 段内码（`Core/Status.h`） | 公共头承诺处（`文件:行`） | 判定 | 处置 |
|---|---|---|---|---|
| **W002-25** | `XF_MESH_NOT_PARTITIONED`（MESH 5，`Status.h:172`） | `Mesh/Topology.h:232`（`XfMesh_DomainElems`） | **契约应补** | `Mesh/Topology.h` 新建块，`XfMesh_DomainElems` 行**加**该码 |
| **W002-26** | `XF_MESH_DOF_MISMATCH`（MESH 6，`Status.h:173`） | `Mesh/Topology.h:255`（`XfMesh_DofRange`） | **契约应补** | `Mesh/Topology.h` 新建块，`XfMesh_DofRange` 行**加**该码 |
| **W002-27** | `XF_MESH_NOT_SEWN`（MESH 7，`Status.h:174`） | `Mesh/Sew.h:183,196,213,228,244`（`XfMesh_AskSewReport`/`_AskBoundaryFaces`/`_AskFreeEdges`/`_AskFaceOrientation`/`_AskBrokenFaces`）；**`Mesh/Repair.h:161` 是 `@warning` 不是 `@return`**（见 §7.2） | **契约应补** | `Mesh/Sew.h` 新建块，上列 5 行**加**该码（**这一处即可消零 W002-27**）；`Mesh/Repair.h` 侧的 `XfMesh_Repair` 行若要列该码，**须同时**改其 `@return`（双层补写，见 §5.2） |
| **W002-28** | `XF_MESH_NOT_CONFORMING`（MESH 8，`Status.h:175`） | `Mesh/Sew.h:164`（`XfMesh_Sew`） | **契约应补** | `Mesh/Sew.h` 新建块，`XfMesh_Sew` 行**加**该码 |
| **W002-29** | `XF_MESH_BAD_ORIENTATION`（MESH 9，`Status.h:176`） | `Mesh/Sew.h:165`（`XfMesh_Sew`） | **契约应补** | 同上，`XfMesh_Sew` 行**加**该码 |
| **W002-30** | `XF_MATH_DOMAIN`（MATH 3，`Status.h:118`） | `Solver/Fatigue.h:203`（`XfFatigue_Damage`） | **契约应补** | `Solver/Fatigue.h` 新建块，`XfFatigue_Damage` 行**加**该码 |

> **W002-30 的散文措辞值得留档**：`Fatigue.h:203` 写「曲线外推返回 `XF_MATH_DOMAIN`（**不是错误**：外推段本就不该用，需换曲线）」——
> 「不是错误」但**仍是失败码**（要判重试/换曲线）⇒ 判据是「**调用方能采取的不同动作**」
> （`Core/Status.h:112-114`）⇒ 独立成码成立。**无争议**，直接补。

### 3.4 W002-31 + W003-03~07：Linalg 族（6 条，宿主 1 头）——**已由 D-10 裁定 151 执行**

| # | 段内码 | 实现实际返回（`文件:行`） | 公共头承诺 | 判定 | 状态 |
|---|---|---|---|---|---|
| **W002-31** | `XF_LINALG_BACKEND_CAP`（LINALG 9，`Status.h:154`） | 本层**从不返回**（本层无后端注册表） | `Linalg/Sparse.h:290`（rev4 起） | **有意保留**（当前不可达）+ **契约应补**（列入矩阵以消零 W002） | ✅ **已消零**：`Sparse.h` 新矩阵块列了该码，并在块内散文标注「本层当前不可达」（裁定 151 ⑤） |
| **W003-03** | `XF_LINALG_SINGULAR` | `src/Linalg/Solve/Solve.cpp:366` | `Linalg/Sparse.h:287` | **契约应补** | ✅ **已消零**（裁定 151 ①） |
| **W003-04** | `XF_LINALG_SINGULAR` | `src/Linalg/Solve/Solve.cpp:370` | 同上 | **契约应补** | ✅ **已消零**（同上一处编辑） |
| **W003-05** | `XF_INVALID_DATA` | `src/Linalg/Solve/Solve.cpp:920` | ⚠ `Sparse.h` 的 `@return` **从头到尾没提它** | **契约应补**（散文 + 矩阵**双层**） | ✅ **已消零**（裁定 151 ② 采纳「公共面可见」；rev8 散文已补） |
| **W003-06** | `XF_INVALID_DATA` | `src/Linalg/Solve/Solve.cpp:928` | 同上 | **契约应补**（双层） | ✅ **已消零**（同上） |
| **W003-07** | `XF_STALE_HANDLE` | `src/Linalg/Solve/Solve.cpp:950` | `Linalg/Sparse.h:292` | **契约应补** | ✅ **已消零**（裁定 151 ①） |

> ⚠ **台账行号已过期**：台账 §4 记的 `Precond.cpp:656/679` 现为 **`:689`/`:712`**（ILU 批次移过行）。
> `Solve.cpp` 的 5 处行号（`:366/:370/:920/:928/:950`）经复核**仍然有效**。

### 3.5 8 个宿主头的**逐行码列**（可直接照抄的改法）

> 块体格式照 `include/XF/Field/Boundary.h:159-176`（既有骨架期范例）。
> ⚠ **出参列**按 `00 篇 §1.3` 逐入口填（这 8 个头的 `@return` 都写了「不写出参」⇒ 一律「保持原值」）。
> ⚠ 行宽：沙盘实测**最大 102 列 ≤ 120**（`tools/lint.py` L003 硬限）⇒ **本批无需折行**。

**① `include/XF/Mesh/Topology.h`（新建块 · 10 行）**

| 入口 | 码列 | 本批新增 |
|---|---|---|
| `XfMesh_ElemNodes` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_FOUND / XF_ELEM_TYPE_MISMATCH` | `XF_ELEM_TYPE_MISMATCH` |
| `XfMesh_ElemType` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_FOUND` | — |
| `XfMesh_ElemFaces` | 同上 | — |
| `XfMesh_FaceNodes` | 同上 | — |
| `XfMesh_ElemEdges` | 同上 | — |
| `XfMesh_EdgeNodes` | 同上 | — |
| `XfMesh_AskEdgeAdjacency` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfMesh_DomainNums` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfMesh_DomainElems` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_PARTITIONED` | `XF_MESH_NOT_PARTITIONED` |
| `XfMesh_DofRange` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DOF_MISMATCH` | `XF_MESH_DOF_MISMATCH` |

**② `include/XF/Elem/Eval.h`（新建块 · 10 行）**

| 入口 | 码列 | 本批新增 |
|---|---|---|
| `XfElem_Resolve` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED` | `XF_ELEM_NOT_SUPPORTED` |
| `XfElem_Evaluate` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED / XF_ELEM_GEOM_MISMATCH / XF_ELEM_JACOBIAN` | `XF_ELEM_NOT_SUPPORTED` `XF_ELEM_JACOBIAN` `XF_ELEM_GEOM_MISMATCH`⚠ |
| `XfElem_Shape` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_GEOM_MISMATCH` | `XF_ELEM_GEOM_MISMATCH`⚠ |
| `XfElem_Stiffness` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED / XF_ELEM_GEOM_MISMATCH / XF_ELEM_JACOBIAN` | 同上 |
| `XfElem_InternalForce` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED / XF_ELEM_GEOM_MISMATCH` | 同上 |
| `XfElem_Mass` | 同上 | 同上 |
| `XfElem_Transport` | 同上 | 同上 |
| `XfElem_GaussCount` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfElem_GaussOutput` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED / XF_ELEM_GEOM_MISMATCH` | 同上 |
| `XfElem_NodalOutput` | 同上 | 同上 |

⚠ `XF_ELEM_GEOM_MISMATCH` 触发 **W001**（未归档进 `Status.h`）⇒ 见 §6.2 的两个方向。

**③ `include/XF/Elem/ElemKernel.h`（新建块 · 3 行）**

| 入口 | 码列 | 本批新增 |
|---|---|---|
| `XfElem_Register` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfElem_AskVtable` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfElem_CheckCaps` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_ELEM_NOT_SUPPORTED` | `XF_ELEM_NOT_SUPPORTED` |

**④ `include/XF/Field/DofReorder.h`（新建块 · 13 行）**

| 入口 | 码列 | 本批新增 |
|---|---|---|
| `XfDofPerm_Build` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_PERM_NOT_BIJECTIVE / XF_OOM` | `XF_FIELD_PERM_NOT_BIJECTIVE` |
| `XfDofPerm_Verify` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_PERM_VERIFY_FAILED` | `XF_FIELD_PERM_VERIFY_FAILED` |
| `XfDofPerm_Map` | 同上 | 同上 |
| `XfDofPerm_RemapList` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfDofMap_RemapAsk` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfDofPerm_Remap` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_PERM_NOT_BIJECTIVE / XF_FIELD_PERM_VERIFY_FAILED / XF_OOM` | 两个 FIELD 码 |
| `XfDofSubset_Remap` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_SUBSET_INVALID / XF_FIELD_DOFMAP_STALE / XF_OOM` | 两个 FIELD 码 |
| `XfDofSubset_Split` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_SUBSET_INVALID / XF_OOM` | `XF_FIELD_SUBSET_INVALID` |
| `XfDofSubset_Independent` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_RANK_MISMATCH` | `XF_FIELD_RANK_MISMATCH` |
| `XfDofSubset_ExtractField` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_DOFMAP_STALE / XF_OOM` | `XF_FIELD_DOFMAP_STALE` |
| `XfDofSubset_MergeField` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_DOFMAP_STALE / XF_OOM`（+ 可选 `XF_FIELD_SUBSET_INVALID`，见 §5.2） | `XF_FIELD_DOFMAP_STALE` |
| `XfDofSubset_Weights` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_FIELD_SUBSET_INVALID / XF_FIELD_WEIGHT_ROW / XF_OOM` | 两个 FIELD 码 |
| `XfDofSubset_CheckSync` | `XF_NOT_IMPLEMENTED / XF_FIELD_DOFMAP_STALE` | `XF_FIELD_DOFMAP_STALE` |

**⑤ `include/XF/Mesh/Sew.h`（新建块 · 7 行）**

| 入口 | 码列 | 本批新增 |
|---|---|---|
| `XfSew_Defaults` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfMesh_Sew` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NON_MANIFOLD / XF_MESH_NOT_CONFORMING / XF_MESH_BAD_ORIENTATION / XF_MESH_DEGENERATE / XF_OOM` | `XF_MESH_NOT_CONFORMING` `XF_MESH_BAD_ORIENTATION` |
| `XfMesh_AskSewReport` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_NOT_SEWN` | `XF_MESH_NOT_SEWN` |
| `XfMesh_AskBoundaryFaces` | 同上 | 同上 |
| `XfMesh_AskFreeEdges` | 同上 | 同上 |
| `XfMesh_AskFaceOrientation` | 同上 | 同上 |
| `XfMesh_AskBrokenFaces` | 同上 | 同上 |

**⑥ `include/XF/Mesh/Repair.h`（新建块 · 8 行）—— ⚠ 本块**不消任何 W002**

| 入口 | 码列 | 备注 |
|---|---|---|
| `XfRepair_Defaults` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfMesh_Repair` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DEGENERATE / XF_MESH_NON_MANIFOLD / XF_OOM` | ⚠ `@warning` 提到的 `XF_MESH_NOT_SEWN` **要列就得同时改 `@return`**（§5.2） |
| `XfMesh_AskRepairLog` / `_AskMergedNodes` / `_AskPendingActions` / `_AskDegenerateElems` / `_AskNodeMap` / `_AskRegionId` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | 6 行 |

**⑦ `include/XF/Mesh/Quality.h`（新建块 · 6 行）—— ⚠ 本块**不消任何 W002**

| 入口 | 码列 | 备注 |
|---|---|---|
| `XfQuality_Defaults` / `XfMesh_ElemQuality` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfMesh_QualityStats` / `_QualityHistogram` / `_QualityMask` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MESH_DEGENERATE` | `XF_MESH_DEGENERATE` 已在 A 类矩阵里 ⇒ 非 W002 项 |
| `XfMesh_AskNegativeJacobian` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | ⚠ **不得列 `XF_ELEM_JACOBIAN`**（`Quality.h:260-261` 明文拒绝，**D001**） |

**⑧ `include/XF/Solver/Fatigue.h`（新建块 · 6 行）**

| 入口 | 码列 | 本批新增 |
|---|---|---|
| `XfFatigue_Defaults` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfFatigue_RegisterCurve` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfFatigue_AskCurve` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfFatigue_Life` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MATH_NO_CONVERGE` | —（非 W002；已有先例 `Solver/Fluid.h:218`） |
| `XfFatigue_CriticalPlane` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED` | — |
| `XfFatigue_Damage` | `XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_MATH_DOMAIN` | `XF_MATH_DOMAIN` |

---

## 4. 副作用面（**实测**，非推断）

### 4.1 既有测试断言：**0 条受影响**

- 本提案**不要求改任何实现** ⇒ **没有任何既有测试断言需要改**（§3 的 21 条判定里「实现应改 = 0」）。
- **全仓唯一触及这 15 个码的测试**是 `tests/Unit/TestCore.cpp` 的**状态码表**
  （`XF_MATH_DOMAIN` 在 `:93`、`XF_LINALG_BACKEND_CAP` 在 `:103`、`XF_MESH_NOT_PARTITIONED` 在 `:111`、
  `XF_MESH_DOF_MISMATCH` 在 `:112`、`XF_MESH_NOT_SEWN` 在 `:113`、`XF_MESH_NOT_CONFORMING` 在 `:114`、
  `XF_MESH_BAD_ORIENTATION` 在 `:115`、6 个 FIELD 码在 `:118-123`、3 个 ELEM 码在 `:125-127`）——
  它断言的是**码值 / 段号 / 序号**，**补矩阵块（纯注释）不动任何 `#define`** ⇒ **断言全部不受影响**。
- 这 8 个头的入口在 `tests/Unit/` 下**没有任何专门测试**（`tests/Unit/` 只有 `Core/`、`Linalg/`、`Math/`
  与 `TestCore.cpp`）；唯一被测的相关入口是 `XfElem_AskInfo`，它属于 **`Mesh/Mesh.h`**（不在本批 8 头内）
  ⇒ 也不受影响（`tests/Unit/TestCore.cpp:269,275,280,281`）。
- ⇒ **本批不涉及任何冻结测试断言的改动** ⇒ **不需要负责人就「改测试」做裁定**。
  （对照：D-10 裁定 151 ② 的 `XF_INVALID_DATA` 若走「改实现」方向，则**必须**改 `tests/Unit/Linalg/TestSolve.cpp`
  的既有断言 ⇒ 那才是需要裁定的路；裁定 151 已选「头侧补」⇒ 本批不碰。）

### 4.2 其他门禁：**沙盘实测全绿**

| 门禁 | 基线 | 沙盘（套用本提案 8 个块后） |
|---|---|---|
| `tools/failmatrix.py` | 违规 0 / W002 15 / W003 3 / 登记 11 | **违规 0 / W002 0 / W003 3 / 登记 11**（变体 A 另 +8 W001） |
| `tools/lint.py --root .` | 0 处 | **0 处**（沙盘实测；最大行宽 102 ≤ 120 ⇒ **无需折行**） |
| `tools/plancheck.py --root .` | 1 处（`tests/Unit/Linalg/TestPrecond.cpp` 盒式头缺字段——**并行写者的在途编辑**，不在本批 8 头内） | 同上 1 处，**本批 8 头 0 处** |
| `tools/abi.py --check` | 快照一致（2521 条） | **快照一致（2521 条）** ⇒ **ABI 中性** |
| `tools/gen_stub.py --check` | 桩同步问题 0 / 契约缺口 0 | **桩同步问题 0 / 契约缺口 0**（实测于沙盘）⇒ **新建矩阵块不会让桩失同步** |
| `tools/ghostapi.py --check` | 判红 0 | 未受矩阵块影响（矩阵块在注释里，不产生/不消费 API 声明） |
| `tools/unimplscan.py` | 仅 U001~U003 提示 | 同（提示性输出，非判红） |

### 4.3 为什么**不会新增 W003**（关键机制，易踩坑）

- 门禁的 W003 比较对象是「实现文件 × 其 include 的**有矩阵块**的公共头」的**并集**
  （`tools/failmatrix.py:706-739`）。
- 这 8 个宿主头**今天没有矩阵块** ⇒ 对应的桩文件 `used_heads` 为空 ⇒ **被整段跳过**（`:719-720`）
  ⇒ 桩的 `return XF_NOT_IMPLEMENTED;` **从未参与过 W003 对账**。
- 一旦**新建**矩阵块，这 8 个桩文件**进入** W003 扫描 ⇒ 若矩阵里**不列** `XF_NOT_IMPLEMENTED`，
  就会**新增 8 条 W003**。
- ⇒ **本提案的每个块都把 `XF_NOT_IMPLEMENTED` 列进码列**（与 `Field/Boundary.h:164` 等骨架期矩阵同款）
  ⇒ 沙盘实测 **W003 恒为 3，不增**。
- ⚠ **附加保险**：门禁本来就跳过生成桩（`tools/failmatrix.py:688-690`，`XF_STUB_GENERATED` 哨兵）
  ⇒ 即使漏列 `XF_NOT_IMPLEMENTED`，**当前也不会**触发 W003；但**桩被换成真实实现后就会** ⇒
  把它列进去是**面向未来的正确写法**，不是权宜。

---

## 5. 散文差异（裁定 151 ⑥）—— **已在途，本批只报不改**

### 5.1 事实

> ⚠ `include/XF/Linalg/Sparse.h` **正被并行写者改动**（`G14-SPARSE-DOC` 在途）⇒ 下表的
> `Sparse.h` 行号是**本批成稿时的快照**（2026-10-20 10:2x），复核时请以 `rev8` 标记为锚点
> （`git grep -n 'rev8 订正' -- include/XF/Linalg/Sparse.h`）。
> `src/Linalg/Sparse/Csr.cpp` **未被并行改动** ⇒ 其行号稳定。

`include/XF/Linalg/Sparse.h` 的三个入口，`@return` 写「mat 非法返回 `XF_BAD_PARAM`」，
而实现**实返 `XF_STALE_HANDLE`**：

| 入口 | `@return`（**已订正**，工作树 rev8） | 实现 |
|---|---|---|
| `XfMat_Data`（声明 `Sparse.h:265`） ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以本文件成稿时为准；成稿时该行号指向入口 `XfMat_Data` 的**声明行**，至 HEAD 该行号已落在枚举 `XfSolverKind` 的定义行，而 `XfMat_Data` 的声明仍在该头内（其 `@return` 段亦仍写明句柄失效返回 `XF_STALE_HANDLE`）⇒ **本行结论不变，请按符号名 `XfMat_Data` 核对**。 | `Sparse.h:253-258`（rev8 订正：原写「mat/data 为 NULL 返回 `XF_BAD_PARAM」——那是**旧事实**） ⚠ **HEAD 现状（2026-10-24 复核于 HEAD `7b7307f`）**：本文行号以本文件成稿时为准；成稿时该行号区间指向 `XfMat_Data` 的 `@return` 段 rev8 订正散文（原写「mat/data 为 NULL 返回 `XF_BAD_PARAM`」——那是**旧事实**），至 HEAD 该区间已落在枚举 `XfMatSymmetry` 的注释与定义处，而该 rev8 订正散文仍在 `XfMat_Data` 的 `@return` 段内（**旧事实** 一语未变）⇒ **本行结论不变，请按符号名 `XfMat_Data` 核对**。 | `src/Linalg/Sparse/Csr.cpp:1446`（函数）→ `return XF_STALE_HANDLE;` 在 **`:1453`** |
| `XfMat_Zero`（声明 `Sparse.h:287`） | `Sparse.h:282-285`（rev8 订正：原写「mat 非法返回 `XF_BAD_PARAM`」） | `src/Linalg/Sparse/Csr.cpp:1489` → `return` 在 **`:1493`** |
| `XfMat_Nnz`（声明 `Sparse.h:298`） | `Sparse.h:293-296`（rev8 订正：原写「mat/nnz 为 NULL 返回 `XF_BAD_PARAM`」） | `src/Linalg/Sparse/Csr.cpp:1502` → `return` 在 **`:1509`** |

### 5.2 判定与状态

- **判定**：**契约应补**（实现是对的、头漏写）⇒ 属 D-08 **裁定 30 同款的「双层补写」**
  （逐入口 `@return` + 汇总矩阵**都**要落 `XF_STALE_HANDLE`）。
- **状态：⚠ 本批的前提已过期 —— 已被并行批次接手。**
  - 队列项 **`G14-SPARSE-DOC`（in-flight）** 的验收条款**原文**就是这条
    （「已知落差：`XfMat_Data`/`Zero`/`Nnz` 的 `@return` 仍写「mat 非法返回 `XF_BAD_PARAM`」…」）；
  - 工作树 `Sparse.h` **rev8**（`:156-179` 的变更记录）**已把这三处散文按实现事实订正**，
    并连带补了 `XfMat_Assemble` 的 `XF_STALE_HANDLE`、`XfMat_CreatePattern` 的 `XF_OOM`、
    `XfMat_Solve`/`_Factorize` 的 `XF_INVALID_DATA` 等 6 项；
  - ⇒ **本批不重复动 `Sparse.h`**（它与 `G14-SPARSE-MATRIX` 同文件 ⇒ 撞写风险）。
    **本批只报**：① 前提已过期（裁定 151 ⑥ 所述的「仍写 BAD_PARAM」**已不成立**）；
    ② 建议在该批次交稿时**复核散文引用的实现行号**：散文写 `Csr.cpp:1446`/`:1489`/`:1502`，
    那是**函数定义行**，而**真正 `return XF_STALE_HANDLE` 的行**是 **`:1453`/`:1493`/`:1509`**
    ⇒ 两者不矛盾，但**引用的是入口行而非返回行**，建议统一口径（对照 `Sparse.h:239-241` 对
    `Csr.cpp:1387-1424` 的写法：那是**区间**，两处风格不一）。

### 5.3 另两处同款「散文 ≠ 矩阵」的**双层补写**建议（本批顺带发现，**不消任何 W002**）

| # | 头 | 入口 | 现状 | 建议 |
|---|---|---|---|---|
| D-1 | `include/XF/Mesh/Repair.h` | `XfMesh_Repair`（声明 `:164`） | `XF_MESH_NOT_SEWN` 只出现在 **`@warning`**（`:160-161`），**不在 `@return`**（`:146-149`） | 若 `XfMesh_Repair` 的矩阵行要列 `XF_MESH_NOT_SEWN` ⇒ **必须同时**把 `@return` 补上该码（D-08 裁定 30 体例）；否则该码**只由 `Mesh/Sew.h` 消 W002-27**，`Repair.h` 不列（**推荐**：改动面最小） |
| D-2 | `include/XF/Field/DofReorder.h` | `XfDofSubset_MergeField`（声明 `:350`） | `XF_FIELD_SUBSET_INVALID` 只出现在 **`@note`**（`:342-343`），**不在 `@return`**（`:340-341`） | 同上二选一：矩阵行**列** + `@return` **补**（双层），或**不列**（该码由 `_Remap`/`_Split`/`_Weights` 三行消 W002-21） |

> ⚠ **本批对 D-1 / D-2 的推荐一律是「不列」** ⇒ **纯注释、单层、不用动 `@return`** ⇒ 副作用最小。
> 若负责人要「矩阵与散文完全对齐」，则按 D-08 裁定 30 体例走**双层补写**（仍是纯注释、ABI 中性）。

---

## 6. 待裁项（**3 项**，由负责人裁定；本批不预判）

### 6.1 `XF_INVALID_DATA` 的公共面可见性（W003-05 / W003-06）—— **已被裁定，但请复核**

- **D-10 裁定 151 ② 已采纳「可见」**（先例：`Linalg/Backend.h:364` 已在矩阵里列过它；且「不改实现」是硬约束）。
- 本批的**唯一保留意见**：该码在 `Core/Status.h:106` 的语义是「**数据不变量被破坏（内部一致性检查失败）**」
  —— 这类失败**通常**意味着内核自身有 bug，**把它暴露给公共调用方**会让调用方误以为「是我的数据错了」。
- **两个方向的代价**：
  - **头侧（现行裁定）**：`Sparse.h` 的 `@return` + 矩阵都列 `XF_INVALID_DATA` ⇒ 公共契约**变宽**
    ⇒ 调用方多一个要处理的码；**代价**：公共面开始承认「内部一致性失败」⇒ 需在散文里写清处置建议。
  - **实现侧**：改返 `XF_BAD_PARAM` 或 `XF_LINALG_SHAPE` ⇒ **要改 `tests/Unit/Linalg/TestSolve.cpp`
    的既有冻结断言**（**必须由负责人裁定**，本批只报）⇒ 且与「同层同错同码」（D-06 裁定 4）一致。
- ⇒ **本批不动**（裁定已下）；**仅请负责人知悉**：若将来要改方向，**动测试断言的裁定不可省**。

### 6.2 `XF_ELEM_GEOM_MISMATCH` 未归档 ⇒ 变体 A / B 的取舍（**本批唯一需要负责人拍板的取舍**）

- 事实：该码**定义在 `include/XF/Elem/Eval.h:67`**（`XF_MAKE_STATUS(XF_SEG_ELEM, 4)`），
  **不在** `Core/Status.h` 的段内码表里（`Status.h:135-140` 只有 ELEM 1-3）⇒ 违反「`Status.h` 是码登记中心」。
  队列 `STATUS-ARCHIVE` 已登记此事（裁定方向：归档进 `Status.h`，**码值不变 ⇒ ABI 不变**）。
- 一旦在 `Elem/Eval.h` 的矩阵里列它 ⇒ 门禁**必然**产生 **8 条 W001**（`tools/failmatrix.py:627-634`：
  「矩阵行引用了它，而它定义在 `include/XF/Elem/Eval.h`（第 67 行）但**未归档**进 `Core/Status.h`」）。
- **两个方向**：
  - **变体 A（推荐）**：**列**该码（矩阵追平散文）⇒ 代价：**+8 条 W001** 告警，
    **在 `XF_ELEM_GEOM_MISMATCH` 归档进 `Status.h` 后自动清零**（码值不变 ⇒ ABI 不变）⇒
    **这 8 条 W001 是「有人管」的信号，不是噪音**；且它们**精确指向** `STATUS-ARCHIVE` 那个已立项项。
  - **变体 B**：**不列**该码 ⇒ W001 恒 0，但 `Elem/Eval.h` 的矩阵**少承诺 8 个入口的码**
    ⇒ 矩阵落后于散文 ⇒ 落进 G14 的**已知覆盖缺口 ④**（「不查逐入口 `@return` 与汇总表是否一致」）
    ⇒ **静默的契约缺口**。
- ⇒ **本批推荐变体 A + 同步推进 `STATUS-ARCHIVE`**（两件事一起做 ⇒ W001 瞬时出现后归零）。

### 6.3 `Mesh/Topology.h:76-77` 缺 `#ifndef` 守卫（**本批新发现**，建议顺手收口）

- 事实：`Core/Status.h:172-173` 与 `include/XF/Mesh/Topology.h:76-77` **各定义一次**同一对宏
  （`XF_MESH_NOT_PARTITIONED` / `XF_MESH_DOF_MISMATCH`，段号 5/6 相同）。
- `Core/Status.h:165` 自述：「各头在提出时用了『**条件编译守卫**』先给码，本段合流后自动失效
  （双定义风险由 `tools/plancheck.py` 的 P005 捕获）」——**但 P005 抓的是「导出」清单，不是宏双定义**；
  且 `Mesh/Sew.h:77/86/95` **确实带** `#ifndef XF_MESH_NOT_SEWN` 一类守卫，
  **唯独 `Mesh/Topology.h:76-77` 没有** ⇒ **与自述不符**。
- **实测危害**：`g++ -fsyntax-only -Wall -Wextra` 对「与 `Status.h` **逐字相同**的重定义」
  **零告警**（`build/g14b_guardprobe.cpp` 实测 exit 0、无输出）⇒ 今天是**良性**的；
  但**任一侧先改段号**，另一侧就会**静默地**把它改回去（或触发一次重定义告警）⇒
  **登记表与实际值可能分叉，且编译器不报**。
- **建议改法（纯预处理守卫、ABI 中性）**：给 `Mesh/Topology.h:76-77` 补上与 `Mesh/Sew.h:77-79` 同款的
  `#ifndef XF_MESH_NOT_PARTITIONED` / `#ifndef XF_MESH_DOF_MISMATCH` 包裹。
  **实测宏值逐字不变**（`build/g14b_guardfixed.cpp` 用 `static_assert` 钉住 MESH 5/6 的值，编译通过）。
- ⚠ **归口**：这条**不在** G14 告警集合里（门禁看不见宏双定义）⇒ 属**新发现**，
  建议**并入本批的 `Mesh/Topology.h` 那一刀**（同文件 ⇒ 不增加写者冲突），或**单独立项**。

---

## 7. 台账 / 队列的偏差订正清单（**请负责人一并裁定**）

### 7.1 台账 W002-21 把 `Field/DofReorder.h:343` 当作「承诺处」——**实为 `@note`**

- `DofReorder.h:340-341` 是 `XfDofSubset_MergeField` 的 `@return`（只承诺 `XF_BAD_PARAM` /
  `XF_FIELD_DOFMAP_STALE` / `XF_OOM`）；`:342-345` 是紧随其后的 `@note`（`XF_FIELD_SUBSET_INVALID` 在 `:343`）。
- ⇒ **该码对 `XfDofSubset_MergeField` 的承诺并不存在** ⇒ 矩阵行若要列它，须**双层补写**（§5.3 的 D-2）。
- **不影响 W002-21 的消零**（该码由 `_Remap`/`_Split`/`_Weights` 三行的 `@return` 承诺）。

### 7.2 台账 W002-27 把 `Mesh/Repair.h:161` 当作「承诺处」——**实为 `@warning`**

- `Repair.h:146-149` 是 `XfMesh_Repair` 的 `@return`（`XF_BAD_PARAM` / `XF_MESH_DEGENERATE` /
  `XF_MESH_NON_MANIFOLD` / `XF_OOM`）；`:160-161` 是 `@warning`（"…未缝合时返回 XF_MESH_NOT_SEWN"）。
- ⇒ **不影响 W002-27 的消零**（该码由 `Mesh/Sew.h` 的 5 个 `@return` 承诺）。

### 7.3 台账 W002-17 把 `Mesh/Quality.h:259` 当作「承诺处」——**实为明文拒绝**

- 见 §3.1 的方框：`Quality.h:260-261` **明确拒绝**引用 `XF_ELEM_JACOBIAN`（**D001 依赖向上**）
  ⇒ `Mesh/Quality.h` **不得**列该码。
- ⇒ **不影响 W002-17 的消零**（由 `Elem/Eval.h` 消零）。

### 7.4 队列项 `G14-NOMATRIX-HEAD` 的**范围描述与台账 §6 不符**

- 台账 §6 把 W002-16~30（15 条）派给 `G14-NOMATRIX-HEAD`，宿主头是
  **`Mesh/Topology.h`、`Mesh/Sew.h`、`Mesh/Repair.h`、`Mesh/Quality.h`、`Elem/Eval.h`、
  `Elem/ElemKernel.h`、`Field/DofReorder.h`、`Solver/Fatigue.h`**（**无一个是 Linalg 头**）。
- 而队列项 `G14-NOMATRIX-HEAD` 的正文写的是「…矩阵补齐（4 个同类先例）」+「本项是**其余无矩阵块的
  **Linalg** 头**」+ 验收条款「台账 S-2：约 **37 行**属『散文已承诺、模块仍是桩』」——
  那 **37 行是 A 类的桩矩阵行**（已由 `G14-A` 消零，裁定 37）。
- ⇒ **建议负责人订正 `G14-NOMATRIX-HEAD` 的正文与验收条款**，否则派工会做错范围
  （做 37 行已做完的 A 类，或漏掉 15 条 B 类）。**本批的 15 条就是它该做的范围。**

### 7.5 并行写者提示（**不是缺陷，是并发事实**）

- 本批取证期间，工作区有**并行写者**在改 `include/XF/Linalg/{Sparse,Backend,Eigen,Ordering}.h`、
  `src/Linalg/Precond/Precond.cpp`、`tests/Unit/Linalg/TestPrecond.cpp`
  （即 `G14-SPARSE-MATRIX` / `G14-SPARSE-DOC` / `G14-PRECOND-SINGULAR` 三个批次）。
- 实测到该并行编辑的**瞬时**产物：`lint` 报 `include/XF/Linalg/Precond.h:165` 行宽 126 > 120、
  `plancheck` 报 `tests/Unit/Linalg/TestPrecond.cpp` 盒式头缺字段 ⇒ **本批不认领**（不在 B 类范围），
  仅提示负责人：**这两条与本批无关，是 `G14-PRECOND-SINGULAR` 的在途中间态**。
- ⇒ **本批的 8 个宿主头在整个取证期间未被任何人改动**（`git status` 始终不含它们）⇒ 本批的行号稳定。

---

## 8. 分批建议（**按宿主头切 = 文件所有权互斥**，可并行）

> 任务书给的族划分（Mesh / IO / Material / Math / Solver / Runtime）与实际不符：
> **IO / Material / Runtime 三族在 B 类里 0 条**（`XF_IO_*` / `XF_MATL_*` / `XF_WRONG_DOMAIN` 都在 **A 类**，
> 已由 `G14-A` 消零）⇒ 建议改按**宿主头**切批 ⇒ **每个批次独占一个文件 ⇒ 天然互斥、可并行**。

| 批次 | 宿主头（**独占**） | 覆盖条目 | 条数 | 净收益 | 备注 |
|---|---|---|---|---|---|
| **B1** | `include/XF/Mesh/Topology.h` | W002-16、25、26 | 3 | W002 −3 | 顺手带上 §6.3 的 `#ifndef` 守卫（同文件） |
| **B2** | `include/XF/Mesh/Sew.h` | W002-27、28、29 | 3 | W002 −3 | 独立文件 |
| **B3** | `include/XF/Elem/Eval.h` | W002-17、18 | 2 | W002 −2 | ⚠ 连带决定 §6.2 的变体 A/B |
| **B4** | `include/XF/Elem/ElemKernel.h` | W002-18 | 1 | W002 −1 | 与 B3 **共享同一码** ⇒ 两批都做才消零该码（`W002` 是**全局引用集**判定） |
| **B5** | `include/XF/Field/DofReorder.h` | W002-19~24 | 6 | W002 −6 | **单头 6 条 ⇒ 收益最高 ⇒ 建议优先** |
| **B6** | `include/XF/Solver/Fatigue.h` | W002-30 | 1 | W002 −1 | 独立文件 |
| **B7** | `include/XF/Mesh/Repair.h` | （0 条 W002）+ D-1 | 0 | 0 | **可延后**（不消任何 W002） |
| **B8** | `include/XF/Mesh/Quality.h` | （0 条 W002） | 0 | 0 | **可延后**（不消任何 W002；且**必须**不列 `XF_ELEM_JACOBIAN`） |
| — | `include/XF/Linalg/Sparse.h` | W002-31 + W003-03~07 | 6 | — | ✅ **已由裁定 151 执行**（`G14-SPARSE-MATRIX` / `G14-SPARSE-DOC`，**在途**） |

**并行度与顺序建议**：

- **B5（Field，6 条）→ B2（Mesh/Sew，3 条）→ B1（Mesh/Topology，3 条）** 是**收益前三**（12/15）；
  B3+B4 是**一对**（同一码 ⇒ 一起做完才消零 `W002-18`），B6 独立。
- **B7 / B8 可以不排**（净收益 0）⇒ 若负责人要「一次把 27 个无块头的覆盖补齐」，再单独排；
  否则 B1~B6 做完即 **W002 15 → 0**。
- **全部 6 个批次可并行**（文件互斥）⇒ 建议**一次派 6 个组员**，每组 1 个头。
- ⚠ **纪律**：每批都**只改自己那一个头**；**不得**改 `include/XF/Core/Status.h`
  （冻结；改它要另立裁定）⇒ 8 个头里**没有一个码需要新定义** ⇒ **不需要动 `Status.h`**。

---

## 9. 复验方法（负责人执行 B1~B6 后）

1. `wsl -e bash -lc "cd /mnt/e/MiniMax/XF && python3 tools/failmatrix.py --root ."`
   ⇒ 预期 **违规 0 · W002 0 · W003 3 · 登记 11**（变体 A 另见 §1.2；变体 B 则 W001 恒 0）。
   **W003 仍为 3**（`Precond.cpp` 2 条属 `G14-PRECOND-SINGULAR`；`Csr.cpp:1061` 的 `XF_OVERFLOW`
   属裁定 151 ④ 登记的**工具侧已知缺口**，**不是**头/实现的缺陷）。
2. `python3 tools/abi.py --check` ⇒ **快照一致（2521 条）**（本批纯注释 ⇒ ABI 中性）。
3. `python3 tools/lint.py --root .` ⇒ **0 处**（本批最大行宽 102 ≤ 120 ⇒ 无需折行）。
4. `python3 tools/plancheck.py --root .` ⇒ 本批 8 头 **0 处**。
5. `python3 tools/gen_stub.py --check` ⇒ **桩同步问题 0 / 契约缺口 0**（新建矩阵块不影响桩同步）。
6. 全量 `ctest` ⇒ 仍 **35/35**（本批不碰任何测试断言）。

---

## 10. 未能定位 / 未覆盖

| 项 | 状态 |
|---|---|
| **21 条的 `文件:行`** | **全部定位到**（W002 定位在 `Core/Status.h` 的 `#define` 行；承诺处定位到各头的 `@return` 行；实现处定位到各 `Stub.cpp` 的 `return` 行）⇒ **「未能定位」= 0 条** |
| 实现侧 | 8 个宿主头的实现**全部**是生成桩 ⇒ 「实现实际返回什么码」一律是 `XF_NOT_IMPLEMENTED`（逐桩逐入口行号可查） |
| **W003-03~07 的行号** | `Solve.cpp:366/370/920/928/950` 经复核**仍有效**；`Precond.cpp` 两处台账行号**已过期**（`:656/:679` → 现 `:689/:712`） |
| 未做的事 | **未改任何 `include/`/`src/`/`tests/`/`tools/` 文件**；**未 `git add` / `commit` / `push`**；临时脚本与沙盘只落 `build/` |
