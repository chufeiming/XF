/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   src/Solver/LayerCtx/LayerCtx.cpp
 *  模块:   solver（L8 求解） / layerctx（层内上下文实现）
 *  职责:   实现 LayerCtx.h 的两个入口：层内上下文初始化、按分析的借用入口
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **零分配**：层内上下文是定长内嵌的，初始化只写既有内存 ⇒ 借用与诊断
 *      路径零分配、零失败模式（除参数非法与惰性创建失败外没有别的失败）。
 *
 *      **过渡形态的绑定表**：`XfAnalysis` 层目前仍是桩（`XfAnalysis_Create`
 *      恒返 XF_NOT_IMPLEMENTED）⇒ **分析对象不存在**，无处安放层内上下文。
 *      ⇒ 本文件用一张**固定容量、零分配**的绑定表把「分析句柄 ↔ 层内上下文」
 *      关联起来，作为裁定 60 第 5.5 步（ctx 公共面落地）的过渡承载。
 *
 *      **本文件唯一的模块级可变状态就是这张表**（函数内 static，不落文件作用域）。
 *      ⚠ **迁移动作（随 Analysis 层落地一并做）**：分析对象落地后，层内上下文
 *      改为**分析对象的成员**，绑定表整体删除，本入口改为向分析对象索取 ⇒
 *      「随 `XfAnalysis_Destroy` 连带释放」随之自然成立。
 *      ⚠ 表**没有回收路径**（分析销毁尚不可用）⇒ 表满时**明确失败**（XF_OOM），
 *      绝不静默复用既有槽位（复用会让两个分析共用一个 ctx ⇒ 故障槽串台）。
 *
 *      **首字段约定是硬约定**：故障槽位于偏移 0 ⇒ 九族入口把 `void* ctx` 直接
 *      交给 `XfSolver_ReportVerdict` 时，写的正是本上下文的故障槽。
 *
 *      **借用入口的并发**：仓内无互斥原语（`Core/Thread.h` 明写「内核不代管宿主
 *      的线程策略」）⇒ 本文件用一把**私有**自旋锁把「认领槽位 + 初始化」圈成
 *      临界区（借用是**装配期**动作，不在热路径上）；ctx 本身的使用仍是
 *      ctx-confined（一个 ctx 一个线程）。
 *------------------------------------------------------------------------------
 *  依赖:   solver/layerctx（include/XF/Solver/LayerCtx.h）、core/handle
 *  导出:   XfSolverCtx_Init、XfSolver_AskCtx
 *  不变量: 故障槽恒在偏移 0；同一分析句柄恒映射到同一上下文；绑定表零分配
 *  线程:   ctx-confined（同一 ctx 不并发写）；借用入口内部串行化（私有自旋锁）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev1  初版（D-10 裁定 60 承载实现）
 *============================================================================*/
#include "XF/Solver/LayerCtx.h"

#include "XF/Core/Handle.h"

#include <atomic>

namespace {

/// 绑定槽：一个分析句柄 ↔ 它的层内上下文
struct Binding {
    XfHandle    owner;   ///< 分析句柄（XF_HANDLE_NULL = 空槽）
    XfSolverCtx ctx;     ///< 该分析专属的层内上下文（**首字段即故障槽**）
};

/// 绑定表容量（**过渡形态**：Analysis 层落地后本表整体迁入分析对象）
/// ⚠ 宿主在同一进程内借用的分析数**超过**它 ⇒ XF_OOM（FATAL）⇒ 须重建分析。
///   这是过渡形态的**已知上限**，不是设计意图：Analysis 层落地后本表消失。
constexpr int32_t kBindingCap = 32;

/// 取绑定表（**函数内 static**：不落文件作用域；零初始化 ⇒ 全为空槽）
Binding* Bindings()
{
    static Binding table[kBindingCap];
    return table;
}

/// 借用入口的临界区锁（**私有自旋锁**：仓内无互斥原语，见 `Core/Thread.h`）
std::atomic_flag& BindLock()
{
    static std::atomic_flag lock;   // C++20：默认构造即为**清**状态
    return lock;
}

/// 临界区守卫（**无竞争时零额外开销**：只做一次 test_and_set）
class BindGuard
{
public:
    BindGuard()
    {
        while (BindLock().test_and_set(std::memory_order_acquire)) {
            // 自旋：临界区只有「认领槽位 + 初始化」几条指令
        }
    }
    ~BindGuard() { BindLock().clear(std::memory_order_release); }
    BindGuard(const BindGuard&) = delete;
    BindGuard& operator=(const BindGuard&) = delete;
};

}  // namespace

extern "C" {

XfStatus XfSolverCtx_Init(XfSolverCtx* ctx)
{
    if (ctx == nullptr) {
        return XF_BAD_PARAM;
    }
    ctx->structSize = static_cast<int32_t>(sizeof(XfSolverCtx));
    ctx->familyState = nullptr;            // 尚未启用任何族 ⇒ 族状态表未建
    return XfFaultCtx_Init(&ctx->fault);   // **首字段**：故障槽
}

XfStatus XfSolver_AskCtx(XfAnalysis* ana, XfSolverCtx** ctx)
{
    if (ana == nullptr || ctx == nullptr) {
        return XF_BAD_PARAM;               // 参数非法 ⇒ **不写出参**
    }
    const XfHandle owner = *ana;
    if (XF_HANDLE_VALID(owner) != XF_OK) {
        return XF_BAD_PARAM;               // 句柄形态非法（空句柄 / 域 0 / 槽 0）
    }

    BindGuard guard;                      // 临界区：认领 + 初始化
    Binding* const table = Bindings();
    Binding* slot = nullptr;
    Binding* freeSlot = nullptr;
    for (int32_t i = 0; i < kBindingCap; ++i) {
        if (table[i].owner == owner) {
            slot = &table[i];
            break;
        }
        if (table[i].owner == XF_HANDLE_NULL && freeSlot == nullptr) {
            freeSlot = &table[i];
        }
    }
    if (slot == nullptr) {
        if (freeSlot == nullptr) {
            return XF_OOM;                 // 绑定表已满 ⇒ 明确失败（不静默复用）
        }
        slot = freeSlot;
        const XfStatus st = XfSolverCtx_Init(&slot->ctx);
        if (st != XF_OK) {
            slot->owner = XF_HANDLE_NULL;  // 初始化失败 ⇒ 槽位退回空槽
            return st;
        }
        slot->owner = owner;               // **认领在初始化之后发布**
    }
    *ctx = &slot->ctx;                    // 借出**借用视图**（不转移所有权）
    return XF_OK;
}

}  // extern "C"
