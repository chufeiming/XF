# 缺陷证据快照（Evidence）

本目录存放**已验证的代码快照与门禁自证**，用于在缺陷单与实现之间建立可追溯的证据链。

## 为什么需要它

L2 稀疏的实现在 `build/wip-linalg/` 下迭代（`build/` 被 gitignore），
一旦目录被清理，**已验证的修复会连同缺陷单一起丢失**——缺陷单说"修好了"，
但没人能再看到"修好的那一版"。

本目录是那条链的**证据端**：

| 文件 | 对应缺陷 / 门禁 | 内容 | 验证状态 |
|---|---|---|---|
| `Csr.symfix.cpp` | D-02-a | 对称存储隐式展开后的 CSR 实现 | T-a1/T-a2/T-a3 三条判据同时通过，误差 `0.000e+00` |
| `TestSparse.symfix.cpp` | D-02-a / D-02-d | 裁定后的稀疏测试（判据已按 D-02-d 裁定分层） | 历史快照（已被受管副本取代，见下） |
| `ghostapi_selftest.md` | **G9 幽灵 API 门禁** | 5 条规则（G901–G905）的自造反例与触发输出 | 判红 34 → **0**（23 处转为层内接缝） |
| `deadopts_selftest.md` | **G10 死选项门禁** | DO01/DO02/DO03 三条规则的反例、登记机制的可证伪性、15 条登记项的分类 | `--selftest` 退出码 **0**；`--strict` 退出码 1 |
| `l2_directsolve_spec.md` | **D-05 直解器契约** | L2 直解/Krylov 落地前的 14 条契约缺口、三方案对比、13 条用例设计、失败矩阵一致性检查 | 负责人已裁定（`docs/DEFECTS/D-05-…md` 裁定 1–6） |
| `probe_pred_expect.cpp` / `oracle_pred_fix.py` | D-03 谓词期望裁定 | 三处断言的独立 oracle（精确有理数）+ 实现探针双向对拍 | 448 断言 / 0 失败 |
| `probe_oper_sym.cpp` | D-02 OPER-SYM | 句柄级乘法与 Raw 级对拍（含非退化判据：改声明即回到半边乘积） | 14 条判据全过 |
| `nd_check.cpp` / `nd_exp3.cpp` | D-02 ND 剖分质量 | 分隔集结构探针（剩余集连通分量数）与跨规模 nnz(L) | 每层连通分量数 ≥ 2；8×8/12×12/16×16/20×20 全部优于 RCM |

## 与受管位置的关系

- `tests/Unit/Linalg/TestSparse.cpp` —— **受管副本**（入 git），与
  `TestSparse.symfix.cpp` 内容一致；**已接回构建**（队列项 `L2-ADOPT` 于
  2026-10-20 关闭，ctest 项 `unit_linalg_sparse`，1103 断言 / 0 失败）。
- `src/Linalg/{Sparse,Ordering,Oper,Precond}/*.cpp` —— **已接回构建**
  （`01 篇 §8`「实现未达标就不进构建」已满足：各自先过了自己的测试）。
- `src/Linalg/Eigen/Eigen.cpp` —— **仍在构建外**（特征判据未全过 ⇒ 公共入口
  暂由 `Linalg/Eigen/Stub.cpp` 承担，恒返 `XF_NOT_IMPLEMENTED`，**不伪装成功**）。
- `src/Linalg/LinalgInternal.h` —— **层内私有头**（不入 `include/` ⇒ 不进 ABI 快照），
  收容 23 个 L2 跨 TU 接缝声明。

## 纪律

快照**只作证据**，不是工作副本。任何修改都应落在**受管位置**（`src/`、`tests/`），
验证后再在此目录留下快照。**不要直接改快照文件。**
