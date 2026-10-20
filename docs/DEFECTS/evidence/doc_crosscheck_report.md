# DOC-ROUND2 交叉一致性校对报告（04 / 19 / 21 篇 + 证据索引）

> **性质**：本文件是**校对报告**，不是设计资料。**不含**任何对被校对文件的修改。
> **被校对对象**（本组**只读**）：
> `txt/XF/04_线性代数与稀疏求解设计.md` · `txt/XF/19_开发路线图与里程碑.md` ·
> `txt/XF/21_架构决策记录.md` · `docs/DEFECTS/evidence/README.md`。
> **产出者**：组员（DOC-ROUND2 交叉校对）｜**日期**：2026-10-20｜**组员无权改被校对文件**。
> **基线**：本报告的事实核对于 **HEAD = `b043f2a`**（2026-10-20）上复核；校对期间有并行提交落地
> （`447fd38` 稠密族 19/19、`b043f2a` 跨族对账门禁 + ctest 35/35），
> **所有涉及这两条的数字均已在提交后重新核对**。

---

## 0. 结论

| 项 | 数 |
|---|---|
| 核对的**独立事实点**（数字 / 断言 / 状态声明） | **73** |
| 其中**真不一致**（事实与权威源冲突，或与另一被校对文件互相矛盾） | **17 组 / 41 处行** |
| **表述差异**（措辞不同、事实相同，**不算不一致**） | **3** |
| 已核对**一致**（给出正面证据，防"漏检"被误读为"没问题"） | **21** |
| **未核对** | **6 类**（见 §5） |

**总判**：本批文档（DOC-SYNC2）**骨架与口径是对的**（§17 的算法冻结内容、
ADR-0032 的分叉登记内容、证据索引的**绝大多数条目**都经得起核对），
但**落地状态类数字整体停留在"稠密族 14/19"那个时点**——`D-10` 裁定 34 与提交
`447fd38`（19/19 落地、`Dense/Stub.cpp` 整文件删除）之后**没有回写**。
**这批文档最该修的不是"错"，而是"过期"**：读者会以为稠密族还有 5 个入口是桩。

**⚠ 最需要负责人先裁的一条**：`docs/DEFECTS/evidence/README.md:31` 与
`txt/XF/19:92` 引用了 ILU 对称性残差基线 `1.467e-02`，
而 **D-08 裁定 27 内已明文"该数字不采信"**（统一口径下恒为 `2.500000e-01`）⇒
这是本批**唯一一条"引用了已被自己人推翻的数字"**的条目（详见 A-07）。

---

## 1. 核对方法与权威优先级

1. **逐条抽取** 4 个被校对文件里的每个数字与每个"已落地 / 未落地 / 已达成"断言。
2. **对每条找权威源**（优先级：实现实况 > 裁定文件 > 队列 > 证据件 > 文档自述）。
3. **分类**：真不一致 / 表述差异 / 一致 / 未核对。**不凑数**——措辞不同但事实相同的一律记"表述差异"。
4. **禁编造**：未实跑的门禁/ctest 数字一律标「未核对」；断言数一律取裁定文件 / 队列记录。

**本轮可用的权威源**：

| 事实 | 权威源 | 怎么核的 |
|---|---|---|
| 稠密族入口落地数 | `src/Linalg/Dense/`（5 个 `.cpp`，**无 `Stub.cpp`**）+ `include/XF/Linalg/Dense.h:37-42`（19 入口）+ `src/CMakeLists.txt:88-102` | 目录实况 + 头文件 + CMake 源表三方互证 |
| 稠密族落地批次 | 提交 `447fd38`（"19/19 全部落地 · asserts=491 failed=0 · `Dense/Stub.cpp` 整文件删除"） | `git show --stat` |
| 断言数 | `docs/BACKLOG/queue.json` 的 `DENSE-*` / `ITER-*` / `PRECOND-*` 备注 + `docs/DEFECTS/D-08`~`D-10` 裁定附表 | 逐条对到备注行 |
| ctest 注册项 | `tests/CMakeLists.txt`（**35** 个 `add_test`）+ `build/dev/tests/CTestTestfile.cmake`（**35**，mtime 2026-10-20 09:21:58） | 枚举 + 计数 |
| 路线图 / 在途状态 | `docs/BACKLOG/queue.json` | 逐条 `id` + `status` |
| 裁定编号与内容 | `docs/DEFECTS/D-04`~`D-10` | 逐条 `## 裁定 N` 标题 |
| 冻结头版本 | `include/XF/Linalg/Dense.h:47-102` 的「变更」段（rev1→**rev5**） | 头文件自述 |

---

## 2. 真不一致清单

> 每条给：**文档文件:行** → **权威来源文件:行** → 差在哪 → 建议改法。
> "建议"是**建议**，由**负责人**裁定后由持路权者落笔。

### A-01 ⛔ 稠密族落地状态：文档写"14/19 + 5 个桩"，实况是 **19/19 全落地、桩文件已删**

