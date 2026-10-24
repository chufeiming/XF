> ⚠ **本件是「组员原始交稿」的存档**（**逐字保留** · **不因复核结论而改写** ⇒ 遵循「历史记录不改写」纪律）。
> ⚠ 其中组员 §4.1 的「`gate_xref_anchor` 在 HEAD 原样副本上**同红** ⇒ 既存缺陷 · 非本批引入」这一**归因**
>   **已被负责人独立实测推翻**：纯 HEAD 副本与主树跑 **ctest 注册的同实参**（`--root . --no-drift --limit 20`）
>   ⇒ **同绿（rc=0）** ⇒ ⇒ **不另案**（该门禁在注册档上是「只登记不判红」档 · 判红集合 = ∅）。
> ⚠ 负责人独立复核的全部读数 · 阳性对照 · 量具坑与待裁项见 **文末 §负责人独立复核（2026-10-24 · 裁定 243）**。

# S2-MESH-SYMMETRY 批次 2 交付报告

> 交付物：`src/Mesh/Symmetry/SymmetryCore.cpp` + `src/Mesh/Symmetry/SymmetryApi.cpp`
> （`include/XF/Mesh/Symmetry.h` 全部 4 入口的真实实现）+ `src/Mesh/Symmetry/SymmetryInternal.h`
> （族内私有头：层内接缝声明的唯一事实源）+ `tests/Unit/Mesh/TestSymmetry.cpp`（契约测试）。
> **公共头一字未改**；`src/CMakeLists.txt` / `tests/CMakeLists.txt` 在主树**未动**（接线由负责人在集成批统一做，见 §6）。

---

## 1. 交付文件与行数（`wc -l`，LF 口径）

| 文件 | 行数 | 上限 300 | 性质 |
|---|---|---|---|
| `src/Mesh/Symmetry/SymmetryCore.cpp` | 299 | ✅ | 实现（匹配引擎 + 候选生成 + 2 个接缝的定义） |
| `src/Mesh/Symmetry/SymmetryApi.cpp` | 300 | ✅ | 实现（4 个公共入口 + 每网格定长状态表） |
| `src/Mesh/Symmetry/SymmetryInternal.h` | 75 | ✅ | **私有头**（接缝声明唯一事实源） |
| `tests/Unit/Mesh/TestSymmetry.cpp` | 300 | ✅ | 测试（独立交付物） |

**⚠ 对「单轮 ≤ 2 个文件」上界的偏离（如实登记）**：实现文件仍是 **2 个**，但新增了第 3 个**私有头**。
理由（实测依据）：G9（`tools/ghostapi.py`）的 **G901 / G905 判红**「公共头之外的符号必须能在某个私有头里
找到声明」——接缝声明若散落在 `.cpp` 顶层即被判「反向幽灵 · 实现外泄 + 签名无单一事实源」。
仓内既有范式：`src/Mesh/Mesh/MeshInternal.h`、`src/Linalg/LinalgInternal.h` ⇒ 本族新增
`SymmetryInternal.h` 属**同一范式**，不是新发明。删除该头即触发 G901/G905（已实测）。

跨文件只经 2 个 `extern "C"` 层内接缝，方向单一（Api → Core）：
`XfSymmInt_ProbeCandidates`（建候选 → 匹配统计 → 阈值筛选 → 定序 → 限流）、
`XfSymmInt_GeometryCheck`（节点集镜像自查 + 破坏节点清单）。

---

## 2. 逐入口语义（对齐冻结头散文）

### 2.1 `XfSymm_Defaults(opts)`
- `opts == NULL` ⇒ `XF_BAD_PARAM`，**不写出参**。
- 填充：`structSize = sizeof(XfSymmProbeOpts)`、`matchRateMin = 0.98`、
  `maxDevTol = XfTolSet.face`（实测 `1.0e-7`，头注「只能取自 tol.face」）、
  `maxCandidateNums = 0`（0 = 内核默认 16）、`includeRot = 0`、`includeComp = 0`。

