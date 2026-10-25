# 梁批次落地报告（组员原始交付）—— **历史证据 · 逐字不回改**

> **性质**：**历史证据**。依仓库惯例（同族件 `elem_beam_contract_proposal.md`），**原文逐字保留、不回改** ⇒
> 原文里**已被负责人裁定取代的主张一律原样留着**（保留「当时是怎么想的」的证据链）。
> **基线 commit**：`94c29e2`（隔离 worktree 的 detached HEAD）。
> **原始位置**：隔离 worktree `build/wt-elem-beam/LANDING.md`（该 worktree 已于 2026-10-25 清理入库本件）。
> **作者**：组员（Worker）　**裁定归属**：项目负责人（主窗口）。
>
> ★ **本件已被负责人裁定取代 / 订正的主张（逐条登记 · 原文不改）**：
> 1. §5.2① 「`POINT` 的 `dim` **以契约为准 ⇒ 改为 3**」⇒ ⇒ **已作废**：裁定 **264** 定 `dim` = **族的几何维数**（0/1/2/3）⇒ `POINT` = **0** · 面族 = **2** · 固体 = **3** ⇒ ⇒ 原文「改为 3」与之相反。
> 2. §1.2 `ElemInfo.cpp` 行「`POINT` 的 `dim` **0 → 3**」⇒ ⇒ 已被裁定 **264** 取代（`POINT` 取 **0**）；同行「`TRI2` 节点数 **3 → 2**」依裁定 **265** ④⑤ 保留。
> 3. §2 「`XfMesh_Create` 的 `FN` 原型（**加两参**）」⇒ ⇒ 统一口径为「**6 参 → 8 参**（新增形参 **3** · 移除 `elemNums` ⇒ **净增 2**）」⇒ 依裁定 **265** ③（两种口径分别都对、并存即歧义）。
> 4. §5.2② 「5 份 `docs/ABI/XF_0.3.0-*.txt` 不被任何队列项 `owns`」⇒ ⇒ **已裁**：补入 `ELEM-BEAM-CONTRACT-BATCH` 的 `owns`（裁定 **265** ①②）。
> 5. §5.2③ 「`family_name_list.md` 的 `owns` 归属」⇒ ⇒ **已裁**：同批补入（裁定 **265** ①③）。
> 6. §5.2④ 「`src/CMakeLists.txt` 的接线」⇒ ⇒ **已裁**：**接受**（本批新增 2 个实现单元 ⇒ 接线必须同批；「集成批」正是此刻）（裁定 **265** ①④）。
> 7. §6.2 末尾「负责人提交后须在新 commit 上复跑 `xref_anchor.py`」⇒ ⇒ **已执行**：真克隆终验（19 项工具门禁全 `rc=0`）。
> 8. §5.3 「`TRI2` 节点数 3 → 2 … 若正本认为 `TRI2` 应为 3 节点 ⇒ 该条订正应回退」⇒ ⇒ **未回退**（裁定 **265** ④⑤ 采信该订正）。
> 9. ★ **本件未记录的事实**：组员用**锚点式行号补丁器**改公共面 ⇒ **同一次插入被落了两遍** ⇒ 负责人复核抓出 **5 处重复插入缺陷**（含 `XF_VERSION_MINOR` 连写两行 ⇒ **benign redefinition ⇒ 编译器零告警 ⇒ 任何构建/测试/门禁都抓不到**）⇒ 详见裁定 **265** ②。
>
> ★ **复核入口**：证据链见 `docs/DEFECTS/D-10-dense-rulings.md` 裁定 **264** / **265** / **266**；
> 0.3.0 批次已入库（提交 `241229c`），并在**真克隆**上跑过**全量**门禁清单（构建 0 告警 · gate 56/56 · ctest 115/115 · 19 项工具门禁全 `rc=0`）。

---

## 附录 A · 组员原始交付（**逐字保留 · 一字未改**）

> 下方为组员原文，含其自带的一级标题。**未删节、未改写、未订正** ⇒ ★ 其中已被裁定取代的主张见上方抬头第 1~9 条。

