/*==============================================================================
 *  XF — 工业级自研 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Mesh/Mesh/ElemInfo.cpp
 *  模块:   mesh（L3） / mesh（单元族静态描述表 · 真实实现）
 *  职责:   `XfElem_AskInfo` 的**唯一真实实现**：查询 24 个单元族的编译期
 *          常量静态表（与具体网格实例无关，可全局缓存）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **骨架期纪律：绝不返回伪成功**。若未实现的入口返回 XF_OK 并写出参
 *      （哪怕是全零），并行开发期就会出现"编译过、测试过、结果错"的假绿灯——
 *      而这类假绿灯往往在几十个批次之后才暴露，代价是整条时间线。
 *      故本文件**只**实现 `XfElem_AskInfo` 一条真实路径；其余 Mesh 入口的桩
 *      由生成器持有（`src/Mesh/Mesh/Stub.cpp`），**恒返回 XF_NOT_IMPLEMENTED
 *      且不写出参**。
 *
 *      **单元族静态描述表是例外，它现在就是真的**：`XfElem_AskInfo` 查询的是
 *      编译期常量表，不依赖任何运行时设施，实现它零风险且立刻产生价值
 *      （单元库、IO、后处理都要读这张表）。这也是"接口先行"能安全冻结
 *      `Mesh.h` 的前提之一——表一旦被下游依赖，就成了 ABI 的一部分。
 *
 *      **不写出参的理由**（继承 XK 的两段式查询失败契约）：失败即"无此结果"，
 *      写 0 与"结果为空"不可区分，调用方无从分辨。
 *
 *      **本文件为何从 `src/Mesh/Data/Stub.cpp` 迁来**：`src/Mesh/Data/`
 *      不对应任何公共头（`include/XF/Mesh/` 下无 `Data.h`）⇒ 违反「头目录
 *      镜像」纪律 ⇒ 属非镜像孤儿目录。实现文件须按**头目录镜像**放置
 *      （`Math/<头名>/<头名>.cpp`），否则同一头会有「真实实现 + 生成桩」
 *      两份定义 ⇒ 链接期重复符号。故 23 族静态表随其唯一实现迁至
 *      `src/Mesh/Mesh/ElemInfo.cpp`（`Mesh.h` 的镜像路径），同批删除
 *      `src/Mesh/Data/`。
 *
 *      **散文为何必须写在这里**：生成器（`tools/gen_stub.py`）只刷新带自己
 *      哨兵的桩文件，**不复制散文** ⇒ 手写文件一旦删除，其头注里的纪律条款
 *      就会静默丢失 ⇒ 故迁档时逐段搬运（见下方「变更」）。
 *
 *      ★ **rev3 · 逐族对账**（原子批前置 · 裁定 254 ⑥ ①；判据 =「契约面直读 >
 *        代码实测」）⇒ 逐族结果见**静态表上方的注释块**。
 *------------------------------------------------------------------------------
 *  依赖:   core/status、core/handle、core/diag、mesh/mesh
 *  导出:   XfElem_AskInfo
 *  不变量: kElemInfo 恒为 24 项、索引与 XfElemType 一一对应；表内容**发布后
 *          即 ABI** ⇒ 一字不改、顺序不改、注释不改；失败时**不写出参**
 *  线程:   immutable（静态只读表，无可变全局）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  单元族静态表与 `XfElem_AskInfo` 真实实现初版
 *                      （原置于 src/Mesh/Data/Stub.cpp，接口先行批次 B2）
 *      2026-10-23  rev2  迁入镜像路径 src/Mesh/Mesh/ElemInfo.cpp（23 族表
 *                      逐字迁移、头部散文保全）；同批删除 src/Mesh/Data/
 *      2026-10-25  rev3  **逐族对账 + 新增 `XF_ELEM_BEAM2`**（裁定 254 ⑥ ·
 *                      负责人裁定 **264**）：`TRI2` 的 `nodeNums` 3 → **2**
 *                      （以契约面尾注为准）；新增第 **24** 行 `BEAM2`
 *                      （`dim` = **1**）；★ **`dim` 字段口径由「嵌入维数」
 *                      改判为「族的几何维数（0/1/2/3）」**（契约面尾注释同窗
 *                      改写 ⇒ ABI 重基线）⇒ ⇒ **既有各族取值一个不变**；
 *                      `sizeof(XfElemInfo)` 由 `static_assert` 钉死。
 *============================================================================*/
#include "XF/Mesh/Mesh.h"
#include "XF/Core/Diag.h"

