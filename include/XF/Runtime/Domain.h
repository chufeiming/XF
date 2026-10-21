/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Domain.h
 *  模块:   runtime（L11） / domain（并行域与 halo 通信器）
 *  职责:   确定性分块、halo 交换通信器 vtable、域间数据搬运与归约顺序
 *          （`txt/XF/23_确定性与并行模型设计.md §3 §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **域是并行单位、线程只是执行手段**：分块只由几何与域数决定，与线程数
 *      无关。这条区分让"同一输入 + 任意线程数 ⇒ 逐位一致"成为可证明的性质，
 *      也让分布式扩展（域跨进程/节点）不需要改上层一行。
 *
 *      **固定分块、禁工作窃取**：动态负载平衡的吞吐优势在装配阶段确实存在，
 *      但它让浮点归约顺序随时间变化 ⇒ 结果不确定。XF 选确定性，代价是
 *      峰值并行效率低 5–15%（已在 README 显式登记，不藏着）。
 *
 *      **通信器是 vtable 且交换在固定位置发生**：交换发生在每个增量/时间步的
 *      **同一位置**、交换内容是**打包后的定长记录**、顺序按域号升序。
 *      三者齐备才能保证有通信时仍然逐位一致。
 *
 *      **通信失败是错误而不是"继续"**：丢了一半的边界值会让结果稳定地错，
 *      且这种错不会引起任何诊断。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、core/entity、core/thread,
 *          field/data
 *  导出:   XfCommRecord、XfHaloPackFn、XfCommPostFn、XfCommWaitFn、
 *          XfCommBarrierFn、XfHaloCommVtable、XfDomainLayout、XfDomain_Plan、
 *          XfDomain_AskRange、XfDomain_Exchange、XfDomain_Reduce、
 *          XfDomain_AskComm
 *  不变量: 分块覆盖全域且不重叠；同一分块在相同输入下恒定（与线程数无关）；
 *          归约按域号升序（禁用并行归约树）
 *  线程:   布局 immutable；同一域的数据段由所属线程独占写
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B10：运行时契约）
 *      2026-10-20  rev2  G15 契约对账（裁定 165 批 1B）：失败矩阵块补列散文已
 *                          承诺的码（`XfDomain_Exchange` 补 `XF_INVALID_DATA`）
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `200–206`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *============================================================================*/
#ifndef XF_RUNTIME_DOMAIN_H
#define XF_RUNTIME_DOMAIN_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Entity.h"
#include "XF/Core/Thread.h"
#include "XF/Field/Field.h"

#ifdef __cplusplus
extern "C" {
#endif

/// halo 交换的定长记录（**通信只交换这种定长块**，见文件头第三段）
typedef struct XfCommRecord {
    int64_t dofId;     ///< 重入自由度号
    int32_t domainSrc; ///< 源域号
    int32_t domainDst; ///< 目的域号
    int32_t stride;    ///< 每自由度的分量数（定长）
    int32_t _pad0;     ///< 显式填充至 8 字节对齐
    double  value[8];  ///< 载荷/值（长度 = stride；**超过 8 分量须打包**）
} XfCommRecord;

/// halo 打包回调（把场的分片打包成定长记录）
typedef int32_t (*XfHaloPackFn)(void* ctx, const XfField field,
                                XfCommRecord* recs, int64_t cap,
                                int64_t* recNums);

/**
 * @brief 通信器投递（**投递与等待分离**，允许批量非阻塞发送）。[STABLE]
 * @param[in] ctx  通信上下文。
 * @param[in] recs 定长记录数组（长度 = nums）。
 * @param[in] nums 记录数（≥0；0 = 空投递）。
 * @return XF_OK；通信失败返回对应 IO 段状态码。
 */
typedef int32_t (*XfCommPostFn)(void* ctx, const XfCommRecord* recs,
                                int64_t nums);

/**
 * @brief 通信器等待（**收集对端记录**）。[STABLE]
 * @param[in]  ctx  通信上下文。
 * @param[out] recs 目标缓冲（长度 ≥ cap）。
 * @param[in]  cap  缓冲容量（元素个数）。
 * @param[out] got  出参实际收到的记录数（可空）。
 * @return XF_OK；通信失败返回对应 IO 段状态码。
 * @note 收到数超出容量时返回 `XF_OVERFLOW` 且仍写 `got`，调用方据此扩容。
 */
typedef int32_t (*XfCommWaitFn)(void* ctx, XfCommRecord* recs, int64_t cap,
                                int64_t* got);

/**
 * @brief 通信器栅栏（**同步点**）。[STABLE]
 * @param[in] ctx 通信上下文。
 * @return XF_OK；通信失败返回对应 IO 段状态码。
 */
typedef int32_t (*XfCommBarrierFn)(void* ctx);

/**
 * @brief halo 交换通信器能力表（**ABI：只在末尾追加**）。[STABLE]
 * @note 结构体成员用 `///<` 尾随注释。通信器由宿主注入（单机退化为内存
 *       直传，分布式替换为 MPI/RMA 实现而不动内核）。
 */
typedef struct XfHaloCommVtable {
    int32_t          structSize;  ///< **首字段，必须 == sizeof(XfHaloCommVtable)**
    int32_t          rank;        ///< 本域在通信组中的序号
    int32_t          ranks;       ///< 通信组规模（= 域数）
    int32_t          blockBytes;  ///< 单次通信的字节上限（0 = 无上限）
    void*            ctx;         ///< 通信上下文（宿主私有，回调期有效）
    XfCommPostFn     post;        ///< 投递（非阻塞）
    XfCommWaitFn     wait;        ///< 等待（阻塞）
    XfCommBarrierFn  barrier;     ///< 栅栏（同步点）
} XfHaloCommVtable;

