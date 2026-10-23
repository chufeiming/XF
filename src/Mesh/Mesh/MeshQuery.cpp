/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Mesh/MeshQuery.cpp
 *  模块:   mesh（L3） / mesh（网格查询 · 规模统计与包围盒）
 *  职责:   `Mesh/Mesh.h` 两个查询入口的真实实现：`XfMesh_Stats` /
 *          `XfMesh_Bounds`（创建与销毁在 `MeshCore.cpp`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **★ `XfMesh_Stats` 六项口径（裁定 224 ③ · 逐项定死 · 照此实现）**：
 *        `nodeNums`/`elemNums` = Create 传入值（精确）· `faceNums` = **0**
 *        （面是**缝合产物** · 属 `S2-MESH-SEW`）· `edgeNums` = **0**（缝合前
 *        无边）· `dofNums` = **3 × nodeNums**（**结构场** 3/节点 · ADR 21
 *        篇:611；⚠ 公共头未写明场族归属 ⇒ 已登记缺口 · 随 `XfFieldSet` 枚举
 *        一并解决）· `fixedDofNums` = **0**（约束属 L7）· `linalgNums` =
 *        **0**（线性无关性属求解层）。
 *
 *      **包围盒是「归约」**：按**节点号升序串行**扫描（禁并行归约树、禁哈希
 *      序）⇒ 同一输入多次调用**逐位相同**（确定性纪律）。
 *
 *      **失败即「无此结果」**：失败**不写**出参（`stat` / `min` / `max` 保持
 *      调用方原值）。冻结头另写「退化网格（无单元）返回 `XF_MESH_DEGENERATE`
 *      且**不写**出参」⇒ 本实现照此：空单元网格返 `XF_MESH_DEGENERATE`。
 *
 *      **min / max 可空**（冻结头 `@param` 明写）⇒ 只写非空的那一侧；两者皆
 *      空即无输出可写，仍返 `XF_OK`（该请求本身可满足）。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh（公共契约）
 *  导出:   XfMesh_Stats、XfMesh_Bounds
 *  不变量: `Stats.dofNums` 取**结构场** 3/节点；face/edge = 0（缝合前）；
 *          失败时**不写出参**
 *  线程:   只读（拓扑 immutable）⇒ 可并发只读
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-23  rev1  初版（S2-MESH-CORE-IMPL 拆批 · 裁定 224：网格查询两
 *                      个入口由桩转真实实现；`Stats` 六项口径按裁定 ③ 落地）
 *============================================================================*/
#include "XF/Mesh/Mesh.h"
// 层内接缝的唯一事实源（私有头 · 不进公共面）
#include "MeshInternal.h"

#include <cstdint>

extern "C" {

XfStatus XfMesh_Stats(XfMesh mesh, XfMeshStat* stat)
{
    if (stat == nullptr) {
        return XF_BAD_PARAM;
    }
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;   // 句柄非法（冻结头：句柄非法 ⇒ XF_BAD_PARAM）
    }
    // ★ 六项口径见文件头注（裁定 224 ③）：face/edge = 0（缝合前）·
    //   dofNums = 结构场 3/节点 · fixed/linalg = 0（归上层）。
    XfMeshStat s;
    s.nodeNums = m->nodeNums;
    s.elemNums = m->elemNums;
    s.faceNums = 0;
    s.edgeNums = 0;
    s.dofNums = kDofPerNodeStructural * m->nodeNums;
    s.fixedDofNums = 0;
    s.linalgNums = 0;
    *stat = s;   // 整体一次写出 ⇒ 不出现「半写」状态
    return XF_OK;
}

XfStatus XfMesh_Bounds(XfMesh mesh, double min[3], double max[3])
{
    XfMeshImpl* m = XfMeshInt_Resolve(mesh);
    if (m == nullptr) {
        return XF_BAD_PARAM;
    }
    if (m->elemNums < 1) {
        return XF_MESH_DEGENERATE;   // 退化网格（无单元）⇒ **不写出参**
    }
    // 归约：按**节点号升序串行**（禁并行归约树）⇒ 同一输入多次调用逐位相同
    double lo[3] = {m->coords[0], m->coords[1], m->coords[2]};
    double hi[3] = {m->coords[0], m->coords[1], m->coords[2]};
    for (int64_t i = 1; i < m->nodeNums; ++i) {
        const double* p = m->coords + kCoordPerNode * i;
        for (int32_t k = 0; k < 3; ++k) {
            if (p[k] < lo[k]) {
                lo[k] = p[k];
            }
            if (p[k] > hi[k]) {
                hi[k] = p[k];
            }
        }
    }
    if (min != nullptr) {   // 冻结头：min / max **可空**
        min[0] = lo[0];
        min[1] = lo[1];
        min[2] = lo[2];
    }
    if (max != nullptr) {
        max[0] = hi[0];
        max[1] = hi[1];
        max[2] = hi[2];
    }
    return XF_OK;
}

}  // extern "C"