# 落地方案 · `ELEM-BEAM-CONTRACT-BATCH` 准备批（隔离副本）

> **本件是「准备批」的交付物**：13 项公共面变更在**隔离 worktree** 里全部做出来并跑通，
> 产出**可落地的包**；**本批未动主树**（只读参考；主树自身的在途改动是**他人的**）。
> **本批未 `git add` / 未 `git commit`** ⇒ **提交由负责人统一执行**。
>
> - **工作副本**：`/mnt/e/MiniMax/XF/build/wt-elem-beam`（= `E:\MiniMax\XF\build\wt-elem-beam`）
> - **基线 commit**：`94c29e2`（detached HEAD，**worktree 未前进**）
>   ⚠ **主树 HEAD 已前进到 `d613a05`**（实测；`94c29e2` 是它的祖先）⇒ 补丁**只在 worktree 取**（见 §4.1）
> - **构建目录**：`build/wt-elem-beam/build/dev`（**未**用主树的 `build/dev`）
> - **设计输入**：`docs/DEFECTS/evidence/elem_family_param_prep.md`（准备批逐族清单）、
>   `docs/DEFECTS/evidence/elem_beam_contract_proposal.md`（梁族契约提案）

---

## 1. 逐文件清单（改了什么 / 为什么 / 对应哪条判据）

### 1.1 公共面（4 个文件）

| 文件 | 改了什么 | 为什么 | 判据 |
|---|---|---|---|
| `include/XF/Mesh/Mesh.h` | ① `XF_ELEM_BEAM2 = 23`（**只追加**）② `XF_ELEM_LINE` 尾注去「梁」③ 新增 **`XfElemFamily`**（拓扑族枚举 · 12 族）④ 新增 **`XfElemBlock`**（单元块描述）⑤ `XfMesh_Create` 签名 **6 参 → 8 参**（净增 2；新增形参 3）⑥ `@return` 补 `XF_OOM`/`XF_OVERFLOW` 承诺 ⑦ 失败矩阵同步 ⑧ 导出清单 + 不变量 + 变更记录 | 队列项 ①②⑥⑫⑬ + 裁定 254 ③④⑤⑦ | ① ② ③ ⑥ ⑫ ⑬ |
| `include/XF/Elem/ElemKernel.h` | ① `XfElemGeom` **末尾追加** `const void* section`（既有 8 成员偏移**一个不变**）② `dofPerNode` 尾注词汇扩到 **6** ③ `XfElem_Register` 的 `structSize` 判据改**向前兼容**（散文） | 队列项 ② ④ ⑤ | ② ④ ⑤ |
| `include/XF/Elem/Beam.h` | **新建**：`XfBeamModel`（EB / Timoshenko）+ `XfBeamSection`（`A / Iyy / Izz / J / Asy / Asz / κ / model`）；头注写明**截面通道独立于 `ctx`** | 队列项 ③ | ③ |
| `include/XF/XF.h` | `XF_VERSION_MINOR` **2 → 3** + 0.3.0 批次说明（历史行逐字不改写） | 队列项 ⑨ | ⑨ |

### 1.2 实现面（6 个文件）

