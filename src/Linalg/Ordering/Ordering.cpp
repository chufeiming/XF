/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *----------------------------------------------------------------------------
 *  文件:   Ordering.cpp
 *  模块:   linalg（L2） / ordering（填充缩减排序）
 *  职责:   自然序 / RCM / ND / NDS / AMD / AMDe / CAM 的**确定性**实现、
 *          置换零拷贝视图、填充与带宽统计、位级指纹、排序施加与填充满限
 *          （`txt/XF/04_线性代数与稀疏求解设计.md §5`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *----------------------------------------------------------------------------
 *  说明:
 *      **确定性是本文件的全部约束，不是优化目标**。标准 AMD/COLAMD 实现
 *      普遍用哈希表查表，同度数节点的遍历顺序依赖哈希桶布局 ⇒ 同一图在不同
 *      运行（ASLR、堆布局）下给出不同排序 ⇒ nnz(L) 与消元序不同 ⇒ 结果
 *      逐位不同（`Ordering.h` 文件头）。XF 的取舍是：
 *
 *      · **单线程**：本文件无线程 API、无 `omp 编译指示`；
 *      · **无哈希**：全部邻接用共享池 + 行内升序整数数组，直接下标访问；
 *      · **整数键最小堆**：`Heap` 是自写二叉堆，键为打包的
 *        `(degree << 32) | index`。比较是**整数全序**且**无同键**
 *        （`index` 唯一），故弹出序列唯一。⚠ 刻意**不用**
 *        `std::priority_queue`：它没有可审计的平局策略，任何浮点 tie-break
 *        都会把比较顺序变成库实现细节（`Ordering.h` 纪律）。
 *      · **无浮点**：排序全程整数；浮点只出现在最终的带宽/填充统计里。
 *
 *      **填充估计给的是精确值**：`nnzFactorEst` 由 `XfCsr_SymbolicAnalyze`（消元树 +
 *      列计数）算出**符号分解后的精确 nnz(L)**，它是估计的上界，与 `fillLimit` 同口径。
 *
 *      **诚实边界（三条，均不影响解的正确性）**：
 *      ① 本实现的 AMD 是**显式最小度**（商图邻居集被显式展开为升序数组），含稠密行
 *         封顶近似，但**不含** aggressive absorption 与 variable/element 的稠密行加权
 *         ⇒ 同构型图的填充分组比完整 AMD 略差。
 *      ② ND 的分隔集取**子图内** BFS 的**层集合**（层集合是子图的顶点割 ⇒ 去掉它后
 *         剩余集**必然**分成 ≥2 个连通分量），并**按连通分量再分** ⇒ 剖分质量与教科
 *         书 ND 同量级（10×10 五点 Laplacian：nnz(L) 758，自然序 1009，教科书几何
 *         二分 834），终止性仍由「剩余集严格变小」保证。⚠ 它的**带宽**仍 ≫ 自然序：
 *         嵌套剖分的带宽 Θ(n) 是定义性代价（缩带宽是 RCM 的职责）。
 *      ③ CAM 为「AMD 序上的消元树后序遍历」，省掉 CAM 的质量消除与吸收。
 *      ⇒ 排序只影响**填充与时间**，不影响解的正确性；解的正确性由直解层单独对账。
 *----------------------------------------------------------------------------
 *  依赖:   linalg/ordering、linalg/sparse、core/status、core/mem、core/diag
 *  导出:   XfOrder_Create、XfOrder_AskPerm、XfOrder_MapRow、XfOrder_Apply、
 *          XfOrder_AskStats、XfOrder_AskFingerprint、XfOrder_EstimateFill
 *  不变量: perm 是双射；invPerm[perm[k]] == k；同一 (模式, kind, opts) 的
 *          置换逐位相同
 *  线程:   Create/Apply 为 ctx-confined；Ask* 为 immutable 只读
 *----------------------------------------------------------------------------
 *  变更:
 *      2026-10-12  rev1  实现（G 组阶段 2：RCM/ND/NDS/AMD/AMDe/CAM + 统计）
 *      2026-10-16  rev2  修 `BuildSymGraph`：行计数按**真实度数**（出边 + 入边）
 *                        两趟统计再填充。原按出度计数 ⇒ 下三角存储时 `cursor`
 *                        越界 ⇒ RCM 被拒（重复节点）或 BFS 段错误（越界节点）
 *      2026-10-19  rev3  **D-02-e 修缺陷：`XfOrder_Apply` 恒返回 XF_BAD_PARAM**。
 *                        根因：对称分支把每条记录**写了两份**（下三角 + 镜像），
 *                        条目数变成 `2·nnz − 对角数`，与矩阵持有的 `nnz` 不符
 *                        ⇒ 末尾的 `acc != nnz` 判据必然触发。修法：对称存储
 *                        只保留下三角 ⇒ 重排后落在上三角的条目**归位**到下三角
 *                        （值不变，对称 ⇒ A[oldRow][oldCol] ≡ A[oldCol][oldRow]）。
 *                        归位后条目数**恒等于 nnz**（每条无向边在任意置换下
 *                        恰好贡献一个下三角条目）。
 *      2026-10-19  rev4  **AMD/COLAMD：商图受影响集补齐 N(pk) + 剔除自环**
 *                        （D-02-d 根因的第二半）。`Adj::Init` 把矩阵对角线
 *                        从对称图里剔掉（自环 ⇒ 最小度的度整体 +1，且角点
 *                        度是 3 而非教科书值 2）；主循环的受影响集改为
 *                        **显式**取 N(pk) ∪ E(pk)，不再依赖「自环在位 ⇒
 *                        N(pk) ⊆ E(pk)」这一**巧合**。后果：矩阵**不存对角
 *                        元**时（探针变体 B）原先 pk 不会被从邻居的行里删掉
 *                        ⇒ 行里残留已消元节点 ⇒ 度被永久高估 ⇒ 消元序失准；
 *                        改后与独立参考实现逐阶一致（100/100 步零分歧）。
 *                        ⚠ 带宽 96 仍 ≫ 自然序 10：**最小度不缩带宽**
 *                        （冻结头 `Ordering.h:76` 已把 RCM 定为「带状/规则
 *                        网格快速路径」），AMD 的判据应按填充方向性给。
 *      2026-10-19  rev5  **ND 剖分去退化**（D-02-f 根因修复）。原实现的
 *                        `FindSeparator` 走**整张图**做 BFS ⇒ 层号是全图距离
 *                        ⇒ 选中的层可能整体落在子图外、或已被上层取走 ⇒ 按
 *                        `isSep` 过滤后**分隔集为空** ⇒ 命中「分隔集为空 ⇒
 *                        整块退回 RCM」的兜底分支 ⇒ **96% 的节点退回 RCM**
 *                        （ND 退化成「4 个角点 + 一次 RCM」），且**从来没有
 *                        左右子域**（每层剩余集连通分量数恒为 1）。
 *                        修法三处：① `FindSeparator` 改为**子图内** BFS ——
 *                        层集合是子图的**顶点割**（子图内边的两端层号差 ≤ 1
 *                        ⇒ 「层号 < L」与「层号 > L」之间无边 ⇒ 两侧必非空
 *                        ⇒ 剩余集必分成 ≥2 个连通分量）；② 选层准则改为
 *                        「两侧各 ≥ 1/4 的**平衡**层中取**分隔集最小**者，
 *                        无平衡层则取最平衡层」——**不再**退回整块 RCM；
 *                        ③ `NdRec` 把剩余集**按连通分量**重排为连续段并逐段
 *                        递归 ⇒ 真正的左右子域（分隔集仍最后消元）。
 *                        另：叶子阈值 `max(24, 1.5·√n)` → `max(8, √n)`（原下限
 *                        使 n ≲ 256 几乎不剖分；同一矩阵上教科书几何二分在
 *                        叶子 24 下也有 912，要进 834 必须叶子 ≤ 12）。
 *                        后果（10×10 五点 Laplacian）：ND 的 nnz(L) 979 → **758**
 *                        （自然序 1009；同矩阵教科书几何二分 834），指纹
 *                        0xce69f903193f8ce5 → 0xc83c137b135bb945（**排序基线变更**，
 *                        100 次仍逐位相同）；RCM/NATURAL/AMD/COLAMD 的指纹与
 *                        nnz(L) **逐字不变**。
 *      2026-10-20  rev6  **ORDER-EXTDEG：兑现 `XfOrderingOpts.externalDegNums` 的
 *                        长度语义**（公共头承诺「`externalDeg` 非空时须 == 矩阵阶
 *                        数」，实现里此前是**占位** `if (extDeg != nullptr) { (void)0; }`
 *                        ⇒ 长度从未被校验）。修法：读 `opts->externalDegNums`，在
 *                        **阶数已知且任何分配之前**校验「非空 ⇒ 长度 == 阶数」，
 *                        不符则返回 **XF_BAD_PARAM 且不写出参**（失败零副作用）。
 *                        ⚠ 这是**契约兑现**而非新增限制：公共头是冻结的、承诺是对的，
 *                        欠账在实现。⚠ 判据**不按 kind 分支**（承诺以「指针非空」为
 *                        条件）；`externalDeg == nullptr` 时不校验（契约未约束）。
 *                        ⚠ **合法路径逐位不变**：长度相符时排序代码路径一字未改 ⇒
 *                        全部排序族的指纹 / nnz(L) / 带宽与改动前**逐位相同**。
 *      2026-10-20  rev7  **顺带修 `OrderAmdLike` 成功路径漏释放 `nbrs`**（同文件
 *                        内既有缺陷，与 rev6 无关）：`nbrs`（N(pk) 的快照缓冲，
 *                        cap = n+1）此前**只在分配失败路径**被释放，成功路径漏掉
 *                        ⇒ 每次 AMD/AMDe/CAM 排序泄漏 (n+1) 个 int32（3D 规模
 *                        n=10⁶ 时每次调用泄漏 ≈ 4 MB）。ASan 实测：10×10 网格
 *                        204 次排序泄漏 91456 B / 204 次分配（改动前后**同样存在**，
 *                        故与 rev6 无关）；本 rev 后 LSan 归零。⚠ 释放点在消元
 *                        循环之后，`nbrs` 彼时不再被使用 ⇒ 数值结果**逐位不变**。
 *      2026-10-20  rev8  **ORDER-ESTFILL：AMDe 的填充预估与真分解同口径**
 *                        （公共头 `Ordering.h:231` 承诺「opts 须与随后
 *                        `XfOrder_Create` 同口径」，实现里 `XfOrder_EstimateFill`
 *                        的 AMDe 分支调的是 `OrderAmdLike(&g, nn, nullptr, …)`
 *                        ⇒ **外部度被丢弃** ⇒ 预估 ≡ 普通 AMD ⇒ 对 AMDe
 *                        **系统性低估填充**）。
 *                        修法：预估入口的 AMDe 分支**与 `XfOrder_Create` 的 AMDe
 *                        分支逐行同形**（同一个 `BuildSymGraph` 的图、同一个
 *                        `OrderAmdLike`、同一份 `opts->externalDeg`）⇒ 预估与
 *                        实际**同口径**（XF 实现内**逐位相等**）。
 *                        ⚠ 实测（探针，10×10 网格 n=100 / 6×6×6 网格 n=216，
 *                        **非均匀**外部度）：修前 est 656 / 3218（≡ AMD）而实际
 *                        696 / 3933 ⇒ 低估 5.8% / 18.2%；修后 est ≡ 实际。
 *                        另：预估入口**先校验外部度长度**（非空 ⇒ 长度 == 阶数），
 *                        错配 ⇒ **XF_BAD_PARAM 且不写出参**（与 Create 同一
 *                        判据；否则本入口会**自己**越界读长度不足的数组）。
 *                        ⚠ **其余族逐位不变**：本 rev 只改 AMDe 分支的 `extDeg`
 *                        取值来源，其余族的调用参数与代码路径**一字未改** ⇒ 指纹 /
 *                        nnz(L) / 带宽 / 置换校验和逐位相同（探针对拍实测）。
 *                        ⚠ **负路径有变**（**新增**拒绝）：非 AMDe 族带一个**长度
 *                        不自洽**的外部度数组时，预估入口现在也返回 XF_BAD_PARAM
 *                        （此前静默忽略该数组）——这是**与 Create 对齐**（Create
 *                        本就拒），不是放宽判据；成功路径的数值**一字未变**。
 *                        ⚠ **「预估 vs 实际」的可对账口径**：预估与真分解走**同一条
 *                        路径**（同一建图、同一排序、同一份 `opts.externalDeg`、
 *                        同一个 `XfCsr_SymbolicAnalyze`）⇒ 在 **XF 实现内**两者
 *                        **逐位相等**（不是近似、不是另一套模型）⇒ 预估**永不低估**。
 *                        但它**不是跨实现的承诺**：公共头 `Ordering.h` 的「不同实现
 *                        nnz(L) 之比 1.2–1.5」那条口径**仍然成立**（那是**别的
 *                        实现**的数）⇒ 容量规划仍须乘余量与 `memoryLimitBytes` 比。
 *      2026-10-20  rev9  **ORDER-OPTS：两个「读了不用」选项的处置**（同族：
 *                        `externalDegNums` 的长度承诺欠账的剩余两笔）。
 *                        ① **`coarsenRatio` ⇒ 显式拒绝**（不再静默接受）：原实现
 *                           `(void)coarsen;` ⇒ **越界值（0/1/−0.5/2/NaN）被静默
 *                           接受**。现在：入口校验 ⇒ 越界与「合法但未实现」的
 *                           非默认值都 ⇒ **XF_BAD_PARAM**，且**判在任何分配之前**
 *                           ⇒ 失败**零副作用**（出参未写、Arena 未动、图未建）。
 *                           ⚠ **零值 = 未设置**（零初始化的版本化结构体的常规
 *                           写法）⇒ 取默认 0.1（否则一次无害的零初始化就会把
 *                           排序打死——既有测试正是这么构造 opts 的）。
 *                           ⚠ **粗化本身仍未实现**：XF 的 ND/NDS **不含图粗化
 *                           步骤**（无商图、无置换提升）⇒ 接受一个不会被消费的
 *                           粗化比 = 留一个假旋钮 ⇒ 只接受默认；消零条件见交付
 *                           说明（公共头注释由负责人定稿）。
 *                        ② **`deep` ⇒ ND/NDS 真实现**（不再是空气）：`deep=1`
 *                           ⇒ 额外跑一遍**更深的剖分**（ND 叶子阈值减半）⇒ 再以
 *                           **实测 nnz(L)**（`XfCsr_SymbolicAnalyze`，与
 *                           `XfOrderStats.nnzFactorEst` 同口径）**仲裁**取小者
 *                           ⇒ 「允许更久的排序换更少填充」是**构造保证**（deep=1
 *                           的填充恒不劣于 deep=0），不是期望。实测（探针）：
 *                           10×10 网格 nnz(L) 758 → **707**（−6.7%，带宽
 *                           95 → 93）、6×6×6 网格 3336 → **3233**（−3.1%）；
 *                           指纹 0xc83c137b135bb945 → 0x864fc320e2635245。
 *                           ⚠ **其余族显式拒绝** `deep=1`（XF_BAD_PARAM，不静默
 *                           忽略）：AMD/AMDe/COLAMD 是显式最小度（无质量消除/
 *                           吸收、无前瞻），RCM 的目标量是带宽、NATURAL 按定义
 *                           不排序 ⇒ 这些族没有「更久换更少填充」的实现路径。
 *                        ③ **族内调度收进共用实现** `OrderDispatch`：`Create` 与
 *                           `EstimateFill` 走**同一份代码** ⇒ 预估与实际同口径
 *                           （ORDER-ESTFILL 修的是「AMDe 分支丢外部度」，本次把
 *                           它收进共用实现 ⇒ 今后新增分支只需改一处）。
 *                        ⚠ **其余族逐位不变**：默认 opts 下 7 族的指纹 / nnz(L) /
 *                           带宽 / 置换校验和**逐字节相同**（探针改前改后对拍）；
 *                           `deep=0` 的代码路径一字未改。
 *      2026-10-20  rev10 **ORDER-SYMGRAPH：修 `BuildSymGraph` 压缩趟「改了偏移却
 *                        不搬数据」的根因**（D-08 裁定 18 立的缺陷单）。
 *                        根因：压缩趟把 `off[i]` 改写成「压缩后」的位置（`off[i]=w`），
 *                        而 `Unique` 是**原地**去重 ⇒ **去重后的邻接仍留在原位
 *                        `b_i`** ⇒ 下游 `GraphRow(g,i)` 读到的区间与行 i 的真数据
 *                        **错位** ⇒ 图被重复边污染。
 *                        触发条件（精确）：**存储模式里同时含 (i,j) 与 (j,i)**
 *                        （对称矩阵按**全存储**存放）⇒ 每行必有重复邻居 ⇒ 必然
 *                        错位。XF 契约内（对称矩阵只存下三角）**不触发** ⇒ 是
 *                        **鲁棒性缺陷**而非当前正确性缺陷。
 *                        后果：RCM 出**非双射**置换 ⇒ 命中 `XfOrder_Create` 末尾的
 *                        **双射校验**（`invPerm[perm[k]]` 去重检查）⇒
 *                        `XF_LINALG_ORDER_REJECT`；ND/NDS 的拒绝点
 *                        **另在** `k != n`（置换没写满）⇒ 状态码相同、归因不同。
 *                        修法：压缩趟**把去重后的邻接搬到前部**（重排 + 更新
 *                        偏移）⇒ 根因修好，**双射自然成立**；**不是**绕过双射
 *                        校验、**不是**在族里加特判。
 *                        ⚠ **搬移方向恒为左移**（`w ≤ b_i`）⇒ 用 `memmove`
 *                        （源/目标可能重叠）；目标区整体落在本行原区间内 ⇒
 *                        不覆盖尚未处理的行。
 *                        ⚠ **既有黄金基线逐字节不变**：契约内（下三角 / 上三角 /
 *                        标准稀疏输入）每行**零重复** ⇒ `u_i == deg_i` ⇒
 *                        `w_i == b_i` ⇒ 搬移是**恒等**操作 ⇒ `adj` 缓冲与
 *                        全部族的指纹 / nnz(L) / 带宽 / 置换**逐位不变**
 *                        （探针改前改后对拍）。
 *                        ⚠ **新增的合法输入**：全存储下 RCM / ND / NDS 由
 *                        `XF_LINALG_ORDER_REJECT` 转为 `XF_OK` 且置换是 `[0,n)`
 *                        的**排列**；AMD / AMDe / COLAMD 在全存储下**仍合法双射**
 *                        （不回归）。新口径的用例见 `tests/Unit/Linalg/
 *                        TestOrdering.cpp`（只**新增**用例，未改既有断言）。
 *      2026-10-21  rev11 **ND-ISOLATED-DEGEN：含孤立点的图上 ND 整块退化为 RCM**
 *                        （D-10 裁定 121 立的缺陷单）。
 *                        根因：`FindSeparator` 的 BFS **起点取「度最小者」** ⇒ 在含
 *                        孤立点（子图内度 0）的图上**必然命中孤立点** ⇒ BFS 只覆盖
 *                        它自己 ⇒ 层集合只有一层 ⇒ 没有「两侧非空」的层 ⇒
 *                        `sepLen = 0` ⇒ `NdRec` 走「**整块退回 RCM**」的兜底 ⇒
 *                        **ND 的置换与 RCM 逐位相同**（嵌套剖分整块退化）。
 *                        修法三处（**只影响含不可分点的那条路径**）：
 *                        ① 起点改取「**度 ≥ 1** 的顶点里度最小者」（平手仍取节点号
 *                        最小）——**孤立点不再当起点**；无孤立点时「度 ≥ 1 里的
 *                        最小度」≡「全体最小度」⇒ 起点**逐位相同**。
 *                        ② 覆盖分量只有 2 个顶点（起点落在一条**孤立边**里 ⇒
 *                        层数 = 2 ⇒ 无「两侧非空」的层）时，取**起点自身**作分隔集
 *                        （它在覆盖分量里是叶子）⇒ 不再返回空分隔集。
 *                        ③ `NdRec` 的「分隔集为空」一支**不再整块退回 RCM** ⇒ 改为
 *                        **逐点剥离**（每个孤立点单独作叶子并入结果；它没有邻居 ⇒
 *                        消元它不产生填充 ⇒ 位置不影响 nnz(L)）。
 *                        ⚠ **非退化路径零漂移**：①② 只在「整张图含孤立点」或「顶层
 *                        起点落在 2 顶点分量」时改变行为——递归的每一段都是**连通
 *                        分量** ⇒ 段内顶点度 ≥ 1（段长 ≥ 2）⇒ 段长 1 走 `LeafRcm`
 *                        ⇒ **除顶层外不可能遇到孤立点**。⇒ 10×10 五点 Laplacian 的
 *                        7 条指纹 / `nnzLs[7]` / `bws[7]` **逐位不变**（探针对拍）。
 *                        ⚠ **保证范围（如实登记）**：「真实二分」在**含孤立点的图**上
 *                        **不成立**（孤立点不可分）⇒ 公共头的保证散文需相应补注
 *                        （**公共头是冻结的** ⇒ 补注申请见交付报告，由负责人放行）。
 *============================================================================*/
