/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Field/DofReorder/DofReorder.cpp
 *  模块:   field（L4） / dofreorder（自由度重排与子集 · 真实实现）
 *  职责:   实现 `Field/DofReorder.h` 的**前 4 个入口**：`XfDofPerm_Build`
 *          `XfDofPerm_Verify` `XfDofPerm_Map` `XfDofPerm_RemapList`
 *          （队列项 `S2-FIELD-DOFREORDER-A` **批次 1/2**）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 * 说明:
 *      **本文件只做「索引层」，不做任何排序决策**：顺序由 L2 的 ordering 结果
 *      （AMD/COLAMD/ND/RCM）给出，本层只把它变成索引结构并提供逆 ⇒ 排序质量
 *      的判据在 L2（`04 篇 §5`），本层无权改写（`Field/DofReorder.h` 文件头）。
 *
 *      **双射用 O(n) 计数验证，不排序**（契约明写「置位后查重是 O(n)，排序验证是
 *      O(n log n) 且要额外缓冲区」）：把逆表**当计数表**用——先全置 −1，再
 *      `inv[v] = i`——**一遍扫完同时得到两样东西**：① 重复号 / 漏号 / 越界号的判据；
 *      ② 真正的逆置换 ⇒ **验与建是同一趟**，不存在「验完还得再扫一遍建逆」的第二份
 *      真相。⚠ 与 `Linalg/Ordering/Ordering.cpp` 的双射校验**同款判据**（那里返
 *      `XF_LINALG_ORDER_REJECT`，本层返 `XF_FIELD_PERM_NOT_BIJECTIVE`）：**越界号与
 *      重复号同判**——越界号必然伴随漏号，故它属「非双射」而非「参数非法」。
 *
 *      **输入数组私拷贝到 Arena**（照 `Linalg/Sparse/Csr.cpp` 与
 *      `Mesh/Mesh/MeshCore.cpp` 的同款纪律）：调用方给的多半是栈上临时量，返回后即
 *      失效 ⇒ 表若保留它的指针，就会得到「跑一次对、跑两次崩」的热路径缺陷。故
 *      `perm` 与 `permInv` **都在调用方的 Arena 上**，表本体（`XfDofPerm`）也在其上
 *      ⇒ 调用方只管销毁 Arena；表的 `perm` 成员因此是**只读视图**（零拷贝消费）。
 *
 *      **`verified` 只能由 `XfDofPerm_Verify` 置位**：`Build` 的计数校验验的是
 *      **输入 `perm` 是双射**，`Verify` 的回读比对验的是**写出的 `permInv` 真的与
 *      它互逆**——二者查的是不同的错误 ⇒ 保留两道独立的证据。故 `Build` 成功返回时
 *      `verified` 恒为 0；`Map`/`RemapList` 在 `verified != 1` 时一律拒。
 *
 *      **失败即「无此结果」**：除 `XF_OVERFLOW`（本文件不涉及）外，一切失败
 *      **不写计数 / 缓冲出参** ⇒ `*out` 在失败时保持调用方原值。
 *
 *      **双版本门**（照 `Elem/ElemKernel/ElemKernelCore.cpp` 的同款实现）：消费表的
 *      三个入口都先查 `structSize == sizeof(XfDofPerm)` 与 `version == 本层契约版本`，
 *      不符即 `XF_BAD_PARAM` ⇒ 杜绝「调用方以为内核懂新布局、内核其实不认」的错配。
 *------------------------------------------------------------------------------
 *  依赖:   field/dofreorder、core/mem
 *  导出:   XfDofPerm_Build、XfDofPerm_Verify、XfDofPerm_Map、XfDofPerm_RemapList
 *  不变量: perm 与 permInv 互为逆映射（逐位可验证）；`verified` 未经
 *          `XfDofPerm_Verify` 置位恒为 0；失败时出参保持原值
 *  线程:   immutable（建好后只读，可并发共享）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-24  rev1  初版（`S2-FIELD-DOFREORDER-A` 批次 1/2：前 4 个入口
 *                        真实实现；同头的其余 3 个入口 `XfDofMap_RemapAsk`
 *                        `XfDofPerm_Remap` `XfDofSubset_Remap` 属批次 2/2，
 *                        **本文件不碰**）
 *============================================================================*/