### 2.2 `XfMesh_ProbeSymmetry(mesh, opts, cands, candNums)`
- `cands == NULL` ⇒ `XF_BAD_PARAM`（不写）；`candNums` **可空**（头注）。
- `opts != NULL` 时：`structSize` 必须 `== sizeof(XfSymmProbeOpts)`；`maxCandidateNums < 0`；
  `matchRateMin ∉ [0,1]` 或非有限；`maxDevTol < 0` 或非有限 ⇒ 均 `XF_BAD_PARAM`（不写）。
- 候选集生成（**纯函数、无随机**）：镜像 = 包围盒三轴的 {min 面, max 面, 过中心主平面}
  （按 (法向, 偏移) 去重）；旋转 = 三坐标轴过包围盒中心 × 阶 {2,3,4,6}（`includeRot`）；
  旋映 = 同轴同阶、群阶 `2n`、反射面 ⊥ 轴（`includeComp`）。上限 33 条。
- 筛选：`matchRate ≥ matchRateMin` 且 `maxDev ≤ maxDevTol`。
- 定序：`matchRate` 降 → `kind` 升 → `order` 升 → **再补确定性平局打破**（`dir` → `planeD` → `point` 字典序）
  ⇒ 满足头注「无并列歧义」。
- 限流：`maxCandidateNums`（0 ⇒ 16）按匹配率降序保留靠前者（截断的是最不像的那几个）。
- **确定性**：分箱网格**直接寻址**（桶号 = 格点线性下标 ⇒ 零哈希序依赖）、节点按号升序入桶、
  归约按节点号升序串行、`std::stable_sort` + 显式平局打破 ⇒ 同一网格多次探测逐位相同（用例已断言）。
- **匹配率口径**：已匹配**节点数** / 总节点数（面上节点自配对计入已匹配）⇒ 完美对称 = 1.0。
  头注写「匹配点对数 / 总节点数」：若按「对」计，完美镜像只有 0.5 ⇒ 恒低于 0.98 阈值 ⇒ 契约自相矛盾，
  故取「匹配节点数」口径（已登记为口径决定，见 §5-⑥）。
- 视图：指向**内核自有副本**（`s->cands`）⇒ 永不悬空；随网格销毁而失效（头注）。

### 2.3 `XfMesh_VerifySymmetry(mesh, cand, vt, breaks, cap, report)`
- **前置闸（候选不得自造）**：候选须与**本网格最近一次探测签发记录**逐字段相同
  —— **变换**（kind / order / planeD / dir[3] / point[3]）**与证据**
  （matchRate / maxDev / matchedPairs / totalNodes / brokenNodes）**都要相同** ⇒ 否则 `XF_BAD_PARAM`。
  调用方**拷贝**候选后传入仍合法（判据是**内容来源**，不是指针身份）。
- 几何侧自查 ⇒ `geometryPass`（节点集镜像）；语义侧由 `vt` 的 5 个回调给出。
- `itemPass[]`：`1` 通过 / `0` 不过 / `−1` 未注册（**未注册 ≠ 通过**）；回调报错 ⇒ 该项记 `0`
  （校验不过不是入口失败 ⇒ 仍返回 `XF_OK`）。
- `itemBreakNums[0]` 归几何侧（`XF_SYMCHK_NONE`）；`totalBreakNums` = 几何破坏 + 各项破坏之和；
  `writtenBreakNums` = 实际写入调用方缓冲的条数（受 `cap` 限制）。
- `keepPermille` = `1000 / 群阶`（四舍五入）：镜像 500、4 阶 250、8 阶 125 ⇒ 与头注一致。
- `parityState` **恒** `XF_SYMM_PARITY_UNVERIFIED`（L3 唯一可给出的值）。
- `XF_OVERFLOW` 是**唯一**「失败仍写出参」的码：`totalBreakNums > cap` ⇒ `XF_OVERFLOW`（报告已写）。
- `report == NULL` **合法**（头注「出参报告（可空）」）⇒ 返回 `XF_OK` 且不写报告；
  但 `report == NULL && breaks == NULL` ⇒ **无任何结论通道** ⇒ `XF_BAD_PARAM`。

