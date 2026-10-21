# 广义特征值求解立项设计报告（EIGEN-GENERAL）

> **交付定位**：把「广义特征值求解能力」从**能力缺口**推进到**可裁定的设计提案**——给现状普查、给路线对比、给公共面提案、给决策点清单、给验证方案。
> **本报告不含公共头草稿**：按 ADR-0016（`txt/XF/21_架构决策记录.md:92-106`「新增入口一律新建头，不改已冻结头」），**冻结头是负责人的职责**（接口先行），组员只出调研与设计评估。§3 是**提案**，不是草稿。
> **本项只出报告，不改实现**：队列项 `EIGEN-GENERAL`（`docs/BACKLOG/queue.json` items[87]）的 `owns` 只含本文件；其 `acceptCriteria` 明写「**本项只出「设计 + 契约影响评估 + 拆分方案」，不改实现**（属行为变更 ⇒ 须负责人先落裁定）」「⚠ 交回时**不得**先改代码」。
> **未改任何公共头 / src / tests / tools / CMakeLists / 队列 / 裁定文档**；**未 git add / commit / push**。全部临时探针写在 `build/` 下（`build/` 已被 `.gitignore:4` 排除，不进版本库）。
> **取证方式**：① 读代码；② 链接**真实库** `build/dev/src/libxf_linalg.a` 的运行时探针（探针 A、探针 C）；③ 纯独立的稠密数值探针（探针 B）。所有实测数字附命令与输出摘要（§8）。
> **事实 / 推断分标**：正文用 **【事实】**（可复现的代码/实测）与 **【推断】**（我的判断）标注。

---

## 0. 结论摘要（先行）

| 项 | 结论 | 依据 |
|---|---|---|
| **广义路径现状** | **显式拒绝**：`XfEigen_Solve` 对任何 `mass != XF_HANDLE_NULL` 返 `XF_NOT_IMPLEMENTED`；**既不静默当普通问题、也不半实现** | `src/Linalg/Eigen/Eigen.cpp:1784-1787`；探针 A 实测 `0x00000005` |
| **`Eigen.h` 覆盖面** | **仅对称 · 标准问题**。已实现 2 个 kind（`XF_EIGEN_LANCZOS_SYM` / `XF_EIGEN_BLOCK_LANCZOS`）；非对称（`XF_EIGEN_ARNOLDI`）、LOBPCG（`XF_EIGEN_LOBPCG`）、谱区间（`XF_EIGEN_KRYLOV_SCHUR`）、移位反迭代（`XF_EIGEN_INVERSE_ITER`）**四个 kind 恒返 `XF_NOT_IMPLEMENTED`** | `Eigen.cpp:1664-1665`；`Eigen.h:389-396` |
| **广义路径的"静默退化"代价** | 忽略 B（B=2·I）时**每一阶**广义特征值相对误差 **恰为 100.0%**（B=2·I ⇒ 每个特征值被放大 2 倍）⇒ 现有显式拒绝是**必要的**，不是保守 | 探针 A §④ 实测（对照用的标准解**已收敛**，`residRel ≤ 4.68e-15`） |
| **候选路线** | **3 条互斥路线**（R1 Cholesky 归约 / R2 广义 Lanczos / R3 B-内积投影法）+ 1 条辅助（B 对角快速路径） | §2 |
| **路线的实测分野** | 良态 B（cond ≲ 4）下三条都收敛（广义残差 1.3e-14 ~ 8.7e-13）；**B 病态（cond 1e8）下三条全部不可用**（残差 0.90 ~ 17.9）⇒ 「病态 B」必须**显式拒绝**而不是硬算 | 探针 B §2.2 |
| **B 的代价分野** | R2 **不分解 B** 但 B-作用次数是 **O(m²)**（实测 B-mv 5862 ~ 8264 vs R1 的 36）⇒ 「不分解 B」≠「B 便宜」 | 探针 B §2.2 |
| **B 不定的失败方式** | R1 **明确失败**（Cholesky 失败）；R2 **不干净地失败**（残差 0.917，**不报任何错**）⇒ 判据必须能抓住「不干净地失败」 | 探针 B §2.2（B6） |
| **公共面提案** | **新建头** `include/XF/Linalg/GenEigen.h`（文件名待裁 D3），5 个入口 + 2 个版本化结构体 + 1 个新枚举；**不改 `Eigen.h`** | §3；ADR-0016 |
| **必须先裁的决策点** | **10 条**（D1~D10），其中 **D1（B 的支持范围）· D5（路线选择）· D2（B 正定性检查的码）** 是**阻塞级**——不定这三条，实现无法开工 | §4 |
| **验证方案** | 2 类 oracle（**构造性已知** + **解析闭式**）+ 1 组对照（标准路径同参）+ **8 个变异反例**；容差全部**带来源**（`Eigen.h` 契约值 / 现有测试实测值 / 本次实测值） | §5 |
| **ABI 影响** | 新头 ⇒ ABI 快照自动多一个块（`tools/abi.py --check` 当前 2541 条一致）；**冻结后只增不改** | §3.5 |
| **验收命令** | `python3 tools/deadopts.py --root .` ⇒ **违规 0 处**；`python3 tools/abi.py --check --root .` ⇒ **快照一致（2541 条）** | §8 |

---

## 1. 现状普查

### 1.1 `include/XF/Linalg/Eigen.h`：现有入口与覆盖面

**【事实】** 冻结头（当前 rev12）导出 **7 个公共入口**：

| 入口 | 职责 | 状态 |
|---|---|---|
| `XfEigen_Create` | 建求解器句柄（Arena 作用域） | 已实现 |
| `XfEigen_BuildShifted` | 产出普通 `XfMat` 的 `A − σI`（**不分解**） | 已实现 |
| `XfEigen_AttachFactor` | 挂接**调用方已 `XfMat_Factorize` 过**的移位矩阵 | 已实现 |
| `XfEigen_Solve` | 求解特征对 | 已实现（**仅标准问题**） |
| `XfEigen_AskModes` | 取特征值列表（零拷贝只读视图） | 已实现 |
| `XfEigen_AskVectors` | 取特征向量矩阵（列主序，列距 = `rows`） | 已实现 |
| `XfEigen_AskReport` | 取报告（收敛数 / 残差 / 重正交次数 / 分解复用率） | 已实现 |

**覆盖面**：

- **对称 · 标准问题**：✅ 已实现（`XF_EIGEN_LANCZOS_SYM` 单向量 Lanczos、`XF_EIGEN_BLOCK_LANCZOS` 块 Lanczos）。
- **非对称**：❌ 无。`XF_EIGEN_ARNOLDI` 未实现 ⇒ 恒返 `XF_NOT_IMPLEMENTED`（`Eigen.cpp:1664-1665`）。且 `XfEigen_Solve` 还有一道硬门：**只接受 `XF_MAT_SYMMETRIC`**（`Eigen.cpp:1814-1816` 返 `XF_BAD_PARAM`）⇒ 非对称路径当前**根本进不来**。
- **谱区间（Krylov–Schur）**：❌ 未实现（`XF_EIGEN_KRYLOV_SCHUR`）。
- **LOBPCG**：❌ 未实现（`XF_EIGEN_LOBPCG`）。
- **移位反迭代**：⚠ **族入口已实现、kind 未实现**（`XfEigen_BuildShifted` / `XfEigen_AttachFactor` 已落地；`XF_EIGEN_INVERSE_ITER` 仍返 `XF_NOT_IMPLEMENTED`）⇒ 这是 `Eigen.h` rev6/rev7 变更表里那段"头落后于实现→事后补记"的历史遗留。
- **广义问题**：❌ **完全没有**（详见 §1.3）。

**【事实】** `Eigen.h` 头注自述的纪律（与本报告直接相关）：

- 「**移位求逆不得有私有分解器**」——本层只提供 `XfEigen_BuildShifted`（产出**普通** `XfMat`）与 `XfEigen_AttachFactor`（接收调用方已经分解过的矩阵），**分解归本层之外的求解路径**（`Eigen.h:17-22`）。⇒ **广义路径对 B 的分解必须服从同款纪律**（§3.3）。
- 「**初值必须确定性**」——移位反迭代的初值固定为 `x₀ = D⁻¹·1`，**禁止 RNG**（`Eigen.h:24-27`）。⇒ 广义路径的初值纪律同理。
- 「**报告面向调参而不是面向成功/失败**」——收敛特征值数、残差、重正交次数、分解复用率**四项缺一不可**（`Eigen.h:29-31`）。

### 1.2 `include/XF/Linalg/Sparse.h`：求解器族覆盖面

**【事实】** `XfSolverKind`（`Sparse.h:238-246`）六族：

| 枚举 | 含义 | 现状 |
|---|---|---|
| `XF_DIRECT_LU` | 多 frontal 直接法（一般矩阵，存全矩阵） | ✅ 已实现 |
| `XF_DIRECT_LDLT` | 对称 LDLᵀ（**无 pivot**，SPD 专用） | ✅ 已实现 |
| `XF_ITER_PCG` | 预条件共轭梯度 | ❌ 本入口**恒返 `XF_NOT_IMPLEMENTED`**（`Solve.cpp:1265`）⇒ 归 `Linalg/Iter.h` |
| `XF_ITER_GMRES` | 预条件 GMRES | ❌ 同上 |
| `XF_ITER_BICGSTAB` | 预条件双共轭稳定法 | ❌ 同上 |
| `XF_ITER_CG_HYPER` | Krylov–Schur 谱区间求解 | ❌ 同上 |

**【事实】** 与广义路径直接相关的四条 `Sparse.h` 契约：

