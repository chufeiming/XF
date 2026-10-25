# 证据件 —— FLOPs 模型**定版** + 基线重采

**队列项**：`BENCH-FLOPS-MODEL-FINALIZE`（`docs/BACKLOG/queue.json`）
**日期**：2026-10-24 · **执行**：组员（隔离副本 `/tmp/xf-flops/wt`）
**内核提交（实测）**：`cfb82eb16f26ee4e77432e931db9197419492b4c`

## 0. 结论（一句话）

模型 `docs/BENCH/flops-model.txt` 由 `model.status = draft` **定版**为 `finalized`，
`model.version` **1.0.0 → 1.1.0**，`model.kernel_commit` 更新为采基线时的实测提交
`cfb82eb16f26ee4e77432e931db9197419492b4c` —— **三者同批**；定版前在当前 HEAD 上**逐条静态复算**了全部算子公式，
**发现并改正 4 处与源码不符的公式**（F1–F4，§2.4）；随后按 `17 篇 §4.6`「改模型即基线作废重采」
**重采**了 `docs/BENCH/current-bench.txt`（旧基线缺 6 个负载档字段 ⇒ `--check` 对它 rc=1 判「格式过旧」）。

## 1. 交付物与身份

| 交付物 | 路径 | sha256 | 状态 |
|---|---|---|---|
| 模型（定版） | `docs/BENCH/flops-model.txt` | `faff81c665b2f8c54f52b2b1e519bf0b5ffcaa2c98031172ae1618bdc9aa7832` | `model.status = finalized` · `model.version = 1.1.0` · `model.verification = rederived-vs-source-head` |
| 基线（重采） | `docs/BENCH/current-bench.txt` | `a223c06bc51c7f8de783dfe714249823e62ccb981ee9ecf319e46dc0f52b3ef8` | 由 `tools/benchgate.py --accept --tier all` 生成（**禁手改**） |
| 本证据件 | `docs/DEFECTS/evidence/flops_model_finalize.md` | — | 落盘 |

⚠ **本项只出补丁，不提交**（基线是受管资产 ⇒ 提交由负责人统一做）。

## 2. 判据①：定版前**逐条复算**（模型每条公式 ↔ 当前 HEAD 的内核循环）

### 2.1 ⚠ 量具自检（先怀疑量具，再怀疑被测物）

第一版复算脚本用 `str.splitlines()` 取行号 ⇒ **报出 `src/Linalg/Ordering/Ordering.cpp:2261` 是空行**，
而 `grep -n` 说该行是 `XfOrder_EstimateFill(...)` ⇒ **两个量具矛盾** ⇒ 先查量具：

- 根因：`src/Linalg/Ordering/Ordering.cpp` 第 269 行含**一个竖直制表符 `0x0B`**
  （原文 `/// Arena 的类型化零初始化分配（XfArena_Calloc 同样是 <0x0B>oid** 形参）` ——
  `void**` 的首字母 `v` 被替换成了 `0x0B`）。
- `str.splitlines()` **把 `0x0B` 当行分隔符**，`grep` / 编辑器**不当** ⇒ ⇒ 用
  `splitlines()` 编号的文件（`Ordering.cpp`）**行号全部偏移 1** ⇒ ⇒ 复算脚本改用
  **grep 等价编号**（按 `b"\n"` 切、去掉尾部空元素）后重取，结论翻转：**锚点是对的，量具是错的**。
- ⇒ **该 `0x0B` 本身是一个真实缺陷**（源码里的隐形控制字符 ⇒ 一切按行号引用该文件的文档
  在不同工具下会指向不同行）⇒ ⇒ 本项**不修**（`src/Linalg/Ordering/Ordering.cpp` 不在本项写面）
  ⇒ ⇒ **登记为待负责人另立批的缺陷**（§10）。

⇒ ★ **复算命令**（量具自检，可复现）：

```bash
python3 - <<'PY'
import pathlib
for p in sorted(pathlib.Path("src").rglob("*.cpp")):
    raw = p.read_bytes().decode("utf-8", "replace")
    bad = sorted({c for c in raw.encode() if c < 32 and c not in (10, 13, 9)})
    if bad: print(p, [hex(c) for c in bad])
PY
```

### 2.2 锚点普查：184 个 `文件:行` 锚点**逐个现取**，未命中 0 个

- 方法：从模型文件里抽**全部** `文件:行` 锚点（含「裸 `:NNN`」续引，按**文档顺序**回溯到最近的
  路径提及来解析）⇒ 在**当前 HEAD** 的工作树上逐个 dump 该行及其上下文 ⇒ 人工逐条核对。
- ★ **行号一律现取**（不沿用旧证据的行号）⇒ 结论：**当前 HEAD 上 184 个锚点全部命中且指向本模型
  声称的那一行** ⇒ ⇒ **无需改动任何 `文件:行` 引用**（★ 本次定版新引入的锚点也逐个现取并命中）。
- ⇒ **复算命令**：`python3 tools/../<本项脚本>` 口径见 §8 ①。

### 2.3 公式逐条复算（覆盖清单 21 条算子/家族）

每条公式按 §1 口径（MUL=1 · ADD=1 · FMA=2 · DIV=1 · SQRT=1 · CMP=0 · MOV=0）
从当前 HEAD 的内核循环**重新数一遍**。逐条结论与证据行：

