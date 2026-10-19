/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Field.h
 *  模块:   core（L0 底座） / field（场数据段的句柄解析）
 *  职责:   场句柄 → 裸数据段的解析（只读视图 / 可写视图）与绑定登记
 *          （`txt/XF/21_架构决策记录.md` ADR-0025）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本头只解决一个问题：L2 拿不到 `XfField` 的裸缓冲。**
 *
 *      L2 的**已冻结**公共入口以 `XfField` 为参数：`Linalg/Oper.h` 的
 *      `XfMat_SpMV` / `XfMat_SpMVTranspose`，`Linalg/Sparse.h` 的
 *      `XfMat_Solve` / `XfMat_Factorize`。而取数器 `XfField_Data` 住在 L4
 *      （`include/XF/Field/Field.h`）⇒ L2 include 它就是**依赖向上**
 *      （depscan D001 判红），L2 因而**根本无法实现这组成组入口**。
 *
 *      ⇒ 故把「句柄 → 数据段」的解析能力下移到 L0（ADR-0025）。本头是
 *        **新建**头（ADR-0016：新增入口一律新建头，不改已冻结头），
 *        L4 的 `Field/Field.h` 保留全部**业务语义**并改为转发。
 *
 *      **为什么 L0 需要「登记」而不是「解析」**：`XfField` 是不透明句柄
 *      （`Core/Entity.h` 的 `XfHandle`：域 | 槽位 | 世代），L0 **没有**实体
 *      注册表 ⇒ 光有句柄类型不够，还须有「句柄 → 数据段」的映射。
 *      本头提供该映射的**唯一**写入点（`XfField_BindData`）：**拥有层**
 *      （L4）在建场时登记、在销场时注销。其它层调用它等于伪造一个场。
 *
 *      **两个取数入口不是重复，是两条通道**（见 ADR-0026）：
 *        · `XfField_View`    —— **检查通道**：只读视图，供装配/约束/接触
 *          扫描用。ADR-0023 承诺的「只读视图」纪律**原封不动**适用于它。
 *        · `XfField_ViewMut` —— **计算通道**：可写视图，供 L2 的乘法/求解
 *          把结果写进结果缓冲。合同上**明确授予**写权限。
 *      ⇒ 两者都遵守同一条生命周期纪律：**视图随场销毁而失效**。
 *
 *      **可写视图的代价（必须写明，不得含糊）**：调用方若越权改写（写了
 *      不属于自己的分段、写了 halo 重叠区），会破坏内核不变量
 *      （`Field/Field.h` 的「halo 交换后重叠区逐位一致」）。
 *      故**分区独占写**的责任在调用方：L2 只写自己负责的行区间，
 *      halo 区由 `XfField_HaloExchange` 统一更新。
 *      ⚠ 本头**不**做区域判定——L0 不知道域划分，那是 L4 的语义。
 *------------------------------------------------------------------------------
 * 依赖:   core/status、core/entity
 * 导出:   XfField_View、XfField_ViewMut、XfField_BindData、XfField_UnbindData
 * 不变量: 同一句柄的绑定至多一条；解绑后再取数返回 XF_STALE_HANDLE；
 *          视图指针与登记时的指针逐位相同（零拷贝，无中间缓冲）
 * 线程:   绑定/解绑与取数均线程安全（登记表内部有锁）；
 *          视图本身的读写安全由调用方的分区独占写纪律保证
 *------------------------------------------------------------------------------
 * 变更:
 *      2026-10-19  rev1  初版（实施 ADR-0025：场句柄与取数下移 L0；
 *                        新增可写视图以支撑 L2 的句柄级乘法/求解入口；
 *                        只读/可写两通道的分工见 ADR-0026）
 *============================================================================*/
#ifndef XF_CORE_FIELD_H
#define XF_CORE_FIELD_H

