/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Sparse.h
 *  模块:   linalg（L2） / sparse（稀疏矩阵与直解契约）
 *  职责:   稀疏矩阵存储、装配模式、直接法与迭代法的跨层契约
 *          （`txt/XF/04_线性代数与稀疏求解设计.md`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **L2 不认 FEM，这是硬纪律**：本层的接口里没有"节点""单元""自由度"，
 *      只有行/列/值。它只依赖 `XfField`（向量）与自己的矩阵格式。
 *      价值有三：①单元/材料/装配的改动打不到求解器；②求解器可被独立
 *      基准与替换（MUMPS/PaStiX 兼容的接口，未来可换后端而不动上层）；
 *      ③YALMIP/Modelica 类外部调用方也能直接用本层做自定义离散。
 *
 *      **两遍装配是唯一合法的矩阵构造路径**：先 `XfMat_CreatePattern`
 *      （只算行指针与列索引，不放数值），再 `XfMat_Assemble`（只填数值）。
 *      原因在 `04 篇 §2.2`：单遍装配要么按上界预分配（典型浪费 30–60%
 *      内存，GA 的直接瓶颈），要么逐行 realloc（碎片 + 拷贝）。
 *      两遍法把"模式"与"数值"分离，模式一旦建立，**整个分析步复用**——
 *      非线性迭代的每一增量都只是重填数值。
 *
 *      **对称性只由调用方声明，本层不推断、不抽查**：`XfMatSymmetry` 决定直解器
 *      只存下三角还是全矩阵。声明错（把非对称矩阵标成对称）会得到**看起来
 *      合理但错误**的结果。⚠ **本头原写的「Solve 前做 1e-3 随机向量对称性抽查」
 *      已删除（rev4）**，三条理由：① **随机抽样违反确定性纪律**（`23 篇 §3`：
 *      同一输入必须逐位相同，而抽样点不同会让同一矩阵的结论不同——同一个矩阵
 *      在两次求解里可能一次通过、一次报 XF_LINALG_ILL_COND）；② 它与本段「只由调用方
 *      声明、不由本层推断」**自相矛盾**（抽查本身就是一种推断）；③ 它给每次
 *      求解加 O(nnz) 开销。⇒ **显式校验走 `Oper.h` 的 `XfMat_CheckSymmetry`
 *      （确定性、调用方按需自行调用）**；本层不自动做。
 *
 *      **确定性**：矩阵非零元顺序由**装配顺序**决定，而装配顺序由域号与
 *      单元号的固定排序决定。直解中的填充（fill-in）由排序算法决定，
 *      排序算法本身是确定性的（无哈希序依赖）。⇒ 数值结果与线程数无关。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity
 *  导出:   XfMatDesc、XfMatSymmetry、XfSolverKind、XfSolverOpts、
 *          XfSolveReport、XfMat_CreatePattern、XfMat_Data、XfMat_Assemble、
 *          XfMat_Zero、XfMat_Nnz、XfMat_Solve、XfMat_Factorize、XfMat_Destroy
 *  不变量: 模式建立后行指针/列索引不变；Assemble 不改变模式；行内列索引升序
 *  线程:   单个矩阵 ctx-confined；不同矩阵可被不同线程并发求解
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B2：接缝契约冻结）
 *      2026-10-11  rev2  **首次冻结前的缺陷修正**（ABI 快照尚未生成，成本最低）：
 *                        ① 补 `XfMat_Data` 声明——`XfMat_CreatePattern` 的 @note
 *                           引用它却从未声明，属幽灵 API；装配的批量填值快路径
 *                           （千万自由度下唯一可接受的方式）需要它；
 *                        ② 「导出」清单补 `XfMat_Zero` 与 `XfMat_Data`；
 *                        ③ `factorNums` 的口径在 @note 中明确为 **int32 且仅在
 *                           fill 未超 `fillLimit` 时有意义**（3D 因子非零元数可达
 *                           1e10 量级，int32 会溢出——溢出比不报更糟，故改为
 *                           明确标注其适用区间而非改类型，改类型会动 ABI 布局）。
 *                        ⚠ 上述均为**修正**而非新增能力，仍属 0.1.0 的 B2 批次。
 *      2026-10-12  rev3  **末尾追加一个字段**（ABI 只增不改，本批次唯一获准修改）：
 *                        `XfMatDesc.rowOwner`（行→域归属，追加在结构体末尾）。
 *                        为何追加：①G-04-9 登记"无行→域归属入口"，而并行装配的
 *                        纪律（域 d 只写 `rowOwner == d` 的行，`04 篇 §9.4`）
 *                        在结构体与入口两处都无处落地；②本字段是 8 字节指针，
 *                        追加在末尾**不占用** `valueKind` 之后的隐式 4 字节空洞，
 *                        故既有字段的偏移量全部不变（仅 `sizeof` 由 64 变 72）。
 *                        为何是"追加"而不是"改造"：`structSize` 首字段使按旧头
 *                        编译的调用方在 `XfMat_CreatePattern` 入口即被
 *                        XF_BAD_PARAM **大声拒绝**，而不是带着错位的描述符继续算。
 *                        为何不改既有字段：`domainNums` 之后加 4 字节字段会复用
 *                        隐式填充（G-04-6），本字段是 8 字节指针，不触发该问题。
 *                        ⚠ 该追加需在**下一次 ABI 快照生成前**合入；快照一旦入库
 *                        打 tag，再动 `XfMatDesc` 即为破坏性变更。
 *      2026-10-20  rev4  **冻结头与 Status.h 的段内码对账**（纯文档修正，接口与
 *                        ABI 未动；`abi.py --check` 条目数不变）：
 *                        ① **补齐 `XfMat_Solve` / `XfMat_Factorize` 的失败矩阵**：
 *                           原矩阵只承诺 `BAD_PARAM`/`NO_CONVERGE`/`OOM`，而
 *                           `Core/Status.h` 的 L2 段**早已存在** `SINGULAR`(1)、
 *                           `ILL_COND`(3)、`FILL_EXCEED`(6)、`NO_BACKEND`(8)、
 *                           `BACKEND_CAP`(9) 五个码，`Backend.h` 的
 *                           `XfFallbackPolicy.onSingular` 与 `XF_BACKEND_WHY_*`
 *                           也**早已按「奇异可降级」设计** ⇒ 原矩阵是**漏写**，
 *                           不是「禁止使用」。补写后 GATE-UNI 的「奇阵必须报
 *                           XF_LINALG_SINGULAR」才在冻结契约下**可满足**。
 *                        ② **删除随机向量对称性抽查**（见文件头说明段）：它违反
 *                           确定性纪律（`23 篇 §3`），且与「对称性只由调用方声明」
 *                           自相矛盾；显式校验改由 `Oper.h` 的
 *                           `XfMat_CheckSymmetry` 承担。
 *                        ③ **写明 `XF_ITER_PCG` 的归属**：本入口无预条件器通道
 *                           ⇒ PCG 另立新头 `Linalg/Iter.h`（待建），本入口对该
 *                           kind 返 `XF_NOT_IMPLEMENTED`（不伪装成功）。
 *                        ④ **写明 `Factorize` 不降级**（降级只归 `XfMat_Solve`）。
 *                        ⚠ 以上均为**契约兑现与自洽性修正**，非新增能力。
 *      2026-10-20  rev5  **`XfMat_Solve` / `XfMat_Factorize` 失败矩阵补写**
 *                        （纯文档，接口与 ABI 未动；
 *                        依据 ADR-0028：冻结头的失败矩阵必须与实现**实际返回**的
 *                        状态码逐条对账 ⇒ 矩阵漏写 = 调用方无从知道会收到什么）：
 *                        ① **补 `XF_NOT_IMPLEMENTED`**：迭代族（`XF_ITER_PCG` 等）
 *                           归 `Linalg/Iter.h`，本入口**实际返回**该码
 *                           （`Solve.cpp:1265`）——rev4 只在 @note 写了该行为，
 *                           @return 矩阵未列该码；
 *                        ② **补 `XF_OOM`**：`opts.memoryLimitBytes` 超限**实际返回**
 *                           该码（`Solve.cpp:1043` 工作缓冲超限、`:1159` 因子超限）
 *                           ——rev4 的矩阵只有 `Factorize` 侧写了 OOM；
 *                        ③ **补长度/值型错配的码**：实现**当前返回** `XF_BAD_PARAM`
 *                           （`Solve.cpp:1342-1345`）⇒ 本头如实写实现事实；⚠ 同层
 *                           `Oper.h` 对同一类错误用 `XF_LINALG_SHAPE` ⇒ **同层同错
 *                           两码**；**统一方向已由负责人裁定为 `XF_LINALG_SHAPE`**
 *                           （D-06 裁定 4「同层同错同码」+ D-08 裁定 16），但**改实现
 *                           + 改既有测试断言属判据变更 ⇒ 另立项目实施** ⇒ 本头
 *                           当前仍写实现事实，**不改实现、不改既有测试断言**；
 *                        ④ **连带订正 @warning**：本层**无后端注册表** ⇒ 超限**不降级**
 *                           （`report->fallback` 恒 0）而是报 `XF_OOM` ⇒ 原 @warning
 *                           描述的"降级即置 1"在当前版本**不可达**；
 *                        ⑤ **补 `XfMat_Factorize` 的 `XF_NOT_IMPLEMENTED`**：把
 *                           「PCG 归 `Iter.h`」在冻结头里落全——本入口与
 *                           `XfMat_Solve` 共用同一实现路径（`Solve.cpp:1399-1409`），
 *                           迭代族判断同处（`:1262-1265`）⇒ **也实际返回**该码；
 *                        ⑥ **标注 `XF_LINALG_NO_BACKEND` / `XF_LINALG_BACKEND_CAP`
 *                           「本层当前不可达」**：本层无后端注册表 ⇒ 实现**从不返回**
 *                           这两个码（rev4 误列）⇒ **不删**（删属改契约，须走 minor
 *                           提升 + 接口评审），改为标注保留以备后端接入后的语义
 *                           （与 ④ 的 @warning 同款处理，保持全头一致）。
 *                        ⚠ 均为**契约兑现与自洽性修正**，非新增能力。
 *      2026-10-20  rev6  **`XfMat_Solve` 的「长度/值型错配」码由 `XF_BAD_PARAM`
 *                        统一为 `XF_LINALG_SHAPE`**（纯文档 + 实现同步；接口、
 *                        字段、枚举成员均未动 ⇒ ABI 快照零变化）：
 *                        ① **rev5 ③ 的「另立项目实施」已在本 rev 落地**：同层同错
 *                           必须同码（D-06 裁定 4「以冻结头为准」+ D-08 裁定 16
 *                           「同层同错两码」）——调用方按入口猜该捕哪个码，是两码
 *                           并存的直接后果；
 *                        ② **实现同步**：`Solve.cpp:1342-1352`（长度错配与值型
 *                           错配两处）改为返回 `XF_LINALG_SHAPE`，与同层
 *                           `Oper.h` / `Iter.h` 一致；
 *                        ③ **判据边界未动**：`XF_BAD_PARAM` 仍留给**参数本身
 *                           非法**（NULL 指针、越界枚举、`structSize` 不符、维数
 *                           为负）——两类错误的调用方补救动作不同，故分码；
 *                        ④ **既有测试断言同步**（`TestSolve.cpp` 的负路径用例：
 *                           长度错配两条）⇒ 属**判据变更**，不是放宽。
 *      2026-10-20  rev7  **新建失败矩阵块**（D-10 裁定 37 ⑤ S-4；纯注释，接口/
 *                        字段/枚举成员均未动 ⇒ ABI 快照零变化）：
 *                        ① **块体**：逐入口列出本头各入口**实际可能返回**的失败码
 *                           （`XfMat_CreatePattern` / `XfMat_Data` /
 *                           `XfMat_Assemble` / `XfMat_Zero` / `XfMat_Nnz` /
 *                           `XfMat_Solve` / `XfMat_Factorize`；`XfMat_Destroy`
 *                           **无失败码**（返回 `void`）⇒ 不列）；
 *                        ② **码列口径** = 各入口 `@return` 承诺的失败码，**并**补
 *                           实现**实际返回**而散文漏写的 `XF_INVALID_DATA`
 *                           （`Solve.cpp:920`/`:928`）⇒ 门禁 G14 的 W003「归属头
 *                           失真」（该码被记到 `Ordering.h` 名下）消零；
 *                        ③ **标注三码本层当前不可达**（`NO_BACKEND` /
 *                           `BACKEND_CAP` / `NO_CONVERGE`）⇒ 与 rev4/rev5 的
 *                           `@return` 措辞同款（保留，不删）；
 *                        ④ **句柄失效归一为 `XF_STALE_HANDLE`**（D-08 裁定 31）
 *                           ⇒ 本块按**实现事实**登记。
 *                        ⚠ **只新增、不改既有内容**：本 rev **未改**任何既有
 *                           `@return` 正文（矩阵与 `@return` 在「句柄失效用哪个码」
 *                           上的措辞差异属既有散文，**不在本 rev 的路权内**）。
 *      2026-10-20  rev8  **逐入口散文按实现事实订正**（D-10 裁定 151 ⑥ 登记的
 *                        「双层补写」批次；纯注释，接口/字段/枚举成员均未动 ⇒
 *                        ABI 快照零变化）：矩阵块（rev7）已按**实现事实**登记，
 *                        而各入口 `@return` 仍是**旧事实** ⇒ 本 rev 把**散文**
 *                        拉齐到同一套实现事实，使**散文 / 矩阵 / 实现三层一致**：
 *                        ① **订正句柄失效的码**（`XfMat_Data` / `XfMat_Zero` /
 *                           `XfMat_Nnz` 原写「mat 非法返回 `XF_BAD_PARAM`」⇒
 *                           实现 `Csr.cpp:1446`/`:1489`/`:1502` **实际返回**
 *                           `XF_STALE_HANDLE`；D-08 裁定 31 的同层归一）；
 *                        ② **补 `XfMat_Assemble` 的 `XF_STALE_HANDLE`**（原散文
 *                           只写了域号越界那一支）；
 *                        ③ **补 `XfMat_CreatePattern` 的 `XF_OOM`**（原散文漏写
 *                           分配失败与槽位耗尽两支）；
 *                        ④ **补 `XfMat_Solve` / `XfMat_Factorize` 的
 *                           `XF_INVALID_DATA`**（实现 `Solve.cpp:920`/`:928`
 *                           **实际返回**；rev7 的矩阵块已登记它）；
 *                        ⑤ **补 `XfMat_Factorize` 的 `XF_BAD_PARAM` /
 *                           `XF_STALE_HANDLE` / `XF_LINALG_ILL_COND` /
 *                           `XF_LINALG_BACKEND_CAP`**（该入口与 `XfMat_Solve`
 *                           共用同一实现路径 ⇒ 失败码集合逐条对应）；
 *                        ⑥ **补一条 `@note`**：`XfMat_Factorize` 不迭代 ⇒ 失败
 *                           矩阵不列 `XF_LINALG_NO_CONVERGE`（与 `XfMat_Solve`
 *                           的码列差别**只有**这一条）。
 *                        ⚠ **纯注释、ABI 中性**：接口、字段、枚举成员、**矩阵块
 *                        本身**均未动 ⇒ `abi.py --check` 条目数不变。
 *      2026-10-20  rev9  **对称性枚举尾注的失真订正**（D-10 裁定 153 ②；纯注释，
 *                        ABI 中性）：原尾注写「矩阵对称性（由**调用方**声明，
 *                        本层只做抽样校验）」——「只做抽样校验」与本头 **rev4**
 *                        的删除自述、文件头 §对称性段（rev4 ②）、`23 篇 §3`
 *                        确定性纪律**三处矛盾**（自动抽样已在 rev4 删除）⇒
 *                        订正为「本层**不推断、不抽查**；显式校验归 `Oper.h`
 *                        的 `XfMat_CheckSymmetry`」。
 *                        ⚠ **纯注释、ABI 中性**：接口、字段、枚举成员均未动。
 *      2026-10-20  rev10 **失败矩阵块的码名统一为全名**（D-10 裁定 37 ①；纯注释，
 *                        ABI 中性）：本块码列原先用**短名**（去 `XF_` 前缀，如
 *                        `BAD_PARAM` / `LINALG_SHAPE`）⇒ 读者须自己补前缀才能与
 *                        `Core/Status.h` 的段内码表对上；现按裁定改为**全名**
 *                        （`XF_BAD_PARAM` / `XF_LINALG_SHAPE` …），与登记表
 *                        **逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条
 *                        不变（仅名字变全名）⇒ 码列变宽 ⇒ 该表的码列与分隔线
 *                        同步重排（宽度可变，表边界仍由全 `-` 的分隔线标识）。
 *      2026-10-20  rev7  **失败矩阵块的表内几何对齐**（D-10 裁定 169 ①「表内自洽」；
 *                        纯注释、纯空白 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① **出参列**：表头「出参」标签与数据行出参列同在第 85 列，而分隔
 *                           线第三组起点原在第 84 列 ⇒ 两条分隔线的第三组各右移 1 列
 *                           （组长与表宽不变）⇒ 三者齐平；② **码列本就齐平**（第 30 列：
 *                           表头标签 = 第二组起点 = 数据行首码列 = 续行首码列）⇒ 未动；
 *                        ③ **码集合与码文本一字未改**（本块 `463–478`）。
 *      2026-10-20  rev11 **当前契约散文的码名全名化补正**（D-10 裁定 173 边界制度 ③；
 *                        纯注释 ⇒ 接口/字段/枚举成员/宏均未动 ⇒ ABI 快照零变化）：
 *                        ① 盒式头「对称性抽查已删除」段落的 `ILL_COND` →
 *                           `XF_LINALG_ILL_COND`（逐字查 `Core/Status.h` 登记表取
 *                           唯一全名，**未机械加前缀**）；② 共同纪律段的
 *                           `NO_CONVERGE` → `XF_LINALG_NO_CONVERGE`（同上；该处
 *                           指代失败矩阵块里的 LINALG 段码，非 MATH 段的
 *                           `XF_MATH_NO_CONVERGE`）⇒ 两处均为**裸短码**，读者
 *                           须自己补前缀才能与登记表对上。
 *      2026-10-21  rev12 **「算法族 × 存储对称性」声明矛盾改判 `XF_LINALG_SHAPE`**
 *                        （D-10 裁定 132；纯散文 + 实现同步；接口/字段/枚举成员/宏
 *                        均未动 ⇒ ABI 快照零变化）：
 *                        ① **两处声明矛盾统一判 `XF_LINALG_SHAPE`**：「要 LDLT 但
 *                           矩阵声明为一般（全存储）」与「对称存储的矩阵却请求 LU
 *                           路径」⇒ 都是**调用方前提不满足**（改声明/改请求即可继续）
 *                           ⇒ 与同层 `Oper.h` / `Iter.h` 同码；**不是** FATAL 的
 *                           `XF_LINALG_ILL_COND`（那会让宿主「丢弃重建」一个**根本
 *                           没坏**的矩阵）；
 *                        ② **散文订正**：`XfMat_Solve` / `XfMat_Factorize` 两处
 *                           `@return` 的「对称性声明与矩阵结构矛盾」由
 *                           `XF_LINALG_ILL_COND` 改为 `XF_LINALG_SHAPE`；
 *                        ③ ⚠ **失败矩阵块只有 `XfMat_Factorize` 行的码集合要补
 *                           一个码**（`XF_LINALG_SHAPE`）：该入口与 `XfMat_Solve`
 *                           共用同一实现路径（`Solve.cpp` 的 `SolveImpl`，分解路径
 *                           `doSolve=false`）⇒ 同一处判据 ⇒ **实际返回**该码；该行
 *                           原先只列 `XF_LINALG_ILL_COND` ⇒ 若只改散文，G15 门禁
 *                           `prose_matrix_check` 会判 **PM001**（散文有·矩阵无）。
 *                           `XfMat_Solve` 行的码集合**一字未动**（该行已含
 *                           `XF_LINALG_SHAPE`）；
 *                        ④ **`XF_LINALG_ILL_COND` 保留在两行**（删属改契约 ⇒ 须走
 *                           minor 提升 + 接口评审）但标注**当前不可达**（与
 *                           `NO_BACKEND`/`BACKEND_CAP`/`NO_CONVERGE` 同款处理）：
 *                           实现自 rev12 起**不再从这两个公共入口**返回它；本层仍在
 *                           **层内接缝**用它表达「分解期数值病态」（`Solve.cpp` 的
 *                           `XfCsr_LdltApplyRaw`）——那不是公共面入口。
 *============================================================================*/