| 模型节 | 公式 | 复算结论 | 证据（当前 HEAD 行号） |
|---|---|---|---|
| §2.A1 | `2·nnz + n·s(β)` | ✅ 一致 | `src/Linalg/Sparse/Csr.cpp:888`（2/项）· `:890`（`β=0`→1 · 否则 3） |
| §2.A2 | `2·nnz_exp + n·s(β)` | ✅ 一致 | `Csr.cpp:351`（下三角+对角 2/项）· `:357`（镜像严格上三角 2/项）· `:360`（缩放）· `:110`（对称只存一半） |
| §2.A3/A4 | `2·nnz_exp + n·s(β)` | ✅ 一致 | `Csr.cpp:930`·`:933`（一般转置）· `:381`·`:387`·`:390`（补全转置 ⇒ 与 A2 逐位相同） |
| §2.A5 | 转发 ⇒ 同 Raw 级；块乘 `b ×` | ✅ 一致 | `src/Linalg/Oper/Oper.cpp:481`·`:503`·`:514`·`:547`·`:561`（`SpMVBlock` 逐列调 `XfMat_SpMV`） |
| §2.B | axpy `2n` · scal `n` · dot `2n` · `Norm2` `2n+1` | ✅ 一致 | `Csr.cpp:1015`·`:1030`·`:1048` · `src/Linalg/Iter/Iter.cpp:118` + `IterKrylov.cpp:108`（点积 + `sqrt`） |
| §2.C1 PCG | 每轮 `2·nnz_exp + 13n + 3` | ✅ 一致 | `Iter.cpp:547`（SpMV）·`:555`·`:612`（点积 2n 各）·`:565`·`:622`（两次标量除法）·`:570`·`:571`·`:628`（axpy 2n 各）·`:573`（范数 2n+1） |
| §2.C1 PCG | 初始段 `2·nnz_exp + 9n + 2`；真残差 `2·nnz_exp + 5n + 1` | ✅ 一致 | `Iter.cpp:490`·`:497`·`:502`·`:504`·`:525`·`:530`（初始段）· `:582`·`:587`（**axpy** ⇒ 5n）· `:589` |
| §2.C2 GMRES | 每步 `2·nnz_exp + (4k+10)n + 6k + 9 + flops_prec` | ✅ 一致 | `IterKrylov.cpp:383`·`:389`·`:397`·`:404`·`:412`·`:415`·`:425-432`·`:435`·`:444`·`:445`·`:448`·`:449`·`:453`·`:459-461` |
| §2.C2 GMRES | 回代 `kStop(kStop+1)+(kStop+1)` · `x` 更新 `2n(kStop+1)` | ✅ 一致 | `IterKrylov.cpp:474-486`·`:489-494` |
| §2.C2 GMRES | 收尾真残差 `2·nnz_exp + 5n + 1` | ❌ **F1** ⇒ 改 `4n + 1` | `IterKrylov.cpp:497` → 共用 `TrueResidual` `:257-275` |
| §2.C3 BiCGSTAB | 每轮 `4·nnz_exp + 28n + 8`（`iter=1` ⇒ `+5`） | ✅ 一致 | `IterKrylov.cpp:604`·`:628`·`:635`·`:643`·`:652`·`:662`·`:667-669`·`:703`·`:712`·`:723`·`:730`·`:739-742`·`:745`·`:617`·`:621` |
| §2.C3 BiCGSTAB | 提前收敛分支单轮 `4·nnz_exp + 23n + 7` | ❌ **F3** ⇒ 改 `21n + 7` | `IterKrylov.cpp:680-696`（+ 跳过的 `:745`） |
| §2.C3 BiCGSTAB | 初始段 `2·nnz_exp + 6n + 2` | ✅ 一致 | `IterKrylov.cpp:578`·`:586` |
| §2.C3 BiCGSTAB | 周期性真残差 `2·nnz_exp + 5n + 1` | ❌ **F2** ⇒ 改 `4n + 1` | `IterKrylov.cpp:768-769` → 共用 `TrueResidual` `:257-275` |
| §2.D1 Jacobi | `n` | ✅ 一致 | `src/Linalg/Precond/Precond.cpp:4360` |
| §2.D2 IC 施加 | `4·nnzL_s + n` | ✅ 一致 | `Precond.cpp:1065`（前代 2/项）· `:1073`（对角除法）· `:1082`（回代散射 2/项） |
| §2.D3 ILU 施加 | `2·nnzL_s + 2·nnzU + n` | ✅ 一致 | `Precond.cpp:1037`·`:1044`·`:1050` |
| §2.D4 AMG | `S_L = 4·nnz_L + 4·n_L`（对称层） | ✅ 一致 | `Precond.cpp:2903`·`:2904`·`:2906` / `:2922`·`:2923`·`:2925`（前后平滑逐字同构）· `:2784`·`:2787`·`:2794`·`:2797`（SGS 扫掠） |
| §2.D4 AMG | `R_L + 4·P_L`；`flops_amg_cycle(L)` 递推 | ✅ 一致 | `Precond.cpp:2914`（残差 SpMV）· `:2868`（限制 2/项）· `:2876`（延拓 2/项）· `:2910-2916`（粗层校正 ×cyc） |
| §2.D4 AMG | 最粗层直解 `2·m²` | ✅ 一致 | `Precond.cpp:2810`·`:2812`·`:2817`·`:2819`（前代 + 回代 ⇒ `2m(m−1)+2m = 2m²`） |
| §2.D5 IC 构造 | `4·nnzL_s + 3·T + n` | ✅ 一致 | `Precond.cpp:992`（1 DIV）· `:996`（2 MUL + 1 ADD）· `:987`（**仅幸存三元组** ⇒ 3·T）· `:1013`（1/行）· `:984-986`（`continue` 过滤器 ⇒ 只做比较） |
| §2.D6 ILU 构造 | `nnzL_s + 2·U_count` | ✅ 一致 | `Precond.cpp:585`（1 DIV）· `:604`·`:613`（2/更新位置） |
| §2.E1 | 符号阶段 0 flops | ✅ 一致 | `src/Linalg/Solve/Solve.cpp:1059` |
| §2.E2 LDLT 数值 | `Σ_k[4·m_k + 3·m_k(m_k−1)/2]` | ✅ 一致 | `Solve.cpp:404`（1 DIV/项）· `:430`（3/项）· `:448`（3/对） |
| §2.E3 LU 数值 | `Σ_k[m_k + 2·m_k·u_k]` | ✅ 一致 | `Solve.cpp:404`·`:475` |
| §2.E4 三角求解 | LDLT `4·nnzL_s + n`；LU `2·nnzL_s + 2·nnzU + n` | ✅ 一致 | `Solve.cpp:1211`·`:1217`·`:1223`（LDLT）· `:1232`·`:1234`（LU） |
| §2.E5 / F / G | 0 flops | ✅ 一致 | `Solve.cpp:802`·`:865`·`:896` · `src/Linalg/Ordering/Ordering.cpp` · `tools/bench/BenchMain.cpp:366-377` |
| §3.4 | AMG 粗层 Cholesky 构造 `(m−1)·m·(m+1)/3 + 2m` | ❌ **F4** ⇒ 改 `+ m·(m+1)/2` | `Precond.cpp:2742`·`:2757`（更新项）· `:2763`（非对角除法）· `:2761`（对角 `sqrt`） |

