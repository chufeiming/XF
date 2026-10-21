/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Assembly.h
 *  模块:   form（L7） / assembly（两遍装配与并行无锁写入）
 *  职责:   装配模式建立、域内无锁装配、行→域归属与并行写入规则
 *          （`txt/XF/06_有限元离散与装配设计.md §7`、`txt/XF/04_线性代数与稀疏求解设计.md §2.2`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **两遍装配是唯一合法的矩阵构造路径**：第一遍只算模式（行指针与列索引，
 *      不放数值），第二遍只填数值。理由在 `04 篇 §2.2`：单遍装配要么按上界
 *      预分配（典型浪费 30–60% 内存，GA 的直接瓶颈），要么逐行 realloc
 *      （碎片 + 拷贝）。两遍法让模式**整个分析步复用**，非线性迭代的每一增量
 *      只是重填数值。
 *
 *      **无锁并行靠"行归属"而非"元素归属"**：元素级并行在无锁框架下必须靠
 *      原子累加或临时缓冲，两者都要么串行化要么翻倍内存。XF 按**行**分域：
 *      一个域写若干连续行区间，与别的域的行区间不交 ⇒ 天然无冲突、无锁、
 *      无原子操作。代价是要先算出"行 → 域"的归属（本头的核心契约）。
 *
 *      **行归属只由几何决定，与域数无关**：归属表的构造是**确定性**的前提
 *      ——同一模型在 1/2/4/8/16 域下的归属划分不同，但**每一行的归属内容
 *      固定**，从而每行的累加次序固定 ⇒ 结果逐位一致（`23 篇 §3`）。
 *
 *      **热路径不做域归属查询**：归属在装配期算一次并转成派发表，
 *      循环内只按域号取一段行区间，不做查表。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/mem、mesh/data、field/data、
 *          linalg/sparse
 *  导出:   XfAssemblyDesc、XfAssembly_Create、XfAssembly_Attach、
 *          XfAssembly_RowOwner、XfAssembly_ElemNodes、XfAssembly_DomainElems、
 *          XfAssembly_BeginDomain、XfAssembly_Apply、XfAssembly_EndDomain、
 *          XfAssembly_Destroy
 *  不变量: 同一行的数值只由其归属域写一次；行归属覆盖 [0,rowNums) 且不重叠；
 *          模式一经建立即不可变；累积顺序按域号升序
 *  线程:   装配器 ctx-confined；同一矩阵的不同行区间可被不同线程并发写
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B6：弱形式与装配契约）
 *      2026-10-20  rev2  **失败矩阵块补列散文已承诺的码**（G15-PM001 批 1C ·
 *                        裁定 165 ①）：`XfAssembly_Create` 行补 `XF_OOM`（散文
 *                        `:80` 已承诺「内存不足返回 XF_OOM」，矩阵漏列 ⇒ 调用方
 *                        无从知道会收到该码）· `XfAssembly_Apply` 行补
 *                        `XF_INVALID_DATA`（散文 `:161` 已承诺「域尚未 Begin
 *                        返回 XF_INVALID_DATA」）⇒ 纯注释，ABI 快照不变。
 *      2026-10-20  rev3  **失败矩阵块的码列整表归一为全名**（XF_ 前缀；本块 `198–207`）· 纯注释 · ABI 不变（`abi.py --check`
 *                        快照零漂移）：本块码列原先用**短名**（去 `XF_` 前缀，如 `NOT_IMPLEMENTED` / `OVERFLOW`）⇒
 *                        读者须自己补前缀才能与 `Core/Status.h` 的段内码表对上；现按裁定 156①
 *                        整表归一为**全名**（`XF_NOT_IMPLEMENTED` / `XF_OVERFLOW` …），与登记表**逐字对得上**。
 *                        ⚠ **只改写法、不改内容**：每行的码集合与先后顺序逐条不变（仅名字变全名）⇒ 码列变宽 ⇒
 *                        该表的码列与分隔线同步重排（表内自洽：码列起点不变，出参列随之右移）。
 *      2026-10-20  rev4  **整数句柄族出参归一为单指针**（裁定 91 · 丙路径）：
 *                    `XfAssembly_Create` 的出参由 `XfAssembly**` 改为
 *                    `XfAssembly*` ⇒ 散文同步写清调用范式与**旧形态差别**
 *                    （**破坏性变更**；版本提升与 ABI 重基线由负责人办理）
 *                    · **接口/字段/枚举成员/宏零变化**。
 *============================================================================*/
#ifndef XF_FORM_ASSEMBLY_H
#define XF_FORM_ASSEMBLY_H

