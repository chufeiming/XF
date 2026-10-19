# 缺陷证据快照（Evidence）

本目录存放**已验证的代码快照**，用于在缺陷单与实现之间建立可追溯的证据链。

## 为什么需要它

L2 稀疏的实现在 `build/wip-linalg/` 下迭代（`build/` 被 gitignore），
一旦目录被清理，**已验证的修复会连同缺陷单一起丢失**——缺陷单说"修好了"，
但没人能再看到"修好的那一版"。

本目录是那条链的**证据端**：

| 文件 | 对应缺陷 | 内容 | 验证状态 |
|---|---|---|---|
| `Csr.symfix.cpp` | D-02-a | 对称存储隐式展开后的 CSR 实现 | T-a1/T-a2/T-a3 三条判据同时通过，误差 `0.000e+00` |
| `TestSparse.symfix.cpp` | D-02-a / D-02-d | 裁定后的稀疏测试（判据已按 D-02-d 裁定分层） | `bash tools/verify/run_l2.sh`：1103 断言 / 2 失败（AMD、COLAMD 带宽） |

## 与受管位置的关系

- `tests/Unit/Linalg/TestSparse.cpp` —— **受管副本**（入 git），与
  `TestSparse.symfix.cpp` 内容一致，由队列项 `L2-ADOPT` 负责最终接回构建。
- `src/Linalg/{Sparse,Ordering,Oper}/*.cpp` —— 尚未接回（`L2-ADOPT` 被
  D-02-B / D-02-F / OPER-SYM 阻塞）。按 `01 篇 §8`「实现未达标就不进构建」，
  未达标实现**不进** `src/`，因此此处只存快照，不进构建。

## 纪律

快照**只作证据**，不是工作副本。任何修改都应落在
`build/wip-linalg/`（工作副本）→ 验证 → 再同步回受管位置，
并在此目录留下新快照。**不要直接改快照文件。**
