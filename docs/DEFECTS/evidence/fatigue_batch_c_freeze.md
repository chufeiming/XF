> **本文件是「批 C」的公共面冻结规格**（负责人裁定 181 · 2026-10-22）
> ⇒ **实现方必须逐字照它实现** ⇒ ⇒ 偏离 ⇒ 须在交付报告里单列并说明理由。
> ⇒ **配套**：台账 `docs/DEFECTS/D-10-dense-rulings.md` 裁定 181（8 个裁点的逐条裁法）
> · 裁定 138（载体下沉 + 与批 C 合批）· 裁定 179 裁定 ⑤（枚举追加会改写既有末位成员的 `EN` 条目）
> ⇒ **⚠ 本规格只管公共面与错误口径**；实现细节与测试由实现方决定，但**不得放宽任何判据**。

# 批 C-1 公共面冻结规格（负责人裁定 · 待落台账为裁定 181）

> ⚠ **落盘前提**：本规格要改 `include/XF/Solver/Fatigue.h` ⇒ ⇒ **必须等阶段 2 的 `include/**` 迁移完成**（组员在飞）⇒ ⇒ 且排在 `FATIGUE-CYCLE-CARRIER-SINK` 之后（它也改 `Fatigue.h`）。
> ⚠ **本规格只冻结公共面与错误口径**；实现与测试另派。

---

## 1. 裁定①：**G-5 必须拆批**（一句话：平均应力修正是**一族**，不是一项）

正本 `14 篇 §3.2` 的四种修正**要的量不同** ⇒ ⇒ 不能一次做完：

| 修正 | 需要的量 | 能否在**现有输入模型**下实现 |
|---|---|---|
| **Goodman** `σ_a/σ_f + σ_m/σ_UTS` | **σ_UTS**（材料） | ✅ 应力型 |
| **Gerber** `σ_a/σ_f + (σ_m/σ_UTS)²` | **σ_UTS** | ✅ 应力型 |
| **Soderberg** `σ_a/σ_f + σ_m/σ_YS` | **σ_YS**（材料） | ✅ 应力型 |
| **Morrow** `ε_a = (σ'_f − σ_m)/E·(2N)^b + ε'_f·(2N)^c` | **σ'_f / b / ε'_f / c** + **应变输入** | ❌ **应变型** |
| **SWT** `σ_max·ε_a = …` | **σ_max·ε_a** 乘积路径 + **ε-N 四参数** | ❌ **应变型** |

⇒ **裁定**：
- **G-5a（本批 C-1）＝ 应力型三种**（`GOODMAN` / `GERBER` / `SODERBERG`）⇒ 只需**强度数据** ⇒ 可落地。
- **G-5b（另立批次）＝ 应变型**（`MORROW` / `SMITH`）⇒ 前置是**两件事**：① 公共面增 **ε-N 四参数**（`σ'_f / b / ε'_f / c`）—— 现有 `XfFatigueCurve` 是**表驱动**（`logN[]` + `stress[]`），**表驱动推不出 SWT 需要的 `σ'_f·ε'_f` 乘积项** ⇒ ⇒ **必须新增四参数字段**；② **应变输入通道**（现 `XfFatigue_Life` 的 ctx 走的是**应力场序列**）⇒ ⇒ **两条前置都不在 G-5a 范围内** ⇒ ⇒ **不得与 G-5a 同批**。

---

## 2. 裁定②：批 C-1 的**公共面变更**（精确到字段 / 位置 / 语义）

### 2.1 `XfFatigueCurve`：**追加**两个 `double`（**只增不改**）

```c
typedef struct XfFatigueCurve {
    int32_t  structSize;   ///< **首字段，必须 == sizeof(XfFatigueCurve)**
    int32_t  points;
    double   logN[32];
    double   stress[32];
    double   fatigueLimit;
    double   eModulus;
    double   nuRatio;
    int32_t  _pad0;        ///< 显式填充至 8 字节对齐
    double   tensileUlt;   ///< **新增**：抗拉强度 σ_uts（Pa）；**> 0**；Goodman/Gerber 需要
    double   yieldUlt;     ///< **新增**：屈服强度 σ_ys（Pa）；**> 0**；Soderberg 需要
} XfFatigueCurve;
```
- ⚠ **追加在末尾**（`_pad0` **之后**）⇒ ⇒ **既有字段的偏移逐字不动** ⇒ ⇒ 满足「只增不改」。
- ⚠ `_pad0` **保留原位不动**（删它是**破坏性**变更）⇒ 追加后总大小仍 8 字节对齐。
- ⚠ **单位与有效性**：均为 **Pa（SI）**；`0` 或负值 = **未提供**（⇒ 见 §3 的错误口径）；`tensileUlt` 与 `yieldUlt` 之间**不要求** `σ_UTS ≥ σ_YS`（**不做过度约束**：有些材料的疲劳强度数据缺失是常态）⇒ ⇒ 但若 `yieldUlt > tensileUlt` ⇒ ⇒ **判 `XF_BAD_PARAM`**（物理上不可能 ⇒ 属**数据自相矛盾**）。