#include "XF/Linalg/Ordering.h"
#include "XF/Core/Diag.h"
#include "XF/Core/Handle.h"

// 层内接缝的声明**唯一事实源**（私有头：层内可见，刻意不进公共面）。
// 定义见 Sparse/Csr.cpp；本文件只消费，不另存副本。
#include "LinalgInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

// ── 本层内部接口（定义于 Sparse/Csr.cpp；不在公共头中）────────────────────
// ⚠ **本文件不再复制接缝声明**：同一签名曾在此与 `Oper.cpp` 各存一份 ⇒
//   返回类型/参数类型漂移时 C++ 的 ODR 违规通常不报错，只在链接期偶发暴露。
//   现统一取自上方 include 的私有头。

namespace {

/// 类型化分配薄壳：`XfMem_Alloc(size, void**)` 在 C++ 下不接受 `int32_t**`
/// 的隐式转换。本薄壳是**唯一**做该转换的地方（与 `Sparse/Csr.cpp` 同款），
/// 故「哪些分配是临时的」一眼可查，也避免了 `reinterpret_cast` 散落各处。
template <typename T>
XfStatus AllocT(size_t count, T** out)
{
    void* p = nullptr;
    const XfStatus st = XfMem_Alloc(count * sizeof(T), &p);
    if (st == XF_OK) {
        *out = static_cast<T*>(p);
    }
    return st;
}

/// Arena 的类型化零初始化分配（XfArena_Calloc 同样是 void** 形参）
template <typename T>
XfStatus ArenaCallocT(XfArena* arena, size_t count, T** out)
{
    void* p = nullptr;
    const XfStatus st = XfArena_Calloc(arena, count * sizeof(T), &p);
    if (st == XF_OK) {
        *out = static_cast<T*>(p);
    }
    return st;
}

// ── 排序选项的有效性（ORDER-OPTS）─────────────────────────────────────────
/// 粗化比的默认取值（公共头 `Ordering.h` 的字段注释：默认 0.1）。
constexpr double kDefaultCoarsenRatio = 0.1;

/// 粗化比（`XfOrderingOpts.coarsenRatio`）是否被接受。
/// ⚠ **零值 = 未设置**：零初始化的版本化结构体（`memset` 后只填 `structSize`）
///   是调用方的常规写法 ⇒ 0 视为「未设置」⇒ 取默认 0.1。**这不是**放行越界值：
///   有效取值恒为默认 0.1。
/// ⚠ **越界即拒**（公共头 `Ordering.h` 承诺「须 ∈ (0,1)」）：∉ (0,1)（含 NaN）
///   ⇒ XF_BAD_PARAM。原实现是 `(void)coarsen;` ⇒ **越界值被静默接受**。
/// ⚠ **非默认的合法值也拒**：XF 的 ND/NDS **不含图粗化步骤**（无商图、无置换
///   提升）⇒ 接受一个不会被消费的粗化比 = 留一个假旋钮（调用方会以为它有用）。
///   ⇒ 显式拒绝（XF_BAD_PARAM），消零条件见交付说明。
bool CoarsenRatioAccepted(double r)
{
    if (r == 0.0) {
        return true;                        // 未设置 ⇒ 默认
    }
    if (!(r > 0.0 && r < 1.0)) {
        return false;                       // 越界 / NaN（NaN 的比较恒为假）
    }
    return r == kDefaultCoarsenRatio;       // 只接受默认（粗化未实现）
}

/// `deep` 是否被当前算法族支持。
/// ⚠ **判据在入口就做**（任何分配之前）⇒ 拒绝时**零副作用**（Arena 未动、
///   图未建、排序未跑、出参未写）。
///   deep=0：全族支持；deep=1：**仅 ND/NDS**（XF 里唯一有「剖分深度」这一
///   质量/时间旋钮的族）；其余取值：未定义 ⇒ 拒。
bool DeepSupported(int32_t kind, int32_t deep)
{
    if (deep == 0) {
        return true;
    }
    if (deep != 1) {
        return false;
    }
    return (kind == XF_ORDER_ND || kind == XF_ORDER_NDS);
}

// ── 内部句柄 ──────────────────────────────────────────────────────────────
/// `XfOrdering` 的布局私有形态
struct OrdImpl {
    XfArena*  arena;
    int32_t*  perm;          ///< perm[new] = old
    int32_t*  invPerm;       ///< invPerm[old] = new
    int64_t   n;
    int64_t   nnzInput;
    int64_t   nnzFactorEst;
    int64_t   bandwidth;
    int64_t   bandwidthNat;
    uint64_t  fingerprint;
    int32_t   identity;
    int32_t   kind;
    int32_t   pad0;
};

/// 句柄 → 内部对象。
/// ⚠ `XfOrdering` 在公共头里是**不完整类型**（只有前向声明），故调用方能
///   提供的只有「一个存放句柄的槽位」。因此槽位里放的是**指向 OrdImpl 的
///   指针**，而不是 OrdImpl 本身。
///   ⚠ 症状与真因隔了两层：把「槽位地址」当成「对象地址」时，小结构也照样
///   跑，只在读 `fingerprint` 等尾部字段时越界——ASan 报的是栈缓冲区溢出，
///   真因却在句柄解包。
OrdImpl* ResolveOrd(const XfOrdering* o)
{
    if (o == nullptr) {
        return nullptr;
    }
    const void* slot = static_cast<const void*>(o);
    void* impl = nullptr;
    std::memcpy(&impl, slot, sizeof(void*));
    return static_cast<OrdImpl*>(impl);
}

// ── 确定性整数工具 ───────────────────────────────────────────────────────
void SortAsc(int32_t* a, int32_t len)
{
    if (len < 2) {
        return;
    }
    if (len > 48) {
        std::sort(a, a + len);
        return;
    }
    for (int32_t i = 1; i < len; ++i) {
        const int32_t v = a[i];
        int32_t j = i - 1;
        while (j >= 0 && a[j] > v) {
            a[j + 1] = a[j];
            --j;
        }
        a[j + 1] = v;
    }
}

int32_t Unique(int32_t* a, int32_t len)
{
    if (len < 2) {
        return len;
    }
    int32_t w = 1;
    for (int32_t i = 1; i < len; ++i) {
        if (a[i] != a[w - 1]) {
            a[w++] = a[i];
        }
    }
    return w;
}

/// 升序节点表中是否含 `v`（二分）。
/// ⚠ 本文件的顶点表**恒为严格升序**：根表按 `verts[i] = i` 构造，`restBuf`
///   只做「保序筛选」⇒ 任何子集仍升序。这是「子图成员判定」能在 O(log cnt)
///   内完成、且**无需每次 O(n) 清零**的依据（清零会让 O(n²) 的递归变成瓶颈）。
bool InAsc(const int32_t* a, int32_t len, int32_t v)
{
    int32_t lo = 0;
    int32_t hi = len - 1;
    while (lo <= hi) {
        const int32_t mid = lo + ((hi - lo) >> 1);
        if (a[mid] == v) {
            return true;
        }
        if (a[mid] < v) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return false;
}

/// 两升序数组的并（去重）。`cap` 为输出缓冲容量（超出即截断——调用方保证足够）。
/// ⚠ **`out` 不得与 `a` 或 `b` 别名**：归并会写 `out[w]`（`w` 可达 `i+j`），
///   而 `a[i]`/`b[j]` 可能尚未读出 ⇒ 别名即读到已被覆盖的元素，结果「看着有序、
///   实则缺项」。调用方须给独立的输出缓冲。
int32_t MergeUnion(const int32_t* a, int32_t na, const int32_t* b, int32_t nb,
                   int32_t* out, int32_t cap)
{
    int32_t i = 0;
    int32_t j = 0;
    int32_t w = 0;
    int32_t last = -1;
    while ((i < na || j < nb) && w < cap) {
        int32_t v;
        if (j >= nb || (i < na && a[i] < b[j])) {
            v = a[i++];
        } else if (i >= na || b[j] < a[i]) {
            v = b[j++];
        } else {
            v = a[i];
            ++i;
            ++j;
        }
        if (v != last) {
            out[w++] = v;
            last = v;
        }
    }
    return w;
}

/// 打包最小度键：`(度 << 32) | 节点号`。度非负且 < 2³¹，左移后无进位丢失。
uint64_t PackKey(int32_t degree, int32_t index)
{
    return (static_cast<uint64_t>(static_cast<uint32_t>(degree)) << 32) |
           static_cast<uint32_t>(index);
}

// ── 整数键最小堆（**自写**；刻意不用 std::priority_queue）─────────────────
class Heap {
public:
    explicit Heap(int32_t cap)
    {
        cap_ = (cap > 16) ? cap : 16;
        keys_ = nullptr;
        ids_ = nullptr;
        if (Alloc(static_cast<size_t>(cap_), &keys_) != XF_OK) {
            cap_ = 0;
            return;
        }
        if (Alloc(static_cast<size_t>(cap_), &ids_) != XF_OK) {
            XfMem_Free(keys_);
            keys_ = nullptr;
            cap_ = 0;
        }
        n_ = 0;
    }
    ~Heap()
    {
        if (keys_ != nullptr) { XfMem_Free(keys_); }
        if (ids_ != nullptr) { XfMem_Free(ids_); }
    }
    bool Ready() const { return keys_ != nullptr && ids_ != nullptr; }
    bool Empty() const { return n_ == 0; }
    void Push(uint64_t key, int32_t id)
    {
        if (n_ >= cap_ && !Grow()) {
            return;   // ⚠ OOM 时静默丢弃：调用方靠 Pop 收口并报 ORDER_REJECT
        }
        int64_t i = n_++;
        keys_[i] = key;
        ids_[i] = id;
        while (i > 0) {
            const int64_t par = (i - 1) / 2;
            if (keys_[par] <= keys_[i]) {
                break;
            }
            Swap(par, i);
            i = par;
        }
    }
    bool Pop(uint64_t* key, int32_t* id)
    {
        if (n_ == 0) {
            return false;
        }
        if (key != nullptr) { *key = keys_[0]; }
        if (id != nullptr) { *id = ids_[0]; }
        --n_;
        if (n_ > 0) {
            keys_[0] = keys_[n_];
            ids_[0] = ids_[n_];
            int64_t i = 0;
            for (;;) {
                const int64_t l = 2 * i + 1;
                const int64_t r = l + 1;
                int64_t best = i;
                if (l < n_ && keys_[l] < keys_[best]) { best = l; }
                if (r < n_ && keys_[r] < keys_[best]) { best = r; }
                if (best == i) {
                    break;
                }
                Swap(best, i);
                i = best;
            }
        }
        return true;
    }
private:
    template <typename T>
    static XfStatus Alloc(size_t count, T** out)
    {
        void* p = nullptr;
        const XfStatus st = XfMem_Alloc(count * sizeof(T), &p);
        if (st == XF_OK) {
            *out = static_cast<T*>(p);
        }
        return st;
    }
    void Swap(int64_t a, int64_t b)
    {
        const uint64_t k = keys_[a]; keys_[a] = keys_[b]; keys_[b] = k;
        const int32_t v = ids_[a]; ids_[a] = ids_[b]; ids_[b] = v;
    }
    bool Grow()
    {
        const int32_t ncap = cap_ * 2;
        void* nk = nullptr;
        void* ni = nullptr;
        if (XfMem_Alloc(static_cast<size_t>(ncap) * sizeof(uint64_t), &nk)
                != XF_OK) {
            return false;
        }
        if (XfMem_Alloc(static_cast<size_t>(ncap) * sizeof(int32_t), &ni)
                != XF_OK) {
            XfMem_Free(nk);
            return false;
        }
        uint64_t* ok = keys_;
        int32_t* oi = ids_;
        keys_ = static_cast<uint64_t*>(nk);
        ids_ = static_cast<int32_t*>(ni);
        if (n_ > 0) {
            std::memcpy(keys_, ok, static_cast<size_t>(n_) * sizeof(uint64_t));
            std::memcpy(ids_, oi, static_cast<size_t>(n_) * sizeof(int32_t));
        }
        XfMem_Free(ok);
        XfMem_Free(oi);
        cap_ = ncap;
        return true;
    }
    uint64_t* keys_;
    int32_t*  ids_;
    int64_t   n_;
    int32_t   cap_;
};

// ── 无序图：矩阵模式的对称去重邻接 ──────────────────────────────────────
struct SymGraph {
    int64_t* off;      ///< n+1
    int32_t* adj;      ///< 行内升序去重
    int32_t  n;
    int64_t  nnz;
};

void FreeGraph(SymGraph* g)
{
    if (g->off != nullptr) { XfMem_Free(g->off); g->off = nullptr; }
    if (g->adj != nullptr) { XfMem_Free(g->adj); g->adj = nullptr; }
    g->n = 0;
}

int32_t GraphDeg(const SymGraph* g, int32_t i)
{
    return static_cast<int32_t>(g->off[i + 1] - g->off[i]);
}

const int32_t* GraphRow(const SymGraph* g, int32_t i, int32_t* len)
{
    *len = GraphDeg(g, i);
    return g->adj + g->off[i];
}

/// 由矩阵模式构造对称去重邻接。
/// ⚠ 去重是必需的：对称补全会把 (i,j) 与 (j,i) 两条记录放进同一行，不去重
///   则度数翻倍、最小度排序随之失效。
///
/// ⚠ **必须两趟（CSR 的标准做法），本函数的全部要点在此**：
///   对称补全会向**别的行**写反向边 `c ← i`，故第 i 行的真实度数 =
///   「自己存的条数」+「所有别的行指向 i 的条数」。XF 的对称存储**只存下三角**
///   （`Sparse` 层语义），两者一般不相等——下三角的第 0 行入度最大出度最小，
///   末行反之。按**出度**单趟计数 ⇒ `cursor[c]` 冲出第 c 行的区间：前部行互相
///   覆盖，末行区间尾部**留下未写入的未初始化内存**。未初始化内容随进程变化，
///   于是同一个缺陷有两种症状：读到 0 ⇒ 邻接里出现重复节点 0 ⇒ `perm` 非双射
///   ⇒ `ORDER_REJECT`；读到随机大数 ⇒ `BfsOrder` 里 `seen[w]` 越界 ⇒ 段错误。
///   故：第一趟统计**真实度数**（出边 + 入边）→ 前缀和得 `off[]`，第二趟才填充。
///   两趟的写入集合逐项相同 ⇒ `cursor` 必然落在本行区间内。
/// ⚠ 顺带在第 1 趟拒掉越界列下标：否则 `++cursor[c]` 会先在**计数表**上越界。
XfStatus BuildSymGraph(const int64_t* rowPtr, const int32_t* colIdx, int64_t n,
                       int32_t symmetric, SymGraph* g)
{
    g->off = nullptr;
    g->adj = nullptr;
    g->n = static_cast<int32_t>(n);
    g->nnz = 0;
    int64_t* cursor = nullptr;
    XfStatus st = AllocT((static_cast<size_t>(n) + 1u), &g->off);
    if (st == XF_OK) {
        st = AllocT((static_cast<size_t>(n) + 1u), &cursor);
    }
    if (st != XF_OK) {
        if (cursor != nullptr) { XfMem_Free(cursor); }
        FreeGraph(g);
        return st;
    }
    // ── 第 1 趟：统计每行的**真实**度数（本行出边 + 来自别行的入边）────────
    for (int64_t i = 0; i < n; ++i) {
        cursor[i] = 0;
    }
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
            const int64_t c = colIdx[k];
            if (c < 0 || c >= n) {            // 非法模式：拒，不写越界计数
                XfMem_Free(cursor);
                FreeGraph(g);
                return XF_BAD_PARAM;
            }
            ++cursor[c];                      // 出边：存进第 i 行
            if (symmetric != 0 && c != i) {
                ++cursor[i];                  // 反向边：存进第 c 行
            }
        }
    }
    // 前缀和 ⇒ 每行的区间起点
    g->off[0] = 0;
    for (int64_t i = 0; i < n; ++i) {
        g->off[i + 1] = g->off[i] + cursor[i];
    }
    const int64_t total = g->off[n];
    st = AllocT(static_cast<size_t>(total + 1), &g->adj);
    if (st != XF_OK) {
        XfMem_Free(cursor);
        FreeGraph(g);
        return st;
    }
    // ── 第 2 趟：填充。写入集合与第 1 趟逐项相同 ⇒ cursor 必落在本行区间内 ──
    std::memcpy(cursor, g->off, static_cast<size_t>(n + 1) * sizeof(int64_t));
    for (int64_t i = 0; i < n; ++i) {
        for (int64_t k = rowPtr[i]; k < rowPtr[i + 1]; ++k) {
            const int64_t c = colIdx[k];
            g->adj[cursor[i]++] = static_cast<int32_t>(c);
            if (symmetric != 0 && c != i) {
                g->adj[cursor[c]++] = static_cast<int32_t>(i);
            }
        }
    }
    XfMem_Free(cursor);
    // ── 压缩趟：逐行升序 + 去重，并把**去重后的邻接搬到前部** ──────────────
    // ⚠ **必须搬**（rev10 根因修复）：本趟把偏移改写成「压缩后」的位置
    //   （`off[i] = w`），而下游 `GraphRow(g, i)` 读的是 `adj + off[i]`、长度
    //   `off[i+1] - off[i]` ⇒ **偏移与数据必须同时在压缩后的位置**。
    //   旧实现只改偏移、**不搬数据**（`Unique` 是**原地**去重，数据仍在原位
    //   `b_i`）⇒ 下游读到的是**压缩后偏移指向的那一段**，而行 i 的真数据在
    //   `b_i` 处 ⇒ 两者重合的充要条件是 `w_i == b_i` ⇔ **每行零重复**。
    //   ⇒ 对称矩阵按**全存储**存放时（存储里同时含 (i,j) 与 (j,i)）每行都有
    //   重复邻居 ⇒ 必然错位 ⇒ 图被重复边污染 ⇒ RCM/ND/NDS 出**非双射**置换
    //   ⇒ `XF_LINALG_ORDER_REJECT`（ND/NDS 的拒绝点另在 `k != n`）。
    //   ⇒ 修法是**搬数据**（重排 + 更新偏移），**不是**绕过双射校验、
    //   **不是**在族里加特判：根因修好 ⇒ 双射自然成立。
    // ⚠ **搬移方向恒为左移**（⇒ `memmove`，源/目标可能重叠）：
    //   `w = Σ_{j<i} u_j ≤ Σ_{j<i} deg_j = b_i`（`u_j ≤ deg_j` 恒成立）⇒
    //   目标区起点 `w` 不晚于源区起点 `b_i`；且 `w + u_i ≤ b_i + deg_i = e_i`
    //   ⇒ **目标区整体落在本行原区间内** ⇒ 不会覆盖**尚未处理**的行
    //   （行 i+1 的数据在 `e_i` 之后）；目标区起点 `w` 恰是前一行压缩后的终点
    //   ⇒ 也不会覆盖前一行**已搬好**的数据。
    // ⚠ **契约内的输入逐位不变**：下三角（对称存储契约）与上三角（非对称）
    //   的每行都**零重复** ⇒ `u_i == deg_i` ⇒ `w_i == b_i` ⇒ 搬移是**恒等**操作
    //   ⇒ `adj` 缓冲逐字节不变 ⇒ 全部族的结果逐位不变。
    int64_t w = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t b = g->off[i];
        const int64_t e = g->off[i + 1];
        SortAsc(g->adj + b, static_cast<int32_t>(e - b));
        const int32_t u = Unique(g->adj + b, static_cast<int32_t>(e - b));
        if (u > 0 && w != b) {
            std::memmove(g->adj + w, g->adj + b,
                         static_cast<size_t>(u) * sizeof(int32_t));
        }
        g->off[i] = w;
        w += u;
    }
    g->off[n] = w;
    g->nnz = w;
    return XF_OK;
}