| # | 文档位置 | 文档说 | 权威来源 | 差在哪 |
|---|---|---|---|---|
| 1 | `04:110-111`（§2.1） | "**已落地 14/19 入口**，余 5 个（含 `trans`/`uplo` 的 `Gemv`/`Gemm`/`Syrk`/`Trsv`/`Trsm`）恒返 `XF_NOT_IMPLEMENTED`" | `src/Linalg/Dense/DenseTrans.cpp`（在，23 KB）+ `src/CMakeLists.txt:101`（已列进 `xf_linalg` SOURCES）+ `git show 447fd38` | 5 个入口**已由真实实现承担** |
| 2 | `04:1272`（§17.1 标题） | "落地现状：**14/19** 入口已落地，余 5 个未落地" | 同上 | 同上 |
| 3 | `04:1278-1279`（§17.1 表） | `Gemv`/`Trsv`/`Gemm`/`Syrk`/`Trsm` = "❌ **未落地**"、"DenseTrans.cpp（**在飞，未接线**）" | `src/CMakeLists.txt:112-115`（"已接线 … `Linalg/Dense/Stub.cpp` **已整文件移出构建**"） | 同上 |
| 4 | `04:1287-1289` | "构建里这 5 个入口**仍由 `src/Linalg/Dense/Stub.cpp` 承担**（`src/CMakeLists.txt` 的 `xf_linalg` 段只列 `Stub.cpp` / `DenseBlas.cpp` / `DenseCheck.cpp` / `DenseFactor.cpp` / `DenseQr.cpp`）⇒ `DenseTrans.cpp` **已落盘但未接线**" | `src/CMakeLists.txt:88-102` 实列 12 个源，**其中无 `Linalg/Dense/Stub.cpp`**；`git show 447fd38 --stat` 含 `src/Linalg/Dense/Stub.cpp \| 76 --` | **该文件已被整文件删除**；文档点的"源表"事实也已变 |
| 5 | `04:1290-1291` | "落地并通过判据后，这 5 个入口的期望码集合恢复为 {OK, BAD_PARAM, SHAPE, SINGULAR, OVERFLOW, OOM}" | `include/XF/Linalg/Dense.h:544-563`（失败矩阵 19 入口**已全部**列全，含 `Trsm`/`Gemm`/`Syrk`/`Trsv`/`Gemv`） | 已是**既成事实**，不是"待落地后" |
| 6 | `04:1416`（§17.8 B8） | "**未落地入口不伪装成功**：5 个含 `trans`/`uplo` 的入口恒返 `XF_NOT_IMPLEMENTED`（MILD）且不出参" | `src/Linalg/Dense/DenseTrans.cpp` 存在 + `D-10` 裁定 34/35 已就 trans 族定案 | 同上 |
| 7 | `04:1434`（§17.10） | "已落地的 **14 个**入口是**朴素实现**" | 同上 | 计数过期（"朴素实现"这半句仍成立） |
| 8 | `19:88`（§2.1 1.2） | "🟡 **部分完成：14/19 入口已落地**" + "⚠ **余 5 个入口未落地**…恒返 `XF_NOT_IMPLEMENTED`…实现文件 `src/Linalg/Dense/DenseTrans.cpp` 已在盘但**未接线**（队列项 `DENSE-TRANS` 在飞）" | `docs/BACKLOG/queue.json:1459-1461`（`DENSE-TRANS` = **done**）+ `src/CMakeLists.txt:101` | 状态标签（🟡 部分完成）也该改成"✅ 已达成（19/19）" |
| 9 | `19:231`（§5 里程碑 `0.2.x`） | "稠密族 19 入口按批次落地（**14/19 已落地**，余 5 个含 `trans`/`uplo` 的入口在飞，恒返 `XF_NOT_IMPLEMENTED`）" | 同上 | 同上 |
| 10 | `evidence/README.md:72-74` | "⚠ 稠密族**分批落地**：`DenseBlas.cpp` / `DenseCheck.cpp` / `DenseFactor.cpp` / `DenseQr.cpp` 已接线（**14/19 入口**），余 5 个（`Gemv`/`Gemm`/`Syrk`/`Trsv`/`Trsm`）**仍由 `Dense/Stub.cpp` 承担** ⇒ 恒返 `XF_NOT_IMPLEMENTED`" | `src/Linalg/Dense/`（**5** 个 `.cpp`，无 `Stub.cpp`） | 引用的桩文件**已不存在** |

> **建议**：以上 10 处统一改成"**19/19 全部落地**（`DenseBlas`/`DenseCheck`/`DenseFactor`/`DenseQr`/`DenseTrans` 五个实现文件）、`Dense/Stub.cpp` **已整文件删除**"，
> 并把 `DENSE-TRANS`（asserts=491 failed=0，6 变体全绿）作为证据写进去。
> **注**：`src/CMakeLists.txt:112-118` 记录了"为什么必须整文件删桩"的实测依据
> （archive 中桩排在实现之前 ⇒ `XfDense_Gemv` **静默返 `XF_NOT_IMPLEMENTED`**）——
> 这段是本次最值得写进文档的**实测教训**，建议一并落进 04 篇。

### A-02 白盒判据 `DCW-01~DCW-08` 写"仍在飞"，实况**已落地并执行**

- 文档：`04:1297-1298`（"⚠ 白盒判据 `DCW-01`~`DCW-08`（经层内接缝取因子）**仍在飞**（队列项 `DENSE-CASES-WB`）⇒ **公共面可观测的因子精度判据尚未执行**"）、`04:1444`（§17.11 待裁项 5）、`19:88`（"⚠ **白盒判据 `DCW-01`~`DCW-08` 在飞**（`DENSE-CASES-WB`）⇒ 因子布局尚无执行过的判据"）
- 权威：`docs/DEFECTS/D-10-dense-rulings.md:499-501`（裁定 34 ⑤：白盒判据**已落地**，`TestDenseWhitebox.cpp` **asserts=138 failed=0**（负责人复验）⇒ "04 篇 §17.2/§17.3 的『尚无执行过的判据』标注**作废**"）；`docs/BACKLOG/queue.json:1597-1599`（`DENSE-CASES-WB` = **done**）；`tests/CMakeLists.txt:308`（`unit_linalg_dense_whitebox` 已注册）
- 建议：把"仍在飞"改成"**已由 `unit_linalg_dense_whitebox`（138 断言 / 0 失败）执行**"；§17.11 待裁项 5 整条删除。