### 2.4 `XfMesh_AskSymmetryBreaks(mesh, item, breaks, nums)`
- `breaks == NULL` ⇒ `XF_BAD_PARAM`；`item ∉ [0, XF_SYMCHK_COUNT)` ⇒ `XF_BAD_PARAM`。
- 尚未校验 ⇒ `XF_MESH_NOT_FOUND`（**不写出参**）；`nums` **可空**。
- 成功 ⇒ 只读视图（**按 `entityId` 升序**；留存清单按 `(item, entityId, kind, deviation)` 排序，
  后两键只是并列时的确定性平局打破 ⇒ 满足「升序、无并列」）。
- 几何侧清单取 `item = XF_SYMCHK_NONE`（头注「几何侧固定传 XF_SYMCHK_NONE」）。

---

## 3. 失败码逐项可达性（结论）

| 码 | 入口 | 触发条件 | 可达性 |
|---|---|---|---|
| `XF_BAD_PARAM` | Defaults | `opts == NULL` | ✅ 已测 |
| `XF_BAD_PARAM` | Probe | `cands==NULL` / `structSize` 门 / `maxCandidateNums<0` / `matchRateMin` 越界 / `maxDevTol` 非法 / 句柄非法 | ✅ 已测（出参哨兵不变） |
| `XF_BAD_PARAM` | Verify | `cand==NULL` / `report==NULL && breaks==NULL` / `cap<0` / `breaks==NULL && cap>0` / **候选非签发（变换或证据不符）** | ✅ 已测 |
| `XF_BAD_PARAM` | Ask | `breaks==NULL` / `item` 越界 | ✅ 已测 |
| `XF_MESH_NOT_FOUND` | Ask | 尚未校验 | ✅ 已测 |
| `XF_MESH_DEGENERATE` | Probe | 无节点 / 无单元 / 坐标跨度病态（`diag2` 非有限） | ⚠ **当前不可达**：`XfMesh_Create` 先拒 `nodeNums<1` / `elemNums<1` / 非有限坐标 ⇒ 属**防御分支** |
| `XF_OVERFLOW` | Verify | 破坏条目数 > `cap` | ✅ 已测（**仍写出参**） |
| `XF_OOM` | Probe | 分箱索引分配失败 / **状态表 32 槽耗尽**（≥29 个并存网格即触发，前序用例已占 4 槽） | ⚠ 未自动覆盖（可按上述配方加例） |

---

## 4. 实测读数（隔离副本 `.worktrees/symm-b3`，HEAD `9ab368b`）

配置：`cmake --preset dev`（Ninja，dev 构型，落在 `<worktree>/build/dev` ⇒ **不碰共享 `build/dev`**）。

| 项 | 命令 | 读数 |
|---|---|---|
| 编译（单目标） | `cmake --build build/dev --target xf_tests_mesh_symmetry -j 8` | `BUILD_RC=0`；**warning 行数 = 0**、error 行数 = 0 |
| 编译（全量 68 目标） | `cmake --build build/dev -j 16` | `BUILD_ALL_RC=0`；**warning 行数 = 0**、error 行数 = 0 |
| 测试 | `ctest --test-dir build/dev -R unit_mesh_symmetry --output-on-failure` | `1/1 Passed`，`CTEST_RC=0`，0.01 s |
| 断言 | `./build/dev/tests/xf_tests_mesh_symmetry` | `[MeshSymmetry] asserts=105 failed=0`，rc=0 |
| **全量 ctest**（隔离副本 = 集成后目标态：桩文件已删） | `ctest --test-dir build/dev --output-on-failure` | **102/103 通过**（`99% tests passed, 1 tests failed out of 103`，总耗时 326.60 s）；唯一红项 `gate_xref_anchor` = **基线已验证的既存红**（§4.1） |
| **阳性对照** | 另一副本 `.worktrees/symm-b3-neg`：**只留桩**（`Mesh/Symmetry/Stub.cpp`） | `BIN_RC=1`；`asserts=36 failed=20`；ctest `RC=8`（失败）⇒ **判据有牙齿** |

> 阳性对照的断言总数（36）少于正控（105）：桩恒返回 `XF_NOT_IMPLEMENTED` ⇒ 用例的早退分支被跳过 ⇒
> 断言链变短（**红的条数才是判据**）。