1. **对称性只由调用方声明，本层不推断、不抽查**（`Sparse.h:24-32`）——显式校验归 `Oper.h` 的 `XfMat_CheckSymmetry`。`XfMatSymmetry` 四值：`XF_MAT_GENERAL` / `XF_MAT_SYMMETRIC` / `XF_MAT_SKEW` / `XF_MAT_INDICATED`（`Sparse.h:231-236`）。
2. **算法族与存储对称性矛盾 ⇒ `XF_LINALG_ILL_COND`**（`Sparse.h:507-509`）：`LDLT` 要对称存储、`LU` 要全存储。
3. **`XfMat_Factorize` 不降级**，降级只归 `XfMat_Solve`（`Sparse.h:452-455`）。
4. **失败矩阵**（`Sparse.h:469-511`）已按实现事实逐条对账；本层**无后端注册表** ⇒ `XF_LINALG_NO_BACKEND` / `XF_LINALG_BACKEND_CAP` / `XF_LINALG_NO_CONVERGE` 三码**当前不可达**（保留待后端接入）。

> ⚠ **版本注（2026-10-21 · D-10 裁定 133）**：本文件里「**算法族与存储对称性矛盾**
> ⇒ `XF_LINALG_ILL_COND`」这条**当时为真**（`Sparse.h` rev11 的原文）⇒ **现已被
> 裁定 132/133 订正为 `XF_LINALG_SHAPE`**（调用方**前提不满足** ⇒ 不是 FATAL 的数值
> 判词）⇒ 引用本文件时**以裁定 132/133 为准**；本文件其余内容仍是**当时的实测快照**。

**【事实·运行时实测】** 探针 A 直接调用真实库验证 B 的分解能力：

```
Factorize(B=2·I, LDLT, 对称声明)          -> 0x00000000  XF_OK   (factorNums=36, factorBytes=1016)
Factorize(B=2·I, LDLT, 但声明为一般矩阵)   -> 0x00020003  XF_LINALG_ILL_COND
Factorize(B=2·I, LU,   对称声明)            -> 0x00020003  XF_LINALG_ILL_COND
```

⇒ **现有 `XfMat_Factorize` 足以承担 R1 路线对 B 的分解**（前提：B 声明为 `XF_MAT_SYMMETRIC`）；**对称性声明与算法族的耦合是一条硬约束**（声明错 ⇒ `XF_LINALG_ILL_COND` ⇒ FATAL 级，丢弃整个 Analysis）。

### 1.3 广义路径（`mass != NULL`）现在走到哪里

**一句话结论**：**显式拒绝**——`XfEigen_Solve` 对任何非空 `mass` 返 `XF_NOT_IMPLEMENTED`，**不退化成标准问题**（那会给出错误的特征值），也不做半实现。

**【事实·代码级】** `src/Linalg/Eigen/Eigen.cpp:1784-1787`：

```cpp
if (mass != XF_HANDLE_NULL) {
    // 广义问题需要 B 的分解（`XfMat_Factorize`），Sparse 层未落地前无法
    // 正确求解；**不得**退化成标准问题（那会给出错误的特征值）。
    return XF_NOT_IMPLEMENTED;
}
```

**【事实·运行时实测】** 探针 A（链接 `build/dev/src/libxf_linalg.a`）：

```
① 标准问题路径（mass = XF_HANDLE_NULL）
  XfEigen_Create                                 -> 0x00000000  XF_OK
  XfEigen_Solve(a, NULL, e)                      -> 0x00000000  XF_OK
  converged=10/10 iterations=20 worst residRel=7.486e-12
  前 4 阶：计算 vs 解析闭式（按谱序升序排全谱后逐阶对）
    #0  calc=0.396124528390  analytic=0.396124528390  relerr=4.624e-15  residRel=1.074e-14
    #1  calc=0.951082660478  analytic=0.951082660478  relerr=1.401e-15  residRel=2.859e-15

② 广义问题路径（mass != NULL）—— 现状取证
  XfEigen_Solve(a, b, e)   [B对称声明]           -> 0x00000005  XF_NOT_IMPLEMENTED
  XfEigen_AskModes (失败后取模式)                 -> 0x00000001  XF_BAD_PARAM
  XfEigen_Solve(a, b_gen, e) [B声明为一般矩阵]    -> 0x00000005  XF_NOT_IMPLEMENTED
  XfEigen_Create(kind=LOBPCG) [对照:未实现族]     -> 0x00000005  XF_NOT_IMPLEMENTED
```

⇒ **判别式就是 `mass` 是否为空**，与 B 的内容、对称性声明**无关**（B 声明成 `XF_MAT_GENERAL` 也是同一个码）。失败后 `AskModes` 返 `XF_BAD_PARAM` 且不写出参 ⇒ 调用方**无从**拿到任何半成品。

**【事实·量化】** 静默退化（忽略 B）会错多少（探针 A §④，B = 2·I，解析广义解 λ = μ/2；**对照用的标准解已收敛**，`residRel ≤ 4.68e-15`）：

| 阶 | 标准解 μ | 广义解析 λ = μ/2 | 静默退化相对误差 | 标准解自身 `residRel` |
|---|---|---|---|---|
| #0 | 0.3961245284 | 0.1980622642 | **100.0%** | 1.074e-14 |
| #1 | 0.9510826605 | 0.4755413302 | **100.0%** | 2.859e-15 |
| #2 | 1.5060407926 | 0.7530203963 | **100.0%** | 4.680e-15 |
| #3 | 1.7530203963 | 0.8765101981 | **100.0%** | 8.810e-15 |

⇒ B = 2·I 时忽略 B 恰好把**每个**特征值放大 2 倍（相对误差恒 = 100%）⇒ 现有显式拒绝**不是保守，是必要的**。

> ⚠ **对拍方法学的一条实测教训**：`λ_pq` 与 `λ_qp` 在浮点下**相差约 1 ulp**（加法顺序不同）⇒ 用 `std::unique`（精确相等）**去不了重**（探针 A 一度因此把 #2/#3 的对照索引错位，报出 216.7% / 132.8% 的假数）⇒ **去重必须按相对容差**（本报告用 1e-12 相对容差，改完即回到 100.0% 的正确值）。

**【事实·头侧已对账】** `Eigen.h` rev9 把 `XF_NOT_IMPLEMENTED` 补进 `XfEigen_Solve` 的失败矩阵（`Eigen.h:403-406`），rev11 把 `@note` / `@warning` 按实现事实订正（`Eigen.h:313-321`）：「**广义问题（B 非空）当前未落地**」「『B 须可逆且正定』这条前提**本层当前不检查**（也无从在 `massNorm` 上反映）」。⇒ **头与实现已一致**，本项**不需要**再补 `Eigen.h` 的失败矩阵（§3.4 说明"若落地"才需要补什么）。

### 1.4 周边族的事实（决定"不重复实现"的边界）

**【事实】**

- `include/XF/Linalg/Iter.h`：`XfIter_Solve`（0.1.0 = **预条件共轭梯度**已落地）。PCG 要求 **SPD**；`Iter.h:155-161` 写明 ILU 族**数学上与 PCG 不兼容**（非对称分解 ⇒ 共轭性前提不成立）。⇒ 移位求逆后 `A − σI` 一般**不定** ⇒ PCG 不可用。
- `include/XF/Linalg/Precond.h`：`XfPrecondKind` 十族（`NONE`/`JACOBI`/`ILU0`/`ILUK`/`ILUT`/`ILUB`/`IC`/`SA_AMG`/`HM_AMG`/`USER`）；`Precond.h:186` 写明**对称问题上合法的族 = `NONE` / `JACOBI` / `IC` / `SA_AMG`**。
- `include/XF/Solver/Spectral.h:71-76`：**已存在** `XfMassNorm` 枚举（`XF_MASSNORM_MASS` / `XF_MASSNORM_UNIT` / `XF_MASSNORM_STIFF`）⇒ **质量归一口径在 L4 已有归属**。
- `include/XF/Elem/Eval.h:298`：质量矩阵派发口是「**一致质量**；未绑定则上层走**集中质量**」⇒ **B 既可能是稠密（一致质量）也可能是对角（集中质量）**。
- `docs/DEFECTS/D-10-dense-rulings.md` 裁定 155⑥（`:846-856`）：`normalize` 属 **G10 死选项登记第 4 组**（`thickRestart` / `normalize` / `sigmaRe` / `sigmaIm`），「⚠ **不改实现**（属新能力）⇒ 立 `EIGEN-GENERAL`」——即**本项就是那个立项的落点**。
- `txt/XF/04_线性代数与稀疏求解设计.md` 中「广义」**全篇仅出现 1 次**（G-04-8 缺口行）⇒ **设计资料对广义特征值没有任何既有规定** ⇒ §4 的决策点**全部是开放项**，没有可援引的先例。

### 1.5 现状普查中实测到的 5 个「契约陷阱」

> 这 5 条都不是本项要修的缺陷，而是**设计与测试必须知道的事实**（尤其 T1/T2/T3 会直接决定广义实现不能照抄哪部分）。

**T1 · `count` ≠ `converged`（失败后仍能读到未收敛项）**
**【事实】** `XfEigen_AskModes` 返回 `self->count` = **存储的特征对个数（含未收敛项）**（`Eigen.cpp:1837-1838`），而 `report.converged` 才是「达 `opts.tol` 的个数」（`Eigen.cpp:1035-1036`、`:1056`）。
**【实测】**（探针 C，k=6 ⇒ n=36）：