### 2.4 ★ 复算发现的 **4 处**订正（F1–F4）

| # | 位置 | 改前 | 改后 | 根因（当前 HEAD 证据） |
|---|---|---|---|---|
| **F1** | §2.C2 GMRES 收尾真残差 | `2·nnz_exp + 5n + 1` | **`2·nnz_exp + 4n + 1`** | 共用 `TrueResidual`（`src/Linalg/Iter/IterKrylov.cpp:257-275`）里 `r[i] = s.b[i] - ax[i]` 是 **1 次 SUB/元素**（**不是** axpy 的 2）⇒ `n` 系数 = 1(SpMV) + 1(减) + 2(范数) = **4** |
| **F2** | §2.C3 BiCGSTAB 周期性真残差 | `2·nnz_exp + 5n + 1` | **`2·nnz_exp + 4n + 1`** | 同上（同一个共用 `TrueResidual`） |
| **F3** | §2.C3 BiCGSTAB 提前收敛分支单轮 | `4·nnz_exp + 23n + 7` | **`4·nnz_exp + 21n + 7`**（`iter=1` ⇒ `21n + 4`） | 该分支**还跳过** `‖r‖₂`（`IterKrylov.cpp:745`，`2n+1`）⇒ 「标准路径 − 跳过项 + 新增项」得 `21n + 7`（`23n` 漏算了这一项跳过） |
| **F4** | §3.4 AMG 粗层 Cholesky 构造 | `(m−1)·m·(m+1)/3 + 2m` | **`(m−1)·m·(m+1)/3 + m·(m+1)/2`** | 非对角元 `chol[i][j] = s / chol[j][j]`（`Precond.cpp:2765`）共 `m(m−1)/2` 次**除法**，对角另有 `m` 次 `sqrt`（`:2763`）⇒ 尾项 = `m(m−1)/2 + m = m(m+1)/2`（**不是** `2m`） |

⇒ ⚠ **这 4 处不是「模型不变」**：它们改的是**公式本身** ⇒ ⇒ 必须递增 `model.version`
⇒ ⇒ 本次定版从 **1.0.0 递增到 1.1.0**（**定版本身即一次版本递增**）。
⚠ 本模型**从未**以 `finalized` 身份产出过读数 ⇒ ⇒ **无历史读数被作废**；
本次重采产出的**第一份**基线即绑定 `model.version = 1.1.0`。

## 3. 判据②⑦：版本字段**三者同批**更新

| 字段 | 改前 | 改后 | 载体 |
|---|---|---|---|
| `model.status` | `draft` | **`finalized`** | 模型文件头 |
| `model.version` | `1.0.0` | **`1.1.0`** | 模型文件头 |
| `model.kernel_commit` | `181bc9796a8decf12c23d09299381b8f27fb6807` | **`cfb82eb16f26ee4e77432e931db9197419492b4c`** | 模型文件头 |
| `model.verification` | `derived-from-source` | **`rederived-vs-source-head`** | 模型文件头 |

⇒ ★ **三者同批**（同一个补丁、同一次落盘）⇒ ⇒ 读数与模型版本对得上。
⇒ ⚠ `model.status = finalized` 的**确切含义**：公式已在 `model.kernel_commit` 上**逐条静态复算**通过
⇒ **不等于**「已在运行时插桩实测」⇒ ⇒ 不得据此宣称任何运行时精度（模型文件头已写明）。

## 4. 判据③④⑤：基线重采 + FLOPs 与填充量并列 + 环境指纹四元组

### 4.1 ★ 重采命令（**唯一生成者**：`tools/benchgate.py --accept`，`17 篇 §5.3`）

```bash
# 隔离副本（本次执行环境）
cd /tmp/xf-flops/wt
cmake --preset release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/release --target xf_bench -j "$(nproc)"
# —— 先落最小可用版本（ci 档）——
python3 tools/benchgate.py --accept --root . --build-dir build/release \
    --tier ci --baseline /tmp/xf-flops/bench-ci.txt
# —— 再重采正式基线（全档，canonical 路径）——
python3 tools/benchgate.py --accept --root . --build-dir build/release --tier all
```

⚠ **构型**：**release**（`-O3` + LTO）⇒ ⇒ 独立构建目录 `build/release`（在**隔离 worktree 内**
⇒ ⇒ 不是共享的 `build/release`）⇒ ⇒ **dev/debug 的耗时不是性能数据**（`17 篇 §1`）。
⚠ **受限采集不写标准基线**（`--accept --suites` 对 canonical 路径被工具拒绝）⇒ ⇒ ci 档写到了
**非 canonical** 路径 `/tmp/xf-flops/bench-ci.txt`（9 套件，rc=0）。
⇒ **正式基线只由 `--tier all` 生成**（14 套件）。

### 4.2 ★ 重采前**备份**（受管资产）

| 文件 | sha256 |
|---|---|
| 旧基线（重采前，`HEAD` 版本） | `0dd2076f4acd3bb69e3f56f0711f901798c0686c703f35ccd33e6f4408fa31e4` |
| 旧基线（备份副本） | `0dd2076f4acd3bb69e3f56f0711f901798c0686c703f35ccd33e6f4408fa31e4` |

⇒ ★ **旧基线确实已作废**，两个独立理由：
① **缺 6 个负载档字段**（`env.load_class` / `env.load_class_set` / `env.load_u_min` /
`env.load_u_max` / `env.load_ncpu` / `env.load_avg_post`）⇒ ⇒ `--check` / `--fingerprint`
对它 **rc=1 判「格式过旧」** ⇒ ⇒ **必须重采**才能用；
② `env.flags` 已变（旧基线无 `-DXF_CMAKE_VERSION_*` 三项）⇒ ⇒ 环境指纹已变。
⇒ **复算命令**：`python3 tools/benchgate.py --check --root . --build-dir build/release --tier ci`
（对旧基线 ⇒ rc=1，stdout 打印「格式过旧」）。

### 4.3 新基线的**实测读数**（`14` 套件）

