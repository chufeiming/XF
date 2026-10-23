# 「真·存活字节」口径能力方案（队列项 `CORE-MEM-LIVE-BYTES`）

> **来源**：`D-10` 裁定 212 ⑥（F1 计量缺陷 —— 负责人独立复核成立，处置 = 改公共头散文 + 登记能力缺口）。
> **作者**：组员（worker）。**本文只产出方案，不实施**；契约与 ABI 决策权在负责人。
> **本项写面**：`docs/DEFECTS/evidence/mem_live_bytes_proposal.md`（本文件，唯一新增文件）。
> **零实施声明**：公共头 `include/XF/Core/Mem.h` **一字未动**；实现 `src/Core/Service/Mem.cpp` **一字未动**
> （§9 给出 scoped `git status` 实证）。
> **取证方式**：全部为**对仓内源码的静态取证 + 仓外独立探针**（探针落在 `%TEMP%`，不进仓、不进 `build/`）。
> **复算**：§10 给出逐条复算命令（每条只依赖 `wsl -e bash` + 仓内文件，**不需要编译**）。

---

## 0. 摘要（TL;DR）

| # | 问题 | 结论 | 依据 |
|---|---|---|---|
| 1 | `XfMem_Stats` 三个出参各是什么口径？ | `liveBytes` = **进程启动以来累计 `NoteAlloc` 之和**（**只增不减**）；`peakBytes` = **该累计量的高水位**（`ResetPeak` 复位后**下一次分配即弹回累计值**，不是「从 0 重新爬升」）；`allocNums` = **`NoteAlloc` 次数**（**≠ 分配次数**：arena 块增长 +1，arena 载荷分配 **+0**） | §1（行号锚点 + 探针实测） |
| 2 | 根因是否只有「`XfMem_Free` 不带尺寸」？ | **否 —— 根因有三条，且其中两条与释放接口无关**：① `XfMem_Free` 无尺寸 ⇒ 堆侧永不递减；② **arena 块走 `HostFree` 旁路**（`Mem.cpp:422/425`）⇒ 连带尺寸也**递减不到**；③ **arena 载荷分配根本不经过 `NoteAlloc`** ⇒ arena 载荷从未被计入。⇒ **只改释放接口签名解决不了 arena 侧** | §1.4、§2.2 |
| 3 | 给出真·存活字节的最小改动是什么？ | **不是「给 `XfMem_Free` 加尺寸参数」**（那只解决 173 处堆侧释放中的 1 条路径）。最小完整改动 = **堆侧带尺寸释放 + arena 侧按块计量并随销毁递减**，二者**必须同时做**，否则新口径仍然只覆盖一半内存 | §2（方案 A/B/C 对比） |
| 4 | 是不是破坏性变更？ | **是**，但**破坏面极小**：公共头 **1 个**（`include/XF/Core/Mem.h`，69 个公共头中唯一提及 `XfMem_*` 者）；ABI 快照 **1 行**（`docs/ABI/XF_0.2.0-abi.txt:89`）；**调用点 173 处**（`XfMem_Free`）**全在仓内实现侧**（`src/` 172 + `tests/` 1），**零外部宿主**（XF 尚未对宿主发布）⇒ **此刻是破坏性变更的最低成本窗口** | §3 |
| 5 | 有没有不改 ABI 的替代？ | **有，但只能给「近似」**：推荐 **arena 侧「全域已用字节」**（**纯实现内**修 `used`/`peak` 口径 ⇒ **ABI 零漂移**）—— 但实测发现**现有 `used`/`peak` 口径本身就是错的**（见下一行）⇒ 先修口径，再谈替代 | §5 |
| 6 | ⚠ **本项新发现（超出 brief，需负责人裁）** | **`XfArena_Stat.used` / `.peak` 不是 arena 全域口径，而是「head 块单块口径」**：`Mem.cpp:407` 取 `arena->head->used`（**仅最新块**），而 `capacity` 取 `capSum`（**全块求和**，`:402-406`）⇒ **同一结构体内两个字段口径不一致**。实测：扩块瞬间 `used` 从 **3648 → 576**（**下降**）；多块 arena 下 `used` 相对真实载荷**低报 57.3% ~ 72.3%**（单块时仅 +0.1% ~ +0.2%）⇒ 队列备注里「Arena 侧真·已用峰值 `XfArena_Stat.peak` 是真·峰值」这一前提**在多块场景实测不成立** | §1.5、§5.2 |
| 7 | 与 RSS 口径的关系 | **两个不同口径，不可互替**：RSS = **进程实际驻留**（含分配器碎片、未归还内存、驱动自身占用）；存活字节 = **XF 记账的净占用**。RSS **≥** 存活字节（实测：释放 64 MiB 后 RSS 从 133,032 KB 回到 **67,492 KB**，而 XF `liveBytes` 仍是 **134,217,728** 恒定）⇒ 门禁用 RSS，**归因**用存活字节 | §6 |
| 8 | 推荐 | **第一档（零 ABI 破坏 · 纯实现内 · 立即可做）**：修 `used`/`peak` 口径 + 修 `NoteAlloc` 记账粒度 + arena 侧对称递减与载荷计量 ⇒ **arena 侧即刻有真·存活口径**。**第二档（须负责人裁破坏性）**：堆侧用**方案 B（尺寸前缀）**优先于方案 A（带尺寸释放）—— 理由：ABI 零漂移、173 处调用点一处不改、realloc 陈旧尺寸陷阱自动消失。**不推荐方案 C（记账表）** | §7 |
| 9 | 未覆盖 / 无法确定 | **6 项**显式列出（§8），含「arena 载荷字节数在块内的精确分布当前不可得」「宿主注入分配器下的真实占用不可知」「并发下计数精度未量化」「ASan 下前缀方案的越界读未测」 | §8 |

**本次相对裁定 212 ⑥ 的增量**（**均为独立构造 + 实测**，非复述）：

- **N1（口径缺陷，超出 brief）**：`XfArena_Stat.used` / `.peak` 是 **head 块单块口径**，与同结构体的 `capacity`（全块求和）**口径不一致** ⇒ 扩块时 `used` **实测下降**（3648 → 576）⇒ 多块 arena 下 `used` **低报 57.3% ~ 72.3%**（单块时 +0.1% ~ +0.2%）⇒ 队列备注所依赖的「Arena 真·峰值」前提**仅在单块 arena 成立**。
- **N2（根因扩充，超出 brief）**：真·存活字节的障碍**不止**释放接口缺尺寸 —— **arena 块走 `HostFree` 旁路**（`Mem.cpp:422/425`，不经 `XfMem_Free`）⇒ 即使给 `XfMem_Free` 加上尺寸，**arena 块仍递减不到** ⇒ **只改释放签名 = 解决不了 arena 侧**。
- **N3（第三处记账缺口，超出 brief）**：**arena 载荷分配完全不经过 `NoteAlloc`**（`ArenaTryAlloc`，`Mem.cpp:332-347`）⇒ arena 载荷字节**从未进入任何计数** ⇒ 即便修好前两条，arena 载荷仍是缺口。
- **N4（记账粒度偏置）**：`NoteAlloc(size)` 记的是**请求字节**，而 `DefaultAlloc` 实际向宿主要 `RoundUp(size)`（`Mem.cpp:88`）⇒ **每次分配的少记量 = `RoundUp(size) − size`，落在 [0, 63] B 区间**（`size` 恰为 64 的倍数时少记 **0**；实测 `alloc(1)` ⇒ `live=1`，而实际向宿主要 **64** ⇒ 少记 63 B）。⇒ **单次少记上界 63 B**，**并非每次都少记**；仓内实际少记总量**未实测**（取决于各分配点的尺寸分布）。

---

## 1. 当前实现的真实语义（逐字段、逐调用点取证）

### 1.1 三个出参的真实口径

`src/Core/Service/Mem.cpp:237-249`：

