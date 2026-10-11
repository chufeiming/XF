/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Status.h
 *  模块:   core（L0 底座） / status（错误码）
 *  职责:   全内核统一状态码定义、分段路由与字符串化
 *          （`txt/XF/00_总纲与架构设计.md §6`、`txt/XF/01_工程与代码规范.md §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **状态码即契约**：状态码在公共头定义、编号永不复用（Parasolid ifails
 *      与 MPI 错误类经验）。调用方把状态码当稳定 ABI，故只能追加、不可改值——
 *      新增码追加到所属模块段（XF_SEG_*）的**末尾**；插件与行业域组件的扩展码
 *      走预留段 XF_SEG_EXT。
 *
 *      **分段编码便于诊断路由**：高 16 位是模块段（Core/Math/Mesh/FEM/
 *      Material/Solver/...），低 16 位是段内序号。诊断层据此把状态路由到
 *      对应模块的诊断回调，不必维护一张巨型 switch 表。
 *
 *      **内核不抛异常**（`00 篇 §3`）：所有可失败 API 返回 XfStatus、出参后置。
 *      状态码附带严重级（none/mild/serious/fatal，PK_ERROR severity 四级对标），
 *      fatal 意味着内核状态不可信，调用方应丢弃该 Analysis 重建。
 *
 *      **与「数值失败」严格分离**：XF 把求解不收敛**不**当作状态码表达——
 *      它是一次**合法的计算结果**（非线性迭代达到上限仍未满足准则），
 *      走 `XfStepOutcome` + 结构化 `XfConvergeFault`（Solver 层）。状态码只
 *      表达"内核没能把活干完"（参数非法、内存不足、数据损坏）。
 *      ⚠ 混用二者是工业 CAE 常见错误：把不收敛塞进状态码后，调用方无法区分
 *      "减小步长重试即可"与"模型非法"，只能一律当致命错误处理。
 *      分工详见 `txt/XF/09_非线性与线性求解设计.md §7`。
 *------------------------------------------------------------------------------
 *  依赖:   无（L0 最底层，仅标准整型）
 *  导出:   XfStatus、XfSeverity、XF_MAKE_STATUS、XF_OK/XF_SUCCEEDED、
 *          XfStatus_Segment、XfStatus_Number、XfStatus_Severity、XfStatus_Text、
 *          XfStatus_SegmentText
 *  不变量: 0 == XF_OK；模块段内序号单调递增且永不复用；未知码按 SERIOUS 处理
 *  线程:   immutable（纯查表，无状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1：Core 契约层冻结）
 *============================================================================*/
#ifndef XF_CORE_STATUS_H
#define XF_CORE_STATUS_H

#include <stdint.h>
/* `NULL` 是全内核最基础记号而本头是所有公共头的传递底座：凡是见本头即见 NULL。
 * 逐文件补 include 是成百上千处重复声明，在 L0 一次性保证才是根治
 * （与 XK Core/Status.h 同源教训：MSVC/MinGW 的传递包含一旦换 clang 即全盘失效）。 */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/// 状态码（32 位：高 16 位模块段 + 低 16 位段内序号）
/// 约定：0 恒为成功；非 0 由 XF_MAKE_STATUS(seg, no) 组装
typedef int32_t XfStatus;

/// 严重级（对齐 Parasolid PK_ERROR severity 四级） [STABLE]
typedef enum XfSeverity {
    XF_SEV_NONE    = 0,   ///< 无错误（仅 XF_OK 使用）
    XF_SEV_MILD    = 1,   ///< 可忽略的降级：如近似求值回退、格式回退到兼容模式
    XF_SEV_SERIOUS = 2,   ///< 操作失败：数据未产生，模型状态完好可重试（默认级别）
    XF_SEV_FATAL   = 3    ///< 内核状态不可信：须丢弃该 Analysis 重建（如 OOM、模型损坏）
} XfSeverity;

/* ───────────────────────────────────────────────────────────────────────────
 * 模块段宏（状态码高 16 位）
 * 说明：段号与 `txt/XF/02_分层架构与数据流.md` 的层序一一对应（L0 Core …
 *       L8 Solver），便于诊断按层路由；段号一旦发布即固定，新增模块**追加**
 *       段号、不得重排——重排会让所有旧调用方的错误判定静默改道。
 * ──────────────────────────────────────────────────────────────────────── */
#define XF_SEG_CORE      0x0000  ///< L0 Core 底座
#define XF_SEG_MATH      0x0001  ///< L1 数学内核
#define XF_SEG_LINALG    0x0002  ///< L2 线性代数与稀疏求解
#define XF_SEG_MESH      0x0003  ///< L3 网格与离散化
#define XF_SEG_FIELD     0x0004  ///< L4 场与自由度
#define XF_SEG_ELEM      0x0005  ///< L5 单元与有限元离散
#define XF_SEG_MATERIAL  0x0006  ///< L6 材料本构
#define XF_SEG_FORM      0x0007  ///< L7 弱形式/装配/约束/接触
#define XF_SEG_SOLVER    0x0008  ///< L8 求解编排
#define XF_SEG_POST      0x0009  ///< L9 结果与后处理
#define XF_SEG_COMP      0x000A  ///< L10 组件引擎
#define XF_SEG_RUNTIME   0x000B  ///< L11 运行时与并行
#define XF_SEG_IO        0x000C  ///< L12 数据交换
#define XF_SEG_EXT       0x0FFF  ///< 扩展保留段（插件/行业域组件）

/// 组装状态码：高 16 位段号 + 低 16 位序号（段内序号只追加不复用）
/// ⚠ 用 `static_cast` 而非 C 风格 cast：XF 是 C++20 内核（对外是 C ABI，
///   但**编译单位一律 C++**），而宏会被测试与上层原样展开——若宏内是
///   `(int32_t)(x)`，则每次使用都触发 `-Wold-style-cast`，在
///   `-Werror` 下让**调用方**编译失败。宏里的 cast 是调用方的编译负担。
#define XF_MAKE_STATUS(seg, no)                                                   \
    ((static_cast<int32_t>(seg) << 16) | static_cast<int32_t>(no))

/* ───────────────────────────────────────────────────────────────────────────
 * 通用状态码（Core 段，段内序号自 1 起单调递增）
 * ──────────────────────────────────────────────────────────────────────── */
#define XF_OK                   (static_cast<XfStatus>(0))  ///< 成功（唯一为 0 的码）
#define XF_BAD_PARAM            XF_MAKE_STATUS(XF_SEG_CORE, 1)   ///< 参数非法（含空指针/越界/非法枚举）
#define XF_OOM                  XF_MAKE_STATUS(XF_SEG_CORE, 2)   ///< 内存不足或超出 Arena 配额
#define XF_STALE_HANDLE         XF_MAKE_STATUS(XF_SEG_CORE, 3)   ///< 句柄悬空（世代号不匹配）
#define XF_WRONG_DOMAIN         XF_MAKE_STATUS(XF_SEG_CORE, 4)   ///< 跨域引用（句柄所属 Analysis 与当前不一致）
#define XF_NOT_IMPLEMENTED      XF_MAKE_STATUS(XF_SEG_CORE, 5)   ///< 未实现（骨架期显式声明，MILD 级）
#define XF_OVERFLOW             XF_MAKE_STATUS(XF_SEG_CORE, 6)   ///< 容量或数值溢出（含非有限值出现）
#define XF_INVALID_DATA         XF_MAKE_STATUS(XF_SEG_CORE, 7)   ///< 数据不变量被破坏（内部一致性检查失败）
#define XF_IO_NO_STREAM         XF_MAKE_STATUS(XF_SEG_CORE, 8)   ///< 宿主未注册流回调：内核无从写出（宿主集成问题）

/* ───────────────────────────────────────────────────────────────────────────
 * 数学段（L1）
 *
 * **粒度只取 3 个**，判据是「调用方能采取的不同动作」，而非穷举失败原因：
 * 奇异（改初值/换算法）、不收敛（松弛/改判据/改步长）、求值越界（缩区间）。
 * 再细的分类属数值方法内部细节，内核不重复表达。
 * ──────────────────────────────────────────────────────────────────────── */
#define XF_MATH_SINGULAR        XF_MAKE_STATUS(XF_SEG_MATH, 1)   ///< 奇异：矩阵不可逆/退化切线/零向量归一化
#define XF_MATH_NO_CONVERGE     XF_MAKE_STATUS(XF_SEG_MATH, 2)   ///< 迭代不收敛（牛顿/投影/自适应细分）
#define XF_MATH_DOMAIN          XF_MAKE_STATUS(XF_SEG_MATH, 3)   ///< 求值超出参数域（映射/样条/积分点越界）

/* ───────────────────────────────────────────────────────────────────────────
 * 线性代数段（L2）
 * ──────────────────────────────────────────────────────────────────────── */
#define XF_LINALG_SINGULAR      XF_MAKE_STATUS(XF_SEG_LINALG, 1)   ///< 直解遇零/近零主元，LU 分解失败
#define XF_LINALG_NO_CONVERGE   XF_MAKE_STATUS(XF_SEG_LINALG, 2)   ///< Krylov/AMG 迭代未达容差
#define XF_LINALG_ILL_COND     XF_MAKE_STATUS(XF_SEG_LINALG, 3)   ///< 病态：条件数超阈值，解已不可信（FATAL）

/* ───────────────────────────────────────────────────────────────────────────
 * 网格段（L3）
 * ──────────────────────────────────────────────────────────────────────── */
#define XF_MESH_NOT_FOUND       XF_MAKE_STATUS(XF_SEG_MESH, 1)   ///< 实体不存在（节点/单元/面/集）
#define XF_MESH_DUPLICATE       XF_MAKE_STATUS(XF_SEG_MESH, 2)   ///< 重复实体（编号冲突/节点重合）
#define XF_MESH_DEGENERATE      XF_MAKE_STATUS(XF_SEG_MESH, 3)   ///< 退化单元（零体积/零面积/负雅可比）
#define XF_MESH_NON_MANIFOLD    XF_MAKE_STATUS(XF_SEG_MESH, 4)   ///< 非流形：边被超过两个单元共享

/* ───────────────────────────────────────────────────────────────────────────
 * 单元段（L5）
 * ──────────────────────────────────────────────────────────────────────── */
#define XF_ELEM_TYPE_MISMATCH   XF_MAKE_STATUS(XF_SEG_ELEM, 1)    ///< 单元类型与所求数据族不匹配
#define XF_ELEM_JACOBIAN        XF_MAKE_STATUS(XF_SEG_ELEM, 2)    ///< 雅可比退化或行列式非正
#define XF_ELEM_NOT_SUPPORTED   XF_MAKE_STATUS(XF_SEG_ELEM, 3)    ///< 该单元族尚未实现此能力（MILD）

/* ───────────────────────────────────────────────────────────────────────────
 * 材料段（L6）
 * ──────────────────────────────────────────────────────────────────────── */
#define XF_MATL_STATE_INVALID   XF_MAKE_STATUS(XF_SEG_MATERIAL, 1) ///< 本构状态量非法（硬化变量越界/非单调）
#define XF_MATL_YIELD           XF_MAKE_STATUS(XF_SEG_MATERIAL, 2) ///< 塑性返回映射失败（应力修正量超上限）

/* ───────────────────────────────────────────────────────────────────────────
 * 数据交换段（L12）
 *
 * **为什么必须与 XF_NOT_IMPLEMENTED 分开**：XF_NOT_IMPLEMENTED 的严重级是
 * MILD（语义是"可忽略的降级"）。而"磁盘满 / 目录不可写 / 宿主没注册写
 * 回调"是一次真实的、用户可处置的失败，归到 MILD 等于邀请调用方忽略一次
 * 已经丢了数据的操作；且它与"该格式尚未实现"共用一码，调用方无法区分
 * 能力缺失与操作失败——而这两者正确反应完全相反（前者跳过，后者重试/报错）。
 * 分级判据同 XK IO 段（L2 系列）经 R241 裁决的先例。
 * ──────────────────────────────────────────────────────────────────────── */
#define XF_IO_OPEN_FAILED       XF_MAKE_STATUS(XF_SEG_IO, 1)      ///< 打开失败：路径非法/权限不足/目录不存在
#define XF_IO_WRITE_FAILED      XF_MAKE_STATUS(XF_SEG_IO, 2)      ///< 写出或刷盘失败：磁盘满/短写（落盘产物不可信）
#define XF_IO_MALFORMED         XF_MAKE_STATUS(XF_SEG_IO, 3)      ///< 数据畸形：语法错误/截断（已拒绝，未产生半个模型）
#define XF_IO_BOMB              XF_MAKE_STATUS(XF_SEG_IO, 4)      ///< 超出限额：实例数/递归深度/展开体积超上限
#define XF_IO_UNSUPPORTED       XF_MAKE_STATUS(XF_SEG_IO, 5)      ///< 格式/特性在当前版本不支持（MILD，可降级）

/// 成功判定宏：**仅** 0 为成功（低 16 位为 0）
///
/// ⚠ **MILD 不等于成功**——这是本宏最容易被误读的一处，务必说清：
///   `XF_NOT_IMPLEMENTED` 的严重级是 MILD（"可忽略的降级"），但它
///   **不是成功码**，`XF_SUCCEEDED(XF_NOT_IMPLEMENTED)` 为**假**。
///   理由：成功/失败与严重级是**正交**的两个维度。
///     · 成功 = 内核把活干完了吗？（0 = 干完了）
///     · 严重级 = 失败时调用方该不该在意？（MILD = 可以不在意）
///   把两者合成一个判据，调用方就会在"能力缺失"时继续往下走，
///   拿着未初始化的数据继续算——这正是 `00 篇 §8`「绝不返回伪成功」
///   要禁止的行为。
///   ⇒ 正确用法：**先判 `XF_SUCCEEDED`**，不成功再依
///     `XfStatus_Severity` 决定是"MILD 可忽略地继续"还是"必须中止"。
///
/// @note 本宏刻意做成**纯位运算**（无函数调用），因为它在装配/求解的
///       热路径上每行都要判。代价是它**不区分**"0"与"低 16 位为 0 的其它段"
///       ——但由 `XF_MAKE_STATUS` 的构造可证非 0 段的低 16 位必非 0，
///       故该歧义不存在。
#define XF_SUCCEEDED(st) ((static_cast<int32_t>(st) & 0xFFFF) == 0)

/**
 * @brief 取状态码所属模块段（高 16 位）。[STABLE]
 * @param[in] st 状态码。
 * @return 模块段常量（XF_SEG_* 之一；未知段返回其高 16 位原值）。
 * @note 纯位运算、无查表；诊断层据此把状态路由到对应模块处理器。
 * @see XfStatus_Number()
 */
int32_t XfStatus_Segment(XfStatus st);

/**
 * @brief 取状态码段内序号（低 16 位）。[STABLE]
 * @param[in] st 状态码。
 * @return 段内序号（0 表示成功或段内首个错误）。
 * @note 序号在同一段内单调递增且永不复用（新增状态只能追加到段末尾）。
 * @see XfStatus_Segment()
 */
int32_t XfStatus_Number(XfStatus st);

/**
 * @brief 查询状态码严重级。[STABLE]
 * @param[in] st 状态码。
 * @return XfSeverity 严重级。
 * @retval XF_SEV_NONE    st == XF_OK。
 * @retval XF_SEV_SERIOUS 未登记的状态码（默认按严重处理，避免被静默忽略）。
 * @warning fatal 级意味着内核状态不可信，调用方须丢弃该 Analysis 重建。
 * @see XfSeverity
 */
XfSeverity XfStatus_Severity(XfStatus st);

/**
 * @brief 状态码稳定文本（供日志与诊断展示）。[STABLE]
 * @param[in] st 状态码。
 * @return 静态字符串指针，调用方禁止释放。
 * @retval 未登记的状态码 → 返回 `XF_` 前缀 + `UNKNOWN` 的哨兵文本
 *         （**该串是字面量、不是符号**），恒非 NULL。
 * @note 文本不作为控制流依据（不解析字符串判错），仅供展示与日志。
 * @see XfStatus_Severity()
 */
const char* XfStatus_Text(XfStatus st);

/**
 * @brief 取模块段名文本（诊断用）。[STABLE]
 * @param[in] segment 模块段（高 16 位原值）。
 * @return 静态字符串，恒非 NULL；未登记段返回 `"unknown"` 哨兵文本。
 * @note 与 XfStatus_Text 同风格：永不返回 NULL（诊断路径上不得再失败）。
 */
const char* XfStatus_SegmentText(int32_t segment);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_CORE_STATUS_H */