### A-03 §17.11 的待裁项 1/2/3 已被 `D-10` 裁定 34 + `Dense.h` rev4/rev5 **逐条处置**

- 文档：`04:1396`、`:1398`、`:1400`、`:1401`、`:1402`（§17.7 零维语义表里 5 个入口写"头注**未显式写明** ⇒ **见 §17.11 待裁项 1/2**"）；`04:1440-1441`（待裁项 1/2 整条）；`04:1442`（待裁项 3）；`04:1233`（G-04-13 状态列："⚠ §17.11 仍挂 **5 条待裁项**，其中 2 条是**契约缺口**"）
- 权威：
  - `include/XF/Linalg/Dense.h:86-101`（**rev5「零维语义补写」**）：`LuSolve`/`LdltSolve`/`QrSolve` 的 `n == 0` ⇒ `XF_OK` 且 `x` **逐位不变**（"不是写 0"）；`QrSolve` 有限性预检**先于**零维短路；`QrApply`：`m == 0` ⇒ `y` **不写**、`n == 0`（内维 0）⇒ `y ← +0.0`；`QrApplyT`：`m == 0` ⇒ `y` **不写**、**内维 0 公共面不可达**。
  - `include/XF/Linalg/Dense.h:74-85`（**rev4 ② 补写裁定 41 的跨族分叉登记**）："稠密侧 `tol <= 0` 取默认 2⁻²⁶，而**稀疏侧仍拒**"。
  - `docs/DEFECTS/D-10-dense-rulings.md:482-501`（**裁定 34**：① 采纳补写、硬顺序「先实测后写契约」；② 内维 0 ⇒ `y ← 0`、外维 0 ⇒ `y` 不写；③ 裁定 41 分叉登记**采纳并已落 `Dense.h` rev4**；④ 00 篇 由负责人补；⑤ 白盒判据已落地 ⇒ §17.2/§17.3 标注**作废**）。
- 建议：§17.7 那 5 行**改写为 rev5 的逐入口语义**；§17.11 待裁项 1/2/3/5 **删除**，只保留待裁项 4（00 篇 落点，现状描述仍准确）；§15 G-04-13 状态列同步。

### A-04 `Dense.h` 版本号全篇写 **rev3**，实况是 **rev5**

- 文档：`04:1261`（§17 章标题）、`04:1264`（"契约权威 = `Dense.h` **rev3**"）、`04:1267`、`:193`、`:196`（§3.1）、`:957`（§11.1："`Dense.h` **rev3** / `Iter.h` **rev2**" + "落地状态（**14/19**）"）、`:1233`（G-04-13）、`21:1601`（ADR-0032「关联章节」"Dense.h **rev3**"）
- 权威：`include/XF/Linalg/Dense.h:47-101`（变更段：rev1 → rev2 → rev3 → **rev4**（裁定 35 下界收紧 + 裁定 41 分叉登记）→ **rev5**（裁定 34 ① 零维语义补写））
- 建议：全篇 `rev3` → `rev5`；**注意 `rev3` 与 `rev5` 语义有实质差异**（零维语义 5 个入口 + 分叉登记两处），不是纯版本号刷新。
- 附：`04:193` 的"表内算法在 `Dense.h` rev3 里的**逐入口口径**"与 `04:196` 的"rev3 的 19 个入口"同批改。

### A-05 19 篇 §1.8 的 ctest 项数（**32**）与套件清单过期

- 文档：`19:95`
  - "已注册 ctest 项 **32 项**（读 `build/dev/tests/CTestTestfile.cmake`…；L2 族 **15** 项 + 数值 **2** 项 + 门禁 **10** 项 + Core/Field/Math **5** 项）"
  - "⚠ `unit_linalg_dense_trans` / `unit_linalg_dense_whitebox` **尚未接入 ctest**（在飞：`DENSE-TRANS` / `DENSE-CASES-WB`）"
  - 套件断言数表**缺** `unit_linalg_dense_trans`（**491**）与 `unit_linalg_dense_whitebox`（**138**）两项
- 权威：`tests/CMakeLists.txt` 实枚举 **35** 项（L2 **17** + 数值 **3** + 门禁 **10** + Core/Field/Math **5**）；`build/dev/tests/CTestTestfile.cmake` `add_test` 计数 = **35**（mtime **2026-10-20 09:21:58**）。新增的 3 项正是 `unit_linalg_dense_whitebox`（`tests/CMakeLists.txt:308`）、`unit_linalg_dense_trans`（`:329`）、`numeric_solveragreement`（`:393`）。
  ✅ **已被负责人的全量实跑背书**：提交 `b043f2a`（2026-10-20）的说明写明"**ctest 35/35**"⇒ **35** 这个数已不是"读注册表"，而是**实跑结果**。
- 建议：32 → **35**，分解改为 L2 17 / 数值 3 / 门禁 10 / Core·Field·Math 5；补两个新套件的断言数；删掉"尚未接入 ctest"那句。

### A-06 19 篇 §1.4a 说 `GATE-UNI` **仍为 blocked**，实况是 **done 且已注册 ctest**