```
237: XfStatus XfMem_Stats(size_t* liveBytes, size_t* peakBytes, uint64_t* allocNums)
240:     *liveBytes = g_liveBytes.load(relaxed);
243:     *peakBytes  = g_peakBytes.load(relaxed);
246:     *allocNums  = g_allocNums.load(relaxed);
248:     return XF_OK;                              // ← 无任何入参校验
```

| 出参 | 真实口径 | 写入点（**全部**） | 读出点 |
|---|---|---|---|
| `liveBytes` | **进程启动以来 `NoteAlloc` 所记字节之和**（累计，**只增不减**） | `Mem.cpp:138` `g_liveBytes.fetch_add(size, relaxed)`（**唯一**写入点） | `Mem.cpp:240` |
| `peakBytes` | **该累计量的高水位**（CAS 单调维护，`Mem.cpp:141-145`） | `Mem.cpp:143` CAS | `Mem.cpp:243` |
| `allocNums` | **`NoteAlloc` 的调用次数** | `Mem.cpp:139` `g_allocNums.fetch_add(1, relaxed)` | `Mem.cpp:246` |

**关键取证**：`grep -c 'fetch_sub' src/Core/Service/Mem.cpp` ⇒ **0**。
⇒ 全文件**没有任何递减计数** ⇒ `liveBytes` **在数学上不可能**是「存活字节」。

### 1.2 `NoteAlloc` / `XfMem_Free` / `XfMem_ResetPeak` 各做什么

| 函数 | 行号 | 实际行为 | 是否触及存活字节语义 |
|---|---|---|---|
| `NoteAlloc(size)` | `Mem.cpp:136-146` | `g_liveBytes += size`；`g_allocNums += 1`；CAS 维护 `g_peakBytes` | **只加不减** |
| `XfMem_Free(p)` | `Mem.cpp:229-235` | 仅 `HostFree(p)`（**无尺寸参数、无任何计数操作**） | **完全旁路计数** |
| `XfMem_ResetPeak()` | `Mem.cpp:251-255` | 仅 `g_peakBytes.store(0, relaxed)` | **不动 `liveBytes`、不动 `allocNums`** |
| `XfMem_Alloc(size, out)` | `Mem.cpp:210-227` | `HostAlloc(size)` → 成功后 `NoteAlloc(size)`（**记请求字节，非 `RoundUp` 后字节**） | 只加 |
| `ArenaGrow` | `Mem.cpp:295-329` | `HostAlloc(cap)` → `NoteAlloc(cap)`（**记整块容量**，含 64 B 块头） | 只加 |
| `ArenaTryAlloc` | `Mem.cpp:332-347` | 块内切分，**不调用 `NoteAlloc`** ⇒ **arena 载荷零计入** | **不计入** |
| `XfArena_Destroy` | `Mem.cpp:414-426` | `HostFree(b)` / `HostFree(arena)`（**直连 `HostFree`，不经 `XfMem_Free`**） | **不减** |

### 1.3 实测复现（探针，独立于 `release_perf_baseline` §3.6 重跑）

探针（`%TEMP%/xf_memprobe.cpp`，链接 `Mem.cpp` + `Diag.cpp` + `Status.cpp`）输出**逐字**：

```
before                 live=0 peak=0 allocs=0
after_alloc            live=67108864 peak=67108864 allocs=1
after_free             live=67108864 peak=67108864 allocs=1
after_realloc          live=134217728 peak=134217728 allocs=2
```

⇒ 与 `docs/DEFECTS/evidence/release_perf_baseline.md:912-915` 的历史读数**逐字一致** ⇒
**裁定 212 ⑥ 的独立复核成立**（`liveBytes` 只增不减），且**本项复算成功**。

**追加实测（`%TEMP%/xf_peakprobe.cpp`）—— `peakBytes` 复位语义比公共头散文写的更弱**：

```
alloc(1000) 后                live=1000 peak=1000 allocNums=1
ResetPeak 后（无新分配）      live=1000 peak=0    allocNums=1
ResetPeak 后再 alloc(8)       live=1008 peak=1008 allocNums=2
```

⇒ **`ResetPeak` 复位后，下一次分配就把 `peak` 直接弹回当前累计值**（1008），**不是**「从 0 重新爬升」。
⇒ 公共头 `Mem.h:114-116` 的散文「`XfMem_ResetPeak` 复位后从 0 重新爬升」**在字面上不准确**：
复位只在「复位瞬间到下一次分配之间」这一窗口内为 0。
⇒ ⚠ **本项不改公共头**（`Mem.h` 冻结面）⇒ 登记为**待负责人裁定的散文订正项**（§8）。

### 1.4 ⚠ N2：根因**不止**「释放接口不带尺寸」—— 两条旁路

`grep -n 'HostFree(' src/Core/Service/Mem.cpp` ⇒ **4 处**：

```
234:    HostFree(p);      // ← XfMem_Free 内
422:        HostFree(b);  // ← XfArena_Destroy 释放 arena 块
425:    HostFree(arena);  // ← XfArena_Destroy 释放 arena 对象本身
```

⇒ **arena 块的释放根本不经 `XfMem_Free`** ⇒ **即使给 `XfMem_Free` 加上尺寸参数，arena 块字节仍然递减不到**。
⇒ 探针实测（`%TEMP%/xf_biasprobe.cpp`）：

```
arena_before           live=134217728
arena_after_create     live=135266344   (arena_after_2allocs)
arena_after_destroy    live=135266344   ← destroy 后 live 未回落
```

⇒ arena 块字节**只进不出**。

### 1.5 ⚠ N1：`XfArena_Stat` 的 `used` / `peak` 是 **head 块口径**，非 arena 全域

`Mem.cpp:397-412`：

```
402:    size_t capSum = 0;
403:    for (const XfArenaBlock* b = arena->first; b != nullptr; b = b->next) {
404:        capSum += b->capacity;          // ← 全块求和
405:    }
406:    stat->capacity  = capSum;           // ← 全 arena 口径
407:    stat->used      = (arena->head != nullptr) ? arena->head->used : 0;   // ← 仅 head 块！
408:    stat->peak      = arena->peakUsed; // ← 仅 head 块的 used 历史峰值（:343-344）
```

⇒ **同一结构体内 `capacity` 是全域口径、`used`/`peak` 是 head 单块口径** ⇒ 口径不一致。

**决定性实测**（`%TEMP%/xf_arenaprobe.cpp`，hint=4096 强制多块，**只分配不释放**）：

```
after alloc #7  capacity=  4096 used= 3648 peak= 3648 blocks=1
after alloc #8  capacity= 10240 used=  576 peak= 3648 blocks=2   ← used 下降 3648 → 576
after alloc #9  capacity= 10240 used= 1088 peak= 3648 blocks=2
```

⇒ **扩块瞬间 `used` 下降**（3648 → 576）⇒ **`used` 绝不可当作「arena 存活字节」**。
⇒ `peak` 亦然（它只是 head 块 `used` 的历史峰值，`Mem.cpp:343-344`）。

**与外部自记账的对照**（`%TEMP%/xf_arenapayload.cpp`）：

```
alloc #8  | 自记账载荷=4096 | stat.used=576  | stat.capacity=10240 | blocks=2  ← used < 自记账
alloc #12 | 自记账载荷=6144 | stat.used=2624 | stat.capacity=10240 | blocks=2  ← used < 自记账
```

⇒ **真·arena 载荷（6144）> `stat.used`（2624）** ⇒ `used` **系统性低报**。

**多块场景下的低报幅度（实测，`%TEMP%/xf_arenaerr.cpp`，外部自记账对照）**：