| 套件 | `best_ms` | `median_ms` | `cold_ms` | `stddev_pct` | `samples` | `n` | `iters` | `factor_nums` | `factor_bytes` |
|---|---|---|---|---|---|---|---|---|---|
| `linalg/model/lap3d/k20` | 0.2418 | 0.2562 | 1.1676 | 4.555 | 30 | 8000 | — | — | — |
| `linalg/model/lap3d/k50` | 8.4439 | 9.9325 | 20.7899 | 14.447 | 30 | 125000 | — | — | — |
| `linalg/model/cd3d/k20` | 1.3141 | 1.3905 | 2.3405 | 6.953 | 30 | 8000 | — | — | — |
| `linalg/iter/lap3d/ic/k20` | 11.8580 | 12.5859 | 13.2385 | 4.980 | 30 | 8000 | 24 | — | — |
| `linalg/iter/lap3d/ic/k50` | 569.5460 | 675.5246 | 532.2910 | 11.816 | 10 | 125000 | 55 | — | — |
| `linalg/iter/lap3d/sa_amg/k20` | 62.8590 | 66.4739 | 64.8559 | 3.748 | 30 | 8000 | 21 | — | — |
| `linalg/iter/cd3d/ilu0/k20` | 10.6920 | 12.3024 | 11.2220 | 10.899 | 30 | 8000 | 15 | — | — |
| `linalg/direct/lap3d/k10` | 311.6643 | 327.3274 | 339.8247 | 2.608 | 10 | 1000 | — | 34570 | 430848 |
| `linalg/compare/lap3d/ic/k12` | 1245.5535 | 1266.5567 | 1252.9500 | 1.806 | 5 | 1728 | 24 | 79517 | 981860 |
| `linalg/model/lap3d/k100` | 140.3404 | 166.5790 | 187.9057 | 18.863 | 10 | 1000000 | — | — | — |
| `linalg/iter/lap3d/ic/k100` | 14989.1906 | 15186.1807 | 14151.8500 | 8.320 | 3 | 1000000 | 98 | — | — |
| `linalg/iter/lap3d/sa_amg/k100` | 40898.2736 | 41514.0560 | 44109.5686 | 11.860 | 3 | 1000000 | 61 | — | — |
| `linalg/direct/lap3d/k20` | 93883.3202 | 94213.7700 | 97911.1639 | 0.278 | 3 | 8000 | — | 975669 | 11836036 |
| `linalg/compare/lap3d/ic/k20` | 106150.4096 | 112929.6416 | 96740.4209 | 5.643 | 3 | 8000 | 36 | 975669 | 11836036 |

⇒ 复算命令：`python3 tools/benchgate.py --check --root . --build-dir build/release --tier all`
（比对域指纹见 §4.6）。

### 4.4 环境指纹四元组（判据⑤：核数 / 负载档 / 提交号 / 模型版本）

| 元组项 | 取值 | 载体 |
|---|---|---|
| 核数 | `36 logical / 36 physical` | 基线 `env.cores` |
| 负载档 | `env.load_class = 2` · `env.load_class_set = 0-2` · `u ∈ [0.758333, 2.521944]` · `env.load_ncpu = 36` · `env.load_avg = 51.08` → `env.load_avg_post = 90.79` | 基线 `env.load_*`（6 个字段**齐全**） |
| 提交号 | `cfb82eb16f26ee4e77432e931db9197419492b4c` | 基线 `env.commit` ≡ 模型 `model.kernel_commit`（**同值** ⇒ 同批） |
| 模型版本 | `model.version = 1.1.0`（`model.status = finalized`） | 模型文件（⚠ **基线文件里没有这一列** ⇒ §4.5） |

⇒ **负载档口径（可复算）**：`u = /proc/loadavg` 的 **1 分钟 loadavg ÷ 逻辑核数**；档号 = `floor(u)`
（`u = 1` 为满核锚）⇒ ⇒ 本次： `51.08` → `90.79`，
`ncpu = 36` ⇒ `u ∈ [0.758333, 2.521944]`
⇒ 档 **2**。
⇒ ⚠ `env.dirty_measured = clean` ⇒ ⇒ **被测源（`src/` `include/`）未被改动**
⇒ ⇒ 读数对应的内核**就是** `cfb82eb16f26ee4e77432e931db9197419492b4c` ⇒ ⇒ 与 `model.kernel_commit` 一致。

### 4.5 ⚠ 偏差登记（诚实披露）：基线文件**没有**「模型版本」列

- 模型 §7.1 建议在基线里加 `meta.flops_model_version` / `meta.flops_model_sha256` /
  `meta.flops_model_file`，**并**建议在 `tools/benchgate.py` 的 `FINGERPRINT_META_KEYS` 里登记。
- ⚠ **实测：`tools/benchgate.py` 全文对 `flops` / `model_version` / `MODEL` **零命中**
  ⇒ ⇒ 该接入**尚未落地** ⇒ ⇒ **本项不改工具**（硬约束：`tools/benchgate.py` 与
  `tools/bench/BenchMain.cpp` 在本项**只读**；接入只出建议 ⇒ 若必须改 ⇒ **另立批**）。
- ⇒ ⇒ 判据⑤的四元组由**本证据件**记录，并以**基线文件的 sha256**（§1）作绑定：
  `(36 logical / 36 physical, 档 2, cfb82eb16f26ee4e77432e931db9197419492b4c, model 1.1.0)`
  ⇔ 基线 `a223c06bc51c7f8d…`。
- ⇒ **建议另立一批**落地模型 §7.1/§7.2（新增 6 个基线字段 + 驱动内**只读**估算函数，
  **不引入任何新的公共 API**）⇒ 届时 §4.6 的「未产出」行可全部填实。

### 4.6 判据④：FLOPs 与填充量**同时报**（`17 篇 §4.6` 第三条）