- 文档：`19:90`（"⚠ 队列项 `GATE-UNI`（稀疏直解 vs 稠密直解对账）**仍为 blocked** ⇒ 本条的"对账"目前是**套件内自对账**…**不是**独立门禁"）
- 权威：`docs/BACKLOG/queue.json:186-188`（`"id": "GATE-UNI"` / `"status": "done"`）+ `:206`（"**已关闭 2026-10-20，负责人集成验证**…已交付并注册（ctest 名 `numeric_solveragreement`）…**asserts=181 failed=0**，6 种构建变体全绿"）；`tests/CMakeLists.txt:387-393`（`numeric_solveragreement` 已注册）；**提交 `b043f2a`**（"L2 跨族直解对账门禁（稀疏 vs 稠密 · asserts=181 failed=0 · 6 变体全绿 · 码义分叉首次有实测支撑）**+ ctest 35/35**"）⇒ 该门禁**已入库且已随全量 ctest 实跑**。
- 建议：改为"✅ 跨族对账已由独立门禁 `numeric_solveragreement` 承担（181 断言 / 0 失败，已随 ctest 35/35 全绿）"。
- ⚠ **连带**：`19:95` 说"负责人最近一次完整实跑 = **31/31 全绿**（commit `e7f2479`）；此后 `f5090f9` 新增 1 项 ⇒ **32 项中的 1 项未被全量实跑覆盖**"——此后还有 `1a56bfc`（+`dense_whitebox`）、`447fd38`（+`dense_trans`）、`b043f2a`（+`numeric_solveragreement`）⇒ **未覆盖的是 3 项，不是 1 项**。

### A-07 ⛔ 引用了**已被自己人推翻**的 ILU 对称性残差基线 `1.467e-02`

- 文档：
  - `evidence/README.md:31`（"探针实测残差：ILU 族 `1.467e-02`、IC `5.737e-17`、SA_AMG `2.188e-16`"）
  - `19:92`（§1.5："对称性探针实测 ILU0/ILUK/ILUT = **1.467e-02**，IC = 5.737e-17、SA_AMG = 2.188e-16"）
- 权威：
  - `docs/DEFECTS/D-08-precond-amg-iter-rulings.md:377-381`：**「⚠ 负责人数字更正（按 D-08 裁定 26「组员数字必须可复现」）」**——"本人此前记录的 ILU 族 M⁻¹ 对称性残差基线 **`1.467e-02`** —— 在本次**统一口径**下（`TestPrecondAmg.cpp` 判据 1c）**未复现**（同一 Laplacian 族恒为 **`2.500000e-01`**）⇒ **该数字不采信**，以组员的 `2.5e-01` 为准。"
  - `docs/DEFECTS/evidence/ilu_symmetry.md:336`（§7 R7："该数字的**矩阵与选项未随队列留档** ⇒ 本文件**不引用它作判据**"）、`:375`（§7 S5："**未证实/数字不可采信**"）
  - `ilu_symmetry.md:97-124` 自带构造的实测：ILU 族恒 **`2.500000e-01`**；`:156-157` IC `7.699913e-17`、SA_AMG `2.404490e-16`
  - **且 `5.737e-17` / `2.188e-16` 在整个 `docs/DEFECTS/evidence/` 目录内除 `README.md:31` 自身外无任何出处**（全目录 grep 只命中 `README.md:31`）
- 差在哪：两处把**已被明文"不采信"**的数字当成"探针实测"写进索引与路线图；`5.737e-17`/`2.188e-16` **无出处**。
- 建议：① `README.md:31` 改写为证据件自带的数（ILU `2.500000e-01`、IC `7.699913e-17`、SA_AMG `2.404490e-16`）并注明口径（`TestPrecondAmg.cpp` 判据 1c / 下三角读法）；② `19:92` 同改；③ 结论方向**不变且更强**（ILU 族非对称 ⇒ PCG 不可用），只改数字与出处。
- ⚠ 这条同时暴露一个**方法论风险**：`README.md` §5 自己写着"裁定编号**必须逐字核对**…**不得**凭印象写编号"，而"实测数字"这一列**没有同款纪律**（证据件 §7 明确标注不可采信，索引仍照抄）⇒ 建议索引 §5 增一条「**实测数字同样必须能追到证据件的构造**（数据 + 选项 + 口径），证据件标"不可采信"的一律不采」。

### A-08 19 篇 §1.6 把 **`XF_EIGEN_BLOCK_LANCZOS`** 列进"恒返 `XF_NOT_IMPLEMENTED`"（实为已实现）

- 文档：`19:93`（"**非对称 Arnoldi 未落地**：`XF_EIGEN_BLOCK_LANCZOS` / `LOBPCG` / `ARNOLDI` / `INVERSE_ITER` / `KRYLOV_SCHUR` 恒返 `XF_NOT_IMPLEMENTED`（`Eigen.h` rev5 写明）"）
- 权威：`include/XF/Linalg/Eigen.h:194-199`（rev8 失败矩阵：未实现的**四个** kind = `LOBPCG`/`ARNOLDI`/`KRYLOV_SCHUR`/`INVERSE_ITER`；`@retval` 明确"改用已实现的 `XF_EIGEN_LANCZOS_SYM` / **`XF_EIGEN_BLOCK_LANCZOS`**" ⇒ **BLOCK_LANCZOS 已实现**）；`Eigen.h:74-94`（rev6/rev7 把 BLOCK_LANCZOS **移出**未实现清单）
- 旁证（另两处被校对文件都写 4 个，与 19 篇矛盾）：`evidence/README.md:76-77`、`04:1228`
- 建议：改为 4 个 kind（`LOBPCG`/`ARNOLDI`/`KRYLOV_SCHUR`/`INVERSE_ITER`），并把"（`Eigen.h` rev5 写明）"改为 **rev8**。