| 场景 | 块数 | 真实载荷 | `stat.used` | **`used` 相对真实载荷** |
|---|---|---|---|---|
| hint=4096, 12×512 | 2 | 6,144 | 2,624 | **−57.3%** |
| hint=4096, 40×1024 | 5 | 40,960 | 11,328 | **−72.3%** |
| hint=1 MiB, 40×1024 | 1 | 40,960 | 41,024 | +0.2% |
| hint=64 KiB, 200×256 | 1 | 51,200 | 51,264 | +0.1% |

⇒ **单块 arena：`used` ≈ 真实载荷**（差 64 B 块头 + 对齐填充）⇒
⇒ **多块 arena：`used` 低报 57% ~ 72%，且块数越多低报越重**。

⇒ **后果**：队列 `CORE-MEM-LIVE-BYTES` 备注中「当前已可用的替代口径：`XfArena_Stat` 的 `peak`（Arena 已用峰值）是**真·峰值** ⇒ 内存门禁**现在就可用它**（Arena 口径）」这一前提，**在多块 arena 场景实测不成立** ⇒
**「不改 ABI 的替代路径」必须先修 `used`/`peak` 的口径，否则门禁拿到的是低报值**。登记为 §7 的前置条件。

### 1.6 ⚠ N3：arena 载荷从未进入任何计数

`ArenaTryAlloc`（`Mem.cpp:332-347`）**不调用 `NoteAlloc`**；`NoteAlloc` 在全仓只有 **2 处**调用：

```
224:    NoteAlloc(size);   // ← XfMem_Alloc
309:    NoteAlloc(cap);    // ← ArenaGrow（整块容量）
```

⇒ **arena 载荷字节（真正的求解临时量）不在任何计数器里** ⇒ 即便前两条都修好，arena 载荷口径仍有缺口。

### 1.7 ⚠ N4：`NoteAlloc` 记请求字节，实际向宿主要 `RoundUp` 后字节

`Mem.cpp:88` `const size_t rounded = RoundUp(size);`（`RoundUp` = 向上取整到 64，`Mem.cpp:62-65`）
vs `Mem.cpp:224` `NoteAlloc(size);`（**记未取整的请求值**）。

实测（`%TEMP%/xf_biasprobe.cpp`）：`alloc(1)` ⇒ `live=1`，而实际向宿主要 **64** 字节 ⇒ **该次少记 63 B**。
少记量的一般式 = `RoundUp(size) − size`，**恒在 [0, 63] B**（`size` 为 64 的倍数时为 **0**）
⇒ ⇒ **单次少记上界 63 B**；**仓内少记总量未实测**（取决于各分配点的尺寸分布，本项不估计）。

---

## 2. 候选方案（至少两条，逐条列代价）

### 2.0 候选总览

| 方案 | 公共面改动 | 覆盖内存范围 | 字节开销 | 性能影响 | ABI 影响 | 迁移成本 |
|---|---|---|---|---|---|---|
| **A · 带尺寸释放**（`XfMem_Free(p, size)`） | **破坏性**（签名变） | 堆侧 173 处释放 **全部**；**arena 侧仍缺**（N2/N3） | **0** | 释放路径多 1 次 `fetch_sub`（O(1) 原子） | **破坏性**：公共头 1 个 + ABI 快照 1 行 | **高**：173 处调用点改签名 + **尺寸来源**须逐处补（§4.1） |
| **B · 尺寸前缀**（分配时把 size 写进块头前缀） | **零**（不改任何公共符号） | 堆侧 173 处释放 **全部**（**含 arena 块**，前缀随块走） | **+64 B/次分配**（前缀须 64 B 对齐才不破 `XF_ARENA_ALIGN`） | 分配路径多 1 次 64 B 写 + 释放路径多 1 次读 | **零**（纯实现内）⇒ **ABI 零漂移** | **中**：内部实现 + arena 侧另需按块计量 |
| **C · 内部记账表**（`ptr → size` 哈希表） | **零** | 堆侧 173 处释放全覆盖 | **表项 ≥ 16 B/活跃分配** + 哈希桶 | 分配/释放各 +1 次哈希查找（**热路径**） | **零** | **高**：引入并发容器（XF 现无哈希表基础设施） |

### 2.1 方案 A：带尺寸释放（`XfMem_Free(void* p, size_t size)`）

**签名形态**：

```c
/* 候选形态 A1（就地改签名）—— 破坏性 */
void XfMem_FreeSized(void* p, size_t size);   /* 新增，旧 XfMem_Free 保留但标废弃 */

/* 候选形态 A2（就地改签名，无过渡期）—— 破坏性最大 */
void XfMem_Free(void* p, size_t size);

/* 候选形态 A3（并入分配，释放带句柄）—— 破坏性最大且连带改分配 */
XfStatus XfMem_AllocSized(size_t size, void** out, size_t* allocBytes);
```

**尺寸用什么整型？**

- **推荐 `size_t`** —— 与 `XfMem_Alloc(size_t size, ...)`（`Mem.h:102`）、`XfArena_Alloc(XfArena*, size_t, void**)`（`Mem.h:168`）**同型**；
  且 `XfMem_Stats` 的 `liveBytes`/`peakBytes` 已是 `size_t*`（`Mem.h:129`）⇒ **同族一致，零新增类型概念**。
- **不推荐 `uint64_t`** —— 会让「分配用 `size_t`、释放用 `uint64_t`」在同一条调用链上出现**两种宽度**
  ⇒ 64 位平台无差异、32 位平台（`size_t` = 4 B）会引入**隐式窄化**；XF 现无 32 位目标，但引入即增一条需论证的不变量。
- **溢出如何处理？**
  - 释放路径用**减法**（`g_liveBytes.fetch_sub(size)`）⇒ 必须防**下溢**（传错尺寸 / 重复释放 ⇒ 计数变天文数字 ⇒ 静默失真）。
  - **推荐**：减法前**校验**（`size <= current`）⇒ 越界则**拒绝递减并计数异常**，**不静默**；
    这与 XF「失败即状态码、绝不静默降级」的纪律一致（`01 篇 §6`）。
  - `size_t` 本身的上溢：单次 `size` 由调用方给出，**与 `XfMem_Alloc` 的 `size` 同源** ⇒ 上溢面不新增。

**代价**：

1. **公共面破坏性**：`Mem.h:109` 签名变 ⇒ ABI 快照 `docs/ABI/XF_0.2.0-abi.txt:89` 变 ⇒ **G5 判红**（`tools/abi.py` 记 `FN` 整条原型文本，见 `tools/abi.py:31-34`）。
2. **调用点 173 处**（§4.1）⇒ 每一处都要**给出正确的尺寸** ⇒ 这是方案 A 的**真正难点**（不是改签名本身）。
3. **尺寸在作用域外的点**：实测 **23 处**释放的是**成员/复合表达式**（`g->adj`、`r->buf`、`w->rows`、`rows[i].buf`、`mi->base` 等）⇒ **该处没有现成的尺寸变量** ⇒ 必须**新增字段**把尺寸存起来。
4. **陈旧尺寸陷阱**：**realloc 型**释放点（如 `Ordering.cpp:1365-1370` 的 `Reserve`、`Csr.cpp:480-488` 的行缓冲扩容、`Solve.cpp:166-181`）释放的是**旧缓冲** ⇒ 其尺寸是**扩容前的旧容量**，而代码里现存的 `cap_`/`r->cap` 已被新值覆盖 ⇒ **必须另存旧尺寸**，否则递减数错 ⇒ **静默失真**（不报错、不崩）。这是方案 A 最危险之处。
5. **arena 侧仍缺**（N2/N3）⇒ 方案 A **单独使用不构成完整方案**。

### 2.2 方案 B：尺寸前缀（分配时把 size 写进块头）

**机制**：`XfMem_Alloc` 向宿主要 `RoundUp(size) + 64` 字节，**在返回指针前 64 B 内写入 `size`**；
`XfMem_Free(p)` 读 `p[-64..-1]` 取出 `size` 后递减。