### 4.1 门禁逐条归因（**基线 = HEAD 原样副本 `.worktrees/symm-b3-base`**；基线列「—」= 该门禁未在基线上跑，只在本批副本上实测）

| 门禁 | 基线（HEAD 原样） | 本批隔离副本 | 归因 |
|---|---|---|---|
| lint（G3） | — | `RC=0`：258 文件 / **0 处** | ✅ 本批干净 |
| plancheck（G5/P00x） | — | `RC=0`：217 文件 / **0 处** | ✅ 本批干净 |
| depscan（G4） | — | `RC=0`：155 文件 / **0 处违规**（1 条 D003 软阈在 `include/XF/Solver`，与本批无关） | ✅ 依赖只向下 |
| `gate_stubcheck`（G11） | ✅ Passed | ❌ 红 → **删桩后 ✅ Passed** | 集成批动作（见 §6），已实测 |
| `gate_ghostapi`（G9） | ✅ Passed | ❌ 红（散落接缝声明 G905 / 反向幽灵 G901）→ **新增私有头后 ✅ Passed** | 本批已修 |
| `gate_deadopts`（G10） | ✅ Passed | ❌ 红（5 处 DO01：候选证据字段与 `deviation` 在 src/ 内「只写不读」）→ **按契约补读后 ✅ Passed** | 本批已修（见 §5-⑩） |
| `gate_orphan_cpp` | ✅ Passed | ✅ Passed | — |
| `gate_orphan_cpp_selftest` | ✅ Passed | ❌ 红（主树差集 1 = 桩文件未删）→ **删桩后 ✅ Passed** | 集成批动作，已实测 |
| `gate_xref_anchor` | ❌ **红（HEAD 本就红）** | ❌ 红 | **既存缺陷，非本批引入**（裁定 222 一脉的锚点漂移，需负责人另案处理） |
| `gate_bench_selftest` | ✅ Passed | ✅ Passed | — |

**归因方法**：另建**未改动**的 HEAD 副本跑同一批门禁 ⇒ 把「既有红」与「本批引入」分开（不做无基线的归因）。

---

## 5. 契约缺口（**如实登记，未改公共头**）

① **公共 L3 面无节点坐标访问入口**：`Mesh.h` 只有聚合值 `XfMesh_Bounds` ⇒ 匹配统计必须经**层内私有接缝**
`src/Mesh/Mesh/MeshInternal.h` 取坐标 ⇒ 公共面零变化，但 CMake 需加**私有包含路径**（`src/CMakeLists.txt`）。
② **单元集镜像不可判定**：网格不存单元族（冻结 `XfMesh_Create` 无族参数，连接表本批不解引用）⇒ `geometryPass` 只判**节点集**。
③ **面定向不可判定**：缝合前 `faceNums = 0`（无面）⇒ 头注「面定向是否成镜像」**未实现**。
④ **`XfSymmTransform` 无字段表达 ROT_MIRROR 的反射面** ⇒ 采用规范约定：反射面 **⊥ 轴**、`planeD` = 不变点沿轴坐标
（⇒ `XfSymmTransform` 仍满足头注「给足参数即可自行复算」）。
⑤ **候选定序的三键之外补充确定性平局打破**（`dir` → `planeD` → `point`）——头注要求「无并列歧义」，但三键不足以唯一确定。
⑥ **匹配率口径**取「匹配节点数 / 总节点数」（见 §2.2 的自洽性论证）。
⑦ **破坏节点 `deviation` 为上界**：取镜像点到**分箱 27 邻域内最近节点**的距离（≠ 全表精确最近距离）⇒ 大网格下偏松。
⑧ **拓扑世代闸未内建**：头注要求调用方比对 `XfMesh_AskGen`，但候选视图**不含世代戳** ⇒ 调用方无法从视图自证失效；
本层**不强制**（强制会误拒「只改编号、不改对称性」的重排）⇒ 登记为待裁定项。
⑨ **`report` 可空的组合表未由头给出**：实现取 `report==NULL` 合法（返回 `XF_OK`、不写报告）；
`report==NULL && breaks==NULL` ⇒ 无任何结论通道 ⇒ `XF_BAD_PARAM`。
⑩ **「候选不得自造」的判据扩到证据字段**：G10（`tools/deadopts.py`）判红「候选的证据字段在 src/ 内只写不读」
⇒ 按契约把「不得自造」实现为**变换 + 证据逐字段相同**（不是只比变换）⇒ 门禁转绿，且语义更强
（调用方无法自造一份好看的匹配率/偏差）。清单定序同时补 `kind`/`deviation` 平局键（满足「升序、无并列」）。