| `howMany` | `XfEigen_Solve` 返回码 | `converged` | `AskModes` 的 `count` | 最差 `residRel` |
|---|---|---|---|---|
| 3 | `0x00020002` = `XF_LINALG_NO_CONVERGE` | 0/3 | 3 | 1.42e-01 |
| 4 | `0x00020002` | 0/4 | 4 | 7.62e-02 |
| 5 | `0x00020002` | 0/5 | 5 | 2.76e-02 |
| 6 | `0x00020002` | 0/6 | 6 | 1.32e-02 |
| 10 | `XF_OK` | 10/10 | 10 | 7.49e-12 |
| 20 | `XF_OK` | 20/20 | 20 | 4.71e-16 |

⇒ **调用方必须读 `report.converged` 与每个 mode 自带的 `residRel`**，不能拿 `count` 当"可用特征对数"。广义实现必须**继承**这条纪律，且失败路径必须**不写出参**。

**T2 · 重数是否被捕获取决于 Krylov 维数**
**【事实】** `mCap = max(2·howMany, howMany+8)`，再被 `maxIter`（默认 3000）与 `n` 截断（`Eigen.cpp:703-714`）。
**【实测】** howMany=10 ⇒ mCap=20 ⇒ λ=4.0（6 重）只给 **1 份**；howMany=20 ⇒ mCap=36=n ⇒ 4.0 给满 **6 份**；两种情况下逐阶相对误差都 ≤ **6.7e-15**（对拍解析闭式、**含重数**的谱）。
⇒ 广义路径的 oracle 必须按**含重数**的谱对拍，且 `howMany` 要给到能让 Krylov 维数覆盖重根簇的量级。

**T3 · 单初值只能看到对称子空间 ⇒ 必须有块重启**
**【事实】** XF 已有块重启：「块末即**重启点**……重根簇（如 5 点 Laplacian 的 λ=4.0 是 6 重）在一个 Krylov 块里只出现**一份**，要等下一块补齐其余方向」（`Eigen.cpp:895-914`）。
**【实测】**（探针 B 调试段）：常数初值下 5 点 Laplacian 的 Krylov 空间在第 6 个方向后饱和（`β_5 = 2.6e-13`）⇒ 单块 Krylov 只能看到 **6 个不同特征值** ⇒ 没有重启就会**静默少算半个谱**。

**T4 · breakdown 判据必须是「相对」的**
**【事实】** XF 用相对判据 `β ≤ 1e-8·‖Aq_j‖`，并写明「绝对阈值**判不出来**——漏判就会把舍入放大的鬼向量放进三对角阵，谱里凭空多出『幽灵特征值』」（`Eigen.cpp:874-883`）。
**【实测】** 探针 B 用绝对阈值 1e-13 时正交性误差从 2.5e-8 劣化到 **0.775**，Ritz 谱出现负特征值（PSD 算子不可能有负特征值 ⇒ 自证矛盾）。改成相对判据后该现象消失。

**T5 · 重正交必须做两遍（CGS2）**
**【事实】** XF 恒做两遍：「一遍 CGS 的残余正交误差是 O(eps·κ)」（`Eigen.cpp:862-866`）。
**【实测】** 探针 B 用一遍 MGS 时正交性误差逐 j 劣化（j=19: 2.5e-8 → j=21: 6.99e-1 → j=32: 7.69e-1）；改成两遍后 **max|QᵀQ − I| = 6.66e-16**，Ritz 谱与解析闭式逐阶相对误差 **≤ 4.2e-15**。

> **【推断】** T4/T5 这两条是**现有实现已经踩过并写进注释的坑**。广义路线会重新面对同样的两坑（B-度量版），因此实现方案**必须显式复用**「相对 breakdown 判据 + 两遍重正交 + 块重启」三件套，而不是只复用「三项递推公式」。

---

## 2. 数学路线对比

### 2.1 三条互斥路线的定义

| | R1 · Cholesky 归约 | R2 · 广义 Lanczos | R3 · B-内积投影法 |
|---|---|---|---|
| 核心 | `B = LLᵀ` ⇒ `C = L⁻¹AL⁻ᵀ` ⇒ 对 `C` 做**标准** Lanczos ⇒ `x = L⁻ᵀy` | B-正交 Krylov 基（`qᵢᵀBqⱼ = δᵢⱼ`）+ 三项递推 + Rayleigh–Ritz | B-正交子空间迭代 + Rayleigh–Ritz；**要取小端必须配移位求逆算子** |
| 是否分解 B | **是**（Cholesky / LDLᵀ） | **否** | **否**（但要分解 `A−σI`） |
| 谱语义 | 标准问题 → 广义问题的一一映射 | 直接在 B-度量下 | 直接在 B-度量下 |

**【事实】** R3 的"移位求逆是必需的"是实测结论：无移位的子空间迭代（即幂迭代）**只收敛到谱的支配端**——探针 B 实测它把 λ_min 槽位填成 **6.2469796037e+00**，而参考 λ_max = 7.6038754716e+00（λ_min 真实值 0.3961245284）⇒ 不加移位就取错了谱的一端。

### 2.2 实测对比（探针 B）

> **口径**：A = 6×6 网格的 5 点 Laplacian（n = 36，对称正定）；B 取 6 个变体；残差 = `‖A x − λ B x‖₂ / (|λ|·‖B x‖₂)`（**在原坐标里算**）；参考谱 = Cholesky(B) + **自写**稠密 Jacobi（不依赖 LAPACK）。
> **⚠ 探针 B 的定位**：它是**独立稠密探针**（不调用 XF 库），因此它度量的是**这三种数学形式在本规模下的数值行为**，**不是** XF 上的实现成本。它的作用是给"路线对比"提供**可复现的数字**，而不是替代负责人评估工程代价。

| B 变体 | 参考谱自身残差 | R1 残差 / relerr | R2 残差 / relerr | R3 残差 / relerr |
|---|---|---|---|---|
| B1 = I | 7.9e-15（可信） | 8.13e-15 / 4.2e-15 | 1.28e-14 / 6.4e-15 | 8.65e-13 / 8.2e-15 |
| B2 = 2·I | 8.9e-15（可信） | 1.41e-14 / 5.2e-15 | 1.21e-14 / 6.0e-15 | 8.35e-13 / 8.2e-15 |
| B3 = 对角集中质量（cond≈4） | **2.65（不可信）** | **1.25e-14** / 7.2e-15 | **2.35e-01** / 1.4e-02 | **3.65e-01** / 1.3e-01 |
| B4 = 稠密 SPD，cond≈1e8 | 0.999（不可信） | 17.86 | 0.903 | 0.991 |
| B5 = 稠密 SPD，cond≈1e16 | 1.000（不可信） | 8.498 | **失败**（小稠密广义问题非正定） | 0.999 |
| B6 = 稠密不定（含负特征值） | 不可得 | **失败**（Cholesky 失败，干净） | 0.917（**不干净地失败**） | 0.709 |

**代价实测**（同一次运行，n = 36，m ≈ 33~36）：

| 路线 | A-作用次数 | **B-作用次数** | Cholesky 次数 | 外层轮数 | 重启次数 |
|---|---|---|---|---|---|
| R1 | 108 | **36** | 1 | 36 | 7 |
| R2 | 68 | **5862 ~ 8264** | 1 | 33 | 3~4 |
| R3 | 618 | 4038 | **104**（每轮一次小稠密 Cholesky） | 103 | 0 |

**【事实】** 三条实测结论：

1. **良态 B 下三条都收敛到同一谱**（相对误差 4e-15 ~ 8e-15）⇒ **路线选择不由精度决定，由代价与失败语义决定**。
2. **B 病态（cond ≳ 1e8）时三条全部不可用**（残差 0.90 ~ 17.9）⇒ 「病态 B」**必须显式拒绝**（报明确码），不能硬算后再报告"未收敛"。
3. **「不分解 B」≠「B 便宜」**：R2 的 B-作用次数是 **O(m²)**（实测 5862 ~ 8264 vs R1 的 36）⇒ 在稀疏尺度上 B-作用 = O(nnz(B))，R2 的 B 代价是 **O(m²·nnz(B))**。⇒ **B 是对角（集中质量）时 R2 的 B 代价塌到 O(m·n)**，这使 R2 在对角 B 上重新变得有竞争力（见 D6）。

**【事实·重要】** **参考谱本身会在 cond(B) ≳ 4 时失真**（B3 的参考残差 2.65、B4 的 0.999）——因为「显式形成 `C = L⁻¹AL⁻ᵀ` + 稠密特征分解」这条参考路径本身会破坏对称性与精度。
⇒ **§5 的 oracle 不能这样构造**；必须用**构造性已知**（§5.1）或**解析闭式**（§5.2）。这是本次探针最可复用的结论之一。

### 2.3 逐条路线：数学前提 / 数值性质 / 实现代价 / 失败模式 / 可验证判据

#### R1 · Cholesky(B) 归约 + 标准 Lanczos

- **数学前提**：B **对称正定**且**可分解**（Cholesky / LDLᵀ 无 pivot ⇒ 要求 SPD）。B 半正定（奇异）**不成立**：Cholesky 在零主元处失败。**B 不定 ⇒ 不成立**（实测 B6 干净失败）。B 对称但声明错（`XF_MAT_GENERAL`）⇒ `XfMat_Factorize` 返 `XF_LINALG_ILL_COND`（实测）。
- **数值性质**：良态 B 下最准（实测残差 8.1e-15、relerr 4.2e-15）；**精度随 `cond(B)` 快速退化**（B3 cond≈4 时参考谱已失真；B4 cond 1e8 时残差 17.9）。谱的相对间隔被 `cond(B)` 放大 ⇒ 收敛率变差。**相对残差判据仍可用**（在原坐标里算）。
- **实现代价**：
  - **必须新增**一个稀疏 Cholesky/LDLᵀ 的调用路径——但**不是新分解器**：复用 `Sparse.h` 的 `XfMat_Factorize`（实测可用，`factorNums=36`）。
  - 触及文件：`src/Linalg/Eigen/Eigen.cpp`（新增广义分支）+ 新的 `src/Linalg/Eigen/GenEigen.cpp`（新族实现）+ `src/CMakeLists.txt`（接线；**须跑 `tools/gen_stub.py`**，见 `D-10` 裁定 175④ 的成例）。
  - ⚠ **B 的分解与 `C` 的形成**：稀疏 C 的显式形成会炸填充 ⇒ 生产实现**必须用"算子式"实现**（`C·v = L⁻¹A(L⁻ᵀv)`，每次 Lanczos 步解两个三角系统），**不能显式组装 C**。探针 B 的稠密实现是"显式形成 C"，它在 cond(B)≳4 时失真正是这条陷阱的证据。
  - **B 的对称性声明耦合**：`XF_MAT_SYMMETRIC` 是硬前提 ⇒ 新入口必须**显式校验** B 的声明，否则 `XF_LINALG_ILL_COND`（FATAL）在下游才炸。
