/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tools/snapshot/SnapshotMain.cpp
 *  模块:   tools / snapshot（黄金快照与 ABI 基线产出）
 *  职责:   产出可回归比对的行为快照文本
 *          （`txt/XF/16_测试与验证方法学.md §6`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
#  说明:
 *      **快照里刻意不含坐标数值，只含结构与拓扑**：数值会随容差策略与
 *      浮点实现版本翻动，让快照在无关改动上频繁失败——一旦门禁"经常红"，
 *      就会被台账化绕过，而绕过是不可逆的。故快照记录的是**形状**：
 *      单元族分布、自由度计数、状态码文本、版本三元组。
 *------------------------------------------------------------------------------
*  依赖:   xf/xf.h、xf/mesh/mesh.h
 *  导出:   （无；工具目标只提供 main）
 *  不变量: 相同库版本下输出逐字节一致；Elem 表条目数与公共头枚举一致
 *  线程:   non-thread-safe
#------------------------------------------------------------------------------
#  变更:
#      2026-10-11  rev1  初版
#============================================================================*/
#include "XF/XF.h"
#include "XF/Mesh/Mesh.h"

#include <cstdio>

int main(void)
{
    std::printf("# XF 快照 v1\n");
    std::printf("build: %s\n", XfBuild_Ask());

    int major = 0, minor = 0, patch = 0;
    XfVersion_Ask(&major, &minor, &patch);
    std::printf("version: %d.%d.%d abi=%d\n", major, minor, patch, XF_ABI_VERSION);

    // ── 单元族表（形状性快照：族名/节点数/维数/积分点数）────────────────
    std::printf("[elem]\n");
    // ★ 上界取**枚举末成员**（枚举**只追加** ⇒ 末成员即最大值）⇒
    //   新增族（0.3.0 的 XF_ELEM_BEAM2 = 23）自动纳入快照范围
    //   （原上界写死 XF_ELEM_HEX8L ⇒ BEAM2 被漏掉 ⇒ 快照缺行）
    for (int t = 0; t <= XF_ELEM_BEAM2; ++t) {
        XfElemInfo info;
        if (XfElem_AskInfo(static_cast<XfElemType>(t), &info) != XF_OK) {
            std::printf("  %d: <unregistered>\n", t);
            continue;
        }
        std::printf("  %s nodes=%d dim=%d solid=%d layered=%d shell=%d order=%d gp=%d\n",
                    info.name, info.nodeNums, info.dim, info.isSolid,
                    info.isLayered, info.isShell, info.order, info.gpNums);
    }

    // ── 状态码文本（契约性快照：新增码必在此显形）──────────────────────
    std::printf("[status]\n");
    const XfStatus codes[] = {
        XF_OK, XF_BAD_PARAM, XF_OOM, XF_STALE_HANDLE, XF_WRONG_DOMAIN,
        XF_NOT_IMPLEMENTED, XF_OVERFLOW, XF_INVALID_DATA, XF_IO_NO_STREAM,
        XF_MATH_SINGULAR, XF_MATH_NO_CONVERGE, XF_MATH_DOMAIN,
        XF_LINALG_SINGULAR, XF_LINALG_NO_CONVERGE, XF_LINALG_ILL_COND,
        XF_MESH_NOT_FOUND, XF_MESH_DUPLICATE, XF_MESH_DEGENERATE,
        XF_MESH_NON_MANIFOLD, XF_ELEM_TYPE_MISMATCH, XF_ELEM_JACOBIAN,
        XF_ELEM_NOT_SUPPORTED, XF_MATL_STATE_INVALID, XF_MATL_YIELD,
        XF_IO_OPEN_FAILED, XF_IO_WRITE_FAILED, XF_IO_MALFORMED,
        XF_IO_BOMB, XF_IO_UNSUPPORTED
    };
    for (XfStatus st : codes) {
        std::printf("  seg=%d no=%d sev=%d text=%s\n",
                    XfStatus_Segment(st), XfStatus_Number(st),
                    static_cast<int>(XfStatus_Severity(st)), XfStatus_Text(st));
    }

    // ── 硬件事务拓扑（形状性；数值随机器变化，故只记录字段存在性）──────
    XfHwTopology topo;
    (void)XfHw_Get(&topo);
    std::printf("[topology] sockets=%d cores_per_socket=%d threads_per_core=%d "
                "cache_line=%d numa=%d\n",
                topo.socketNums, topo.corePerSocket, topo.threadPerCore,
                topo.cacheLine, topo.numaNodeNums);

    return 0;
}