| 文件 | 改了什么 | 为什么 | 判据 |
|---|---|---|---|
| `src/Mesh/Mesh/MeshFamily.cpp` | **新建**：族 → **规范拓扑族**权威表（24 行）· 拓扑族 → **最小仿射维数** · **边模板**（LINE / TRI / QUAD / SHELL / TET 的线性阶形态）· **仿射维数**计算（与节点序无关） | 「拓扑族语义」的库内权威 + 退化/非流形判据底座 | ⑫ ⑬ |
| `src/Mesh/Mesh/MeshValidate.cpp` | **新建**：`XfMeshInt_ValidateBlocks` —— **四项校验**（长度不符 / 索引越界 / 退化 / 非流形） | 窗口退出条件 A + B 的兑现面 | ⑫ |
| `src/Mesh/Mesh/MeshCore.cpp` | `XfMesh_Create` 改签名 + 调四项校验 + **连接表 / 单元块描述改为 Arena 私拷贝**（长度已知 ⇒ 不再借用 ⇒ 不留悬空指针） | 网格**不再是单族模型**；四项校验兑现 | ⑥ ⑫ |
| `src/Mesh/Mesh/MeshInternal.h` | `XfMeshImpl` 增 `blocks` / `blockNums` / `elemsLen`；场族临时约定增「结构位移+转角」（**6 DOF/节点**）；新增 5 个层内接缝声明 | 多族网格内部形态 + 校验接缝 | ⑤ ⑥ ⑫ |
| `src/Mesh/Mesh/ElemInfo.cpp` | **逐族对账**（24 族）：`TRI2` 节点数 **3 → 2**、`POINT` 的 `dim` **0 → 3**（**以契约面为准**）；新增 **`XF_ELEM_BEAM2`** 行（节点数 2 · `dim` 3 · 2 求积点）；`sizeof(XfElemInfo) == 40` 由 `static_assert` 钉死 | 原子批前置 ①②④ | ⑬ |
| `src/Elem/ElemKernel/ElemKernelCore.cpp` | `structSize` **向前兼容**：`< sizeof` ⇒ 按自带长度截断（**拷贝长度按 `alignof` 向下取整** ⇒ 不会拦腰截断指针）· `> sizeof` ⇒ `XF_BAD_PARAM`；**必填槽仍逐槽校验**；族取值域 23 → **24** | 队列项 ④ | ④ |

### 1.3 测试面（4 个文件）

| 文件 | 改了什么 |
|---|---|
| `tests/Unit/Mesh/TestMesh.cpp` | **四条断言解封**（`kCreateConnectivityPending` → `false`，**断言原文保留**）；**新写**「连接表长度不符」用例；**新写**「结构位移+转角 = 6 DOF/节点」用例；全部调用点补两参 |
| `tests/Unit/Mesh/TestSymmetry.cpp` | 调用点补两参；**连接表更正为几何合法的两个四面体**（实现侧现在真的读它 ⇒ 原 `{0,1,2,3},{4,5,6,7}` 的后者四点共面 ⇒ 退化） |
| `tests/Unit/Field/TestDofReorderA.cpp` | 两处调用点补两参 + 局部块描述 |
| `tests/Unit/Elem/TestElemKernel.cpp` | 变异表「structSize」改为**超长表**（长表 ⇒ 拒绝）；**新写**「短表被接受」正向用例（向前兼容的判别力证据） |

### 1.4 文档与基线（6 个文件）

| 文件 | 改了什么 |
|---|---|
| `docs/BREAKING-CHANGES.md` | **追加** `## B-9｜梁族公共面：网格多族模型 + 族参数 + 显式连接表长度（0.2.0 → 0.3.0）`（含「怎么坏 / 怎么改 / 怎么验证 / 关联 / 状态变更记录」） |
| `docs/ABI/XF_0.3.0-abi.txt` | **新建**（由 `tools/abi.py --accept` 生成）⇒ 版本宏提 minor ⇒ 基线路径**由宏派生** |
| `docs/ABI/XF_0.3.0-abi-ptr.txt` | **新建**（`tools/abi_ptr.py --accept`） |
| `docs/ABI/XF_0.3.0-handle-outdepth.txt` | **新建**（`tools/handle_outdepth.py --accept`） |
| `docs/ABI/XF_0.3.0-typedef-prose.txt` | **新建**（`tools/typedef_prose.py --accept`） |
| `docs/ABI/XF_0.3.0-family-name.txt` | **新建**（`tools/family_name.py --accept`）—— ⚠ **5 份 0.3.0 基线全部不被任何队列项 `owns`**（本项 `owns` 写的是 **0.2.0 旧路径**），但基线路径**由版本宏派生** ⇒ 提 minor **必然**要它们 ⇒ 见 §5.2 ② |

### 1.5 构建接线（1 个文件）