- **失败模式**（各返回什么）：
  | 情形 | R1 的行为（实测） | 应映射为 |
  |---|---|---|
  | B 奇异/半正定 | Cholesky 失败 → 干净失败 | `XF_LINALG_SINGULAR` |
  | B 病态（cond 大） | **不失败，但残差 8.5 ~ 17.9** ⚠ | 必须**主动**判病态 ⇒ `XF_LINALG_ILL_COND`（当前无此判据 ⇒ D2） |
  | B 不定 | Cholesky 失败 → 干净失败 | `XF_LINALG_ILL_COND` 或新码（D2） |
  | B 与 A 不协调 | 无有效判据（谱无意义） | 需显式契约（D1） |
- **可验证判据**：广义残差 `‖Ax−λBx‖/(λ‖Bx‖)` ≤ `tol`；`x` 的 **B-正交性** `xᵢᵀBxⱼ = δᵢⱼ`；与构造性 oracle 的相对误差；`x` 的确定性（逐位相同）。

#### R2 · 广义 Lanczos（B-正交三对角化，不分解 B）

- **数学前提**：B **对称**且**正定**（需要 `β_j = sqrt(rᵀBr) > 0`）。B 半正定 ⇒ `rᵀBr` 可为 0 ⇒ breakdown。**B 不定 ⇒ `rᵀBr < 0` ⇒ β 无实根**。⚠ 实测 R2 在 B6（不定）下**没有**干净地报错（残差 0.917），因为在我的实现里 `rᵀBr` 始终为正而**正交性已经失真** ⇒ **B 的正定性必须被独立检查**（D2），不能指望 breakdown 自然暴露。
- **数值性质**：良态 B 下与 R1 同精度（实测残差 1.28e-14、relerr 6.4e-15）；**不因"不分解 B"而免疫病态**（B4 残差 0.903）。**收敛率**依赖 B-度量下的谱间隙。T1~T5 的纪律**全部适用**（B-度量版）。
- **实现代价**：
  - **不需新的稀疏分解** ⇒ 实现上最"轻"（不碰 `Sparse.h` 的分解路径）。
  - **但 B-作用次数是 O(m²)**（实测 5862 ~ 8264 次 B-mv vs R1 的 36）⇒ 稀疏尺度上 B 代价 = **O(m²·nnz(B))** ⇒ **m 较大时是主要成本**（XF 默认 `mCap = max(2·howMany, howMany+8)`）。
  - ⚠ 若 B 是**对角**（集中质量），B-mv 降为 O(n) ⇒ R2 的 B 代价 = O(m·n) ⇒ **可接受** ⇒ 这是 D6 的核心。
  - 触及文件：同 R1（`Eigen.cpp` + 新 `GenEigen.cpp` + CMake 接线），但**不依赖 `XfMat_Factorize`**。
- **失败模式**：
  | 情形 | R2 的行为（实测） | 应映射为 |
  |---|---|---|
  | B 奇异/近奇异 | **失败**（B5：小稠密广义问题非正定） | `XF_LINALG_SINGULAR` |
  | B 病态 | **不失败，残差 0.903** ⚠ | 须主动判病态（D2） |
  | B 不定 | **不干净地失败**（残差 0.917，无错误码）⚠⚠ | 须**显式**检查 B 的正定性（D2） |
  | B 与 A 不协调 | 无有效判据 | 需显式契约（D1） |
- **可验证判据**：同 R1（残差 / B-正交性 / oracle 相对误差 / 逐位确定）。**额外**：B-正交性 `qᵢᵀBqⱼ = δᵢⱼ` 是本路线的**独立结构性质**（R1 没有这个量）⇒ 可作**额外判据**（"有牙齿"：见 §5.4）。

#### R3 · B-内积投影法（LOBPCG / 子空间迭代）

- **数学前提**：B 对称正定（用于 B-正交化）；**要有"取哪一端"的机制** ⇒ 谱区间求解需要移位求逆算子 `(A−σI)⁻¹`；σ 落在谱上时 `(A−σI)` 奇异 ⇒ 需复用 `Eigen.h` 已有的 `XfEigen_BuildShifted` / `XfEigen_AttachFactor` 机制（**外部分解、本层不持有**，符合 `Eigen.h:17-22` 的纪律）。
- **数值性质**：良态 B 下收敛但**慢**（实测 103 轮才到残差 8.7e-13，而 R1/R2 用 33~36 个基向量就到 1e-14 附近）；**无移位时收敛到谱的支配端**（实测 λ_min 槽位 = 6.2470 ≈ λ_max）。
- **实现代价**：
  - **要新增"移位求逆 + 预条件"通道** ⇒ 触碰 `Precond.h` 的消费侧与 `Eigen.h` 的移位族契约 ⇒ **跨头耦合最大**。
  - 每轮要一次**小稠密广义问题**（`VᵀAV` / `VᵀBV`）的分解（实测每轮 1 次 Cholesky ⇒ 103 轮 = 104 次）。
  - 触及文件：`src/Linalg/Eigen/*` + **可能**触及 `Precond.h` 的消费协议（但**不新增预条件族**，见 §6）。
- **失败模式**：
  | 情形 | R3 的行为（实测） | 应映射为 |
  |---|---|---|
  | B 奇异 | 残差 0.999（**不干净地失败**）⚠ | 须显式检查（D2） |
  | B 病态 | 残差 0.991 | 须主动判病态 |
  | B 不定 | 残差 0.709（**不干净地失败**）⚠⚠ | 须显式检查 |
  | 移位 σ 落在谱上 | `(A−σI)` 奇异 | `XF_LINALG_SINGULAR`（沿用 `Eigen.h` 既有语义） |
- **可验证判据**：同 R1/R2；**额外**：迭代轮数与残差单调性（LOBPCG 类的收敛曲线可判）。
- **【推断】** R3 在 XF 的**当前**能力下**性价比最低**：它需要移位求逆 + 预条件通道（跨 `Precond.h`），而收益（内存友好）只在超大模型上兑现，而 XF 的现有 `Eigen.h` 路径已经是"基 + 一次性 Rayleigh–Ritz"（`Eigen.cpp:919-930`），**同样不需要显式分解 A** ⇒ R3 的差异化收益在 XF 语境下**尚未被证明**。

#### 辅助 · R4「B 对角快速路径」（不是独立路线，是 R1/R2 的特例）

**【事实】** B 为**对角**（集中质量；`Elem/Eval.h:298` 的 fallback 路径）时：
- B **无需分解**（只需求逆对角元）⇒ R1 的 Cholesky 退化为**逐元缩放**，零分解成本；
- B-mv 退化为 O(n) ⇒ **R2 的 O(m²·nnz(B)) 塌成 O(m·n)** ⇒ R2 重新有竞争力；
- **但**：非均匀对角 B 的广义谱**没有闭式**（Laplace 特征向量不再是正弦模态）⇒ **oracle 只能靠构造性已知**（§5.1）。

### 2.4 不替负责人选：我的倾向与理由（**供裁定，非决定**）

**【推断】** 我的倾向是 **R2（广义 Lanczos）为主线 + R1（Cholesky 归约）作为"良态 B 的加速/交叉校验路径"**，理由：

1. **R2 不与 XF 的既有纪律冲突**：不引入私有分解器（`Eigen.h:17-22`）、不碰 `Sparse.h` 的分解路径 ⇒ 触及面最小。
2. **R2 天然给出"病态/奇异 B"的失败点**（`β_j² = rᵀBr`），而 R1 要靠 Cholesky 报出 ⇒ 两者互补。
3. **实测显示良态 B 下 R2 与 R1 同精度**（6.4e-15 vs 4.2e-15）⇒ 选 R2 不牺牲精度。
4. **反对纯 R2 的一条实测理由**：R2 的 B 代价是 O(m²·nnz(B))（实测 5862 ~ 8264 次 B-mv）⇒ **B 稠密且 m 大时不可接受** ⇒ 若 B 声明为稠密一致质量，R1（分解一次 B，后续 B 只在归约里出现）反而更省 ⇒ **R1/R2 的选择与"B 的稀疏结构"强相关** ⇒ 这正是 **D6 必须先裁**的原因。

**【推断】** 我**不建议**以 R3 为主线（跨头耦合最大、实测最慢、且其"内存友好"收益在 XF 现有"基 + 一次性 Ritz"架构下未被证明）。

**⚠ 以上是倾向，不是决定。** 路线选择是 **D5**，由负责人裁定；本报告只负责把代价与失败语义摆清楚。

---

## 3. 公共面提案（按 ADR-0016：新增入口一律新建头）

### 3.1 新头提案