#include "XF/Core/Status.h"
#include "XF/Core/Entity.h"   // XfField 句柄类型、XfValueKind（L0 登记）

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 取场的数据段（**只读零拷贝视图** · 检查通道）。[STABLE]
 * @param[in]  field     场句柄。
 * @param[out] data      出参数据段首地址（**只读**，调用方不得改写）。
 * @param[out] nums      出参元素个数（可空；= 自由度总数 × 每自由度分量数）。
 * @param[out] valueKind 出参值类型（可空；`XfValueKind`）。
 * @return XF_OK；句柄形态非法（NULL / 域 0 / 槽位 0）或 data 为 NULL 返回
 *         XF_BAD_PARAM；句柄**未绑定**数据段（从未绑定或已注销）返回
 *         XF_STALE_HANDLE。
 * @note **零拷贝**：返回的指针与登记时的指针逐位相同，不复制、不分配。
 * @note **生命周期**：视图随场销毁而失效；销毁后继续使用即为悬垂访问。
 * @warning 视图**只读**。调用方若改写它即破坏内核不变量
 *          （`Field/Field.h` 的「halo 交换后重叠区逐位一致」）。
 * @see XfField_ViewMut(), XfField_BindData()
 */
XfStatus XfField_View(XfField field, const void** data, int64_t* nums,
                      XfValueKind* valueKind);

/**
 * @brief 取场的数据段（**可写零拷贝视图** · 计算通道）。[STABLE]
 * @param[in]  field     场句柄。
 * @param[out] data      出参数据段首地址（**可写**）。
 * @param[out] nums      出参元素个数（可空；= 自由度总数 × 每自由度分量数）。
 * @param[out] valueKind 出参值类型（可空；`XfValueKind`）。
 * @return XF_OK；句柄形态非法（NULL / 域 0 / 槽位 0）或 data 为 NULL 返回
 *         XF_BAD_PARAM；句柄未绑定数据段返回 XF_STALE_HANDLE。
 * @note **为什么必须有它**：L2 的 `XfMat_SpMV` / `XfMat_Solve` 的结果参数
 *       是 `@param[out]`（乘法要**写入**结果缓冲），只读取数器在语义上不够用
 *       （ADR-0025）。
 * @warning **写权限是合同授予的，不是"看一眼"**：
 *          调用方**只**写自己负责的行区间；halo 重叠区只能经
 *          `XfField_HaloExchange` 更新，否则破坏「重叠区逐位一致」不变量。
 * @note 本入口**不**做区域判定——域划分是 L4 的语义，L0 不知道。
 * @see XfField_View()
 */
XfStatus XfField_ViewMut(XfField field, void** data, int64_t* nums,
                         XfValueKind* valueKind);

/**
 * @brief 登记场的数据段（**句柄 → 数据段的唯一写入点**）。[STABLE]
 * @param[in] field     场句柄（须由拥有层创建）。
 * @param[in] data      数据段首地址（须在场的生命周期内有效）。
 * @param[in] nums      元素个数（= 自由度总数 × 每自由度分量数；须 ≥ 0）。
 * @param[in] valueKind 值类型（`XfValueKind`）。
 * @return XF_OK；句柄形态非法、data 为 NULL 或 nums < 0 返回 XF_BAD_PARAM；
 *         登记表已满返回 XF_OOM。
 * @note **只应由拥有层（L4 Field）调用**：建场时登记、销场时注销。
 *       其它层调用它等于**伪造一个场**，会让 L2 在不存在的对象上计算。
 * @note 同一句柄**重复登记**是**覆盖**（旧登记被丢弃）而非报错——
 *       建场方可能先登记只读视图再升级为可写。
 * @note `data` 取**非 const** 指针：登记即意味着该数据段**可写**，
 *       否则 `XfField_ViewMut` 就得靠 const_cast 交付写权限
 *       （`-Wcast-qual` 下那是明确的告警，而非可接受的写法）。
 * @see XfField_UnbindData()
 */
XfStatus XfField_BindData(XfField field, void* data, int64_t nums,
                           XfValueKind valueKind);

/**
 * @brief 注销场的数据段（场销毁时调用）。[STABLE]
 * @param[in] field 场句柄；未绑定或形态非法时为**无操作**（幂等）。
 * @note 注销后所有由该句柄取得的视图立即失效。
 * @see XfField_BindData()
 */
void XfField_UnbindData(XfField field);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_CORE_FIELD_H */