/// 自然序
void OrderNatural(int32_t n, int32_t* p)
{
    for (int32_t i = 0; i < n; ++i) {
        p[i] = i;
    }
}

/// BFS 访问序（邻居按**节点号升序**访问 ⇒ 访问序唯一）。
/// @param order 出参缓冲（长度 ≥ n）
/// @return 触及的节点数；最后访问的节点号写入 `lastVisited`
int32_t BfsOrder(const SymGraph* g, int32_t start, int8_t* seen, int32_t* queue,
                 int32_t* order, int32_t* lastVisited)
{
    int32_t head = 0;
    int32_t tail = 0;
    int32_t cnt = 0;
    queue[tail++] = start;
    seen[start] = 1;
    while (head < tail) {
        const int32_t v = queue[head++];
        order[cnt++] = v;
        int32_t len = 0;
        const int32_t* row = GraphRow(g, v, &len);
        for (int32_t t = 0; t < len; ++t) {
            const int32_t w = row[t];
            if (seen[w] == 0) {
                seen[w] = 1;
                queue[tail++] = w;
            }
        }
    }
    *lastVisited = order[cnt - 1];
    return cnt;
}

/// RCM：伪周界节点起 BFS，**逆序**即 RCM 序。
/// ⚠ 不连通图按连通分量逐个处理，分量按最小节点号升序——否则分量之间的相对
///   次序会依赖邻接表的遍历历史。
XfStatus OrderRcm(const SymGraph* g, int32_t n, int32_t* p)
{
    int8_t* seen = nullptr;
    int8_t* tmp = nullptr;
    int32_t* queue = nullptr;
    int32_t* order = nullptr;
    XfStatus st = AllocT(static_cast<size_t>(n), &seen);
    if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &tmp); }
    if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &queue); }
    if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &order); }
    if (st != XF_OK) {
        if (order != nullptr) { XfMem_Free(order); }
        if (queue != nullptr) { XfMem_Free(queue); }
        if (tmp != nullptr) { XfMem_Free(tmp); }
        if (seen != nullptr) { XfMem_Free(seen); }
        return st;
    }
    std::memset(seen, 0, static_cast<size_t>(n));
    int32_t k = 0;
    for (int32_t s = 0; s < n; ++s) {
        if (seen[s] != 0) {
            continue;
        }
        int32_t t = s;
        for (int32_t rep = 0; rep < 2; ++rep) {   // 伪周界：两轮「取最远点」
            std::memset(tmp, 0, static_cast<size_t>(n));
            int32_t last = s;
            (void)BfsOrder(g, t, tmp, queue, order, &last);
            t = last;
        }
        const int32_t cnt = BfsOrder(g, t, seen, queue, order, &t);
        for (int32_t i = cnt - 1; i >= 0; --i) {
            p[k++] = order[i];
        }
    }
    XfMem_Free(order);
    XfMem_Free(queue);
    XfMem_Free(tmp);
    XfMem_Free(seen);
    return XF_OK;
}