### 2.2 `XfMeanStressKind`：**追加**两个成员（**显式赋值**，现有值不动）

```c
typedef enum XfMeanStressKind {
    XF_MEAN_NONE       = 0,  ///< 不修正
    XF_MEAN_MORROW     = 1,  ///< Morrow（**应变型** · 需 ε-N 参数 ⇒ **本批不实现**）
    XF_MEAN_SMITH      = 2,  ///< Smith-Watson-Topper（**应变型** · **本批不实现**）
    XF_MEAN_GOODMAN    = 3,  ///< Goodman（**应力型** · 需 `tensileUlt`）
    XF_MEAN_USER       = 4,  ///< 用户修正（回调）
    XF_MEAN_GERBER     = 5,  ///< **新增**：Gerber（**应力型** · 需 `tensileUlt`）
    XF_MEAN_SODERBERG  = 6   ///< **新增**：Soderberg（**应力型** · 需 `yieldUlt`）
} XfMeanStressKind;
```
- ⚠ **追加在末尾 + 显式赋值** ⇒ ⇒ 既有 5 个成员的**值逐字不动** ⇒ ⇒ `EN` 族 ABI **只增不改**。
- ⚠ **`MORROW` / `SMITH` 不删**（枚举成员行 = ABI 条目 ⇒ 删 = 破坏性）⇒ ⇒ 改为**散文标注「应变型 · 本批不实现」**（见 §4）。
- ⚠ `XF_MEAN_USER` 仍是 4（**值不变**）⇒ 它**不再是末位** ⇒ ⇒ 不得依赖「末位」做任何逻辑（⚠ 与 ABI 方案 E 的「枚举末值」边界同族）。

### 2.3 **不**增的公共面（明确边界）
- ❌ **不**新增状态码（用已有的 `XF_BAD_PARAM` ⇒ 零 ABI）。
- ❌ **不**改 `XfFatigueConfig`（本批不需要新配置项 ⇒ 少改面）。
- ❌ **不**动 `XfFatigueResult`（**三档修正寿命**属 `FATIGUE-RESULT-STRUCT` 批 C-2 ⇒ 另批）。
- ❌ **不**新增入口（不引入「专算平均应力修正」的公共入口 ⇒ 修正只在 `XfFatigue_Life` 内生效）。

---

## 3. 裁定③：错误口径（**用已有码，零 ABI**）

| 情形 | 码 | 理由 |
|---|---|---|
| `meanStress == GOODMAN/GERBER` 且 `tensileUlt <= 0` | **`XF_BAD_PARAM`**（SERIOUS） | **调用方前提不满足**（所选修正所需的强度数据缺失）⇒ 与裁定 145 的 Oper 口径同款（「值型错配是调用方前提不满足 ⇒ 与长度错配同处置路径」）⇒ ⇒ **不新增码** |
| `meanStress == SODERBERG` 且 `yieldUlt <= 0` | **`XF_BAD_PARAM`** | 同上 |
| `yieldUlt > tensileUlt`（两者都 > 0） | **`XF_BAD_PARAM`** | 数据**自相矛盾**（屈服强度不可能大于抗拉强度）⇒ 属调用方给的数据非法 |
| `meanStress == MORROW / SMITH` | **`XF_NOT_IMPLEMENTED`**（MILD） | **能力尚未落地**（应变型前置未就绪）⇒ ⇒ **绝不静默降级为「不修正」**（那会让寿命**偏乐观** ⇒ 安全风险）⇒ ⇒ 宿主必须**显式**改选 `NONE` 或应力型 |
| `meanStress` 越界枚举 | **`XF_BAD_PARAM`** | 沿用现有口径 |
| 其它参数非法 | **`XF_BAD_PARAM`** | 沿用现有口径 |

⚠ **本批全部失败一律「出参保持原值」**（`00 篇 §1.3` 总则）⇒ ⇒ `XfFatigue_Life` 的 `result` 在失败时**不写**。

---

## 4. 裁定④：**默认值不改**（⚠ 与正本 §3.2 裁定 1 的冲突 ⇒ 两边都要动）

