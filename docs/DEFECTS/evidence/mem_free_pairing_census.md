# 堆侧「带尺寸释放」可行性普查 —— `XfMem_Free` 173 处调用点的来源判定

> **来源**：`D-10` 裁定 214（负责人独立复核 `XfMem_Free` 配对失衡，否决「分配时写尺寸前缀」方案）。
> **作者**：组员（worker）。**本项只产出事实与判定，不实施**；契约与 ABI 决策权在负责人。
> **本项写面**：`docs/DEFECTS/evidence/mem_free_pairing_census.md`（本文件，唯一新增文件）。
> **零实施声明**：`include/**` 与 `src/**` **一字节未改**（§7 给出 scoped 实证）。
> **取证方式**：**对仓内源码的静态数据流取证**（脚本在 `%TEMP%`，不进仓、不进 `build/dev`）。
> **复算**：§6 给出逐条复算命令（每条只依赖 `wsl -e bash` + 仓内文件，**不需要编译**）。

---

## 0. 口径（先定义，再计数）

### 0.1 「调用点」口径

**计调用表达式，不是行数**（同一行可能有 2 个调用）。

```bash
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && \
  grep -rn 'XfMem_Free(' src tests tools --include=*.cpp \
  | grep -v '^\S*:[0-9]*: *//' | grep -v 'Mem.cpp:229' | grep -o 'XfMem_Free(' | wc -l"
# ⇒ 173
```

- **173 处调用表达式** / **171 个源码行**（`Ordering.cpp:2141` 与 `Solve.cpp:2141` 各含 2 个调用）。
- 排除项：`Mem.cpp:229` 是**定义行**（`void XfMem_Free(void* p)`），`Mem.cpp:27` 是导出清单注释，`include/XF/Core/Mem.h` 只有声明（`Mem.h:109`）与散文（`:34/:44/:121`）。
- `tools/` 下 **0 处**；`src/` 172 处 + `tests/` 1 处。
- ⇒ **负责人复核的 173 这个数成立，本项独立复算一致。**

### 0.2 五类来源的判定口径

| 类 | 名称 | 判定规则（确定性、可脚本复算） |
|---|---|---|
| **S1** | `XfMem_Alloc` 直分配 | 该指针可沿**同函数内**的数据流回溯到一次 `XfMem_Alloc(size, &V)` 调用（允许 `X = static_cast<T*>(V)` 别名传播） |
| **S2** | `AllocT` 类（类型化薄壳） | 同上，但终点是 `AllocT<T>(count, &V)`（`Ordering.cpp:259` / `Solve.cpp:90` / `Csr.cpp:72`）或 `Heap::Alloc<T>(count, &V)`（`Ordering.cpp:521-530`） |
| **S3** | `XfArena_Alloc` 类 | 终点是 `XfArena_Alloc` / `XfArena_Calloc` / `ArenaCallocT`（arena **载荷**，块内切分，非 `HostAlloc` 返回值） |
| **S4** | 跨层传参（来源在本 TU 内不可解析） | 指针以**函数形参**或**结构体字段**形式跨边界进入，且在本 TU 内**找不到**对应分配点 |
| **S5** | 无法判定 | 上述皆不成立（残差） |

**关键前提（本项证伪了其中一条）**：`AllocT` / `Heap::Alloc` **不是独立分配器**，而是 `XfMem_Alloc` 的**类型化薄壳** ——
其函数体逐字为 `const XfStatus st = XfMem_Alloc(count * sizeof(T), &p);`（`Ordering.cpp:262` / `Solve.cpp:93` / `Csr.cpp:75` / `Ordering.cpp:525`）
⇒ ⇒ **凡经 `AllocT` 分配的内存，最终必走 `HostAlloc`**（`Mem.cpp:113-122`）。

### 0.3 溯源方法（脚本判定，非人眼数）

1. 剥离注释（保留行结构）⇒ 注释行不计入、注释里的分配点不计入。
2. 以 `)` 闭合参数表 + 紧随的 `{` 定位**函数体范围**（括号配对）⇒ 不受解析器误判影响。
3. 在函数体内做**流敏感**溯源：`XfMem_Alloc/AllocT/Alloc/XfArena_Alloc/XfArena_Calloc/ArenaCallocT(..., &V)` 记 `V` 的来源；
   `X = static_cast<T*>(V)` / `X = V` 传播别名；`h->f = V` 传播到字段。
4. 跨函数 / 跨结构体边界的 3 处，由**人工逐字核定**并附证据（§1 表中「来源可见性」列标注）。

### 0.4 阳性对照（证明分类器有判别力，不是默认「heap」）

在 `%TEMP%` 的 `Ordering.cpp` **副本**上追加三个合成用例（不进仓）：

```bash
wsl -e bash -lc "python3 /mnt/c/Users/徐成/AppData/Local/Temp/xf_census4.py --selftest"
# ⇒ SELFTEST arena=arena  cross=XLAYER  unknown=UNKNOWN
# ⇒ SELFTEST_RESULT=PASS
```

⇒ 分类器**能**判出 `arena` / `XLAYER` / `UNKNOWN` 三类 ⇒ §2 的「S3=0、S4=0、S5=0」是**实测结果**，不是默认兜底。

---

## 1. 逐处清单（173 处，含来源判定与判定依据）