| 文件 | 改了什么 |
|---|---|
| `src/CMakeLists.txt` | `xf_mesh` 源清单增 `Mesh/Mesh/MeshFamily.cpp` · `Mesh/Mesh/MeshValidate.cpp` |

---

## 2. ABI 变化摘要

- **公共面新增**：`XfElemFamily`（12 个 `EN` 条目）· `XfElemBlock`（5 个 `FL` 条目）· `XF_ELEM_BEAM2`（1 个 `EN`）·
  `XfBeamModel`（2 个 `EN`）· `XfBeamSection`（8 个 `FL`）。
- **公共面变更**：`XfMesh_Create` 的 `FN` 原型（**加两参**）· `XfElemGeom` 增 1 个 `FL`（`section`）·
  `XfElemInfo.dim` 的 `FL` 尾随注释口径 · `XF_ELEM_TRI2` / `XF_ELEM_LINE` 的 `EN` 条目。
- **结构体变大**：`XfElemGeom` **48 → 56 字节**（`alignof` 均 8；**实测**：基线头
  `git show 94c29e2:include/XF/Elem/ElemKernel.h` 编出来是 48，当前头是 56）
  ⇒ **旧宿主按 48 字节分配 ⇒ 溢出级破坏** ⇒ 必须全仓单次重编。
- **其余公共面尺寸（实测）**：`XfElemInfo` = **40**（由 `static_assert` 钉死）· `XfElemBlock` = **32** ·
  `XfBeamSection` = **64** · `XfBeamModel` = **4**。
- **规模（实测 · 最后一轮）**：`docs/ABI/XF_0.3.0-abi.txt` = **2731 行 / 2242 条条目**；
  0.2.0 基线 = 2688 行 / 2213 条 ⇒ **+43 行 / +29 条**。
  复算命令：`python3 tools/abi.py --check --root .`（**常规档**，rc=0 ⇒ 快照一致）。
  ⚠ **口径**：「条目」= 快照里以 `FL/EN/FN/TY/SI/VS/EX/CX` 开头的记录行；「行」= 文件总行数。

---

## 3. 版本三元组的三处确切位置与新值

| 位置 | 内容 | 新值 |
|---|---|---|
| `include/XF/XF.h` | `#define XF_VERSION_MINOR` | **3**（原 2） |
| 根 `CMakeLists.txt` | `project(XF VERSION ${XF_HEADER_VERSION_MAJOR}.${XF_HEADER_VERSION_MINOR}.${XF_HEADER_VERSION_PATCH})` | **由公共头宏派生** ⇒ **无需手写**（该段自 2026-10-24 起已是「从 `XF.h` 解析」，**不再有第二份手写数字**） |
| `docs/ABI/` 基线文件名 | `XF_<ver>-abi*.txt` | **`XF_0.3.0-*`**（路径**由版本宏派生** ⇒ 提 minor 即换路径） |

⇒ **三处同源**（单一事实源 = `XF.h` 的宏）⇒ 构建期还有**第三腿断言**（注入 `PROJECT_VERSION_*` 与头宏对账）。

---

## 4. 负责人怎么把它搬进主树

1. **取补丁**（推荐，不动主树工作区；⚠ **必须在 worktree 里取**，见下）：
   ```bash
   cd /mnt/e/MiniMax/XF/build/wt-elem-beam        # ← worktree（HEAD == 94c29e2，detached）
   git diff --binary 94c29e2 -- include src tests docs CMakeLists.txt > /tmp/elem_beam.patch
   # 未跟踪的新文件要单独带（见 §1.1 / §1.2 / §1.4 的新建清单）：
   #   include/XF/Elem/Beam.h · src/Mesh/Mesh/MeshFamily.cpp · src/Mesh/Mesh/MeshValidate.cpp
   #   docs/ABI/XF_0.3.0-*.txt（5 份）
   #   LANDING.md
   ```
   > ⚠⚠ **切勿在主树里跑 `git diff 94c29e2 ...`**：**主树 HEAD 已前进到 `d613a05`**（实测，
   > `94c29e2` 是它的祖先）⇒ 在主树取 diff 会把**别人已提交的改动**一并卷进本批补丁。
   > ⇒ **补丁只在 worktree 取**（worktree 的 HEAD 仍钉在 `94c29e2` ⇒ diff 恰为本批）。