/// 叶子阈值：小于此规模不再剖分。
/// ⚠ 取 `max(8, √n)` 而非常数：剖分收益随规模增长，而剖分开销是 O(n log n)；
///   固定常数在 10³ 与 10⁶ 两个量级上必有一端是错的。
/// ⚠ **下限 24 → 8**：原下限让 n ≲ 256 的矩阵「几乎不剖分」（n=100 ⇒
///   叶子 24 ⇒ 全树只有 3 层）⇒ ND 的填充停在 979。**这不是 ND 机制的问题
///   而是阈值的问题**：同一矩阵上教科书式几何二分剖分在叶子 24 下也有 912，
///   要进 834 必须叶子 ≤ 12。实测叶子 8~12 时 ND 的 nnz(L) 为 696~800。
int32_t LeafSize(int32_t n)
{
    const int32_t root = static_cast<int32_t>(std::sqrt(static_cast<double>(n)));
    return (root > 8) ? root : 8;
}

/// ND 剖分工作区（**跨帧共享**，避免每帧 O(n) 清零）。
/// ⚠ 用**世代号**代替「每次换子图都 memset 整张 n 大小数组」：原实现在
///   `FindSeparator` 里对每一层再 memset 一遍 `touched` ⇒ 单次调用
///   O(n·层数) ⇒ 整棵树 O(n²)。世代号让「换子图」只写本子图的顶点。
struct NdWork {
    int32_t* mark;   ///< 子图成员标记（世代号）
    int32_t* lv;     ///< 层号（子图内距离）；分量划分阶段复用为「已访问」标记
    int32_t* queue;  ///< BFS 队列 / DFS 栈
    int32_t  gen;    ///< mark 的世代号
    int32_t  n;      ///< 图的阶数（mark/lv/queue 的长度）
};

/// 求顶点分隔：**子图内** BFS 的层集合。
/// ⚠ **BFS 必须在子图内做**：原实现走整张图，层号是「全图距离」⇒ 选中的层
///   可能整体落在子图外、或已被上层取走 ⇒ 按 `isSep` 过滤后分隔集为空 ⇒
///   触发「分隔集为空 ⇒ 整块退回 RCM」的退化分支（ND 退化成「4 个角点 +
///   一次 RCM」，96% 的节点退回 RCM，nnz(L) 停在 979）。
/// ⚠ **层集合是子图的顶点割**：子图内任意一条边的两端层号差 ≤ 1 ⇒
///   「层号 < L」与「层号 > L」之间**无边** ⇒ 去掉层 L 后子图**必然**分成
///   两个非空部分 ⇒ 剩余集真的分成 ≥2 个连通分量（这正是教科书 ND 的
///   左右子域；原实现「不按连通分量再分」⇒ 从来没有左右子域）。
/// ⚠ 选层准则：先要求**平衡**（两侧各 ≥ BFS 覆盖部分的 1/4，整数判据
///   `4·min(a,b) ≥ tail`，无浮点），在平衡层中取**分隔集最小**者；
///   一个平衡层都没有时退到「最平衡」层——**不再**退回整块 RCM。
/// ⚠ 起点取「子图内度最小、节点号最小」者 ⇒ 完全确定。
/// ⚠ **rev11（ND-ISOLATED-DEGEN）**：起点**不得是度 0 的顶点（孤立点）** ——
///   孤立点不可分，从它出发 BFS 只覆盖它自己 ⇒ 分隔集为空 ⇒ 整块退回 RCM。
///   ⇒ 起点改取「**度 ≥ 1** 的顶点里度最小者」；无孤立点时与原规则**逐位相同**。
XfStatus FindSeparator(const SymGraph* g, const int32_t* verts, int32_t cnt,
                       NdWork* w, int32_t* sepOut, int32_t* sepLen)
{
    *sepLen = 0;
    if (cnt <= 0) {
        return XF_OK;
    }
    // ① 子图成员标记（世代号：换子图不必清零整张数组）
    w->gen += 1;
    if (w->gen == INT32_MAX) {
        std::memset(w->mark, 0, static_cast<size_t>(w->n) * sizeof(int32_t));
        w->gen = 1;
    }
    const int32_t gen = w->gen;
    for (int32_t i = 0; i < cnt; ++i) {
        w->mark[verts[i]] = gen;
        w->lv[verts[i]] = 0;      // 层号复位：上一帧的残值不得被当「已访问」
    }
    // ② 起点：子图内度最小者（平手取节点号最小 ⇒ verts 升序 ⇒ 严格小于才换）
    // ⚠ **rev11（ND-ISOLATED-DEGEN）**：**度 0 的顶点（孤立点）不得作 BFS 起点**。
    //   孤立点是**不可分点**：从它出发 BFS 只覆盖它自己 ⇒ 层集合只有一层 ⇒
    //   没有「两侧非空」的层 ⇒ `sepLen = 0` ⇒ `NdRec` 走「整块退回 RCM」的兜底
    //   ⇒ **ND 的置换与 RCM 逐位相同**（整块退化，见交付报告）。
    //   ⇒ 起点改取「**度 ≥ 1** 的顶点里度最小者」（平手仍取节点号最小）。
    //   ⚠ **只在存在度 0 顶点时才与原规则不同**：无孤立点 ⇒ 最小度 ≥ 1 ⇒
    //   「度 ≥ 1 里的最小度」≡「全体最小度」⇒ 起点**逐位相同** ⇒
    //   **非退化路径（无孤立点的图）的指纹 / nnz(L) / 带宽零漂移**。
    //   ⚠ 只有**顶层**调用可能遇到孤立点：递归的每一段都是**连通分量**
    //   （`NdRec` 按连通分量切段）⇒ 段内顶点度 ≥ 1（段长 ≥ 2）⇒ 段长 1 ≤ 叶子
    //   阈值 ⇒ 走 `LeafRcm`。⇒ 本处只在「整张图含孤立点」时改变行为。
    int32_t start = -1;
    int32_t bestDeg = INT32_MAX;
    for (int32_t i = 0; i < cnt; ++i) {
        const int32_t v = verts[i];
        int32_t len = 0;
        const int32_t* row = GraphRow(g, v, &len);
        int32_t deg = 0;
        for (int32_t t = 0; t < len; ++t) {
            const int32_t x = row[t];
            if (x == v) {
                continue;          // 自环不是连通度
            }
            if (w->mark[x] == gen) {
                ++deg;
            }
        }
        if (deg >= 1 && deg < bestDeg) {
            bestDeg = deg;
            start = v;
        }
    }
    if (start < 0) {
        // 子图**全是孤立点** ⇒ 无可分之处（每个点都是不可分点）⇒ 分隔集为空。
        //   调用方据此**逐点剥离**（见 `NdRec`），**不再整块退回 RCM**。
        return XF_OK;
    }
    // ③ 子图内 BFS：层号 = 子图内距离（队列天然按层非降 ⇒ 层是连续段）
    int32_t head = 0;
    int32_t tail = 0;
    w->queue[tail++] = start;
    w->lv[start] = 1;
    while (head < tail) {
        const int32_t v = w->queue[head++];
        int32_t len = 0;
        const int32_t* row = GraphRow(g, v, &len);
        const int32_t nl = w->lv[v] + 1;
        for (int32_t t = 0; t < len; ++t) {
            const int32_t x = row[t];
            if (w->mark[x] != gen) {
                continue;          // 子图外 ⇒ 不走（原实现会走进别的子树）
            }
            if (w->lv[x] != 0) {
                continue;          // 已入队
            }
            w->lv[x] = nl;
            w->queue[tail++] = x;
        }
    }
    // ④ 选层：平衡层中取分隔集最小者；无平衡层则取最平衡层
    int32_t balBeg = -1;
    int32_t balEnd = -1;
    int32_t balSep = 0;
    int32_t mstBeg = -1;
    int32_t mstEnd = -1;
    int32_t mstSep = 0;
    int32_t mstMin = -1;
    int32_t i = 0;
    while (i < tail) {
        int32_t j = i;
        const int32_t lv = w->lv[w->queue[i]];
        while (j < tail && w->lv[w->queue[j]] == lv) {
            ++j;
        }
        const int32_t a = i;            // 层号 < lv 的顶点数
        const int32_t b = tail - j;     // 层号 > lv 的顶点数
        if (a > 0 && b > 0) {
            const int32_t mn = (a < b) ? a : b;
            const int32_t sep = j - i;
            if (mn > mstMin || (mn == mstMin && sep < mstSep)) {
                mstMin = mn;
                mstSep = sep;
                mstBeg = i;
                mstEnd = j;
            }
            if (static_cast<int64_t>(mn) * 4 >= static_cast<int64_t>(tail) &&
                (balBeg < 0 || sep < balSep)) {
                balSep = sep;
                balBeg = i;
                balEnd = j;
            }
        }
        i = j;
    }
    int32_t beg = balBeg;
    int32_t end = balEnd;
    if (beg < 0) {
        beg = mstBeg;
        end = mstEnd;
    }
    if (beg < 0) {
        // ⚠ **rev11**：此处**不再是「理论不可达」** —— BFS 覆盖的分量可能只有
        //   **2 个顶点**（一条**孤立边**）：层数 = 2 ⇒ 首层无「左侧」、末层无
        //   「右侧」⇒ 没有「两侧非空」的层。原实现返回 `sepLen = 0` ⇒
        //   `NdRec` 整块退回 RCM（**与孤立点同一类退化**）。
        //   ⇒ 取**起点自身**作分隔集：它在覆盖分量里是叶子 ⇒ 去掉它后剩余集
        //   仍分成 ≥2 个连通分量（它的搭档 + 其余分量）⇒ 递归照常进行。
        //   ⚠ 该情形只在**顶层**可能发生（段内是连通分量 ⇒ 段长 ≥ 2 ⇒ 有边）。
        sepOut[0] = start;
        *sepLen = 1;
        return XF_OK;
    }
    int32_t wOut = 0;
    for (int32_t t = beg; t < end; ++t) {
        sepOut[wOut++] = w->queue[t];
    }
    SortAsc(sepOut, wOut);
    *sepLen = wOut;
    return XF_OK;
}

/// 子图的 RCM（ND 的叶子与退化分支共用）：按 `verts` 升序取每个连通分量的
/// 代表节点，伪周界两轮后取逆 BFS 序。
/// ⚠ BFS 走的是**整张图**，会穿过分隔集走进别的子树。因此发出的节点**必须**
///   过滤成「属于本子图」的：否则同一节点会被两个子树各发一次（`perm` 非双射），
///   且发出总数超过阶数 ⇒ 写穿 `perm` 尾。
/// ⚴ 过滤后每个 `verts` 元素恰好发一次 ⇒ 计数必然等于 `cnt`，调用方 `k == n`
///   的校验也才成立。
XfStatus LeafRcm(const SymGraph* g, const int32_t* verts, int32_t cnt, int32_t* p,
                 int32_t* k)
{
    int8_t* seen = nullptr;
    int8_t* tmp = nullptr;
    int32_t* queue = nullptr;
    int32_t* order = nullptr;
    XfStatus st = AllocT(static_cast<size_t>(g->n), &seen);
    if (st == XF_OK) { st = AllocT(static_cast<size_t>(g->n), &tmp); }
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(g->n), &queue);
    }
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(g->n), &order);
    }
    if (st == XF_OK) {
        std::memset(seen, 0, static_cast<size_t>(g->n));
        for (int32_t i = 0; i < cnt; ++i) {
            const int32_t s = verts[i];
            if (seen[s] != 0) {
                continue;
            }
            int32_t t = s;
            for (int32_t rep = 0; rep < 2; ++rep) {
                std::memset(tmp, 0, static_cast<size_t>(g->n));
                int32_t last = s;
                (void)BfsOrder(g, t, tmp, queue, order, &last);
                t = last;
            }
            const int32_t c = BfsOrder(g, t, seen, queue, order, &t);
            for (int32_t r = c - 1; r >= 0; --r) {
                const int32_t v = order[r];
                if (InAsc(verts, cnt, v)) {
                    p[(*k)++] = v;
                }
            }
        }
    }
    if (order != nullptr) { XfMem_Free(order); }
    if (queue != nullptr) { XfMem_Free(queue); }
    if (tmp != nullptr) { XfMem_Free(tmp); }
    if (seen != nullptr) { XfMem_Free(seen); }
    return st;
}