**文件名（提案）**：`include/XF/Linalg/GenEigen.h`
**备选（待裁 D3）**：`include/XF/Linalg/EigenGen.h` / `include/XF/Linalg/Generalized.h`
**理由**：与既有 `Linalg/` 下 8 个单/双词头（`Eigen` / `Sparse` / `Iter` / `Precond` / `Oper` / `Dense` / `Ordering` / `Backend`）同风格；`Gen` 前缀能让"广义"在文件名层面可辨识（审计时一眼区分"原本就有的"与"后来补的"——这正是 ADR-0016 的原始理由：`21 篇:99-104`）。

### 3.2 导出符号提案

```
/* 类型 */
typedef struct XfGenEigen      XfGenEigen;        // 不透明句柄（同 XfEigen）
typedef enum   XfGenEigenKind  { ... };            // 新枚举（见下）
typedef struct XfGenEigenOpts  { ... };            // 版本化选项
typedef struct XfGenEigenMode  { ... };            // 单个广义特征对
typedef struct XfGenEigenReport{ ... };            // 报告

/* 入口 */
XfStatus XfGenEigen_Create (XfArena*, const XfGenEigenOpts*, XfGenEigen*);
XfStatus XfGenEigen_Solve  (XfMat a, XfMat b, const XfGenEigen*);
XfStatus XfGenEigen_AskModes  (const XfGenEigen*, const XfGenEigenMode**, int32_t*);
XfStatus XfGenEigen_AskVectors(const XfGenEigen*, const XfScalar**, const XfScalar**, int64_t*);
XfStatus XfGenEigen_AskReport (const XfGenEigen*, XfGenEigenReport*);
```

**枚举提案**：`XF_GEN_EIGEN_NONE = 0` / `XF_GEN_EIGEN_CHOL_REDUCE = 1`（R1） / `XF_GEN_EIGEN_GEN_LANCZOS = 2`（R2） / `XF_GEN_EIGEN_PROJECTED = 3`（R3）。
**纪律**：枚举值**从 1 起**（0 留 `NONE` 占位，照 `XfEigenKind` 的 `XF_EIGEN_NONE = 0` 惯例）；未实现的 kind 恒返 `XF_NOT_IMPLEMENTED`（照 `Eigen.cpp:1658-1666` 的「绝不静默退回 Lanczos」纪律）。

### 3.3 结构体布局要点

1. **`structSize` 首字段，必须 == `sizeof(...)`**（ABI 版本门）——沿用 `Sparse.h:250` / `Eigen.h:179` / `Iter.h` 的**一致惯例**。
2. **显式 `_pad0` / `_pad1` 对齐到 8 字节**（`Sparse.h:343` / `Eigen.h:189-190`）⇒ 避免隐式填充在追加字段时错位（`04 篇` G-04-6 登记的同一类坑）。
3. **`XfGenEigenOpts`** 建议字段：`structSize` / `kind` / `howMany` / `which` / `blockSize` / `reorth` / `maxIter` / `tol` / `sigmaRe` / `sigmaIm` / `reLo` / `reHi` / `imLo` / `imHi` / `bNormalize`（B-内积归一开关） / `_pad0` / `_pad1`。
   ⚠ **`normalize` 的归属是 D4**：XF 已在 `Solver/Spectral.h` 有 `XfMassNorm`（MASS/UNIT/STIFF），`Eigen.h` 的 `XfEigenOpts.normalize` 又是 G10 死选项第 4 组 ⇒ **新头不应再引入第三套归一开关**（提案里叫 `bNormalize` 且语义限定为"是否按 B-内积单位化"，与 `XfMassNorm` 的"用哪种口径"分开）。
4. **`XfGenEigenMode`**：`index` / `isComplex` / `re` / `im` / **`residRel`（广义残差 ‖Ax−λBx‖/(λ‖Bx‖)）** / **`massNorm`（vᵀBv；B-归一时恒 1）** / **`bOrthErr`（B-正交性诊断量，可选）**。
   ⚠ **`massNorm` 的口径**：`Eigen.h` 当前回显 `vᵀv`（恒 1）⇒ 广义下应回显 `vᵀBv` ⇒ 这是**语义变化**，必须在新头里写死（D7）。
5. **`XfGenEigenReport`**：`structSize` / `requested` / `converged` / `reorthCount` / `complexPairs` / `iterations` / `_pad0` / `_pad1` / `factorCalls` / `factorReuse` / `residRel` /（建议）`restarts`（块重启次数）。
   ⇒ **沿用 `Eigen.h` 的"四项指标缺一不可"纪律**并**追加 `restarts`**（T3 的实测结论：重启次数是"谱是否被静默截断"的诊断量）。
6. **状态码策略**：**优先复用** L2 段已有码 —— `XF_LINALG_SINGULAR`（B 奇异）、`XF_LINALG_ILL_COND`（B 病态/不定）、`XF_LINALG_NO_CONVERGE`（Krylov 未达容差）、`XF_LINALG_EIGEN_BASIS`（B-正交化失效）、`XF_LINALG_SHAPE`（形状/值型错配）。
   ⚠ **是否新增段内码（如"广义前提不成立"）是 D2**（新增公共码 = 新公共面 ⇒ 负责人裁定；注意 `Status.h` 的段内序号**永不复用**）。

### 3.4 版本化方式

- **沿用 XF 既有惯例**：`structSize` 首字段 + **只增不改**。追加字段只能**追加在结构体末尾**并同步提升 `sizeof` 期望值；按旧头编译的调用方会在入口处被 `XF_BAD_PARAM` **大声拒绝**（`Sparse.h:64-66` 的成例）。
- **新头冻结后**同样进入 `docs/ABI/XF_0.1.0-abi.txt` 快照 ⇒ `tools/abi.py --check` 会多出一个块（当前快照 2541 条一致）。

### 3.5 为什么不改 `Eigen.h`

1. **ADR-0016 是已裁定决策**（`21 篇:92-106`）：「新增入口一律新建头，不改已冻结头」；理由是「已冻结头的批次语义不可被后续批次污染——『本批次补了什么』必须能从目录结构一眼看出」。
2. **`Eigen.h` 是已冻结头**（rev12），其失败矩阵块已与实现**逐条对账**（rev8~rev12 的工作量）⇒ 加新 kind / 新字段会动既有矩阵块 ⇒ **破坏 ABI 快照**。
3. **【事实】`mass` 参数已被占用为「显式拒绝广义」的语义位**：`Eigen.cpp:1784-1787` 的 `XF_NOT_IMPLEMENTED` 已写进 `Eigen.h` rev9 的失败矩阵（`Eigen.h:403-406`）⇒ 若在 `Eigen.h` 里实现广义，**必须把既有承诺的 `XF_NOT_IMPLEMENTED` 拿掉** ⇒ 那是**改既有契约**（破坏性），而非"新增"。
4. **广义路径的 B 分解有独立的生命周期语义**（缓存/复用/降级/`factorCalls` 口径）⇒ 独立头可独立演进，不污染 `Eigen.h` 的"移位族"语义。
5. **工具纪律**：`tools/failmatrix.py` 按「**全文首次出现**『入口失败矩阵』字面串」锚定矩阵块（裁定 155⑨，`D-10:866-871`）⇒ **新头的变更记录里不得出现该字面串**（否则解析器锚到文件头、整段漏解析 ⇒ **假绿**）。本提案的失败矩阵块措辞统一写「失败矩阵块」。

### 3.6 若落地，`Eigen.h` 的「双层补写」清单（**执行人是负责人**）

> 队列项 `acceptCriteria` ④ 要求列出本清单。本项**不执行**（`Eigen.h` 不在我的路权内，且冻结头的补写是负责人的职责）。

| 层 | 位置 | 需补的内容 |
|---|---|---|
| 散文层 | `Eigen.h` 的 `XfEigen_Solve` `@warning`（现 `:317-321`） | 「广义问题当前未落地」⇒ 改为「**广义问题请走 `Linalg/GenEigen.h`**（若已落地）」 |
| 散文层 | `Eigen.h` 的 `XfEigen_Solve` `@note`（现 `:310-312`） | 「归一化按欧氏 2-范数」⇒ 保留（标准问题不变），但**加一句**「广义归一化口径见 `GenEigen.h`」 |
| 散文层 | `Eigen.h` 的 `XfEigenOpts.normalize` 字段注（现 `:187`） | 若 D4 裁定把归一口径交给 `Solver/Spectral.h` ⇒ 本字段的消零条件要更新（`deadopts.py` 登记行） |
| 矩阵块 | `Eigen.h` 失败矩阵块的 `XfEigen_Solve` 行（现 `:380-383`） | `XF_NOT_IMPLEMENTED` **保留**（它现在是"广义被正确路由"的信号）⇒ 只加注"含广义被路由的情形"，**不改码列** |
| 实现 | `Eigen.cpp:1784-1787` | **保持不变**（显式拒绝仍是正确行为；只加注"见 `GenEigen.h`"） |

---

## 4. 必须先裁的决策点清单

> 格式：**问题 / 两种以上读法 / 各自后果 / 我的倾向与理由**。**D1、D2、D5 是阻塞级**——不定这三条，实现无法开工。

### D1（阻塞级）· B 的支持范围到底有多宽？