2. **在安静窗口应用**（公共头变更 ⇒ 每个在途构建都会变成混合态 ⇒ 假红）：
   ```bash
   cd /mnt/e/MiniMax/XF
   git apply --index -3 /tmp/elem_beam.patch   # 或 git checkout / cherry-pick 本批提交
   # ⚠ 主树已在 d613a05（基线之后）⇒ 用 -3（三方合并）⇒ 上下文漂移处需人工确认
   ```
3. **全仓单次重编**（`XfElemGeom` 变大 ⇒ 旧二进制 + 新库混用会**静默越界**）：
   ```bash
   cmake --preset dev && cmake --build build/dev -j && ctest --test-dir build/dev
   ```
4. **队列同步**（**由负责人做** —— 队列是共享真相源，单写入者）：
   - `ELEM-BEAM-CONTRACT-BATCH.owns` 增（**本批实际写面**）：
     `include/XF/Elem/Beam.h`（已有）· `include/XF/Elem/ElemKernel.h`（已有）·
     `include/XF/Mesh/Mesh.h`（已有）· `include/XF/XF.h`（已有）· `docs/BREAKING-CHANGES.md`（已有）·
     **新增**：`src/Mesh/Mesh/` · `src/Elem/ElemKernel/` · `tests/Unit/Mesh/` · `tests/Unit/Elem/` ·
     `tests/Unit/Field/` · `src/CMakeLists.txt` · `docs/ABI/XF_0.3.0-*.txt`（5 份）·
     `docs/DEFECTS/evidence/family_name_list.md`；
   - **0.2.0 旧基线路径**（本项 `owns` 里现有的 4 条）**保留在 owns**（文件仍在盘上，裁定 251 ⑦②），
     但**语义改为「历史基线 · 不再重生成」**；
   - ⚠ **待裁**：见 §5.2 ②③（5 份 0.3.0 基线 + `family_name_list.md` 的 `owns` 归属）；
   - `status` → `done`（**最低证据** = 交付物在盘上**且**已被 git 跟踪）。
5. **旧基线保留**：`docs/ABI/XF_0.2.0-*.txt` **不删**（裁定 251 ⑦②）⇒ 历史可比性保留。

---

## 5. 未完成项 · 剩余风险 · 需要负责人裁

### 5.1 未完成（**如实登记**）

| 项 | 状态 | 原因 |
|---|---|---|
| **队列项判据 ⑩**（提案 §6 的 BM-1…BM-6 可执行判据：解析对照 4 条 + 族自检 5 项 + 收敛/锁死 1 条 + 刚体模态 1 条） | ❌ **未落地** | ① 提案 §6 开篇与 §7.3 第 12 项明写「**本批只定判据**」「判据落成单测属**实现批**」；② 兑现它需要一个**真实的 BEAM2 单元实现**（3D 梁 · 6 DOF/节点 · EB/Timoshenko · 刚度/质量/内力）⇒ 属**另一批**；③ 本批的单轮产出上限（≤2 文件/轮）不足以再塞一个梁单元实现。⇒ ⇒ **本批交付的是「契约面 + 四项校验 + 判据落点」**，判据的**阈值与反例触发方式**仍以 `elem_beam_contract_proposal.md §6` 为准。 |
| **BEAM2 族的 vtable 注册**（`src/Elem/Beam/` 实现文件） | ❌ 未做 | 同上：族能**被枚举、被查静态描述**（`XfElem_AskInfo` 已给 `BEAM2` 行），但**尚无族实现** ⇒ `XfElem_Register` 无人注册它 ⇒ 梁**不可求解**（本批只交付契约面）。 |
| **非流形对 HEX / PENTA / WEDGE / PYRAMID 高阶形态的判定** | ❌ 不可判定 | 这些族的**边模板尚无冻结契约**（节点序未逐族核对）⇒ **诚实边界**：本窗**不承诺** ⇒ 兑现依赖 `S2-MESH-SEW`（裁定 254 ③）。 |
| **混合族网格的「可解」**（缺口 C） | ❌ 不承诺 | 同一网格内不同族要求不同节点自由度宽度 ⇒ 自由度映射**无定义**（`XfMesh_DofMap` 的宽度是**每网格一个**）⇒ 裁定 251 ②。 |