**行为决定（需负责人知悉）**：一次新的探测会**作废上次校验的清单**（状态表 `hasVerify` 复位）——
比头注「下一次校验会覆盖它」略紧；头注描述的是清单被覆盖，本层额外把「未校验」态复位（否则旧清单会被当成新网格的结论）。

---

## 6. CMake 片段（**供负责人在集成批粘贴**；主树 `src/CMakeLists.txt` 与 `tests/CMakeLists.txt` 未动）

`src/CMakeLists.txt`（L3 Mesh 段）：把 `Mesh/Symmetry/Stub.cpp` **换成**两个真实实现，
并**删除桩文件**（`gen_stub --check` 实测报「本文件应删除」⇒ 只摘构建行、不删文件 ⇒ G11 **与**孤儿门禁的
自检**双双红**，已实测）：

```cmake
    Mesh/Symmetry/SymmetryApi.cpp
    Mesh/Symmetry/SymmetryCore.cpp
    # （删除 Mesh/Symmetry/Stub.cpp：从本文件移除该行 **并** 删掉 src/Mesh/Symmetry/Stub.cpp）
...
target_link_libraries(xf_mesh PUBLIC xf_math xf_core)
target_compile_definitions(xf_mesh PRIVATE XF_LAYER=3)
# ⚠ 层内私有头的包含路径（同 L2 的 LinalgInternal.h 范式）：对称性核心经
#   `MeshInternal.h` 取节点坐标（公共面 Mesh.h 无坐标访问入口）⇒ 加 src/Mesh/Mesh
target_include_directories(xf_mesh PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Mesh/Mesh)
```

`tests/CMakeLists.txt`：

```cmake
add_executable(xf_tests_mesh_symmetry Unit/Mesh/TestSymmetry.cpp)
target_link_libraries(xf_tests_mesh_symmetry PRIVATE xf_mesh xf_core)
target_include_directories(xf_tests_mesh_symmetry PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Framework)
set(XF_TARGETS ${XF_TARGETS} xf_tests_mesh_symmetry CACHE INTERNAL "" FORCE)

add_test(NAME unit_mesh_symmetry COMMAND xf_tests_mesh_symmetry)
set_tests_properties(unit_mesh_symmetry PROPERTIES TIMEOUT 120)
```

---

## 7. 未决项与反向风险

- **未覆盖码**：`XF_OOM`（状态表 32 槽耗尽）无自动用例（配方见 §3）；`XF_MESH_DEGENERATE` 当前不可经公共 API 触发。
- **状态表固定容量** 32 槽（`static` 数组、零堆分配 ⇒ 视图不悬空）：≥33 个**并存**网格 ⇒ `XF_OOM`（硬编码，可调）。
- **留存清单上限 128 条/网格** ⇒ `Ask` 视图可能不完整（头注：条数以 `report` 为准）。
- **探测复杂度**：每候选 O(N) × 33 候选 ⇒ 千万节点级网格探测耗时高（本层无增量/缓存路径）。
- **线程**：`Probe` / `Verify` 为 ctx-confined 写路径（与 mesh 句柄表同款纪律）；读路径可并发只读。
- **既存红门禁**：`gate_xref_anchor` 在 HEAD 即红（基线实测）⇒ 与本批无关，但集成批若以「全绿」为准，需另案处理。
- **未提交**：按要求未 `git add` / `commit` / `push`；主树现有 3 个未跟踪 `docs/` 文件**非本批产物**；
  隔离副本（3 个 git worktree）已在证据收齐后移除。