#include "XF/Field/DofReorder.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {

/// `XfDofPerm` 的契约版本（与 `structSize` 构成双版本门）。
/// ⚠ 公共头未给出版本号常量 ⇒ 本层取 1（首个落地版本）；日后给该结构**加字段**
///   时必须递增此值（公共头 `version` 字段注释即此意）。
constexpr int32_t kDofPermVersion = 1;

/// Arena 的类型化分配薄壳（`XfArena_Alloc` 是 `void**` 形参，C++ 下不接受
/// `int64_t**` 的隐式转换）。
/// ⚠ 与 `Linalg/Ordering/Ordering.cpp` 的 `ArenaCallocT` **同款**：这是**唯一**
///   做 `void* → T*` 转换的地方（避免 `reinterpret_cast` 散落各处）。
template <typename T>
XfStatus ArenaAllocT(XfArena* arena, size_t count, T** out)
{
    void* p = nullptr;
    const XfStatus st = XfArena_Alloc(arena, count * sizeof(T), &p);
    if (st == XF_OK) {
        *out = static_cast<T*>(p);
    }
    return st;
}

}  // namespace

extern "C" {

XfStatus XfDofPerm_Build(XfArena* arena, const int64_t* perm, int64_t dofNums, XfDofPerm** out)
{
    if (arena == nullptr || perm == nullptr || out == nullptr) {
        return XF_BAD_PARAM;   // 参数非法：不写出参（`*out` 保持调用方原值）
    }
    if (dofNums < 1) {
        return XF_BAD_PARAM;   // 契约：自由度总数 ≥ 1
    }
    // ⚠ 规模溢出防护：`dofNums * 8` 若回绕 ⇒ 分配出小缓冲 ⇒ 后面越界写。
    if (static_cast<uint64_t>(dofNums) > (SIZE_MAX / sizeof(int64_t))) {
        return XF_OOM;         // 规模不可满足（不是伪成功）
    }
    const int64_t n = dofNums;
    const size_t cnt = static_cast<size_t>(n);
    const size_t bytes = cnt * sizeof(int64_t);

    // ── 1. 私拷贝输入（旧号 → 新号）到 Arena ─────────────────────────────
    int64_t* permCopy = nullptr;
    XfStatus st = ArenaAllocT<int64_t>(arena, cnt, &permCopy);
    if (st != XF_OK) {
        return st;             // XF_OOM：Arena 容量不足
    }
    std::memcpy(permCopy, perm, bytes);

    // ── 2. 逆表（兼计数表）：先全置 −1，再一遍扫完「验双射 + 建逆」 ──────
    int64_t* permInv = nullptr;
    st = ArenaAllocT<int64_t>(arena, cnt, &permInv);
    if (st != XF_OK) {
        return st;             // XF_OOM：Arena 容量不足
    }
    for (size_t i = 0; i < cnt; ++i) {
        permInv[i] = -1;
    }
    for (size_t i = 0; i < cnt; ++i) {
        const int64_t v = permCopy[i];
        if (v < 0 || v >= n) {
            return XF_FIELD_PERM_NOT_BIJECTIVE;   // 越界号 ⇒ 必有漏号
        }
        if (permInv[static_cast<size_t>(v)] != -1) {
            return XF_FIELD_PERM_NOT_BIJECTIVE;   // 重复号 ⇒ 必有漏号
        }
        permInv[static_cast<size_t>(v)] = static_cast<int64_t>(i);
    }
    // ⚠ 走到这里 ⇒ n 个号互不相同且都落在 [0,n) ⇒ 它们恰好铺满 [0,n)
    //   ⇒ `permInv` 已是**真逆置换**（不需要第二趟）。
    //
    // ⚠ **失败码的边界判据（负责人裁定 · C2）**：**查询参数越界 ⇒
    //   `XF_BAD_PARAM`**（`XfDofPerm_Map` 的 `oldDof`、`XfDofPerm_RemapList`
    //   的 `idx` 元素 —— 那是**调用方给的查询参数**）；**候选置换内容非双射 ⇒
    //   `XF_FIELD_PERM_NOT_BIJECTIVE`**（本入口的输入数组：重复号 / 漏号 /
    //   越界号）——**越界号必然伴随漏号** ⇒ 归「非双射」，不归「参数非法」。
    //   依据：`Linalg/Ordering/Ordering.cpp` 的同款判据（那里返
    //   `XF_LINALG_ORDER_REJECT`）⇒ **端到端语义一致**（本入口的输入正是
    //   L2 ordering 的输出）。

    // ── 3. 置换表本体（也在 Arena 上 ⇒ 随 Arena 整体释放）────────────────
    XfDofPerm* table = nullptr;
    st = ArenaAllocT<XfDofPerm>(arena, 1, &table);
    if (st != XF_OK) {
        return st;             // XF_OOM：Arena 容量不足
    }
    table->structSize = static_cast<int32_t>(sizeof(XfDofPerm));
    table->version    = kDofPermVersion;
    table->dofNums    = n;
    table->blockNums  = 1;     // 非块级置换（块序由 L2 的 COLAMD 给出）
    table->verified   = 0;     // 须经 `XfDofPerm_Verify` 回读比对后才置 1
    table->_pad0      = 0;
    table->perm       = permCopy;
    table->permInv    = permInv;

    *out = table;             // 出参：仅在成功路径写（失败时保持原值）
    return XF_OK;
}

XfStatus XfDofPerm_Verify(XfDofPerm* perm)
{
    if (perm == nullptr || perm->perm == nullptr || perm->permInv == nullptr) {
        return XF_BAD_PARAM;   // 表本身非法：不写出参
    }
    // ⚠ **双版本门的副作用（负责人裁定 · C9 采纳）**：**手工搭的表若不填
    //   `structSize` / `version` ⇒ 本入口返 `XF_BAD_PARAM`**（**不是**
    //   `XF_FIELD_PERM_VERIFY_FAILED`）⇒ 自建表的调用方必须按「双版本门」
    //   填这两个字段（`XfDofPerm_Build` 建的表自动满足）。
    //   依据：冻结头「`version`（与 `structSize` 构成**双版本门**）」＋
    //   `Elem/ElemKernel/ElemKernelCore.cpp` 的同款实现。
    if (perm->structSize != static_cast<int32_t>(sizeof(XfDofPerm))) {
        return XF_BAD_PARAM;   // 双版本门之一：ABI 首字段
    }
    if (perm->version != kDofPermVersion) {
        return XF_BAD_PARAM;   // 双版本门之二：契约版本
    }
    if (perm->dofNums < 1) {
        return XF_BAD_PARAM;   // 契约：自由度总数 ≥ 1
    }
    const int64_t n = perm->dofNums;

    // ── 两个方向都要查（公共头明写）──────────────────────────────────────
    // ⚠ 公共头的理由是「只查一个方向会漏掉『逆表自身有重复』的情形」⇒ 本实现
    //   两个方向都查；⚠ 但**数学上第二方向对等长表是冗余的**（推导见下）⇒
    //   契约要求保留，实现保留，但**不为它编造第二条证据**。
    // ⚠ **每次解引用前先判越界**：否则坏表会把本入口变成越界读（段错误）。
    for (int64_t i = 0; i < n; ++i) {
        const size_t k = static_cast<size_t>(i);

        const int64_t v = perm->perm[k];            // 旧号 → 新号
        if (v < 0 || v >= n) {
            perm->verified = 0;                     // 坏表 ⇒ 不留「已校验」标记
            return XF_FIELD_PERM_VERIFY_FAILED;
        }
        if (perm->permInv[static_cast<size_t>(v)] != i) {
            perm->verified = 0;
            return XF_FIELD_PERM_VERIFY_FAILED;
        }

        const int64_t u = perm->permInv[k];         // 新号 → 旧号
        if (u < 0 || u >= n) {
            perm->verified = 0;
            return XF_FIELD_PERM_VERIFY_FAILED;
        }
        // ⚠ **第二方向是「防御冗余」**：契约明写两个方向都要查，故保留。
        //   但**数学上它对等长表是冗余的**——第一方向成立 ⇒ `perm` 的 n 个值
        //   互异且都在 [0,n) ⇒ `perm` 是满射 ⇒ `permInv` 的每个位置都被
        //   第一方向钉死 ⇒ 「`perm[permInv[i]] == i`」自动成立。
        //   ⇒ 它真正能抓的是**两次读之间的表损坏**（撕裂读）⇒ 单元测试**无法**
        //   用等长表把它单独打红（如实登记，见 `notes.md` 的阳性对照一节）。
        if (perm->perm[static_cast<size_t>(u)] != i) {
            perm->verified = 0;
            return XF_FIELD_PERM_VERIFY_FAILED;
        }
    }

    perm->verified = 1;        // 回读逐位比对通过 ⇒ 置位（唯一置位点）
    return XF_OK;
}

XfStatus XfDofPerm_Map(const XfDofPerm* perm, int64_t oldDof, int64_t* newDof)
{
    if (perm == nullptr || newDof == nullptr) {
        return XF_BAD_PARAM;   // 参数非法：不写出参
    }
    if (perm->perm == nullptr) {
        return XF_BAD_PARAM;   // 表本身非法：不写出参
    }
    if (perm->structSize != static_cast<int32_t>(sizeof(XfDofPerm))) {
        return XF_BAD_PARAM;   // 双版本门之一：ABI 首字段
    }
    if (perm->version != kDofPermVersion) {
        return XF_BAD_PARAM;   // 双版本门之二：契约版本
    }
    // ⚠ **先查 `verified`**：未校验的表其内容整体不可信 ⇒ 给出更具体的诊断码
    //   （`XF_FIELD_PERM_VERIFY_FAILED`），而不是把「表没校验」说成「号越界」。
    if (perm->verified != 1) {
        return XF_FIELD_PERM_VERIFY_FAILED;
    }
    if (oldDof < 0 || oldDof >= perm->dofNums) {
        return XF_BAD_PARAM;   // 越界：不写出参（`newDof` 保持调用方原值）
    }
    *newDof = perm->perm[static_cast<size_t>(oldDof)];
    return XF_OK;
}

XfStatus XfDofPerm_RemapList(const XfDofPerm* perm, const int64_t* idx, int64_t n, int64_t* out)
{
    if (perm == nullptr || idx == nullptr || out == nullptr) {
        return XF_BAD_PARAM;   // 参数非法：不写出参
    }
    if (n < 1) {
        return XF_BAD_PARAM;   // 契约：元素个数 ≥ 1
    }
    if (perm->perm == nullptr) {
        return XF_BAD_PARAM;   // 表本身非法：不写出参
    }
    if (perm->structSize != static_cast<int32_t>(sizeof(XfDofPerm))) {
        return XF_BAD_PARAM;   // 双版本门之一：ABI 首字段
    }
    if (perm->version != kDofPermVersion) {
        return XF_BAD_PARAM;   // 双版本门之二：契约版本
    }
    if (perm->verified != 1) {
        return XF_FIELD_PERM_VERIFY_FAILED;   // 未校验的表不可依赖
    }

    // ── 两趟：先全量验号，再全量写 ───────────────────────────────────────
    // ⚠ **必须两趟**：一趟写到底的话，第 3 个号越界时前 2 个元素已被改写 ⇒
    //   调用方拿到「半新半旧」的数组（失败即「无此结果」的通则被破坏）。
    for (int64_t i = 0; i < n; ++i) {
        const int64_t v = idx[static_cast<size_t>(i)];
        if (v < 0 || v >= perm->dofNums) {
            return XF_BAD_PARAM;   // 越界号：`out` 一个元素都不写
        }
    }
    for (int64_t i = 0; i < n; ++i) {
        const int64_t v = idx[static_cast<size_t>(i)];
        out[static_cast<size_t>(i)] = perm->perm[static_cast<size_t>(v)];
    }
    return XF_OK;
}

}  // extern "C"