/// ND 递归体。
/// ⚠ **按连通分量再分**（原实现「不按连通分量再分」⇒ 从来没有左右子域）：
///   分隔集取自**子图内** BFS 的层集合 ⇒ 去掉它后剩余集**必然**分成
///   ≥2 个连通分量；本函数把剩余集按连通分量重排为连续段，逐段递归 ⇒
///   真正的左右子域。
/// ⚠ 若分隔集为空或覆盖整个子图（退化图），**就地**按 RCM 消元该子图并返回，
///   **不再递归**——原实现在此处用同一 (verts, cnt) 自我递归，而 `FindSeparator`
///   的候选又被 `isSep` 过滤：第一次进来后所有候选已被标记 ⇒ `sepLen` 恒为 0
///   ⇒ 每层都重进本分支 ⇒ **无限递归爆栈**（ASan: stack-overflow）。
///   「剩余集严格变小」才是终止性证明，本分支是它的兜底出口。
/// ⚠ **rev11（ND-ISOLATED-DEGEN）**：「分隔集为空」这一支**不再整块退回 RCM**
///   —— 分隔集为空 ⟺ 本子图**全是不可分点（孤立点）** ⇒ 改为**逐点剥离**
///   （每个孤立点单独作叶子并入结果）；「分隔集覆盖整个子图」仍按 RCM 兜底
///   （理论不可达：分隔集是 BFS 覆盖分量的**真子集**）。
/// ⚠ 分隔集缓冲**每帧独立分配**：原先父子共用一个 `sepBuf`，子帧的
///   `FindSeparator` 会覆盖父帧尚未发出的分隔集 ⇒ 父帧发出的是子帧的分隔集
///   （已被发过的节点）⇒ 非双射。
/// ⚠ 分量缓冲**每帧独立分配**：子帧的 `verts` 指向父帧的分量缓冲，父帧在
///   递归返回前不得释放它；子帧若复用同一缓冲会踩坏父帧尚未递归的段。
XfStatus NdRec(const SymGraph* g, const int32_t* verts, int32_t cnt, int8_t* isSep,
               int32_t* p, int32_t* k, int32_t leaf, NdWork* w)
{
    if (cnt <= 0) {
        return XF_OK;
    }
    if (cnt <= leaf) {
        return LeafRcm(g, verts, cnt, p, k);
    }
    int32_t* sep = nullptr;
    XfStatus st = AllocT(static_cast<size_t>(cnt), &sep);
    if (st != XF_OK) {
        return st;
    }
    int32_t sepLen = 0;
    st = FindSeparator(g, verts, cnt, w, sep, &sepLen);
    if (st != XF_OK) {
        XfMem_Free(sep);
        return st;
    }
    if (sepLen <= 0) {
        // ⚠ **rev11（ND-ISOLATED-DEGEN）**：分隔集为空 ⇒ **本子图全是不可分点**
        //   （度 0 的孤立点，见 `FindSeparator` 的起点规则）⇒ 旧实现在此
        //   **整块退回 RCM** ⇒ ND 的置换与 RCM 逐位相同（整块退化）。
        //   ⇒ 改为**逐点剥离**：每个孤立点单独作**叶子**并入结果（它没有邻居
        //   ⇒ 消元它不产生任何填充 ⇒ 位置不影响 nnz(L)）。
        //   ⚠ 只在**顶层**可能发生：递归的每一段都是**连通分量** ⇒ 段长 ≥ 2 时
        //   段内无孤立点；段长 1 ≤ 叶子阈值 ⇒ 走 `LeafRcm`。
        for (int32_t i = 0; i < cnt; ++i) {
            p[(*k)++] = verts[i];
        }
        XfMem_Free(sep);
        return XF_OK;
    }
    if (sepLen >= cnt) {
        st = LeafRcm(g, verts, cnt, p, k);   // 理论不可达 ⇒ 兜底：整块按 RCM 消元
        XfMem_Free(sep);
        return st;
    }
    for (int32_t i = 0; i < sepLen; ++i) {
        isSep[sep[i]] = 1;
    }
    // 分量缓冲：前半段放各分量的顶点（按分量连续、段内升序），后半段放段起点
    int32_t* buf = nullptr;
    st = AllocT(static_cast<size_t>(cnt) * 2, &buf);
    if (st != XF_OK) {
        XfMem_Free(sep);
        return st;
    }
    int32_t* comp = buf;
    int32_t* seg = buf + cnt;
    for (int32_t i = 0; i < cnt; ++i) {
        w->lv[verts[i]] = 0;       // lv 复位为「未访问」（−1 = 已访问）
    }
    int32_t nseg = 0;
    int32_t wpos = 0;
    for (int32_t i = 0; i < cnt; ++i) {
        const int32_t s = verts[i];
        if (w->lv[s] != 0) {
            continue;               // 已归入某个分量
        }
        if (isSep[s] != 0) {
            continue;               // 分隔集节点不进剩余集
        }
        const int32_t beg = wpos;
        int32_t top = 0;
        w->queue[top++] = s;
        w->lv[s] = -1;
        while (top > 0) {
            const int32_t v = w->queue[--top];
            comp[wpos++] = v;
            int32_t len = 0;
            const int32_t* row = GraphRow(g, v, &len);
            for (int32_t t = 0; t < len; ++t) {
                const int32_t x = row[t];
                if (w->mark[x] != w->gen) {
                    continue;       // 子图外
                }
                if (isSep[x] != 0) {
                    continue;       // 分隔集
                }
                if (w->lv[x] != 0) {
                    continue;       // 已访问
                }
                w->lv[x] = -1;
                w->queue[top++] = x;
            }
        }
        SortAsc(comp + beg, wpos - beg);   // 段内升序（顶点表升序不变量）
        seg[nseg++] = beg;
    }
    if (nseg < 2) {
        // 理论不可达（层集合必把子图分成两部）⇒ 兜底：整块按 RCM 消元
        st = LeafRcm(g, verts, cnt, p, k);
        XfMem_Free(buf);
        XfMem_Free(sep);
        return st;
    }
    for (int32_t si = 0; si < nseg; ++si) {
        const int32_t beg = seg[si];
        const int32_t end = (si + 1 < nseg) ? seg[si + 1] : wpos;
        st = NdRec(g, comp + beg, end - beg, isSep, p, k, leaf, w);
        if (st != XF_OK) {
            break;
        }
    }
    if (st == XF_OK) {
        for (int32_t i = 0; i < sepLen; ++i) {   // 分隔集最后消元（ND 的定义）
            p[(*k)++] = sep[i];
        }
    }
    XfMem_Free(buf);
    XfMem_Free(sep);
    return st;
}

/// ND 剖分（**叶子阈值可外部指定** ⇒ `deep` 变体复用同一份实现）。
/// ⚠ `leaf` = 「小于此规模不再剖分」；既有入口取 `LeafSize(n)`（逐位不变）。
XfStatus OrderNd(const SymGraph* g, int32_t n, int32_t* p, int32_t leaf)
{
    int8_t* isSep = nullptr;
    int32_t* verts = nullptr;
    int32_t* mark = nullptr;
    int32_t* lv = nullptr;
    int32_t* queue = nullptr;
    XfStatus st = AllocT(static_cast<size_t>(n), &isSep);
    if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &verts); }
    if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &mark); }
    if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &lv); }
    if (st == XF_OK) { st = AllocT(static_cast<size_t>(n), &queue); }
    if (st != XF_OK) {
        if (queue != nullptr) { XfMem_Free(queue); }
        if (lv != nullptr) { XfMem_Free(lv); }
        if (mark != nullptr) { XfMem_Free(mark); }
        if (verts != nullptr) { XfMem_Free(verts); }
        if (isSep != nullptr) { XfMem_Free(isSep); }
        return st;
    }
    std::memset(isSep, 0, static_cast<size_t>(n));
    std::memset(mark, 0, static_cast<size_t>(n) * sizeof(int32_t));
    for (int32_t i = 0; i < n; ++i) {
        verts[i] = i;
    }
    NdWork w;
    w.mark = mark;
    w.lv = lv;
    w.queue = queue;
    w.gen = 0;
    w.n = n;
    int32_t k = 0;
    st = NdRec(g, verts, n, isSep, p, &k, leaf, &w);
    XfMem_Free(queue);
    XfMem_Free(lv);
    XfMem_Free(mark);
    XfMem_Free(verts);
    XfMem_Free(isSep);
    if (st != XF_OK) {
        return st;
    }
    return (k == n) ? XF_OK : XF_LINALG_ORDER_REJECT;
}

/// ND 的既有入口：叶子阈值取默认（`LeafSize(n)`）——**逐位行为不变**。
XfStatus OrderNd(const SymGraph* g, int32_t n, int32_t* p)
{
    return OrderNd(g, n, p, LeafSize(n));
}

/// ND 的「更深剖分」叶子阈值（`deep=1` 变体）：叶子**减半** ⇒ 剖分更深、填充更少。
/// ⚠ **叶子不是越小越好**：叶子 1~2 会让剖分树的叶子数升到 O(n) ⇒ 分隔集搜索
///   的总开销失控（3D n=10⁶ 时不可接受）。减半 ⇒ 叶子数翻倍、开销可控，
///   而填充收益已实测可见（10×10 网格：nnz(L) 758 → 707；20×20：4612 → 4173）。
int32_t DeepLeafSize(int32_t n)
{
    const int32_t half = LeafSize(n) / 2;
    return (half > 2) ? half : 2;
}

// ── AMD / AMDe：显式最小度（商图显式展开）───────────────────────────────
/// 邻接存储：共享池 + **每节点独立的 start/len 两张表**。
/// ⚠ **为什么不能用 `off[n+1]` 偏移数组**：共享池里各行的物理位置不连续，
///   而 `off[i]` 同时承担「第 i 行的起点」与「第 i−1 行的终点」两个角色——
///   更新任意一行都会改写 `off[i]` 与 `off[i+1]`，从而**同时破坏左右邻居**的
///   区间。症状是「小规模看着对、跑一阵后邻接长度离谱」，最终读出越界节点号。
///   两张表各自只有一个写入者，边界条件才唯一。
class Adj {
public:
    XfStatus Init(int32_t n, const SymGraph* g)
    {
        n_ = n;
        start_ = nullptr;
        len_ = nullptr;
        pool_ = nullptr;
        used_ = 0;
        cap_ = 0;
        XfStatus st = AllocT(static_cast<size_t>(n) + 1u, &start_);
        if (st == XF_OK) { st = AllocT(static_cast<size_t>(n) + 1u, &len_); }
        if (st != XF_OK) {
            Free();
            return st;
        }
        if (!Reserve(g->nnz + n + 16)) {
            Free();
            return XF_OOM;
        }
        for (int32_t i = 0; i < n; ++i) {
            int32_t len = 0;
            const int32_t* row = GraphRow(g, i, &len);
            if (!SetRow(i, row, len)) {
                Free();
                return XF_OOM;
            }
            // ⚠ **剔除自环**（对称图把矩阵对角线也存成了 `i ∈ N(i)`）：
            //   ① 最小度的「度」= 商图里的**活邻居数**；含自环则整体 +1。各点
            //      同加 1 不改变选点，但度值与教科书 AMD 差 1（角点 3 而非 2），
            //      对账与调试都失真。
            //   ② 更要紧的是**正确性不应依赖矩阵是否存了对角元**：自环在位时
            //      「N(pk) ⊆ E(pk)」是**巧合**成立（自环把 pk 的邻居带进了元素
            //      集），去掉自环该巧合消失 ⇒ pk 不会被从邻居的行里删掉 ⇒
            //      行里残留已消元节点 ⇒ 度被**永久高估** ⇒ 最小度失准。
            //      故主循环的受影响集改为**显式**取 N(pk) ∪ E(pk)。
            //   行内升序 ⇒ 自环位置线性定位；就地左移一格删除（池尾留一格空洞，
            //   `Compact` 会回收）。
            for (int32_t t = 0; t < len; ++t) {
                if (row[t] != i) {
                    continue;
                }
                const int64_t base = start_[i];
                const int32_t tail = len - t - 1;
                if (tail > 0) {
                    std::memmove(pool_ + base + t, pool_ + base + t + 1,
                                 static_cast<size_t>(tail) * sizeof(int32_t));
                }
                len_[i] = len - 1;
                break;
            }
        }
        return XF_OK;
    }
    void Free()
    {
        if (start_ != nullptr) { XfMem_Free(start_); start_ = nullptr; }
        if (len_ != nullptr) { XfMem_Free(len_); len_ = nullptr; }
        if (pool_ != nullptr) { XfMem_Free(pool_); pool_ = nullptr; }
    }
    int32_t Deg(int32_t i) const { return (i >= 0 && i < n_) ? len_[i] : -1; }
    int32_t N() const { return n_; }
    int64_t Used() const { return used_; }
    const int32_t* Row(int32_t i, int32_t* len) const
    {
        if (i < 0 || i >= n_ || start_ == nullptr || pool_ == nullptr) {
            *len = 0;
            return nullptr;
        }
        *len = len_[i];
        if (*len <= 0) {
            return nullptr;
        }
        return pool_ + start_[i];
    }
    bool SetRow(int32_t i, const int32_t* src, int32_t len)
    {
        if (i < 0 || i >= n_ || len < 0) {
            return false;
        }
        if (used_ + len > cap_ && !Reserve(used_ + len + 64)) {
            return false;
        }
        if (len > 0 && src != nullptr) {
            std::memcpy(pool_ + used_, src, static_cast<size_t>(len) * sizeof(int32_t));
        }
        start_[i] = used_;
        used_ += len;
        len_[i] = len;
        return true;
    }
    void Clear(int32_t i)
    {
        if (i < 0 || i >= n_) {
            return;
        }
        start_[i] = used_;
        len_[i] = -1;   // −1 = 已消元
    }
    /// 池压缩：把活着的邻居集搬进新池，回收被消元节点留下的垃圾
    void Compact()
    {
        int64_t live = 0;
        for (int32_t i = 0; i < n_; ++i) {
            if (len_[i] > 0) {
                live += len_[i];
            }
        }
        int32_t* np = nullptr;
        if (AllocT(static_cast<size_t>(live) + 1u, &np) != XF_OK) {
            return;   // ⚠ 压缩失败非致命：只是多占一点内存
        }
        int64_t w = 0;
        for (int32_t i = 0; i < n_; ++i) {
            if (len_[i] > 0) {
                std::memcpy(np + w, pool_ + start_[i],
                            static_cast<size_t>(len_[i]) * sizeof(int32_t));
                start_[i] = w;
                w += len_[i];
            } else {
                start_[i] = w;
            }
        }
        XfMem_Free(pool_);
        pool_ = np;
        used_ = w;
        cap_ = live + 1;
    }
private:
    bool Reserve(int64_t need)
    {
        if (need <= cap_) {
            return true;
        }
        int64_t ncap = (cap_ > 0) ? cap_ * 2 : 1024;
        while (ncap < need) {
            ncap *= 2;
        }
        int32_t* np = nullptr;
        if (AllocT(static_cast<size_t>(ncap) + 1u, &np) != XF_OK) {
            return false;
        }
        if (pool_ != nullptr && used_ > 0) {
            std::memcpy(np, pool_, static_cast<size_t>(used_) * sizeof(int32_t));
            XfMem_Free(pool_);
        }
        pool_ = np;
        cap_ = ncap;
        return true;
    }
    int64_t* start_;
    int32_t* len_;
    int32_t* pool_;
    int64_t  used_;
    int64_t  cap_;
    int32_t  n_;
};

/// 池垃圾比例超阈？（活边估计 = Σ 未消元节点的度）
/// ⚠ 阈值取「活边的 4 倍 + 8n + 1024」：显式最小度下每次消元都会追加一份
///   新邻居集而不回收旧的，不压缩则池用量随消元次数线性膨胀。
bool usedRatioExceeds(const Adj& adj)
{
    int64_t live = 0;
    for (int32_t i = 0; i < adj.N(); ++i) {
        const int32_t d = adj.Deg(i);
        if (d > 0) {
            live += d;
        }
    }
    return adj.Used() > live * 4 + static_cast<int64_t>(adj.N()) * 8 + 1024;
}