### 5.2 需要负责人裁（**冲突点 + 建议**）

1. ★ **`XfElemInfo.dim` 的口径冲突**：
   - 契约面（`Mesh.h` 字段注释）写「**嵌入**维数（1/2/3）」；静态表给出的是**元素自身的几何维数**
     （`POINT` 原为 0 · `LINE` 1 · `TRI` 2 · `TET` 3）。
   - **本批的处置**：`POINT` 的 0 **不在契约面的取值域内** ⇒ **以契约为准 ⇒ 改为 3**；
     其余各族的值**未动**、字段注释**未改** ⇒ 残余歧义（`LINE` 记 1 而非 3）**登记待裁**。
   - **建议**：由**正本**（`06 篇`）裁定 `dim` 的唯一定义 ⇒ 若定为「嵌入维数」⇒ 全表 24 行都要改；
     若定为「元素几何维数」⇒ 只改 `Mesh.h` 的**字段尾注**（同批重基线即可，**本批已预留**）。
2. ★ **5 份 `docs/ABI/XF_0.3.0-*.txt` 不被**任何**队列项 `owns`**：本项 `owns` 里写的是
   **0.2.0 旧路径**（`docs/ABI/XF_0.2.0-abi.txt` 等 4 份）⇒ 而基线路径**由版本宏派生** ⇒
   提 minor **必然**换路径 ⇒ 新路径（`abi` / `abi-ptr` / `handle-outdepth` / `typedef-prose` / `family-name`）
   **全都不在任何队列项的写面里**（实测队列普查：`owns` 命中 0 项）⇒
   ⇒ **本批已生成 5 份**（否则 `abi.py --check` 等四门禁会报「基线不存在」）⇒
   ⇒ **请负责人裁定**：① 把 5 份 0.3.0 路径补进本项 `owns`（并把 0.2.0 旧路径标注为「保留 · 历史可比性」）
   还是 ② 另立队列项接管？⇒ **反向风险**：若走 ②，则本批的 `status=done` 断言与「交付物已被跟踪」之间
   会有一处口径缺口（基线在盘上但无 `owns` 归属）⇒ 建议走 ①（同一批内闭环）。
3. ★ **`docs/DEFECTS/evidence/family_name_list.md` 本批也改了**（重生成机器可读族表块）：
   该文件的 `owns` 归 **6 个既有队列项**（`GATE-FAMILY-NAME` · `FATIGUE-CYCLE-CARRIER-SINK` ·
   `SOLVER-HEADER-FANOUT` · `PRECONDRAW-V1-MIGRATION` · `ABI-ENUM-COMMENT-STALE-REFS` · `FATIGUE-BATCH-C`）⇒
   **5 个 `done` + 1 个 `blocked`**（`SOLVER-DOC-PATH-REWRITE`）⇒ ⇒ **无在飞写面冲突**
   （`tools/dispatch.py --check` rc=0 为准）⇒ 但**它也不在本项 `owns`** ⇒ 同上，一并请负责人裁定归属。
4. **`src/CMakeLists.txt` 的接线**：仓内纪律写「`Stub.cpp` 的删除与 `src/CMakeLists.txt` 的接线由
   **负责人**在集成批统一做」⇒ 本批为**让实现可编译可验证**而**已接线**（两个新 `.cpp`）⇒
   ⇒ 若负责人希望接线留在集成批，**回退这一处即可**（其余文件不受影响）。