### A-09 04 篇三处说"**AMG 三族**未实现"，实况是 **SA-AMG 已落地**

- 文档：`04:593`（§7.2 落地状态表："`XF_PRECOND_SA_AMG` / `_HM_AMG` | ❌ **未实现** | 恒返 `XF_NOT_IMPLEMENTED`"）、`04:1224`（G-04-4："⚠ **能力未闭合**：AMG 三族与 ILUB **未实现**"）、`04:1239-1241`（"**AMG 三族与 ILUB 仍未实现**"）、`04:1477`（附录 A："⚠ **AMG 三族与 ILUB 仍未实现**"）
- 权威：`src/Linalg/Precond/Precond.cpp:11-12`（"**落地族**：NONE、JACOBI、ILU0、ILUK、ILUT、IC、**SA_AMG**。**未落地族**：ILUB、HM_AMG"）+ `:2224`、`:2440`（SA_AMG 真实分支）；`docs/BACKLOG/queue.json:891-893`（`PRECOND-AMG` = **done**）；`tests/CMakeLists.txt:96`（`unit_linalg_precond_amg` 已注册）
- 差在哪：未落地的是 **`ILUB` 与 `HM_AMG` 两个**，不是"AMG 三族"。
- 建议：四处统一改成"**`ILUB` 与 `HM_AMG` 未落地；SA-AMG 已落地**（`unit_linalg_precond_amg` 通过）"。
- 连带：`04:586` / `04:590` 的 `unit_linalg_precond` asserts=**404** 见 A-10。

### A-10 `unit_linalg_precond` 断言数：**404**（04 篇）vs **405**（19 篇）—— 两个被校对文件互相矛盾

- 文档：`04:586`、`:590`（"（`unit_linalg_precond` asserts=**404** failed=**0**）"、"404 断言 0 失败"）vs `19:92`（"`unit_linalg_precond` asserts=**405** failed=**0**"）
- 权威：`docs/BACKLOG/queue.json:1252`（"`TestPrecond.cpp` 新增 **2** 条断言钉住…**实测**：`unit_linalg_precond` **397 → 405 断言 / 0 失败**"）⇒ **405**
- 建议：04 篇 §7.2 两处改 **405**。

### A-11 04 篇两处说 `Linalg/Iter.h` **待建**（实为已冻结 + 已落地）

- 文档：`04:59`（ADR-04-9："预条件器是**新头 `Linalg/Iter.h`**（**待建**）…`Sparse.h` 的 `XfMat_Solve` 对 `kind == XF_ITER_PCG` 返 `XF_NOT_IMPLEMENTED`"）、`04:557-561`（§7.1："⇒ PCG 另立**新头 `Linalg/Iter.h`**（`XfIter_Solve`，**待建**，队列项 ITER-CONTRACT）"）
- 权威：`include/XF/Linalg/Iter.h` **存在**；`src/Linalg/Iter/Iter.cpp` **存在**（`src/CMakeLists.txt:96` 已接线）；`tests/CMakeLists.txt:113` 已注册 `unit_linalg_iter`（**515** 断言 / 0 失败）；`docs/BACKLOG/queue.json:945-947`（`ITER-IMPL` = **done**）、`:588-590`（`ITER-CONTRACT` = **done**）
- 建议：ADR-04-9 与 §7.1 改成"`Iter.h` **rev2 已冻结**、PCG **已落地**（`src/Linalg/Iter/Iter.cpp`）"；⚠ `XF_ITER_PCG` 在 `Sparse.h` 侧**仍**是 `XF_NOT_IMPLEMENTED`（执行入口在 `Iter.h`），这半句**保留即可**。

### A-12 19 篇 §1.1 说 G10 **已登记 15 处**，权威是 **10**

- 文档：`19:87`（"⚠ **「零门禁豁免」尚未成立**：G10 仍**已登记 15 处**（`iluBlockSize` + 5 个 AMG 选项等，`D-04` 裁定 2）⇒ `deadopts --strict` 仍判红"）
- 权威：`docs/DEFECTS/evidence/deadopts_selftest.md:113-120`（§4 标题即"**为什么登记数从 15 变成 10**"；"原登记 15 → 消零 −7（5 个 `amg*` 因 **SA-AMG 已落地**、`XfEigenOpts.blockSize` 因**块 Lanczos 已落地**、`externalDegNums` 因长度校验已补齐）→ 新增 +2 → **现登记 10** = 预条件 1 + 并行 3 + 特征 4 + 求解选项 2"）；`tools/deadopts.py:143`（基线"判定与基线（0 违规 / **10 登记**）一字未改"）
- 建议：15 → **10**；同时"（`iluBlockSize` + 5 个 AMG 选项等）"的**举例**也要改（5 个 `amg*` 已消零，现在只剩 `iluBlockSize` 一条预条件项）。
- ⚠ 附带发现（**不在**被校对文件内，但影响 README 的对应数字）：`src/Linalg/LinalgInternal.h:6` 的头注仍写"`XfCsr_*` / `XfVec_*` / `XfOper_*` 共 **23** 个符号"，实测该头**有 26 个接缝声明**（16 `XfCsr_*` + 3 `XfVec_*` + 2 `XfOper_*` + 2 `XfPrec_*` + 3 `XfDense_*`）⇒ `evidence/README.md:79` 写的 **26** 是对的，**是 `LinalgInternal.h` 的自述过期**（该头 `owns` 不在本组路权内，仅登记）。