/// 显式最小度。
///
/// @param extDeg 外部度权重（可空）：非空时初始度 = 度 + 外部度，且外部度
///                **不随消元下降**（这正是 AMDe 的「已知分区/分块信息」的用法）
XfStatus OrderAmdLike(const SymGraph* g, int32_t n, const int32_t* extDeg,
                      int32_t* p)
{
    Adj adj;
    XfStatus st = adj.Init(n, g);
    if (st != XF_OK) {
        return st;
    }
    Heap heap(n + 1);
    if (!heap.Ready()) {
        adj.Free();
        return XF_OOM;
    }
    int32_t* ver = nullptr;
    int32_t* ext = nullptr;
    if (AllocT(static_cast<size_t>(n), &ver) != XF_OK) {
        adj.Free();
        return XF_OOM;
    }
    for (int32_t i = 0; i < n; ++i) {
        ver[i] = 0;
    }
    if (extDeg != nullptr) {
        if (AllocT(static_cast<size_t>(n), &ext) != XF_OK) {
            XfMem_Free(ver);
            adj.Free();
            return XF_OOM;
        }
        for (int32_t i = 0; i < n; ++i) {
            ext[i] = (extDeg[i] > 0) ? extDeg[i] : 0;
        }
    }
    // 初装堆：键 = (度 + 外部度, 节点号)
    for (int32_t i = 0; i < n; ++i) {
        const int32_t d = adj.Deg(i) + ((ext != nullptr) ? ext[i] : 0);
        heap.Push(PackKey(d, i), i);
    }
    int32_t* newNoQ = nullptr;
    int32_t* merged = nullptr;
    int32_t* sorted = nullptr;
    int32_t* nbrs = nullptr;      // N(pk) 的**快照**（见下方 ⚠）
    int32_t cap = n + 1;
    st = AllocT(static_cast<size_t>(cap), &newNoQ);
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(cap), &merged);
    }
    // ⚠ `sorted` 是 `MergeUnion` 的**独立**输出缓冲（见该函数的别名告警）：
    //   原实现传 `out == a == merged`，归并会把尚未读出的 `merged[i]` 覆盖掉
    //   ⇒ 商图缺边 ⇒ 最小度失准（实测带宽 98 ≫ 自然序 10）。
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(cap), &sorted);
    }
    // ⚠ `nbrs` 存 N(pk) 的**快照**：`Adj::Row()` 返回的是**池内指针**，而
    //   更新循环里的 `SetRow` 可能触发 `Reserve` 搬池 ⇒ 原指针随即悬空。
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(cap), &nbrs);
    }
    if (st != XF_OK) {
        if (nbrs != nullptr) { XfMem_Free(nbrs); }
        if (sorted != nullptr) { XfMem_Free(sorted); }
        if (merged != nullptr) { XfMem_Free(merged); }
        if (newNoQ != nullptr) { XfMem_Free(newNoQ); }
        if (ext != nullptr) { XfMem_Free(ext); }
        XfMem_Free(ver);
        adj.Free();
        return st;
    }

    int32_t k = 0;
    while (k < n) {
        int32_t pk = -1;
        uint64_t key = 0;
        int32_t id = 0;
        while (heap.Pop(&key, &id)) {
            const int32_t expect = adj.Deg(id) + ((ext != nullptr) ? ext[id] : 0);
            if (expect < 0) {
                continue;                       // 已被消元
            }
            if (key == PackKey(expect, id)) {
                pk = id;                       // 惰性删除：键与当前度一致才有效
                break;
            }
        }
        if (pk < 0) {
            break;                              // 堆空（OOM 退化或全部耗尽）
        }
        p[k++] = pk;
        // ── 经典 AMD 的商图更新（D-02-d 定案，2026-10-19）────────────────
        //   消元 pk 后，填充图里**新产生的边只落在 pk 的邻居之间**（它们两两
        //   相连），二跳节点不参与。故：
        //       ∀ q ∈ N(pk)： A_q ← (A_q \ {已消元}) ∪ (N(pk) \ {q})
        //   即：**更新对象 = N(pk)\{pk}**，**团 = N(pk)**。
        //
        // ⚠⚠ 本处先后踩过三个坑，均已修复（**勿回退**）：
        //   ① **团取成二跳并集 E(pk)** ⇒ 给二跳节点凭空加上「与整团全连」的
        //      **假填充边** ⇒ 商图变稠密 ⇒ 度数虚高 ⇒ 最小度选点失准。
        //      实测 nnz(L) 896、带宽 96（参考实现 656 / 82）。
        //   ② **去重晚于容量检查** ⇒ 计数含重复 ⇒ 缓冲（cap = n+1 = 101）在
        //      10×10 网格第 11 步被写满并截断 ⇒ 商图丢边 ⇒ 最小度失真。
        //   ③ **`MergeUnion` 输出缓冲别名**（`out == a == merged`）⇒ 归并覆盖
        //      尚未读出的数据 ⇒ 商图缺边。
        // 修好后 AMD 的 nnz(L) = 656、带宽 = 82，与独立参考实现
        // （docs/DEFECTS/evidence/probe_amd.cpp 的「精确商图(团=N(p))」模型）
        // **逐项相同**。
        int32_t len = 0;
        const int32_t* nbr = adj.Row(pk, &len);
        if (nbr == nullptr) {
            len = 0;
        }
        // ⚠⚠ **N(pk) 快照**：更新循环要遍历 pk 的**直接邻居**，而 `nbr`
        //   指向邻接池内部 —— 循环里的 `SetRow` 可能 `Reserve` 搬池，届时
        //   `nbr` 悬空。故在此先拷贝一份。
        // ⚠⚠ **更新对象 = N(pk)\{pk}（距离 1），不是 `newset`（距离 2）**：
        //   经典 AMD 的商图更新只改**被消元节点的直接邻居**的行：
        //       ∀ q ∈ N(pk)： A_q ← (A_q \ {已消元}) ∪ (newset \ {q})
        //   其中 newset = ∪_{i∈N(pk)} A_i \ {pk} 恰是 q 的新邻接（含 q 自身对角）。
        //   **二跳节点（newset 里的距离 2 成员）行不得改**：经典 AMD 里消元 pk
        //   产生的填充边只落在 pk 的邻居之间（它们两两相连），二跳节点的行不变。
        //   原实现把更新对象取成 U = N(pk) ∪ newset ⇒ 给二跳节点凭空加上
        //   「与 newset 全连」的**假填充边** ⇒ 商图变稠密 ⇒ 度数虚高 ⇒
        //   最小度选错节点 ⇒ 消元序偏离真正的最小度。
        //   实测（10×10 网格，n=100；对照 = 独立实现的精确最小度）：
        //   修正前 nnz(L) = 896、带宽 96；**全部三处修完后 nnz(L) = 656、
        //   带宽 82**，与参考实现**逐位相同**（探针的「首次分歧步 = −1」）。
        //   ⚠ 中间态（只修前两处）为 739 / 96，**不是**最终值——勿据此回退。
        // ⚠ `nbr` 指向邻接池内部，而循环里的 `SetRow` 可能 `Reserve` 搬池
        //   ⇒ 须先把 N(pk) 拷进 `nbrs` 再遍历。
        const int32_t stamp2 = k + n + 1;    // 第二枚版本戳（与 stamp 不撞）
        int32_t uCount = 0;
        for (int32_t t = 0; t < len; ++t) {
            const int32_t w = nbr[t];
            if (w != pk && adj.Deg(w) >= 0 && ver[w] != stamp2) {
                ver[w] = stamp2;
                nbrs[uCount++] = w;
            }
        }
        adj.Clear(pk);
        // ⚠⚠ **更新对象必须是 N(pk)（距离 1），不是 `newset`（距离 2）**
        //   （D-02-d 根因，2026-10-19）：经典 AMD 的商图更新是
        //       ∀ q ∈ N(pk)： A_q ← (A_q \ {pk}) ∪ (newset \ {q})
        // ⚠ 循环体本身（`merged` = A_q\{死节点}、`newNoQ` = newset\{q}、
        //     `MergeUnion` 归并）**正是经典更新**，只是迭代对象写错了。
        for (int32_t t = 0; t < uCount; ++t) {
            const int32_t q = nbrs[t];
            int32_t l3 = 0;
            const int32_t* r3 = adj.Row(q, &l3);
            if (r3 == nullptr) {
                l3 = 0;
            }
            // 先把 r3 中**存活**且不等于 pk 的部分搬到 merged 前段（升序保序）
            // ⚠ 必须剔除**一切**已消元节点（不只 pk）：行里残留的死节点会让度
            //   只增不减，死节点越积越多 ⇒ 最小度彻底失准。
            int32_t m3 = 0;
            for (int32_t u = 0; u < l3 && m3 < cap; ++u) {
                const int32_t w = r3[u];
                if (w != pk && adj.Deg(w) >= 0) {
                    merged[m3++] = w;
                }
            }
            // ⚠⚠ **团 = N(pk)\{q}，不是二跳并集 `newset`**（D-02-d，2026-10-19）：
            //   消元 pk 在填充图里产生的**新边只落在 pk 的邻居之间**
            //   （它们两两相连），**二跳节点不参与**。故经典 AMD 的更新是
            //       ∀ q ∈ N(pk)： A_q ← (A_q \ {已消元}) ∪ (N(pk) \ {q})
            //   本实现原先把 `newset`（= N(pk) ∪ 二跳并集）当作团 ⇒ 给二跳
            //   节点**凭空加上**「与整团全连」的假填充边 ⇒ 商图变稠密 ⇒
            //   度数虚高 ⇒ 最小度选点失准。
            //   对拍（探针 docs/DEFECTS/evidence/probe_amd.cpp，独立参考模型）：
            //     团=N(p)      → nnz(L) = 656（目标）
            //     团=N(p)∪E   → nnz(L) = 896（旧的"并集模型"）
            //   ⚠ `nbrs` 来自 pk 的邻接行，**已升序** ⇒ 归并输入有序。
            int32_t nsNoQ = 0;
            for (int32_t u = 0; u < uCount; ++u) {
                if (nbrs[u] != q) {
                    newNoQ[nsNoQ++] = nbrs[u];
                }
            }
            const int32_t total = MergeUnion(merged, m3, newNoQ, nsNoQ, sorted, cap);
            if (!adj.SetRow(q, sorted, total)) {
                k = -1;
                break;
            }
            heap.Push(PackKey(adj.Deg(q) + ((ext != nullptr) ? ext[q] : 0), q), q);
        }
        if (k < 0) {
            break;
        }
        // 池垃圾累积到阈值即压缩（避免 used_ 线性膨胀）
        if (usedRatioExceeds(adj)) {
            adj.Compact();
        }
    }
    XfMem_Free(sorted);
    XfMem_Free(merged);
    XfMem_Free(newNoQ);
    // ⚠ `nbrs` 此前**只在分配失败路径**被释放（见上方 `st != XF_OK` 块），
    //   成功路径漏释放 ⇒ 每次 AMD/AMDe/CAM 排序泄漏 (n+1) 个 int32
    //   （ASan 实测：10×10 网格 204 次排序泄漏 91456 B / 204 次分配）。
    //   `nbrs` 只在上面的消元循环内被读写，循环结束后不再使用 ⇒ 此处释放安全。
    XfMem_Free(nbrs);
    if (ext != nullptr) { XfMem_Free(ext); }
    XfMem_Free(ver);
    adj.Free();
    if (k < 0) {
        return XF_OOM;
    }
    if (k != n) {
        // 堆提前耗尽：把剩余节点按**节点号升序**补齐（保持双射且确定）
        int8_t* used = nullptr;
        if (AllocT(static_cast<size_t>(n), &used) != XF_OK) {
            return XF_OOM;
        }
        std::memset(used, 0, static_cast<size_t>(n));
        for (int32_t i = 0; i < k; ++i) {
            used[p[i]] = 1;
        }
        for (int32_t i = 0; i < n; ++i) {
            if (used[i] == 0) {
                p[k++] = i;
            }
        }
        XfMem_Free(used);
    }
    return XF_OK;
}

/// 池垃圾比例超阈？（活边估计 = Σ 未消元节点的度）
/// ⚠ 已在上方定义（Adj 之后、OrderAmdLike 之前）。

/// CAM（列近似最小度）：AMD 序上消元树的**后序遍历**。
/// ⚠ 省掉 CAM 的质量消除与吸收（见盒式头「诚实边界 ③」）。
XfStatus OrderCam(const int64_t* rowPtr, const int32_t* colIdx, int64_t n,
                  int32_t symmetric, const SymGraph* g, int32_t* p)
{
    int32_t* amd = nullptr;
    XfStatus st = AllocT(static_cast<size_t>(n), &amd);
    if (st != XF_OK) {
        return st;
    }
    st = OrderAmdLike(g, static_cast<int32_t>(n), nullptr, amd);
    if (st != XF_OK) {
        XfMem_Free(amd);
        return st;
    }
    // ⚠ 调用方先验双射：`XfCsr_SymbolicAnalyze` 把 amd[] 当**行下标**解引用，
    //   一个非法值就是别人文件（`Csr.cpp`）里的野读——本层给不了那边的护栏。
    //   这里把「段错误」降级为干净的 ORDER_REJECT。
    {
        int8_t* mark = nullptr;
        st = AllocT(static_cast<size_t>(n), &mark);
        if (st != XF_OK) {
            XfMem_Free(amd);
            return st;
        }
        std::memset(mark, 0, static_cast<size_t>(n));
        for (int64_t i = 0; i < n; ++i) {
            const int32_t v = amd[i];
            if (v < 0 || v >= static_cast<int32_t>(n) || mark[v] != 0) {
                st = XF_LINALG_ORDER_REJECT;
                break;
            }
            mark[v] = 1;
        }
        XfMem_Free(mark);
    }
    if (st != XF_OK) {
        XfMem_Free(amd);
        return st;
    }
    int32_t* etree = nullptr;
    st = AllocT(static_cast<size_t>(n), &etree);
    if (st != XF_OK) {
        XfMem_Free(amd);
        return st;
    }
    st = XfCsr_SymbolicAnalyze(rowPtr, colIdx, n, amd, symmetric, etree, nullptr,
                              nullptr);
    // ⚠ `amd` **不在此释放**：下面的后序遍历还要读它（`p[k++] = amd[v]`）。
    //   原实现在此 `XfMem_Free(amd)`，遍历读已释放内存 ⇒ heap-use-after-free
    //   （ASan 在 `p[k++] = amd[v]` 处报错；无 ASan 时读到的多半还是旧值，
    //   于是「有时对有时错」）。
    if (st != XF_OK) {
        XfMem_Free(amd);
        XfMem_Free(etree);
        return st;
    }
    // 后序遍历（显式栈，迭代而非递归——消元树深度可达 n）
    const int32_t nn = static_cast<int32_t>(n);
    int32_t* stack = nullptr;
    int32_t* firstKid = nullptr;
    int32_t* nextSib = nullptr;
    st = AllocT(static_cast<size_t>(nn), &stack);
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(nn), &firstKid);
    }
    if (st == XF_OK) {
        st = AllocT(static_cast<size_t>(nn), &nextSib);
    }
    if (st != XF_OK) {
        if (nextSib != nullptr) { XfMem_Free(nextSib); }
        if (firstKid != nullptr) { XfMem_Free(firstKid); }
        if (stack != nullptr) { XfMem_Free(stack); }
        XfMem_Free(amd);
        XfMem_Free(etree);
        return XF_OOM;
    }
    // 子节点链表：按**节点号升序**建（由 etree 顺序扫描天然满足）
    for (int32_t i = 0; i < nn; ++i) {
        firstKid[i] = -1;
        nextSib[i] = -1;
    }
    for (int32_t j = nn - 1; j >= 0; --j) {
        const int32_t pj = etree[j];
        if (pj >= 0 && pj != j) {
            nextSib[j] = firstKid[pj];
            firstKid[pj] = j;
        }
    }
    int32_t sp = 0;
    int32_t k = 0;
    for (int32_t r = 0; r < nn; ++r) {
        if (etree[r] >= 0 && etree[r] != r) {
            continue;   // 只从根出发
        }
        stack[sp++] = r;
        while (sp > 0) {
            const int32_t v = stack[sp - 1];
            if (firstKid[v] >= 0) {
                const int32_t c = firstKid[v];
                firstKid[v] = nextSib[c];       // 弹出该子节点，转入下一子节点
                stack[sp++] = c;
            } else {
                p[k++] = amd[v];                // 后序：子节点全出栈后才出自己
                --sp;
            }
        }
    }
    XfMem_Free(nextSib);
    XfMem_Free(firstKid);
    XfMem_Free(stack);
    XfMem_Free(amd);      // 后序遍历读完才释放（见上方 ⚠）
    XfMem_Free(etree);
    return (k == nn) ? XF_OK : XF_LINALG_ORDER_REJECT;
}