**关键对齐论证**：`XF_ARENA_ALIGN = 64`（`Mem.h:65`）⇒ 前缀取 **64 B** 可保证
`base ≡ 0 (mod 64)` ⇒ `base + 64 ≡ 0 (mod 64)` ⇒ **载荷仍 64 B 对齐** ⇒ **不破对齐契约**。
若前缀取 8 B，则载荷对齐降为 8 B ⇒ **破坏 `XF_ARENA_ALIGN` 契约** ⇒ 不可接受。

**字节开销（**上界推算 · 非实测**）**：前缀占用 = **64 B × 同时存活的分配数**。
以 `release_perf_baseline.md` 的**直解 n=8,000 实测分配次数 127,322**（**累计**次数，`release_perf_baseline.md:848`）为标度：

| 量 | 数值 | 性质 |
|---|---|---|
| 累计分配次数 | **127,322** | **实测**（`release_perf_baseline.md:848`） |
| 前缀开销**上界**（若全部同时存活） | 127,322 × 64 B = **8,148,608 B = 7.77 MiB** | **上界**（把累计次数当作并发存活数 ⇒ **偏大**） |
| 上界占该算例 XF 累计分配（9,579,131,408 B） | **0.085%** | 上界占比 |
| 上界占该算例进程 RSS 高水位（67,496 KB） | **11.79%** | **上界**占比 |

⇒ ⚠ **口径说明（不可含糊）**：**127,322 是累计分配次数，不是同时存活的分配数** ⇒
**前缀的真实峰值开销 = 64 B × 峰值并发存活分配数**，该数**当前不可得**
（这恰恰是本项要造的能力本身 ⇒ **自指**，不能在本单测出）⇒
⇒ **7.77 MiB / 11.79% 是上界，实际值严格小于此**。
⇒ **裁决须按「上界」而非「典型值」看待此代价**（求解器的分配-释放是交替进行的 ⇒ 实际并发存活数远小于累计次数），
⇒ **若须精确值，须在实施后用本项造出的真·存活口径反查**（自指已解 ⇒ 届时可测）。

**相对 A 的优势**：

- **公共面零改动 ⇒ ABI 零漂移** ⇒ **不走 G5 重基线流程**（这是本仓「判据只许变严」下的**最大优势**）。
- 173 处调用点**一处不改** ⇒ **迁移成本最低**。
- 尺寸随块走 ⇒ **arena 块也可同样处理**（arena 块由 `HostAlloc` 分配、`HostFree` 释放 ⇒ 旁路上加同样前缀即可 ⇒ **N2 顺带解决**）。

**相对 A 的劣势**：

- **每分配 64 B**（§2.2 表）⇒ 大量小对象场景（如 `Ordering.cpp` 的 `AllocT<int32_t>`）相对开销高。
- 前缀方案要求**所有走 `HostAlloc` 的路径统一加前缀** ⇒ `DefaultAlloc`、宿主注入分配器（`XfMem_SetHost`）**都要改** ⇒ **宿主注入路径下前缀无法保证**（见 §8 未覆盖项）。

### 2.3 方案 C：内部记账表（`ptr → size`）

**机制**：`XfMem_Alloc` 把 `(ptr, size)` 记入一张并发哈希表；`XfMem_Free(p)` 查表得 `size`、递减计数、删表项。

**代价**：

1. **热路径哈希查找**：XF 的分配/释放在求解热路径上（实测 n=8,000 直解 **127,322 次分配**）⇒ 每次分配 +1 次插入、每次释放 +1 次查找 +1 次删除。
2. **表项开销**：每活跃分配 ≥ 16 B（key 8 + value 8）+ 哈希桶 ⇒ **与方案 B 的 64 B 同量级甚至更差**（方案 B 是**固定** 64 B，方案 C 是**可变**）。
3. **并发容器**：XF 现**无**哈希表基础设施 ⇒ 需自研并发表（`01 篇` 的「零外部依赖」约束下）。
4. **arena 载荷仍缺**（N3）⇒ arena 载荷需**另设**按块的计量 ⇒ **两套机制并存**。
5. **误用风险**：`XfMem_Free` 传入非 XF 指针（`Mem.h:107` 已声明是 UB）⇒ 表里查不到 ⇒ 行为须定义（**静默忽略**还是**崩**）。

⇒ **方案 C 不推荐作主路径**：性能代价与内存代价**双高**，而收益（不改 ABI）方案 B **零成本达成**。

### 2.4 三方案对照小结

| 判据 | A（带尺寸释放） | B（尺寸前缀） | C（记账表） |
|---|---|---|---|
| 公共头改动 | **破坏性** | **零** | **零** |
| ABI 快照漂移 | **1 行**（`abi.txt:89`） | **0** | **0** |
| 173 处调用点是否要改 | **全部要改** | **一处不改** | **一处不改** |
| 额外字节开销 | **0** | **+64 B/分配**（n=8,000 直解标度下**上界** 7.77 MiB / RSS 的 11.79%，§2.2） | **≥16 B/活跃分配 + 桶** |
| 热路径性能代价 | 释放多 1 次原子减 | 分配多 1 次 64 B 写 | 分配/释放各 1 次哈希 |
| 陈旧尺寸风险 | **高**（realloc 点需另存旧尺寸，否则静默失真） | **无**（尺寸随块） | **无** |
| 是否解决 arena 侧（N2） | **否** | **是**（前缀可加于 `HostAlloc` 路径） | **否** |
| 是否解决 arena 载荷（N3） | **否** | **需另设按块计量** | **需另设按块计量** |

---

## 3. ABI 后果

### 3.1 破坏面（实测）

| 面 | 实测数量 | 复算命令 |
|---|---|---|
| 公共头总数（`include/**/*.h`） | **69** | `find include -name '*.h' \| wc -l` |
| 提及 `XfMem_Free`/`XfMem_Stats`/`XfMem_Alloc`/`XfArena_*` 的公共头 | **1**（`include/XF/Core/Mem.h`） | `grep -rl 'XfMem_Free\|XfMem_Stats\|XfMem_Alloc\|XfArena_' include/` |
| 直接 `#include "XF/Core/Mem.h"` 的公共头 | **41** | `grep -rl 'XF/Core/Mem.h' include/ \| wc -l` |
| 直接引用 `Mem.h` 的文件总计（`include`+`src`+`tests`+`tools`） | **86** | `grep -rl 'XF/Core/Mem.h' include src tests tools \| wc -l` |
| ABI 快照中的 `FN` 条目总数 | **450** | `grep -c '^FN ' docs/ABI/XF_0.2.0-abi.txt` |
| ABI 快照中受影响的行 | **1**（`abi.txt:89` `FN void XfMem_Free(void* p);`） | `grep -n 'XfMem_Free' docs/ABI/XF_0.2.0-abi.txt` |
| ABI 快照指针条目（`abi_ptr`）中的 Mem 相关 | **3**（`XfMemHost.alloc`/`free`/`ctx`） | `grep -n 'XfMemHost' docs/ABI/XF_0.2.0-abi-ptr.txt` |
| `Mem.h` 当前行数 | **217**（改签名**若不增行** ⇒ 行号零漂移） | `wc -l include/XF/Core/Mem.h` |

⇒ **破坏面在公共面是 1 个头 + 1 条 ABI 行**；**41 个公共头间接依赖** `Mem.h` ⇒ **任何 `Mem.h` 改动都会触发 41 个头的重编译**（这是**成本**，不是**破坏**）。

### 3.2 是不是破坏性变更？—— **是**

- 方案 A 的 A2/A3 形态：**改既有 `FN` 原型文本** ⇒ `tools/abi.py` 记 `FN` 整条原型（`tools/abi.py:31-34`）⇒ **G5 必判红** ⇒ 须走「提升 minor + 重新评审 + 重基线」流程。
- 方案 A 的 A1 形态（新增 `XfMem_FreeSized`、保留旧 `XfMem_Free`）：**新增 `FN` ⇒ 快照行数变 ⇒ G5 同样判红** ⇒ 仍须重基线。
- 方案 B / C：**公共符号零变化 ⇒ ABI 快照零漂移 ⇒ G5 不判红**。