### A-13 ADR-0032「登记落点的待办」表的"现状"已过期（`Dense.h` rev4 已补写）

- 文档：`21:1597`（待办 1："rev3 头注只写了稠密侧的 `tol` 口径…**未写**"稀疏侧仍拒 `tol <= 0`"这一**分叉本身**"；建议"走 **rev4** 补一句"）、`21:1590-1591`（后果与代价 ③："**登记落点尚未补齐**（见下表）⇒ 只读 `Dense.h` 的读者目前**看不到** F2 这条分叉"）
- 权威：`include/XF/Linalg/Dense.h:82-85`（**rev4 ② 已补写**："**补写裁定 41 的跨族分叉登记**：稠密侧 `tol <= 0` 取默认 **2⁻²⁶**，而**稀疏侧仍拒**…"）；`docs/DEFECTS/D-10-dense-rulings.md:495-496`（裁定 34 ③："⇒ **采纳并已落 `Dense.h` rev4**"）
- 建议：待办 1 改标"✅ **已落 `Dense.h` rev4**"；后果 ③ 改"**已补齐**（rev4）"。
- ⚠ 待办 2（`00 篇 §1.3` 分叉登记段）的"现状"**仍准确**（已读 `00:114-118`：该段现**只**登记 D-08 裁定 16 一条）⇒ 建议标"⏳ **由负责人补入**（`D-10` 裁定 34 ④ 已指派）"。

### A-14 04 篇 §17 的立法依据写"裁定 **39~64**"，漏了 **34~37**

- 文档：`04:1266`（"立法依据 = `docs/DEFECTS/D-09-dense-contract-rulings.md` **裁定 27~38** + `docs/DEFECTS/D-10-dense-rulings.md` **裁定 39~64**"）
- 权威：`docs/DEFECTS/D-10-dense-rulings.md` 现有裁定 **34~64**：`裁定 34`（DOC-SYNC2 五条待裁项逐条处置，`:477`）、`裁定 35`（`Trsm` 的 `ldb`/`ldx` 下界 `>= m` → **`>= n`**，`:503`）、`裁定 36`（QR 零维因子 `work` **越界写**（真实缺陷，已修），`:533`）、`裁定 37`（G14 告警台账处置，`:561`）
- 差在哪：**裁定 34 正是处置 §17.11 的那一条**，34~37 全部与 §17 直接相关，却没进"立法依据"。
- 建议：改为"裁定 **34~64**"（或"39~64 + 34~37"）。
- 附：`裁定 35`（`ldb`/`ldx` 下界收紧为 `>= n`）在 §17 **完全没有登记** ⇒ 建议 §17.6「失败纪律」表补一行（**契约下界**，非失败码），否则读者按 §17 会以为 `Trsm` 的下界仍是 `>= m`。

### A-15 04 篇说 `Eigen.h` "冻结 **12 个入口**"，实况 **7 个**

- 文档：`04:1228`（G-04-8："`Eigen.h` rev5 冻结 **12 个入口**"）
- 权威：`include/XF/Linalg/Eigen.h:38-42`（导出清单：类型/枚举 8 项 + **函数 7 个**：`XfEigen_Create`/`BuildShifted`/`AttachFactor`/`Solve`/`AskModes`/`AskVectors`/`AskReport`；`:211-322` 逐个声明）；`src/CMakeLists.txt:109`（"**7 个公共入口**全部由真实实现承担"）；`evidence/README.md:75`（"7 个公共入口由真实实现承担"）
- 建议：12 → **7**（并把 rev5 → **rev8**）。⚠ 另两处（`src/CMakeLists.txt:109`、`README.md:75`）都写 7 ⇒ **04 篇是孤例**。

### A-16 证据索引 §3 的"已接回构建"清单**漏了 `Solve/`**，且未提 `Backend/Stub.cpp`

- 文档：`evidence/README.md:70-71`（"`src/Linalg/{Sparse,Oper,Ordering,Precond,Eigen,Iter,Dense}/*.cpp` —— **已接回构建**"）
- 权威：`src/CMakeLists.txt:88-102`（`xf_linalg` SOURCES 实列 12 项：`Sparse/Csr.cpp`、`Oper/Oper.cpp`、`Ordering/Ordering.cpp`、**`Backend/Stub.cpp`**、`Eigen/Eigen.cpp`、`Precond/Precond.cpp`、**`Solve/Solve.cpp`**、`Iter/Iter.cpp`、`Dense/`×5）
- 差在哪：清单**漏 `Solve/Solve.cpp`**——而 `19:90`（§1.4a）正说"直解族已落地并提交（`src/Linalg/Solve/Solve.cpp`）"⇒ 读者从索引会以为直解族**没进构建**。同时 `Backend/Stub.cpp` **仍存在**且**仍在构建里**，索引没提。
- 建议：补 `Solve/Solve.cpp`；并单列一行说明 `Backend/Stub.cpp` 是**后端槽**的桩（`X-04` 族 9 个入口仍恒返 `XF_NOT_IMPLEMENTED`）——**这正是"不假装已接回"的诚实写法**。

### A-17 19 篇 §1.8 的"全绿基线"停在 `e7f2479` 的 **31/31**（现已是 **35/35**）