// ── 族内调度（**Create 与 EstimateFill 共用**）────────────────────────────
/// ND 的 `deep` 变体：**更深的剖分** + **实测填充仲裁**。
/// ⚠ 仲裁用 `XfCsr_SymbolicAnalyze` 算出的**精确 nnz(L)**（与
///   `XfOrderStats.nnzFactorEst` **同口径**）⇒ `deep=1` 的填充**保证不劣于**
///   `deep=0`——这是**构造保证**，不是期望：更深的剖分若更差，基础结果原样保留。
/// ⚠ **打平时取更深的那个**：两者填充相同、质量无差别，而更深的那个已付出了
///   更多时间代价 ⇒ 取它可让「设了 `deep`」在结果上**可观测**（指纹不同）。
/// ⚠ 失败路径零副作用：本函数只读图与矩阵，临时缓冲自行分配并释放；
///   `perm` 在失败时保持调用方给的内容。
XfStatus NdDeepArbitrate(const int64_t* rowPtr, const int32_t* colIdx, int64_t n,
                         int32_t sym, const SymGraph* g, int32_t nn, int32_t* perm)
{
    int32_t* alt = nullptr;
    XfStatus st = AllocT(static_cast<size_t>(nn), &alt);
    if (st != XF_OK) {
        return st;
    }
    st = OrderNd(g, nn, alt, DeepLeafSize(nn));
    if (st != XF_OK) {
        XfMem_Free(alt);
        return st;
    }
    int64_t nnzBase = 0;
    int64_t nnzAlt = 0;
    const XfStatus s1 = XfCsr_SymbolicAnalyze(rowPtr, colIdx, n, perm, sym, nullptr,
                                               nullptr, &nnzBase);
    const XfStatus s2 = XfCsr_SymbolicAnalyze(rowPtr, colIdx, n, alt, sym, nullptr,
                                               nullptr, &nnzAlt);
    if (s1 == XF_OK && s2 == XF_OK && nnzAlt <= nnzBase) {
        std::memcpy(perm, alt, static_cast<size_t>(nn) * sizeof(int32_t));
    }
    XfMem_Free(alt);
    if (s1 != XF_OK) {
        return s1;
    }
    return s2;
}

/// 按算法族产出置换（**`XfOrder_Create` 与 `XfOrder_EstimateFill` 共用同一份**
/// ⇒ 预估与实际**同口径**，不可能再出现「预估走一条路、实际走另一条路」）。
/// @param deep 1 = 允许更久的排序换更少填充（**仅 ND/NDS 支持**；族支持性已在
///              入口用 `DeepSupported` 判过 ⇒ 这里只需处理支持的族）。
XfStatus OrderDispatch(const int64_t* rowPtr, const int32_t* colIdx, int64_t n,
                       int32_t sym, int32_t kind, const int32_t* extDeg,
                       int32_t deep, const SymGraph* g, int32_t* perm)
{
    const int32_t nn = static_cast<int32_t>(n);
    if (kind == XF_ORDER_NATURAL) {
        OrderNatural(nn, perm);
        return XF_OK;
    }
    if (kind == XF_ORDER_RCM) {
        return OrderRcm(g, nn, perm);
    }
    if (kind == XF_ORDER_ND || kind == XF_ORDER_NDS) {
        const XfStatus st = OrderNd(g, nn, perm);
        if (st != XF_OK || deep == 0) {
            return st;
        }
        return NdDeepArbitrate(rowPtr, colIdx, n, sym, g, nn, perm);
    }
    if (kind == XF_ORDER_AMD) {
        return OrderAmdLike(g, nn, nullptr, perm);
    }
    if (kind == XF_ORDER_AMDE) {
        if (extDeg == nullptr) {
            return OrderAmdLike(g, nn, nullptr, perm);   // 等价于 AMD
        }
        return OrderAmdLike(g, nn, extDeg, perm);
    }
    return OrderCam(rowPtr, colIdx, n, sym, g, perm);   // XF_ORDER_COLAMD
}

// ── 指纹 ────────────────────────────────────────────────────────────────
/// 置换的位级指纹：FNV-1a，**按字节显式展开** ⇒ 与主机字节序无关。
uint64_t Fingerprint(const int32_t* p, int64_t n)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (int64_t i = 0; i < n; ++i) {
        const uint32_t v = static_cast<uint32_t>(p[i]);
        for (int32_t b = 0; b < 4; ++b) {
            const uint8_t byte = static_cast<uint8_t>((v >> (8 * b)) & 0xFFu);
            h ^= static_cast<uint64_t>(byte);
            h *= 0x100000001B3ull;
        }
    }
    return h;
}

}  // namespace

// =============================================================================
//  公共入口（Ordering.h）
// =============================================================================
extern "C" {

XfStatus XfOrder_Create(XfArena* arena, XfMat mat, XfOrderingKind kind,
                        const XfOrderingOpts* opts, XfOrdering* order)
{
    if (arena == nullptr || order == nullptr) {
        return XF_BAD_PARAM;
    }
    const int32_t k = static_cast<int32_t>(kind);
    if (k < 0 || k > 7) {
        return XF_BAD_PARAM;
    }
    int32_t deep = 0;
    int64_t fillLimit = 0;
    const int32_t* extDeg = nullptr;
    int32_t extDegNums = 0;
    if (opts != nullptr) {
        if (opts->structSize != static_cast<int32_t>(sizeof(XfOrderingOpts))) {
            return XF_BAD_PARAM;
        }
        // ⚠ **ORDER-OPTS：兑现公共头对 `coarsenRatio` 的取值承诺**（`Ordering.h`
        //   的字段注释：「须 ∈ (0,1)」）。原实现是 `(void)coarsen;` ⇒ 读入即丢弃
        //   ⇒ **越界值被静默接受**（0.0 / 1.0 / −0.5 / 2.0 全部照单全收）。
        //   现在：越界（含 NaN）与「非默认的合法值」都 ⇒ XF_BAD_PARAM，
        //   且**判在任何分配之前** ⇒ 失败零副作用（出参 `order` 未被写）。
        //   ⚠ **零值 = 未设置**（零初始化的版本化结构体的常规写法）⇒ 取默认 0.1。
        if (!CoarsenRatioAccepted(static_cast<double>(opts->coarsenRatio))) {
            return XF_BAD_PARAM;
        }
        deep = opts->deep;
        fillLimit = opts->fillLimit;
        extDeg = opts->externalDeg;
        extDegNums = opts->externalDegNums;
    }

    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = 0;
    int32_t valueKind = 0;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry,
                                   &valueKind));
    if (n <= 0 || n > INT32_MAX) {
        return XF_LINALG_ORDER_REJECT;
    }
    if (extDeg != nullptr) {
        // ⚠ **ORDER-EXTDEG：兑现公共头承诺的长度语义**（`Ordering.h` 对
        //   `externalDegNums` 的承诺：「`externalDeg` 非空时须 == 矩阵阶数」）。
        //   原实现此处是**占位** `if (extDeg != nullptr) { (void)0; }` ⇒ 长度**从未**
        //   被校验 ⇒ 调用方传错长度不被发现：短于阶数时内核会**越界读**调用方的
        //   数组（`OrderAmdLike` 按 `extDeg[0..n-1]` 读），长于阶数时多出的尾巴
        //   被静默忽略。症状与 D-02 系列「对称存储静默忽略」同族——**不崩、不报错，
        //   只让结果悄悄变错**，故在入口就拒。
        // ⚠ **判据不按 kind 分支**：`externalDegNums` 的承诺以「`externalDeg` 非空」
        //   为条件（`Ordering.h` 字段注释），与调用方请求哪个算法族无关；只有**取值**
        //   被 AMDe 消费（其余族忽略取值，但仍不得容忍长度不自洽的数组）。
        //   `externalDeg == nullptr` 时**不校验**——契约对该情形未作任何约束，
        //   而 `externalDegNums` 届时只是一个无对应数组的计数。
        // ⚠ **校验点选在此处**（阶数已知、**任何分配之前**）⇒ 失败**零副作用**：
        //   Arena 未分配、图未建、排序未跑、出参 `order` 未被写（`Ordering.h` 失败矩阵：
        //   「保持原值」）。放在更靠后（如 `OrderAmdLike` 内）会先分配再失败。
        if (static_cast<int64_t>(extDegNums) != n) {
            return XF_BAD_PARAM;
        }
    }
    if (k == XF_ORDER_METIS) {
        // 本层**不内置** METIS：未注册后端时明确报未实现，**不**静默退回自然序
        return XF_NOT_IMPLEMENTED;
    }
    // ⚠ **ORDER-OPTS：`deep` 的族支持性**（`deep=1` 目前**仅 ND/NDS** 实现）。
    //   判据放在**任何分配之前** ⇒ 拒绝时零副作用。⚠ 放在 METIS 判据**之后**：
    //   METIS 本层根本没实现 ⇒ 对它谈「更深的搜索」没有意义（返回未实现更贴切）。
    if (!DeepSupported(k, deep)) {
        return XF_BAD_PARAM;
    }
    // 非自然序的「此处不该排序」判据：阶数过小 / 模式退化
    if (k != XF_ORDER_NATURAL && (n < 2 || nnz == 0)) {
        return XF_LINALG_ORDER_REJECT;
    }
    const int32_t nn = static_cast<int32_t>(n);
    const int32_t sym = (symmetry == XF_MAT_SYMMETRIC) ? 1 : 0;

    int32_t* perm = nullptr;
    int32_t* invPerm = nullptr;
    XfStatus st = ArenaCallocT(arena, static_cast<size_t>(nn), &perm);
    if (st == XF_OK) {
        st = ArenaCallocT(arena, static_cast<size_t>(nn), &invPerm);
    }
    if (st != XF_OK) {
        return st;   // Arena 内存随 Arena 整体释放，无需回滚
    }

    SymGraph g;
    g.off = nullptr;
    g.adj = nullptr;
    g.n = 0;
    g.nnz = 0;
    bool needGraph = (k != XF_ORDER_NATURAL);
    if (needGraph) {
        st = BuildSymGraph(rowPtr, colIdx, n, 1, &g);   // 排序一律用对称化图
        if (st != XF_OK) {
            return st;
        }
    }

    // ⚠ **ORDER-OPTS：族内调度改走共用实现** `OrderDispatch` ⇒ 与
    //   `XfOrder_EstimateFill` **同一份代码**（预估与实际同口径，不可能分叉）。
    //   ND/NDS 的 `deep=1` 分支也在其中（更深的剖分 + 实测填充仲裁）。
    st = OrderDispatch(rowPtr, colIdx, n, sym, k, extDeg, deep, &g, perm);
    FreeGraph(&g);
    if (st != XF_OK) {
        return st;
    }

    // 双射校验 + 逆置换（`Ordering.h` 不变量：`invPerm[perm[k]] == k`）
    for (int32_t i = 0; i < nn; ++i) {
        invPerm[i] = -1;
    }
    for (int32_t i = 0; i < nn; ++i) {
        const int32_t v = perm[i];
        if (v < 0 || v >= nn || invPerm[v] != -1) {
            return XF_LINALG_ORDER_REJECT;   // 非双射：宁可拒也不给半对的置换
        }
        invPerm[v] = i;
    }

    // 填充与带宽统计
    int64_t nnzL = 0;
    st = XfCsr_SymbolicAnalyze(rowPtr, colIdx, n, perm, sym, nullptr, nullptr, &nnzL);
    if (st != XF_OK) {
        return st;
    }
    if (fillLimit > 0 && nnzL > fillLimit) {
        return XF_LINALG_FILL_EXCEED;   // 不写出参：调用方应改用迭代法
    }
    int32_t* nat = nullptr;
    if (AllocT(static_cast<size_t>(nn), &nat) != XF_OK) {
        return XF_OOM;
    }
    OrderNatural(nn, nat);
    const int64_t bwNat = XfCsr_BandwidthOf(rowPtr, colIdx, n, nat, sym);
    const int64_t bw = XfCsr_BandwidthOf(rowPtr, colIdx, n, invPerm, sym);
    XfMem_Free(nat);

    int32_t identity = 1;
    for (int32_t i = 0; i < nn; ++i) {
        if (perm[i] != i) {
            identity = 0;
            break;
        }
    }

    void* impl = nullptr;
    st = XfArena_Calloc(arena, sizeof(OrdImpl), &impl);
    if (st != XF_OK) {
        return st;
    }
    OrdImpl* o = static_cast<OrdImpl*>(impl);
    o->arena = arena;
    o->perm = perm;
    o->invPerm = invPerm;
    o->n = n;
    o->nnzInput = nnz;
    o->nnzFactorEst = nnzL;
    o->bandwidth = bw;
    o->bandwidthNat = bwNat;
    o->fingerprint = Fingerprint(perm, n);
    o->identity = identity;
    o->kind = k;
    // ⚠ XfOrdering 在公共头里只有前向声明（不完整类型），C++ **禁止**对不完整
    //   类型做类型化赋值，故按字节写入句柄槽位——与 Core/Handle.h 的句柄位
    //   布局同款做法，不对不完整类型的布局做任何假设。
    void* slot = static_cast<void*>(order);
    std::memcpy(slot, &impl, sizeof(void*));
    return XF_OK;
}

XfStatus XfOrder_AskPerm(const XfOrdering* order, const int32_t** perm,
                         const int32_t** invPerm)
{
    OrdImpl* o = ResolveOrd(order);
    if (o == nullptr) {
        return XF_BAD_PARAM;
    }
    if (perm != nullptr) {
        *perm = o->perm;
    }
    if (invPerm != nullptr) {
        *invPerm = o->invPerm;
    }
    return XF_OK;
}

XfStatus XfOrder_MapRow(const XfOrdering* order, int64_t row, int64_t* newRow)
{
    OrdImpl* o = ResolveOrd(order);
    if (o == nullptr || newRow == nullptr) {
        return XF_BAD_PARAM;
    }
    if (row < 0 || row >= o->n) {
        return XF_BAD_PARAM;
    }
    *newRow = o->invPerm[row];   // 旧编号 → 新编号（方向不可写反，见 @note）
    return XF_OK;
}