| 套件 | 时间 `best_ms` | **填充量**（因子非零元数 / 字节 / 迭代数） | **FLOPs**（模型 v1.1.0） | 可算性 |
|---|---|---|---|---|
| `linalg/model/lap3d/k20` | 0.2418 | `n`=8000 · `arena_peak_bytes`=465860 | **0** | 可算 |
| `linalg/model/lap3d/k50` | 8.4439 | `n`=125000 · `arena_peak_bytes`=7410280 | **0** | 可算 |
| `linalg/model/cd3d/k20` | 1.3141 | `n`=8000 · `arena_peak_bytes`=739460 | **0** | 可算 |
| `linalg/iter/lap3d/ic/k20` | 11.8580 | `iters`=24 · `n`=8000 · `arena_peak_bytes`=1540160 | **未产出** | 未产出 |
| `linalg/iter/lap3d/ic/k50` | 569.5460 | `iters`=55 · `n`=125000 · `arena_peak_bytes`=24320984 | **未产出** | 未产出 |
| `linalg/iter/lap3d/sa_amg/k20` | 62.8590 | `iters`=21 · `n`=8000 · `arena_peak_bytes`=4132168 | **未产出** | 未产出 |
| `linalg/iter/cd3d/ilu0/k20` | 10.6920 | `iters`=15 · `n`=8000 · `arena_peak_bytes`=2663616 | **未产出** | 未产出 |
| `linalg/direct/lap3d/k10` | 311.6643 | `factor_nums`=34570 · `factor_bytes`=430848 · `n`=1000 · `arena_peak_bytes`=657040 | TriSolve = **135280** | 部分可算 |
| `linalg/compare/lap3d/ic/k12` | 1245.5535 | `factor_nums`=79517 · `factor_bytes`=981860 · `iters`=24 · `n`=1728 · `arena_peak_bytes`=1452724 | TriSolve = **312884** | 部分可算 |
| `linalg/model/lap3d/k100` | 140.3404 | `n`=1000000 · `arena_peak_bytes`=59640280 | **0** | 可算 |
| `linalg/iter/lap3d/ic/k100` | 14989.1906 | `iters`=98 · `n`=1000000 · `arena_peak_bytes`=195280984 | **未产出** | 未产出 |
| `linalg/iter/lap3d/sa_amg/k100` | 40898.2736 | `iters`=61 · `n`=1000000 · `arena_peak_bytes`=553871352 | **未产出** | 未产出 |
| `linalg/direct/lap3d/k20` | 93883.3202 | `factor_nums`=975669 · `factor_bytes`=11836036 · `n`=8000 · `arena_peak_bytes`=16456324 | TriSolve = **3878676** | 部分可算 |
| `linalg/compare/lap3d/ic/k20` | 106150.4096 | `factor_nums`=975669 · `factor_bytes`=11836036 · `iters`=36 · `n`=8000 · `arena_peak_bytes`=16456324 | TriSolve = **3878676** | 部分可算 |

⇒ ★ **每一行都并列给出「填充量」与「FLOPs」两列** ⇒ ⇒ **不得只报其一**。
⇒ FLOPs 列的**可算部分**按模型 v1.1.0 的公式**代入**基线里已有的参数算出；
**不可算的部分显式标「未产出」并写明缺哪个参数** ⇒ ⇒ **不报半截 FLOPs 冒充完整读数**。
⇒ **为什么有「未产出」行**：模型需要**当次**的 `nnz_exp` / 逐列 `m_k` / `flops_prec` / `n_check`
⇒ ⇒ 只能在**驱动内**估算（模型 §7.2）⇒ ⇒ 而驱动与门禁脚本在本项**只读** ⇒ ⇒ 故本批不产出那些读数。
⇒ ⚠ **`compare` 族**（`metric=direct+iter`）的 FLOPs 列**只含直解部分**（TriSolve）⇒ ⇒
其中的迭代部分（PCG + IC）**未产出**（理由同上）⇒ ⇒ 该行的 FLOPs 是**下界**，不是该套件的总量。

### 4.7 判据③：**同负载档**下采

- 本次重采的负载档 = **2**（`u ∈ [0.758333, 2.521944]`）
⇒ **基线自身的档位集合** = `0-2`。
- ⚠ **共享机上红灯不可归因** ⇒ ⇒ 比对时「基线档 ∩ 本次档 = ∅ ⇒ **判黄**（不可比）、**绝不判红**」
（`G6-LOAD-CLASS-BASELINE` 的机制已落地，见 §4.2 的 6 个字段）⇒ ⇒ 本项**只负责重采**，
**不负责**在别的档位下跑 `--check` 判红。

## 5. ⚠ 工具侧缺陷（**只报不改** —— 本项不改 `tools/benchgate.py`）

**`collect_git` 会把「第一个脏文件」的路径截掉一个字符。**

- 机理：`git status --porcelain` 的首行是 `" M docs/BENCH/flops-model.txt"`（**前导空格**），
  而 `tools/benchgate.py` 对整个 stdout 做了 `.strip()` ⇒ ⇒ 首行变成 `"M docs/..."`
  ⇒ ⇒ 随后的 `ln[3:]`（`tools/benchgate.py:620`）**多切一个字符** ⇒ ⇒
  `env.dirty` 里第一个脏路径少了首字母。
- **实测**（本次基线里可见）：`env.dirty = dirty: dirty: ocs/BENCH/flops-model.txt` ——
  正确值应是 `docs/BENCH/flops-model.txt`（`d` 被吃掉）。
- **影响面**：
  ① `env.dirty` 的**归因字符串**错一个字符（轻微）；
  ② ⚠ **`env.dirty_measured` 的过滤器**（`tools/benchgate.py:621-622`）判 `f.startswith("src/")`
  或 `f.startswith("include/")` ⇒ ⇒ **若第一个脏文件在 `src/` 或 `include/` 下**，
  它的路径被截断后**不再匹配** ⇒ ⇒ **脏的源码树会被报成 `env.dirty_measured = clean`** ⇒ ⇒
  **一个「假绿」的归因声明**。
- ⇒ **本次基线不受影响**：实测**只有一个**脏文件、且是 `docs/` 下的 ⇒ ⇒
  `env.dirty_measured = clean` **是真的**（`src/` `include/` 确实未被改动）
  ⇒ ⇒ 本证据件 §4.4 的「读数对应的内核就是该提交」结论**成立**。
- ⇒ **修法**（不在本项写面，**建议另立批**）：把 `.strip()` 改成只去尾部换行
  （`out.stdout.rstrip("\n")`），或按 `\n` 切分后逐行 `ln[3:]`。
- ⇒ **复算命令**：见 §8 ②。

## 6. 验收（**实测输出**）

| 命令 | 结果 |
|---|---|
| `python3 tools/dispatch.py --check` | 见 §6.1 |
| `python3 tools/lint.py --root .` | 见 §6.2 |
| `python3 tools/benchgate.py --selftest --root . --build-dir build/release --tier ci` | 见 §6.3 |

### 6.1 `dispatch.py --check`

```
dispatch: 队列 308 项  blocked=18  done=283  ready=7
dispatch: 其中 1 项声明了连带写面（indirectOwns）
dispatch: 队列校验通过
dispatch_rc=0
```