namespace {

/// ★ **逐族对账明细**（rev3 · 原子批前置项 · 裁定 254 ⑥ ①）
///   判据 =「**契约面直读 > 代码实测**；代码与契约面不符时**以契约为准**」
///   （契约面 = 冻结头 `Mesh.h` 的**尾随注释**）：
///   ① **每单元节点数**：唯一冲突 = `XF_ELEM_TRI2`（本表原为 3 · 契约面尾注
///      「二节点三角形」= 2）⇒ **以契约为准 ⇒ 已改为 2**；`XF_ELEM_POINT` 的尾注
///      **无节点数** ⇒ 由「点」语义**推导 = 1** ⇒ 与本表**一致**；其余 **22 族逐项
///      一致**。
///   ② **`dim`**（**口径由负责人裁定 264 定为「族的几何维数」**）：契约面原注释写
///      「嵌入维数（1/2/3）」，而本表给出的是**元素自身的几何维数** ⇒ 两个读法
///      **互斥** ⇒ **裁定取「族的几何维数」**，依据 = ① 雅可比单位恒为 `m^dim`
///      （`Mesh.h` 的 `XfElemPoint.jacobian`）⇒ 壳/面族必须是 **2**、杆/梁族必须
///      是 **1**；② 正本 `05 篇` 对本字段的功能定义是「**决定积分维数与雅可比
///      维数**」⇒ 与「嵌入」读法**互斥** ⇒ ⇒ 取值域放宽为 **0/1/2/3**
///      （点 = 0）⇒ **契约面尾注释随之改写**（本批同窗 ⇒ ABI 重基线）⇒
///      ⇒ ★ **既有各族 `dim` 取值一个不变**（本表原值即几何维数）；
///      `XF_ELEM_POINT` 仍为 **0**（点族无空间维数）。
///   ③ **新增行**：`XF_ELEM_BEAM2 = 23`（节点数 **2** · `dim` **1**（梁的几何是
///      线 ⇒ 与 `LINE` 同维）· 非体单元 · 一次单元 · 2 个求积点 · 稳定名
///      `"BEAM2"`）。
///   ④ **负责人裁定（264）的另两条**：★ `BEAM2` 的 `gpNums` 由 **2 → 1**
///      （2 节点线性单元 ⇒ **1 点高斯精确**；正本 `LINE` 行 = 1 ⇒ 此前照抄的
///      实现表 `LINE` 占位值 **2** 不予采纳）⇒ ★ `SHELL8` 的 `gpNums` **撤回**
///      本批的 4 → 8（**无裁定依据** ⇒ 未经登记的值变更不得留存）⇒ 回到 **4**
///      ⇒ ⚠ 本表 `gpNums` 列与正本 `06 篇 §2.2` 仍有 **9 处**漂移（含 `SHELL8`
///      正本 9 vs 实现 4）⇒ **不在本批改**（改实现 = ABI 变更 + 改积分点数 ⇒
///      须专门批次 + 重基线 + 回归）⇒ 登记为队列项 `ELEM-GPNUMS-RECONCILE`。
///   ⑤ ✅ **口径歧义已闭合**（负责人裁定 **264**）：`dim` = **族的几何维数**
///      ⇒ 契约面尾注释 / 本静态表 / 正本 `05 篇`·`06 篇` **三处同口径** ⇒
///      「嵌入维数」读法**作废**（提案 `elem_beam_contract_proposal.md` §2.2 的
///      「填 3」倾向**不予采纳**）⇒ ⇒ 「**仿射维数**」是**运行期、按单元算**的
///      另一概念（`MeshFamily.cpp`）⇒ **不可与本字段互替**。

/// 单元族静态表。索引与 XfElemType 一一对应，**发布后即 ABI**
const XfElemInfo kElemInfo[] = {
    /* XF_ELEM_POINT    */ {XF_ELEM_POINT, 1, 0, 0, 0, 0, 1, 1, "POINT"},
    /* XF_ELEM_LINE     */ {XF_ELEM_LINE, 2, 1, 0, 0, 0, 1, 2, "LINE"},
    /* XF_ELEM_TRI2     */ {XF_ELEM_TRI2, 2, 2, 0, 0, 0, 1, 1, "TRI2"},
    /* XF_ELEM_TRI3     */ {XF_ELEM_TRI3, 3, 2, 0, 0, 0, 1, 1, "TRI3"},
    /* XF_ELEM_QUAD4    */ {XF_ELEM_QUAD4, 4, 2, 0, 0, 0, 1, 4, "QUAD4"},
    /* XF_ELEM_QUAD8    */ {XF_ELEM_QUAD8, 8, 2, 0, 0, 0, 2, 4, "QUAD8"},
    /* XF_ELEM_TET4     */ {XF_ELEM_TET4, 4, 3, 1, 0, 0, 1, 1, "TET4"},
    /* XF_ELEM_TET10    */ {XF_ELEM_TET10, 10, 3, 1, 0, 0, 2, 4, "TET10"},
    /* XF_ELEM_HEX8     */ {XF_ELEM_HEX8, 8, 3, 1, 0, 0, 1, 8, "HEX8"},
    /* XF_ELEM_HEX20    */ {XF_ELEM_HEX20, 20, 3, 1, 0, 0, 2, 8, "HEX20"},
    /* XF_ELEM_PENTA6   */ {XF_ELEM_PENTA6, 6, 3, 1, 0, 0, 1, 5, "PENTA6"},
    /* XF_ELEM_PENTA15  */ {XF_ELEM_PENTA15, 15, 3, 1, 0, 0, 2, 5, "PENTA15"},
    /* XF_ELEM_PYRAM5   */ {XF_ELEM_PYRAM5, 5, 3, 1, 0, 0, 1, 5, "PYRAM5"},
    /* XF_ELEM_WEDGE6   */ {XF_ELEM_WEDGE6, 6, 3, 1, 0, 0, 1, 6, "WEDGE6"},
    /* XF_ELEM_WEDGE15  */ {XF_ELEM_WEDGE15, 15, 3, 1, 0, 0, 2, 6, "WEDGE15"},
    /* XF_ELEM_SHELL3   */ {XF_ELEM_SHELL3, 3, 2, 0, 0, 1, 1, 1, "SHELL3"},
    /* XF_ELEM_SHELL4   */ {XF_ELEM_SHELL4, 4, 2, 0, 0, 1, 1, 4, "SHELL4"},
    /* XF_ELEM_SHELL6   */ {XF_ELEM_SHELL6, 6, 2, 0, 0, 1, 2, 4, "SHELL6"},
    /* XF_ELEM_SHELL8   */ {XF_ELEM_SHELL8, 8, 2, 0, 0, 1, 2, 4, "SHELL8"},
    /* XF_ELEM_VOICE8   */ {XF_ELEM_VOICE8, 8, 3, 1, 0, 0, 1, 8, "VOICE8"},
    /* XF_ELEM_LAYER4   */ {XF_ELEM_LAYER4, 4, 2, 0, 1, 1, 1, 4, "LAYER4"},
    /* XF_ELEM_PENTA6L  */ {XF_ELEM_PENTA6L, 6, 3, 1, 1, 0, 1, 6, "PENTA6L"},
    /* XF_ELEM_HEX8L    */ {XF_ELEM_HEX8L, 8, 3, 1, 1, 0, 1, 8, "HEX8L"},
    /* XF_ELEM_BEAM2    */ {XF_ELEM_BEAM2, 2, 1, 0, 0, 0, 1, 1, "BEAM2"}
};

constexpr int32_t kElemInfoCount =
    static_cast<int32_t>(sizeof(kElemInfo) / sizeof(kElemInfo[0]));

/// `sizeof(XfElemInfo)` 的**实测回填**（裁定 254 ⑥ ④：头注自述「40 字节」原为
/// **非实测**）⇒ 由编译期断言把「40 字节」钉死 ⇒ 头注不再是一句无凭的散文。
/// ⚠ 若结构体布局变化（增字段 / 改类型 / 改对齐）⇒ 本断言**编译期**炸 ⇒
///   ⇒ 公共头的散文与实际布局**不可能**再脱节。
static_assert(sizeof(XfElemInfo) == 40,
              "sizeof(XfElemInfo) 必须 == 40（公共头 Mesh.h 的头注以此为准）");
static_assert(static_cast<int32_t>(XF_ELEM_BEAM2) + 1 == kElemInfoCount,
              "静态表长度必须覆盖 XfElemType 的全部取值域（24 族）");

}  // namespace

extern "C" {

XfStatus XfElem_AskInfo(XfElemType type, XfElemInfo* info)
{
    if (info == nullptr) {
        return XF_BAD_PARAM;
    }
    const int32_t idx = static_cast<int32_t>(type);
    if (idx < 0 || idx >= kElemInfoCount) {
        return XF_BAD_PARAM;
    }
    *info = kElemInfo[idx];
    return XF_OK;
}

}  // extern "C"