⇒ **结论**：**只有「带尺寸释放」这一族是破坏性的**；**方案 B 在 ABI 上是零破坏**。

### 3.3 时机

- **XF 当前版本尚未对宿主发布**（brief 明确；`abi.py` 自述「公共头先冻结、后实现，冻结证据是快照」，`tools/abi.py:8-13`）⇒
  **此刻破坏 `XfMem_Free` 的外部影响面 = 0**（仓内 173 处调用点**全部可由本仓改**，无外部宿主需协调）。
- ⇒ **若最终裁定走方案 A，现在做比「发布后再做」便宜一个数量级**（后者需双接口过渡期 + 弃用周期 + 宿主迁移）。
- ⚠ **反向风险**：XF 一旦对宿主发布，改 `XfMem_Free` 签名 ⇒ **所有宿主必须重编** ⇒ 届时成本从「173 处仓内调用点」升级为「173 处 + 全部宿主」。⇒ **这是「现在做」的核心理由**。

---

## 4. 迁移路径

### 4.1 既有调用方怎么办（实测清单）

`XfMem_Free` 真实调用表达式 **173 处**（排除注释行、排除 `Mem.cpp:229` 定义行）：

| 文件 | 调用表达式数 | 所在行数 |
|---|---|---|
| `src/Linalg/Ordering/Ordering.cpp` | **100** | 98 |
| `src/Linalg/Solve/Solve.cpp` | **36** | 36 |
| `src/Linalg/Sparse/Csr.cpp` | **33** | 33 |
| `src/Core/Service/Thread.cpp` | **3** | 3 |
| `tests/Unit/TestCore.cpp` | **1** | 1 |
| **合计** | **173** | **171** |

> 复算：`grep -rn 'XfMem_Free(' src tests tools --include=*.cpp | grep -v '^\S*:[0-9]*: *//' | grep -v 'Mem.cpp:229' | grep -o 'XfMem_Free(' | wc -l`
> （按文件：`... | cut -d: -f1 | sort | uniq -c | sort -rn`）

**按「尺寸来源」分类（实测）**：

| 类别 | 数量 | 含义 | 迁移动作 |
|---|---|---|---|
| **A 类**：所在大括号区域内**有**分配调用 | **150** | 尺寸**产生于同一区域内**（但**不等于**「释放点处尺寸仍正确」⇒ 见 §4.2 陈旧尺寸陷阱） | 逐处确认，**改签名** |
| **B 类**：释放的是**成员/复合表达式**（`g->adj`、`r->buf`、`w->rows`、`rows[i].buf`、`mi->base`、`pool_`、`keys_` 等） | **23** | 该处**无现成尺寸变量** | **须新增字段**存尺寸 |
| **C 类**：区域内**无**分配调用 | **0** | — | — |

> 分类复算：`%TEMP%/xf_scope2.py`（按大括号深度切区域，**不是**按函数名 ⇒ 不受解析器误判影响）。
> ⚠ **150 这个数是「区域内有分配调用」，不等于「尺寸一定正确」** —— 见 §4.2 的陈旧尺寸问题。

**去重后的释放对象**：**66 个**不同表达式；其中 **41 个**在**多于 1 处**被释放（合计 **149 处**）
⇒ ⇒ **同一个缓冲的尺寸须在每一处都可得** ⇒ 若走「存字段」路线，**须存 41 个对象的尺寸**（不是 66 个）。

### 4.2 三个必须单独处理的陷阱（实测定位）

1. **realloc 型释放：尺寸是「旧容量」，现存变量已被覆盖**
   - `src/Linalg/Ordering/Ordering.cpp:1365-1370`（`Reserve`）：先 `AllocT(ncap+1)` 得新池，**再** `XfMem_Free(pool_)` 释放旧池 ⇒ 旧池尺寸是**旧 `cap_`**。
   - `src/Linalg/Sparse/Csr.cpp:480-488`：`AllocT(ncap)` 后 `XfMem_Free(r->buf)` ⇒ 旧尺寸是**旧 `r->cap`**。
   - `src/Linalg/Solve/Solve.cpp:166-181`：`AllocT(cap)` 后 `XfMem_Free(r->cols)` / `r->vals` ⇒ 旧尺寸是**旧 `r->cap`** × `sizeof`。
   ⇒ **走方案 A 时这 3 类点必须另存旧尺寸**，否则**静默递减错数**（不崩、不报错 ⇒ 比崩溃更坏）。
   ⇒ **走方案 B（尺寸随块）时这 3 类点自动正确** ⇒ **方案 B 在此处有结构性优势**。

2. **成员字段释放（B 类 23 处）**：如 `Ordering.cpp:1282-1284`（`start_`/`len_`/`pool_`）、
   `Solve.cpp:309-311`（`w->mult`/`w->cols`/`w->rows`）⇒ 须在持有者结构里**新增尺寸字段**。

3. **arena 侧三条缺口（N2/N3）**：无论 A/B/C，都须**另设** arena 计量：
   - arena **块**：`NoteAlloc(cap)`（`:309`）已计 ⇒ 须在 `XfArena_Destroy`（`:414-426`）**对称递减**；
   - arena **载荷**：当前**完全不计入**（`:332-347`）⇒ 须**新增**（块内 used 差值即可）；
   - `used`/`peak` **head 块口径**（`:407-408`）⇒ 须**修成全域口径**（否则门禁拿到低报值，§1.5）。

### 4.3 是否需要过渡期双接口？旧接口保留多久？

- **若走方案 A ⇒ 需要过渡期**：
  - 保留旧 `XfMem_Free(void*)` 标记**废弃**（散文注明「不递减计数」），新增 `XfMem_FreeSized(void*, size_t)`；
  - 过渡期内**两个接口的计数口径必须一致**（旧的**不减**、新的**减**）⇒ ⇒ **旧接口期间 `liveBytes` 语义仍然不完整** ⇒ 过渡期内**不得**把 `liveBytes` 用作门禁。
  - 旧接口保留期限：**建议与宿主发布节奏绑定**（宿主发布前完成全量迁移 ⇒ 旧接口在发布时删除）。
- **若走方案 B ⇒ 不需要过渡期**：公共符号零变化 ⇒ **173 处一处不改** ⇒ **无迁移期**。
- **既有测试的兼容性（实测）**：`tests/Unit/Linalg/TestPrecondAmg.cpp:877/885/893` 断言的是
  **区间内的相等**（`live1 == live0`）⇒ ⇒ **累计口径与真·存活口径都满足** ⇒
  **散文订正与口径改造均为零回归**（与队列备注一致）。
  ⚠ 但 `TestArena.cpp:110` 断言 `after.used == kHeaderPad`（64）⇒ **修 `used` 口径若改成「全块求和」，单块 arena 下仍是 64 ⇒ 该断言不破**（单块时 head 块 = 全 arena）；多块场景该断言不涉及 ⇒ **需在新实现时补一条多块判据**。

---

## 5. 替代方案（不改 ABI 的路径）

### 5.1 「近似存活字节」的可选形态与误差（实测）

