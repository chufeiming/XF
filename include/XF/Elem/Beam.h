/*==============================================================================
 *  XF — 工业级自研 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   Beam.h
 *  模块:   elem（L5） / beam（梁单元契约面）
 *  职责:   梁单元的**截面参数**与**理论口径**契约
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本头是 L5 的梁契约面**（队列项 `ELEM-BEAM-CONTRACT-BATCH`；设计输入
 *      `docs/DEFECTS/evidence/elem_family_param_prep.md` · 方案
 *      `docs/DEFECTS/evidence/elem_beam_contract_proposal.md` §2.3）：
 *      它承载**梁专用的截面参数结构**与**理论口径枚举**，**不改任何既有结构体**。
 *
 *      ★ **截面通道独立于族私有上下文（`ctx`）**：单元族的 `ctx` 是**族级私有**
 *        数据（形函数表、预计算量……），**一次注册、全族共享** ⇒ 若把截面放进
 *        `ctx`，则「同一族、不同截面的单元」**无法共存** ⇒ 截面必须走**另一条
 *        通道**：单元几何上下文**末尾追加**的 `section` 指针（**逐单元**给出）
 *        ⇒ ⇒ **一个族注册一次，承载任意多个截面**。
 *        ⚠ 代价 = **类型安全靠约定**：该指针的静态类型是 `const void*`
 *        （L5 核心契约头**不引入同层新头依赖** ⇒ 同层互不依赖）⇒ 解释约定写在本
 *        头：**梁族按本约定解释** —— `section` 指向一个 `XfBeamSection`。
 *
 *      ★ **理论口径不另开族枚举**：Euler-Bernoulli（不计剪切变形）与 Timoshenko
 *        （含剪切变形）是**同一族**的两种建模口径 ⇒ 由截面参数 `model` 选择 ⇒
 *        族枚举**只加** `XF_ELEM_BEAM2` **一个**成员（在 `Mesh.h`）。
 *
 *      ★ **材质参数不在截面里**：E / ν / G / ρ 仍走材料上下文 ⇒ 截面**只管几何**。
 *
 *      ★ **截面库（型材表）不属 L5**：型材库属属性/材料层 ⇒ 本头**只定义承载结构**。
 *------------------------------------------------------------------------------
 *  依赖:   core/status
 *  导出:   XfBeamModel、XfBeamSection
 *  不变量: 截面参数的**单位恒为 SI**（m / m² / m⁴）；`model` 决定理论口径；
 *          截面通道与族私有上下文**相互独立**（一个族可承载任意多个截面）
 *  线程:   immutable（纯数据结构；无可变全局状态）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `ELEM-BEAM-CONTRACT-BATCH` 准备批：
 *                        梁族公共面契约 —— 截面结构 + 理论口径枚举；
 *                        ★ 公共头新增 ⇒ 同批须 ABI 重基线 + 提 minor）
 *============================================================================*/
#ifndef XF_ELEM_BEAM_H
#define XF_ELEM_BEAM_H

#include "XF/Core/Status.h"

#ifdef __cplusplus
extern "C" {
#endif

/// 梁的理论口径（**建模口径**，不属几何族；由截面参数选择）[STABLE]
typedef enum XfBeamModel : int {
    XF_BEAM_EULER_BERNOLLI = 0,  ///< Euler-Bernoulli：不计剪切变形（长细梁极限）
    XF_BEAM_TIMOSHENKO     = 1   ///< Timoshenko：计入剪切变形（短粗梁极限）
} XfBeamModel;

/**
 * @brief 梁截面参数（**逐单元**给出 · SI 单位）。[STABLE]
 * @note 成员用 `///<` 尾随注释，故此处不逐字段写 `@param`——它是**入参结构**，
 *       语义由本头与 `ElemKernel.h` 的截面通道约定共同界定。
 * @note ★ **单位恒为 SI**（`Mesh.h` 的「坐标与单位的双重纪律」）：长度 m ·
 *       面积 m² · 惯性矩 m⁴ · 无量纲系数无量纲 ⇒ 调用方单位只经边界换算。
 * @note ★ **本结构不含材质参数**：E / ν / G / ρ 走材料上下文 ⇒ 截面**只管几何**。
 * @note ★ **零点值的口径**：`asy` / `asz` 为 0 ⇒ 取 `area`；`kappa` 为 0 ⇒ 取 5/6
 *       ⇒ **零值是「未指定」的合法取值**，不是「退化」。
 */
typedef struct XfBeamSection {
    double     area;    ///< 截面积 A（SI m²）
    double     iyy;     ///< 主惯性矩 Iyy（SI m⁴；绕局部 y 轴）
    double     izz;     ///< 主惯性矩 Izz（SI m⁴；绕局部 z 轴）
    double     j;       ///< 扭转常数 J（SI m⁴；绕梁轴）
    double     asy;     ///< 剪切面积 Asy（SI m²；0 ⇒ 取 `area`）
    double     asz;     ///< 剪切面积 Asz（SI m²；0 ⇒ 取 `area`）
    double     kappa;   ///< 剪切修正系数 κ（无量纲；0 ⇒ 取 5/6）
    XfBeamModel model;  ///< 理论口径（EB / Timoshenko）
} XfBeamSection;

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* XF_ELEM_BEAM_H */