#include "XF/Core/Status.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Mesh/Mesh.h"
#include "XF/Field/Field.h"
#include "XF/Linalg/Sparse.h"

#ifdef __cplusplus
extern "C" {
#endif

// `XfAssembly` 的类型声明在 XF/Core/Entity.h（L0 唯一登记点），此处不重复

/// 装配描述（建立模式的输入）
typedef struct XfAssemblyDesc {
    int32_t         structSize;   ///< **首字段，必须 == sizeof(XfAssemblyDesc)**
    XfMatSymmetry   symmetry;     ///< 对称性声明（决定只存下三角还是全矩阵）
    int64_t         rowNums;      ///< 矩阵阶数（= 约束后的线性无关自由度）
    int32_t         domainNums;   ///< 装配域数（≥1）
    int32_t         balanceHint;  ///< 负载均衡提示（0 = 按行数均分）
    const XfMesh*   mesh;         ///< 关联网格（可空；供诊断与单元清单查询）
    int32_t         _pad0;        ///< 显式填充至 8 字节对齐
} XfAssemblyDesc;

/**
 * @brief 创建装配器（**只建模式契约，不建矩阵**）。[STABLE]
 * @param[in]  arena 作用域（装配期临时量在此，步末一次性回收）。
 * @param[in]  desc  装配描述（structSize 须等于 sizeof(XfAssemblyDesc)）。
 * @param[out] asmb   出参装配器（**整数句柄族出参**：形参 `XfAssembly*` 是
 *        「指向整数句柄的指针」）⇒ **调用方须声明句柄变量并传其地址**：
 *        `XfAssembly asmb = XF_HANDLE_NULL;`
 *        `XfAssembly_Create(arena, &desc, &asmb);`
 *        ⚠ **与旧 `XfAssembly**` 形态的差别**：旧形参是「指向指针的指针」⇒
 *        调用方须声明**指针变量** `XfAssembly* p = &asmb;` 再传 `&p`
 *        （双指针绕行）；改后直接传 `&asmb` 即可。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；内存不足返回 XF_OOM。
 * @note 装配器**不持有矩阵**：矩阵由调用方经 `XfMat_CreatePattern` 建立，
 *       再用 `XfAssembly_Attach` 挂上。本层只管"谁来写哪一行"。
 *       ⚠ **出参形态**：`XfAssembly` 是 `XfHandle`（`Core/Handle.h`
 *       的 64 位无符号整数）⇒ 本出参只写**句柄值**；句柄变量须**预先初始化
 *       为 `XF_HANDLE_NULL`**（失败不写出参 ⇒ 原值保持不变）。
 * @see XfAssembly_Attach()
 */
XfStatus XfAssembly_Create(XfArena* arena, const XfAssemblyDesc* desc,
                           XfAssembly* asmb);

/**
 * @brief 挂接目标矩阵（模式已建立）。[STABLE]
 * @param[in] asmb  装配器。
 * @param[in] mat  目标矩阵（阶数须等于 desc.rowNums）。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；阶数不符返回 XF_BAD_PARAM；
 *         对称性声明与 desc 不一致返回 XF_BAD_PARAM。
 * @note 对称性**由调用方声明**（`Linalg/Sparse.h` 的同一纪律）：声明错会得到
 *       看起来合理但错误的结果，故本入口把两处声明的一致性作为硬校验。
 * @see XfAssembly_Create()
 */
XfStatus XfAssembly_Attach(XfAssembly* asmb, XfMat mat);

/**
 * @brief 行 → 域归属查询（**并行装配的硬前提**）。[STABLE]
 * @param[in]  asmb      装配器。
 * @param[out] rowBegin 出参本域起始行（**可空**）。
 * @param[out] rowCount 出参本域行数（**可空**）。
 * @param[in]  domain   域号（0 .. domainNums−1）。
 * @return XF_OK；参数非法或域号越界返回 XF_BAD_PARAM 且不写出参。
 * @note 返回的区间是**该域独占写**的行集合：与其它域不交，因此无锁。
 *       边界自由度落在归属域的区间内，其 halo 值须在写入前已完成交换。
 * @warning 调用方**禁止**写到别的域的行区间：那是数据竞争，TSan 门禁会判红。
 * @see XfAssembly_BeginDomain()
 */
XfStatus XfAssembly_RowOwner(XfAssembly* asmb, int64_t* rowBegin,
                             int64_t* rowCount, int32_t domain);

/**
 * @brief 单元 → 节点映射查询（**L5 装配的硬前提**）。[STABLE]
 * @param[in]  asmb      装配器。
 * @param[in]  elemId   单元号。
 * @param[out] nodes    出参节点号数组（**内核只读视图**；长度见 `XfElemInfo`）。
 * @param[out] nodeNums 出参节点数。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；单元号越界返回
 *         `XF_MESH_NOT_FOUND` 且不写出参。
 * @note 返回的是**内部数组的只读视图**，零拷贝；调用方禁止改写，
 *       视图随网格销毁而失效（与 `XfMesh_AskFaceAdjacency` 同一取舍）。
 * @see XfMesh_AskFaceAdjacency()
 */
XfStatus XfAssembly_ElemNodes(XfAssembly* asmb, int64_t elemId,
                              const int32_t** nodes, int32_t* nodeNums);

/**
 * @brief 取本域的单元清单（**并行装配取元素**）。[STABLE]
 * @param[in]  asmb       装配器。
 * @param[in]  domain    域号。
 * @param[out] elems     出参单元号数组（**内核只读视图**，**按单元号升序**）。
 * @param[out] elemNums  出参单元数。
 * @return XF_OK；参数非法或域号越界返回 XF_BAD_PARAM 且不写出参。
 * @note **清单按单元号升序**是确定性的关键：同一 (行, 列) 元被多个单元贡献时，
 *       累加次序由单元号固定，不同线程数下逐位一致。
 * @warning 视图随网格/装配器销毁失效；**禁止**改写或长期持有。
 * @see XfAssembly_RowOwner()
 */
XfStatus XfAssembly_DomainElems(XfAssembly* asmb, int32_t domain,
                                const int64_t** elems, int64_t* elemNums);

/**
 * @brief 域内装配开始（清零本域行区间并登记累加器）。**[INTERNAL]**
 * @param[in] asmb    装配器。
 * @param[in] domain 域号。
 * @return XF_OK；参数非法或域号越界返回 XF_BAD_PARAM。
 * @warning [INTERNAL]：单元循环的标准入口。**必须配对调用**
 *          `XfAssembly_Apply`；漏调会让本域行残留上一次增量的值——
 *          表现为"第二个增量起结果发散"的幽灵缺陷。
 * @see XfAssembly_Apply()
 */
XfStatus XfAssembly_BeginDomain(XfAssembly* asmb, int32_t domain);

/**
 * @brief 域内装配结束（把本域累加结果写入矩阵）。**[INTERNAL]**
 * @param[in] asmb    装配器。
 * @param[in] domain 域号。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM；域尚未 Begin 返回 XF_INVALID_DATA。
 * @note 本域的写入是**一整段连续内存的批量加法**，不打散到矩阵各处——
 *         单元内散射已在单元层完成（`ElemKernel.h` 的刚度槽）。
 * @warning 跨域写会破坏确定性并造成数据竞争；本入口只写本域行区间。
 * @see XfAssembly_BeginDomain()
 */
XfStatus XfAssembly_Apply(XfAssembly* asmb, int32_t domain);

/**
 * @brief 结束域装配并回收本域临时量。**[INTERNAL]**
 * @param[in] asmb    装配器。
 * @param[in] domain 域号。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 * @note 与 `XfAssembly_Apply` 分离是为了让"写矩阵"与"释放累加器"两件事
 *       可被门禁分别观测（漏掉后者是内存峰值翻倍的主因）。
 * @see XfAssembly_Apply()
 */
XfStatus XfAssembly_EndDomain(XfAssembly* asmb, int32_t domain);

/**
 * @brief 销毁装配器。**[INTERNAL]**
 * @param[in] asmb 装配器；NULL 为无操作。
 * @note 装配器随作用域整体释放通常比逐个销毁更合适；本入口用于
 *       **长驻装配器**（多步分析复用同一模式）的显式回收。
 * @see XfAssembly_Create()
 */
void XfAssembly_Destroy(XfAssembly* asmb);

/* ---------------------------------------------------------------------------
 * 入口失败矩阵（**出参契约的逐条检查表**；门禁 G10 与单测据此逐行核对）
 *
 *   入口                       失败状态码                                                               出参
 *   ------------------------ ------------------------------------------------------------------- --------
 *   XfAssembly_Create        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_OOM            保持原值
 *   XfAssembly_Attach        XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfAssembly_RowOwner      XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfAssembly_ElemNodes     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_MESH_NOT_FOUND 保持原值
 *   XfAssembly_DomainElems   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfAssembly_BeginDomain   XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   XfAssembly_Apply         XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW / XF_INVALID_DATA   保持原值
 *   XfAssembly_EndDomain     XF_BAD_PARAM / XF_NOT_IMPLEMENTED / XF_OVERFLOW                     保持原值
 *   ------------------------ ------------------------------------------------------------------- --------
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

#endif /* XF_FORM_ASSEMBLY_H */