#ifndef XF_LINALG_SPARSE_H
#define XF_LINALG_SPARSE_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"   // XfField 句柄类型（L0 登记，见 Entity.h 文件头）

#ifdef __cplusplus
extern "C" {
#endif

// `XfMat` 的类型声明在 XF/Core/Entity.h（L0 登记），此处不重复

/// 矩阵对称性（由**调用方**声明；本层**不推断、不抽查**——显式校验归
///       `Oper.h` 的 `XfMat_CheckSymmetry`）[STABLE]
typedef enum XfMatSymmetry {
    XF_MAT_GENERAL    = 0,  ///< 一般矩阵（耗尽显式动力学、非对称耦合块）
    XF_MAT_SYMMETRIC  = 1,  ///< 对称正定（结构刚度）——直解只存下三角，内存/时间近半
    XF_MAT_SKEW       = 2,  ///< 反对称（陀螺项）
    XF_MAT_INDICATED  = 3   ///< 指示矩阵（由行指针/列索引指示，值恒 1）
} XfMatSymmetry;

/// 求解算法族 [STABLE]
typedef enum XfSolverKind {
    XF_DIRECT_LU      = 0,  ///< 多frontal 直接法（超节点 LU）——大规模稀疏主力
    XF_DIRECT_LDLT    = 1,  ///< 对称 LDL^T（无 pivot，SPD 专用，比 LU 快 ~30%）
    XF_ITER_PCG       = 2,  ///< 预条件共轭梯度（SPD，内存 O(nnz)，可超内存）
    XF_ITER_GMRES     = 3,  ///< 预条件 GMRES（非对称，ILU(k) 预条件）
    XF_ITER_BICGSTAB  = 4,  ///< 预条件双共轭稳定法（流固弱耦合常用）
    XF_ITER_CG_HYPER = 5   ///< Krylov–Schur 谱区间求解（复特征，模态分析）
} XfSolverKind;

/// 稀疏矩阵描述（建模式契约）[STABLE]
typedef struct XfMatDesc {
    int32_t       structSize;   ///< **首字段，必须 == sizeof(XfMatDesc)**（属 ABI）
    XfMatSymmetry symmetry;     ///< 对称性声明
    XfValueKind   valueKind;    ///< 数值类型（F64 为主；F32 仅显式大网格）
    int64_t       rowNums;      ///< 矩阵阶数
    int64_t       rowPtrNums;   ///< **rowPtr 数组长度**（= rowNums+1）
    int64_t       colIdxNums;   ///< 列索引总数
    const int64_t* rowPtr;      ///< 行指针（升序，长度 rowPtrNums）
    const int32_t* colIdx;      ///< 列索引（升序，长度 colIdxNums）
    int64_t       domainNums;   ///< 装配域数（用于确定性归约顺序）
    const int32_t* rowOwner;    ///< 行→域归属（可空；长度 == rowNums，值 ∈ [0, domainNums)）。
                                ///< **rev3 追加字段**：建模式时给出的初值，可随后经
                                ///< `XfMat_SetRowOwner`（`Oper.h`）整体覆盖；为 NULL
                                ///< 时按"全部属域 0"的单域退化情形处理。
} XfMatDesc;

/**
 * @brief 按既有模式创建稀疏矩阵。[STABLE]
 * @param[in]  arena Arena 作用域（矩阵随步释放则用步级 Arena）。
 * @param[in]  desc  矩阵描述（structSize 须等于 sizeof(XfMatDesc)）。
 * @param[out] mat   出参矩阵句柄。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM（`arena`/`desc`/`mat` 为 NULL、
 *         `structSize` 不符、模式不合法）；rowPtr 末项不等于 rowNums 返回
 *         XF_BAD_PARAM（**这是最常见的模式构造错误，必须在入口拦**）；
 *         **内存分配失败或句柄槽位耗尽返回 `XF_OOM`**（rev8 补入：实现
 *         `Csr.cpp:1387-1424` **实际返回**该码——数值段/索引段分配失败与槽位
 *         耗尽都走它；原散文漏写，调用方无从知道会收到它）。
 * @note 数值数组由本层按 colIdxNums 分配并置零；调用方随后用 XfMat_Assemble
 *       填值，或直接经 XfMat_Data 取写指针批量填充。
 */
XfStatus XfMat_CreatePattern(XfArena* arena, const XfMatDesc* desc,
                             XfMat* mat);

/**
 * @brief 取矩阵数值段（**可写零拷贝视图**）。[STABLE]
 * @param[in]  mat  矩阵句柄。
 * @param[out] data 出参数值指针（元素按 `desc.valueKind` 解释；对称矩阵
 *                  **只含下三角/对角**部分，长度 = `colIdxNums`）。
 * @return XF_OK；`data` 为 NULL 返回 XF_BAD_PARAM；**矩阵句柄失效（悬空/世代号
 *         不符）返回 `XF_STALE_HANDLE`**（rev8 订正：原散文写「mat/data 为
 *         NULL 返回 XF_BAD_PARAM」——那是**旧事实**；实现 `Csr.cpp:1446` 对失效
 *         句柄**实际返回** `XF_STALE_HANDLE`，与本头失败矩阵的登记一致）。
 * @retval XF_STALE_HANDLE 矩阵句柄悬空/已销毁（**不是**参数本身非法 ⇒ 调用方
 *         该查的是句柄生命周期，不是参数值）。
 * @note 视图随矩阵销毁而失效。装配的批量填值快路径经此进入——
 *       逐元素经 `XfMat_Assemble` 写入在千万自由度下不可接受。
 * @warning 调用方**只可写自己域内的行**；跨域写是数据竞争。
 *          正确做法是按域分块、各域只写自己的行区间
 *          （行归属由 `XfMatDesc.domainNums` 与配套的域分配入口给出）。
 */
XfStatus XfMat_Data(XfMat mat, void** data);

/**
 * @brief 装配数值（向已有模式叠加，**模式不变**）。[STABLE]
 * @param[in] mat    矩阵句柄。
 * @param[in] domain 装配域号（0 .. domainNums-1）。
 * @return XF_OK；域号越界返回 XF_BAD_PARAM；**矩阵句柄失效（悬空/世代号不符）
 *         返回 `XF_STALE_HANDLE`**（rev8 补入：实现 `Csr.cpp:1459` **实际返回**
 *         该码——原散文只写了域号越界那一支，漏了句柄失效这一支）。
 * @note 叠加而非覆盖：非线性迭代每增量的装配是"加"到上一轮残差上。
 *       调用方若要清零，调用 `XfMat_Zero`。
 */
XfStatus XfMat_Assemble(XfMat mat, int32_t domain);

/**
 * @brief 矩阵数值清零（**模式保留**）。[STABLE]
 * @param[in] mat 矩阵句柄。
 * @return XF_OK；**矩阵句柄失效（悬空/世代号不符）返回 `XF_STALE_HANDLE`**
 *         （rev8 订正：原散文写「mat 非法返回 XF_BAD_PARAM」——那是**旧事实**；
 *         实现 `Csr.cpp:1489` 对失效句柄**实际返回** `XF_STALE_HANDLE`，
 *         与本头失败矩阵的登记一致）。
 */
XfStatus XfMat_Zero(XfMat mat);

/**
 * @brief 取矩阵非零元计数。[STABLE]
 * @param[in]  mat 矩阵句柄。
 * @param[out] nnz 出参非零元数（对称矩阵按**存储的一半**计）。
 * @return XF_OK；`nnz` 为 NULL 返回 XF_BAD_PARAM；**矩阵句柄失效（悬空/世代号
 *         不符）返回 `XF_STALE_HANDLE`**（rev8 订正：原散文写「mat/nnz 为 NULL
 *         返回 XF_BAD_PARAM」——那是**旧事实**；实现 `Csr.cpp:1502` 对失效句柄
 *         **实际返回** `XF_STALE_HANDLE`，与本头失败矩阵的登记一致）。
 */
XfStatus XfMat_Nnz(XfMat mat, int64_t* nnz);

/// 求解选项（版本化结构体，向前兼容的唯一形式）[STABLE]
typedef struct XfSolverOpts {
    int32_t        structSize;     ///< **首字段，必须 == sizeof(XfSolverOpts)**（属 ABI）
    XfSolverKind   kind;           ///< 算法族
    int32_t        iterativeMax;   ///< 迭代法最大迭代数（直解法忽略）
    double         iterativeTol;   ///< 迭代收敛容差（默认 1e-8）
    int32_t        fillLimit;      ///< 直解填充上限：**因子非零元数 nnz(L) 的绝对上限**
    int64_t        memoryLimitBytes; ///< 内存上限（0 = 不限；超限降级到迭代法）
    int32_t        reuseSymbolic;  ///< 1 = 复用符号分解（非线性迭代关键路径）
    int32_t        _pad0;          ///< 显式填充至 8 字节对齐
} XfSolverOpts;

/* `fillLimit` 的口径（B13 补写；原注释未定义单位 —— 22 篇台账 B-12）：
 *
 *   单位 = 因子 L 的非零元数 nnz(L) 的**绝对上限**（0 = 不限）。
 *   选绝对值而非倍数：倍数基准受「对称矩阵只存一半」与 `valueKind` 影响，
 *   跨配置不可比；绝对值与 `XfSolveReport.factorNums` 同口径，可直接对账。
 *
 *   ⚠ 本字段是 **int32**，而 3D 直解的因子 nnz 可达 1e10 量级。需大上限时
 *     应改用 `Linalg/Ordering.h` 的 int64 版本（`XfOrderingOpts.fillLimit`），
 *     否则本字段**先溢出**——溢出比不报更糟（会给出看似合理的正数）。
 */

/// 单次求解报告（**面向调参诊断，不是简单成功/失败**）[STABLE]
typedef struct XfSolveReport {
    int32_t status;         ///< 复用的 XfStatus 值
    int32_t iterNums;       ///< 实际迭代/分解次数（直解法为 1）
    int32_t fallback;       ///< 1 = 曾降级（直解→迭代）；0 = 按原选项完成
    double  residNorm;      ///< 最终残差 2-范数（迭代法有意义；直解为 0）
    double  residRelative;  ///< 相对残差 ||b-ax||/||b||
    int64_t factorBytes;    ///< 分解因子占用字节（内存归因主指标）
    int32_t factorNums;     ///< 分解后的非零元数（填充量观测）
    ///  ⚠ **int32，且仅在填充未超 `fillLimit` 时有意义**：3D 直解的因子非零元数
    ///  可达 1e10 量级，超出即溢出。溢出比"不报"更糟（会给出看似合理的正数），
    ///  故此处不改类型（改类型会动 ABI 布局），而是把适用区间写死在契约里：
    ///  `fillLimit` 生效时一律以 `factorBytes` 为准。
    int32_t _pad0;          ///< 显式填充至 8 字节对齐
} XfSolveReport;

/**
 * @brief 求解线性方程组 A x = b。[STABLE]
 * @param[in]  mat    矩阵句柄（数值须已装配完成）。
 * @param[in]  rhs    右端场（实向量）。
 * @param[out] x      解场（实向量；长度须等于矩阵阶数）。
 * @param[in]  opts   求解选项（structSize 须等于 sizeof(XfSolverOpts)）。
 * @param[out] report 求解报告（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；迭代未达容差返回
 *         XF_LINALG_NO_CONVERGE（**这是可诊断的数值结果，不是崩溃**）；
 *         直解遇零/近零主元返回 `XF_LINALG_SINGULAR`（rev4 补入本矩阵）；
 *         因子非零元数超 `fillLimit` 返回 `XF_LINALG_FILL_EXCEED`；
 *         无可用求解后端返回 `XF_LINALG_NO_BACKEND`，已注册后端能力不满足返回
 *         `XF_LINALG_BACKEND_CAP`（⚠ **两者本层当前不可达**：本层无后端注册表 ⇒
 *         实现从不返回这两个码；**保留**以备后端接入后的语义，删属改契约，须走
 *         minor 提升 + 接口评审）；矩阵/场句柄失效返回 `XF_STALE_HANDLE`；
 *         对称性声明与矩阵结构矛盾（要 LDLT 但矩阵声明为一般/全存储、或对称存储
 *         却请求 LU 路径）返回 `XF_LINALG_SHAPE`**（rev12 订正：rev8 原写
 *         `XF_LINALG_ILL_COND`——那是**旧事实**；改判依据见 rev12 变更记录：
 *         **调用方前提不满足** ⇒ 改声明/改请求即可继续 ⇒ 与同层 `Oper.h` /
 *         `Iter.h` 同码）；**分解期发现
 *         「结构与模式不符」（内部一致性失败）返回 `XF_INVALID_DATA`**（rev8
 *         补入：实现 `Solve.cpp:920`/`:928` **实际返回**该码——原散文漏写，
 *         而本头失败矩阵已按实现事实登记了它 ⇒ 两层本就该一致）；
 *         **迭代族（`XF_ITER_PCG` 等）返回 `XF_NOT_IMPLEMENTED`**（rev5 补入本
 *         矩阵：该族归 `Linalg/Iter.h`，本入口不承担；实现 `Solve.cpp:1265`
 *         **实际返回**该码，**不伪装成功、不静默改跑别的算法**）；
 *         **`opts.memoryLimitBytes` 超限返回 `XF_OOM`**（rev5 补入本矩阵：实现
 *         `Solve.cpp:1043`/`:1159` **实际返回**该码，**不静默降级**）；
 *         **解场长度 ≠ 矩阵阶数、或场值型非 F64，返回 `XF_LINALG_SHAPE`**（rev6
 *         订正：rev5 写的是 `XF_BAD_PARAM`——那是**改实现前**的实现事实；**同层
 *         同错必须同码**（D-06 裁定 4「以冻结头为准」+ D-08 裁定 16「同层同错
 *         两码」）⇒ 实现 `Solve.cpp:1342-1352` 已改为返回 `XF_LINALG_SHAPE`，
 *         与同层 `Oper.h` / `Iter.h` 一致。⚠ **判据边界**：`XF_BAD_PARAM`
 *         **仍保留**给**参数本身非法**（NULL 指针、越界枚举、`structSize` 不符、
 *         维数为负）——那不是「错配」，调用方改了参数本身即可继续；两类的调用方
 *         补救动作不同，故分码。
 * @note ⚠ **`XF_ITER_PCG` 不由本入口承担**（rev4）：本入口的**冻结签名**里
 *       **没有预条件器通道**，而预条件共轭梯度必须拿到一个预条件器 ⇒ PCG 的
 *       执行入口**另立新头** `Linalg/Iter.h`（`XfIter_Solve`，**待建**，见队列
 *       项 ITER-CONTRACT）；本入口对 `kind == XF_ITER_PCG` 返回
 *       `XF_NOT_IMPLEMENTED`（**不伪装成功**，也不静默改跑别的算法）。
 * @note **求解失败绝不清零解向量**：XF 的"绝不返回部分正确结果"纪律要求
 *       失败时 x 保持调用方原值，避免上层误用"半解"继续算（这类 bug 在
 *       非线性迭代里会以"收敛到错误答案"的形式出现，极难定位）。
 * @warning ⚠ **降级路径当前不可达**：本层**无后端注册表** ⇒ `memoryLimitBytes`
 *         超限**不降级**，而是直接返回 `XF_OOM`（`report->fallback` 恒 0）。
 *         下面这句描述的是**后端接入后**才成立的语义（`Backend.h` 的
 *         `XfFallbackPolicy.onMemory`）：那时降级的结果在物理上通常仍可用
 *         （迭代法也收敛），但精度不同 ⇒ 调用方**必须**在结果不可信时检查
 *         `report->fallback` 该位。**当前版本不要依赖该位为 1。**
 */
XfStatus XfMat_Solve(XfMat mat, XfField rhs, XfField x,
                     const XfSolverOpts* opts, XfSolveReport* report);

/**
 * @brief 预分解并缓存因子（供 `reuseSymbolic` 路径多次求解）。[STABLE]
 * @param[in]  mat  矩阵句柄。
 * @param[in]  opts 求解选项。
 * @param[out] report 分解报告（可空）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM（`opts` 为 NULL、`structSize` 不符、
 *         `kind` 不是已知族）；**矩阵句柄失效（悬空/世代号不符）返回
 *         `XF_STALE_HANDLE`**（rev8 补入：本入口与 `XfMat_Solve` 共用同一实现
 *         路径，句柄取数失败同处）；**算法族与存储对称性矛盾（LDLT 要对称存储、
 *         LU 要全存储）返回 `XF_LINALG_SHAPE`**（rev12 订正：rev8 原写
 *         `XF_LINALG_ILL_COND`——那是**旧事实**；**调用方前提不满足** ⇒ 改声明/
 *         改请求即可继续 ⇒ 与同层 `Oper.h` / `Iter.h` 同码；判据处与
 *         `XfMat_Solve` 同一处）；内存超限返回 XF_OOM（**不静默降级**，
 *         由调用方决定）；因子非零元数超 `fillLimit` 返回 `XF_LINALG_FILL_EXCEED`；
 *         遇零/近零主元返回 `XF_LINALG_SINGULAR`；**分解期发现「结构与模式
 *         不符」（内部一致性失败）返回 `XF_INVALID_DATA`**（rev8 补入：实现
 *         `Solve.cpp:920`/`:928` **实际返回**该码——原散文漏写）；无可用后端返回
 *         `XF_LINALG_NO_BACKEND`（rev4 补入本矩阵；⚠ **本层当前不可达**：本层
 *         无后端注册表 ⇒ 实现从不返回该码；**保留**以备后端接入后的语义）；
 *         **已注册后端能力不满足返回 `XF_LINALG_BACKEND_CAP`**（rev8 补入：与
 *         `XF_LINALG_NO_BACKEND` 同款——本层**当前不可达**，**保留**以备后端
 *         接入后的语义）；**迭代族（`XF_ITER_PCG` 等）返回 `XF_NOT_IMPLEMENTED`**
 *         （rev5 补入本矩阵：实现 `Solve.cpp:1265` **实际返回**该码——本入口与
 *         `XfMat_Solve` 共用同一实现路径，迭代族判断同处）。
 * @note ⚠ **迭代族（`XF_ITER_PCG` 等）不由本入口承担**（rev5 补写：把「PCG 归
 *       `Iter.h`」在冻结头里落全）——迭代族的执行入口是 `Linalg/Iter.h`
 *       （`XfIter_Solve`），本入口对迭代族返回 `XF_NOT_IMPLEMENTED`（**不伪装
 *       成功**，也不静默改跑别的算法）。
 * @note ⚠ **本入口不迭代 ⇒ 失败矩阵不列 `XF_LINALG_NO_CONVERGE`**（rev8 补写：
 *       与 `XfMat_Solve` 的码列差别**只有**这一条；该码在本层当前不可达，
 *       迭代族归 `Linalg/Iter.h`）。
 * @note ⚠ **本入口不降级**：`Backend.h` 的 `XfFallbackPolicy.onMemory/onFill`
 *       只作用于 `XfMat_Solve`。`Factorize` 失败时由调用方决定是改选项重试、
 *       还是改走迭代路径——**把降级藏进分解里会让 `report->fallback` 的语义
 *       不可信**（本层的报告纪律：每个指标都要能对回一个事实）。
 * @note 非线性迭代的标准用法：①首增量 Factorize；②后续每增量 Assemble 后
 *       直接 Factorize（符号分解已缓存，只做数值分解）→ 单增量成本降至
 *       约 1/3。这是 XF 相对 Abaqus 默认流程的性能杠杆之一。
 */
XfStatus XfMat_Factorize(XfMat mat, const XfSolverOpts* opts,
                         XfSolveReport* report);

/**
 * @brief 销毁矩阵（随 Arena 时亦可交由 Arena 整体释放）。[STABLE]
 * @param[in] mat 矩阵句柄；空句柄为无操作。
 */
void XfMat_Destroy(XfMat mat);

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（`00 篇 §1.3`；D-10 裁定 37 ⑤ S-4 新建块）
 *
 *   入口                       失败状态码                                                  出参
 *   ------------------------ ------------------------------------------------------ -------
 *   XfMat_CreatePattern      XF_BAD_PARAM / XF_OOM                                  保持原值
 *   XfMat_Data               XF_BAD_PARAM / XF_STALE_HANDLE                         保持原值
 *   XfMat_Assemble           XF_BAD_PARAM / XF_STALE_HANDLE                         保持原值
 *   XfMat_Zero               XF_STALE_HANDLE                                        保持原值
 *   XfMat_Nnz                XF_BAD_PARAM / XF_STALE_HANDLE                         保持原值
 *   XfMat_Solve              XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /     x 保持原值
 *                            XF_LINALG_ILL_COND / XF_LINALG_SINGULAR /              report 回填
 *                            XF_LINALG_FILL_EXCEED / XF_INVALID_DATA / XF_OOM /     status
 *                            XF_LINALG_NO_CONVERGE / XF_LINALG_NO_BACKEND /
 *                            XF_LINALG_BACKEND_CAP / XF_NOT_IMPLEMENTED
 *   XfMat_Factorize          XF_BAD_PARAM / XF_STALE_HANDLE / XF_LINALG_SHAPE /     report 回填
 *                            XF_LINALG_ILL_COND / XF_LINALG_SINGULAR /              status
 *                            XF_LINALG_FILL_EXCEED / XF_INVALID_DATA / XF_OOM /
 *                            XF_LINALG_NO_BACKEND / XF_LINALG_BACKEND_CAP /
 *                            XF_NOT_IMPLEMENTED
 *   ------------------------ ------------------------------------------------------ -------
 *
 *  共同纪律（对全表成立）：
 *  · 本表**无 `XF_OVERFLOW`** ⇒ **一切失败保持出参原值**（`00 篇 §1.3`）；
 *    唯一的例外是 `XfSolveReport`：`XfMat_Solve` / `XfMat_Factorize` 失败时
 *    **回填 `status`**，而迭代数/残差等指标保持入口清零态（**不写"半结果"**）。
 *  · **句柄失效一律 `XF_STALE_HANDLE`**（D-08 裁定 31 的同层归一）：传失效矩阵
 *    句柄时返 `XF_STALE_HANDLE`；`XF_BAD_PARAM` 只留给**参数本身非法**（NULL
 *    出参、域号越界、模式不合法、`structSize` 不符、未知 `kind`）。
 *  · **码列口径** = 本头各入口 `@return` 承诺的失败码，**并**补实现**实际返回**
 *    而散文漏写的 `XF_INVALID_DATA`（`Solve.cpp:920`/`:928`：装配发现"结构与
 *    模式不符"⇒ 内部一致性失败）⇒ 该码是公共 Core 段码，且 `Backend.h` 的矩阵
 *    已列过它 ⇒ 公共面承认这类码对外可见。
 *  · **本层当前不可达**：`XF_LINALG_NO_BACKEND` / `XF_LINALG_BACKEND_CAP` / `XF_LINALG_NO_CONVERGE` / `XF_LINALG_ILL_COND`
 *    （实现**从不返回**；保留以备后端/迭代族接入后的语义，删属改契约 ⇒ 须走 minor
 *    提升 + 接口评审）：`XF_LINALG_NO_BACKEND` / `XF_LINALG_BACKEND_CAP` = 本层
 *    **无后端注册表**；`XF_LINALG_NO_CONVERGE` = 迭代族归 `Linalg/Iter.h`（本入口
 *    对该族返 `XF_NOT_IMPLEMENTED`，**不伪装成功**）⇒ `XfMat_Factorize` 不列
 *    `XF_LINALG_NO_CONVERGE`（**不迭代**）；`XF_LINALG_ILL_COND` = rev12 起**两个
 *    直解入口都不再返回它**（声明矛盾已改判 `XF_LINALG_SHAPE`）——本层仅在**层内
 *    接缝**用它表达「分解期数值病态」，那不是公共面入口。
 *  · `XF_LINALG_SHAPE` = **调用方前提不满足**（解场长度/值型错配，或算法族与
 *    **存储对称性**声明矛盾：LDLT 要对称、LU 要全存储）⇒ 改声明/改请求即可
 *    继续；`XF_LINALG_SINGULAR` = 零/近零主元；`XF_LINALG_FILL_EXCEED` =
 *    因子非零元数超 `fillLimit`（**不静默截断**）；`XF_OOM` = 内存上限或分配失败。
 *  · `XfMat_Destroy` **无失败码**（该入口返回 `void`，空句柄为无操作）⇒ 不列。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_LINALG_SPARSE_H */
