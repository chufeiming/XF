# L8-FAM-FATIGUE-CURVE-CHANNEL · 疲劳族「曲线名 → 曲线数据」通道的事实取证（**只出事实，不代裁**）

> **本项只出报告**：未改任何源文件 / 公共头 / 测试 / CMake / 队列 / 裁定文档；未 `git add` / `commit` / `push`。
> **新增文件仅一个**：本报告 `docs/DEFECTS/evidence/fatigue_curve_channel.md`；一次性脚本落 `build/`（`.gitignore` 已排除 `build/` ⇒ 不进版本库）。
> **取证基线**：仓库 `E:\MiniMax\XF`（WSL `/mnt/e/MiniMax/XF`），HEAD = `13b3883`；命令在 WSL `Ubuntu-26.04` 下执行；工作树在取证期间**干净**（`git status --short` 空输出）。
> **前置裁定**：D-10 裁定 113（`docs/DEFECTS/D-10-dense-rulings.md:2711`）、裁定 115（同文件 `:2749`）、裁定 130（`:3229`）、裁定 131（`:3257`）。
> **前序报告**：`docs/DEFECTS/evidence/fatigue_curve_ownership.md`（裁定 115 的输入）——本项**不重复**它，只做**现状核对**（§8）。
> **标注约定**：`【事实】` = 可由 `文件:行号` + 原文逐字复核；`【推断】` = 我的推理（标明依据与反证条件）。
> **行号口径**：本报告所有行号取自上述基线；引用原文用一次性脚本（`build/extract_lines.py`）按字节取出，**不**经 `read` 工具重排。
> **引文口径**：① 整块引用用 ``` 代码块给出，**逐行原样**（带 `行号\t` 前缀）⇒ 可与源文件逐字比对；② 行内「……」引用为**原文摘录**，跨行原文在**行尾折行处合并**（合并处不增删字符、**不**补标点），若摘录自行中途则在句首用「……」表示省略；③ 末尾附「引文抽查」小节记录自动比对结果。
> **行号口径（2026-10-24 · `DOC-LINE-REF-STALE` 批 3 补充）**：本报告的 `文件:行号` 指针**分两制** —— ① 正文/表格中**未加注**者为 **HEAD 现址**（`3ef81d9`；该处内容与本报告引用的原文**逐字相同**）；② **代码块内的 `行号\t` 前缀**与 §13.3 列出的旧行号为**取证基线 `13b3883`** 的行号（该内容**已在 HEAD 变化或消失**）⇒ ⇒ **两类行号不可混用**；逐处清单见 **§13**。

---

## 0. 速览（每条一句 + 定位）

1. 【事实】族头 6 个入口里**只有 1 个**带曲线名形参：`XfFatigue_Life`（`include/XF/Solver/Fatigue.h:382-383`）；`XfFatigue_Damage` 直接收**曲线数据指针**（`:441-443`）；`XfFatigue_CriticalPlane` **完全不碰曲线**（`:411-414`）。
2. 【事实】曲线数据今天有**两条登记路径**：进程级 `XfFatigue_RegisterCurve`/`AskCurve`（`Fatigue.h:303`/`:318`）**两个都是桩**（`src/Solver/Fatigue/Stub.cpp:45-55` 恒返 `XF_NOT_IMPLEMENTED`）；分析级 `XfFatigueCurve_Register`/`Ask`（`include/XF/Solver/FatigueCurve.h:95-96`/`:114-115`）**已实现**（`src/Solver/FatigueCurve/FatigueCurve.cpp:100-187`）。
3. 【事实】族侧**已经有一条**到分析级表的**层内**通路：`XfSolver_AskCtxFamilyState`（声明 `src/Solver/SolverInternal.h:309-310`；实现 `src/Solver/Analysis/Analysis.cpp:1119-1152`）按 ctx 反查归属分析；耦合族已在用（`src/Solver/Coupled/CoupledFault.cpp:143`）。
4. 【事实】该通路**不在公共面**（私有头 ⇒ 不入 ABI 快照），且**要求 ctx 是分析层内嵌 ctx**；独立 ctx ⇒ `XF_BAD_PARAM`（`Analysis.cpp:1139-1141`）。
5. 【事实】**族侧今天没有任何数值行为**（`src/Solver/Fatigue/` 下只有 `Stub.cpp`）⇒ 「登记 ⇒ 族里用上」这一段今天**不存在**（裁定 130 自曝同款：`docs/DEFECTS/D-10-dense-rulings.md:3250`）。
6. 【事实】编排路径今天仍**未接线**：`XF_STEPKIND_FATIGUE` 落在 `CallSolveBackend` 的 default 分支 ⇒ `XF_NOT_IMPLEMENTED`（`Analysis.cpp:627-637`）。
7. 【事实】**冻结头的散文已经把「族按名解析本分析内曲线」写成承诺**：`include/XF/Solver/FatigueCurve.h:34-36` 逐字：

   ```
   34	 *      **与族侧的边界**：`Fatigue.h` 的 `XfFatigue_Life` 与
   35	 *      `XfFatigue_CriticalPlane` 的 `curveName` 形参指向**本分析内**登记的
   36	 *      曲线 ⇒ 本头**不新增族入口、不改 `Fatigue.h`**。
   ```
8. 【事实】**候选甲/乙**都要改 `Fatigue.h` 的已发布签名（ABI 基线 `docs/ABI/XF_0.2.0-abi.txt:2169`）⇒ 走「minor 提升 + 接口评审 + `abi.py --accept`」，或按 ADR-0016 **新建头**；【推断】**候选丙**（名字形参不动、层内查找）**与现有公共面散文同向**（§0-7）。
9. 【事实】**发现一处冻结头互相矛盾**：`FatigueCurve.h:34-35` 提到 `XfFatigue_CriticalPlane` 的 `curveName` 形参，但该入口的原型（`Fatigue.h:411-414`、ABI `:2170`）**没有**这个形参 ⇒ 见 §8.2-①。

---

## 1. 取证方法与基线

### 1.1 环境

| 项 | 值 | 取证方式 |
|---|---|---|
| 仓库 | `E:\MiniMax\XF`（WSL `/mnt/e/MiniMax/XF`） | — |
| HEAD | `13b3883`（`fix(linalg): 声明矛盾统一判 XF_LINALG_SHAPE（裁定 133 · 裁定 132 裁定落地）`） | `git log --oneline -1` |
| 工作树 | **干净**（`git status --short` 空输出） | 同上 |
| Shell | WSL `Ubuntu-26.04`（Windows 侧 `python3` 不可用：退出码 9009 ⇒ 全部命令在 WSL 下执行） | `python3 --version` / `wsl -l -v` |
| 取证脚本 | `build/extract_lines.py`（按字节取行区间）、`build/fatcurve_gates.sh`、`build/fatcurve_quotes*.sh`、`build/fatcurve_eol.sh` | 全部落 `build/`（`.gitignore` 已排除） |
| 行尾 | 仓内 Markdown / 头 / 源文件均为 **LF**（本报告同） | `build/fatcurve_eol.sh` 实录 |

### 1.2 验收门禁实录（任务要求必跑）

```
=== [1] lint.py ===
lint: 扫描 214 文件，发现 0 处
lint exit = 0

=== [2] plancheck.py ===
plancheck: 扫描 189 文件，发现 0 处
plancheck exit = 0
```

> **口径说明**：本项新增文件是 `.md`（`docs/DEFECTS/evidence/fatigue_curve_channel.md`）⇒ 两道门禁**不扫它**（它们扫的是源码 / 头 / 头散文矩阵）⇒ 门禁读数反映的是**仓内其他文件的现状**，不是我这份报告的内容质量。

### 1.3 ABI 基线读数（用于 §7 的 ABI 影响面）

```
$ wc -l docs/ABI/XF_0.2.0-abi.txt
2582 docs/ABI/XF_0.2.0-abi.txt

$ grep -n "XfFatigue_" docs/ABI/XF_0.2.0-abi.txt
2166:FN XfStatus XfFatigue_Defaults(XfFatigueConfig* cfg);
2167:FN XfStatus XfFatigue_RegisterCurve(const char* name, const XfFatigueCurve* curve);
2168:FN XfStatus XfFatigue_AskCurve(const char* name, const XfFatigueCurve** curve);
2169:FN XfStatus XfFatigue_Life(void* ctx, const XfFatigueConfig* cfg, const char* curveName, XfFatigueResult* result);
2170:FN XfStatus XfFatigue_CriticalPlane(void* ctx, const XfFatigueConfig* cfg, int64_t elemId, const double* stress, int32_t steps, double normal[3], double param[2]);
2171:FN XfStatus XfFatigue_Damage(const double* loadSpectrum, int32_t specNums, const XfFatigueCurve* curve, double kf, double* damage, double* lifeTotal);