| 形态 | 口径 | 误差来源 | **误差（实测）** |
|---|---|---|---|
| **① 进程 RSS**（`/proc/self/status` 的 `VmHWM`） | 进程**实际驻留**峰值 | 含分配器碎片、未归还内存、驱动自身占用、**非 XF 的全部内存** | **不是「近似存活」而是另一个量** ⇒ 见 §6（实测：释放 64 MiB 后 RSS 仍为 67,492 KB，而 XF `liveBytes` 恒为 134,217,728） |
| **② arena 全域已用字节**（**须先修 `used`/`peak` 口径**） | arena **载荷**净占用（不含块头与块尾余量） | 块头 64 B × 块数 + 块内对齐填充 | **修后误差 = 块头 + 对齐填充**：实测多块场景（5 块 / 40,960 B 载荷）块头 **320 B** + 对齐填充 ⇒ **远小于载荷本身**；**当前（未修）口径下误差达 −72.3%**（见 §1.5 表） |
| **③ 按尺寸桶近似**（分配时记入桶，释放时**不减**） | 每桶的**累计**分配量 | 释放不减 ⇒ 只增不减 | **无界**（随分配次数线性增长）⇒ **不满足「存活」语义** ⇒ **不可作为门禁口径** |
| **④ arena 块容量**（`capacity`，已存在） | arena **向宿主要的**总字节 | 含块头与块尾未用余量 | **实测**：单块场景 `capacity=1,048,576` vs 载荷 `40,960` ⇒ **高出 1,007,616 B（25.6×）**，载荷仅占 `capacity` 的 **3.91%** ⇒ **只能作「上界」用，不能作「存活」用** |

**②③ 的实测对照**（`%TEMP%/xf_arenaerr.cpp`，**外部自记账** vs `XfArena_Stat`）：

| 场景 | 块数 | 真实载荷（自记账） | `capacity` | `used`（当前 head 口径） | `used` 相对真实载荷 |
|---|---|---|---|---|---|
| hint=4096, 12×512 | **2** | 6,144 | 10,240 | 2,624 | **−57.3%** |
| hint=4096, 40×1024 | **5** | 40,960 | 54,016 | 11,328 | **−72.3%** |
| hint=1 MiB, 40×1024 | 1 | 40,960 | 1,048,576 | 41,024 | +0.2% |
| hint=64 KiB, 200×256 | 1 | 51,200 | 65,536 | 51,264 | +0.1% |

⇒ **单块时 `used` 几乎等于真实载荷**（+0.1% ~ +0.2%，差额 = 块头 64 B + 对齐填充）⇒
⇒ **多块时 `used` 系统性低报 57% ~ 72%** ⇒ **块数越多，低报越重** ⇒
⇒ **「Arena 侧真·已用峰值」这一替代口径的前提，仅在单块 arena 成立**。

### 5.2 ⚠ 替代路径的前置条件（实测发现）

**队列备注所依赖的「Arena 侧真·已用峰值」实测不成立**（§1.5）⇒
⇒ **「不改 ABI 的替代路径」的正确形态是「先修 `used`/`peak` 口径（纯实现内，ABI 零漂移），再把它作为门禁口径」**。
⇒ 修法：把 `Mem.cpp:407-408` 的 head 块口径改为**全块求和**（与 `:402-405` 的 `capSum` 同法）⇒
**纯实现内 ⇒ ABI 零漂移 ⇒ 不走 G5**。

### 5.3 不改 ABI 能不能给「**真**·存活字节」（非近似）？

- **能，但只在 arena 侧**：arena 的块容量已知（`blk->capacity`）、块内已用已知（`blk->used`）⇒
  **arena 载荷净占用可精确算出**（Σ 块 `used` − Σ 块头 + Σ 对齐填充）⇒ **误差仅对齐填充**。
- **堆侧不能**：堆侧的「已释放字节数」在 `XfMem_Free` 不带尺寸的前提下**信息不可得**
  ⇒ **只能靠方案 B/C 在分配时留下尺寸记录** ⇒ ⇒ **「不改 ABI 的真·存活字节」在堆侧只能靠「内部记账」（B/C），不能靠「不改任何实现」**。

---

## 6. 与 RSS 口径的关系（两个不同的量，不可混用）

| 维度 | **RSS（进程驻留）** | **存活字节（XF 记账净占用）** |
|---|---|---|
| 度量对象 | **操作系统**给的页（`VmHWM`/`VmRSS`） | **XF 自己**记账的净分配 |
| 含碎片 / 未归还内存 | **含**（glibc 未 `munmap` 的仍驻留） | **不含** |
| 含非 XF 分配（驱动自身 `std::vector` 等） | **含** | **不含** |
| 是否随 `free` 立即下降 | **否**（实测：释放 64 MiB 后 RSS 133,032 KB → 67,492 KB，**第二次释放才回落到 1,952 KB**） | **是**（真·存活口径下） |
| 当前 XF **能不能拿到** | **能**（`/proc/self/status`，Linux） | **不能**（本项的缺口） |
| 平台可移植性 | **限 Linux**（Windows/macOS 需另取路径） | **跨平台**（XF 自身记账） |
| **各自用途** | **内存门禁**（会不会 OOM / 超预算） | **归因**（XF 自己占了多少 / 有没有泄漏） |

**实测对照**（`%TEMP%/xf_rssprobe.cpp`）：

```
baseline                            RSS=   1760 KB | XF liveBytes=          0
alloc 64MiB (未触碰)                 RSS=   1956 KB | XF liveBytes=  67108864
memset 64MiB (已触碰)                RSS=  67492 KB | XF liveBytes=  67108864
再 alloc+memset 64MiB                RSS= 133032 KB | XF liveBytes= 134217728
free a (64MiB)                      RSS=  67492 KB | XF liveBytes= 134217728
free b (64MiB)                      RSS=   1952 KB | XF liveBytes= 134217728
```

⇒ **两条结论**：
1. **RSS ≥ 存活字节**（本例中 RSS 峰值 133,032 KB vs XF 记账 128 MiB ≈ 134,217,728 B，两者在**已触碰且已归还**的理想情形下同量级；**一旦分配器不归还，RSS 显著高于存活字节**）⇒
   ⇒ **RSS 是存活字节的「上界型」口径**（在分配器不归还时偏大，在碎片少时接近）。
2. **RSS 无法归因**：本例中 XF 累计 128 MiB，但进程 RSS 峰值 133,032 KB 里还含驱动自身占用与碎片 ⇒
   ⇒ **「内存门禁」用 RSS；「XF 归因 / 泄漏检测」用存活字节** ⇒ **二者不可互替**。

⚠ **明确禁止**（与 `Mem.h:119-125` 的 `@warning` 一致）：**不得把 `liveBytes`/`peakBytes` 当「峰值内存」引用**。

---

## 7. 推荐（裁决 + 依据 + 反向风险）

### 7.1 推荐方案

**分两档落地**（**第一档零 ABI 破坏、可立即做；第二档须负责人裁定破坏性变更**）：

**第一档（推荐立即做 · 零 ABI 破坏 · 纯实现内）**：
1. **修 `XfArena_Stat.used`/`.peak` 的口径**：从 head 块单块口径（`Mem.cpp:407-408`）改为**全块求和**（与 `capacity` 同法）⇒ **ABI 零漂移** ⇒ 消除 §1.5 的口径不一致与「扩块即下降」。
2. **修 `NoteAlloc` 的记账粒度**（N4）：记 `RoundUp(size)`（实际向宿主要的字节）而非请求字节 ⇒ 消除**每次 [0, 63] B 的少记**（上界 63 B/次，N4）。
3. **arena 侧对称递减 + 载荷计量**（N2/N3）：`XfArena_Destroy` 处对 arena **块容量**对称递减；arena **载荷**按块内 `used` 差值计入。
   ⇒ **完成后 arena 侧即有真·存活/峰值口径** ⇒ 门禁在 arena 路径上**立即可用**。

**第二档（须负责人裁定 · 破坏性 · 仅当「堆侧真·存活字节」确有必要时）**：
- **方案 B（尺寸前缀）** 优先于方案 A（带尺寸释放）——
  理由：**ABI 零漂移**（不走 G5）、**173 处调用点一处不改**（迁移成本最低）、**realloc 陈旧尺寸陷阱自动消失**（尺寸随块）、**顺带解决 N2**（前缀可加于 `HostAlloc` 路径）。
- **不推荐方案 C**（内部记账表）：性能与内存代价双高，且 arena 载荷仍需另设机制。