---

## 负责人独立复核（2026-10-24 · 裁定 243）

> 本段由**负责人**追加（组员交稿的原始正文**逐字未改**）⇒ 复核结论与组员自报**不一致处**在此逐条标明。

### A. 独立复现（隔离 worktree · 不碰共享 `build/dev`）

| 项 | 读数 |
|---|---|
| 交付面（组员 → 负责人修补后） | `SymmetryCore.cpp` 299 → **315** 行 · `SymmetryApi.cpp` 300 → **308** 行 · `SymmetryInternal.h` **75** 行 · `TestSymmetry.cpp` 300 → **338** 行 |
| 隔离副本构建 | `CFG_RC=0` · `BUILD_RC=0` · **warning = 0 行** |
| 新套件 | **`asserts=118 failed=0`** rc=0（组员自报 **105** ⇒ **差 13**，其中负责人新增 **7** 条可逐条数 ⇒ **余 6 条未查清** ⇒ **以实测为准，不猜**） |
| 公共面 | `abi --check` rc=0 · 快照 **0.2.0 / 2688 行 / 2213 条** ⇒ **零漂移** |

### B. ★ 独立发现并修复的 3 处缺陷（组员**未自报**）

1. **`XfSymmVtable.structSize` 门缺失（P1 · 安全）** —— 冻结头 `include/XF/Mesh/Symmetry.h` 的该字段注释**明写「首字段，必须 == sizeof(XfSymmVtable)」**，而实现**只对 `XfSymmProbeOpts` 做了 structSize 门** ⇒ ⇒ 旧版 vtable ⇒ **越界读指针字段 + 调用垃圾函数指针** ⇒ ⇒ 已补门（`XF_BAD_PARAM` · **不写出参**）。
2. **破坏节点 `deviation` 报 `0.0`（P1 · 诚实性）** —— 「邻域内最近节点」口径在**邻域无任何节点**时把偏差置 `0.0` ⇒ ⇒ **最不对称的节点**偏差与「完美对称」**不可区分** ⇒ ⇒ 失真 ⇒ ⇒ 已改为**全表精确最近点**（顺带闭合组员缺口 ⑦「邻域上界」）。
3. **「证据字段伪造」未测（P2 · 覆盖缺口）** —— 组员 §5-⑩ 声称「变换 + 证据逐字段相同」，但测试**只改了变换字段** ⇒ ⇒ 已补 `fakeEv`（改 `maxDev`）+ `fakeEv2`（改 `matchedPairs`）两组断言。

### C. ★ 判别力证据（隔离副本 3 处突变 ⇒ 共 8 条断言变红）

| 突变 | 现象 |
|---|---|
| A1 去掉 `vt->structSize` 门 | **2 条红**（`badVt`「应拒」+「失败不写出参」）+ **1 条连带红**（`Trace().calls == 2` ⇒ 旧 vtable 被接受 ⇒ 多调一次回调） |
| A2 `Issued()` 只比变换 | **4 条红**（`fakeEv` / `fakeEv2` 各 2 条） |
| A3 不释放分箱网格 | **1 条红**（`live1 == live0` ⇒ 探测前后堆存活字节增量 ≠ 0） |

⇒ ⇒ **三组新断言全部有牙齿**（不是恒真）。零泄漏断言复用仓内既有计量基础设施（`src/Core/Service/Mem.cpp` 的 `NoteAlloc`/`NoteFree` 对称递减 ⇒ `XfMem_Stats` 的 `liveBytes` 是**真·存活字节**）⇒ **不新造量具**。
⚠ **恢复必须重编**：恢复基线后构建日志 `Building CXX object` = **3 行** ⇒ 「复绿」是**真绿**。
⚠ **缺陷 2 无自动阳性对照** ⇒ 现有用例不触发「邻域完全无命中」场景 ⇒ **登记为待补**，**不假装有**。

### D. ★ 组员 §4.1「`gate_xref_anchor` 既存红」的归因**不成立**