- **读法 A**：**只支持 B 对称正定**（SPD）。后果：契约最窄、失败语义最干净（`XF_LINALG_SINGULAR` / `XF_LINALG_ILL_COND` 足够用）；代价是**一致质量 + 半正定** 的常见场景不被覆盖。
- **读法 B**：**支持 SPD + 半正定**（B 奇异 ⇒ 广义问题仍有无穷特征值 ⇒ 需专门语义）。后果：要定义"无穷特征值/零特征向量"如何呈现（报告里的 `massNorm` 会是 0）；XF 的 `XfMat_Factorize` 遇零主元报 `XF_LINALG_SINGULAR` ⇒ 与"半正定是合法输入"**直接冲突**。
- **读法 C**：**支持不定 B**（广义特征值可能复数）。后果：谱语义从"实对称"扩到"可能的复共轭对" ⇒ `XfGenEigenMode.isComplex` 有意义、排序规则要重定义（**谱序升序对复数无定义**）⇒ 工作量与契约复杂度显著上升。
- **倾向**：**读法 A（只支持 SPD）**，理由：① XF 的 `XfMat_Factorize` 已有 SPD 专用族 `XF_DIRECT_LDLT`（无 pivot）；② `Eigen.h` 现有谱语义建立在**实对称**上（`isComplex` 在标准路径恒 0）；③ 实测显示**病态 B 下三条路线全部不可用**（残差 0.90~17.9）⇒ 支持宽 B 的收益在数值上并不存在。**但须由负责人裁定 D1**，因为它决定契约宽度。

### D2（阻塞级）· "B 不是 SPD" 该返回哪个码？要不要新增段内码？

- **读法 A**：复用 `XF_LINALG_ILL_COND`（FATAL，段内序号 3）。后果：调用方丢弃整个 Analysis；但 `ILL_COND` 的码义是「**解已不可信**」，而"B 不正定"是**调用方输入错**（改输入即可）⇒ **惩罚与错误级别不匹配**（这正是 `D-10` 裁定 42① 的同款理由）。
- **读法 B**：复用 `XF_LINALG_SHAPE`（SERIOUS，段内序号 4，码义=形状/前提不满足）。后果：级别合适、可重试；但语义上"形状"指行列/值型，与"B 正定性"不完全重合。
- **读法 C**：**新增段内码**（如 `XF_LINALG_GEN_PREMISE`，段内序号 12/13——`Status.h` 段内序号**永不复用**，`XF_LINALG_EIGEN_BASIS` 已占 11）。后果：语义最准，但**新增公共码 = 新公共面** ⇒ 须走接口评审；且需同步登记 `Status.h` + 门禁。
- **倾向**：**读法 C**（新增专用码），理由：B 正定性是**广义路径的专属前提**，与 `ILL_COND`（结果不可信）和 `SHAPE`（形状错）都不同义；实测证明**不能指望 breakdown 自然暴露**（R2 在不定 B 下不干净地失败、残差 0.917）⇒ 必须有**专门、可判别**的码，否则调用方无法区分"B 错了"与"迭代没收敛"。**D2 是公共面裁定 ⇒ 负责人定。**

### D3 · 新头的文件名与符号前缀

- **读法 A**：`GenEigen.h` + `XfGenEigen*`。后果：文件名短、与 `Eigen.h` 视觉同族；但"Gen"缩写在审计时可能与 "General" 混淆。
- **读法 B**：`EigenGen.h` + `XfEigenGen*`。后果：同族感更强，但符号前缀 `XfEigenGen` 与既有 `XfEigen` 只差两字母 ⇒ **易误用**。
- **读法 C**：`Generalized.h` + `XfGeneralEigen*`。后果：语义最清楚，但与 `Eigen.h` 的族关系不显。
- **倾向**：**读法 A**（`GenEigen.h` / `XfGenEigen*`）—— 符号前缀与 `XfEigen` 差异最大（降低误用），文件名含 "Eigen"（保留族关系）。

### D4 · 归一化口径的归属：`normalize`（Eigen 层）· `bNormalize`（新头）· `XfMassNorm`（Spectral 层）

- **读法 A**：**新头只回显 `massNorm`（vᵀBv），口径由 `Solver/Spectral.h` 的 `XfMassNorm` 决定**。后果：分层最干净（归一是**结果层**的事）；`Eigen.h` 的 `normalize` 保持死选项，等它被 `XfMassNorm` 统一后再消零。
- **读法 B**：**新头自带 `bNormalize` 开关**。后果：调用方可在 L2 层选归一；但与 `XfMassNorm` **两处口径并存** ⇒ 同一物理量两个开关 ⇒ 风险。
- **倾向**：**读法 A**，理由：`XfMassNorm` 已存在（`Solver/Spectral.h:71-76`）且语义完整（MASS/UNIT/STIFF）；L2 只应提供**归一后的向量 + 其 B-范数**，不该决定"用哪种口径"。⚠ **D4 与 G10 死选项第 4 组的消零条件直接相关**（`deadopts.py` 登记行会随 D4 结果更新）。

### D5（阻塞级）· 路线选择：R1 / R2 / R3

- 读法与后果见 §2.3 / §2.4；**三条路线的实测对照见 §2.2**。
- **倾向**：**R2 为主线 + R1 作为良态 B 的交叉校验路径**（理由见 §2.4 四点）；**R3 不作主线**（跨头耦合最大、实测最慢、内存收益未证）。**须负责人裁定。**

### D6 · B 的稀疏结构假设：是否提供"B 对角快速路径"？

- **读法 A**：**只支持稠密 B**（一致质量）。后果：实现统一；但集中质量（对角 B）在 XF 里是**既有路径**（`Elem/Eval.h:298` 的 fallback）⇒ 不支持等于弃用一条现实路径。
- **读法 B**：**支持对角 B 的快速路径**（B-mv = O(n)，无需分解 B）。后果：多一条代码路径（但可复用 R2 的骨架，只是 B-作用换成 O(n) 缩放）；实测支撑：**B 对角时 R2 的 O(m²·nnz(B)) 塌成 O(m·n)** ⇒ R2 重新有竞争力。
- **读法 C**：**B 只能是 `XF_MAT_SYMMETRIC` 存储的任意矩阵**，对角只是其特例，不专门优化。后果：实现最简；对角 B 的 R2 代价仍是 O(m²·n)（比 O(m·n) 差 m 倍）。
- **倾向**：**读法 B**，理由：① 对角 B 在 XF 有现实来源；② 它把 D5 的选择从"路线之争"变成"按 B 的结构分流"（两条路线都需要）；③ 代价最小（B-作用换实现，不新增公共面）。

### D7 · 广义下 `massNorm` 的口径

- **读法 A**：回显 `vᵀBv`（B-归一时恒 1）⇒ 与字段名与 `Eigen.h` 的注释「质量模态范数 xᵀBx」一致（`Eigen.h:207`）。后果：语义正确、跨问题可比。
- **读法 B**：沿用现有实现口径回显 `vᵀv`（恒 1）。后果：**数值上无意义**（恒 1 ⇒ 零信息），且与字段注释矛盾。
- **倾向**：**读法 A**（`vᵀBv`）。注意：这是**新头**，不构成对 `Eigen.h` 的破坏性变更。

### D8 · `XfEigen_Solve` 的 `mass != NULL ⇒ XF_NOT_IMPLEMENTED` 是否保留为**永久契约**？

- **读法 A**：**永久保留**（`Eigen.h` 不动；广义用户直接用新头）。后果：`Eigen.h` **零改动** ⇒ ADR-0016 与 ABI 纪律最干净；代价是"同一个能力两个入口"，需在 `Eigen.h` 散文里指路（§3.6）。
- **读法 B**：**转发到新族**（`Eigen.h` 的 `mass != NULL` 分支改为调用新族）。后果：**必须改 `Eigen.h` 的失败矩阵**（拿掉既有承诺的 `XF_NOT_IMPLEMENTED`）⇒ 破坏性变更 ⇒ 须走 minor 提升 + 接口评审 ⇒ **与 ADR-0016 冲突**。
- **倾向**：**读法 A**（永久保留显式拒绝）。理由：现有行为**正确**（实测退化误差 72%~100%）⇒ 不是缺陷、是**正确的能力边界**；改它要付 ABI 代价却换不来能力。

### D9 · 非对称广义路径是否本轮纳入？

- **读法 A**：**不纳入**（本轮只做对称广义）。后果：契约宽度可控；非对称广义（QZ / 二次特征值问题）是**另一个数量级的工作量**。
- **读法 B**：纳入。后果：需要 `XF_GEN_EIGEN_QZ` 一族 + 复数谱序 + 实化逻辑（对照 `XF_LINALG_EIGEN_REALITY` 的语义）⇒ 显著扩大。
- **倾向**：**读法 A**。理由：`Eigen.h` 的**非对称路径本身都还没落地**（`XF_EIGEN_ARNOLDI` 未实现，且 `XfEigen_Solve` 有 `XF_MAT_SYMMETRIC` 硬门）⇒ 先补对称广义、再谈非对称，顺序才不跳步。

### D10 · 失败矩阵的「双层补写」由谁在何时执行？

- **读法 A**：**负责人**在新头冻结时一次性写全（散文 + 矩阵块）。后果：一次到位、无双写者冲突；符合 `Eigen.h` rev8~rev12 的做法。
- **读法 B**：**实现落地后由实现者补写**（按 ADR-0028 对账）。后果：与 `D-10` 裁定 151⑥ 的批次做法一致；但历史上多次出现"头落后于实现"（`Eigen.h` rev6/rev7 的事后补记）。
- **倾向**：**读法 A**（负责人写冻结头；实现者只交实现事实）——与"公共头冻结是负责人的职责"一致（ADR-0016）。**附带纪律**：新头变更记录**不得**出现「入口失败矩阵」字面串（裁定 155⑨ 的假绿坑）。

---

## 5. 验证方案

### 5.1 oracle ①：**构造性已知**（首选，覆盖一切 B 结构）

**做法**：选一个**确定性**构造的正交基 `U`（如 Householder 反射的固定序列、或 DCT-II 矩阵），定义