### 7.2 依据

1. **「诚实优先于体面」**：当前 `liveBytes` 名不符实已被裁定 212 ⑥ 认定并订正散文 ⇒
   **下一步应是让实现追上口径**，而不是让口径迁就实现。
2. **本项实测已证**：只改 `XfMem_Free` 签名**解决不了 arena 侧**（N2）**也覆盖不了 arena 载荷**（N3）
   ⇒ ⇒ **单点破坏性改动（方案 A 单独）不构成完整方案** ⇒ 先做第一档（arena 侧完整、零破坏）是**性价比最高**的一步。
3. **ABI 零破坏优先**（本仓 G5 纪律：任何公共面变化 ⇒ 版本流程 + 重基线）：
   **第一档全在实现内 ⇒ 不触发 G5** ⇒ 风险面最小。
4. **代价可量化**：方案 B 的 64 B/分配在 n=8,000 直解标度下的**上界** = RSS 高水位的 **11.79%**
   （**上界非典型值**，§2.2 已说明「累计次数 ≠ 并发存活数」）⇒
   ⇒ **这是必须让负责人看见的数字**，不能只说「开销很小」。
5. **时机**：宿主未发布 ⇒ 破坏性变更此刻外部成本为 0（§3.3）。

### 7.3 反向风险

| 风险 | 触发条件 | 后果 | 缓解 |
|---|---|---|---|
| **R-1 方案 B 的 64 B 前缀吃掉显著内存** | 大量小对象分配（`Ordering.cpp` 的 `AllocT<int32_t>` 等） | RSS 上升（标度**上界** **11.79%**，§2.2）⇒ **存在把「省内存」变成「加内存」的风险** | 裁决时把 11.79% **上界**摆明（并说明实际值严格更小）；或改用「仅对 ≥ 某阈值的分配加前缀」的**混合策略**（须新增一条不变量） |
| **R-2 方案 A 的陈旧尺寸** | realloc 型释放点传了**新**尺寸 | **静默失真**（计数错、不报错）⇒ 比崩溃更坏 | 走方案 B 天然规避；走方案 A 则须在 3 类 realloc 点另存旧尺寸 + **加判据**（断言递减后计数非负） |
| **R-3 arena 口径修复有打破既有断言的风险** | 把 `used` 改成全块求和 | 多块场景下 `used` 数值变大 ⇒ 依赖 `used` 绝对值的断言会失效 | 实测：`TestArena.cpp:110` 断言 `after.used == 64` 在**单块**下不破（单块时 head = 全 arena）；多块场景该断言不涉及 ⇒ **须补一条多块新判据** |
| **R-4 宿主注入分配器下前缀不可保证** | 宿主实现 `XfMem_SetHost` 的 `alloc/free` | 前缀方案要求 XF **自己**掌握块布局 ⇒ 宿主返回的指针**未必**带前缀 ⇒ 释放时读到**非尺寸数据** ⇒ 计数错 | 前缀方案**必须**要求「宿主分配器的 `free` 由 XF 回调时自己减去前缀」⇒ 须**改写 `XfMemHost` 契约**（`Mem.h:79-84`）⇒ **那就不是零公共面改动**了 ⇒ **须负责人裁** |
| **R-5 误把 arena `peak` 当全局峰值** | 沿用旧散文/旧结论 | 门禁拿到**低报值**（§1.5 实测）⇒ 门禁形同虚设 | 第一档第 1 项即为修此；修后须同步更新 `Mem.h:135-141` 的散文（**纯散文 · ABI 中性**，与 rev2 同款） |
| **R-6 计数下溢** | 尺寸传错 / 重复释放 | `fetch_sub` 下溢 ⇒ 计数变天文数字 ⇒ 静默失真 | 减法前校验 `size <= current`，越界则**拒绝递减并计异常**（不静默） |

---

## 8. 未覆盖 / 无法确定（显式列出）

1. **arena 载荷字节在块内的精确分布，当前不可得**：`XfArenaBlock` 只有 `{next, capacity, used}`（`Mem.cpp:166-170`），
   **没有「本次分配占多少」的分项记录** ⇒ arena 载荷的**精确**字节数（扣对齐填充）**当前不可算**，
   只能算到「块内 used 差值」这一级 ⇒ 第一档第 3 项若要求精确载荷字节，**须给块头加字段**（ABI 零漂移，纯实现内）。
2. **宿主注入分配器下的真实占用不可知**：`XfMem_SetHost`（`Mem.h:93`）允许宿主接管分配 ⇒
   **宿主内部怎么记账（池？大页？显存池？）XF 不可知** ⇒ 存活字节在宿主路径下**只能反映 XF 的请求量**，
   **不等于**宿主的真实驻留 ⇒ 前缀方案在此路径下的可行性见 **R-4**。
3. **32 位平台的行为未实测**：本项全部实测在 x86-64（`sizeof(size_t)==8`，`%TEMP%/xf_more.sh`）⇒
   `size_t` 选型论证（§2.1）中的 32 位窄化推理**未实测**；XF 现无 32 位目标，但若引入则须复测。
4. **`peakBytes` 复位后「弹回累计值」这一事实**已在 `Mem.h:114-116` 的散文里被写成「从 0 重新爬升」
   ⇒ **本项只读不改公共头** ⇒ 登记为**待裁定的散文订正项**（与裁定 212 ⑥ 的 rev2 订正**同款性质**，可一并处理）。
5. **并发下的计数精度未量化**：`g_liveBytes` 用 `relaxed` 序（`Mem.cpp:138`）⇒ 并发分配/释放下
   **计数的线性一致性无保证** ⇒ 「真·存活字节」在多线程求解器下的**误差上界未实测**（本项探针均为单线程）。
6. **未测**：ASan/TSan 下方案 B（前缀方案会改变指针算术，**可能被消毒器报为「越界读」** ⇒
   须验证 `p[-64]` 是否被 ASan 认作合法 —— **本项未测**，登记为实施时的前置验证项）。

---

## 9. 零实施声明（可验证）

> ⚠ **本仓为多组员并发工作树** ⇒ `git status` **整体**不是本项的判据
> （他人正在改 `tools/abi.py` / `tools/xref_anchor.py` / `tools/bench/*` / `docs/BACKLOG/queue.json`
> / `txt/XF/18_性能基准矩阵.md` 等）。
> ⇒ **判据是「本项写面 scoped」**：本项**只新增 1 个文件**，且**未触碰任何既有文件**。

```
$ git status --porcelain include/ src/ tests/
（空 —— 公共头 / 实现 / 测试 全部零改动）

$ git status --porcelain -- docs/DEFECTS/evidence/mem_live_bytes_proposal.md
?? docs/DEFECTS/evidence/mem_live_bytes_proposal.md      ← 本项唯一新增文件

$ git status --porcelain -- include/ src/ tests/
（空 —— 公共头 / 实现 / 测试 零改动）

$ git diff --stat -- include/XF/Core/Mem.h src/Core/Service/Mem.cpp
（空 —— 本项只读的「冻结面」与「实现面」均零改动）
```

⇒ 公共头 `include/XF/Core/Mem.h`、实现 `src/Core/Service/Mem.cpp`、
以及 `include/**`、`src/**`、`tests/**` **全部零改动**。

⚠ **`txt/XF/**` 与 `docs/BACKLOG/queue.json` 的改动**在本工作树中**存在**，但**均非本项所为**
—— 前者是**他人在途组员**对 `txt/XF/18_性能基准矩阵.md` 的改动（与本项写面无关），
后者由**负责人**维护（本项**不碰**）。
⇒ **本项的可审计判据是「scoped 到本项写面 + 本项只读面」**，而非工作树整体状态
（工作树整体状态会随其他组员并发变化，不构成对本项的判据）。

**门禁实测**（本项交付时）：