### 6.2 `lint.py --root .`

```
lint: 扫描 269 文件，发现 0 处
lint_rc=0
```

### 6.3 `benchgate.py --selftest --tier ci`

```
[selftest] ① 当场重生成基线（--accept）……
[selftest] ① 夹具：负载档置为全集（0-4095）⇒ 自检结论不依赖宿主负载
[selftest] ② 原基线复测（阴性对照）⇒ 期望：无确定性类判红……
[selftest] ③ 篡改基线（best_ms 改小 50%）⇒ 期望报红……
[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：[红][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：本次 0.2417 ms / 复测 0.2405 ms，基线 0.1205 ms（2.006× / 1.996× > 1.15×）
[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：[红][挂钟] [linalg/model/lap3d/k50] 时间回退经复测确认：本次 8.1636 ms / 复测 7.6355 ms，基线 4.3260 ms（1.887× / 1.765× > 1.15×）
[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：[红][挂钟] [linalg/model/cd3d/k20] 时间回退经复测确认：本次 1.3220 ms / 复测 1.3076 ms，基线 0.6487 ms（2.038× / 2.016× > 1.15×）
[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：[红][挂钟] [linalg/iter/lap3d/ic/k20] 时间回退经复测确认：本次 11.4067 ms / 复测 11.5141 ms，基线 5.5892 ms（2.041× / 2.060× > 1.15×）
[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：[红][挂钟] [linalg/iter/lap3d/ic/k50] 时间回退经复测确认：本次 595.9521 ms / 复测 553.9999 ms，基线 261.3177 ms（2.281× / 2.120× > 1.15×）
[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：[红][挂钟] [linalg/iter/lap3d/sa_amg/k20] 时间回退经复测确认：本次 64.2289 ms / 复测 67.4671 ms，基线 32.0725 ms（2.003× / 2.104× > 1.15×）
[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：[红][挂钟] [linalg/iter/cd3d/ilu0/k20] 时间回退经复测确认：本次 10.8807 ms / 复测 11.0052 ms，基线 5.4092 ms（2.012× / 2.035× > 1.15×）
[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：[红][挂钟] [linalg/direct/lap3d/k10] 时间回退经复测确认：本次 318.7464 ms / 复测 319.3530 ms，基线 158.2848 ms（2.014× / 2.018× > 1.15×）
[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：[红][挂钟] [linalg/compare/lap3d/ic/k12] 时间回退经复测确认：本次 1246.9691 ms / 复测 1261.3902 ms，基线 635.5983 ms（1.962× / 1.985× > 1.15×）
[selftest] ④ 恢复基线后复测 ⇒ 期望：无确定性类判红……
[selftest] ⚠ 挂钟类判红（显式登记，不参与通过与否）：[红][挂钟] [linalg/iter/lap3d/ic/k50] 时间回退经复测确认：本次 608.1813 ms / 复测 617.4863 ms，基线 522.6353 ms（1.164× / 1.181× > 1.15×）
[selftest] ⑤ 基线缺失 ⇒ 期望判红……
[selftest] ⑥ 基线为空 ⇒ 期望判红……
[selftest] ⑦ 基线含本次不存在的套件 ⇒ 期望判红……
[selftest] ⑧ 基线行格式非法 ⇒ 期望判红……
[selftest] ⑨ 异档基线（负载档 = 4096，现实中不可达）+ 篡改 best_ms ⇒ 期望：判黄（不可比），**不判红**……
[selftest] ⑩ 同档基线（负载档 = 0-4095 全集）+ 篡改 best_ms ⇒ 期望：照常判红……

[selftest] PASS  ①accept 成功：期望 0 / 实得 0（退出码语义：rc=0 绿（无判红项）· rc=1 红（有判红项）· rc=2 基础设施/用法错误）
[selftest] PASS  ①新基线带负载档字段（env.load_class / env.load_class_set）：期望 True / 实得 True（env.load_class='1' / env.load_class_set='1'）
[selftest] PASS  ②原基线复测：rc 合法（0 绿 / 1 红，非基础设施错）：期望 0/1 / 实得 0/1（rc=0）
[selftest] PASS  ②原基线复测：无确定性类判红：期望 0 / 实得 0（无任何判红项）
[selftest] PASS  ③篡改基线判红（rc=1）：期望 1 / 实得 1（[红][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：本次 0.2417 ms / 复测 0.2405 ms，基线 0.1205 ms（2.006× / 1.996× > 1.15×））
[selftest] PASS  ③篡改红项属挂钟类（非空）：期望 True / 实得 True（挂钟类 9 项）
[selftest] PASS  ③篡改无确定性类判红：期望 0 / 实得 0（无）
[selftest] PASS  ③篡改红项引用被篡改的基线读数（判别力）：期望 True / 实得 True（命中 9 条：linalg/model/lap3d/k20: 红项基线 0.1205 ms = 篡改值 0.1205 ms（相对误差 0.00e+00）；linalg/model/lap3d/k50: 红项基线 4.3260 ms = 篡改值 4.3260 ms（相对误差 0.00e+00）；linalg/model/cd3d/k20: 红项基线 0.6487 ms = 篡改值 0.6487 ms（相对误差 0.00e+00）；linalg/iter/lap3d/ic/k20: 红项基线 5.5892 ms = 篡改值 5.5892 ms（相对误差 0.00e+00）；linalg/iter/lap3d/ic/k50: 红项基线 261.3177 ms = 篡改值 261.3177 ms（相对误差 0.00e+00）；linalg/iter/lap3d/sa_amg/k20: 红项基线 32.0725 ms = 篡改值 32.0725 ms（相对误差 0.00e+00）；linalg/iter/cd3d/ilu0/k20: 红项基线 5.4092 ms = 篡改值 5.4092 ms（相对误差 0.00e+00）；linalg/direct/lap3d/k10: 红项基线 158.2848 ms = 篡改值 158.2848 ms（相对误差 0.00e+00）；linalg/compare/lap3d/ic/k12: 红项基线 635.5983 ms = 篡改值 635.5983 ms（相对误差 0.00e+00））
[selftest] PASS  ④恢复后复测：rc 合法（0 绿 / 1 红，非基础设施错）：期望 0/1 / 实得 0/1（rc=1）
[selftest] PASS  ④恢复后复测：无确定性类判红：期望 0 / 实得 0（挂钟类判红 1 项（已显式登记，不参与通过与否））
[selftest] PASS  ⑤基线缺失判红：rc=1（红）：期望 1 / 实得 1（[红][确定性] [基线] 基线文件缺失：/tmp/benchgate-selftest-cc1ukpin/does-not-exist.txt）
[selftest] PASS  ⑤基线缺失判红：判红项属确定性类：期望 True / 实得 True（确定性类 1 项 / 挂钟类 0 项）
[selftest] PASS  ⑥基线为空判红：rc=1（红）：期望 1 / 实得 1（[红][确定性] [基线] 基线里没有任何套件行（基线为空））
[selftest] PASS  ⑥基线为空判红：判红项属确定性类：期望 True / 实得 True（确定性类 3 项 / 挂钟类 0 项）
[selftest] PASS  ⑦基线含不存在套件判红：rc=1（红）：期望 1 / 实得 1（[红][确定性] [套件缺失] 基线引用了不存在的套件：linalg/ghost/does-not-exist）
[selftest] PASS  ⑦基线含不存在套件判红：判红项属确定性类：期望 True / 实得 True（确定性类 1 项 / 挂钟类 1 项）
[selftest] PASS  ⑧行格式非法判红：rc=1（红）：期望 1 / 实得 1（[红][确定性] [基线] 基线第 2 行缺字段：inner）
[selftest] PASS  ⑧行格式非法判红：判红项属确定性类：期望 True / 实得 True（确定性类 4 项 / 挂钟类 0 项）
[selftest] PASS  ⑨异档判黄（rc=0：挂钟红项已降为黄）：期望 0 / 实得 0（ = 绿（判红 0 项：确定性 0 / 挂钟 0；判黄 10 项）
benchgate: 判红项分两类：**确定性**（与宿主负载无关 ⇒ 任何时候都应逐位成立）/ **挂钟**（随共享机器负载摆动 ⇒ 可能只是环境漂移）
退出码语义：rc=0 绿（无判红项）· rc=1 红（有判红项）· rc=2 基础设施/用法错误）
[selftest] PASS  ⑨异档无挂钟类判红（**不得判红**：红灯=把环境问题算成代码回退）：期望 0 / 实得 0（无）
[selftest] PASS  ⑨异档有「不可比」黄项（**判黄**）：期望 True / 实得 True（[黄][挂钟] [负载档] **不可比**：基线档 {4096} ∩ 本次档 {0} = ∅ ⇒ 挂钟类回退**不判定**（判黄，**不判红** —— 红灯 = 把环境问题算成代码回退 = 假红）；[黄][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：本次 0.2353 ms / 复测 0.2558 ms，基线 0.1205 ms（1.953× / 2.123× >）
[selftest] PASS  ⑩同档判红（rc=1）：期望 1 / 实得 1（[红][挂钟] [linalg/model/lap3d/k20] 时间回退经复测确认：本次 0.2441 ms / 复测 0.2473 ms，基线 0.1205 ms（2.026× / 2.052× > 1.15×））
[selftest] PASS  ⑩同档挂钟类红项非空：期望 True / 实得 True（挂钟类 9 项 / 确定性类 0 项）
[selftest] PASS  ⑩同档无「不可比」黄项（档位重叠 ⇒ 照常判定）：期望 True / 实得 True（无）
[selftest] PASS  ⑩同档红项引用被篡改的基线读数（判别力）：期望 True / 实得 True（命中 9 条：linalg/model/lap3d/k20: 红项基线 0.1205 ms = 篡改值 0.1205 ms（相对误差 0.00e+00）；linalg/model/lap3d/k50: 红项基线 4.3260 ms = 篡改值 4.3260 ms（相对误差 0.00e+00）；linalg/model/cd3d/k20: 红项基线 0.6487 ms = 篡改值 0.6487 ms（相对误差 0.00e+00）；linalg/iter/lap3d/ic/k20: 红项基线 5.5892 ms = 篡改值 5.5892 ms（相对误差 0.00e+00）；linalg/iter/lap3d/ic/k50: 红项基线 261.3177 ms = 篡改值 261.3177 ms（相对误差 0.00e+00）；linalg/iter/lap3d/sa_amg/k20: 红项基线 32.0725 ms = 篡改值 32.0725 ms（相对误差 0.00e+00）；linalg/iter/cd3d/ilu0/k20: 红项基线 5.4092 ms = 篡改值 5.4092 ms（相对误差 0.00e+00）；linalg/direct/lap3d/k10: 红项基线 158.2848 ms = 篡改值 158.2848 ms（相对误差 0.00e+00）；linalg/compare/lap3d/ic/k12: 红项基线 635.5983 ms = 篡改值 635.5983 ms（相对误差 0.00e+00））
[selftest] 合计 25 项，失败 0 项
退出码语义：rc=0 绿（无判红项）· rc=1 红（有判红项）· rc=2 基础设施/用法错误
selftest_rc=0
```