- 文档：`19:95`（"负责人最近一次完整实跑 = **31/31 全绿**（commit `e7f2479`）；此后 `f5090f9` 新增 `unit_linalg_dense_qr` 一项注册 ⇒ **32 项中的 1 项未被全量实跑覆盖**"）
- 权威：`git log`（`e7f2479` → `f5090f9` → `1a56bfc`（+`unit_linalg_dense_whitebox`）→ `447fd38`（+`unit_linalg_dense_trans`，提交说明称 6 变体全绿）→ **`b043f2a`（+`numeric_solveragreement`，提交说明明写"+ ctest 35/35"）**）
- 差在哪：基线提交、项数（31 vs 35）、未覆盖项数（1 vs 0）**三个数都过期**。
- 建议：改为"负责人最近一次完整实跑 = **35/35 全绿**（commit `b043f2a`）"；"未覆盖 1 项"这句**直接删除**（现已 0 项未覆盖）。

---

## 3. 表述差异（**不算不一致**，但建议统一措辞）

| # | 位置 | 差异 | 处置建议 |
|---|---|---|---|
| B-01 | `19:92` vs `docs/BACKLOG/queue.json:1005-1007` | 19 篇写"队列项 `AMG-QUALITY` **blocked**"，队列里 `AMG-QUALITY` 的 `status` 是 **`in-flight`** | 两义都是"未完成"⇒ 事实相同。**建议**统一用队列的 `status` 词表（`in-flight` / `blocked` / `ready` / `done`），避免"同一个词在两处指不同状态" |
| B-02 | `19:80` vs `19:95` | §2.1 导语说 ctest 项数"取自 `build/dev/tests/CTestTestfile.cmake`（**本次未实跑**，只读注册表）"，§1.8 同样口径 | 口径一致，无冲突。仅记录：`build/dev/tests/CTestTestfile.cmake` 的 mtime = **2026-10-20 09:21:58**（**含未提交的工作树改动**）⇒ 引用它时需注明"工作树状态" |
| B-03 | `04:1269-1270`（§17 导语） | 判据源写作"`dense_contract_cases_v1.md`（62 条公共面 + 8 条白盒）、`dense_contract_cases_v2.md`（新增 66 条）"，与 `evidence/README.md:25-26` 同 | 一致。**注**：`dense_contract_cases_v1.md:22` 自称"稠密族判据 v1 = 62 条公共面 + 8 条白盒判据" ⇒ 数值一致，**不**构成不一致（仅措辞详略不同） |

---

## 4. 已核对**一致**的项（正面证据，防"漏检"被误读为"没问题"）

| # | 事实 | 文档说 | 权威源 | 结果 |
|---|---|---|---|---|
| C-01 | 稠密层 23 算子 / 冻结 19 / 延后 4 | `04:83-104`、`19:36` | `Dense.h:37-42`（19 入口）+ `D-10` 裁定 45（入口清单 = 19） | ✅ |
| C-02 | 调研 99 条判据 / 9 类 oracle | `04:107`、`README.md:24` | `dense_contract_research.md:21-22`、`:357` | ✅ |
| C-03 | 11 处冲突 | `README.md:24` | `dense_contract_research.md:23`、`:550` | ✅ |
| C-04 | v1 = 62 公共 + 8 白盒（DC-48 按裁定 64 订正） | `README.md:25` | `dense_contract_cases_v1.md:37-38`、`:66` + `D-10` 裁定 40/64 | ✅ |
| C-05 | v2 = 新增 66 条（`DC2-01`~`DC2-66`） | `README.md:26` | `dense_contract_cases_v2.md:22`、`:33` + `D-10` 裁定 58 | ✅ |
| C-06 | 实现设计稿抓出 3 处冻结头缺陷（裁定 51） | `README.md:27` | `dense_impl_design.md:54`、`:255` | ✅ |
| C-07 | `iter_contract_cases.md` = 33 条 / 9 类 / 1×8 失败码 | `README.md:29` | `iter_contract_cases.md:35-37`、`:354` | ✅ |
| C-08 | G9 自证：判红 5 处 / 登记 2 处 | `README.md:35` | `ghostapi_selftest.md:137`、`:154`、`:175` | ✅ |
| C-09 | G10 自证：10 条登记项 | `README.md:36` | `deadopts_selftest.md:101`、`:120` | ✅ |
| C-10 | G10 登记"从 15 变 10"的原因逐条可追 | — | `deadopts_selftest.md:113-120` | ✅（⇒ 反证 A-12） |
| C-11 | `LinalgInternal.h` 收容 **26** 条接缝声明 | `README.md:79` | 实测 26 个声明（16+3+2+2+3） | ✅（⇒ 反证 `LinalgInternal.h:6` 的 23 是过期自述） |
| C-12 | `Eigen.h` **7** 个公共入口由真实实现承担 | `README.md:75` | `Eigen.h:38-42`、`:211-322`；`src/CMakeLists.txt:109` | ✅（⇒ 反证 A-15） |
| C-13 | `dense_contract_cases_v2` 是 v1 的**纯增量**（只增不改） | `README.md:26` | `dense_contract_cases_v2.md:22`、`:51` + `D-10` 裁定 58 | ✅ |
| C-14 | ABI `2495 → 2521`、纯新增 26、0 删除 | `04:110`、`19:88`、ADR-0031:1486 | `docs/ABI/XF_0.1.0-abi.txt` 实测 **2521** 行 | ✅ |
| C-15 | `unit_linalg_sparse` 1103 / `eigen` 636 / `ordering` 583 / `estfill` 481 / `iter` 515 / `oper` 239 / `solve` 150 | `19:95` | `queue.json:504`、`:664`、`:685` + D-08/D-10 记录 | ✅ |
| C-16 | `unit_linalg_precond` = **405** | `19:92` | `queue.json:1252` | ✅（⇒ 反证 A-10） |
| C-17 | PCG 判据：19 步 / 残差 `1.914e-15` / 前向误差 `4.330e-16` ≤ 上界 `9.302e-13` | `19:92` | `queue.json` `ITER-IMPL` 备注 | ✅（引 queue 记录） |
| C-18 | ILU 族在 PCG 路径**显式拒**（`XF_LINALG_PRECOND_APPLIC`）、结论方向 | `19:92` | `D-08` 裁定 27（方案 B）+ `ilu_symmetry.md` | ✅（**结论对，数字错 ⇒ 见 A-07**） |
| C-19 | `Trsm` 的 `n == 0` 零维语义（裁定 59） | `04:1394` | `D-10` 裁定 59 + `Dense.h:68-70` | ✅ |
| C-20 | F2 `tol` 口径 2⁻²⁶ / F3 `SHAPE` vs `ILL_COND` | `04:1424-1425`、ADR-0032:1566-1567 | `D-10` 裁定 41/42 | ✅（**内容对，落点过期 ⇒ A-13**） |
| C-21 | 稠密族 5 个入口的期望码集合 = {OK, BAD_PARAM, SHAPE, SINGULAR, OVERFLOW, OOM} | `04:1290-1291` | `D-10` 裁定 47 + `Dense.h:544-563` 失败矩阵 | ✅（**内容对，现状已变 ⇒ A-01**） |