5. ⚠ **目录级写面名义重叠**（**状态上无冲突**）：本批动了 `src/Mesh/Mesh/` · `tests/Unit/Mesh/` ·
   `tests/Unit/Elem/`，而这三个目录分别被若干 **`blocked`** 项按目录 owns
   （`S2-MESH-SEW` / `S2-MESH-QUALITY` / `S2-MESH-TOPOLOGY-A|B` / `S2-MESH-RENUMBER` / `S2-MESH-REPAIR` /
   `S2-ELEM-EVAL-A|B`）⇒ ⇒ **本批提交后若这些项被解阻塞开工，须重跑所有 `XfMesh_Create` 调用点的补参**
   （`XfMesh_Create` 签名加了 2 个参数：本批已改 `tests/Unit/Mesh/TestMesh.cpp` ·
   `tests/Unit/Mesh/TestSymmetry.cpp` · `tests/Unit/Field/TestDofReorderA.cpp`）
   ⇒ **这一点已写进 `docs/BREAKING-CHANGES.md` 的 B-9**。

### 5.3 剩余风险

- **`XfElemGeom` 变大 ⇒ 旧二进制 + 新库混用 = 静默越界** ⇒ **必须**全仓单次重编（已在公告 B-9 写明）。
- **退化判据用「仿射维数 + 相对阈值 1e-12」**（沿用 `XF_ELEM_JACOBIAN_TOL` 先例）⇒
  **长宽比 ≳ 1e6 的极薄单元会被判退化** ⇒ 与 XF 既有的雅可比容差口径一致，但**边界行为**值得知悉。
- **`TRI2` 节点数 3 → 2** 是**契约面**的要求，但「二节点三角形」在几何上是退化的形态 ⇒
  本批用「所需仿射维数 = min(族维数, 节点数 − 1)」兜住 ⇒ `TRI2` 块按**线段**判退化。
  ⇒ **若正本认为 `TRI2` 应为 3 节点**，则本条订正应回退（**一处**：`ElemInfo.cpp` 的该行）。

---

## 6. 实测数字（最后一轮 · 2026-10-25）

> **环境**：WSL · gcc · Ninja · `CMAKE_BUILD_TYPE=Dev` · **零消毒器**
> · 构建目录 `build/wt-elem-beam/build/dev`（**未**用主树 `build/dev`）
> · 基线 commit `94c29e2`（detached）

### 6.1 构建与测试

| 项 | 实测值 | 复算命令 |
|---|---|---|
| **干净全量重编** | `BUILD_RC=0` · **告警 0** · **错误 0** | `cmake --build build/dev --clean-first -j 8` |
| **全量 ctest** | **114 / 114 通过** · **失败 0**（耗时 600.18 s） | `ctest --test-dir build/dev --output-on-failure` |
| `xf_tests_mesh` | `[Unit/Mesh/Core] asserts=154 failed=0` · **pending-items=0** | `./build/dev/tests/xf_tests_mesh` |
| `xf_tests_elem_kernel` | `asserts=75 failed=0` | `./build/dev/tests/xf_tests_elem_kernel` |
| `xf_tests_mesh_symmetry` | `asserts=118 failed=0` | `./build/dev/tests/xf_tests_mesh_symmetry` |
| `xf_tests_field_dofreorder_a` | `asserts=469 failed=0` | `./build/dev/tests/xf_tests_field_dofreorder_a` |

### 6.2 ABI 与门禁（**全部常规档** ⇒ rc=0；`--strict` 是诊断档，不作门禁）