## 7. 规模型数字（三件套：来源 · 范围口径 · 复算命令）

| 数字 | 来源 | 范围口径 | 复算命令 |
|---|---|---|---|
| **184** 个 `文件:行` 锚点 | 本项复算脚本（§2.2） | `docs/BENCH/flops-model.txt` 全文（含「裸 `:NNN`」续引，按文档顺序回溯解析） | §8 ① |
| **21** 条覆盖算子/家族 | 模型 §6.1 覆盖清单 | §6.1 表的**数据行**（不含表头） | `grep -c '^| [0-9]' docs/BENCH/flops-model.txt` |
| **14** 套件（全档） | `tools/benchgate.py --accept --tier all` | 本次基线的 `suite=` 行 | `grep -c '^suite=' docs/BENCH/current-bench.txt` |
| **9** 套件（ci 档） | 同上（`--tier ci`，写非 canonical 路径） | `/tmp/xf-flops/bench-ci.txt` 的 `suite=` 行 | `grep -c '^suite=' /tmp/xf-flops/bench-ci.txt` |
| **854** 行（模型文件） | 本次编辑后的文件 | 行数（按 `\n` 计） | `wc -l docs/BENCH/flops-model.txt` |
| **4** 处公式订正 | §2.4（F1–F4） | 本次定版**改动公式值**的处数（不含散文与版本字段） | 见 §2.4 表 |

## 8. 复算命令清单