$ grep -n "FatigueCurve" docs/ABI/XF_0.2.0-abi.txt
2228:# include/XF/Solver/FatigueCurve.h
2229:FN XfStatus XfFatigueCurve_Register(XfAnalysis* ana, const char* name, const XfFatigueCurve* curve);
2230:FN XfStatus XfFatigueCurve_Ask(XfAnalysis* ana, const char* name, const XfFatigueCurve** curve);
```

⇒ 【事实】裁定 115 丙-3 的公共面**已在 ABI 基线内**（`FatigueCurve.h` 头标记行 + 2 条 FN）；`XfFatigue_Life` 的 FN 行（`:2169`）**逐字带 `const char* curveName`** ⇒ 改这个形参 = 动 ABI 基线里的一行。

---

## 2. 【事实】族入口的完整清单与其曲线字段需求

### 2.1 六个入口的原型（逐字）

| # | 入口 | 原型（`文件:行号`） | ABI 行 |
|---|---|---|---|
| E1 | `XfFatigue_Defaults` | `include/XF/Solver/Fatigue.h:284`：`XfStatus XfFatigue_Defaults(XfFatigueConfig* cfg);` | `:2166` |
| E2 | `XfFatigue_RegisterCurve` | `Fatigue.h:303`：`XfStatus XfFatigue_RegisterCurve(const char* name, const XfFatigueCurve* curve);` | `:2167` |
| E3 | `XfFatigue_AskCurve` | `Fatigue.h:318`：`XfStatus XfFatigue_AskCurve(const char* name, const XfFatigueCurve** curve);` | `:2168` |
| E4 | `XfFatigue_Life` | `Fatigue.h:382-383`：`XfStatus XfFatigue_Life(void* ctx, const XfFatigueConfig* cfg,` ／ `                        const char* curveName, XfFatigueResult* result);` | `:2169` |
| E5 | `XfFatigue_CriticalPlane` | `Fatigue.h:411-414`：`XfStatus XfFatigue_CriticalPlane(void* ctx, const XfFatigueConfig* cfg,` ／ `                                 int64_t elemId, const double* stress,` ／ `                                 int32_t steps, double normal[3],` ／ `                                 double param[2]);` | `:2170` |
| E6 | `XfFatigue_Damage` | `Fatigue.h:441-443`：`XfStatus XfFatigue_Damage(const double* loadSpectrum, int32_t specNums,` ／ `                          const XfFatigueCurve* curve, double kf,` ／ `                          double* damage, double* lifeTotal);` | `:2171` |

【事实】导出清单与之一致（`Fatigue.h:28-31`）：

```
28	 *  导出:   XfFatigueKind、XfMultiaxialMethod、XfMeanStressKind、XfFatigueConfig、
29	 *          XfFatigueResult、XfFatigueCurve、XfFatigue_Defaults、
30	 *          XfFatigue_RegisterCurve、XfFatigue_AskCurve、XfFatigue_Life、
31	 *          XfFatigue_CriticalPlane、XfFatigue_Damage
```

### 2.2 「曲线以什么形态到达每个入口」+「需要哪些曲线字段」

**曲线结构体的全部字段**（`Fatigue.h:89-98`，逐字）：

```
89	typedef struct XfFatigueCurve {
90	    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfFatigueCurve)**
91	    int32_t  points;       ///< 数据点数（≥3）
92	    double   logN[32];     ///< 对数循环数（base 10）
93	    double   stress[32];   ///< 对数应力幅或应变幅（与 logN 同索引，**升序**）
94	    double   fatigueLimit; ///< 疲劳极限（低于此循环数视为无限寿命）
95	    double   eModulus;     ///< 弹性模量（SI Pa；应变寿命换算用）
96	    double   nuRatio;      ///< 泊松比（–）
97	    double   _pad0;        ///< 显式填充至 8 字节对齐
98	} XfFatigueCurve;
```

| 入口 | 曲线以什么形态到达 | 需要的曲线字段 | 依据 |
|---|---|---|---|
| E1 `Defaults` | **无** | 不需要任何曲线字段 | `Fatigue.h:284`（形参只有 `cfg`） |
| E2 `RegisterCurve` | **曲线数据指针**（宿主给） | `structSize`（版本门）· `points`（≥3 且 ≤32）· `stress[]`（**严格升序**）· `logN[]`（**不校验**）· `fatigueLimit` · `eModulus` · `nuRatio` | 校验口径见 `src/Solver/FatigueCurve/FatigueCurve.cpp:64-80`（分析级登记的落地实现）；散文字段语义见 `Fatigue.h:90-96` |
| E3 `AskCurve` | **名字 → 只读视图** | 同 E2（视图整体） | `Fatigue.h:306-318`（「出参曲线（**只读视图**，调用方禁止改写）」） |
| E4 `Life` | **只有名字**（`const char* curveName`） | 同 E2（`points`/`logN[]`/`stress[]` 插值 + `fatigueLimit` + `eModulus`/`nuRatio` 的应变寿命换算 + `structSize` 版本门） | 字段需求**无实现事实**（族是桩）⇒ 依据是 `Fatigue.h:90-96` 的字段语义 + `Fatigue.h:173-181` 的散文；【推断】 |
| E5 `CriticalPlane` | **无** | **不需要任何曲线字段** | `Fatigue.h:411-414`（形参里无曲线名也无曲线数据；只收 `const double* stress` 历程） |
| E6 `Damage` | **曲线数据指针**（`const XfFatigueCurve* curve`） | 同 E2 | `Fatigue.h:441-443`；`Fatigue.h:211-218`（`curve`「材料曲线（**只读**）」） |

【事实】**E4 是唯一「拿得到名字、拿不到数据」的入口**；E6 是「拿得到数据、但不拿名字」的入口；E5 与曲线无关。

【事实】E4 的散文块（`include/XF/Solver/Fatigue.h:171-181`，逐字）：

```
171	/**
172	 * @brief 寿命评估（**主入口**）。[STABLE]
173	 * @param[in]  ctx        疲劳上下文（含循环历程与应力场序列）。
174	 * @param[in]  cfg        疲劳配置。
175	 * @param[in]  curveName  材料曲线名。
176	 * @param[out] result     出参结果（**必填**）。
177	 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 result；曲线未注册返回
178	 *         XF_NOT_IMPLEMENTED（MILD）；评估不收敛返回 XF_MATH_NO_CONVERGE。
179	 * @note 输入必须是**循环历程**（经雨流计数），不是单次峰值——见文件头第一段。
180	 * @warning 结果元数据**必须**带网格尺寸：局部应变法的寿命随网格细化而变，
181	 *          不带网格尺寸的寿命数值没有可比性。
```

⇒ 「曲线未注册返回 `XF_NOT_IMPLEMENTED`（MILD）」是**E4 头里已经写明的失败语义**（`:177-178`）⇒ 族侧解析不到名字时的**预期失败码**已由冻结头给定（`XF_BAD_PARAM` 是「参数本身非法」 ⇒ 与「曲线未注册」不同一码，见 `Fatigue.h:247-249`）。

【事实】失败矩阵块（`Fatigue.h:227-256`）逐行列出 6 个入口的失败码；其中与曲线有关的散文承诺（逐字）：

```
247	 *  · `XF_BAD_PARAM` = **参数本身非法**（空指针、`structSize` 不符、越界枚举、
248	 *    数据点非升序、时程步数不足、同名重复注册）。
249	 *  · `XF_NOT_IMPLEMENTED` = 曲线未注册（MILD，可换曲线重试）或**该能力尚未落地**。
250	 *  · `XF_MATH_NO_CONVERGE` = 寿命评估**不收敛**（`XfFatigue_Life`）—— 数值结果，
251	 *    不是内核失败；调用方的动作是放松判据/换模型，不是重建 Analysis。
252	 *  · `XF_MATH_DOMAIN` = **曲线外推**（`XfFatigue_Damage`）—— **不是错误**：外推段
253	 *    本就不该用，需换曲线；它与 `XF_BAD_PARAM` 的调用方动作不同（换曲线 vs 改
254	 *    参数本身），故独立成码（`Core/Status.h` 的粒度判据）。
```

【事实】`XF_NOT_IMPLEMENTED` 的严重级是 **MILD**（`include/XF/Core/Status.h:107` 定义 + `:246-258`「**MILD 不等于成功**」）。

### 2.3 曲线结构体与结果结构体的两处缺口（沿用裁定 115 已登记项，本项只核对）

【事实】`XfFatigueResult`（`Fatigue.h:116-127`）**无 `structSize`**、**无网格尺寸字段**、**无曲线名字段**；而 `Fatigue.h:180-181` 承诺「结果元数据**必须**带网格尺寸」、`Fatigue.h:288` 承诺曲线名「进结果元数据」⇒ 承诺与结构体对撞（与 `D-10:2757` 登记的 F4/F5 同型）。【推断】该缺口**与通道选择正交** ⇒ 不因选甲/乙/丙而消解。

---

## 3. 【事实】两条曲线登记路径的逐条对比

### 3.1 路径 A：进程级（`include/XF/Solver/Fatigue.h`）

- 归属：**进程**。
- 生命周期：【事实】`include/XF/Solver/Fatigue.h:149-151` 逐字：

  ```
  149	 * @note **规范路径是 `Solver/FatigueCurve.h` 的 `XfFatigueCurve_Register`**（分析级
  150	 *       归属 · 曲线随分析存活与释放）；本入口**保留仅供 ABI 兼容**（进程级 · 无注销
  151	 *       入口 · 不随分析释放）⇒ **新代码不得**用它登记将要参与分析的曲线。
  ```

  ⇒ 无注销入口 ⇒ 活到进程结束。
- 线程：【事实】`Fatigue.h:46`「线程: 疲劳上下文 ctx-confined；材料曲线为只读视图」——该行**只**对「疲劳上下文」与「材料曲线视图」给出口径，**未**对进程级注册表的**并发写**给出口径。
- 失败码（头承诺）：【事实】`Fatigue.h:145-146`（Register）`XF_BAD_PARAM`（参数非法 / 数据点非升序 / 同名重复注册）；`Fatigue.h:309-310`（Ask）`XF_BAD_PARAM`（name 为 NULL）/ `XF_NOT_IMPLEMENTED`（未注册，MILD，不写 curve）。
- 实现状态：【事实】**两个都是桩**——`src/Solver/Fatigue/Stub.cpp:45-49`（Register）与 `:51-55`（Ask）恒返 `XF_NOT_IMPLEMENTED` ⇒ 今天这两条路径**不产生任何登记数据**。
- 曲线名长度/条数上限：【事实】**无**（该路径无实现 ⇒ 无定容）。

### 3.2 路径 B：分析级（`include/XF/Solver/FatigueCurve.h`）

- 归属：**分析**（`XfAnalysis* ana`）。【事实】`FatigueCurve.h:12-15`「**曲线必须归分析所有，而不是归进程所有**…**曲线随分析存活、随分析销毁释放**」。
- 生命周期：【事实】表随分析分配、随分析释放（落**族私有状态槽**，`FatigueCurve.h:30-32`）；实现见 `src/Solver/FatigueCurve/FatigueCurve.cpp:115-122`：

  ```
  115	    // ── ② 取本分析的族私有状态槽（**分配点唯一在分析层** ⇒ 随分析销毁释放）──
  116	    //   XF_BAD_PARAM（句柄形态非法）/ XF_STALE_HANDLE（世代号不匹配 ⇒ 分析已
  117	    //   销毁）/ XF_OOM（分析自己的 Arena 分配失败）——**原样外传**。
  118	    void* state = nullptr;
  119	    const XfStatus st = XfSolver_AskFamilyState(ana, XF_FAMILY_FATIGUE, 1, &state);
  120	    if (st != XF_OK) {
  121	        return st;
  122	    }
  ```

  ⇒ 分配点唯一在分析层 ⇒ 随分析 Arena 整体释放。
- 线程：【事实】`FatigueCurve.h:43-44`「曲线表 ctx-confined（随分析句柄存活，随它销毁而释放）；**内核不代为串行化** ⇒ 同一分析句柄的并发使用由调用方负责；不同分析之间可并行」。
- 失败码（头承诺 + 实现）：【事实】`FatigueCurve.h:120-124` 的矩阵块逐字：

```
122	 *   XfFatigueCurve_Register XF_BAD_PARAM / XF_STALE_HANDLE / XF_OOM / XF_NOT_IMPLEMENTED 无出参
123	 *   XfFatigueCurve_Ask      XF_BAD_PARAM / XF_STALE_HANDLE / XF_NOT_IMPLEMENTED          保持原值
```

  实现侧对应：`FatigueCurve.cpp:104-113`（空指针 / `structSize` 不符 / 点数越界 / 应力幅非升序 / 名字超长 ⇒ `XF_BAD_PARAM`）、`:119-122`（接缝码原样外传）、`:129-134`（同名重复 ⇒ `XF_BAD_PARAM`；表满 ⇒ `XF_OOM`）、`:160-161`（Ask 空指针 ⇒ `XF_BAD_PARAM`）、`:168-175`（接缝码 / 槽未建 ⇒ `XF_NOT_IMPLEMENTED`）、`:179-181`（查不到该名字 ⇒ `XF_NOT_IMPLEMENTED`，**不写** curve）。
- 实现状态：【事实】**已实现**（`src/Solver/FatigueCurve/FatigueCurve.cpp:100-154` Register、`:156-187` Ask）；已接线（`src/CMakeLists.txt:234` `Solver/FatigueCurve/FatigueCurve.cpp`；同文件 `:230-233` 记「`Solver/FatigueCurve/Stub.cpp` 已同批摘除」）。
- 定容（写入契约）：【事实】`FatigueCurve.h:47-56`（rev2）与 `src/Solver/SolverInternal.h:202-205`：

```
202	/// **疲劳曲线名**的容量（含 NUL；**定容**：族私有状态块是**一次分配**的定长块）
203	#define XF_FATIGUE_CURVE_NAME_CAP 64
204	/// **每分析可登记的曲线条数**上限（**定容**：同上 ⇒ 超限明确失败，不静默截断）
205	#define XF_FATIGUE_CURVE_CAP 32
```

  ⇒ 名字 ≤ 63 字符（含 NUL 64）；每分析 ≤ 32 条。
- 拷贝与视图语义：【事实】登记**深拷贝**（`FatigueCurve.cpp:136-152` 逐字段拷贝，只拷前 `points` 个点 + 三个标量）⇒ 宿主可在登记返回后释放自己的副本；回读是**借用只读视图**（`FatigueCurve.cpp:183-185` 指向分析自己的 Arena）⇒ 随分析销毁失效。
- 查找确定性：【事实】`FatigueCurve.cpp:86-94` 按**下标升序串行** `strcmp` ⇒ 同 (分析, 名字) 两次回读命中同一条目。
- 合法性校验口径：【事实】`FatigueCurve.cpp:64-80` —— `structSize` 逐字相符、`points ∈ [3, 32]`、`stress[]` **严格升序**（含 NaN 一并被拒）；`logN[]` **不校验**（头未要求它有序 ⇒ 不自造判据）。

### 3.3 两条路径对照表

| 维度 | 路径 A（进程级 · `Fatigue.h`） | 路径 B（分析级 · `FatigueCurve.h`） |
|---|---|---|
| 登记入口 | `XfFatigue_RegisterCurve`（`:303`） | `XfFatigueCurve_Register`（`:95-96`） |
| 回读入口 | `XfFatigue_AskCurve`（`:318`） | `XfFatigueCurve_Ask`（`:114-115`） |
| 归属 | **进程**（`Fatigue.h:296-298`） | **分析**（`FatigueCurve.h:12-15`） |
| 生命周期 | 无注销入口 · 不随分析释放（`Fatigue.h:296-298`） | 随分析存活 / 销毁释放（`FatigueCurve.h:12-15`、`:30-32`） |
| 线程口径 | 「疲劳上下文 ctx-confined；材料曲线为只读视图」（`Fatigue.h:46`） | 「ctx-confined…内核不代为串行化…不同分析之间可并行」（`FatigueCurve.h:43-44`） |
| 失败码 | `XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED`（`Fatigue.h:145-146`、`:309-310`） | `XF_BAD_PARAM` / `XF_STALE_HANDLE` / `XF_OOM` / `XF_NOT_IMPLEMENTED`（`FatigueCurve.h:122-123`） |
| 实现状态 | **桩**（`src/Solver/Fatigue/Stub.cpp:45-55`） | **已实现**（`src/Solver/FatigueCurve/FatigueCurve.cpp:100-187`） |
| 规范地位 | 「…⇒ **新代码不得**用它登记将要参与分析的曲线。」（`Fatigue.h:296-298`） | 「**规范路径只有一条**：登记曲线走本头的分析级入口。」（`FatigueCurve.h:17`） |

【事实】两表**互不串台**：`FatigueCurve.h:30-32`「**本入口不持有任何进程级状态**…进程级注册表（旧入口）不参与本入口的读路径，两者互不串台。」＋ `:21-23`「用旧入口登记的曲线**对族侧不可见**——族只查**分析级表**」。

---

## 4. 【事实】族侧今天能不能触达分析级表

### 4.1 ① 族入口的 `ctx` 是什么

【事实】`Fatigue.h:173` 逐字：「`@param[in]  ctx        疲劳上下文（含循环历程与应力场序列）。」；`Fatigue.h:46`「线程: 疲劳上下文 ctx-confined」。

【事实】公共面唯一的**层内上下文**类型是 `XfSolverCtx`（`include/XF/Solver/LayerCtx.h:77-81`）：

```
77	typedef struct XfSolverCtx {
78	    XfFaultCtx fault;        ///< **首个数据成员（偏移 0）**：故障槽（定长内嵌）
79	    int32_t     structSize;  ///< 本上下文的尺寸（== sizeof(XfSolverCtx)；**不占首字段**）
80	    void*       familyState; ///< 内核私有族状态表的挂载点（**宿主不得解引用**）
81	} XfSolverCtx;
```

【事实】`LayerCtx.h:12-17`：「L8 九个求解族（Fatigue / Fluid / Coupled / Explicit / Heat / Transient / Spectral / Nonlinear / Optimization）的公共入口第一参数都是 `void* ctx`（族头注写「层内上下文 ctx-confined」）…本头给出**唯一**的层内上下文类型与**借用**入口，九族入口签名**一字不改**。」

【事实】`include/XF/Solver/Fatigue.h:51-55` 的 include 清单 = `XF/Core/Status.h`、`XF/Core/Handle.h`、`XF/Core/Mem.h`、`XF/Mesh/Mesh.h`、`XF/Field/Field.h` ⇒ **不含** `XF/Solver/LayerCtx.h`、**不含** `XF/Core/Entity.h`。⇒ 疲劳头**不引用** `XfSolverCtx` 类型，只用 `void*`。

### 4.2 ② `ctx` 有没有分析句柄（`XfAnalysis`）的通路

【事实】**没有**。`XfSolverCtx` 的三个数据成员（`LayerCtx.h:78-80`）里**没有**分析句柄：`fault`（故障槽）/ `structSize` / `familyState`（`void*` 挂载点，**宿主不得解引用**）。公共面**没有**任何「ctx → `XfAnalysis`」的反查入口。

【事实】`LayerCtx.h:105-106`：「借用视图**不得跨分析使用**：一分析一 ctx（`XfSolver_AskFault` 的只读转发以「每分析唯一 ctx」为前提）。」

【事实】`XfAnalysis` 的类型声明在 `include/XF/Core/Entity.h:108`（`typedef XfHandle XfAnalysis;`，`:107`「整场分析句柄（**不透明**：创建于 `Solver/Analysis.h`）」）⇒ 任何在 `Fatigue.h` 里用 `XfAnalysis*` 的声明都**必须补 include**（`Fatigue.h` 今天没有）。

【事实】`ctx` 侧也**没有**「循环历程」的载体：`XfSolverCtx` 只有上述三成员 ⇒ 裁定 115 登记的 F7（「`XfFatigue_Life` 要的『循环历程』公共面**无载体**」⇒ `D-10:2757`）**今天依然成立**。

### 4.3 ③ 分析层有没有把「分析 → 族」的通道暴露给族（**逐字**）

【事实】**有**，两个**层内核内接缝**（声明在私有头 `src/Solver/SolverInternal.h:309-312`；定义在 `src/Solver/Analysis/Analysis.cpp`）：

```
299	/// **按 ctx 取族私有状态槽**（层内核内接缝）：`ctx` 必须是**某个存活分析**的内嵌
300	/// ctx（`&impl->ctx`）⇒ 由本层反查归属分析 ⇒ **分配点唯一仍在分析层**（族只填槽、
301	/// 不分配不释放）⇒ 族私有块随分析 Arena 释放（**无泄漏**）⇒ 且**不与族状态表争用**
302	/// 挂载点（表由本层挂在 `impl->ctx.familyState` 上 ⇒ 族不得自行占用该槽）。
...
309	XfStatus XfSolver_AskCtxFamilyState(XfSolverCtx* ctx, XfFamilyId fam, int32_t create,
310	                                    void** out);
311	XfStatus XfSolver_AskFamilyState(XfAnalysis* ana, XfFamilyId fam, int32_t create,
312	                                  void** out);
```

**接缝 1（按 ctx）** —— `src/Solver/Analysis/Analysis.cpp:1109-1118` 逐字：

```
1109	// ── 按 ctx 取族私有状态槽（**层内核内接缝**：声明在 src/Solver/SolverInternal.h）──
1110	//
1111	//   **为什么要有它**：族私有块的**分配点唯一**在分析层（裁定 78 的 D2/D6 ⇒ 从**分析
1112	//   自己的 Arena** 分配 ⇒ 随分析销毁整体释放）⇒ 族侧只填槽、不分配不释放。而**族
1113	//   入口拿到的只有 ctx**（不是分析句柄）⇒ 族侧无法自己触达分析层 ⇒ 由本层**反查
1114	//   归属分析**（ctx 是某个存活分析的 `&impl->ctx`）⇒ 代为打开通道。
1115	//   ⚠ **反查是受控的**：只认**分析层内嵌的 ctx** ⇒ 独立创建的 ctx 一律不认（⇒
1116	//     `XF_BAD_PARAM`）⇒ **不会**把别处的内存当成族私有块。
1117	//   ⚠ **不与族状态表争用**：表由本层挂在 `impl->ctx.familyState` 上 ⇒ 族**不得**自
1118	//     行占用该挂载点（否则先到者冲掉另一方 ⇒ 整族不可用）。
```

【事实】`Analysis.cpp:1139-1141` 的反查失败路径逐字：「`if (owner == nullptr) { return XF_BAD_PARAM;  // **不是分析层内上下文** ⇒ 通道不可用 }`」。

**接缝 2（按句柄）** —— `src/Solver/Analysis/Analysis.cpp:1154-1161` 逐字：

```
1154	// ── 族私有状态槽的借用入口（**层内核内接缝**：声明在 src/Solver/SolverInternal.h）──
1155	//   **为什么在分析层**：族私有状态块的**分配点唯一**在分析层（裁定 78 的 D2/D6：
1156	//   从**分析自己的 Arena** 分配 ⇒ 随分析销毁整体释放；**族只填槽、不分配、不
1157	//   释放**）⇒ 族侧取不到分析对象 ⇒ 由本层代为打开「句柄 → 分析私有数据」的通道。
1158	//   ⚠ **世代号判别在此处**：本层是唯一持有分析登记表的地方 ⇒ 能区分「句柄形态
1159	//     非法」（参数本身非法 ⇒ XF_BAD_PARAM）与「世代号不匹配」（分析已销毁 ⇒ 句柄
1160	//     悬空 ⇒ XF_STALE_HANDLE）——这两者在公共入口上**不可区分**（公共入口一律
1161	//     XF_BAD_PARAM）。
```

【事实】`Analysis.cpp:1172-1178` 逐字：`XF_HANDLE_VALID(*ana) != XF_OK` ⇒ `XF_BAD_PARAM`（形态非法）；`ResolveAnalysis(*ana) == nullptr` ⇒ `XF_STALE_HANDLE`（世代号不匹配 ⇒ 分析已销毁 ⇒ 句柄悬空）。

【事实】疲劳族自己的槽已经**存在**：`src/Solver/SolverInternal.h:114`「`XF_FAMILY_FATIGUE   = 4,  ///< 疲劳族（`Solver/Fatigue.h` · **分析级曲线表的宿主**）」；`XF_FAMILY_COUNT = 6`（`:116`）；`XfFamilyStateSize` 的 fatigue 分支在 `:269-270`；族私有状态块 `XfFatigueState`（曲线表）在 `:216-228`。

【事实】**耦合族已在用接缝 1**（同型先例，`src/Solver/Coupled/CoupledFault.cpp:137-148`）：

```
137	XfCoupledFaultState* StateOf(XfSolverCtx* c)
138	{
139	    if (c == nullptr) {
140	        return nullptr;
141	    }
142	    void* raw = nullptr;
143	    const XfStatus st = XfSolver_AskCtxFamilyState(c, XF_FAMILY_COUPLED, 0, &raw);
144	    if (st != XF_OK || raw == nullptr) {
145	        return nullptr;      // 槽未建 / ctx 不是分析层内上下文
146	    }
147	    return static_cast<XfCoupledFaultState*>(raw);
148	}
```

【事实】耦合族**在冻结头里写明了这条 ctx 契约**（`include/XF/Solver/CoupledFault.h:169-173`）：

```
169	 * @param[in]     ctx   层内上下文（**首字段是 XfFaultCtx**；父层据此写故障槽）。
170	 *         ⚠ **裁定 131 订正**：本入口要求 `ctx` 是**分析层内上下文**（由公共入口
171	 *         `XfSolver_AskCtx` 取得）⇒ 故障报告存放在**族私有状态槽**
172	 *         （非分析层内嵌）⇒ **报告通道不可用** ⇒ 数值失败路径返回 `XF_BAD_PARAM`
```

【事实】`src/CMakeLists.txt:251`：`target_include_directories(xf_solver PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Solver)` ⇒ `src/Solver/Fatigue/` 下的族实现可以裸文件名 `#include "SolverInternal.h"`（同型：`src/Solver/Coupled/CoupledFault.cpp:86`）。

### 4.4 结论（区分事实与推断）

- 【事实】**族侧今天在实现层有一条到分析级表的通路**：`ctx` → `XfSolver_AskCtxFamilyState(ctx, XF_FAMILY_FATIGUE, 0, &state)` → `XfFatigueState*`（内含 `entries[]` 曲线表）⇒ 族可**按名**查表。
- 【事实】**该通路不在公共面**（私有头 ⇒ 不入 ABI 快照；`SolverInternal.h:11-14`「本头是私有头（层内核内接缝），刻意不进公共面…也不参与 ABI 快照」）。
- 【事实】**该通路的硬约束**：`ctx` 必须是分析层内嵌 ctx（`Analysis.cpp:1115-1116`、`:1139-1141`）⇒ 独立创建的 ctx（公共入口 `XfSolverCtx_Init`，`LayerCtx.h:90`）**拿不到**分析级表。
- 【事实】**族侧今天没有用这条路**：`src/Solver/Fatigue/` 下只有 `Stub.cpp`（`src/Solver/Fatigue/Stub.cpp:57-61` 逐字）：

```
57	XfStatus XfFatigue_Life(void* ctx, const XfFatigueConfig* cfg, const char* curveName, XfFatigueResult* result)
58	{
59	    (void)ctx; (void)cfg; (void)curveName; (void)result;
60	    return XF_NOT_IMPLEMENTED;
61	}
```

- 【推断】「族怎么拿到曲线数据」今天的**真实缺口不是「有没有通道」，而是「族侧没写」**（`src/Solver/Fatigue/Fatigue.cpp` 不存在 ⇒ 裁定 130 `:3250` 自曝同款）。依据：§4.3 的接缝已在、耦合族已在用、族槽已存在。**反证条件**：若族实现被要求不得依赖 `src/Solver/SolverInternal.h`（层内私有头），此推断不成立。
- 【推断】**族侧写起来后仍缺一段**：曲线**名**到**数据**的解析可以走族槽（§4.3），但 `XfFatigue_Life` 还要「循环历程」⇒ 无载体（§4.2）⇒ 通道解决 ≠ 族能算。依据：`Fatigue.h:173` + `LayerCtx.h:77-81`。

---

## 5. 【事实】宿主今天能拿到什么

### 5.1 `Fatigue.h` 的族入口今天是不是桩

【事实】**全是桩**。`src/Solver/Fatigue/` 目录下**只有** `Stub.cpp`（目录清单实测）；该文件逐字自述（`:10-12`）：

```
10	 *      **本文件实现 Fatigue.h 的全部 6
11	 *      个入口**：公共头与实现是**一份**契约，桩按头聚合，可让「头删了声明」这类漂移在 `--check`
12	 *      里当场暴露，而不是散落在几十个手写文件里等人对账。
```

【事实】`src/CMakeLists.txt:229` 只接 `Solver/Fatigue/Stub.cpp` ⇒ 族无真实实现。⇒ **族侧今天没有可观察的数值行为**（与 `D-10:2757`「族侧判据仍无任何事实」一致）。

### 5.2 宿主若想用「分析级曲线」调族入口，现有公共面够不够

| 宿主要做的动作 | 现有公共面是否支持 | 依据 |
|---|---|---|
| ① 登记一条曲线到某个分析 | **够** | `XfFatigueCurve_Register`（`FatigueCurve.h:95-96`），已实现（`FatigueCurve.cpp:100-154`） |
| ② 回读该曲线（借用视图） | **够** | `XfFatigueCurve_Ask`（`FatigueCurve.h:114-115`），已实现（`FatigueCurve.cpp:156-187`） |
| ③ 把曲线**交给族**（让族用它算） | **不够** | 族是桩（§5.1）＋ 族侧无「名→数据」解析实现（§4.4）＋ `Fatigue.h` 的入口签名只有 `curveName` 而**无曲线数据形参**（`Fatigue.h:382-383`） |
| ④ 用**进程级**入口登记后让族看到 | **不够（且是设计上的不可能）** | `FatigueCurve.h:21-23`「用旧入口登记的曲线**对族侧不可见**——族只查**分析级表**」＋ 旧入口本身是桩（`Stub.cpp:45-55`） |
| ⑤ 让编排路径（`XF_STEPKIND_FATIGUE`）用上曲线 | **不够** | `Analysis.cpp:627-637`：`XF_STEPKIND_FATIGUE` 落 default ⇒ `XF_NOT_IMPLEMENTED`；且 `XfAnalysisSpec`（`include/XF/Solver/Analysis.h:129-136`）与 `XfStepSpec`（`:101-114`）**均无任何曲线字段** |

【事实】`Analysis.cpp:631-637` 逐字（未接线的理由，仍写着「曲线名」）：

```
631	        // ⚠ 本批**不接线**的族：其入口另需**无诚实来源**的参数
632	        //   · STATIC  → `XfNewton_Solve`   需**场**（分析对象不持有场）
633	        //   · COUPLED → `XfCoupled_Solve` 需**子问题回调**与**场**
634	        //   · FATIGUE → `XfFatigue_Life`   需**曲线名**
635	        //   ⇒ 用假参数凑 ⇒ 族会返回 `XF_BAD_PARAM`（把「未接入」伪装成
636	        //     「参数非法」）⇒ **不接**，走「未接入」的明确失败路径。
637	        return XF_NOT_IMPLEMENTED;
```

【推断】`Analysis.cpp:634` 的理由**一半已过期**：曲线**数据**的诚实来源已由分析级入口提供（§3.2），但**曲线名**的载体仍然没有（`XfAnalysisSpec`/`XfStepSpec` 无字段）⇒ 该分支今天**仍**不能接线，但理由应重述为「缺**名字载体** + 缺**族侧实现**」。依据：`FatigueCurve.h` 已落地 + `Analysis.h:101-136` 字段清单 + `D-10:3297`（真实前提 = 「宿主怎么把曲线交给内核」这条公共面通道）。

### 5.3 宿主侧的完整可行序列（今天就能跑通的部分）

【事实】依据 §3.2 与 `FatigueCurve.h:25-28`：`XfAnalysis_Create` → 曲线登记 → `XfAnalysis_AddStep` → `XfAnalysis_RunStep`（`FatigueCurve.h:25-27` 逐字：「**装配顺序只有一种（分析级登记要先有分析）**…「在 `XfAnalysis_Create` 之前登记」**不成立**」）。

【事实】登记成功**不**等于族里能查到：`FatigueCurve.h:21-23` 已明写该后果（宿主若「登记成功却在族里查不到曲线」，原因是**登记错了入口**，这不是缺陷）。

---

## 6. 【事实】裁定 113 / 115 的逐字要求

### 6.1 裁定 113（`docs/DEFECTS/D-10-dense-rulings.md:2711-2727`）

**标题（`:2711`）逐字**：

```
2711	## 裁定 113：**Fatigue 族的「诚实来源」归属** —— 曲线名**属宿主语义** ⇒ 内核**无权自造** ⇒ 编排路径**保持未接线**（**不是「缺来源」，是「来源在宿主那边」**）⇒ 要接线**必须**先定「宿主怎么把曲线交给内核」⇒ 那是**公共面变更** ⇒ 立 `L8-FAM-FATIGUE-SCOPE`
```

**依据（`:2714`）逐字**：

```
2714	- **裁定的依据**：① `include/XF/Solver/Fatigue.h` 的 `XfFatigue_RegisterCurve` 是**进程级注册表**（曲线由**宿主**注册）⇒ ⇒ **曲线名是宿主给的标识**；② `src/Solver/Analysis/Analysis.cpp` 的 `CallSolveBackend` 每次只推进**一个增量**、**只持有分析对象**（`impl`），而 `XfAnalysisSpec` / `XfStepSpec` **都没有任何「曲线」字段** ⇒ ⇒ 编排层**手里没有**曲线名 ⇒ ⇒ 无论族侧怎么写，编排路径**都拿不到诚实来源**。
```

**裁定本体（`:2715-2716`）逐字**：

```
2715	- **裁定 ⇒ Fatigue 族在编排路径上**保持未接线**（`XF_STEPKIND_FATIGUE` 继续走「后端未接入」的明确失败路径）**，理由**不是**「还没找到来源」，而是：
2716	  - ⇒ **来源在宿主那边**（材料曲线库是**宿主的资产**）⇒ ⇒ **内核不得自造**（自造 = 造一个假曲线名 = 运行时找不到曲线 = **伪成功/伪失败**）⇒ ⇒ 「族侧写槽」这一步**必须知道要算哪条曲线**⇒ ⇒ 编排层**无从得知** ⇒ ⇒ **接线的前提在公共面，不在族侧**。
```

**三条路与方向（`:2717-2722`）逐字**：

```
2717	- **⚠ 接线的前提（公共面变更 ⇒ 须走接口评审 + minor 提升）**：把「宿主持有的曲线」交给内核，**只有三条路**（**由我裁定方向，不替组员实现**）：
2718	  1. **加到 `XfAnalysisSpec`**（分析级曲线：整条分析用同一族曲线）⇒ **改冻结头** ⇒ 破坏性变更；
2719	  2. **加到 `XfStepSpec`**（步级曲线：每步可换曲线）⇒ **改冻结头** ⇒ 破坏性变更；
2720	  3. **曲线注册表**从**进程级**改为**分析级**（随分析存活 ⇒ 与私有表同寿）**且**由**宿主在分析创建前**注册 ⇒ ⇒ **改现有公共入口的语义**（`XfFatigue_RegisterCurve` 的生命周期）⇒ 同样是**破坏性变更**，但**不改签名**。
2721	  ⇒ ⇒ **裁定：走第 3 条**（**签名不动** ⇒ ABI 条目数不变 ⇒ 破坏性最小）⇒ ⇒ 宿主在 `XfAnalysis_Create` 之前注册曲线，曲线随分析销毁释放 ⇒ 族侧拿到的曲线名才**有诚实来源** ⇒ ⇒ 但这仍**要求宿主在创建分析前知道要用哪些曲线** ⇒ ⇒ 宿主侧的**装配顺序**成为新的公共约定 ⇒ ⇒ 须在裁定里写明。
2722	  ⇒ ⇒ 立 **`L8-FAM-FATIGUE-SCOPE`**（**先出方案对比 + 公共面影响评估，不代裁**；⚠ 我已把方向钉到第 3 条，但**具体形态**（注册表改分析级 ⇒ 入口签名要不要加「归属哪个分析」的参数 ⇒ **那又回到第 1/2 条**）**仍须组员出方案、我裁**）。
```

**登记（`:2724`）逐字**：

```
2724	- **⚠ 登记（不假装覆盖）**：① 进程级曲线注册表**在并发多分析场景下是共享的**（两个分析用同名曲线会互相覆盖/共用）⇒ 这是**现存的**语义风险，**本裁定不修**（修它 = 走第 3 条）⇒ 登记；② `Fatigue` 族**今天完全未落地**（实现是桩）⇒ 族侧的**收敛判据**（寿命评估的「不收敛」是什么意思）**尚无任何事实**⇒ ⇒ 即便公共面问题解决，**族侧仍需先立判据** ⇒ 登记。
```

### 6.2 裁定 115（`docs/DEFECTS/D-10-dense-rulings.md:2749-2762`）

**标题（`:2749`）逐字**：

```
2749	## 裁定 115：Fatigue 族的公共面方案 ⇒ **走丙-3**（新增携带归属的入口 · 旧入口一字不动）—— **甲/乙 否决**（只解决「算哪条曲线」，不解决「曲线归谁」）+ **订正裁定 113 的一句**（装配顺序自相矛盾）
```

**采信事实（`:2752`）逐字**：

```
2752	- **采信的实测事实（负责人复核方向一致）**：`XfFatigue_RegisterCurve(const char*, const XfFatigueCurve*)`（`include/XF/Solver/Fatigue.h:151`）**无归属参数** ⇒ 「注册表改分析级」在「签名不动」前提下**不可直接实现**（唯一物理解法要进程级待绑定池 = **静态可变全局状态** ⇒ 违反内核纪律）；`XfAnalysisSpec` / `XfStepSpec` 均**无曲线字段** ⇒ 甲/乙 都要**改已发布结构体**。
```

**丙-3 采纳 / 丙-2 否决（`:2754`）逐字**：

```
2754	- **⚠ 丙-3 采纳为唯一形态**：**新增携带归属的入口、旧入口一字不动** ⇒ 同时满足「旧签名不动」+「曲线随分析销毁释放」+「对既有宿主零破坏」⇒ **ABI 纯新增零删除**（实测 `abi.py` **2541 → 2544（+2 FN +1 头标记）**、`abi_ptr` 绿、`sizeof` 不变）⇒ **非破坏性**。⚠ **丙-2（改既有签名）否决**：实测**条目数 2541 一字不动但 `abi.py` 照样判红（−1/+1 FN）** ⇒ 且符号名不变 ⇒ 旧二进制仍能调用 ⇒ **可能静默错参** ⇒ 风险高于丙-3。
```

**订正裁定 113 一句 / 认账口径（`:2755-2756`）逐字**：

```
2755	- **⚠ 订正裁定 113 的一句（组员实测推翻）**：裁定 113 写「宿主在 `XfAnalysis_Create` **之前**注册」⇒ **与「注册表分析级」互斥**（分析级注册**先要有分析**）⇒ **装配顺序只能是** `XfAnalysis_Create` → 曲线注册 → `XfAnalysis_AddStep` → `XfAnalysis_RunStep` ⇒ 裁定 113 该句**作废**，以本条为准。
2756	- **⚠ 认账口径（写进台账，防再犯）**：「**ABI 条目数不变 ≠ ABI 零变化**」⇒ 台账凡写「条目数不变 ⇒ 非破坏性」的表述**一律订正**为「**须以 `tools/abi.py --check` 判绿为准**」（丙-2 实测：2541 条不动，G5 判红）。
```

**族侧登记（`:2757`）逐字**：

```
2757	- **族侧（族仍是生成桩 `src/Solver/Fatigue/Stub.cpp` ⇒ 族侧判据仍无任何事实）**：裁定 113 登记②成立；组员另给 **F1–F7 判据候选与取证要求**，并**新发现三个缺口**：**F4/F5**（`XfFatigueResult` **既无网格尺寸字段、也无曲线名字段**，却有对应散文承诺；且该结构体**无 `structSize`** ⇒ 加字段**无版本护栏**，风险高于改版本化结构体）· **F7**（`XfFatigue_Life` 要的「循环历程」公共面**无载体** ⇒ 与「曲线名」同类的**第二个诚实来源缺口**）⇒ 三项**登记待办**，不进本条裁决范围。
```

**落地批次（`:2758`）与新头形态（`:2759`）逐字**：

```
2758	- **落地批次（裁定）**：**F0 公共面裁定（本条）→ F1 公共面一次性落地（**新公共头 + 新入口 + 分析级表**）→ F2 族侧判据取证 → F3 族侧实现 + 接线 → F4 撤承诺（末步；裁定 164⑥ 硬约束）** ⇒ **F4 必须最后**（承诺与实现分离 ⇒ 先落地再撤）。
2759	- **⚠ 新公共头的形态（负责人定，与 ADR-0016 一致）**：新增入口 ⇒ **新建头** `include/XF/Solver/FatigueCurve.h`（守卫 `XF_SOLVER_FATIGUECURVE_H`），承载「**分析级曲线登记**」：新入口形如 `XfStatus XfFatigueCurve_Register(XfAnalysis* ana, const char* name, const XfFatigueCurve* curve);` ⇒ 旧 `XfFatigue_RegisterCurve` **保留但冻结为非规范**（裁定 79 D5 的同款处置：保留 ABI 兼容、**不再允许表达规范语义**）⇒ 曲线数据随分析存活、随分析销毁释放（分析级表 ⇒ 落族私有状态槽，裁定 78 D2/D6）。
```

### 6.3 裁定 130 / 131 的相关段落（族侧现状与接缝的由来）

【事实】`D-10:3250`（裁定 130 的登记）逐字：

```
3250	- **⚠ 登记（组员自曝的三条，如实收下）**：① **族侧未接线**：`src/Solver/Fatigue/Fatigue.cpp` **不存在**（族仍是桩）⇒ 「族只查分析级表」这半边**无事实**；旧入口今天恒返 `XF_NOT_IMPLEMENTED` ⇒ 「旧入口登记 ⇒ 分析级查不到」这半断言**由桩本身保证**（组员只断言了「两张表互不可见」这一**语义** ⇒ 将来旧入口落地后仍成立）⇒ **族侧接线**列入待办；② 视图「随分析销毁失效」只能**间接**验证（销毁后句柄变 `XF_STALE_HANDLE`）⇒ **无 ASan 悬空读断言** ⇒ **待办**（ASan 构型）；③ 组员改动的 `src/Solver/SolverInternal.h`（族槽 + 层内接缝 `XfSolver_AskFamilyState`）与 `src/Solver/Analysis/Analysis.cpp`（接缝实现，含**世代号判别** ⇒ 兑现冻结头的 `XF_STALE_HANDLE` 承诺）⇒ **我复核后接受**（公共面零变化 ⇒ ABI 零贡献；接缝的必要性成立：族私有块的**分配点唯一**在分析层 ⇒ 族侧取不到分析对象）。
```

【事实】`D-10:3262`（裁定 131 追加的接缝）逐字：

```
3262	  2. **新增层内核内接缝 `XfSolver_AskCtxFamilyState(ctx, fam, create, out)`**（声明在层内私有头 · 定义在 `Analysis.cpp`）：**按 ctx 反查归属分析**（`&impl->ctx == ctx` ⇒ **只认分析层内嵌 ctx**）⇒ 由分析层代为「分配点唯一」地建表/建槽 ⇒ ⇒ **族侧只填槽、不分配、不释放** ⇒ ⇒ **公共面零变化**（层内私有头 ⇒ 不入 ABI 快照）。
```

【事实】`D-10:3297`（本项的队列由来）逐字：

```
3297	- **⚠ 登记（队列侧）**：`L8-FAM-FATIGUE-VERDICT` 的原 blocker `L8-FAM-FATIGUE-CURVE-PUBLIC` **已 done** ⇒ 但**它不是真前提** ⇒ **裁定 113**（曲线名属**宿主语义** ⇒ 内核无权自造 ⇒ 编排路径**保持未接线**）⇒ 真实前提 = 「**宿主怎么把曲线交给内核**」这条**公共面通道** ⇒ 新立 `L8-FAM-FATIGUE-CURVE-CHANNEL`（owner = **负责人** ⇒ 公共面契约设计**不派组员**）⇒ `L8-FAM-FATIGUE-VERDICT` **维持 blocked**（避免「阻塞源已完成 ⇒ 误判为可开工」）。
```

### 6.4 「丙-3」在裁定 115 里的**确切所指**

【事实】裁定 115 的「丙」= 裁定 113 `:2720` 的**第 3 条**（注册表改分析级）；「丙-3」= 该条下的**第三种形态** = **新增携带归属的入口、旧入口一字不动**（`:2749` 标题、`:2754` 正文、`:2759` 新头形态）。【事实】裁定 115 **裁的是「登记通道」**（谁能登记、曲线归谁）；【推断】它**没有**裁「消费通道」（族怎么把名字变成数据）⇒ 后者正是本项的题目。依据：`:2751-2761` 全段未出现「族侧怎么取曲线」的字样；`:2757` 明确把族侧列为**待办**。

---

## 7. 【事实】三个候选通道的事实面影响（**不裁定，只列事实**）

> **共同的三个提问**（按任务要求逐候选回答）：① `include/XF/Solver/Fatigue.h` 的**原型是否变**（ABI 影响）；② 宿主侧的**迁移代价**（旧入口怎么办）；③ 与裁定 113/115 的**一致 / 冲突点**。

### 7.1 候选甲：宿主按名解析出曲线数据后，把数据传给族入口（族入口输入由「名字」变「数据」）

| 维度 | 事实 |
|---|---|
| ① 原型是否变 | 【事实】**变**（若沿用 E4 入口）：`Fatigue.h:382-383` 的 `const char* curveName` 换成 `const XfFatigueCurve* curve` ⇒ 动 ABI 基线 `docs/ABI/XF_0.2.0-abi.txt:2169` 的 FN 行 ⇒ 【事实】裁定 115 `:2754` 已实测「丙-2（改既有签名）…条目数一字不动但 `abi.py` 照样判红（−1/+1 FN）…**可能静默错参**」⇒ 须 minor 提升 + 接口评审 + `abi.py --accept` 重基线。**或**按 ADR-0016 **新建头 + 新入口**（`docs/DEFECTS/adr_draft_d04_d06.md:80`「**ADR-0016**（新增入口一律新建头、不改已冻结头）」、`:292`）⇒ 旧 `XfFatigue_Life` 一字不动。 |
| ① 附注（既有同型先例） | 【事实】**E6 `XfFatigue_Damage` 已经是「收数据指针」的形状**（`Fatigue.h:441-443`）⇒ 候选甲与族内既有风格**同构**；【事实】但 `XfFatigue_Damage` **没有 ctx、没有名字**，是纯函数式入口。 |
| ② 宿主迁移代价 | 【事实】宿主须先 `XfFatigueCurve_Ask(ana, name, &curve)`（`FatigueCurve.h:114-115`）拿**借用只读视图**（`FatigueCurve.cpp:183-185` 指向分析 Arena）⇒ 视图**随分析销毁失效**（`FatigueCurve.h:110-111`）⇒ 宿主须在分析存活期内用完；【事实】宿主还须**自己持有 `ana`** ⇒ 宿主侧多一个依赖。**旧入口怎么办**：若走「新建头 + 新入口」，旧 `XfFatigue_Life` 的 `curveName` 语义**未定义** ⇒ 族要么两条路都实现，要么旧入口恒返 `XF_NOT_IMPLEMENTED`（**新契约** ⇒ 须写进散文 + 失败矩阵块）。 |
| ③ 与裁定 113/115 | 【事实】与裁定 113 `:2716`「『族侧写槽』这一步**必须知道要算哪条曲线**」**一致**（宿主解析后族确实知道算哪条）。【事实】与裁定 115「丙-3 采纳」「旧入口一字不动」**不直接冲突**（丙-3 裁的是登记通道）。【事实】**冲突点**：与**现冻结头** `FatigueCurve.h:34-36` 的承诺冲突——「本头**不新增族入口、不改 `Fatigue.h`**」⇒ 要改须走 ADR-0016 新头 + 负责人裁定（`adr_draft_d04_d06.md:80`、`:292`）。 |
| ④ 缺口 | 【事实】**族侧仍然缺「循环历程」**（`Fatigue.h:173` + `LayerCtx.h:77-81` ⇒ 无载体）⇒ 候选甲不解决它。 |

### 7.2 候选乙：族入口新增一个分析句柄形参（族自己去分析级表取）

| 维度 | 事实 |
|---|---|
| ① 原型是否变 | 【事实】**变**（若沿用 E4 入口）：`Fatigue.h:382-383` 增一个 `XfAnalysis* ana` 形参 ⇒ 同 §7.1① 的 ABI 后果（`abi.py` 判红 ⇒ minor 提升 + 接口评审）。**或**新建头 + 新入口（ADR-0016）。 |
| ① 附注（头依赖） | 【事实】`XfAnalysis` 的类型声明在 `include/XF/Core/Entity.h:108`；【事实】`Fatigue.h:51-55` **未** include `XF/Core/Entity.h` ⇒ **改 `Fatigue.h` 用 `XfAnalysis*` 必须补这一条 include**（`FatigueCurve.h:65` 就是这么做的：`#include "XF/Core/Entity.h"`）。 |
| ② 宿主迁移代价 | 【事实】宿主**必须**持有 `ana` 并传进去 ⇒ 与候选甲**同样的依赖增量**；【事实】宿主**不必**自己解析名字（解析在族内）⇒ 这一点比候选甲少一步。**旧入口怎么办**：同 §7.1②（要么两条路都实现，要么旧入口返 `XF_NOT_IMPLEMENTED`）。 |
| ③ 与裁定 113/115 | 【事实】与裁定 113 `:2716` **一致**（族知道算哪条）。【事实】与裁定 131 `:3260` 的自订正**同向但不等价**——裁定 131 的结论是「**耦合族入口只有 `ctx`、没有分析句柄** ⇒ **族侧触不到**分析层持有的族表 ⇒ ⇒ ⇒ **原处方缺一个环节**」⇒ 当时选的解法是**层内接缝**（`D-10:3262`）⇒ 【推断】**候选乙与裁定 131 的既有结论方向相反**（裁定 131 认为「给族加分析句柄」这条路当时不成立，改走层内接缝）⇒ 若走候选乙，须**明文说明为何推翻/不适用裁定 131 的自订正**。依据：`D-10:3260` 的原文与 `:3262` 的落法。 |
| ④ 缺口 | 【事实】同 §7.1④：循环历程仍无载体。 |

### 7.3 候选丙：保持名字形参不变，由内核侧在**层内**建立「名字 → 数据」的查找通路

| 维度 | 事实 |
|---|---|
| ① 原型是否变 | 【事实】**不变** ⇒ `Fatigue.h:382-383` 与 ABI 基线 `:2169` **逐字不动** ⇒ 【推断】ABI 快照零漂移（依据：ABI 条目取自公共头的 FN 行 ⇒ 不改头即不改条目）。【事实】**公共面零变化**的先例已有两处：裁定 130 `:3250`（接缝「公共面零变化 ⇒ ABI 零贡献」）与裁定 131 `:3262`（「**公共面零变化**（层内私有头 ⇒ 不入 ABI 快照）」）。 |
| ① 附注（现成的实现路径） | 【事实】接缝**已存在**：`XfSolver_AskCtxFamilyState`（`SolverInternal.h:309-310` / `Analysis.cpp:1119-1152`）+ 族槽**已存在**：`XF_FAMILY_FATIGUE`（`SolverInternal.h:114`）+ 曲线表**已存在**：`XfFatigueState.entries[]`（`SolverInternal.h:224-228`）⇒ 【推断】族侧只需：把 `void* ctx` 视作 `XfSolverCtx*` → 取族槽 → 在 `entries[]` 里按名 `strcmp`（同 `FatigueCurve.cpp:86-94` 的确定性口径）⇒ **不需要新公共入口、不需要新头**。 |
| ① 附注（散文承诺已经同向） | 【事实】`include/XF/Solver/FatigueCurve.h:34-36` 逐字：<br>`34	 *      **与族侧的边界**：`Fatigue.h` 的 `XfFatigue_Life` 与`<br>`35	 *      `XfFatigue_CriticalPlane` 的 `curveName` 形参指向**本分析内**登记的`<br>`36	 *      曲线 ⇒ 本头**不新增族入口、不改 `Fatigue.h`**。`<br>⇒ 【推断】候选丙 = **兑现现有冻结头散文**的语义（族按名解析**本分析内**曲线）⇒ 与该头注**同向**。⚠ 该散文有**一处事实错误**（见 §8.2-①）。 |
| ② 宿主迁移代价 | 【事实】**最小**：宿主仍按 `Create → 登记 → AddStep → RunStep` 装配（`FatigueCurve.h:25-28`），**不需要**在调用族前自己解析名字 ⇒ 【事实】但族侧会新增一条**契约**：`ctx` 必须是**分析层内嵌 ctx**（`Analysis.cpp:1115-1116`、`:1139-1141`）⇒ 宿主若用**独立创建**的 ctx（公共入口 `XfSolverCtx_Init`，`LayerCtx.h:90`）调族 ⇒ 通道不可用 ⇒ 须在**冻结头散文**里写明（**同型先例**：耦合族 `CoupledFault.h:169-173` rev4 就是纯散文写明 ⇒ ABI 条目逐字不动 ⇒ `D-10:3264` 记「**不构成契约变更面扩大**」）。 |
| ③ 与裁定 113/115 | 【事实】与裁定 113 `:2711`「曲线名**属宿主语义** ⇒ 内核**无权自造**」**一致**（名字仍是宿主给的标识；内核只是**在分析级表里按名查**，不造名）。【事实】与裁定 113 `:2716`「内核不得自造」**一致**。【事实】与裁定 115 `:2757`「族侧（族仍是生成桩…）…**族侧接线**列入待办」**一致**（候选丙缺的正是族侧实现）。【事实】与裁定 115 `:2754`「丙-3 采纳…旧入口一字不动」**一致**（候选丙不改任何公共头）。【事实】**冲突点/需注意**：① 裁定 115 `:2757` 登记的 F7（循环历程无载体）在候选丙下**仍未解**；② 族侧引入对**层内私有头**的依赖 ⇒ 与 ADR-0027/裁定 129 的「内部符号必须留在内部」口径**同向**（`adr_draft_d04_d06.md:290-291`）⇒ 但【推断】这是**族实现内部**的依赖，不进公共面 ⇒ 不构成「把实现细节冻结成对外契约」。 |
| ④ 缺口 | 【事实】同 §7.1④：循环历程仍无载体（`Fatigue.h:173` + `LayerCtx.h:77-81`）。 |

### 7.4 三候选的事实面对照（**不排序、不推荐**）

| 事实维度 | 甲（宿主解析后传数据） | 乙（族入口加分析句柄） | 丙（名字形参不动 · 层内查找） |
|---|---|---|---|
| `Fatigue.h` 原型是否变 | **变**（或新建头新入口） | **变**（或新建头新入口） | **不变** |
| ABI 影响面 | 动 `abi.txt:2169` FN 行 ⇒ `abi.py` 判红 ⇒ minor 提升 + 接口评审 | 同左 | **零**（不改公共头） |
| 是否需新增公共入口/新头 | 若改签名 ⇒ 否；若保留旧入口 ⇒ **是**（ADR-0016） | 同左 | **否** |
| 是否需在 `Fatigue.h` 补 include | 否 | **是**（`XF/Core/Entity.h`，因 `XfAnalysis` 声明于 `Entity.h:108`） | 否 |
| 宿主侧新增步骤 | 调族前 `XfFatigueCurve_Ask` 取视图 | 持有并传入 `ana` | **无新增**（装配顺序不变） |
| 旧入口（`XfFatigue_Life`）怎么办 | 语义待定（要么双路实现，要么恒返 `XF_NOT_IMPLEMENTED`） | 同左 | **不动**（继续持名） |
| 新增的契约约束 | 视图随分析销毁失效 | `ctx` 与 `ana` 必须同属一个分析（**目前无门禁强制**） | `ctx` 必须是**分析层内嵌 ctx**（独立 ctx ⇒ 通道不可用） |
| 与裁定 115 `:2759`「本头不新增族入口、不改 `Fatigue.h`」 | **冲突**（除非走新头） | **冲突**（除非走新头） | **一致** |
| 与裁定 131 `:3260-3262`（层内接缝的由来） | 中性 | **方向相反**（裁定 131 明确不采「族加分析句柄」这条路） | **同向**（同型接缝已有耦合族先例） |
| 与裁定 113 `:2711`（曲线名属宿主语义） | 一致 | 一致 | 一致（名字仍是宿主给的标识） |
| 解决「循环历程无载体」（F7） | 否 | 否 | 否 |

---

## 8. 现状核对：`docs/DEFECTS/evidence/fatigue_curve_ownership.md` 的结论是否仍成立

> **不重复**该报告的内容，只核对**仍成立 / 已过期 / 有出入**。

### 8.1 逐条核对

| 前序报告的条目 | 现状 | 证据 |
|---|---|---|
| §8.1-1/§1.2：ABI 基线 **2541** 条 | **已过期** | 【事实】当前 `docs/ABI/XF_0.2.0-abi.txt` = **2582** 条（§1.3）；裁定 130 `:3252` 亦记「`docs/ABI/XF_0.2.0-abi.txt`（2582 条）」 |
| §8.1-6：仓库 `abi.py --check` **当前就是红的**（因未跟踪的 `FaultText.h`） | **已过期** | 【事实】`FaultText.h` 已进 ABI 基线（裁定 114 `:2738` 记「2541 → **2543（+2）**」），本项 `git status` 干净 ⇒ 该污染已消除 |
| §3.3.3 / D-3：分析级曲线表落**族私有状态槽** | **已落地** | 【事实】`SolverInternal.h:114`（`XF_FAMILY_FATIGUE`）+ `:224-228`（`XfFatigueState`）；裁定 130 `:3229` |
| §3.3.3 / D-5：新入口实现落**分析层 / 族侧文件** | **已落地（族侧文件）** | 【事实】实现落在 `src/Solver/FatigueCurve/FatigueCurve.cpp`（不是 `Analysis.cpp`）⇒ 靠接缝 `XfSolver_AskFamilyState` 触达分析层（`FatigueCurve.cpp:119`） |
| §3.3.3 / D-4：公共入口落**新头** `FatigueScope.h` | **已落地（头名不同）** | 【事实】实际新建的是 `include/XF/Solver/FatigueCurve.h`（裁定 115 `:2759` 指定）⇒ 候选名 `FatigueScope.h` 未被采用 |
| §3.3.3 / D-6：双注册表同名谁赢 | **今天不成立（ moot）** | 【事实】进程级两个入口**仍是桩**（`Stub.cpp:45-55` 恒返 `XF_NOT_IMPLEMENTED`）⇒ 进程级表**不存在** ⇒ 暂无二义；【事实】`FatigueCurve.h:30-32` 写明两表不串台、`:21-23` 写明旧入口登记对族侧不可见 ⇒ 口径是「只查分析级表」 |
| §5.2 F7：ctx 是否承载「循环历程」（当时**未取证**） | **已取证：否** | 【事实】`XfSolverCtx` 仅三成员（`LayerCtx.h:77-81`）⇒ **无**循环历程载体 |
| §8.1-13 / F17：Fatigue 族实现仍是生成桩 | **仍成立** | 【事实】`src/Solver/Fatigue/` 下只有 `Stub.cpp`（`Stub.cpp:57-61`） |
| §8.1-7 / F11：`XF_STEPKIND_FATIGUE` 走「后端未接入」 | **仍成立**（但理由需重述） | 【事实】`Analysis.cpp:627-637` 仍 `return XF_NOT_IMPLEMENTED`；【推断】理由的**一半**已过期（曲线**数据**来源已由分析级入口提供），仍缺的是**名字载体** + **族侧实现**（§5.2） |
| §8.1-8 / F7·F8：`XfAnalysisSpec` / `XfStepSpec` 无曲线字段 | **仍成立** | 【事实】`include/XF/Solver/Analysis.h:129-136` / `:101-114`（字段清单逐字核对） |
| §8.1-12 / F18：`XfFatigueResult` 无 `structSize` / 网格尺寸 / 曲线名 | **仍成立** | 【事实】`Fatigue.h:116-127`（逐字核对） |
| §5.1：族侧**必须**每次返 `XF_OK` 写判定（裁定 78 D9） | **未核对** | 本项未读 `include/XF/Solver/Convergence.h`（读范围外，见 §10） |
| §6 D-7：族侧从哪取曲线（倾向 A = 保留 `curveName`、族在族私有槽按名查） | **今天**已有落地物 | 【事实】`XfSolver_AskCtxFamilyState`（`SolverInternal.h:309-310` / `Analysis.cpp:1119-1152`）+ `XF_FAMILY_FATIGUE` 槽 + `XfFatigueState.entries[]` ⇒ 该倾向**已具备实现条件**（本项 §7.3） |

### 8.2 与现有台账**不符 / 需订正**之处

- ① 【事实】**冻结头互相矛盾（新增发现）**：`include/XF/Solver/FatigueCurve.h:34-35` 逐字：

  ```
  34	 *      **与族侧的边界**：`Fatigue.h` 的 `XfFatigue_Life` 与
  35	 *      `XfFatigue_CriticalPlane` 的 `curveName` 形参指向**本分析内**登记的
  ```

  但【事实】`XfFatigue_CriticalPlane` 的原型（`include/XF/Solver/Fatigue.h:411-414`；ABI 基线 `:2170`）**没有** `curveName` 形参（它的形参是 `elemId` / `stress` / `steps` / `normal` / `param`）⇒ 该散文**描述了一个不存在的形参**。
  【推断】这是一处**散文缺陷**（不影响 ABI：散文不入 ABI 快照）⇒ 订正途径是**纯散文**（与耦合族 rev4 同一处置 ⇒ `D-10:3264`「**纯散文** ⇒ 接口/字段/枚举/宏**一字未动** ⇒ **ABI 条目逐字不动**」）。**本项不代裁、不改**（`include/` 是冻结头，且本项只出报告）。
  ⚠ 该矛盾**正好落在本题上** ⇒ 负责人在裁通道形态时**必须同时处理这句话**（它现在是候选丙的唯一「公共面背书」，但其中一半是错的）。

- ② 【事实】**ABI 基线数字过期**（§8.1 前两行）：前序报告 §1.2 / §4 的全部 ABI 读数（2541 / 2542 / 2544）都是**落地前**的副本实测 ⇒ 今天不可直接引用（当前 2582）。【推断】各变体的**相对**结论（纯新增 = 零破坏；改签名 = 条目数可能不变但 G5 判红）**仍成立**（裁定 115 `:2754`/`:2756` 已把它写进台账口径）。**反证条件**：若有人按旧数字做判断 ⇒ 需重测。

- ③ 【事实】**前序报告 D-6（双注册表同名谁赢）今天 moot**（§8.1）：进程级两入口是桩 ⇒ 进程级表不存在 ⇒ 暂无二义；但「若将来落地旧入口 ⇒ 优先级规则仍缺」这一条**未解**（`FatigueCurve.h:21-23` 的口径是「族只查分析级表」⇒ 相当于裁定了「不查进程级」⇒ 二义被**规避**而非**解决**）。

- ④ 【事实】**`Analysis.cpp:634` 的未接线理由文本已半过期**（§5.2）：曲线数据来源已落地，仍缺名字载体与族侧实现。

---

## 9. 事实 / 推断 分离汇总（**本项不代裁**）

### 9.1 【事实】清单（编号可复核）

| # | 事实 | 定位 |
|---|---|---|
| FA-1 | 族头 6 个入口中只有 `XfFatigue_Life` 带曲线名形参 | `Fatigue.h:382-383` |
| FA-2 | `XfFatigue_Damage` 直接收曲线数据指针；`XfFatigue_CriticalPlane` 不碰曲线 | `Fatigue.h:441-443` / `:411-414` |
| FA-3 | 进程级登记/回读两个入口**都是桩** | `src/Solver/Fatigue/Stub.cpp:45-55` |
| FA-4 | 分析级登记/回读两个入口**已实现** | `src/Solver/FatigueCurve/FatigueCurve.cpp:100-187` |
| FA-5 | 曲线表住 `XF_FAMILY_FATIGUE` 族私有状态槽，随分析 Arena 释放 | `SolverInternal.h:114` / `:224-228`；`Analysis.cpp:487-522`（`EnsureFamilyState`）、`:1091`（`XfArena_Destroy`） |
| FA-6 | 层内核内接缝 `XfSolver_AskCtxFamilyState` / `XfSolver_AskFamilyState` **已存在** | `SolverInternal.h:309-312`；`Analysis.cpp:1119-1152`、`:1162-1189` |
| FA-7 | 接缝要求 ctx 是**分析层内嵌 ctx**；否则 `XF_BAD_PARAM` | `Analysis.cpp:1115-1116`、`:1139-1141` |
| FA-8 | 耦合族**已按此先例**取族私有状态 | `src/Solver/Coupled/CoupledFault.cpp:137-148`、`:170-182` |
| FA-9 | 耦合族在**冻结头散文**里写明了 ctx 契约（rev4） | `include/XF/Solver/CoupledFault.h:169-173`；`D-10:3264` |
| FA-10 | `void* ctx` 的公共面唯一类型是 `XfSolverCtx`，**无分析句柄、无循环历程载体** | `LayerCtx.h:77-81` |
| FA-11 | `Fatigue.h` **未** include `LayerCtx.h` / `Entity.h` | `Fatigue.h:51-55` |
| FA-12 | `XfAnalysis` 声明在 `Core/Entity.h:108` | `include/XF/Core/Entity.h:108` |
| FA-13 | 编排路径 `XF_STEPKIND_FATIGUE` 仍走「后端未接入」 | `Analysis.cpp:627-637` |
| FA-14 | `XfAnalysisSpec` / `XfStepSpec` 均无曲线字段 | `include/XF/Solver/Analysis.h:129-136` / `:101-114` |
| FA-15 | 冻结头散文已承诺「`curveName` 指向本分析内登记的曲线」+「不新增族入口、不改 `Fatigue.h`」 | `FatigueCurve.h:34-36` |
| FA-16 | 该散文提到的 `XfFatigue_CriticalPlane` 的 `curveName` 形参**不存在** | `FatigueCurve.h:34-35` vs `Fatigue.h:411-414` |
| FA-17 | 裁定 113 钉「曲线名属宿主语义 ⇒ 编排路径保持未接线 ⇒ 走第 3 条」 | `D-10:2711`、`:2716`、`:2720-2722` |
| FA-18 | 裁定 115 钉「丙-3（新增携带归属的入口 · 旧入口一字不动）」+ 订正装配顺序 | `D-10:2749`、`:2754`、`:2755`、`:2759` |
| FA-19 | 裁定 115 的「丙-3」裁的是**登记通道**，族侧消费通道**未裁** | `D-10:2751-2761`（无「族侧怎么取曲线」条目）+ `:2757` |
| FA-20 | 裁定 130 登记「族侧未接线 ⇒『族只查分析级表』这半边**无事实**」 | `D-10:3250` |
| FA-21 | 裁定 131 追加 `XfSolver_AskCtxFamilyState`（公共面零变化）并自订正「族加分析句柄」那条处方 | `D-10:3260-3262` |
| FA-22 | 本项队列项 `L8-FAM-FATIGUE-CURVE-CHANNEL` 由此立（owner = 负责人） | `D-10:3297` |
| FA-23 | 当前 ABI 基线 2582 条；`FatigueCurve.h` 头标记行 + 2 条 FN 已在基线内 | §1.3 |
| FA-24 | 分析级登记的定容：名字 ≤63 字符（含 NUL 64）、每分析 ≤32 条 | `SolverInternal.h:202-205`；`FatigueCurve.h:47-56` |
| FA-25 | 分析级登记的校验口径：`structSize` 逐字相符、`points ∈ [3,32]`、`stress[]` 严格升序；`logN[]` 不校验 | `FatigueCurve.cpp:64-80` |
| FA-26 | 查找按下标升序串行 `strcmp`（确定性） | `FatigueCurve.cpp:86-94` |
| FA-27 | `xf_solver` 目标把 `src/Solver` 加进包含路径 ⇒ 族实现可 include 私有头 | `src/CMakeLists.txt:251`；同型 `CoupledFault.cpp:86` |
| FA-28 | 验收门禁绿：lint 0（214 文件）、plancheck 0（189 文件） | §1.2 |

### 9.2 【推断】清单（标明依据与反证条件）

| # | 推断 | 依据 | 反证条件 |
|---|---|---|---|
| IB-1 | 「族怎么拿到曲线数据」的**实现层缺口**是「族侧没写」，不是「没有通道」 | FA-5/6/7/8 + `src/Solver/Fatigue/` 只有 `Stub.cpp` | 若规定族实现**不得**依赖 `src/Solver/SolverInternal.h` |
| IB-2 | 候选丙 = **兑现现有冻结头散文**（`FatigueCurve.h:34-36`）的语义 | FA-15 + FA-1 | 若负责人裁定「族不查分析级表」 |
| IB-3 | `Analysis.cpp:634` 的未接线理由**一半过期**（缺的是名字载体 + 族侧实现，不是曲线数据来源） | FA-13 + FA-4 + FA-14 | 若「名字载体」被认为已由别的机制提供（仓内未见） |
| IB-4 | 候选丙**新增的唯一契约**是「ctx 必须是分析层内嵌 ctx」，可用**纯散文**写（ABI 零漂移） | FA-7 + FA-9 + `D-10:3264` 先例 | 若判定族入口必须支持独立 ctx（则该通道走不通） |
| IB-5 | 候选乙与裁定 131 `:3260` 的自订正**方向相反** | `D-10:3260` 原文 | 若裁定 131 的自订正仅限耦合族、不构成通则 |
| IB-6 | §8.1 的 ABI 相对结论（纯新增=零破坏 / 改签名=G5 判红）仍成立，旧数字不可直接引用 | 裁定 115 `:2754`、`:2756` 的台账口径 | 需在当前 2582 基线上重测才能给绝对数 |
| IB-7 | 三个候选**都不解决** F7（循环历程无载体） | FA-10 + `Fatigue.h:173` | 若族实现不需要循环历程（与 `Fatigue.h:11-13` 的雨流计数前置承诺冲突） |

---

## 10. readScope 偏差声明

**本项读过的文件（全部只读）**：

- 公共头：`include/XF/Solver/Fatigue.h`（整头）、`include/XF/Solver/FatigueCurve.h`（整头）、`include/XF/Solver/LayerCtx.h`（整头）、`include/XF/Solver/Analysis.h`（部分：`:75-140`）、`include/XF/Solver/CoupledFault.h`（grep 片段：`:14/20/44-45/77-78/152/169-173`）、`include/XF/Core/Entity.h`（grep 片段 `:31-37`、`:105-115`）、`include/XF/Core/Status.h`（grep 片段 `:63-67`、`:103-109`、`:231-260`）。
- 内核源码：`src/Solver/SolverInternal.h`（整头）、`src/Solver/Analysis/Analysis.cpp`（部分：`:440-700`、`:1085-1191`）、`src/Solver/FatigueCurve/FatigueCurve.cpp`（整文件）、`src/Solver/Fatigue/Stub.cpp`（整文件）、`src/Solver/Coupled/CoupledFault.cpp`（grep 片段：`:82-95`、`:137-182`）、`src/CMakeLists.txt`（grep 片段：`:157-161`、`:227-251`）。
- 台账与前序：`docs/DEFECTS/D-10-dense-rulings.md`（裁定 113 `:2711-2727`、裁定 114 `:2731-2745`、裁定 115 `:2749-2762`、裁定 130 `:3229-3253`、裁定 131 `:3260-3264`、裁定 132/133 的队列登记 `:3295-3300`）、`docs/DEFECTS/evidence/fatigue_curve_ownership.md`（整文件）、`docs/DEFECTS/adr_draft_d04_d06.md`（grep 片段 `:76-138`、`:288-334`）、`docs/ABI/XF_0.2.0-abi.txt`（grep 片段 `:2166-2172`、`:2226-2232` + 行数）。
- 工具/仓库状态：`git status --short`、`git log --oneline -1`、`.gitignore`；`tools/lint.py`、`tools/plancheck.py`（**只运行，未读源码**）。

**路权外 / 需披露的读取**（均为只读、未修改）：

| # | 文件 / 位置 | 为什么读 |
|---|---|---|
| 1 | `docs/DEFECTS/adr_draft_d04_d06.md` | 任务点名要求判断「新建入口 ⇒ ADR-0016」⇒ 需 ADR-0016 的**确切措辞** |
| 2 | `include/XF/Solver/CoupledFault.h` | 需要「层内 ctx 契约写进冻结头」的**同型先例**（裁定 131 的做法） |
| 3 | `docs/DEFECTS/D-10-dense-rulings.md` 裁定 130 / 131 / 132-133 段 | 任务要求核对裁定 113/115，但族侧现状与接缝的由来在 130/131 ⇒ 必须读 |
| 4 | `docs/ABI/XF_0.2.0-abi.txt` | 判断「改原型 ⇒ 动 ABI 基线哪一行」 |
| 5 | `docs/BACKLOG/queue.json`（grep 片段） | 查 `L8-FAM-FATIGUE-CURVE-CHANNEL` 的登记原文与 `owns` |
| 6 | `include/XF/Core/Status.h` | 确认 `XF_NOT_IMPLEMENTED` 的严重级（MILD）与「MILD 不等于成功」 |
| 7 | `src/CMakeLists.txt` | 确认族实现能否 include 层内私有头 |

**未读（读范围外）**：`include/XF/Solver/Convergence.h`（`XfStepOutcome` / `XF_CONV_F_*` 判定类别 ⇒ 裁定 115 登记的 F3 仍**未取证**）· 结果层公共头（`include/XF/Post/…` ⇒ F4/F5 仍**未取证**）· `include/XF/Solver/{Transient,Spectral,Heat,Fluid,Optimization,Explicit,Nonlinear,Coupled}.h` · `tests/**` · `txt/XF/**` · `tools/` 下除 `lint.py`/`plancheck.py` 运行外的任何源码。

---

## 11. 声明

- **本项未改任何源文件、头文件、测试、CMake、队列与裁定文档。** 工作树在取证期间为**干净**状态（`git status --short` 空输出），HEAD 仍为 `13b3883`。
- **新增文件仅一个**：`docs/DEFECTS/evidence/fatigue_curve_channel.md`（本报告）；一次性脚本落 `build/`（`build/extract_lines.py`、`build/fatcurve_gates.sh`、`build/fatcurve_quotes*.sh`、`build/fatcurve_eol.sh`）⇒ `.gitignore` 已排除 `build/` ⇒ 不进版本库。
- **未执行** `git add` / `git commit` / `git push`。
- **本报告不代裁**：§7 的三候选**只列事实面影响**，**不排序、不推荐、不替负责人决定通道形态**；§8.2-① 的散文矛盾只**登记**，**未改**冻结头。
- **未放宽任何判据**：验收门禁 `lint` 0(214) · `plancheck` 0(189) 均实录；本报告新增文件为 `.md` ⇒ 两门禁不扫它（已在 §1.2 说明口径）。
- **未编造实测数字**：所有数字（2582 条 ABI、214/189 文件、32/64 定容、`[3,32]` 点数区间）均来自上述定位；查不到的一律写「查不到 / 未取证」（§9.1 表外的 §10「未读」清单）。

---

## 12. 引文抽查（自动比对实录）

脚本：`build/fatcurve_citecheck.py`（一次性；落 `build/` ⇒ 不进版本库）—— 从源文件按 `行号` 取**整行原文**，再在本报告内检索同一串 ⇒ 两边都命中才算通过。

```
$ python3 build/fatcurve_citecheck.py
OK   src=OK   report=OK    include/XF/Solver/Fatigue.h:184
OK   src=OK   report=OK    include/XF/Solver/Fatigue.h:175
OK   src=OK   report=OK    include/XF/Solver/Fatigue.h:151
OK   src=OK   report=OK    include/XF/Solver/Fatigue.h:178
OK   src=OK   report=OK    include/XF/Solver/FatigueCurve.h:36
OK   src=OK   report=OK    include/XF/Solver/FatigueCurve.h:34
OK   src=OK   report=OK    include/XF/Solver/LayerCtx.h:80
OK   src=OK   report=OK    src/Solver/SolverInternal.h:114
OK   src=OK   report=OK    src/Solver/Analysis/Analysis.cpp:1114
OK   src=OK   report=OK    src/Solver/Analysis/Analysis.cpp:634
OK   src=OK   report=OK    src/Solver/FatigueCurve/FatigueCurve.cpp:119
OK   src=OK   report=OK    docs/DEFECTS/D-10-dense-rulings.md:2754
=== 引文抽查：12/12 通过 ===
```

【事实】**首轮抽查曾有 4 条不通过**（行内引文把跨行原文**重新折行**后与源行不完全一致）⇒ 已把那 4 处改成**逐行原样的代码块**（§0-7、§2.2、§3.1、§3.2、§7.3）⇒ 复跑 **12/12 通过**。⇒ 【事实】本报告的代码块引文**可逐字复核**；行内引文按 §1.1 的「引文口径」处理（折行合并、句首省略用「……」标注）。


---

## 13. 行号漂移核对（2026-10-24 · `DOC-LINE-REF-STALE` **批 3**）

> **性质**：**追加的核对记录**（只登记事实 · **不代裁**）⇒ §0–§12 的**结论文字一字未改**。
> **写面**：仅本文件（追加本节 + 头部 1 行口径注记 + 37 处**行号**改指）⇒ **未改**任何公共头 / 源文件 / 其它文档。
> **基准**：`include/XF/Solver/Fatigue.h` / `include/XF/Core/Status.h` 自 pin `9ac4405` 起 **blob 逐字未变**
> （`bb2881bc5df51c9b22493b69fc5943f6e0ddd8a9` / `f9d3f01ce70f7ba8312a3fd28ae9298f459516bf`）
> ⇒ ⇒ 批 1（`docs/DEFECTS/evidence/hdr_line_ref_audit.md` §11）的候选行号**仍有效**。
> **写时基线订正**：本报告自述「取证基线 = HEAD `13b3883`」（§1.1）⇒ 逐处复核：**69 处引用在 `13b3883` 处均命中**；
> 批 1 对本文件用 `7ecbb41`（本文件**最后一次改动的 commit**）作基线 ⇒ 把其中 **41 处**误判为「自始误引」
> ⇒ 本批据 §11.1「**自述则取自述**」改按 `13b3883` 判定 ⇒ 本文件 **69 处全部是「活指针漂移」**（写出时对、现已漂移）。

### 13.1 两制行号口径（**读者必读**）

| 记号 | 含义 | 例 |
|---|---|---|
| **未加注的 `文件:行号`** | **HEAD 现址**（`3ef81d9`）⇒ 该处内容与本报告引用的原文**逐字相同** ⇒ 指针仍可定位 | `Fatigue.h:382-383` = `XfFatigue_Life` 原型 |
| **§13.3 列出的旧行号** | **取证基线 `13b3883` 的行号** ⇒ 该内容**已在 HEAD 变化或消失** ⇒ 改指会把「基线态事实」挂到「HEAD 的别处」⇒ **一律保留** | `Fatigue.h:116-127` = 基线态 `XfFatigueResult` |

⚠ **两类行号不可混用**：代码块里的 `行号\t` 前缀**一律是基线 `13b3883` 的行号**（§1.1 引文口径）⇒ 与正文指针**不同制**。

### 13.2 已改指 HEAD 的 **37** 处（**定位器搬家 · 内容逐字未变**）

| # | 文档行 | 改前 | 改后 | 判定依据 |
|---:|---|---|---|---|
| 1 | 16 | `include/XF/Solver/Fatigue.h:184-185` | `include/XF/Solver/Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 2 | 16 | ``:223-225`` | ``:441-443`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 3 | 16 | ``:204-207`` | ``:411-414`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 4 | 17 | `Fatigue.h:154` | `Fatigue.h:303` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 5 | 17 | ``:169`` | ``:318`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 6 | 30 | `Fatigue.h:204-207` | `Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 7 | 91 | `include/XF/Solver/Fatigue.h:138` | `include/XF/Solver/Fatigue.h:284` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 8 | 92 | `Fatigue.h:154` | `Fatigue.h:303` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 9 | 93 | `Fatigue.h:169` | `Fatigue.h:318` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 10 | 94 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 11 | 95 | `Fatigue.h:204-207` | `Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 12 | 96 | `Fatigue.h:223-225` | `Fatigue.h:441-443` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 13 | 126 | `Fatigue.h:138` | `Fatigue.h:284` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 14 | 128 | `Fatigue.h:157-169` | `Fatigue.h:306-318` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 15 | 130 | `Fatigue.h:204-207` | `Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 16 | 131 | `Fatigue.h:223-225` | `Fatigue.h:441-443` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 17 | 170 | `Fatigue.h:142` | `Fatigue.h:288` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 18 | 188 | `Fatigue.h:34` | `Fatigue.h:46` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 19 | 189 | `Fatigue.h:160-161` | `Fatigue.h:309-310` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 20 | 238 | ``:154`` | ``:303`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 21 | 239 | ``:169`` | ``:318`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 22 | 240 | `Fatigue.h:149-151` | `Fatigue.h:296-298` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 23 | 241 | `Fatigue.h:149-151` | `Fatigue.h:296-298` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 24 | 242 | `Fatigue.h:34` | `Fatigue.h:46` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 25 | 243 | ``:160-161`` | ``:309-310`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 26 | 245 | `Fatigue.h:149-151` | `Fatigue.h:296-298` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 27 | 255 | `Fatigue.h:34` | `Fatigue.h:46` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 28 | 399 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 29 | 539 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 30 | 540 | `Fatigue.h:223-225` | `Fatigue.h:441-443` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 31 | 549 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 32 | 559 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 33 | 615 | `include/XF/Solver/Fatigue.h:204-207` | `include/XF/Solver/Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 34 | 633 | `Fatigue.h:184-185` | `Fatigue.h:382-383` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 35 | 634 | `Fatigue.h:223-225` | `Fatigue.h:441-443` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 36 | 634 | ``:204-207`` | ``:411-414`` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |
| 37 | 648 | `Fatigue.h:204-207` | `Fatigue.h:411-414` | 被引内容在 HEAD **逐字存在且唯一定位** ⇒ 只改行号，结论文字未动 |

### 13.3 保留未改的 **29** 处（**内容已在 HEAD 变化 ⇒ 改指即造假陈述**）

| # | 文档行 | 旧引用 | 原因分类 | 说明 |
|---:|---|---|---|---|
| 1 | 98 | `Fatigue.h:28-31` | 内容已消失 | HEAD 的「导出:」清单已改写（新增 `XfFatigueConservItem` / `XfFatigueDamageRule` / `XfFatigueLoad`）⇒ 基线四行在 HEAD 无逐字对应 |
| 2 | 109 | `Fatigue.h:89-98` | 区间形态已变 | HEAD 的 `XfFatigueCurve` 增 `tensileUlt` / `yieldUlt` 两字段（`:195-206`）⇒ 区间不等长 ⇒ 改指会把「全部字段」挂到多 2 字段的块上 |
| 3 | 127 | `Fatigue.h:90-96` | 本报告已逐字引用该块 | §2.2 已用代码块逐字引用该结构体（块前缀 = 基线行号 `89`–`98`）⇒ 指针须与块同制，否则与紧邻的引用块自相矛盾 |
| 4 | 129 | `Fatigue.h:90-96` | 本报告已逐字引用该块 | 同上（§2.2 表格引用同一块） |
| 5 | 129 | `Fatigue.h:173-181` | 内容已消失 | E4 散文块 9 行中 **5 行在 HEAD 已消失**（`ctx` / `curveName` / `result` / `XF_MATH_NO_CONVERGE` / `@warning` 网格尺寸） |
| 6 | 131 | `Fatigue.h:211-218` | 内容已消失 | Damage 的 `@param` 块末行（`:218` XF_MATH_DOMAIN）在 HEAD 已消失 ⇒ 区间缩为 `418-424` |
| 7 | 135 | `include/XF/Solver/Fatigue.h:171-181` | 内容已消失 | 同上（§2.2 已逐字引用该散文块） |
| 8 | 151 | `Fatigue.h:247-249` | 内容已消失 | 「`XF_NOT_IMPLEMENTED` = 曲线未注册…」等三行中 **2 行在 HEAD 已消失**（只剩 `:473` 一行） |
| 9 | 151 | `:177-178` | 内容已消失 | E4 `@return` 两行中末行在 HEAD 已消失 |
| 10 | 153 | `Fatigue.h:227-256` | 内容已消失 | 失败矩阵块 30 行中 **15 行在 HEAD 已消失**（表体几何已改） |
| 11 | 170 | `Fatigue.h:180-181` | 内容已消失 | 「结果元数据**必须**带网格尺寸」`@warning` 两行在 HEAD **已消失**（HEAD 改为在文件头散文登记该矛盾） |
| 12 | 170 | `Fatigue.h:116-127` | 区间形态已变 | HEAD 的 `XfFatigueResult`（`:238-268`）**首字段已加 `structSize`** ⇒ 区间形态已变；且「无 `structSize`」这一断言在 HEAD 已不成立 ⇒ 改指即造假陈述 |
| 13 | 179 | `include/XF/Solver/Fatigue.h:149-151` | 本报告已逐字引用该块 | 紧接其后就是该三行的逐字代码块（块前缀 = 基线行号）⇒ 指针须与块同制 |
| 14 | 189 | `Fatigue.h:145-146` | 内容已消失 | Register 的 `@return` 两行中末行在 HEAD 已消失（HEAD 续行改为「**本入口当前是生成桩**…」） |
| 15 | 243 | `Fatigue.h:145-146` | 内容已消失 | 同上 |
| 16 | 255 | `Fatigue.h:173` | 内容已消失 | `@param[in] ctx …（含循环历程与应力场序列）` 一行在 HEAD 已消失 |
| 17 | 269 | `include/XF/Solver/Fatigue.h:51-55` | 关联断言在 HEAD 已不成立 | HEAD 的 include 清单（`:121-127`）**已含 `XF/Core/Entity.h`**（`:124`）与 `XF/Solver/CycleSpectrum.h`（`:127`）⇒ 本行「**不含** `XF/Core/Entity.h`」这一断言在 HEAD 已不成立 |
| 18 | 375 | `Fatigue.h:173` | 内容已消失 | 同 L255 |
| 19 | 476 | `include/XF/Solver/Fatigue.h:151` | 在逐字引用块 / 自检日志内 | 位于 **D-10 裁定 115 `:2752` 的逐字引用代码块内** ⇒ 录的是「当时核过」的事实 ⇒ 禁改 |
| 20 | 543 | `Fatigue.h:173` | 内容已消失 | 同 L255 |
| 21 | 550 | `Fatigue.h:51-55` | 关联断言在 HEAD 已不成立 | 同 L269 |
| 22 | 564 | `Fatigue.h:173` | 内容已消失 | 同 L255 |
| 23 | 602 | `Fatigue.h:116-127` | 区间形态已变 | 同 L170（§8.1 逐字核对栏） |
| 24 | 643 | `Fatigue.h:51-55` | 关联断言在 HEAD 已不成立 | 同 L269 |
| 25 | 672 | `Fatigue.h:173` | 内容已消失 | 同 L255 |
| 26 | 718 | `include/XF/Solver/Fatigue.h:184` | 在逐字引用块 / 自检日志内 | 位于 §12「引文抽查」自动比对**实录日志**内 ⇒ 录的是当时事实 ⇒ 禁改 |
| 27 | 719 | `include/XF/Solver/Fatigue.h:175` | 在逐字引用块 / 自检日志内 | 同上 |
| 28 | 720 | `include/XF/Solver/Fatigue.h:151` | 在逐字引用块 / 自检日志内 | 同上 |
| 29 | 721 | `include/XF/Solver/Fatigue.h:178` | 在逐字引用块 / 自检日志内 | 同上 |

### 13.4 HEAD 上**已不成立**的本报告断言（**登记 · 不在本批订正范围**）

> 本批**只改行号、不动结论** ⇒ 以下断言**一字未改**；但它们在 HEAD 已不成立 ⇒ **登记为待处理**（**须由负责人裁定**是否另批改写正文）。

| # | 本报告位置 | 断言 | HEAD 实测 |
|---:|---|---|---|
| 1 | §2.3 · §8.1-12 · §9.1 FA-18 | 「`XfFatigueResult` **无 `structSize`**」 | HEAD 的 `XfFatigueResult` 在 `Fatigue.h:238-268`，**首字段就是 `structSize`**（`:239`）⇒ 断言**已不成立** |
| 2 | §2.2 · §4.1 · §9.1 FA-11 | 「`Fatigue.h` **未** include `LayerCtx.h` / `Entity.h`」 | HEAD 的 include 清单在 `Fatigue.h:121-127`，**含 `XF/Core/Entity.h`**（`:124`）与 `XF/Solver/CycleSpectrum.h`（`:127`）⇒ 断言**已不成立** |
| 3 | §2.2 · §9.1 FA-11 邻接 | 「**曲线结构体的全部字段**（`Fatigue.h:89-98`，逐字）」 | HEAD 的 `XfFatigueCurve` 在 `Fatigue.h:195-206`，**增了 `tensileUlt`（`:204`）/ `yieldUlt`（`:205`）** ⇒ 「全部字段」**已不成立** |

⇒ **仍成立**（一并登记，避免读者误以为整份报告都过期）：§0-1「只有 `XfFatigue_Life` 带曲线名形参」
（HEAD `Fatigue.h:382-383` 仍带 `const char* curveName`）· §8.2-①「`XfFatigue_CriticalPlane` 原型**没有** `curveName` 形参」
（HEAD `Fatigue.h:411-414` 仍无）⇒ ⇒ **结论方向未变**；变的是**行号**与**结构体字段集**。

### 13.5 复算命令（本批 · 可逐字重放）

```bash
cd /mnt/e/MiniMax/XF   # 下列均在 WSL 内跑
# ① pin 自查：两目标头自 9ac4405 起 blob 是否变更（变更 ⇒ 候选行号失效 ⇒ 停手）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && for f in include/XF/Solver/Fatigue.h include/XF/Core/Status.h; \
  echo "$f"; git rev-parse 9ac4405:$f; git rev-parse HEAD:$f; done'
# ② 引用全集枚举（显式 + 裸续引）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/scan_doc.py docs/DEFECTS/evidence/fatigue_curve_channel.md'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/scan_bare2.py'
# ③ 写时基线复核（13b3883 vs 7ecbb41）与内容漂移分析
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/write_time.py && python3 build/stale-b3/drift_analyze.py'
# ④ 订正落盘（幂等）
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/apply.py'
# ⑤ 逐处逐字校验 + 抽核
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 build/stale-b3/verify_final.py'
```
