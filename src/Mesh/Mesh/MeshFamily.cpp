/*==============================================================================
 *  XF — 工业级自研 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Mesh/MeshFamily.cpp
 *  模块:   mesh（L3） / mesh（单元族的拓扑知识）
 *  职责:   单元族的**规范拓扑族**映射、**要求的最小仿射维数**、**边模板**与
 *          **仿射维数**计算（`XfMesh_Create` 四项校验的知识底座）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件是「拓扑族语义」的库内权威**：公共面把 `XfElemFamily` 显式交给
 *      调用方（签名携带拓扑族语义），但**映射关系由库内持有** ⇒ 调用方不必自行
 *      维护「形状→族」映射，却**必须显式携带**该值 ⇒ 二者**双向对账**
 *      （不一致即 `XF_BAD_PARAM`）⇒ 冗余量**不能填错**。
 *
 *      ★ **退化判据为何用「仿射维数」而不是「体积/面积公式」**：体积/面积公式
 *        **依赖节点顺序约定**（各族的节点序在正本里逐族给定，本窗未逐族核对）
 *        ⇒ 用它们就得**先抄一遍节点序** ⇒ 抄错 ⇒ 退化判据静默失灵。
 *        ⇒ 改用**仿射维数**（节点集张成的仿射空间维数）：**与节点顺序无关**
 *        ⇒ 对**任意族**都成立 ⇒ 阈值口径也统一（散布矩阵的最小主元 vs 最大对角元）。
 *
 *      ★ **边模板只对部分族成立（诚实边界）**：LINE / TRI / QUAD / SHELL 的线性阶
 *        形态与 TET 的线性阶形态**可判定**；其余族（HEX / PENTA / WEDGE /
 *        PYRAMID 的高阶形态与层状族）**边模板尚无冻结契约** ⇒ 本窗**不可判定**
 *        ⇒ 兑现依赖缝合批（`S2-MESH-SEW`）⇒ 与公共头 `Mesh.h` 的 `@note`
 *        「非流形判据的可判定范围」**逐字对齐**。
 *------------------------------------------------------------------------------
 *  依赖:   mesh/mesh（公共契约）
 *  导出:   XfMeshInt_CanonicalFamily、XfMeshInt_FamilyAffineDim、
 *          XfMeshInt_ElementEdges、XfMeshInt_AffineDim
 *  不变量: 本文件**纯函数**（无可变全局状态）；规范族表的长度恒等于
 *          `XfElemType` 的取值域（编译期 `static_assert` 钉死）
 *  线程:   reentrant
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-25  rev1  初版（队列项 `ELEM-BEAM-CONTRACT-BATCH` 准备批：
 *                        拓扑族语义入签名 ⇒ 库内权威映射 + 退化/非流形判据底座）
 *============================================================================*/
#include "XF/Mesh/Mesh.h"

// 层内接缝（内部形态 · 不进公共面）
#include "MeshInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

/// 退化判据的**相对阈值**（沿用 `Eval.h` 的 `XF_ELEM_JACOBIAN_TOL = 1e-12`
/// 先例）：散布矩阵的最小主元 ≤ 阈值 × 最大对角元 ⇒ 该方向退化。
constexpr double kDegenerateTolRel = 1.0e-12;

/// 单元族 → **规范拓扑族**（24 族逐行；**索引 = `XfElemType` 取值**）。
/// ★ 本表是**库内权威**：调用方在 `XfElemBlock.family` 里给出的值须与本表
///   **一致**，否则 `XF_BAD_PARAM` ⇒ 冗余量**不能填错**。
const XfElemFamily kCanonicalFamily[] = {
    XF_FAMILY_POINT,    // XF_ELEM_POINT
    XF_FAMILY_LINE,     // XF_ELEM_LINE
    XF_FAMILY_TRI,      // XF_ELEM_TRI2
    XF_FAMILY_TRI,      // XF_ELEM_TRI3
    XF_FAMILY_QUAD,     // XF_ELEM_QUAD4
    XF_FAMILY_QUAD,     // XF_ELEM_QUAD8
    XF_FAMILY_TET,      // XF_ELEM_TET4
    XF_FAMILY_TET,      // XF_ELEM_TET10
    XF_FAMILY_HEX,      // XF_ELEM_HEX8
    XF_FAMILY_HEX,      // XF_ELEM_HEX20
    XF_FAMILY_PENTA,    // XF_ELEM_PENTA6
    XF_FAMILY_PENTA,    // XF_ELEM_PENTA15
    XF_FAMILY_PYRAMID,  // XF_ELEM_PYRAM5
    XF_FAMILY_WEDGE,    // XF_ELEM_WEDGE6
    XF_FAMILY_WEDGE,    // XF_ELEM_WEDGE15
    XF_FAMILY_SHELL,    // XF_ELEM_SHELL3
    XF_FAMILY_SHELL,    // XF_ELEM_SHELL4
    XF_FAMILY_SHELL,    // XF_ELEM_SHELL6
    XF_FAMILY_SHELL,    // XF_ELEM_SHELL8
    XF_FAMILY_VOICE,    // XF_ELEM_VOICE8
    XF_FAMILY_LAYER,    // XF_ELEM_LAYER4
    XF_FAMILY_PENTA,    // XF_ELEM_PENTA6L
    XF_FAMILY_HEX,      // XF_ELEM_HEX8L
    XF_FAMILY_LINE      // XF_ELEM_BEAM2（拓扑同线：2 节点 1 边）
};