① **锚点普查 + 逐条 dump**（产出 `/tmp/xf-flops/anchors3.txt`）：

```bash
python3 - <<'PY'
import re, pathlib
ROOT = pathlib.Path("/tmp/xf-flops/wt")
MODEL = ROOT / "docs/BENCH/flops-model.txt"
def gl(p):
    raw = p.read_bytes().decode("utf-8", "replace")
    parts = raw.split("\n")
    if parts and parts[-1] == "": parts.pop()
    return parts
pf = re.compile(r"`((?:src|include|tools|docs|txt)/[A-Za-z0-9_./-]+\.[A-Za-z]+):(\d+)(?:-(\d+))?`")
pp = re.compile(r"`((?:src|include|tools|docs|txt)/[A-Za-z0-9_./-]+\.[A-Za-z]+)`")
pc = re.compile(r"`:(\d+)(?:-(\d+))?`")
last_file, last_line, seen, out = None, -99, set(), []
for ln, line in enumerate(MODEL.read_text(encoding="utf-8").split("\n"), 1):
    for m in pf.finditer(line):
        f, lo = m.group(1), int(m.group(2))
        hi = int(m.group(3)) if m.group(3) else lo
        last_file, last_line = f, ln
        if (f, lo, hi) in seen: continue
        seen.add((f, lo, hi))
        src = gl(ROOT / f)
        out.append(f"{f}:{lo} -> " + " | ".join(src[i-1].strip() for i in range(lo, min(hi, len(src))+1)))
    for m in pp.finditer(line):
        last_file, last_line = m.group(1), ln
    if last_file and (ln - last_line) <= 4:
        for m in pc.finditer(line):
            lo = int(m.group(1)); hi = int(m.group(2)) if m.group(2) else lo
            if (last_file, lo, hi) in seen: continue
            seen.add((last_file, lo, hi))
            src = gl(ROOT / last_file)
            out.append(f"{last_file}:{lo} -> " + " | ".join(src[i-1].strip() for i in range(lo, min(hi, len(src))+1)))
print("anchors =", len(seen))
PY
```

② **`collect_git` 路径截断缺陷的复现**：

```bash
cd /tmp/xf-flops/wt && git status --porcelain | head -1
# 期望：' M docs/BENCH/flops-model.txt'（★ 首字符是**空格**）
# 工具的 .strip() 会把它变成 'M docs/BENCH/flops-model.txt' ⇒ 再 ln[3:] ⇒ 'ocs/...'
```

③ **量具自检**（找源码里的隐形控制字符）：见 §2.1。

## 9. 订正对照表（F1–F4 改前 → 改后）

见 §2.4。★ **旧值在模型正本里仍在** —— 但**全部**是**历史引述**，不是**活公式**：
这符合模型**自身的既有体例**（⚠ 订正注记与 §8 变更记录逐字引述旧值，如
`3n`、`4·nnz_exp + 27n + 3`）⇒ ⇒ **判据面不污染**。

★ **逐处归属（实测）**：

| 旧值 | 命中处 | 归属 |
|---|---|---|
| `5n + 1` | 第 268、272 行 | ★ **活公式且正确** —— 那是 **PCG** 的真残差复核与总式（PCG 走 `XfVec_AxpyRaw`，`src/Linalg/Iter/Iter.cpp:587` ⇒ 确为 `2n` ⇒ `5n`）⇒ ⇒ **GMRES / BiCGSTAB 的活公式已是 `4n + 1`** |
| `5n + 1` | 第 312、363 行 | ⚠ **订正注记**（历史引述）—— GMRES 收尾 / BiCGSTAB 周期性复核 |
| `5n + 1` | 第 846 行 | §8 变更记录（历史引述） |
| `23n + 7` | 第 354、846 行 | ⚠ 订正注记 + §8 变更记录（历史引述）⇒ ⇒ BiCGSTAB 提前收敛分支的活公式已是 `21n + 7` |
| `(m−1)·m·(m+1)/3 + 2m` | 第 846 行 | §8 变更记录（历史引述）⇒ ⇒ §3.4 的活公式已是 `+ m·(m+1)/2` |

⇒ **复算命令**：

```bash
grep -n '5n + 1' docs/BENCH/flops-model.txt
grep -n '23n + 7' docs/BENCH/flops-model.txt
grep -n '(m−1)·m·(m+1)/3 + 2m' docs/BENCH/flops-model.txt
```

⇒ ★ **要判「活公式是否已改正」，不能只 grep 字面量**（历史引述会命中）⇒ ⇒ 须**逐处看行上下文**
⇒ ⇒ 这正是本仓「先怀疑量具」纪律的一个实例。

## 10. 未做 / 未实测 / 遗留（**诚实披露**）

| # | 事项 | 状态 | 说明 |
|---|---|---|---|
| 1 | **运行时插桩实测**（FLOPs 与实测时间对账） | **未做** | 需驱动内只读估算函数（模型 §7.2）⇒ ⇒ 属**另立批**（本项驱动与门禁脚本只读）⇒ ⇒ 故本模型的 `model.verification` 写的是「静态复算」，**不是**「运行时校准」 |
| 2 | **基线里的 FLOPs 列** | **未落地** | `tools/benchgate.py` 全文对 `flops` **零命中** ⇒ ⇒ §4.6 的 FLOPs 列有「未产出」行（已逐行写明缺哪个参数） |
| 3 | **`src/Linalg/Ordering/Ordering.cpp:269` 的 `0x0B`** | **未修** | 不在本项写面 ⇒ ⇒ 需**另立批**（§2.1）；它会让一切按行号引用该文件的文档在不同工具下指向不同行 |
| 4 | **`tools/benchgate.py::collect_git` 的路径截断** | **未修** | 本项禁改工具 ⇒ ⇒ 需**另立批**（§5）；本次基线**不受影响**（已实测确认） |
| 5 | **`docs/DEFECTS/evidence/README.md` 的索引登记** | **未做** | 该文件**不在本项 `owns`** ⇒ ⇒ 需负责人或另立批补一行（§4.5 同理适用于 §7.1 的工具侧接入） |
| 6 | **共享机上的 `--check` 判红** | **未做** | 共享机上红灯**不可归因** ⇒ ⇒ 本项只负责**重采**；跨档比对按 `G6-LOAD-CLASS-BASELINE` 判**黄** |