```
A = U · diag(λ_i) · Uᵀ          （λ_i 固定写死，如 λ_i = 1 + i/10）
B = U · diag(μ_i) · Uᵀ          （μ_i 固定写死；正例 μ_i > 0；反例 μ_0 < 0 或 μ_k = 0）
```

⇒ **`U` 的第 i 列就是第 i 个精确广义特征向量，广义特征值精确等于 `λ_i / μ_i`**（构造即已知，不依赖任何参考实现）。

**为什么这是首选**：
1. 它**不受探针 B 实测到的"参考谱自身失真"问题影响**（B3 的参考残差已是 2.65 ⇒ 显式形成 `C` + 稠密特征分解**不能**当 oracle）；
2. 它能**精确构造** B3/B4/B5/B6 四种情形（逐节点不同的对角 B、cond 1e8 的稠密 B、cond 1e16 的近奇异 B、含负特征值的不定 B）；
3. 它满足 XF 的对拍纪律：「**对拍基准是解析解，不是别的求解器**」（`tests/Unit/Linalg/TestEigen.cpp:11`）——构造性已知比"另一个求解器"更硬。

**代价**：需要构造 `U` 并组装稠密 `A`/`B` 的 CSR 模式（小规模，n ≤ 64）。

### 5.2 oracle ②：**解析闭式**（沿用现有测试的既有口径）

**做法**：沿用 `tests/Unit/Linalg/TestEigen.cpp:11-27` 的既有基准 —— `k×k` 二维五点 Laplacian 的闭式

```
λ_pq = 4 − 2·cos(pπ/(k+1)) − 2·cos(qπ/(k+1)),   p,q = 1..k
特征向量 = 正弦模态 v_pq(i,j) = sin(pπ(i+1)/(k+1))·sin(qπ(j+1)/(k+1))
```

**广义版**：`B = c·I` ⇒ 广义特征值 `= λ_pq / c`，**特征向量不变**（`A` 与 `cI` 可同时对角化 ⇒ 同一批正弦模态）。
⚠ 这条 oracle **只能覆盖 `B = c·I`**（非均匀对角 B 的广义谱**无闭式**）⇒ 其余 B 结构走 oracle ①。

**⚠ 重数对拍纪律**（来自 T2 实测）：对拍必须用**含重数**的谱；`λ_pq = λ_qp` 是二重根 ⇒ 逐模态夹角会误判 ⇒ 须按**子空间主角** `1 − ‖P_{E_λ}·v‖` 判（`TestEigen.cpp:24-27`、`:391-411` 的既有做法）。
**⚠ 去重纪律**（来自探针 A 实测）：`λ_pq` 与 `λ_qp` 在浮点下**相差约 1 ulp** ⇒ **精确相等去重（`std::unique`）无效** ⇒ 必须按**相对容差**去重（探针 A 一度因此把对照索引错位、报出 216.7% / 132.8% 的假数）。

### 5.3 对照组与度量

| 量 | 定义 | 口径来源 |
|---|---|---|
| **主判据**：广义残差 | `‖A x − λ B x‖₂ / (\|λ\|·‖B x‖₂)` | 与 `XfEigenMode.residRel` 的口径**对齐但不同式**（标准问题用 `‖Av−λv‖`）——新头须在头注写死 |
| **残差必须在原坐标里算** | 测试侧另建**稠密** `A`/`B` 复算 | `TestEigen.cpp:29-30` 的既有纪律：「残差用测试侧独立算的稠密矩阵复核……避免『实现自证』」 |
| **对照 ①**：标准问题路径 | 同一 `A`、同一 solver、同样 Krylov 维数，令 `mass = NULL` | 广义路径残差应与标准路径**同量级** |
| **对照 ②**：构造性 oracle | 逐阶相对误差 | §5.1 |
| **对照 ③**：B-正交性 | `xᵢᵀ B xⱼ = δᵢⱼ` | 纯结构性质（R2 路线专有） |
| **对照 ④**：质量归一 | `xᵀ B x = 1` | `Eigen.h:207` 的字段语义 |
| **对照 ⑤**：确定性 | 同输入两次运行**逐位相同** | XF 硬纪律（`Eigen.h:43-45` 的不变量）；`TestEigen.cpp` 用 `BitwiseEqual` |

### 5.4 容差（**全部带来源**）

| 容差 | 取值 | 来源 |
|---|---|---|
| 相对残差上限 | `opts.tol`，默认 **1e-10** | `Eigen.h:191` 字段注释「相对残差容差（默认 1e-10，§8.4 判据）」——**契约值** |
| 测试侧稠密残差 | **≤ 1e-10** | `TestEigen.cpp:653`、`:1008` 的既有判据⑥ ——**现有测试的实测口径** |
| 重正交后子空间正交性 | **≥ 1e-12** | `Eigen.h:44-45` 的不变量「重正交后子空间正交性 ≥ 1e-12」——**契约值** |
| 与 oracle 的相对误差 | **不凭空给数**：取「同一测试内**标准问题路径**的实测误差 × 10」。本次实测锚点：**4.624e-15**（`howMany=10`）、**≤ 6.7e-15**（`howMany=20`，含重数）⇒ 建议门槛 **1e-12**（留 ~3 个数量级余量） | **本次实测**（探针 A §①、探针 C） |
| 逐位可复现 | 位模式相同（`+0.0` 与 `−0.0` 判为**不等**） | `TestEigen.cpp:73-81` 的 `BitwiseEqual` 既有实现 |

### 5.5 反例（变异）设计 —— **确保判据有牙齿**

> 原则：**每条变异都必须能让至少一条判据变红**；只测"正例能过"是不够的（这正是 `D-10` 裁定 175③「假契约」的教训）。

| # | 变异 | 期望后果 | 能抓住谁的缺陷 |
|---|---|---|---|
| **M1** | `B = c·I`（c ≠ 1，如 c = 2） | 广义特征值应**精确等于** `λ_pq / c`；若实现忽略 B ⇒ 相对误差 **恰为 100.0%**（**实测**，每一阶；标准解已收敛 `residRel ≤ 4.68e-15`） | "静默退化成标准问题" |
| **M2** | `B` = **逐节点不同**的对角阵 | 广义谱**无闭式** ⇒ 必须用 oracle ①；若实现偷偷按 B 的对角缩放但忽略其余部分 ⇒ 残差显著上升 | "只做了一半"（用了 B 的对角却没处理非对角） |
| **M3** | `B` 的内容对称，但**声明**为 `XF_MAT_GENERAL` | 命中对称性声明门。**实测参照**：`XfMat_Factorize(B, LDLT)` 在 GENERAL 声明下返 `XF_LINALG_ILL_COND`（`0x00020003`）⇒ 新入口的校验应与之一致或更早 | "声明违约未被发现" |
| **M4** | `B` 的某个对角元置 0（**B 奇异**） | 必须返回**明确的**失败码（`XF_LINALG_SINGULAR` 或 D2 的新码）⇒ **不得**返回 `XF_OK` + 垃圾谱 | "静默给出无穷特征值" |
| **M5** | `B` 含**负**特征值（**B 不定**） | 必须**明确失败**。⚠ **实测警告**：R2 在此情形下**不干净地失败**（残差 0.917、**不报任何错**）⇒ 判据必须能抓住"不干净地失败"（残差判据即可抓住） | "B 不定被当成 SPD" |
| **M6** | `B` 病态（cond ≈ 1e8） | 实测三条路线残差 0.90~17.9 ⇒ **必须主动拒绝**（报病态码），而不是"跑完再说" | "病态 B 被硬算" |
| **M7** | `opts.normalize = 1`（或新头的 `bNormalize = 1`） | 检查归一化是否**真的**切到 B-内积（当前 `Eigen.h` 的 `normalize` 是**死选项** ⇒ 实测恒为欧氏 2-范数） | "死选项被当成已实现" |
| **M8** | 同一输入跑**两次**，逐位比较 | 必须逐位相同。⚠ 若实现用 RNG 初值 ⇒ 两次结果不同 ⇒ 红 | "RNG 破坏确定性" |
| **M9** | `howMany` 取小值（如 3） | 须复现 T1 的语义：`Solve` 返 `XF_LINALG_NO_CONVERGE`，`AskModes` 的 `count` **可能含未收敛项** ⇒ 判据应检查 `report.converged` 与每个 mode 的 `residRel`，**不能**只查 `count` | "把未收敛项当结果用" |
| **M10** | `B` 的阶数 ≠ `A` 的阶数 | 必须报形状错（`XF_LINALG_SHAPE`） | "形状错配未拦" |

---

## 6. 与既有族的边界与分工（避免重复实现）

| 既有族 | 它负责什么 | 广义特征值**不**该做什么 | 分工结论 |
|---|---|---|---|
| **`Linalg/Sparse.h`**（`XfMat_Factorize` / `XfMat_Solve`） | 稀疏直解（`XF_DIRECT_LU` / `XF_DIRECT_LDLT`）、分解缓存、降级 | **不新增稀疏分解器**；R1 需要时**复用** `XfMat_Factorize`（实测可吃对称 B） | 广义路径**只消费** `Sparse.h`；分解器归 Sparse 层（与 `Eigen.h:17-22` 的「移位求逆不得有私有分解器」同款纪律） |
| **`Linalg/Iter.h`**（`XfIter_Solve`） | Krylov **线性**求解（0.1.0 = PCG，**SPD 专用**） | **不重复实现 Krylov 线性求解器**；若 R3 的移位求逆需要线性求解 ⇒ PCG **不可用**（移位后 `A−σI` 一般不定，`Iter.h:155-161` 同款理由） | 特征值层**组装**特征对；线性层**解方程组**。⚠ 若要用 GMRES/BiCGStab 支撑移位求逆，那属于 `Iter.h` 的族扩展，**不是本项范围** |
| **`Linalg/Precond.h`**（`XfPrecondKind`） | 预条件器（算子级，改变**收敛率**） | **不新增预条件族**；**不把 B-正交化塞进预条件器**（B-正交化改的是**内积空间**，不是算子） | 广义路径**只消费** `Precond.h`；⚠ `Precond.h:186` 已规定对称问题的合法族 = `NONE`/`JACOBI`/`IC`/`SA_AMG` ⇒ 广义路径的预条件通道直接沿用这四族 |
| **`Solver/Spectral.h`**（`XfMassNorm`） | 振型归一口径（MASS/UNIT/STIFF） | **不重复定义**归一口径 | 归一口径归 Spectral 层；L2 只回显 `massNorm`（D4/D7） |
| **`Elem/Eval.h`**（质量矩阵派发） | 一致质量 / 集中质量 | —— | 决定 **B 的结构多样性**（D6 的来源） |
| **`Linalg/Eigen.h`**（本项的邻居） | 对称·标准问题特征求解 + 移位**族**入口 | **不改它**（§3.5 五条理由） | 并列的两族；`Eigen.h` 保持"广义被正确路由"的显式拒绝（D8 倾向读法 A） |