| 门禁 | rc | 输出 |
|---|---|---|
| `python3 tools/plancheck.py` | **0** | `plancheck: 扫描 205 文件，发现 0 处` |
| `python3 tools/abi.py --check --root .` | **0** | `abi: 快照一致（版本 0.2.0，2688 行 / 2213 条条目）` |
| `python3 tools/dispatch.py --check` | **0** | `dispatch: 队列 273 项 blocked=2 done=235 in-flight=8 ready=28` / `队列校验通过` |
| `python3 tools/ruling_ref_check.py` | **0** | — |
| `python3 tools/prose_matrix_check.py` | **0** | — |
| `python3 tools/failmatrix.py` | **0** | — |
| `python3 tools/deadopts.py` | **0** | — |
| `python3 tools/depscan.py` | **0** | — |
| `python3 tools/handle_outdepth.py` | **0** | — |
| `python3 tools/family_name.py` | **0** | — |
| `python3 tools/enccheck.py` | **0** | — |
| `python3 tools/ghostapi.py` | **0** | — |
| `python3 tools/unimplscan.py` | **0** | — |
| `python3 tools/matrix_geom.py` | **0** | — |
| `python3 tools/abi_ptr.py` | **0** | — |
| `python3 tools/typedef_prose.py` | **0** | — |
| `python3 tools/xref_anchor.py` | **0** | — |
| `python3 tools/determinism.py` | **0** | — |
| `python3 tools/lint.py` | **0** | `lint: 扫描 243 文件，发现 0 处`（本项交付时实测；本项新增文件为 `.md`，**不在 lint 扫描范围** —— `tools/lint.py:189/208` 只扫 `.h`/`.cpp`） |
| `python3 tools/sanitizer_gate.py` | **2** | ⚠ **「未执行」**（默认档不构型、不跑）⇒ **退出码 2 ≠ 通过**，本项**不据此声称任何消毒器结论** |

---

## 10. 复算命令（负责人可独立复算）

**前置**：`wsl -e bash -lc "cd /mnt/e/MiniMax/XF && <cmd>"`（Windows 侧 `python`/`python3` 是 Store 占位程序，不可用）。

### §1 实现事实

```bash
# 三个计数器与其全部写入点
grep -n 'g_liveBytes\|g_peakBytes\|g_allocNums' src/Core/Service/Mem.cpp
# NoteAlloc 的两处调用（heap / arena 块）
grep -n 'NoteAlloc' src/Core/Service/Mem.cpp
# 全文件递减计数出现次数（应为 0）
grep -c 'fetch_sub' src/Core/Service/Mem.cpp
# 三个公共函数的定义行
grep -n 'void XfMem_Free\|XfStatus XfMem_Stats\|XfStatus XfMem_ResetPeak' src/Core/Service/Mem.cpp
# 记账粒度偏置（RoundUp 请求 vs NoteAlloc 记账）
grep -n 'RoundUp(size)\|NoteAlloc(size)\|NoteAlloc(cap)' src/Core/Service/Mem.cpp
# arena 旁路（HostAlloc/HostFree 直连）
grep -n 'HostAlloc(\|HostFree(' src/Core/Service/Mem.cpp
# XfArena_Stat 的三个口径字段
grep -n 'capSum\|stat->used\|stat->peak\|stat->capacity' src/Core/Service/Mem.cpp
```

### §2 调用点实测

```bash
# XfMem_Free 调用表达式总数（排除注释行、排除定义行）
grep -rn 'XfMem_Free(' src tests tools --include=*.cpp \
  | grep -v '^\S*:[0-9]*: *//' | grep -v 'Mem.cpp:229' \
  | grep -o 'XfMem_Free(' | wc -l            # ⇒ 173
# 按文件
grep -rn 'XfMem_Free(' src tests tools --include=*.cpp \
  | grep -v '^\S*:[0-9]*: *//' | grep -v 'Mem.cpp:229' \
  | cut -d: -f1 | sort | uniq -c | sort -rn
# XfMem_Alloc 调用表达式（排除定义行）
grep -rn 'XfMem_Alloc(' src tests tools --include=*.cpp \
  | grep -v '^\S*:[0-9]*: *//' | grep -v 'Mem.cpp:210' \
  | grep -o 'XfMem_Alloc(' | wc -l            # ⇒ 16
# AllocT 调用表达式（排除 3 处模板定义）
grep -rn 'AllocT(' src --include=*.cpp \
  | grep -v '^\S*:[0-9]*: *//' | grep -v 'XfStatus AllocT(size_t count' \
  | grep -o 'AllocT(' | wc -l                 # ⇒ 60
# arena 分配调用表达式（排除 2 处定义）
grep -rn 'XfArena_Alloc(\|XfArena_Calloc(' src tests tools --include=*.cpp \
  | grep -v '^\S*:[0-9]*: *//' | grep -v 'Mem.cpp:351' | grep -v 'Mem.cpp:373' \
  | grep -o 'XfArena_Alloc(\|XfArena_Calloc(' | wc -l   # ⇒ 80
```

### §3 公共面与 ABI 面

```bash
find include -name '*.h' | wc -l                                    # ⇒ 69
grep -rl 'XfMem_Free\|XfMem_Stats\|XfMem_Alloc\|XfArena_' include/  # ⇒ include/XF/Core/Mem.h
grep -rl 'XF/Core/Mem.h' include/ | wc -l                          # ⇒ 41
grep -rl 'XF/Core/Mem.h' include src tests tools | wc -l           # ⇒ 86
grep -c '^FN ' docs/ABI/XF_0.2.0-abi.txt                            # ⇒ 450
grep -n 'XfMem_' docs/ABI/XF_0.2.0-abi.txt                         # ⇒ 89 行是 XfMem_Free
wc -l include/XF/Core/Mem.h                                        # ⇒ 217
```

### 探针（可选复现 §1.3 / §1.5 / §6 的逐字输出）

探针源码与输出**不落仓**（落在 `%TEMP%`），**不进 `build/`**（`build/dev` 为他人在用的共享目录）⇒
如需复现，可按下述**自包含**方式在任一临时目录重建（**只读仓内源码**）：

```bash
# 以 §1.3 的堆累计口径探针为例（其余同构）
g++ -std=c++20 -I include -O1 <probe>.cpp \
    src/Core/Service/Mem.cpp src/Core/Service/Diag.cpp src/Core/Service/Status.cpp \
    -o <probe> && ./<probe>
```

⚠ **探针依赖**：需链 `Mem.cpp` + `Diag.cpp` + `Status.cpp`（`Status.cpp` 提供 `XfStatus_Number`/`XfStatus_Segment` 符号，
否则链接报 undefined reference）。

---

## 11. 关联章节

- `docs/DEFECTS/D-10-dense-rulings.md` —— 裁定 212 ⑥（F1 计量缺陷的独立复核与处置）· 裁定 212 ⑧（`peak_bytes` 列口径）
- `include/XF/Core/Mem.h`（**只读** · rev2 散文订正后的现状措辞 · `:109` 释放签名 · `:129` 统计签名 · `:135-141` `XfArenaStat` · `:185-195` arena 契约）
- `src/Core/Service/Mem.cpp`（**只读** · `:81-83` 计数器 · `:136-146` `NoteAlloc` · `:210-227` 分配 · `:229-235` 释放 · `:237-249` 统计 · `:251-255` 复位 · `:295-347` arena 块/载荷 · `:397-412` arena 统计口径）
- `docs/DEFECTS/evidence/release_perf_baseline.md`（**只读** · §3.6 语义实测 · §3.4 直解分配次数与 RSS 高水位标度 · `:1136` L4 计量口径待裁项）
- `docs/BACKLOG/queue.json`（**只读** · 队列项 `CORE-MEM-LIVE-BYTES` 的 `acceptCriteria` 与 `notes`）
- `txt/XF/01_工程与代码规范.md`（**只读** · §5 内存与所有权 · §6 错误处理纪律）