纯 HEAD worktree（**未接线 Symmetry**）跑 **ctest 注册的同实参** ⇒ **rc=0（绿）**；主树同实参 ⇒ **rc=0（绿）**；两边输出**逐字一致**（工具自报「一致 · 只登记不判红档 · 判红集合 = ∅」· 已上线批次范围内命中 0 处）⇒ ⇒ **既非既存红、也非本批引入** ⇒ ⇒ **不另案**。
⇒ **归因错误的机制 = 档位不一致**（极可能跑的是**全档**而非注册档）⇒ **纪律补充：「门禁归因必须用 ctest 注册的实参复跑」**。

### E. ★ 首跑 ctest 的红是**负责人自引入**的

首跑全量 ctest = **102/103**，唯一红 **`gate_ruling_ref`**（**不是**组员所称的 `gate_xref_anchor`）⇒ 归因：**接线注释里提前引用了尚未定义的「裁定 243」** ⇒ **悬空引用 ⇒ 判红** ⇒ ⇒ **落本裁定后复跑 = 103/103 全绿**。
⇒ **纪律：「先落台账再在代码/文档里引用裁定号」**（否则中间态即红）⇒ ⇒ **本裁定与实现/接线/队列结案同笔原子提交**。

### F. ★ 负责人自身的失真（如实登记）

① **首次 `Read` 返回的内容与磁盘不一致**（读出 `FreeGrid` 里无释放调用 ⇒ 一度判「**P0 内存泄漏**」）⇒ ⇒ 随后的 `edit` 因 old_string 不匹配**失败** ⇒ ⇒ **该失败恰好保护了文件**（否则会给组员的**正确**实现加一行多余注释并制造行号漂移）⇒ ⇒ 经**第二来源**（磁盘直读 + `sha256sum`）复核：磁盘上**一直有** `XfMem_Free(g.head);` ⇒ ⇒ **该「P0 泄漏」缺陷不成立**（组员原实现正确）⇒ ⇒ **纪律：凡据以决策的代码片段，必须用第二来源交叉核实；`edit` 的「找不到」是保护信号，不是障碍**。
② 门禁对照的**第一轮**踩了同类坑（纯 HEAD worktree 里 `build/` 不存在 ⇒ **重定向失败** ⇒ `XREF_BASE_RC=1` 其实是**重定向**的退出码、**不是**门禁的）⇒ ⇒ 「**据以决策的步骤必须显式检查退出码**」又一次生效。

### G. 待裁（**触及冻结头 ⇒ 须安静窗口单批 + ABI 核对 ⇒ 本轮不改**）

- **`matchRate` / `matchedPairs` 的口径与冻结头散文自相矛盾**：头注写「匹配率 = **匹配点对数** / 总节点数」+「`matchedPairs` = 匹配成功的**点对数**」⇒ ⇒ 按字面「点对」计，**完美镜像**只有 **0.5** ⇒ ⇒ **恒低于默认阈值 0.98** ⇒ ⇒ 「**完美对称的网格探测不到候选**」⇒ ⇒ **契约不成立** ⇒ ⇒ 采信组员的「**匹配节点数** / 总节点数」（**唯一自洽解读**）⇒ ⇒ **但头待改**（与 G1 / G2 / G6 同窗口）。
- **`XF_OOM` 无自动用例**（状态表 32 槽 ⇒ 第 33 个并存网格触发）⇒ **可达码却无测试** ⇒ 下一批补。
- **状态表 32 槽 vs Mesh 层槽位上限 4096** ⇒ **容量口径不一致**（本族短板）⇒ 登记。
- 组员 10 条契约缺口中的 **② 单元集镜像不可判定 · ③ 面定向不可判定 · ⑥ 口径矛盾 · ⑦ 偏差上界（已由负责人闭合）· ⑧ 拓扑世代闸未内建** 逐条登记于裁定 243 ⑩。

### H. 复算命令

```bash
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && cmake --preset dev && cmake --build build/dev -j 8'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && ./build/dev/tests/xf_tests_mesh_symmetry'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && ctest --test-dir build/dev --output-on-failure -j 8'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/orphan_src.py --root .'
wsl -e bash -lc 'cd /mnt/e/MiniMax/XF && python3 tools/ruling_ref_check.py'
```
