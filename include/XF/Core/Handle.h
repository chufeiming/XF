/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Handle.h
 *  模块:   core（L0 底座） / handle（实体句柄）
 *  职责:   全内核统一的类型化实体句柄（分区号 + 槽位 + 世代号）
 *          （`txt/XF/00_总纲与架构设计.md §7`、`txt/XF/02_分层架构与数据流.md §4`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **句柄即契约的锚点**：内核内一切跨模块对象（Mesh / Field / Analysis /
 *      Material / Step / Result）都只能通过句柄传递。这带来三条硬性质——
 *      ①布局私有，调用方无法窥探内部结构；②世代号让悬空引用**可检测**而非
 *      静默读到复用后的对象；③分区号让跨分区误用**当场可判**。
 *      这正是 XK/Parasolid 的 handle-table 模式在求解器上的同构应用。
 *
 *      **位布局（64 位，字段顺序对 endian 敏感 → 序列化层须显式编解码）**：
 *          高 20 位 = 分区号（domain）
 *          中 36 位 = 槽位（slot）        2^36 槽，远超任何模型规模
 *          低  8 位 = 世代号（gen）       槽位复用 256 次后才可能被"原世代"命中
 *      ⚠ **世代号只有 8 位不是疏漏而是有意的**：槽位复用后旧句柄仍可能命中
 *        新对象（ABA 问题），本内核的处理是**把该风险降级为"极低概率且可
 *        观测"**——生成报告记录检出次数，而不是声称杜绝。把它做成 16 位会
 *        挤占槽位宽度，且**不能真正杜绝**（32 位也一样），只会给人虚假安全感。
 *        需要强保证的场景请用**显式生命周期**（KeepAlive 作用域）而非句柄。
 *
 *      **NULL 句柄约定**：全 0 为 XF_HANDLE_NULL（分区 0 / 槽位 0 / 世代 0）。
 *      ⚠ 它**不是**一个可用的合法句柄——槽位 0 在实体表中是保留槽，
 *        故任何以它为输入的 API 必定返回 XF_BAD_PARAM。
 *------------------------------------------------------------------------------
 *  依赖:   无（L0 最底层，仅标准整型）
 *  导出:   XfHandle、XF_HANDLE_NULL、XF_MAKE_HANDLE、XF_HANDLE_DOMAIN、
 *          XF_HANDLE_SLOT、XF_HANDLE_GEN、XF_HANDLE_VALID、XfHandle_Text
 *  不变量: XF_HANDLE_NULL 的 domain==0 且 slot==0；槽位 0 为保留槽永不分配
 *  线程:   immutable（纯位运算，无状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（接口先行批次 B1：Core 契约层冻结）
 *============================================================================*/
#ifndef XF_CORE_HANDLE_H
#define XF_CORE_HANDLE_H

#include "XF/Core/Status.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 类型化实体句柄的存储类型（64 位无符号；布局私有，仅经 XF_* 访问器解读）
/// ⚠ **不要**用它做算术比较大小——大小无序；相等性比较才是合法用法。
typedef uint64_t XfHandle;

/// 空句柄（分区 0 / 槽位 0 / 世代 0）。它**不是**合法对象句柄。
#define XF_HANDLE_NULL (static_cast<XfHandle>(0))

/// 组装句柄：域(20) | 槽位(36) | 世代(8)
/// ⚠ 同 `XF_MAKE_STATUS`：宏内用 `static_cast`，否则调用方在 `-Werror`
///   + `-Wold-style-cast` 下编译失败。**宏里的 cast 是调用方的编译负担。**
/// @param[in] dom 分区号（0 表示保留域，合法对象须 ≥1）。
/// @param[in] slot 槽位号（0 保留，永不分配给真实对象）。
/// @param[in] gen  世代号（0 表示未分配状态）。
#define XF_MAKE_HANDLE(dom, slot, gen)                                           \
    ((static_cast<XfHandle>(dom) << 44) | (static_cast<XfHandle>(slot) << 8) |   \
     static_cast<XfHandle>(gen))

/**
 * @brief 取句柄的域（分区）号。[STABLE]
 * @param[in] h 句柄。
 * @return 域号（0..1048575）；XF_HANDLE_NULL 返回 0。
 * @note 跨域句柄传入绝大多数 API 会返回 XF_WRONG_DOMAIN 而非静默操作。
 */
uint32_t XF_HANDLE_DOMAIN(XfHandle h);

/**
 * @brief 取句柄的槽位号。[STABLE]
 * @param[in] h 句柄。
 * @return 槽位号（0..68719476735）；XF_HANDLE_NULL 返回 0。
 */
uint64_t XF_HANDLE_SLOT(XfHandle h);

/**
 * @brief 取句柄的世代号。[STABLE]
 * @param[in] h 句柄。
 * @return 世代号（0..255）；XF_HANDLE_NULL 返回 0。
 * @note 槽位释放并被复用时世代号 +1（255 回绕到 0）；回绕使**旧句柄重新
 *       合法**，见文件头"世代号只有 8 位"的说明。
 */
uint32_t XF_HANDLE_GEN(XfHandle h);

/**
 * @brief 句柄形态校验（**非生命周期校验**）。[STABLE]
 * @param[in] h 句柄。
 * @return XF_OK 表示形态合法（域≠0、槽位≠0）；XF_BAD_PARAM 表示形态非法
 *         （含 XF_HANDLE_NULL）。注意：**这不保证句柄仍然存活**。
 * @warning 形态合法但已失效的句柄（如对象已销毁）只能靠调用该对象所属模块的
 *          API 时做世代号比对来检出，返回 XF_STALE_HANDLE。
 */
XfStatus XF_HANDLE_VALID(XfHandle h);

/**
 * @brief 句柄的稳定文本（诊断用，形如 `mesh#3:12:5`）。[STABLE]
 * @param[in] h 句柄。
 * @return 静态字符串指针，调用方禁止释放；恒非 NULL。
 * @note 文本不作为控制流依据，仅供展示与日志。
 */
const char* XfHandle_Text(XfHandle h);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_CORE_HANDLE_H */