/// 域分块布局
typedef struct XfDomainLayout {
    int32_t     structSize;   ///< **首字段，必须 == sizeof(XfDomainLayout)**
    int32_t     domainNums;   ///< 域数（≥1）
    int64_t     totalItems;   ///< 总条目数（自由度/单元/面）
    int64_t     itemBegin[64];///< 各域起始条目（**升序、不重叠**）
    int64_t     itemCount[64];///< 各域条目数（长度 = domainNums）
    int32_t     haloWidth;    ///< halo 宽度（重入次数）
    int32_t     balanced;     ///< 1 = 静态均衡分块（**确定性模式**）
} XfDomainLayout;

/**
 * @brief 规划域分块（**静态、均衡、与线程数无关**）。[STABLE]
 * @param[in]  totalItems 总条目数（≥1）。
 * @param[in]  domainNums 域数（1..64）。
 * @param[out] layout     出参布局（覆盖全域且不重叠）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM 且不写 layout。
 * @note 分块按条目数均分并**按域号升序**编号：这是确定性的最简形态。
 *       载荷均衡（按单元权重）会引入几何相关的边界，仍确定但实现更复杂。
 * @warning **禁止工作窃取**：动态再分配会改变归约顺序，破坏 G8 门禁。
 * @see XfDomainLayout
 */
XfStatus XfDomain_Plan(int64_t totalItems, int32_t domainNums,
                       XfDomainLayout* layout);

/**
 * @brief 取本域条目区间。**[INTERNAL]**
 * @param[in]  layout 域布局。
 * @param[in]  domain 域号（0 .. domainNums−1）。
 * @param[out] begin  出参起始条目（可空）。
 * @param[out] count  出参条目数（可空）。
 * @return XF_OK；参数非法或域号越界返回 XF_BAD_PARAM 且不写出参。
 * @see XfDomain_Plan()
 */
XfStatus XfDomain_AskRange(const XfDomainLayout* layout, int32_t domain,
                           int64_t* begin, int64_t* count);

/**
 * @brief 执行 halo 交换（**顺序按域号升序**）。[STABLE]
 * @param[in] layout 域布局。
 * @param[in] field  参与交换的场。
 * @param[in] comm   通信器（**只读视图**；NULL = 单域无操作）。
 * @param[in] pack   打包回调（可空；NULL = 直接按定长分量交换）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；通信未完成返回 XF_INVALID_DATA
 *         （**这会破坏确定性，属错误**）。
 * @note **交换必须发生在增量的同一位置**：调用点由求解编排固定，不由单元层
 *       触发——否则不同单元族的触发时机差异会让结果随族变化。
 * @warning 通信失败**不得**忽略：丢一半边界值会让结果稳定地错且无任何告警。
 * @see XfField_HaloExchange()
 */
XfStatus XfDomain_Exchange(const XfDomainLayout* layout, XfField field,
                           const XfHaloCommVtable* comm, XfHaloPackFn pack);

/**
 * @brief 确定性归约（**按域号升序串行**）。[STABLE]
 * @param[in]  partials 分域部分和数组（长度 ≥ `domainNums`）。
 * @param[in]  domainNums 域数（≥1）。
 * @param[out] total    出参总数。
 * @return XF_OK；参数非法或含非有限值返回 XF_BAD_PARAM/XF_OVERFLOW 且不写 total。
 * @note **禁用并行归约树**：归约树随线程数改变加法次序，结果就不确定了。
 *       代价是本函数串行化，故调用点应在热路径之外（收敛判据、能量账）。
 * @see XfField_Norm()
 */
XfStatus XfDomain_Reduce(const double* partials, int32_t domainNums,
                         double* total);

/**
 * @brief 取当前通信器（**只读视图**）。**[INTERNAL]**
 * @param[in]  domain 域号。
 * @param[out] comm   出参通信器（只读，**禁止改写**；单域时为 NULL）。
 * @return XF_OK；参数非法或域号越界返回 XF_BAD_PARAM 且不写 comm。
 * @warning [INTERNAL]：视图随并行配置存活，配置变更后失效。
 * @see XfDomain_Exchange()
 */
XfStatus XfDomain_AskComm(int32_t domain, const XfHaloCommVtable** comm);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                   失败状态码                                                             出参
 *   -------------------- ----------------------------------------------------------------- --------
 *   XfDomain_Plan        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                   保持原值
 *   XfDomain_AskRange    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                   保持原值
 *   XfDomain_Exchange    XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_INVALID_DATA 保持原值
 *   XfDomain_Reduce      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                   保持原值
 *   XfDomain_AskComm     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                   保持原值
 *   -------------------- ----------------------------------------------------------------- --------
 *
 * 共同纪律（对全表成立，不再逐行重复）：
 *   · 除 XF_OVERFLOW 外，一切失败**保持出参原值**（`00 篇 §1.3`）；
 *   · XF_NOT_IMPLEMENTED 是**失败码**（MILD），调用方须用 XfStatus_Severity
 *     决定是否可忽略，不得用 XF_SUCCEEDED 判定（它按低 16 位判，会误判）；
 *   · 数值上"算不出来"（不收敛）**不是状态码**：走 XfStepOutcome +
 *     XfConvergeFault（`09 篇 §7`），本表的码一律表达"内核没把活干完"。
 * ------------------------------------------------------------------------- */

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_RUNTIME_DOMAIN_H */