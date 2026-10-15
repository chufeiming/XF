# L2 稀疏实现缺陷单（D-nn）— W1-O800 批次

> **状态**：待修。实现已移出构建，存于 `build/wip-linalg/`，**不进 SOURCES**。
> **判定依据**：`01 篇 §8`「实现未达标就不进构建」——宁可保持桩（行为诚实），
> 也不让一个跑不过自己测试的实现挂在构建里。

---

## D-01 排序入口在 Arena 上崩溃（阻断级）

**复现**：
```bash
g++ -std=c++20 -g -fsanitize=address -Iinclude -Isrc -Itests/Framework \
    tests/Unit/Linalg/TestSparse.cpp src/Linalg/Oper/Oper.cpp \
    src/Linalg/Ordering/Ordering.cpp src/Linalg/Sparse/Csr.cpp \
    src/Core/Service/Mem.cpp src/Core/Service/Status.cpp \
    src/Core/Service/Diag.cpp src/Core/Service/Handle.cpp -o /tmp/tsan
/tmp/tsan
```

**现象**：
```
==ERROR: AddressSanitizer: unknown-crash on address 0x...8000
WRITE of size 400 at 0x...8000 thread T0
    #1 XfArena_Calloc          src/Core/Service/Mem.cpp:335
    #2 ArenaCallocT<int>       src/Linalg/Ordering/Ordering.cpp:95
    #3 XfOrder_Create          src/Linalg/Ordering/Ordering.cpp:1214
    #4 CaseOrderingDeterminism tests/Unit/Linalg/TestSparse.cpp:465
Address 0x...8000 is a wild pointer inside of access range of size 0x190
```

**已排除的假设**（都做过对照实验）：

| 假设 | 对照 | 结果 |
|---|---|---|
| `XfArena` 被多个 TU 重复定义（ODR） | grep 全仓 `struct XfArena` | 仅 `Mem.cpp` 一处，排除 |
| `src/Math/` 下 E 组未验证文件引入符号冲突 | 链接 / 不链接 `src/Math/**` 两版对照 | **两次同样崩**，排除 |
| Arena 本身有缺陷 | 独立探针：`Create(16MB)` → `Alloc(400)` → `Calloc(400)` ×20 | **全部正常**，排除 |
| 尺寸计算溢出（`nn` 为垃圾值） | `n = 100` 时 `nn*sizeof(int32) = 400`，与崩溃写入的 400 一致 | 尺寸正确 |
| `XfCsr_PatternView` 未校验句柄 | 读实现：`Resolve(mat)==nullptr → XF_STALE_HANDLE` | 校验正确，排除 |

**剩余指向**：`Mem.cpp:335` 的 `memset(*out, 0, size)` 收到**野指针**，说明
`XfArena_Alloc` 返回的 `p` 非法。而 Arena 单独可用、尺寸正确 ⇒
**在"矩阵已从同一 Arena 分配、随后再从该 Arena 分配"的组合路径上失效**。

**下一步定位建议**（按性价比排序）：
1. 在 `Mem.cpp` 的 `ArenaTryAlloc` 里加断言 `a->head != nullptr`，
   确认是 arena 结构本身被写坏，还是 `a->head->capacity/used` 被越界写坏；
2. 用 ASan 的 `--detect-stack-use-after-scope` 重跑，怀疑**栈上 Arena 悬垂**
   （测试里 arena 是 `XfArena*` 堆分配，理论上不该——但若 `BuildMat` 内部
   有 `XfArena_Reset` 或局部 arena 逃逸，会呈现此形态）；
3. 检查 `Ordering.cpp` 是否对 arena 做了 `Reset`（`23 篇` 的纪律：Arena 只整体释放，
   **中途 Reset 会让此前发出的指针全部悬空**）——这与现象高度吻合：
   `BuildMat` 先分配矩阵，若排序实现内部对同一 arena 调了 Reset，
   则矩阵指针悬空，后续分配落到已释放块上。

> 假设 3 值得优先验证：它同时能解释"单独用 Arena 正常、组合用就崩"。

---

## D-02 测试自身未检查 `XfMat_CreatePattern` 的返回值

`tests/Unit/Linalg/TestSparse.cpp` 的 `BuildMat()` 直接忽略
`XfMat_CreatePattern(...)` 的返回值，`mat` 失败时仍是 `XF_HANDLE_NULL`。

**违反**：`00 篇 §6`「API 边界校验……非法输入一律结构化错误码」对应的**调用侧**义务——
XF 的测试同样必须判码。这不是风格问题：它让"矩阵创建失败"被后续的
段错误掩盖，真因与症状之间隔了一层。

---

## D-03 CMake 对 `src/Math` 用 GLOB（临时措施）

并发写入（失败的子智能体延迟落盘）导致显式文件列表频繁失效，
表现为「CMake Generate 失败」把一次写入事故放大成整仓不可构建。
现改为 `file(GLOB_RECURSE ... CONFIGURE_DEPENDS ...)`。

**代价**：新增文件需重新配置；**可审查性下降**（不再逐文件列出）。
**撤销条件**：并发写入彻底结束后改回显式列表。