XfStatus XfOrder_Apply(const XfOrdering* order, XfMat mat)
{
    OrdImpl* o = ResolveOrd(order);
    if (o == nullptr) {
        return XF_BAD_PARAM;
    }
    int64_t* rowPtr = nullptr;
    int32_t* colIdx = nullptr;
    XF_PROPAGATE(XfCsr_PatternWrite(mat, &rowPtr, &colIdx));
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = 0;
    int32_t valueKind = 0;
    XF_PROPAGATE(XfCsr_PatternView(mat, nullptr, nullptr, &n, &nnz, &symmetry,
                                   &valueKind));
    if (n != o->n || nnz != o->nnzInput) {
        // 模式与排序来源不同构：**不改矩阵**——半重排后失败会让模式与数值
        // 错位，而该状态无法从接口上察觉（`Ordering.h` `@retval`）。
        return XF_BAD_PARAM;
    }
    const int32_t sym = (symmetry == XF_MAT_SYMMETRIC) ? 1 : 0;
    int32_t w = 0;
    if (valueKind == XF_VALUE_F64) { w = 8; }
    else if (valueKind == XF_VALUE_F32 || valueKind == XF_VALUE_I32) { w = 4; }
    else { return XF_BAD_PARAM; }
    void* values = nullptr;
    XF_PROPAGATE(XfCsr_ValueWrite(mat, &values));

    // 新模式：新行 i' = 原行 perm[i']，新列 = invPerm[原列]
    //   先计数后填充，行内升序。
    // ⚠ **对称存储只保留下三角**（`Sparse.h` 的存储契约）：重排后落在上三角的
    //   条目要**归位**到下三角，而不是"多写一份"——写两份会让条目数变成
    //   `2·nnz − 对角数`，与矩阵实际持有的 `nnz` 不符 ⇒ 末尾的 `acc != nnz` 判据
    //   必然触发 ⇒ `XfOrder_Apply` 恒返回 `XF_BAD_PARAM`（D-02-e 的根因）。
    int64_t* nrp = nullptr;
    void* p = nullptr;
    {
        if (XfMem_Alloc(static_cast<size_t>(n + 1) * sizeof(int64_t), &p)
                != XF_OK) {
            return XF_OOM;
        }
        nrp = static_cast<int64_t*>(p);
    }
    for (int64_t i = 0; i <= n; ++i) {
        nrp[i] = 0;
    }
    for (int32_t i = 0; i < n; ++i) {
        const int32_t oldRow = o->perm[i];
        for (int64_t k = rowPtr[oldRow]; k < rowPtr[oldRow + 1]; ++k) {
            const int32_t newCol = o->invPerm[colIdx[k]];
            if (sym != 0 && newCol > i) {
                // ⚠ 对称**半**存储：重排后这一项落在新矩阵的**上三角**，而本层
                //   的对称存储只保留下三角 ⇒ 归位到 (行=newCol, 列=i)。
                //   值不变：A[oldRow][oldCol] ≡ A[oldCol][oldRow]（对称）。
                ++nrp[static_cast<int64_t>(newCol) + 1];
            } else {
                ++nrp[static_cast<int64_t>(i) + 1];
            }
        }
    }
    for (int64_t i = 0; i < n; ++i) {
        nrp[i + 1] += nrp[i];
    }
    int32_t* ncol = nullptr;
    int32_t* nsrc = nullptr;
    {
        // ⚠ 容量取 `nrp[n] + 1`（= 补全并归位后的条目数）。
        //   ⚠ 对称半存储经"归位到下三角"后条目数**恒等于 `nnz`**（每条无向
        //   边在任意置换下都恰好贡献一个下三角条目），故这里不会写穿缓冲；
        //   仍按 `nrp[n]` 分配是稳妥写法（一般矩阵下 `nrp[n] == nnz`）。
        const int64_t cap = nrp[n] + 1;
        void* pc = nullptr;
        void* pv = nullptr;
        if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pc)
                != XF_OK) {
            XfMem_Free(nrp);
            return XF_OOM;
        }
        if (XfMem_Alloc(static_cast<size_t>(cap) * sizeof(int32_t), &pv)
                != XF_OK) {
            XfMem_Free(nrp);
            XfMem_Free(pc);
            return XF_OOM;
        }
        ncol = static_cast<int32_t*>(pc);
        nsrc = static_cast<int32_t*>(pv);   // ⚠ 复用为「源数值下标」
    }
    {
        // ⚠ 游标必须是 **int64**：`nrp` 是 int64 数组。原实现声明 int32 却按
        //   `sizeof(int32_t)` 拷贝 ⇒ 只拷进一半字节，尾部读到垃圾 ⇒ `cur[r2]`
        //   越界读写（堆破坏）。偏移量本来就可能超过 int32（大矩阵）。
        int64_t* cur = nullptr;
        if (AllocT(static_cast<size_t>(n + 1), &cur) != XF_OK) {
            XfMem_Free(nrp); XfMem_Free(ncol); XfMem_Free(nsrc);
            return XF_OOM;
        }
        std::memcpy(cur, nrp, static_cast<size_t>(n + 1) * sizeof(int64_t));
        for (int32_t i = 0; i < n; ++i) {
            const int32_t oldRow = o->perm[i];
            for (int64_t k = rowPtr[oldRow]; k < rowPtr[oldRow + 1]; ++k) {
                const int32_t oldCol = colIdx[k];
                const int32_t newCol = o->invPerm[oldCol];
                if (sym != 0 && newCol > i) {
                    // 归位到下三角 (行=newCol, 列=i)：见上方计数处的说明
                    const int64_t s2 = cur[newCol]++;
                    ncol[s2] = static_cast<int32_t>(i);
                    nsrc[s2] = static_cast<int32_t>(k);
                } else {
                    const int64_t s1 = cur[i]++;
                    ncol[s1] = newCol;
                    nsrc[s1] = static_cast<int32_t>(k);
                }
            }
        }
        XfMem_Free(cur);
    }
    // 行内升序 + 去重：排序时同步搬运「源数值下标」，保证数值随模式同行迁移
    for (int64_t i = 0; i < n; ++i) {
        const int64_t b = nrp[i];
        const int64_t e = nrp[i + 1];
        for (int64_t t = b + 1; t < e; ++t) {
            const int32_t key = ncol[t];
            const int32_t src = nsrc[t];
            int64_t u = t - 1;
            while (u >= b && ncol[u] > key) {
                ncol[u + 1] = ncol[u];
                nsrc[u + 1] = nsrc[u];
                --u;
            }
            ncol[u + 1] = key;
            nsrc[u + 1] = src;
        }
        int64_t wr = b;
        for (int64_t t = b; t < e; ++t) {
            if (t == b || ncol[t] != ncol[wr - 1]) {
                ncol[wr] = ncol[t];
                nsrc[wr] = nsrc[t];
                ++wr;
            }
        }
        nrp[i + 1] = wr;
    }
    int64_t acc = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t endAfter = nrp[i + 1];
        nrp[i] = acc;
        acc = endAfter;
    }
    nrp[n] = acc;

    // 写回矩阵（大小必须相等才原地覆盖——不同构已在入口拦）
    if (acc != nnz) {
        XfMem_Free(nrp);
        XfMem_Free(ncol);
        XfMem_Free(nsrc);
        return XF_BAD_PARAM;   // ⚠ 保守：宁可失败也不写半个模式
    }
    // 先把数值搬到临时区，再覆盖模式与数值（顺序反了会毁掉源数据）
    void* tmpVal = nullptr;
    if (XfMem_Alloc(static_cast<size_t>(nnz + 1) * static_cast<size_t>(w), &tmpVal)
            != XF_OK) {
        XfMem_Free(nrp);
        XfMem_Free(ncol);
        XfMem_Free(nsrc);
        return XF_OOM;
    }
    {
        char* dst = static_cast<char*>(tmpVal);
        const char* src = static_cast<const char*>(values);
        for (int64_t t = 0; t < nnz; ++t) {
            std::memcpy(dst + static_cast<size_t>(t) * static_cast<size_t>(w),
                        src + static_cast<size_t>(nsrc[t]) * static_cast<size_t>(w),
                        static_cast<size_t>(w));
        }
    }
    std::memcpy(rowPtr, nrp, static_cast<size_t>(n + 1) * sizeof(int64_t));
    std::memcpy(colIdx, ncol, static_cast<size_t>(nnz) * sizeof(int32_t));
    std::memcpy(values, tmpVal, static_cast<size_t>(nnz) * static_cast<size_t>(w));
    XfMem_Free(tmpVal);
    XfMem_Free(nrp);
    XfMem_Free(ncol);
    XfMem_Free(nsrc);
    return XF_OK;
}

XfStatus XfOrder_AskStats(const XfOrdering* order, XfOrderStats* stats)
{
    OrdImpl* o = ResolveOrd(order);
    if (o == nullptr || stats == nullptr) {
        return XF_BAD_PARAM;
    }
    if (stats->structSize != static_cast<int32_t>(sizeof(XfOrderStats))) {
        return XF_BAD_PARAM;
    }
    stats->identity = o->identity;
    stats->nnzInput = o->nnzInput;
    stats->nnzFactorEst = o->nnzFactorEst;
    stats->bandwidth = o->bandwidth;
    stats->bandwidthNat = o->bandwidthNat;
    stats->fingerprint = o->fingerprint;
    return XF_OK;
}

XfStatus XfOrder_AskFingerprint(const XfOrdering* order, uint64_t* fingerprint)
{
    OrdImpl* o = ResolveOrd(order);
    if (o == nullptr || fingerprint == nullptr) {
        return XF_BAD_PARAM;
    }
    *fingerprint = o->fingerprint;
    return XF_OK;
}

XfStatus XfOrder_EstimateFill(XfMat mat, XfOrderingKind kind,
                              const XfOrderingOpts* opts,
                              int64_t* estFactorNums, int64_t* estBandwidth)
{
    if (estFactorNums == nullptr) {
        return XF_BAD_PARAM;
    }
    const int32_t k = static_cast<int32_t>(kind);
    if (k < 0 || k > 7) {
        return XF_BAD_PARAM;
    }
    if (k == XF_ORDER_METIS) {
        return XF_NOT_IMPLEMENTED;
    }
    if (opts != nullptr && opts->structSize != static_cast<int32_t>(sizeof(XfOrderingOpts))) {
        return XF_BAD_PARAM;
    }
    // ⚠ **ORDER-OPTS：本入口与 `XfOrder_Create` 用**同一份选项判据**
    //   （公共头 `Ordering.h` 承诺「opts 须与随后 `XfOrder_Create` 同口径」）：
    //   `coarsenRatio` 的取值域、`deep` 的族支持性，一个不漏。
    int32_t deep = 0;
    if (opts != nullptr) {
        if (!CoarsenRatioAccepted(static_cast<double>(opts->coarsenRatio))) {
            return XF_BAD_PARAM;
        }
        deep = opts->deep;
    }
    if (!DeepSupported(k, deep)) {
        return XF_BAD_PARAM;
    }
    const int64_t* rowPtr = nullptr;
    const int32_t* colIdx = nullptr;
    int64_t n = 0;
    int64_t nnz = 0;
    int32_t symmetry = 0;
    XF_PROPAGATE(XfCsr_PatternView(mat, &rowPtr, &colIdx, &n, &nnz, &symmetry,
                                   nullptr));
    if (n <= 0) {
        return XF_LINALG_ORDER_REJECT;
    }
    // ⚠ **ORDER-ESTFILL：外部度长度校验必须与 `XfOrder_Create` 同一份判据**
    //   （公共头 `Ordering.h:231` 承诺「opts 须与随后 `XfOrder_Create` 同口径」）。
    //   原实现里本入口**完全不读** `opts->externalDeg` ⇒ 既不校验长度、也不把外部度
    //   计入预估：AMDe 的预估 ≡ 普通 AMD ⇒ 对 AMDe **系统性低估填充**。
    //   ⚠ **校验点**选在**阶数已知、任何分配之前** ⇒ 失败**零副作用**（未建图、
    //     未排序、**出参保持原值**，`Ordering.h` 失败矩阵）。校验晚一步则本入口
    //     会**自己**按阶数去读调用方长度不足的数组（越界读）。
    // ⚠ **判据不按 kind 分支**（与 Create 的 ORDER-EXTDEG 修法同款）：承诺以
    //   「指针非空」为条件；`externalDeg == nullptr` 时不校验（契约未约束）。
    const int32_t* extDeg = nullptr;
    int32_t extDegNums = 0;
    if (opts != nullptr) {
        extDeg = opts->externalDeg;
        extDegNums = opts->externalDegNums;
    }
    if (extDeg != nullptr && static_cast<int64_t>(extDegNums) != n) {
        return XF_BAD_PARAM;
    }
    if (k != XF_ORDER_NATURAL && (n < 2 || nnz == 0)) {
        return XF_LINALG_ORDER_REJECT;
    }
    const int32_t nn = static_cast<int32_t>(n);
    const int32_t sym = (symmetry == XF_MAT_SYMMETRIC) ? 1 : 0;
    int32_t* perm = nullptr;
    if (AllocT(static_cast<size_t>(nn), &perm) != XF_OK) {
        return XF_OOM;
    }
    XfStatus st = XF_OK;
    SymGraph g;
    g.off = nullptr;
    g.adj = nullptr;
    g.n = 0;
    g.nnz = 0;
    if (k != XF_ORDER_NATURAL) {
        st = BuildSymGraph(rowPtr, colIdx, n, 1, &g);
    }
    if (st == XF_OK) {
        // ⚠ **ORDER-OPTS：与 `XfOrder_Create` **共用同一份** `OrderDispatch`**
        //   ⇒ 预估与实际同口径（同一建图、同一排序、同一份 `opts.externalDeg`、
        //   同一套 `deep` 仲裁）⇒ 两者**逐位相等**，不可能分叉。
        //   （ORDER-ESTFILL 修的是「AMDe 分支丢外部度」；本次把它收进共用实现
        //     ⇒ 今后新增分支只需改一处。）
        st = OrderDispatch(rowPtr, colIdx, n, sym, k, extDeg, deep, &g, perm);
    }
    FreeGraph(&g);
    if (st == XF_OK) {
        int64_t nnzL = 0;
        st = XfCsr_SymbolicAnalyze(rowPtr, colIdx, n, perm, sym, nullptr, nullptr,
                                   &nnzL);
        if (st == XF_OK) {
            *estFactorNums = nnzL;
            if (estBandwidth != nullptr) {
                int32_t* inv = nullptr;
                if (AllocT(static_cast<size_t>(nn), &inv)
                        != XF_OK) {
                    st = XF_OOM;
                } else {
                    for (int32_t i = 0; i < nn; ++i) {
                        inv[perm[i]] = i;
                    }
                    *estBandwidth = XfCsr_BandwidthOf(rowPtr, colIdx, n, inv, sym);
                    XfMem_Free(inv);
                }
            }
        }
    }
    XfMem_Free(perm);
    return st;
}

}  // extern "C"