**【推断】** 分工的一句话版本：**`Sparse.h` 管分解、`Iter.h` 管线性求解、`Precond.h` 管预条件、`Eigen.h` 管标准问题特征值、新头管广义问题特征值、`Solver/Spectral.h` 管归一口径**——六者无一重复。

---

## 7. 我读过的文件（**含路权外披露**）

### 7.1 队列 `readScope` 之内（5 个）

| 文件 | 读法 |
|---|---|
| `include/XF/Linalg/Eigen.h` | 全文（rev12；末行 `#endif /* XF_LINALG_EIGEN_H */`；`wc -l` 报 416 ＝ 末行无换行符） |
| `src/Linalg/Eigen/Eigen.cpp` | 重点段：`697-1067`（`SolveLanczos` / `FinalizeRitz` / 选谱与残差）、`1208-1229`（`SolveBlockLanczos` 的 `mCap`）、`1640-1880`（`Create` / `BuildShifted` / `AttachFactor` / `Solve` / `Ask*`） |
| `include/XF/Linalg/Sparse.h` | 全文（517 行，rev11） |
| `src/Linalg/Solve/Solve.cpp` | 关键词扫描（`XF_DIRECT_LDLT` / `XF_DIRECT_LU` / `XF_NOT_IMPLEMENTED` / 排序选择）+ 头部设计说明 |
| `docs/DEFECTS/D-10-dense-rulings.md` | 裁定 154 / 43（两份）/ 44 / 45 / 57 / 61 / 63 的相关段 |

### 7.2 路权外（**披露**）—— 读了但**未改**，用于划清边界与取口径

| 文件 | 读它干什么 |
|---|---|
| `include/XF/Linalg/Iter.h` | §6 的边界划分；PCG 的 SPD 前提与 ILU 不兼容说明 |
| `include/XF/Linalg/Precond.h` | §6 的边界划分；`XfPrecondKind` 十族与"对称问题的合法族" |
| `include/XF/Linalg/Oper.h` / `Ordering.h` / `Dense.h` / `Backend.h` | 仅目录级确认（`Dense.h` 是 ADR-0016"新建头"的成例；`Backend.h` 的降级策略语义） |
| `include/XF/Core/Status.h` | 状态码全名与段内序号（写失败矩阵块必备） |
| `include/XF/Core/Mem.h` | `XfArena_*` API |
| `include/XF/Core/Entity.h` | `XfMat` 句柄类型归属 |
| `include/XF/Solver/Spectral.h` | `XfMassNorm` 的归属（归一口径已有归属） |
| `include/XF/Elem/Eval.h` | 质量矩阵 = 一致质量 / 集中质量（决定 B 的结构多样性） |
| `include/XF/Backend.h` | 同上 |
| `src/Linalg/Eigen/Eigen.cpp` 之外的 `src/Linalg/*` | 仅目录级：`Iter.cpp` / `Precond.cpp` / `Csr.cpp` / `Solve.cpp` 的符号名与规模（**未逐行读**） |
| `tests/Unit/Linalg/TestEigen.cpp` | **oracle 口径与既有判据的来源**（解析闭式、重数的主角判据、独立稠密残差、逐位比较、`EigenSlot` 指针槽形态） |
| `tests/Unit/Linalg/TestEigenShift.cpp` / `TestEigenBlock.cpp` | 仅目录级确认（未读内容） |
| `txt/XF/21_架构决策记录.md` | **ADR-0016 原文**（`:92-106`） |
| `txt/XF/04_线性代数与稀疏求解设计.md` | G-04-5 ~ G-04-11 缺口表（含 G-04-8 的广义未落地登记） |
| `docs/BACKLOG/queue.json` | **本项**（`EIGEN-GENERAL`，items[87]）与 `G14-EIGEN-MASS-NOTE`（items[83]） |
| `docs/DEFECTS/evidence/{dense_contract_research,convergence_rule_gaps,deadopts_selftest}.md` | **同族证据件的格式与口径**（含"只读依据 / 未改任何公共头"抬头惯例） |
| `docs/ABI/XF_0.1.0-abi.txt` | 仅核对条目数（2541） |

### 7.3 我**写**了什么（全部在 `build/` 下，`.gitignore:4` 已排除，不进版本库）

| 文件 | 用途 |
|---|---|
| `build/_probe_queue.py` | 提取队列项 `EIGEN-GENERAL` |
| `build/_eg_probe_api.cpp` / `.sh` | **探针 A**：链接真实库 `libxf_linalg.a`，取证广义路径现状 / `XfMat_Factorize` 对 B 的能力 / 静默退化误差 |
| `build/_eg_probe_std.cpp` / `.sh` | **探针 C**：标准路径跨 `howMany` 档位的一致性诊断（T1/T2 的证据） |
| `build/_eg_routes.cpp` / `.sh` | **探针 B**：三条路线的独立稠密数值对比（§2.2 的全部数字） |

> ⚠ 探针 B 曾在开发中暴露**三个我自己的实现 bug**（三角求解方向、Ritz 投影的指标角色互换、只用一遍重正交）——已逐个修正并复算；**报告里的数字全部来自修正后的最后一次运行**（§8 给出复现命令）。

---

## 8. 复现命令

```bash
# 环境：WSL Ubuntu-26.04；仓库根 /mnt/e/MiniMax/XF；Python3 只在 WSL 侧可用
cd /mnt/e/MiniMax/XF

# ① 队列项取证
python3 build/_probe_queue.py

# ② 探针 A：广义路径现状（链接真实库 build/dev/src/libxf_linalg.a）
bash build/_eg_probe_api.sh

# ③ 探针 C：标准路径跨 howMany 一致性（T1/T2）
bash build/_eg_probe_std.sh

# ④ 探针 B：三路线稠密数值对比（§2.2）
bash build/_eg_routes.sh

# ⑤ 队列验收命令（本项未改任何源文件 ⇒ 应与基线一致）
python3 tools/deadopts.py --root .     # ⇒ 违规 0 处；已登记 10 处
python3 tools/abi.py --check --root .  # ⇒ 快照一致（版本 0.1.0，2541 条）
```

**本次实测输出摘要**（完整输出见各探针）：

- ②：`XfEigen_Solve(a, b, e)` → `0x00000005`（`XF_NOT_IMPLEMENTED`）；`XfEigen_Solve(a, NULL, e)` → `XF_OK`，`converged=10/10`，`residRel=7.486e-12`，前 2 阶对解析闭式 `relerr ≤ 4.624e-15`；`Factorize(B=2·I, LDLT)` → `XF_OK`（`factorNums=36`），同矩阵声明为 `XF_MAT_GENERAL` → `0x00020003`（`XF_LINALG_ILL_COND`）；静默退化误差**每一阶恰为 100.0%**。
- ③：`howMany` = 3/4/5/6 ⇒ `0x00020002`（`XF_LINALG_NO_CONVERGE`）、`converged=0/N`、但 `count=N`；`howMany` = 10/20 ⇒ `XF_OK`，最差残差 7.49e-12 / 4.71e-16。
- ④：良态 B 下 R1/R2/R3 的广义残差 8.13e-15 / 1.28e-14 / 8.65e-13，与 oracle 前 5 阶相对误差 4.2e-15 / 6.4e-15 / 8.2e-15；B 不定时 R1 明确失败、R2 **不干净地失败**（残差 0.917）；B 病态（cond 1e8）时三条残差 17.86 / 0.903 / 0.991；**参考谱自身**在 cond(B) ≳ 4 时失真（B3 残差 2.65、B4 残差 0.999）。

---

## 9. 交回时给负责人的三句话

1. **现状一句话**：广义路径是**显式拒绝**（`XfEigen_Solve` 对 `mass != NULL` 返 `XF_NOT_IMPLEMENTED`，`Eigen.cpp:1784-1787`；探针实测 `0x00000005`），不是静默退化——而静默退化会把**每个**广义特征值放大 2 倍（实测相对误差**恰为 100.0%**），**现有行为正确、不该改**（D8 倾向保留）。
2. **路线**：良态 B 下三条路线**精度等价**（残差 1e-14 量级），分野在**代价**（R2 的 B-作用是 O(m²)，实测 5862~8264 次 vs R1 的 36）与**失败语义**（B 不定时 R1 干净失败、R2 **不干净地失败**）⇒ **选路线的真正前提是"B 的结构"（D6）**，不是精度。
3. **阻塞**：**D1（B 的支持范围）· D2（B 非 SPD 的状态码）· D5（路线）** 三条不裁，实现无法开工；其余 7 条可并行推进。