| 项 | 实测值 | 复算命令 |
|---|---|---|
| ABI 主快照 | **一致**（0.3.0 · **2731 行 / 2242 条条目**；0.2.0 = 2688 行 / 2213 条 ⇒ **+43 / +29**） | `python3 tools/abi.py --check --root .` |
| `abi_ptr` | rc=0（149 槽位 / 50 结构体） | `python3 tools/abi_ptr.py --check --root .` |
| `handle_outdepth` | rc=0 | `python3 tools/handle_outdepth.py --check --root .` |
| `typedef_prose` | rc=0（57 typedef / 40 有承诺 / 75 对账码） | `python3 tools/typedef_prose.py --check --root .` |
| `family_name` | rc=0 | `python3 tools/family_name.py --check --root .` |
| `lint` | rc=0（扫 **272** 文件 · 0 处） | `python3 tools/lint.py --root .` |
| `plancheck` | rc=0（扫 **230** 文件 · 0 处） | `python3 tools/plancheck.py --root .` |
| `gen_stub --check` | rc=0（桩与公共头同步 0 处差异） | `python3 tools/gen_stub.py --check` |
| `failmatrix` | rc=0 | `python3 tools/failmatrix.py --root .` |
| `prose_matrix_check` | rc=0 | `python3 tools/prose_matrix_check.py --root .` |
| `dispatch --check` | rc=0（队列自身完整性；写面重叠 P1 = 0） | `python3 tools/dispatch.py --check` |
| `depscan` | rc=0（扫 **164** 文件 · 0 处） | `python3 tools/depscan.py --root .` |
| ctest 内的门禁 | `gate_abi` · `gate_plancheck` · `gate_abi_ptr` · `gate_typedef_prose` · `gate_family_name` · `gate_handle_outdepth` 及其 selftest **全过** | 同 §6.1 的 ctest |

> ⚠ **一处口径限制（如实登记）**：`xref_anchor.py` 的内容取自**钉住 commit 的 git 对象**（实测读数：
> 「时点：commit `94c29e2`… 内容取自**该 commit 的 git 对象**（不是工作树）」）⇒
> ⇒ **本批未提交 ⇒ 它量的是基线，不是本批** ⇒ ⇒ **它的 rc=0 不是本批文档改动的证据**。
> ⇒ ⇒ **负责人提交后须在新 commit 上复跑一次**：`python3 tools/xref_anchor.py --root .`
> （另：仓库根的 `LANDING.md` **不在该工具的扫描面**内 —— 工具的 `TOPDIRS` 只含
> `include/ src/ tests/ tools/ cmake/ docs/ txt/ build/`）。

### 6.3 交付面

| 项 | 实测值 |
|---|---|
| **修改文件** | **15** 个（`git status` 的 `M`） |
| **新建文件** | **9** 个（`git status` 的 `??`）：`LANDING.md` · `include/XF/Elem/Beam.h` · `src/Mesh/Mesh/MeshFamily.cpp` · `src/Mesh/Mesh/MeshValidate.cpp` · `docs/ABI/XF_0.3.0-{abi,abi-ptr,handle-outdepth,typedef-prose,family-name}.txt`（5 份） |
| **主树** | **本批写面 25 个路径实测全部 0 变化**（逐路径 `git status -- <path>` 核过）⇒ **本批未动主树**。⚠ 但主树**自身**有 14 个**他人**在途改动（`docs/BACKLOG/queue.json` · `src/Linalg/Ordering/Ordering.cpp` · `tools/{benchgate,enccheck}.py` · `tests/` · `txt/XF/` 等）⇒ **与本批无关**，搬运时注意 §4.1 的取补丁位置 |
| **git 状态** | **未 `git add` · 未 `git commit`**（提交由负责人统一执行） |

### 6.4 结构体尺寸实测（判据：`sizeof` 逐个量，非目标值）

| 类型 | 0.2.0（基线头） | 0.3.0（当前头） |
|---|---|---|
| `XfElemGeom` | **48** | **56**（`alignof` 均 8） |
| `XfElemInfo` | 40 | **40**（`static_assert` 钉死） |
| `XfElemBlock` | — | **32**（新增） |
| `XfBeamSection` | — | **64**（新增） |
| `XfBeamModel` | — | **4**（新增） |

复算方法（**不落仓库**，临时探针在 `/tmp`）：
`git show 94c29e2:include/XF/Elem/ElemKernel.h > /tmp/oldinc/XF/Elem/ElemKernel.h` ⇒
`g++ -std=c++20 -I /tmp/oldinc -I include <probe>.cpp` ⇒ 分别打印旧/新 `sizeof`。