---

## 5. 未核对范围（**如实声明**，不猜）

1. **门禁实跑数**（`lint` / `plancheck` / `depscan` / `stubcheck` / `abi` / G9 / G10 违规数）：
   本机**无可用 Python**（`python.exe` / `python3.exe` 均为 Windows Store 桩，`py` 不存在）⇒ **未实跑**。
   ⇒ `19:87` 的门禁数（lint 0 / plancheck 0 / depscan 0 / stubcheck 0 / **abi 2466 条一致** / G9 0 / G10 0 违规）
   **未核对**。⚠ 其中 **"abi 2466 条一致" 与 ABI 快照 2521 行** 口径不同（门禁输出 vs 快照行数；快照实测 429 `FN` / 478 `EN` / 1166 `FL` / 61 `# include` / 合计 2521），
   **未确认** 2466 是否为某个子集口径 ⇒ 建议负责人实跑 `tools/abi.py --check` 后回填。
2. **ctest 实跑断言数**：本轮**未实跑 ctest**。所有断言数均取自 `queue.json` / 裁定文件 / 提交说明的**记录值**
   （`1103`/`636`/`583`/`515`/`481`/`405`/`239`/`150`/`235`/`188`/`179`/`491`/`138`/`181`/`105`）。
   ⚠ 文档里的"**实测**"二字是**引用**这些记录，**不是**本轮新测。
3. **`18 篇`（覆盖矩阵）**：`19:83` 声明"正式的进度事实源仍是 `18 篇`…**两处不一致时以 `18 篇` 为准**"，
   但 `18 篇` **不在本轮授权读取范围** ⇒ **未核对**。⚠ 这意味着 A-01/A-05/A-06/A-11 的"权威源"用的是**实现实况 + 队列**，
   若 `18 篇` 与实现不一致，**以 `18 篇` 为准**（`19:83` 的规则）——建议负责人一并对账。
4. **`00 篇 §1.3`**：已读（`:114-118`）确认分叉登记段**仍只**登记 D-08 裁定 16 ⇒ `04:1443` 与 `21:1598` 的"现状"描述**准确**；
   但 `D-10` 裁定 34 ④ 把它指派给**负责人**、**本轮尚未落地** ⇒ 属**待办未销**，非不一致。
5. **未逐条核对的证据件**：`determinism_selftest.md`（rev2 退出码 1→2 的细节）、`ilu_negpivot.md`、
   `ordering_symgraph_fix.md`、`deadopts_selftest.md` §4 分类表逐条、§2 代码快照表逐行的功能描述、
   `dense_impl_design.md` 的 12 条实现者须知逐条。
6. **未逐条核对的章节**：04 篇 §3.2~§12、§16、§18 附录 A；21 篇 ADR-0001~ADR-0030 正文；
   19 篇 §2.2~§6（只核了 §2.1、§5 里程碑行与 §1.1/§1.2/§1.4a/§1.5/§1.6/§1.8）。
   ⇒ 本报告**不能**当作"04/19/21 篇全文无错"的证据。

---

## 6. 建议的处置顺序（供负责人裁）

| 优先级 | 条目 | 理由 |
|---|---|---|
| **P0** | **A-07** | 唯一一条"引用了已被自己人明文推翻的数字"，且索引的纪律条目自己要求逐字核对 |
| **P0** | **A-01** | 影响 4 个文件 10 处；读者会以为稠密族还有 5 个入口是桩（**假绿**方向） |
| **P1** | A-03 / A-04 / A-05 / A-06 | 稠密族收官后的集中回写，一次性做完成本最低 |
| **P1** | A-02 / A-09 / A-10 / A-11 / A-12 / A-15 | 单点数字订正，改动面小、收益直接 |
| **P2** | A-08 / A-13 / A-14 / A-16 / A-17 | 措辞与索引完整性 |
| **P2** | B-01 / B-02 | 统一状态词表 |

> ⚠ **一条纪律提醒**：本批文档的失配**几乎全是"落地后未回写"**，
> 不是"写错"。⇒ 建议 `docs/BACKLOG/queue.json` 的 `DENSE-*` / `GATE-UNI` / `PRECOND-AMG`
> 等批次在**关闭条件**里加一条「**同步回写 04/19/21 篇与证据索引的落地状态行**」——
> 否则下一批落地还会复现同样的漂移。
