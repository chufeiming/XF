# Wave 1 未验收产出快照（2026-10-25 排除批 · 裁定 269）

> **这 5 个文件是「未验收的产出」，不是可构建的实现。**
> ⚠ **它们不在任何 CMake 目标内** ⇒ 编译面不受影响 ⇒ 主树保持绿。
> ⚠ **它们在 Wave 1 收口时被排除出提交**，理由与实测读数见
> `docs/DEFECTS/D-10-dense-rulings.md` 的**裁定 269**。
> ⚠ **续派时的第一步** = 从本目录取回起点 ⇒ **不要从 `build/` 取**
> （`build/` 会被清理 ⇒ 放在那里的件会**永久丢失** ⇒ 这正是本快照存在的原因）。

## 文件与实测状态（2026-10-25 负责人主树读数）

| 文件 | 字节 | 状态 | 已知缺陷 |
|---|---|---|---|
| `src/Elem/Beam/BeamCore.cpp` | 13703 | 梁族实现侧 | `BuildFrame` 不读 `XfElemGeom.dim` / `.thick` ⇒ `deadopts` DO01 判红 2 处 |
| `src/Elem/Beam/BeamVTable.cpp` | 7340 | 梁族 vtable 侧 | 7 个 `XfBeam_*` 槽位实现**无任何头声明** ⇒ `ghostapi` G901 反向幽灵 7 处 + G905 散落接缝 1 处 + G904 内部符号外泄 1 处 |
| `tests/Unit/Elem/TestBeam.cpp` | 51362 | 梁族测试侧 | `asserts=173 failed=14`（多单元挠度**为负** · 收敛率 −3.035 / −0.878 / −2.815；Timoshenko 短粗梁 `got≈0`（−6.39e-10 vs 解析 1.252108e-06）） |
| `src/Mesh/Sew/Sew.cpp` | 24980 | 缝合族实现侧 | lane **零交付报告** ⇒ 未达交付断言 |
| `tests/Unit/Mesh/TestSew.cpp` | 14896 | 缝合族测试侧 | 同上 |

## 判据（原样保留，**一条未改、一条未放宽**）

梁族（`docs/DEFECTS/evidence/elem_beam_contract_proposal.md` §6 的 BM-1…BM-6）：
- BM-2 收敛率 **≥ 3.5** · BM-3 相对偏差 **≤ 5e-2** · BM-4/BM-5 **1e-12** · BM-6 收敛率 **≥ 1.8**
- 块路径 **≡** 稠密路径（共用判别器；发现缺陷在对侧必须停下报告）