| # | 位置 | 被释放指针 | 来源类 | 分配薄壳 | 证据位置 | 证据逐字 | 来源可见性 |
|---|---|---|---|---|---|---|---|
| 1 | `src/Linalg/Ordering/Ordering.cpp:463` | `keys_` | S2 `AllocT` 类（`Heap::Alloc` 同源薄壳） | `Alloc` | `src/Linalg/Ordering/Ordering.cpp:458` | `if (Alloc(static_cast<size_t>(cap_), &keys_) != XF_OK) {` | 过程内流敏感直溯 |
| 2 | `src/Linalg/Ordering/Ordering.cpp:471` | `keys_` | S2 `AllocT` 类（`Heap::Alloc` 同源薄壳） | `Alloc` | `src/Linalg/Ordering/Ordering.cpp:458` | `if (Alloc(static_cast<size_t>(cap_), &keys_) != XF_OK) {` | 成员字段级溯源（同 TU） |
| 3 | `src/Linalg/Ordering/Ordering.cpp:472` | `ids_` | S2 `AllocT` 类（`Heap::Alloc` 同源薄壳） | `Alloc` | `src/Linalg/Ordering/Ordering.cpp:462` | `if (Alloc(static_cast<size_t>(cap_), &ids_) != XF_OK) {` | 成员字段级溯源（同 TU） |
| 4 | `src/Linalg/Ordering/Ordering.cpp:547` | `nk` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:541` | `if (XfMem_Alloc(static_cast<size_t>(ncap) * sizeof(uint64_t), &nk)` | 过程内流敏感直溯 |
| 5 | `src/Linalg/Ordering/Ordering.cpp:558` | `ok` | S2 `AllocT` 类（`Heap::Alloc` 同源薄壳） | `Alloc` | `src/Linalg/Ordering/Ordering.cpp:458` | `if (Alloc(static_cast<size_t>(cap_), &keys_) != XF_OK) {` | 成员字段级溯源（同 TU） |
| 6 | `src/Linalg/Ordering/Ordering.cpp:559` | `oi` | S2 `AllocT` 类（`Heap::Alloc` 同源薄壳） | `Alloc` | `src/Linalg/Ordering/Ordering.cpp:462` | `if (Alloc(static_cast<size_t>(cap_), &ids_) != XF_OK) {` | 成员字段级溯源（同 TU） |
| 7 | `src/Linalg/Ordering/Ordering.cpp:579` | `g->off` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:618` | `XfStatus st = AllocT((static_cast<size_t>(n) + 1u), &g->off);` | 字段级溯源（同 TU） |
| 8 | `src/Linalg/Ordering/Ordering.cpp:580` | `g->adj` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:651` | `st = AllocT(static_cast<size_t>(total + 1), &g->adj);` | 字段级溯源（同 TU） |
| 9 | `src/Linalg/Ordering/Ordering.cpp:623` | `cursor` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:620` | `st = AllocT((static_cast<size_t>(n) + 1u), &cursor);` | 过程内流敏感直溯 |
| 10 | `src/Linalg/Ordering/Ordering.cpp:635` | `cursor` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:620` | `st = AllocT((static_cast<size_t>(n) + 1u), &cursor);` | 过程内流敏感直溯 |
| 11 | `src/Linalg/Ordering/Ordering.cpp:653` | `cursor` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:620` | `st = AllocT((static_cast<size_t>(n) + 1u), &cursor);` | 过程内流敏感直溯 |
| 12 | `src/Linalg/Ordering/Ordering.cpp:668` | `cursor` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:620` | `st = AllocT((static_cast<size_t>(n) + 1u), &cursor);` | 过程内流敏感直溯 |
| 13 | `src/Linalg/Ordering/Ordering.cpp:758` | `order` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:756` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &order); }` | 过程内流敏感直溯 |
| 14 | `src/Linalg/Ordering/Ordering.cpp:759` | `queue` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:755` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &queue); }` | 过程内流敏感直溯 |
| 15 | `src/Linalg/Ordering/Ordering.cpp:760` | `tmp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:754` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &tmp); }` | 过程内流敏感直溯 |
| 16 | `src/Linalg/Ordering/Ordering.cpp:761` | `seen` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:753` | `XfStatus st = AllocT(static_cast<size_t>(n), &seen);` | 过程内流敏感直溯 |
| 17 | `src/Linalg/Ordering/Ordering.cpp:782` | `order` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:756` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &order); }` | 过程内流敏感直溯 |
| 18 | `src/Linalg/Ordering/Ordering.cpp:783` | `queue` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:755` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &queue); }` | 过程内流敏感直溯 |
| 19 | `src/Linalg/Ordering/Ordering.cpp:784` | `tmp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:754` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &tmp); }` | 过程内流敏感直溯 |
| 20 | `src/Linalg/Ordering/Ordering.cpp:785` | `seen` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:753` | `XfStatus st = AllocT(static_cast<size_t>(n), &seen);` | 过程内流敏感直溯 |
| 21 | `src/Linalg/Ordering/Ordering.cpp:1015` | `order` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:990` | `st = AllocT(static_cast<size_t>(g->n), &order);` | 过程内流敏感直溯 |
| 22 | `src/Linalg/Ordering/Ordering.cpp:1016` | `queue` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:987` | `st = AllocT(static_cast<size_t>(g->n), &queue);` | 过程内流敏感直溯 |
| 23 | `src/Linalg/Ordering/Ordering.cpp:1017` | `tmp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:985` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(g->n), &tmp); }` | 过程内流敏感直溯 |
| 24 | `src/Linalg/Ordering/Ordering.cpp:1018` | `seen` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:984` | `XfStatus st = AllocT(static_cast<size_t>(g->n), &seen);` | 过程内流敏感直溯 |
| 25 | `src/Linalg/Ordering/Ordering.cpp:1058` | `sep` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1051` | `XfStatus st = AllocT(static_cast<size_t>(cnt), &sep);` | 过程内流敏感直溯 |
| 26 | `src/Linalg/Ordering/Ordering.cpp:1072` | `sep` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1051` | `XfStatus st = AllocT(static_cast<size_t>(cnt), &sep);` | 过程内流敏感直溯 |
| 27 | `src/Linalg/Ordering/Ordering.cpp:1077` | `sep` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1051` | `XfStatus st = AllocT(static_cast<size_t>(cnt), &sep);` | 过程内流敏感直溯 |
| 28 | `src/Linalg/Ordering/Ordering.cpp:1087` | `sep` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1051` | `XfStatus st = AllocT(static_cast<size_t>(cnt), &sep);` | 过程内流敏感直溯 |
| 29 | `src/Linalg/Ordering/Ordering.cpp:1135` | `buf` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1085` | `st = AllocT(static_cast<size_t>(cnt) * 2, &buf);` | 过程内流敏感直溯 |
| 30 | `src/Linalg/Ordering/Ordering.cpp:1136` | `sep` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1051` | `XfStatus st = AllocT(static_cast<size_t>(cnt), &sep);` | 过程内流敏感直溯 |
| 31 | `src/Linalg/Ordering/Ordering.cpp:1152` | `buf` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1085` | `st = AllocT(static_cast<size_t>(cnt) * 2, &buf);` | 过程内流敏感直溯 |
| 32 | `src/Linalg/Ordering/Ordering.cpp:1153` | `sep` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1051` | `XfStatus st = AllocT(static_cast<size_t>(cnt), &sep);` | 过程内流敏感直溯 |
| 33 | `src/Linalg/Ordering/Ordering.cpp:1172` | `queue` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1170` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &queue); }` | 过程内流敏感直溯 |
| 34 | `src/Linalg/Ordering/Ordering.cpp:1173` | `lv` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1169` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &lv); }` | 过程内流敏感直溯 |
| 35 | `src/Linalg/Ordering/Ordering.cpp:1174` | `mark` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1168` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &mark); }` | 过程内流敏感直溯 |
| 36 | `src/Linalg/Ordering/Ordering.cpp:1175` | `verts` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1167` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &verts); }` | 过程内流敏感直溯 |
| 37 | `src/Linalg/Ordering/Ordering.cpp:1176` | `isSep` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1166` | `XfStatus st = AllocT(static_cast<size_t>(n), &isSep);` | 过程内流敏感直溯 |
| 38 | `src/Linalg/Ordering/Ordering.cpp:1192` | `queue` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1170` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &queue); }` | 过程内流敏感直溯 |
| 39 | `src/Linalg/Ordering/Ordering.cpp:1193` | `lv` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1169` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &lv); }` | 过程内流敏感直溯 |
| 40 | `src/Linalg/Ordering/Ordering.cpp:1194` | `mark` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1168` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &mark); }` | 过程内流敏感直溯 |
| 41 | `src/Linalg/Ordering/Ordering.cpp:1195` | `verts` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1167` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &verts); }` | 过程内流敏感直溯 |
| 42 | `src/Linalg/Ordering/Ordering.cpp:1196` | `isSep` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1166` | `XfStatus st = AllocT(static_cast<size_t>(n), &isSep);` | 过程内流敏感直溯 |
| 43 | `src/Linalg/Ordering/Ordering.cpp:1282` | `start_` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1236` | `XfStatus st = AllocT(static_cast<size_t>(n) + 1u, &start_);` | 成员字段级溯源（同 TU） |
| 44 | `src/Linalg/Ordering/Ordering.cpp:1283` | `len_` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1237` | `if (st == XF_OK) { st = AllocT(static_cast<size_t>(n) + 1u, &len_); }` | 成员字段级溯源（同 TU） |
| 45 | `src/Linalg/Ordering/Ordering.cpp:1284` | `pool_` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1365` | `if (AllocT(static_cast<size_t>(ncap) + 1u, &np) != XF_OK) {` | 成员字段级溯源（同 TU） |
| 46 | `src/Linalg/Ordering/Ordering.cpp:1349` | `pool_` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1335` | `if (AllocT(static_cast<size_t>(live) + 1u, &np) != XF_OK) {` | 过程内流敏感直溯 |
| 47 | `src/Linalg/Ordering/Ordering.cpp:1370` | `pool_` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1365` | `if (AllocT(static_cast<size_t>(ncap) + 1u, &np) != XF_OK) {` | 过程内流敏感直溯 |
| 48 | `src/Linalg/Ordering/Ordering.cpp:1427` | `ver` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1418` | `if (AllocT(static_cast<size_t>(n), &ver) != XF_OK) {` | 过程内流敏感直溯 |
| 49 | `src/Linalg/Ordering/Ordering.cpp:1461` | `nbrs` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1458` | `st = AllocT(static_cast<size_t>(cap), &nbrs);` | 过程内流敏感直溯 |
| 50 | `src/Linalg/Ordering/Ordering.cpp:1462` | `sorted` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1453` | `st = AllocT(static_cast<size_t>(cap), &sorted);` | 过程内流敏感直溯 |
| 51 | `src/Linalg/Ordering/Ordering.cpp:1463` | `merged` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1447` | `st = AllocT(static_cast<size_t>(cap), &merged);` | 过程内流敏感直溯 |
| 52 | `src/Linalg/Ordering/Ordering.cpp:1464` | `newNoQ` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1445` | `st = AllocT(static_cast<size_t>(cap), &newNoQ);` | 过程内流敏感直溯 |
| 53 | `src/Linalg/Ordering/Ordering.cpp:1465` | `ext` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1426` | `if (AllocT(static_cast<size_t>(n), &ext) != XF_OK) {` | 过程内流敏感直溯 |
| 54 | `src/Linalg/Ordering/Ordering.cpp:1466` | `ver` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1418` | `if (AllocT(static_cast<size_t>(n), &ver) != XF_OK) {` | 过程内流敏感直溯 |
| 55 | `src/Linalg/Ordering/Ordering.cpp:1594` | `sorted` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1453` | `st = AllocT(static_cast<size_t>(cap), &sorted);` | 过程内流敏感直溯 |
| 56 | `src/Linalg/Ordering/Ordering.cpp:1595` | `merged` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1447` | `st = AllocT(static_cast<size_t>(cap), &merged);` | 过程内流敏感直溯 |
| 57 | `src/Linalg/Ordering/Ordering.cpp:1596` | `newNoQ` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1445` | `st = AllocT(static_cast<size_t>(cap), &newNoQ);` | 过程内流敏感直溯 |
| 58 | `src/Linalg/Ordering/Ordering.cpp:1601` | `nbrs` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1458` | `st = AllocT(static_cast<size_t>(cap), &nbrs);` | 过程内流敏感直溯 |
| 59 | `src/Linalg/Ordering/Ordering.cpp:1602` | `ext` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1426` | `if (AllocT(static_cast<size_t>(n), &ext) != XF_OK) {` | 过程内流敏感直溯 |
| 60 | `src/Linalg/Ordering/Ordering.cpp:1603` | `ver` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1418` | `if (AllocT(static_cast<size_t>(n), &ver) != XF_OK) {` | 过程内流敏感直溯 |
| 61 | `src/Linalg/Ordering/Ordering.cpp:1623` | `used` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1611` | `if (AllocT(static_cast<size_t>(n), &used) != XF_OK) {` | 过程内流敏感直溯 |
| 62 | `src/Linalg/Ordering/Ordering.cpp:1643` | `amd` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1637` | `XfStatus st = AllocT(static_cast<size_t>(n), &amd);` | 过程内流敏感直溯 |
| 63 | `src/Linalg/Ordering/Ordering.cpp:1653` | `amd` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1637` | `XfStatus st = AllocT(static_cast<size_t>(n), &amd);` | 过程内流敏感直溯 |
| 64 | `src/Linalg/Ordering/Ordering.cpp:1665` | `mark` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1651` | `st = AllocT(static_cast<size_t>(n), &mark);` | 过程内流敏感直溯 |
| 65 | `src/Linalg/Ordering/Ordering.cpp:1668` | `amd` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1637` | `XfStatus st = AllocT(static_cast<size_t>(n), &amd);` | 过程内流敏感直溯 |
| 66 | `src/Linalg/Ordering/Ordering.cpp:1674` | `amd` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1637` | `XfStatus st = AllocT(static_cast<size_t>(n), &amd);` | 过程内流敏感直溯 |
| 67 | `src/Linalg/Ordering/Ordering.cpp:1684` | `amd` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1637` | `XfStatus st = AllocT(static_cast<size_t>(n), &amd);` | 过程内流敏感直溯 |
| 68 | `src/Linalg/Ordering/Ordering.cpp:1685` | `etree` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1672` | `st = AllocT(static_cast<size_t>(n), &etree);` | 过程内流敏感直溯 |
| 69 | `src/Linalg/Ordering/Ordering.cpp:1701` | `nextSib` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1698` | `st = AllocT(static_cast<size_t>(nn), &nextSib);` | 过程内流敏感直溯 |
| 70 | `src/Linalg/Ordering/Ordering.cpp:1702` | `firstKid` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1695` | `st = AllocT(static_cast<size_t>(nn), &firstKid);` | 过程内流敏感直溯 |
| 71 | `src/Linalg/Ordering/Ordering.cpp:1703` | `stack` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1693` | `st = AllocT(static_cast<size_t>(nn), &stack);` | 过程内流敏感直溯 |
| 72 | `src/Linalg/Ordering/Ordering.cpp:1704` | `amd` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1637` | `XfStatus st = AllocT(static_cast<size_t>(n), &amd);` | 过程内流敏感直溯 |
| 73 | `src/Linalg/Ordering/Ordering.cpp:1705` | `etree` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1672` | `st = AllocT(static_cast<size_t>(n), &etree);` | 过程内流敏感直溯 |
| 74 | `src/Linalg/Ordering/Ordering.cpp:1739` | `nextSib` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1698` | `st = AllocT(static_cast<size_t>(nn), &nextSib);` | 过程内流敏感直溯 |
| 75 | `src/Linalg/Ordering/Ordering.cpp:1740` | `firstKid` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1695` | `st = AllocT(static_cast<size_t>(nn), &firstKid);` | 过程内流敏感直溯 |
| 76 | `src/Linalg/Ordering/Ordering.cpp:1741` | `stack` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1693` | `st = AllocT(static_cast<size_t>(nn), &stack);` | 过程内流敏感直溯 |
| 77 | `src/Linalg/Ordering/Ordering.cpp:1742` | `amd` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1637` | `XfStatus st = AllocT(static_cast<size_t>(n), &amd);` | 过程内流敏感直溯 |
| 78 | `src/Linalg/Ordering/Ordering.cpp:1743` | `etree` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1672` | `st = AllocT(static_cast<size_t>(n), &etree);` | 过程内流敏感直溯 |
| 79 | `src/Linalg/Ordering/Ordering.cpp:1766` | `alt` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1760` | `XfStatus st = AllocT(static_cast<size_t>(nn), &alt);` | 过程内流敏感直溯 |
| 80 | `src/Linalg/Ordering/Ordering.cpp:1778` | `alt` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1760` | `XfStatus st = AllocT(static_cast<size_t>(nn), &alt);` | 过程内流敏感直溯 |
| 81 | `src/Linalg/Ordering/Ordering.cpp:1984` | `nat` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:1978` | `if (AllocT(static_cast<size_t>(nn), &nat) != XF_OK) {` | 过程内流敏感直溯 |
| 82 | `src/Linalg/Ordering/Ordering.cpp:2123` | `nrp` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2085` | `if (XfMem_Alloc(static_cast<size_t>(n + 1) * sizeof(int64_t), &p)` | 过程内流敏感直溯 |
| 83 | `src/Linalg/Ordering/Ordering.cpp:2128` | `nrp` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2085` | `if (XfMem_Alloc(static_cast<size_t>(n + 1) * sizeof(int64_t), &p)` | 过程内流敏感直溯 |
| 84 | `src/Linalg/Ordering/Ordering.cpp:2129` | `pc` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2121` | `if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pc)` | 过程内流敏感直溯 |
| 85 | `src/Linalg/Ordering/Ordering.cpp:2141` | `nrp` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2085` | `if (XfMem_Alloc(static_cast<size_t>(n + 1) * sizeof(int64_t), &p)` | 过程内流敏感直溯 |
| 86 | `src/Linalg/Ordering/Ordering.cpp:2141` | `ncol` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2121` | `if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pc)` | 过程内流敏感直溯 |
| 87 | `src/Linalg/Ordering/Ordering.cpp:2141` | `nsrc` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2126` | `if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pv)` | 过程内流敏感直溯 |
| 88 | `src/Linalg/Ordering/Ordering.cpp:2162` | `cur` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:2140` | `if (AllocT(static_cast<size_t>(n + 1), &cur) != XF_OK) {` | 过程内流敏感直溯 |
| 89 | `src/Linalg/Ordering/Ordering.cpp:2200` | `nrp` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2085` | `if (XfMem_Alloc(static_cast<size_t>(n + 1) * sizeof(int64_t), &p)` | 过程内流敏感直溯 |
| 90 | `src/Linalg/Ordering/Ordering.cpp:2201` | `ncol` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2121` | `if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pc)` | 过程内流敏感直溯 |
| 91 | `src/Linalg/Ordering/Ordering.cpp:2202` | `nsrc` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2126` | `if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pv)` | 过程内流敏感直溯 |
| 92 | `src/Linalg/Ordering/Ordering.cpp:2209` | `nrp` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2085` | `if (XfMem_Alloc(static_cast<size_t>(n + 1) * sizeof(int64_t), &p)` | 过程内流敏感直溯 |
| 93 | `src/Linalg/Ordering/Ordering.cpp:2210` | `ncol` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2121` | `if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pc)` | 过程内流敏感直溯 |
| 94 | `src/Linalg/Ordering/Ordering.cpp:2211` | `nsrc` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2126` | `if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pv)` | 过程内流敏感直溯 |
| 95 | `src/Linalg/Ordering/Ordering.cpp:2226` | `tmpVal` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2207` | `if (XfMem_Alloc(static_cast<size_t>(nnz + 1) * static_cast<size_t>(w), &tmpVal)` | 过程内流敏感直溯 |
| 96 | `src/Linalg/Ordering/Ordering.cpp:2227` | `nrp` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2085` | `if (XfMem_Alloc(static_cast<size_t>(n + 1) * sizeof(int64_t), &p)` | 过程内流敏感直溯 |
| 97 | `src/Linalg/Ordering/Ordering.cpp:2228` | `ncol` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2121` | `if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pc)` | 过程内流敏感直溯 |
| 98 | `src/Linalg/Ordering/Ordering.cpp:2229` | `nsrc` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Ordering/Ordering.cpp:2126` | `if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pv)` | 过程内流敏感直溯 |
| 99 | `src/Linalg/Ordering/Ordering.cpp:2362` | `inv` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:2354` | `if (AllocT(static_cast<size_t>(nn), &inv)` | 过程内流敏感直溯 |
| 100 | `src/Linalg/Ordering/Ordering.cpp:2367` | `perm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Ordering/Ordering.cpp:2325` | `if (AllocT(static_cast<size_t>(nn), &perm) != XF_OK) {` | 过程内流敏感直溯 |
| 101 | `src/Linalg/Solve/Solve.cpp:144` | `r->cols` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:166` | `XfStatus st = AllocT(static_cast<size_t>(cap), &nc);` | 字段级溯源（同 TU）；证据行已订正（字段名跨结构体碰撞） |
| 102 | `src/Linalg/Solve/Solve.cpp:145` | `r->vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:170` | `st = AllocT(static_cast<size_t>(cap), &nv);` | 字段级溯源（同 TU）；证据行已订正（字段名跨结构体碰撞） |
| 103 | `src/Linalg/Solve/Solve.cpp:172` | `nc` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:166` | `XfStatus st = AllocT(static_cast<size_t>(cap), &nc);` | 过程内流敏感直溯 |
| 104 | `src/Linalg/Solve/Solve.cpp:180` | `r->cols` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:166` | `XfStatus st = AllocT(static_cast<size_t>(cap), &nc);` | 字段级溯源（同 TU）；证据行已订正（字段名跨结构体碰撞） |
| 105 | `src/Linalg/Solve/Solve.cpp:181` | `r->vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:170` | `st = AllocT(static_cast<size_t>(cap), &nv);` | 字段级溯源（同 TU）；证据行已订正（字段名跨结构体碰撞） |
| 106 | `src/Linalg/Solve/Solve.cpp:309` | `w->mult` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:306` | `st = AllocT(static_cast<size_t>(n), &w->mult);` | 过程内流敏感直溯 |
| 107 | `src/Linalg/Solve/Solve.cpp:310` | `w->cols` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:303` | `st = AllocT(static_cast<size_t>(n), &w->cols);` | 过程内流敏感直溯 |
| 108 | `src/Linalg/Solve/Solve.cpp:311` | `w->rows` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:301` | `XfStatus st = AllocT(static_cast<size_t>(n), &w->rows);` | 过程内流敏感直溯 |
| 109 | `src/Linalg/Solve/Solve.cpp:333` | `w->rows` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:301` | `XfStatus st = AllocT(static_cast<size_t>(n), &w->rows);` | 字段级溯源（同 TU） |
| 110 | `src/Linalg/Solve/Solve.cpp:334` | `w->cols` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:303` | `st = AllocT(static_cast<size_t>(n), &w->cols);` | 字段级溯源（同 TU） |
| 111 | `src/Linalg/Solve/Solve.cpp:337` | `w->mult` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:306` | `st = AllocT(static_cast<size_t>(n), &w->mult);` | 字段级溯源（同 TU） |
| 112 | `src/Linalg/Solve/Solve.cpp:992` | `vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:976` | `XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));` | 过程内流敏感直溯 |
| 113 | `src/Linalg/Solve/Solve.cpp:1027` | `perm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1024` | `XF_PROPAGATE(AllocT(static_cast<size_t>(n), &perm));` | 过程内流敏感直溯 |
| 114 | `src/Linalg/Solve/Solve.cpp:1028` | `vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:976` | `XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));` | 过程内流敏感直溯 |
| 115 | `src/Linalg/Solve/Solve.cpp:1034` | `perm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1024` | `XF_PROPAGATE(AllocT(static_cast<size_t>(n), &perm));` | 过程内流敏感直溯 |
| 116 | `src/Linalg/Solve/Solve.cpp:1035` | `invPerm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1025` | `st = AllocT(static_cast<size_t>(n), &invPerm);` | 过程内流敏感直溯 |
| 117 | `src/Linalg/Solve/Solve.cpp:1036` | `vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:976` | `XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));` | 过程内流敏感直溯 |
| 118 | `src/Linalg/Solve/Solve.cpp:1049` | `perm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1024` | `XF_PROPAGATE(AllocT(static_cast<size_t>(n), &perm));` | 过程内流敏感直溯 |
| 119 | `src/Linalg/Solve/Solve.cpp:1050` | `invPerm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1025` | `st = AllocT(static_cast<size_t>(n), &invPerm);` | 过程内流敏感直溯 |
| 120 | `src/Linalg/Solve/Solve.cpp:1051` | `vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:976` | `XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));` | 过程内流敏感直溯 |
| 121 | `src/Linalg/Solve/Solve.cpp:1065` | `perm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1024` | `XF_PROPAGATE(AllocT(static_cast<size_t>(n), &perm));` | 过程内流敏感直溯 |
| 122 | `src/Linalg/Solve/Solve.cpp:1066` | `invPerm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1025` | `st = AllocT(static_cast<size_t>(n), &invPerm);` | 过程内流敏感直溯 |
| 123 | `src/Linalg/Solve/Solve.cpp:1067` | `vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:976` | `XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));` | 过程内流敏感直溯 |
| 124 | `src/Linalg/Solve/Solve.cpp:1097` | `perm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1024` | `XF_PROPAGATE(AllocT(static_cast<size_t>(n), &perm));` | 过程内流敏感直溯 |
| 125 | `src/Linalg/Solve/Solve.cpp:1098` | `invPerm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1025` | `st = AllocT(static_cast<size_t>(n), &invPerm);` | 过程内流敏感直溯 |
| 126 | `src/Linalg/Solve/Solve.cpp:1099` | `vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:976` | `XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));` | 过程内流敏感直溯 |
| 127 | `src/Linalg/Solve/Solve.cpp:1115` | `perm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1024` | `XF_PROPAGATE(AllocT(static_cast<size_t>(n), &perm));` | 过程内流敏感直溯 |
| 128 | `src/Linalg/Solve/Solve.cpp:1116` | `invPerm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1025` | `st = AllocT(static_cast<size_t>(n), &invPerm);` | 过程内流敏感直溯 |
| 129 | `src/Linalg/Solve/Solve.cpp:1117` | `vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:976` | `XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));` | 过程内流敏感直溯 |
| 130 | `src/Linalg/Solve/Solve.cpp:1136` | `perm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1024` | `XF_PROPAGATE(AllocT(static_cast<size_t>(n), &perm));` | 过程内流敏感直溯 |
| 131 | `src/Linalg/Solve/Solve.cpp:1137` | `invPerm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1025` | `st = AllocT(static_cast<size_t>(n), &invPerm);` | 过程内流敏感直溯 |
| 132 | `src/Linalg/Solve/Solve.cpp:1138` | `vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:976` | `XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));` | 过程内流敏感直溯 |
| 133 | `src/Linalg/Solve/Solve.cpp:1180` | `perm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1024` | `XF_PROPAGATE(AllocT(static_cast<size_t>(n), &perm));` | 过程内流敏感直溯 |
| 134 | `src/Linalg/Solve/Solve.cpp:1181` | `invPerm` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1025` | `st = AllocT(static_cast<size_t>(n), &invPerm);` | 过程内流敏感直溯 |
| 135 | `src/Linalg/Solve/Solve.cpp:1184` | `vals` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:976` | `XF_PROPAGATE(AllocT(static_cast<size_t>(nnz), &vals));` | 过程内流敏感直溯 |
| 136 | `src/Linalg/Solve/Solve.cpp:1241` | `y` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Solve/Solve.cpp:1202` | `XF_PROPAGATE(AllocT(static_cast<size_t>(n), &y));` | 过程内流敏感直溯 |
| 137 | `src/Linalg/Sparse/Csr.cpp:282` | `mi->base` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:295` | `XfStatus st = AllocT(count, &out->colptr);` | 跨层：Mirror::base ← out->colptr（Csr.cpp:299 `out->base = out->colptr;`） |
| 138 | `src/Linalg/Sparse/Csr.cpp:329` | `cursor` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:315` | `st = AllocT(static_cast<size_t>(n + 1), &cursor);` | 过程内流敏感直溯 |
| 139 | `src/Linalg/Sparse/Csr.cpp:454` | `rows[i].buf` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:480` | `if (AllocT(static_cast<size_t>(ncap), &nb) != XF_OK) {` | 字段级溯源（同 TU） |
| 140 | `src/Linalg/Sparse/Csr.cpp:458` | `rows` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1215` | `st = AllocT(static_cast<size_t>(n), &rows);` | 成员字段级溯源（同 TU） |
| 141 | `src/Linalg/Sparse/Csr.cpp:487` | `r->buf` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:480` | `if (AllocT(static_cast<size_t>(ncap), &nb) != XF_OK) {` | 字段级溯源（同 TU） |
| 142 | `src/Linalg/Sparse/Csr.cpp:747` | `v` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:725` | `XfStatus st = AllocT(static_cast<size_t>(n + 1) * 3u, &v);` | 过程内流敏感直溯 |
| 143 | `src/Linalg/Sparse/Csr.cpp:864` | `v` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:725` | `XfStatus st = AllocT(static_cast<size_t>(n + 1) * 3u, &v);` | 过程内流敏感直溯 |
| 144 | `src/Linalg/Sparse/Csr.cpp:1106` | `invp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1100` | `XfStatus st = AllocT(static_cast<size_t>(n), &invp);` | 过程内流敏感直溯 |
| 145 | `src/Linalg/Sparse/Csr.cpp:1116` | `invp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1100` | `XfStatus st = AllocT(static_cast<size_t>(n), &invp);` | 过程内流敏感直溯 |
| 146 | `src/Linalg/Sparse/Csr.cpp:1148` | `cur` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1145` | `st = AllocT(static_cast<size_t>(n + 1), &cur);` | 过程内流敏感直溯 |
| 147 | `src/Linalg/Sparse/Csr.cpp:1149` | `ncol` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1143` | `st = AllocT(static_cast<size_t>(tnnz + 1), &ncol);` | 过程内流敏感直溯 |
| 148 | `src/Linalg/Sparse/Csr.cpp:1150` | `nrp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1114` | `st = AllocT(static_cast<size_t>(n + 1), &nrp);` | 过程内流敏感直溯 |
| 149 | `src/Linalg/Sparse/Csr.cpp:1151` | `invp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1100` | `XfStatus st = AllocT(static_cast<size_t>(n), &invp);` | 过程内流敏感直溯 |
| 150 | `src/Linalg/Sparse/Csr.cpp:1169` | `cur` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1145` | `st = AllocT(static_cast<size_t>(n + 1), &cur);` | 过程内流敏感直溯 |
| 151 | `src/Linalg/Sparse/Csr.cpp:1208` | `ncol` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1143` | `st = AllocT(static_cast<size_t>(tnnz + 1), &ncol);` | 过程内流敏感直溯 |
| 152 | `src/Linalg/Sparse/Csr.cpp:1209` | `nrp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1114` | `st = AllocT(static_cast<size_t>(n + 1), &nrp);` | 过程内流敏感直溯 |
| 153 | `src/Linalg/Sparse/Csr.cpp:1210` | `invp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1100` | `XfStatus st = AllocT(static_cast<size_t>(n), &invp);` | 过程内流敏感直溯 |
| 154 | `src/Linalg/Sparse/Csr.cpp:1264` | `cnt` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1206` | `st = AllocT(static_cast<size_t>(n), &cnt);` | 过程内流敏感直溯 |
| 155 | `src/Linalg/Sparse/Csr.cpp:1265` | `ncol` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1143` | `st = AllocT(static_cast<size_t>(tnnz + 1), &ncol);` | 过程内流敏感直溯 |
| 156 | `src/Linalg/Sparse/Csr.cpp:1266` | `nrp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1114` | `st = AllocT(static_cast<size_t>(n + 1), &nrp);` | 过程内流敏感直溯 |
| 157 | `src/Linalg/Sparse/Csr.cpp:1267` | `invp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1100` | `XfStatus st = AllocT(static_cast<size_t>(n), &invp);` | 过程内流敏感直溯 |
| 158 | `src/Linalg/Sparse/Csr.cpp:1277` | `ncol` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1143` | `st = AllocT(static_cast<size_t>(tnnz + 1), &ncol);` | 过程内流敏感直溯 |
| 159 | `src/Linalg/Sparse/Csr.cpp:1278` | `nrp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1114` | `st = AllocT(static_cast<size_t>(n + 1), &nrp);` | 过程内流敏感直溯 |
| 160 | `src/Linalg/Sparse/Csr.cpp:1280` | `cnt` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1206` | `st = AllocT(static_cast<size_t>(n), &cnt);` | 过程内流敏感直溯 |
| 161 | `src/Linalg/Sparse/Csr.cpp:1281` | `invp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1100` | `XfStatus st = AllocT(static_cast<size_t>(n), &invp);` | 过程内流敏感直溯 |
| 162 | `src/Linalg/Sparse/Csr.cpp:1291` | `cnt` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1206` | `st = AllocT(static_cast<size_t>(n), &cnt);` | 过程内流敏感直溯 |
| 163 | `src/Linalg/Sparse/Csr.cpp:1292` | `invp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1100` | `XfStatus st = AllocT(static_cast<size_t>(n), &invp);` | 过程内流敏感直溯 |
| 164 | `src/Linalg/Sparse/Csr.cpp:1326` | `cnt` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1206` | `st = AllocT(static_cast<size_t>(n), &cnt);` | 过程内流敏感直溯 |
| 165 | `src/Linalg/Sparse/Csr.cpp:1327` | `parent` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1288` | `st = AllocT(static_cast<size_t>(n) * 2u, &parent);` | 过程内流敏感直溯 |
| 166 | `src/Linalg/Sparse/Csr.cpp:1328` | `invp` | S2 `AllocT` 类 | `AllocT` | `src/Linalg/Sparse/Csr.cpp:1100` | `XfStatus st = AllocT(static_cast<size_t>(n), &invp);` | 过程内流敏感直溯 |
| 167 | `src/Linalg/Sparse/Csr.cpp:1399` | `m` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Sparse/Csr.cpp:1375` | `XF_PROPAGATE(XfMem_Alloc(sizeof(MatImpl), &slotRaw));` | 过程内流敏感直溯 |
| 168 | `src/Linalg/Sparse/Csr.cpp:1423` | `m` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Sparse/Csr.cpp:1375` | `XF_PROPAGATE(XfMem_Alloc(sizeof(MatImpl), &slotRaw));` | 过程内流敏感直溯 |
| 169 | `src/Linalg/Sparse/Csr.cpp:1526` | `m` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Linalg/Sparse/Csr.cpp:1375` | `XF_PROPAGATE(XfMem_Alloc(sizeof(MatImpl), &slotRaw));` | 成员字段级溯源（同 TU） |
| 170 | `src/Core/Service/Thread.cpp:139` | `raw` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Core/Service/Thread.cpp:126` | `XF_PROPAGATE(XfMem_Alloc(sizeof(XfThread), &raw));` | 过程内流敏感直溯 |
| 171 | `src/Core/Service/Thread.cpp:156` | `thread` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Core/Service/Thread.cpp:126` | `XF_PROPAGATE(XfMem_Alloc(sizeof(XfThread), &raw));` | 跨层：XfThread_Join 的形参 ← XfThread_Spawn 的 raw（放置 new，同址） |
| 172 | `src/Core/Service/Thread.cpp:235` | `pool` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `src/Core/Service/Thread.cpp:208` | `XF_PROPAGATE(XfMem_Alloc(sizeof(XfPool), &raw));` | 跨层：XfPool_Destroy 的形参 ← XfPool_Create 的 raw（放置 new，同址） |
| 173 | `tests/Unit/TestCore.cpp:245` | `p` | S1 `XfMem_Alloc` 直分配 | `XfMem_Alloc` | `tests/Unit/TestCore.cpp:247` | `XF_ASSERT_OK(XfMem_Alloc(0, &p));` | 过程内流敏感直溯 |

---

## 2. 闭合账（五类之和 == 173）

### 2.1 按来源类

| 来源类 | 处数 | 占比 | 含义 |
|---|---|---|---|
| **S1 `XfMem_Alloc` 直分配** | **24** | 13.9% | 直接由 `XfMem_Alloc(size, &V)` 产生 |
| **S2 `AllocT` 类（类型化薄壳）** | **149** | 86.1% | 经 `AllocT<T>`（143）/ `Heap::Alloc<T>`（5）/ `ArenaCallocT` 同壳（1）产生 —— **全部最终走 `HostAlloc`** |
| **S3 `XfArena_Alloc` 类（arena 载荷）** | **0** | 0% | **173 处中没有一处释放 arena 载荷** |
| **S4 跨层传参（来源在本 TU 内不可解析）** | **0** | 0% | 3 处跨层传入已定源（`Csr.cpp:282` / `Thread.cpp:156` / `Thread.cpp:235`） |
| **S5 无法判定** | **0** | 0% | 残差为 0 |
| **合计** | **173** | 100% | ✅ **闭合** |

### 2.2 按文件 × 来源类

| 文件 | 调用表达式数 | S1 `XfMem_Alloc` 直分配 | S2 `AllocT` 类 | S3 arena | S4 跨层 | S5 无法判定 |
|---|---|---|---|---|---|---|
| `src/Core/Service/Thread.cpp` | 3 | 3 | 0 | 0 | 0 | 0 |
| `src/Linalg/Ordering/Ordering.cpp` | 100 | 17 | 83 | 0 | 0 | 0 |
| `src/Linalg/Solve/Solve.cpp` | 36 | 0 | 36 | 0 | 0 | 0 |
| `src/Linalg/Sparse/Csr.cpp` | 33 | 3 | 30 | 0 | 0 | 0 |
| `tests/Unit/TestCore.cpp` | 1 | 1 | 0 | 0 | 0 | 0 |
| **合计** | **173** | **24** | **149** | **0** | **0** | **0** |

### 2.3 「无法判定」处数 = **0**，及其原因

- **S4（跨层传参）= 0**：本项最初把 **3 处**判为跨层且来源不可见，逐条阅读后**全部定源**：

| 位置 | 实参 | 跨层形态 | 定源证据（逐字） |
|---|---|---|---|
| `src/Linalg/Sparse/Csr.cpp:282` | `mi->base` | `Mirror` 结构体字段 | `Csr.cpp:295` `XfStatus st = AllocT(count, &out->colptr);` ＋ `Csr.cpp:299` `out->base = out->colptr;` ⇒ 同一块首 |
| `src/Core/Service/Thread.cpp:156` | `thread` | `XfThread_Join` 形参 | `Thread.cpp:126` `XF_PROPAGATE(XfMem_Alloc(sizeof(XfThread), &raw));` ＋ `Thread.cpp:128` `XfThread* t = new (raw) XfThread();`（放置 new，同址） |
| `src/Core/Service/Thread.cpp:235` | `pool` | `XfPool_Destroy` 形参 | `Thread.cpp:208` `XF_PROPAGATE(XfMem_Alloc(sizeof(XfPool), &raw));` ＋ `Thread.cpp:209` `XfPool* p = new (raw) XfPool();`（放置 new，同址） |

- **S5（无法判定）= 0**：脚本的残差桶为空 ⇒ **没有一处需要「靠猜」**。
- ⇒ **不存在「跨层传参丢失来源 ⇒ 前缀读越界」的情形**（173/173 的来源均可定）。

### 2.4 关键交叉核对：**0 处释放 arena 载荷**

arena 载荷由 `ArenaTryAlloc` 在块内切分（`Mem.cpp:332-347`），**不是** `HostAlloc` 返回值。仓内 arena 分配点全集与 173 处释放实参的交集：

```bash
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && \
  echo 'arena 分配点出参：' && grep -rnoE 'XfArena_(Alloc|Calloc)\([^;]*&[A-Za-z_][A-Za-z0-9_]*' src/ tests/ --include=*.cpp \
    | sed 's/.*&//' | sort -u | tr '\n' ' ' && echo && \
  echo 'ArenaCallocT 出参：' && grep -rnoE 'ArenaCallocT\([^;]*&[A-Za-z_][A-Za-z0-9_]*' src/ --include=*.cpp \
    | sed 's/.*&//' | sort -u | tr '\n' ' ' && echo && \
  echo '173 处释放实参（唯一集）：' && grep -rhoE 'XfMem_Free\([^)]*\)' src/ tests/ --include=*.cpp \
    | sed 's/XfMem_Free(//; s/)//' | sed 's/ //g' | sort -u | tr '\n' ' '"
```

- arena 出参名（`a ci impl next ow p ph probe q qRaw rRaw raw rawFac rawHandle rawPiv rawWork rp sraw traw vRaw vp wRaw` + `invPerm perm`）
  与释放实参名（`nrp vals perm ncol invp amd invPerm sep queue cursor nsrc cnt ver tmp seen pool_ order mark m etree cur …`）
  **存在同名**（`perm` / `invPerm` / `p` / `raw` / `v` / `buf`）⇒ **不能靠名字判定**。
- ⇒ 本项**逐处按作用域**判定（§1 表逐行给出证据行），结论：
  - `Solve.cpp` 的 8 处 `perm` + 7 处 `invPerm`（`Solve.cpp:1027/1034/1035/1049/1050/1065/1066/1097/1098/1115/1116/1136/1137/1180/1181`）
    ⇒ 指向 `Solve.cpp:1024/1025` 的**局部堆** `AllocT` 变量，**不是** `Solve.cpp:599/603` 的 arena 字段 `f->perm` / `f->invPerm`（那两个从不被 `XfMem_Free` 释放）。
  - `Ordering.cpp:2367` 的 `perm` ⇒ 指向 `Ordering.cpp:2325` 的**局部堆** `AllocT`，**不是** `Ordering.cpp:1926` 的 arena 变量 `perm`。
  - ⇒ **S3 = 0**（逐处口径，非名字口径）。

### 2.5 关键交叉核对：**0 处释放「块内偏移指针」**

仓内确有 arena 块内偏移指针（`Csr.cpp:300-301`：`out->rs = out->colptr + n + 1;` / `out->vs = out->rs + nnz + 1;`）——
若把它们交给 `XfMem_Free`，前缀读会落到块内任意字节。
⇒ 但它们**从不被释放**：§1 的 173 处实参唯一集里**没有** `mi->rs` / `mi->vs`（只有 `mi->base` = 块首）。

### 2.6 配对关系的真实口径：**173 处释放只依赖 71 个分配点**

「173 释放 vs 16 分配 + 59 `AllocT` + 82 arena」看似失衡，是因为**分子分母不同口径**。
把 173 处释放按其**证据分配点**归并（§1 表「证据位置」列去重）：

| 薄壳 | 不同分配点数 | 支撑的释放点数 |
|---|---|---|
| `AllocT` | **60** | 144 |
| `XfMem_Alloc` | **9** | 24 |
| `Heap::Alloc`（`Ordering.cpp:521-530`） | **2** | 5 |
| **合计** | **71** | **173** |

释放次数最多的分配点（前 8）：`Solve.cpp:976`（9 次）/ `Solve.cpp:1024`（8）/ `Csr.cpp:1100`（8）/ `Ordering.cpp:1637`（7）/ `Solve.cpp:1025`（7）/ `Ordering.cpp:1051`（6）/ `Ordering.cpp:2085`（6）/ `Ordering.cpp:2121`（5）。

⇒ **配对成立**（71 个分配点 ↔ 173 次释放，全部落在 `HostAlloc` 返回的块首上）。
⇒ 「配对失衡」是**计数口径的假象**，不是释放来源不可控的证据。

> 复算：`python3 /mnt/c/Users/徐成/AppData/Local/Temp/xf_distinct.py`（对本件 §1 表的「证据位置」列去重计数）。

---

## 3. 方案 A 判定（`XfMem_Free` 加尺寸参数 ⇒ 173 处全改）

### 3.1 改动面

| 面 | 数量 | 复算命令 |
|---|---|---|
| 公共头 | **1**（`include/XF/Core/Mem.h:109` `void XfMem_Free(void* p);`） | `grep -rl 'XfMem_Free' include/` |
| ABI 快照行 | **1**（`docs/ABI/XF_0.2.0-abi.txt:89`） | `grep -n 'XfMem_Free' docs/ABI/XF_0.2.0-abi.txt` |
| 调用点 | **173**（全在仓内实现侧） | §0.1 命令 |

### 3.2 尺寸可获得性（**逐处**判定，实测）

| 类别 | 处数 | 迁移动作 |
|---|---|---|
| **本函数局部量**（尺寸在释放点可就地取得） | **147** | 传表达式即可；**但须逐处确认释放的是「旧缓冲」还是「新缓冲」**（§3.3） |
| **成员/字段表达式**（`g->off`、`r->cols`、`w->rows`、`mi->base`、`rows[i].buf`、`r->buf` …） | **15** | **须在持有者结构体新增尺寸字段** |
| **非局部量**（类成员 `keys_/ids_/start_/len_/pool_`；跨函数形参 `thread`/`pool`/`rows`） | **11** | **须在持有者结构体新增尺寸字段** |
| **合计** | **173** | |

- ⇒ **26 处**（15 + 11）需要新增尺寸字段。
- ⇒ 这 26 处的持有者结构体**全部是 TU 私有**：`Heap`（`Ordering.cpp:451`）、`Adj`（`Ordering.cpp:1226`）、`SymGraph`、`Mirror`（`Csr.cpp:272`）、`FillRow`（`Csr.cpp:441`）、`RowBuf`（`Solve.cpp:126`）、`Work`、`XfThread`（`Thread.cpp:109`）、`XfPool`（`Thread.cpp:114`）。
  **`XfThread` / `XfPool` 在公共头是不完整类型**（`include/XF/Core/Thread.h:53` `typedef struct XfThread XfThread;` / `:113` `typedef struct XfPool XfPool;`）
  ⇒ ⇒ **新增尺寸字段不产生额外公共 ABI 漂移**（公共面漂移仍只有 `XfMem_Free` 签名那 1 行）。

### 3.3 「陈旧尺寸」陷阱：**当前代码不触发**（与既有证据件表述不符）

`docs/DEFECTS/evidence/mem_live_bytes_proposal.md` §4.2 第 1 条称 realloc 型释放点「现存变量已被覆盖 ⇒ 必须另存旧尺寸，否则静默失真」。
**本项逐行核对后认为该表述与当前代码不符**：4 处 realloc 型释放点的**尺寸变量都是在释放点之后才写入** ⇒ 释放点上旧尺寸**仍然完好**。

| 释放点 | 尺寸变量 | 写入点 | 顺序 |
|---|---|---|---|
| `Ordering.cpp:1349` `XfMem_Free(pool_);` | `cap_` | `Ordering.cpp:1352` `cap_ = live + 1;` | **释放之后** ✅ |
| `Ordering.cpp:1370` `XfMem_Free(pool_);` | `cap_` | `Ordering.cpp:1373` `cap_ = ncap;` | **释放之后** ✅ |
| `Csr.cpp:487` `XfMem_Free(r->buf);` | `r->cap` | `Csr.cpp:490` `r->cap = ncap;` | **释放之后** ✅ |
| `Solve.cpp:180` `XfMem_Free(r->cols);` | `r->cap` | `Solve.cpp:185` `r->cap = cap;` | **释放之后** ✅ |

⇒ 结论：这是**潜在脆弱点**（一次语句重排即静默失真 ⇒ 建议实施时补断言），**不是当前缺陷**。

### 3.4 方案 A 小结

- **可落地**，但代价 = 公共头破坏（1 个头 + ABI 1 行，需重基线）+ 173 处改签名 + 26 处新增尺寸字段 + 释放路径多 1 次原子减（含下溢校验）。
- **不需要**改变所有权模型、引入句柄类型或重构分配器架构。

---

## 4. 方案 B 判定（分配时写尺寸前缀 ⇒ ABI 零漂移）

### 4.1 逐类说明「会读到非前缀内存」的类别与处数

| 来源类 | 处数 | 在方案 B 下**是否会**读到非前缀内存 | 依据 |
|---|---|---|---|
| **S1 `XfMem_Alloc` 直分配** | **24** | ❌ **不会** | 全部经 `XfMem_Alloc` → `HostAlloc`（`Mem.cpp:113-122`）⇒ 前缀写在 `HostAlloc`/`HostFree` 层即全覆盖 |
| **S2 `AllocT` 类** | **149** | ❌ **不会** | `AllocT` / `Heap::Alloc` **是 `XfMem_Alloc` 的薄壳**（`Ordering.cpp:262` / `Solve.cpp:93` / `Csr.cpp:75` / `Ordering.cpp:525` 逐字为 `XfMem_Alloc(count * sizeof(T), &p)`）⇒ **同样必走 `HostAlloc`** ⇒ 同样带前缀 |
| **S3 arena 载荷** | **0** | —（该类**空集**） | 173 处**没有一处**释放 arena 载荷 ⇒ 不存在「读到块内随机字节」的路径 |
| **S4 跨层传参** | **0** | —（该类**空集**） | 3 处跨层传入已定源为 `HostAlloc` 块首（§2.3） |
| **S5 无法判定** | **0** | —（该类**空集**） | — |
| **块内偏移指针**（非来源类，独立风险面） | **0** | ❌ **不会** | `Mirror::rs/vs`（`Csr.cpp:300-301`）从不被 `XfMem_Free` 释放（§2.5） |
| **合计会读到非前缀内存的** | **0** | — | ✅ |

### 4.2 方案 B 成立的两个前提（不是 173 处的问题，是实现层的问题）

1. **前缀必须写在 `HostAlloc`/`HostFree` 层**（或等价地，覆盖 XF 的**全部**堆分配路径）。
   - 若只写在 `XfMem_Alloc`/`XfMem_Free` 层：arena 块走 `HostFree` 旁路（`Mem.cpp:422/425`）⇒ arena 块字节**仍不减**（proposal 的 N2 **不解**）。
   - 若写在 `HostAlloc`/`HostFree` 层：arena 块也带前缀 ⇒ N2 **顺带可解**（但 arena **载荷**仍不可单独计量 ⇒ N3 仍需另设按块计量）。
2. **宿主注入分配器路径**（`XfMem_SetHost`，`Mem.h:93`）下，前缀的可用性取决于宿主契约 ⇒ 属 `XfMemHost` 契约问题（proposal 的 R-4），**不属 173 处之列**。

### 4.3 方案 B 小结

- 对 173 处调用点**一处不改**、**公共面零改动 ⇒ ABI 零漂移**。
- 前缀读越界的**唯一可能来源（arena 载荷 / 块内偏移指针 / 来源不可解析者）在 173 处中实测均为 0 处**。
- 代价：+64 B/分配（proposal §2.2 的上界 7.77 MiB / RSS 11.79% 仍成立，未在本项复算）。

---

## 5. 总判定

### 5.1 对「带尺寸释放能否在不做结构性改造的前提下安全落地」的回答：**能**

**依据（一句话）**：173/173 的被释放指针**无一例外**是 XF 自身 `HostAlloc` 返回的**块首指针** —— 既无 arena 载荷（0 处）、也无块内偏移指针（0 处）、也无来源不可解析者（0 处）⇒ 无需改变所有权模型、引入句柄类型或重构分配器架构。

| 方案 | 能否安全落地 | 需要的改造 | 公共面 / ABI |
|---|---|---|---|
| **A · 带尺寸释放** | **能** | 173 处改签名 + **26 处**新增尺寸字段（持有者结构体**全部 TU 私有** ⇒ 无额外公共漂移） | **破坏性**：1 个公共头 + ABI 1 行 ⇒ 需重基线 |
| **B · 尺寸前缀** | **能**（且成本更低） | 仅实现层：前缀写在 `HostAlloc`/`HostFree` 层 + 宿主注入契约约定 | **零** ⇒ **ABI 零漂移** |

### 5.2 ⚠ 前提订正（请负责人据此复核裁定 214 的否决理由）

裁定 214 否决方案 B 的推理链是：
> 173 处释放 vs 16 处 `XfMem_Alloc` + 约 60 处 `AllocT` + 约 80 处 arena ⇒ **配对严重失衡**
> ⇒ 若大多数被释放的指针来自 `AllocT`/`XfArena_Alloc`/跨层传参 ⇒ **前缀读会读到非前缀内存** ⇒ 越界读 ⇒ UB。

**本项实测：该推理链的两处前提均不成立。**

| 前提 | 实测 | 证伪依据 |
|---|---|---|
| 「`AllocT` 是独立分配器，其内存不带前缀」 | ❌ **不成立** | `AllocT` 是 `XfMem_Alloc` 的**类型化薄壳**（`Ordering.cpp:262` / `Solve.cpp:93` / `Csr.cpp:75` / `Ordering.cpp:525`）⇒ 其内存**必带**前缀（前提缀写在 `HostAlloc` 层）。**149/173** 属此类 |
| 「arena 分配的内存会被 `XfMem_Free` 释放 ⇒ 读到块内随机字节」 | ❌ **不成立** | arena 载荷**从不被** `XfMem_Free` 释放（arena 只支持整体释放，`Mem.h:24-27`）⇒ **0/173** |
| 「跨层传参 ⇒ 来源丢失 ⇒ 读非前缀内存」 | ❌ **不成立** | 3 处跨层传入全部定源为 `HostAlloc` 块首 ⇒ **0/173** |

⇒ **「配对失衡」是计数口径造成的假象**：分子 173 是**释放点数**，分母 16 / 59 / 82 是**分配类别数**，两者不同口径；
而 173 处释放实际只依赖 **71 个不同的分配点**（§2.6）⇒ ⇒ **配对成立**，**不是安全性问题**。
⇒ 若负责人复核接受此订正，**方案 B 的否决理由不再成立**。

### 5.3 本项不主张的内容（留给负责人裁定）

- 本项**不**主张实施任何改动；方案取舍、契约文本、ABI 重基线与否，**决策权在负责人**。
- 本项**不**主张 arena 侧（N2/N3）已解决 —— 本项只解决「173 处堆侧释放的前缀安全性」这一个问题。
- 本项**不**复算 proposal §2.2 的 64 B 前缀开销上界（7.77 MiB / 11.79%），该数字沿用 proposal 的推算，**未实测**。

---

## 6. 复算命令（负责人可独立复算）

```bash
# ── 前置 ─────────────────────────────────────────────────────────────
# Windows 侧 python/python3 是 Store 占位程序 ⇒ 一律走 WSL：
wsl -e bash -lc "cd /mnt/e/MiniMax/XF && <cmd>"

# ── §0.1 调用点总数（⇒ 173）────────────────────────────────────────
grep -rn 'XfMem_Free(' src tests tools --include=*.cpp \
  | grep -v '^\S*:[0-9]*: *//' | grep -v 'Mem.cpp:229' | grep -o 'XfMem_Free(' | wc -l

# 按文件（⇒ 100/36/33/3/1 = 173）
grep -rn 'XfMem_Free(' src tests tools --include=*.cpp \
  | grep -v '^\S*:[0-9]*: *//' | grep -v 'Mem.cpp:229' | cut -d: -f1 | sort | uniq -c | sort -rn

# tools/ 与 include/ 的零调用点核对
grep -rn 'XfMem_Free' tools/ | wc -l            # ⇒ 0
grep -rn 'XfMem_Free' include/                   # ⇒ 仅声明 Mem.h:109 + 散文 :34/:44/:121

# ── §0.4 阳性对照（⇒ SELFTEST_RESULT=PASS）──────────────────────────
python3 /mnt/c/Users/徐成/AppData/Local/Temp/xf_census4.py --selftest

# ── §2 闭合账（⇒ TOTAL=173；heap 170 / XfMem_Alloc 2 / AllocT 1）─────
python3 /mnt/c/Users/徐成/AppData/Local/Temp/xf_census4.py

# ── §2.4 arena 交叉核对（⇒ 173 处中 0 处 arena 载荷）─────────────────
grep -rnoE 'XfArena_(Alloc|Calloc)\([^;]*&[A-Za-z_][A-Za-z0-9_]*' src/ tests/ --include=*.cpp \
  | sed 's/.*&//' | sort -u | tr '\n' ' '; echo
grep -rnoE 'ArenaCallocT\([^;]*&[A-Za-z_][A-Za-z0-9_]*' src/ --include=*.cpp \
  | sed 's/.*&//' | sort -u | tr '\n' ' '; echo
grep -rhoE 'XfMem_Free\([^)]*\)' src/ tests/ --include=*.cpp \
  | sed 's/XfMem_Free(//; s/)//' | sed 's/ //g' | sort -u | tr '\n' ' '; echo

# ── §3.2 尺寸可获得性（⇒ 147 / 15 / 11）────────────────────────────
python3 /mnt/c/Users/徐成/AppData/Local/Temp/xf_schemeA.py

# ── §3.3 陈旧尺寸顺序核对（逐条打印释放点与其后的尺寸写入点）────────
sed -n '1349p;1352p;1370p;1373p' src/Linalg/Ordering/Ordering.cpp
sed -n '487p;490p'   src/Linalg/Sparse/Csr.cpp
sed -n '180p;185p'   src/Linalg/Solve/Solve.cpp

# ── §5.2 薄壳同源证据（⇒ 逐字都是 XfMem_Alloc）─────────────────────
sed -n '259,268p' src/Linalg/Ordering/Ordering.cpp
sed -n '521,530p' src/Linalg/Ordering/Ordering.cpp
sed -n '90,99p'   src/Linalg/Solve/Solve.cpp
sed -n '72,81p'   src/Linalg/Sparse/Csr.cpp

# ── §7 零实施自证 ────────────────────────────────────────────────────
git diff --quiet HEAD -- include/ src/ ; echo "diff_rc=$?"      # ⇒ diff_rc=0
git status --porcelain -- docs/DEFECTS/evidence/mem_free_pairing_census.md
```

---

## 7. 零实施声明（可验证）

> ⚠ **本仓为多组员并发工作树** ⇒ `git status` **整体**不是本项的判据
> （他人正在改 `tools/`、`docs/BACKLOG/queue.json`、`txt/XF/**` 等）
> ⇒ **判据是「本项写面 scoped」+「本项只读面零改动」**。

```
$ git diff --quiet HEAD -- include/ src/ ; echo "diff_rc=$?"
diff_rc=0                      ← include/ 与 src/ 零差异（退出码 0 = 无差异）

$ git status --porcelain -- include/ src/ tests/
（空 —— 公共头 / 实现 / 测试 全部零改动）

$ git status --porcelain -- docs/DEFECTS/evidence/mem_free_pairing_census.md
?? docs/DEFECTS/evidence/mem_free_pairing_census.md   ← 本项唯一新增文件
```

⇒ `include/XF/Core/Mem.h`、`src/Core/Service/Mem.cpp` 及 `include/**`、`src/**` **全部零改动**。
⇒ 探针/脚本全部落在 `%TEMP%`（`C:\\Users\\徐成\\AppData\\Local\\Temp\\`），**不进仓、不进 `build/dev`**。

---

## 8. 未覆盖 / 无法确定（显式列出）

1. **未做运行时验证**：本项是**静态数据流**取证。「173/173 均块首指针」这一性质**未**用插桩或 ASan 复核；前缀读 `p[-64..-1]` 是否被 ASan 认作合法**未测**（承 `mem_live_bytes_proposal.md` §8 第 6 项）。
2. **宿主注入分配器路径未实测**：仓内**没有**宿主分配器实现可供测试 ⇒ `XfMem_SetHost` 注入后前缀是否仍可用**无法确定**（不属 173 处之列，但影响方案 B 的落地条件）。
3. **3 处跨层传参是人工核定的**（`Csr.cpp:282` / `Thread.cpp:156` / `Thread.cpp:235`）：脚本无法自动跨函数/跨结构体解析 ⇒ 这 3 条附了逐字证据，仍**建议负责人独立复核这 3 条**。
4. **26 处「须新增尺寸字段」的分类**基于「实参是否为成员/字段表达式、或非本函数局部量」这一判据；若实施时改用「释放时传尺寸的句柄」等其它形态，该分类**需重算**。
5. **`arena` 载荷的块内精确字节分布仍不可得**（承 proposal §8 第 1 项）—— 与本项结论无关，但与「真·存活字节」的完整性有关。
6. **并发下的计数精度未量化**（proposal §8 第 5 项）—— 本项只判来源，不涉计数。
7. **`mem_live_bytes_proposal.md` §2.2 的 64 B 前缀开销上界（7.77 MiB / RSS 11.79%）本项未复算**，沿用其推算，**未实测**。
8. **`tools/` 与 `include/` 无调用点**已核对，但**未**逐一核对 `docs/`、`txt/` 下的示例代码是否含可编译的 `XfMem_Free` 调用（按本仓纪律，示例代码不入构建）。

---

## 9. 附录：普查量具（脚本全文，随本件留档）

> 本项的写面**只有本文件**（不新增脚本文件进仓）⇒ 量具全文附于此，便于独立复核。
> 落地位置：`%TEMP%\\xf_census4.py`（`C:\\Users\\徐成\\AppData\\Local\\Temp\\`）。
> 运行：① `python3 xf_census4.py --selftest`（阳性对照）② `python3 xf_census4.py`（输出 §1 的 173 行表）。

```python
#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Census v4 (final) —— XF 堆侧 XfMem_Free 调用点来源普查。

- 只读取证：不写仓内任何文件。
- 阳性对照：--selftest 在 %TEMP% 的合成副本上验证分类器能判出 arena / 跨层 / 无法判定。
"""
import re, os, sys, json, collections

ROOT = "/mnt/e/MiniMax/XF"
FILES = [
    "src/Linalg/Ordering/Ordering.cpp",
    "src/Linalg/Solve/Solve.cpp",
    "src/Linalg/Sparse/Csr.cpp",
    "src/Core/Service/Thread.cpp",
    "tests/Unit/TestCore.cpp",
]
HELPERS = {
    'XfMem_Alloc': 'heap', 'AllocT': 'heap', 'Alloc': 'heap',
    'XfArena_Alloc': 'arena', 'XfArena_Calloc': 'arena', 'ArenaCallocT': 'arena',
}
HELPER_RX = re.compile(r'\b(XfArena_Calloc|ArenaCallocT|XfMem_Alloc|XfArena_Alloc|AllocT|Alloc)\s*(?:<[^>]*>)?\s*\(')
IDENT = r'[A-Za-z_][A-Za-z0-9_]*'

# ── 跨函数（同一 TU 内）人工核定的溯源：形参入口处的来源不在「本函数内」可见 ──
#   键 = (相对路径, 行号, 实参表达式)；值 = (归属类, 证据行, 证据文本, 薄壳名, 可见性说明)
CROSS_FN = {
    ('src/Linalg/Sparse/Csr.cpp', 282, 'mi->base'):
        ('AllocT', 295, 'XfStatus st = AllocT(count, &out->colptr);', 'AllocT',
         '跨层：Mirror::base ← out->colptr（Csr.cpp:299 `out->base = out->colptr;`）'),
    ('src/Core/Service/Thread.cpp', 156, 'thread'):
        ('XfMem_Alloc', 126, 'XF_PROPAGATE(XfMem_Alloc(sizeof(XfThread), &raw));', 'XfMem_Alloc',
         '跨层：XfThread_Join 的形参 ← XfThread_Spawn 的 raw（放置 new，同址）'),
    ('src/Core/Service/Thread.cpp', 235, 'pool'):
        ('XfMem_Alloc', 208, 'XF_PROPAGATE(XfMem_Alloc(sizeof(XfPool), &raw));', 'XfMem_Alloc',
         '跨层：XfPool_Destroy 的形参 ← XfPool_Create 的 raw（放置 new，同址）'),
}

# ── 证据行订正：字段名跨结构体碰撞（RowBuf::cols/vals vs Work::cols、局部 vals）──
#   类别判定不变（均为 heap/AllocT），仅把证据行改到 RowBuf 自己的分配点。
EVIDENCE_FIX = {
    ('src/Linalg/Solve/Solve.cpp', 144, 'r->cols'): (166, 'XfStatus st = AllocT(static_cast<size_t>(cap), &nc);'),
    ('src/Linalg/Solve/Solve.cpp', 180, 'r->cols'): (166, 'XfStatus st = AllocT(static_cast<size_t>(cap), &nc);'),
    ('src/Linalg/Solve/Solve.cpp', 145, 'r->vals'): (170, 'st = AllocT(static_cast<size_t>(cap), &nv);'),
    ('src/Linalg/Solve/Solve.cpp', 181, 'r->vals'): (170, 'st = AllocT(static_cast<size_t>(cap), &nv);'),
}

def strip_comments(src):
    out = []; i = 0; n = len(src); state = 0
    while i < n:
        c = src[i]; nxt = src[i+1] if i+1 < n else ''
        if state == 0:
            if c == '/' and nxt == '/': state = 1; out.append('  '); i += 2; continue
            if c == '/' and nxt == '*': state = 2; out.append('  '); i += 2; continue
            if c == '"': state = 3; out.append(c); i += 1; continue
            if c == "'": state = 4; out.append(c); i += 1; continue
            out.append(c); i += 1; continue
        if state == 1:
            out.append('\n' if c == '\n' else ' ')
            if c == '\n': state = 0
            i += 1; continue
        if state == 2:
            if c == '*' and nxt == '/': state = 0; out.append('  '); i += 2; continue
            out.append('\n' if c == '\n' else ' '); i += 1; continue
        q = '"' if state == 3 else "'"
        if state in (3, 4):
            if c == '\\': out.append('  '); i += 2; continue
            if c == q: state = 0; out.append(c); i += 1; continue
            out.append('\n' if c == '\n' else ' '); i += 1; continue
    return ''.join(out)

def line_of(t, o): return t.count('\n', 0, o) + 1

def match_brace(t, o):
    d = 0
    for j in range(o, len(t)):
        if t[j] == '{': d += 1
        elif t[j] == '}':
            d -= 1
            if d == 0: return j
    return -1

def find_functions(txt):
    res = []
    for m in re.finditer(r'\)\s*(?:const\s*)?(?:noexcept\s*)?(?:override\s*)?(?:final\s*)?\{', txt):
        j = m.start(); d = 0
        while j >= 0:
            if txt[j] == ')': d += 1
            elif txt[j] == '(':
                d -= 1
                if d == 0: break
            j -= 1
        if j < 0: continue
        params = txt[j+1:m.start()]
        if '{' in params or ';' in params: continue
        k = j - 1
        while k >= 0 and (txt[k].isalnum() or txt[k] in '_~'): k -= 1
        name = txt[k+1:j]
        if not name or not re.match(r'^[A-Za-z_~]', name): continue
        if name in ('if','for','while','switch','catch','return'): continue
        bo = m.end() - 1
        close = match_brace(txt, bo)
        if close < 0: continue
        res.append((name, line_of(txt, j), line_of(txt, bo), line_of(txt, close), ' '.join(params.split())))
    return res

def find_calls(txt):
    res = []
    for m in re.finditer(r'XfMem_Free\s*\(', txt):
        pre = txt[max(0, m.start()-30):m.start()]
        if re.search(r'void\s*$', pre): continue
        d = 0; j = m.end()-1; st = j+1
        while j < len(txt):
            if txt[j] == '(': d += 1
            elif txt[j] == ')':
                d -= 1
                if d == 0: break
            j += 1
        res.append((m.start(), txt[st:j].strip()))
    return res

def call_args(txt, m):
    o = m.end()
    if o > 0 and txt[o-1] == '(': o -= 1
    while o < len(txt) and txt[o] in ' \t': o += 1
    if o >= len(txt) or txt[o] != '(': return None, None
    d = 0; j = o
    while j < len(txt):
        if txt[j] == '(': d += 1
        elif txt[j] == ')':
            d -= 1
            if d == 0: break
        j += 1
    return txt[o+1:j], m.start()

def analyse(path, rel_label):
    raw = open(path, encoding='utf-8', errors='replace').read()
    txt = strip_comments(raw)
    lines = txt.split('\n'); rawl = raw.split('\n')
    fns = find_functions(txt)

    alloc_points = []
    for m in HELPER_RX.finditer(txt):
        helper = m.group(1)
        args, off = call_args(txt, m)
        if args is None: continue
        ln = line_of(txt, off)
        om = re.search(r'&\s*(' + IDENT + r'(?:\s*(?:->|\.)\s*' + IDENT + r')?)', args)
        outvar = om.group(1) if om else None
        alloc_points.append((helper, HELPERS[helper], outvar, ln,
                             rawl[ln-1].strip() if ln <= len(rawl) else ''))

    field_src = collections.defaultdict(list)
    plain_src = {}
    for (helper, kind, outvar, ln, text) in alloc_points:
        if outvar is None: continue
        fm = re.match(r'(' + IDENT + r')\s*(?:->|\.)\s*(' + IDENT + r')$', outvar)
        if fm:
            field_src[fm.group(2)].append((kind, ln, text, helper))
        elif re.match(r'^(' + IDENT + r')$', outvar):
            field_src[outvar].append((kind, ln, text, helper))
            plain_src[outvar] = (kind, ln, text, helper)

    for al in range(1, len(lines)+1):
        l = lines[al-1]
        am2 = re.match(r'\s*(' + IDENT + r')\s*(?:->|\.)\s*(' + IDENT + r')\s*=\s*'
                       r'(?:static_cast<[^>]*>\s*\(\s*)?(' + IDENT + r')\s*\)?\s*;', l)
        if am2 and am2.group(3) in plain_src:
            k, ln2, t2, h2 = plain_src[am2.group(3)]
            field_src[am2.group(2)].append((k, ln2, t2, h2)); continue
        am3 = re.search(r'\b(' + IDENT + r')\s*=\s*(?:static_cast<[^>]*>\s*\(\s*)?(' + IDENT + r')\s*\)?\s*;', l)
        if am3 and am3.group(2) in plain_src and am3.group(1) not in ('if','while','for'):
            k, ln2, t2, h2 = plain_src[am3.group(2)]
            field_src[am3.group(1)].append((k, ln2, t2, h2))

    fn_params = {}
    for (name, hl, bs, be, params) in fns:
        names = []
        for p in params.split(','):
            p = p.strip()
            if not p: continue
            ids = re.findall(IDENT, p)
            if ids: names.append(ids[-1])
        fn_params.setdefault((hl, bs, be), set()).update(names)

    rows = []
    for off, arg in find_calls(txt):
        ln = line_of(txt, off)
        fn = None
        for f in fns:
            if f[2] <= ln <= f[3]:
                if fn is None or f[2] > fn[2]: fn = f
        if fn is None:
            for f in fns:
                if f[1] <= ln <= f[3]: fn = f; break
        fn_name = fn[0] if fn else '?'
        fn_hdr, fn_bs, fn_be = (fn[1], fn[2], fn[3]) if fn else (0,0,0)

        mm = re.match(r'\s*(' + IDENT + r')\s*(?:\[[^\]]*\])?\s*(?:->|\.)\s*(' + IDENT + r')', arg)
        member = (mm.group(1), mm.group(2)) if mm else None
        bm = re.match(r'\s*(' + IDENT + r')', arg)
        base = bm.group(1) if bm else None

        env = {}
        for (helper, kind, outvar, aln, atext) in alloc_points:
            if not (fn_bs <= aln <= fn_be): continue
            if outvar is None: continue
            ov = re.match(r'^(' + IDENT + r')$', outvar)
            if ov: env[ov.group(1)] = (kind, aln, atext, helper)
            else:
                fm2 = re.match(r'^(' + IDENT + r')\s*(?:->|\.)\s*(' + IDENT + r')$', outvar)
                if fm2: env[fm2.group(1)+'->'+fm2.group(2)] = (kind, aln, atext, helper)
        for al in range(fn_bs, fn_be+1):
            if al > len(lines): break
            l = lines[al-1]
            am = re.search(r'\b(' + IDENT + r')\s*=\s*(?:static_cast<[^>]*>\s*\(\s*)?(' + IDENT + r')\s*\)?\s*;', l)
            if am:
                tgt, srcv = am.group(1), am.group(2)
                if srcv in env: env[tgt] = env[srcv]
                continue
            am2 = re.match(r'\s*(' + IDENT + r')\s*(?:->|\.)\s*(' + IDENT + r')\s*=\s*(?:static_cast<[^>]*>\s*\(\s*)?(' + IDENT + r')\s*\)?\s*;', l)
            if am2:
                srcv = am2.group(3)
                if srcv in env: env[am2.group(1)+'->'+am2.group(2)] = env[srcv]
        found = None
        if base is not None and base in env: found = env[base]
        elif member and (member[0]+'->'+member[1]) in env: found = env[member[0]+'->'+member[1]]

        cls = None; ev = None; ev_line = None; helper = None; note = ''; vis = '就地可解析'
        if found:
            cls, ev_line, ev, helper = found
            note = '过程内流敏感直溯'
        elif member:
            fld = member[1]; srcs = field_src.get(fld, [])
            kinds = set(s[0] for s in srcs)
            if len(kinds) == 1:
                cls, ev_line, ev, helper = srcs[0]; note = '字段级溯源（同 TU）'
            elif len(kinds) > 1:
                cls = 'CONFLICT'; note = '字段来源冲突:' + ','.join(sorted(kinds)); ev_line = srcs[0][1]; ev = srcs[0][2]
            else:
                cls = 'XLAYER'; note = '结构体字段在同 TU 内无分配点'
        elif base:
            srcs = field_src.get(base, [])
            kinds = set(s[0] for s in srcs)
            if len(kinds) == 1:
                cls, ev_line, ev, helper = srcs[0]; note = '成员字段级溯源（同 TU）'
            elif len(kinds) > 1:
                cls = 'CONFLICT'; note = '来源冲突:' + ','.join(sorted(kinds))
            else:
                if base in fn_params.get((fn_hdr, fn_bs, fn_be), set()):
                    cls = 'XLAYER'; note = '本函数形参，TU 内无分配点'
                else:
                    cls = 'UNKNOWN'; note = '无分配点且非形参'
        else:
            cls = 'UNKNOWN'; note = '表达式无法解析'

        # 人工核定的跨函数溯源（同 TU 内、可复核）
        key = (rel_label, ln, arg)
        if key in CROSS_FN:
            c, el, et, h, vis = CROSS_FN[key]
            cls, ev_line, ev, helper, note = c, el, et, h, vis
            vis = '跨层传入（源在同一 TU，经跨函数追踪确定）'
        elif key in EVIDENCE_FIX:
            el, et = EVIDENCE_FIX[key]
            ev_line, ev = el, et
            note = note + '；证据行已订正（字段名跨结构体碰撞）'

        rows.append(dict(rel=rel_label, line=ln, arg=arg, fn=fn_name, cls=cls,
                         helper=helper, ev_line=ev_line, ev=ev, note=note, vis=vis,
                         src=rawl[ln-1].strip()))
    return rows

def run(rel_list, base_dir=ROOT):
    rows = []
    for rel in rel_list:
        rows += analyse(os.path.join(base_dir, rel), rel)
    return rows

def selftest():
    """阳性对照：合成三例（arena 载荷 / 跨层形参 / 无法判定）必须被判出来。"""
    tmp = "/mnt/c/Users/徐成/AppData/Local/Temp"
    src = open(os.path.join(ROOT, 'src/Linalg/Ordering/Ordering.cpp'), encoding='utf-8').read()
    synth = src + """

// ── 阳性对照合成用例（仅存在于 %TEMP% 副本，不进仓） ──
namespace xf_selftest {
void CaseArena(XfArena* a)
{
    int32_t* p = nullptr;
    XfArena_Alloc(a, 64, &p);
    XfMem_Free(p);              // 期望：arena
}
void CaseCross(void* q)
{
    XfMem_Free(q);              // 期望：XLAYER（形参，TU 内无分配点）
}
void CaseUnknown()
{
    void* z = nullptr;
    XfMem_Free(z);              // 期望：UNKNOWN（无分配点且非形参）
}
}
"""
    f = os.path.join(tmp, 'xf_selftest_Ordering.cpp')
    open(f, 'w', encoding='utf-8').write(synth)
    rows = analyse(f, 'src/Linalg/Ordering/Ordering.cpp')
    got = {}
    for r in rows:
        if r['line'] > synth.count('\n') - 12:
            got[r['arg']] = r['cls']
    print("SELFTEST arena=%s  cross=%s  unknown=%s" % (
        got.get('p'), got.get('q'), got.get('z')))
    ok = (got.get('p') == 'arena' and got.get('q') == 'XLAYER' and got.get('z') == 'UNKNOWN')
    print("SELFTEST_RESULT=%s" % ('PASS' if ok else 'FAIL'))
    return ok

if __name__ == '__main__':
    if '--selftest' in sys.argv:
        sys.exit(0 if selftest() else 1)
    rows = run(FILES)
    print("TOTAL=%d" % len(rows))
    cnt = collections.Counter(r['cls'] for r in rows)
    for k, v in cnt.most_common(): print("  %-10s %d" % (k, v))
    print()
    print("| # | file:line | 实参 | 来源类 | 薄壳 | 证据行 | 证据逐字 | 可见性 |")
    print("|---|---|---|---|---|---|---|---|")
    for i, r in enumerate(rows, 1):
        print("| %d | `%s:%d` | `%s` | **%s** | `%s` | `%s:%d` | `%s` | %s |" % (
            i, r['rel'], r['line'], r['arg'], r['cls'], r['helper'], r['rel'], r['ev_line'] or 0,
            (r['ev'] or '').replace('|', '\\|')[:96], r['note']))

```

> §3.2 的尺寸可获得性分类由配套脚本 `%TEMP%\\xf_schemeA.py` 产出（口径见 §3.2 正文）：
> 判据 = 「实参是否为**成员/字段表达式**」或「实参**不是**本函数的局部量」。