- **公共面**：**`XF_MEAN_NONE` 仍是 `XfFatigue_Defaults` 的默认** ⇒ ⇒ **不静默改变默认行为**。
- **理由**：① 批 C-1 是**增量**批次 ⇒ 静默改默认值会让**已有宿主的寿命值无声地变**（默认从「不修正」变成「Goodman」⇒ 寿命**变短**）⇒ 违反「已发布契约只增不改」的精神；② 正本 §3.2 裁定 1 的「默认 Goodman」是**产品默认**，它该由**宿主配置层**决定（**宿主才知道自己的 σ_UTS 是否可信**）⇒ ⇒ **内核无权替宿主决定**。
- ⚠ **安全侧风险（必须显式登记）**：宿主若按正本「默认 Goodman」写代码 ⇒ 在 XF 上会得到**未修正**的寿命 ⇒ **偏乐观** ⇒ ⇒ **必须**在① 公共头散文 ② `docs/BREAKING-CHANGES.md`（新增一条 **B-6**）③ 台账 三处**明写**这个差异。
- ⇒ **正本订正（归我）**：`txt/XF/14_疲劳与寿命设计.md §3.2` 裁定 1 改为「**XF 内核默认不修正**；产品默认（Goodman）**由宿主配置层显式设定** ⇒ 理由：内核不得替宿主决定强度数据是否可信」。

---

## 5. 裁定⑤：**实现顺序**（公共面冻结 → 实现 → 三档输出）

1. **本批（C-1）**：公共面冻结（§2）→ `XfFatigue_Life` 实现三种应力型修正 → 单测（每种修正一条**解析可核对**的算例）。
2. **批 C-2**（`FATIGUE-RESULT-STRUCT`）：`XfFatigueResult` 增**三档修正寿命**（正本 §3.2 裁定 3「输出时同时给出三种修正下的寿命」）+ 保守性标记 + 网格尺寸字段（G-11）。
3. **批 C-3**（`POST-CYCLESPECTRUM-DFACTOR-SEMANTICS`）：谱形因子 D 语义。
4. **G-5b（另立）**：应变型平均应力修正 ⇒ 前置 = **ε-N 四参数** + **应变输入通道** ⇒ ⇒ 需**另一次公共面冻结**。

---

## 6. 验收清单（交给实施者时逐条自证）

- [ ] `FL` 族 ABI **只增 2 条**（`tensileUlt` / `yieldUlt`）⇒ 既有 1242 条**逐条不动**（名字序列与偏移逐条核对）。
- [ ] `EN` 族 ABI **只增 2 条**（`XF_MEAN_GERBER` / `XF_MEAN_SODERBERG`）⇒ 既有成员**值逐字不动**。
- [ ] `XF_BAD_PARAM` / `XF_NOT_IMPLEMENTED` 两条路径**各有正控**（缺 σ_UTS ⇒ 参；选 MORROW/SMITH ⇒ 未实现）⇒ 且**负控**（选 `NONE` ⇒ 不修正，寿命与改前**逐位相同**）。
- [ ] 三种修正各一条**解析可核对**的算例（闭式可验）。
- [ ] `XfFatigue_Defaults` 的默认**未变** ⇒ `XF_MEAN_NONE`。
- [ ] 失败路径**出参保持原值**。
- [ ] 门禁：15 道 rc=0 · ctest 全绿 · `abi.py --check` 一致（重基线 1 份）· 另 4 份基线 sha256 不变。

---

## 补充（裁定 185 · 2026-10-22）—— `XfFatigueLoad` **入冻结面**

⚠ **为什么补**：冻结规格与 `fatigue_result_struct_design.md` **均未**规定「循环历程如何进入
`XfFatigue_Life`」⇒ ⇒ `ctx` 载荷**无载体** ⇒ ⇒ 该入口**物理上无法实现** ⇒ ⇒
⇒ **这不是「实现方越权改设计」，是「规格缺了输入面」** ⇒ ⇒ ⇒ **负责人补**。

```c
/// 疲劳评估的**输入载荷**（`XfFatigue_Life` 的 `ctx` 载荷）
typedef struct XfFatigueLoad {
    int32_t          structSize;  ///< **首字段，必须 == sizeof(XfFatigueLoad)**
    int32_t          _pad0;       ///< 显式填充至 8 字节对齐
    XfAnalysis       analysis;    ///< 分析句柄（族侧据此取族私有状态）
    const XfCycleSpectrum* spectrum; ///< 循环历程（**只读** · 载体 24.8 KB ⇒ **只能指针**）
} XfFatigueLoad;
```

⚠ **为什么必须是指针**：`sizeof(XfCycleSpectrum) = 24776 B` ⇒ ⇒ **按值嵌入不可行**
⇒ ⇒ ⇒ ⇒ **指针是唯一可行形态** ⇒ ⇒ ⇒ ⇒ 而「公共面新增指针槽位」**必然**使
`docs/ABI/XF_0.2.0-abi-ptr.txt` 变化 ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **「另 4 份基线不变」那条约束的
**前提**（本批不改指针面）**不成立** ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **不是放松判据，是前提失效后的
正确处置** ⇒ ⇒ ⇒ ⇒ ⇒ ⇒ **同批重基线 `abi-ptr`**（见裁定 185 裁定 ①）。