constexpr int32_t kCanonicalFamilyCount =
    static_cast<int32_t>(sizeof(kCanonicalFamily) / sizeof(kCanonicalFamily[0]));

}  // namespace

extern "C" {

bool XfMeshInt_CanonicalFamily(XfElemType type, XfElemFamily* out)
{
    if (out == nullptr) {
        return false;
    }
    const int32_t idx = static_cast<int32_t>(type);
    if (idx < 0 || idx >= kCanonicalFamilyCount) {
        return false;
    }
    *out = kCanonicalFamily[idx];
    return true;
}

int32_t XfMeshInt_FamilyAffineDim(XfElemFamily fam)
{
    switch (fam) {
    case XF_FAMILY_POINT:    return 0;
    case XF_FAMILY_LINE:     return 1;
    case XF_FAMILY_TRI:
    case XF_FAMILY_QUAD:
    case XF_FAMILY_SHELL:
    case XF_FAMILY_LAYER:    return 2;
    case XF_FAMILY_TET:
    case XF_FAMILY_HEX:
    case XF_FAMILY_PENTA:
    case XF_FAMILY_PYRAMID:
    case XF_FAMILY_WEDGE:
    case XF_FAMILY_VOICE:    return 3;
    default:                 return -1;   // 越界族值 ⇒ 由调用方判红
    }
}

int32_t XfMeshInt_ElementEdges(XfElemFamily fam, int32_t nodeNums, int32_t* out)
{
    if (out == nullptr) {
        return 0;
    }
    switch (fam) {
    case XF_FAMILY_LINE:
        if (nodeNums != 2) {
            return 0;
        }
        out[0] = 0; out[1] = 1;
        return 1;
    case XF_FAMILY_TRI:
        if (nodeNums == 2) {
            out[0] = 0; out[1] = 1;
            return 1;
        }
        if (nodeNums != 3) {
            return 0;
        }
        out[0] = 0; out[1] = 1;
        out[2] = 1; out[3] = 2;
        out[4] = 2; out[5] =  0;
        return 3;
    case XF_FAMILY_QUAD:
    case XF_FAMILY_SHELL:
        if (nodeNums == 3) {
            out[0] = 0; out[1] = 1;
            out[2] = 1; out[3] = 2;
            out[4] = 2; out[5] = 0;
            return 3;
        }
        if (nodeNums != 4) {
            return 0;
        }
        out[0] = 0; out[1] = 1;
        out[2] = 1; out[3] = 2;
        out[4] = 2; out[5] = 3;
        out[6] = 3; out[7] = 0;
        return 4;
    case XF_FAMILY_TET:
        if (nodeNums != 4) {
            return 0;
        }
        // 四面体的 6 条边 = 4 个节点的**全部两两组合** ⇒ **与节点序无关**
        out[0]  = 0; out[1]  = 1;
        out[2]  = 0; out[3]  = 2;
        out[4]  = 0; out[5]  = 3;
        out[6]  = 1; out[7]  = 2;
        out[8]  = 1; out[9]  = 3;
        out[10] = 2; out[11] = 3;
        return 6;
    default:
        return 0;   // 边模板未冻结 ⇒ 不可判定
    }
}

int32_t XfMeshInt_AffineDim(const double* coords, const int32_t* conn, int32_t nodeNums)
{
    if (coords == nullptr || conn == nullptr || nodeNums < 1) {
        return 0;
    }
    double center[3] = { 0.0, 0.0, 0.0 };
    for (int32_t i = 0; i < nodeNums; ++i) {
        const int64_t n = conn[i];
        center[0] += coords[3 * n];
        center[1] += coords[3 * n + 1];
        center[2] += coords[3 * n + 2];
    }
    const double inv = 1.0 / static_cast<double>(nodeNums);
    center[0] *= inv;
    center[1] *= inv;
    center[2] *= inv;

    double scatter[3][3] = { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } };
    for (int32_t i = 0; i < nodeNums; ++i) {
        const int64_t n = conn[i];
        const double v[3] = { coords[3 * n] - center[0],
                              coords[3 * n + 1] - center[1],
                              coords[3 * n + 2] - center[2] };
        for (int32_t r = 0; r < 3; ++r) {
            for (int32_t c = 0; c < 3; ++c) {
                scatter[r][c] += v[r] * v[c];
            }
        }
    }

    const double maxDiag = std::max(scatter[0][0],
                                    std::max(scatter[1][1], scatter[2][2]));
    if (!(maxDiag > 0.0)) {
        return 0;   // 全部节点重合 ⇒ 零维
    }
    // Cholesky 分解（3×3）：正主元的个数 = 秩 = 仿射维数
    double lower[3][3] = { { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 }, { 0.0, 0.0, 0.0 } };
    int32_t rank = 0;
    for (int32_t k = 0; k < 3; ++k) {
        double d = scatter[k][k];
        for (int32_t j = 0; j < k; ++j) {
            d -= lower[k][j] * lower[k][j];
        }
        if (d <= kDegenerateTolRel * maxDiag) {
            break;   // 该方向退化
        }
        lower[k][k] = std::sqrt(d);
        for (int32_t r = k + 1; r < 3; ++r) {
            double t = scatter[r][k];
            for (int32_t j = 0; j < k; ++j) {
                t -= lower[r][j] * lower[k][j];
            }
            lower[r][k] = t / lower[k][k];
        }
        ++rank;
    }
    return rank;
}

}  // extern "C"
