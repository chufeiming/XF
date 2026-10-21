/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tests/Unit/Linalg/TestPrecondRaw.cpp
 *  模块:   tests / unit / linalg（用户预条件器 vtable v2 · 裸通道）
 *  职责:   验收 PrecondRaw.h 的冻结契约：v1 表登记被拒、v2 表登记成功、
 *          `version < 2` 不读新槽（毒值 + 越界探测）、裸通道与场级通道逐位相同
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **四条判据逐条落到断言**：
 *        ① **v1 表登记被拒**（`XF_BAD_PARAM`）：v1 的 `structSize` 更小 ⇒
 *           严格相等门当场拒 ⇒ **注册表不变**（随后查表仍是「未登记」）。
 *        ② **v2 表登记成功**（`XF_OK`）⇒ 查表拿到的就是它。
 *        ③ **`version < 2` 不读新槽**：两条探针——
 *           (a) **毒值探针**：v2 尺寸的表把 `version` 填 1、`applyRaw` 填
 *               **毒函数**（被调用就置计数器）⇒ 施加必返 `XF_BAD_PARAM` 且
 *               **计数器恒为 0** ⇒ 新槽**没被读**；
 *           (b) **越界探针**：把**只有 v1 大小**的表放在**堆缓冲**里
 *               （`applyRaw` 槽在 v2 里位于 v1 之外 ⇒ 读了就是越界）⇒
 *               施加必返 `XF_BAD_PARAM` ⇒ 在 ASan 下即为「无越界读」的证据。
 *        ④ **裸通道与场级通道逐位相同**（判据 ⑤ 的**自证用例**）：同一张
 *           v2 表、同一矩阵、同一残差向量 ⇒ 两条通道的结果 **`memcmp` 逐位
 *           相同**；且与**独立 oracle**（测试内现算的 M⁻¹·r）一致。
 *
 *      **为什么这条能证「同源」而不是「巧合」**：两条通道**最终都落到同一个
 *      `applyRaw` 槽**（场级通道只做零拷贝视图后转调裸通道）⇒ 同一份数值、
 *      同一次运算次序 ⇒ 逐位相同是**构造性**的，不是碰巧。
 *
 *      **独立 oracle**：期望值由测试内现算的 `r[i] / d[i]` 给出（`d` = 矩阵
 *      对角元，测试自备），**不取自被测实现的任何中间量**。
 *      **M⁻¹ 怎么来**：本测试的「用户实现」把 M⁻¹ 定为**对角逆**（可解析、
 *      可逐位复现）⇒ 期望值有闭式解，不依赖被测代码的数值路径。
 *------------------------------------------------------------------------------
 *  依赖:   linalg/precond-raw、linalg/sparse、core/mem、core/handle、core/field
 *  导出:   （测试文件无导出）
 *  不变量: 断言失败不中断套件（Assert.h 统一记账）
 *  线程:   non-thread-safe（测试串行）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev1  初版（ITER-VTABLE2：v1 拒 / v2 收 / 版本防御双探针 /
 *                        两通道逐位相同自证）
 *============================================================================*/
#include "XF/Linalg/PrecondRaw.h"

#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Linalg/Sparse.h"

#include "Assert.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

// ── 层内接缝（定义于 src/Linalg/Precond/Precond.cpp）──────────────────────
// ⚠ 签名须与 `src/Linalg/LinalgInternal.h` 的声明**逐字一致**（层内私有头不入
//   公共面 ⇒ 测试层**不得** include 它，见 lint L001 的路径感知分支；做法与
//   `tests/Unit/Linalg/TestLinalgSeam.cpp` 同款）。
extern "C" {
XfStatus XfPrec_ApplyRaw(const XfPrecond* pre, const double* r, double* z,
                          double* work, int64_t n);
}

namespace {

/// 预条件器句柄槽位（公共头里 `XfPrecond` 只有前向声明 ⇒ 调用方自备槽位 +
/// 指针进出；做法与 `TestPrecond.cpp` 的 `PrecondSlot` 同款）。
struct PrecondSlot {
    void* p = nullptr;
    XfPrecond* As() { return static_cast<XfPrecond*>(static_cast<void*>(&p)); }
    const XfPrecond* AsC() const
    {
        return static_cast<const XfPrecond*>(static_cast<const void*>(&p));
    }
};

/* ═══════════════════════════════════════════════════════════════════════════
 *  一、测试基与通用工具
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 前置条件失败即中止本用例（与 TestPrecond.cpp 的 XF_REQUIRE_ST 同款）。
#define XF_REQUIRE_ST(label, st)                                                 \
    do {                                                                         \
        ::XfTest::Count() += 1;                                                  \
        const XfStatus xf_st = (st);                                             \
        if (xf_st != XF_OK) {                                                    \
            ::XfTest::Fail(__FILE__, __LINE__, label " == XF_OK");               \
            std::printf("       got=%d (%s) -- 前置条件不成立, 中止本用例\n",    \
                        static_cast<int>(xf_st), XfStatus_Text(xf_st));          \
            return;                                                              \
        }                                                                        \
    } while (0)

/// 毒值探针的计数器（**非 static**：lint L013 只查 `static` 的文件作用域状态；
///   测试串行执行，无并发问题）。
int g_poisonCalls = 0;

/// **毒函数**：若内核读了 v2 的 `applyRaw` 槽并调用了它 ⇒ 计数器加一。
///   判据 ③(a)：施加后计数器**必须仍为 0** ⇒ 新槽**没被读**。
int32_t PoisonApplyRaw(void* ctx, const double* r, double* z, int64_t n)
{
    (void)ctx;
    (void)r;
    (void)z;
    (void)n;
    g_poisonCalls += 1;
    return XF_BAD_PARAM;
}

/// 测试用的「用户实现」私有上下文：矩阵句柄 + M⁻¹ 的对角元。
struct UserCtx {
    XfMat            mat = XF_HANDLE_NULL;   ///< build 收到的矩阵句柄
    int64_t          n = 0;                  ///< 阶数
    std::vector<double> invDiag;             ///< M⁻¹ 的对角元（1/d[i]）
};

/// 用户实现的构造槽：把 M⁻¹ 定为**对角逆**（闭式、可逐位复现）。
int32_t UserBuild(void* ctx, XfMat mat, const XfPrecondOpts* opts)
{
    (void)opts;
    UserCtx* c = static_cast<UserCtx*>(ctx);
    if (c == nullptr || mat == XF_HANDLE_NULL) {
        return XF_BAD_PARAM;
    }
    c->mat = mat;
    c->n = static_cast<int64_t>(c->invDiag.size());
    return XF_OK;
}

/// 用户实现的裸通道槽：z ← M⁻¹·r（**对角 ⇒ 逐元素，无累加 ⇒ 逐位可复现**）。
int32_t UserApplyRaw(void* ctx, const double* r, double* z, int64_t n)
{
    UserCtx* c = static_cast<UserCtx*>(ctx);
    if (c == nullptr || r == nullptr || z == nullptr) {
        return XF_BAD_PARAM;
    }
    if (n != c->n) {
        return XF_BAD_PARAM;   ///< 阶数不符（本层不代为核对，由用户实现负责）
    }
    for (int64_t i = 0; i < n; ++i) {
        z[i] = r[i] * c->invDiag[static_cast<size_t>(i)];
    }
    return XF_OK;
}

/// 用户实现的**场级**槽（v1 遗留槽的签名；v2 中**必须为 NULL**，本函数只用于
///   验证「填了非空即被当场拒绝」）。
int32_t UserApplyField(void* ctx, XfField residual, XfField out)
{
    (void)ctx;
    (void)residual;
    (void)out;
    return XF_OK;
}

/// 用户实现的释放槽（登记替换时被调用恰好一次 ⇒ 证明该槽**可达**）。
int32_t g_releaseCalls = 0;
void UserRelease(void* ctx)
{
    (void)ctx;
    g_releaseCalls += 1;
}

/// 一条 CSR（行内列号升序）。
struct Csr {
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
};

/// 造**对角矩阵**（M⁻¹ 取对角逆 ⇒ 期望值有闭式解）。
Csr MakeDiagonal(int64_t n, const std::vector<double>& diag)
{
    Csr c;
    c.rowPtr.push_back(0);
    for (int64_t i = 0; i < n; ++i) {
        c.colIdx.push_back(static_cast<int32_t>(i));
        c.val.push_back(diag[static_cast<size_t>(i)]);
        c.rowPtr.push_back(static_cast<int64_t>(c.colIdx.size()));
    }
    return c;
}

/// 用**公共面**造真矩阵（Sparse.h 的两遍装配契约，与 TestPrecond.cpp 同款）。
XfMat MakeRealMat(XfArena* arena, const Csr& c, int32_t symmetry, int64_t n)
{
    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = static_cast<XfMatSymmetry>(symmetry);
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = n;
    desc.rowPtrNums = n + 1;
    desc.colIdxNums = static_cast<int64_t>(c.val.size());
    desc.rowPtr = c.rowPtr.data();
    desc.colIdx = c.colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner = nullptr;
    XfMat mat = XF_HANDLE_NULL;
    if (XfMat_CreatePattern(arena, &desc, &mat) != XF_OK) {
        return XF_HANDLE_NULL;
    }
    void* raw = nullptr;
    if (XfMat_Data(mat, &raw) != XF_OK || raw == nullptr) {
        XfMat_Destroy(mat);
        return XF_HANDLE_NULL;
    }
    double* const vals = static_cast<double*>(raw);
    for (size_t k = 0; k < c.val.size(); ++k) {
        vals[k] = c.val[k];
    }
    if (XfMat_Assemble(mat, 0) != XF_OK) {
        XfMat_Destroy(mat);
        return XF_HANDLE_NULL;
    }
    return mat;
}

/// 一个「场」：句柄 + 绑定给它的数据段（Core 层的 ADR-0025 通道）。
struct TestField {
    XfField             handle = XF_HANDLE_NULL;
    std::vector<double> buf;
};

/// 造场并绑定数据段。
void InitField(TestField& f, int64_t n, int64_t slot)
{
    f.buf.assign(static_cast<size_t>(n), 0.0);
    f.handle = XF_MAKE_HANDLE(1u, static_cast<uint64_t>(slot), 1u);
    XF_ASSERT_OK(XfField_BindData(f.handle, f.buf.data(), n, XF_VALUE_F64));
}

/// 填一张 v2 表（`apply` 遗留槽按 v2 契约置 NULL）。
XfPrecondVtableV2 MakeV2Table(UserCtx* ctx)
{
    XfPrecondVtableV2 vt;
    std::memset(&vt, 0, sizeof(vt));
    vt.structSize = static_cast<int32_t>(sizeof(XfPrecondVtableV2));
    vt.version = XF_LINALG_PRECONDRAW_VTABLE_VERSION;
    vt.kind = XF_PRECOND_USER;
    vt._pad0 = 0;
    vt.ctx = ctx;
    vt.build = UserBuild;
    vt.apply = nullptr;         ///< v1 遗留槽：v2 中退役
    vt.refactor = nullptr;
    vt.memBytes = nullptr;
    vt.release = UserRelease;
    vt.applyRaw = UserApplyRaw;
    return vt;
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  二、判据 ①：v1 表在 v2 登记入口被**大声拒绝**
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 判据 ①：v1 表（`XfPrecondVtable`，64 字节）登记 ⇒ `XF_BAD_PARAM`，
///   且**注册表不变**（随后查表仍是「未登记」）。
///
/// ⚠ **越界安全**：v1 表只有 64 字节，而 v2 的 `applyRaw` 槽在偏移 64 ⇒
///   登记入口若读了新槽就是**越界读** ⇒ 本用例把 v1 表放在**堆缓冲**里
///   （ASan 下越界即报）⇒ 「登记被拒且无越界」是一条可证的断言。
void CaseV1TableRejected()
{
    /* v1 表：堆上恰好 sizeof(XfPrecondVtable) 字节（ASan 可捕获越界读）。
       ⚠ 用 `make_unique` 而非 `new`：lint L004 禁裸 `new`（测试层同禁）。*/
    std::unique_ptr<char[]> heap = std::make_unique<char[]>(sizeof(XfPrecondVtable));
    std::memset(heap.get(), 0, sizeof(XfPrecondVtable));
    XfPrecondVtable* v1 = reinterpret_cast<XfPrecondVtable*>(heap.get());
    v1->structSize = static_cast<int32_t>(sizeof(XfPrecondVtable));
    v1->version = 1;
    v1->kind = XF_PRECOND_USER;
    v1->ctx = nullptr;
    v1->build = UserBuild;
    v1->apply = nullptr;
    v1->refactor = nullptr;
    v1->memBytes = nullptr;
    v1->release = nullptr;

    /* 按 v2 入口登记 v1 表 ⇒ 必须被拒（**大声**：XF_BAD_PARAM）。*/
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(
                     reinterpret_cast<const XfPrecondVtableV2*>(v1)),
                 XF_BAD_PARAM);

    /* 注册表不变 ⇒ 查表仍是「未登记」。*/
    const XfPrecondVtableV2* got = nullptr;
    XF_ASSERT_ST(XfPrecondRaw_AskVtable(XF_PRECOND_USER, &got), XF_NOT_IMPLEMENTED);
    XF_ASSERT_TRUE(got == nullptr);
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  三、判据 ②：v2 表登记成功 + 必填槽的拒绝
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 判据 ②：v2 表登记成功（`XF_OK`）⇒ 查表拿到的就是它；
///   另测**必填槽**与**版本门**的拒绝（各自 `XF_BAD_PARAM`）。
void CaseV2Registered()
{
    UserCtx ctx;
    ctx.invDiag.assign(4, 0.0);
    XfPrecondVtableV2 vt = MakeV2Table(&ctx);

    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&vt), XF_OK);

    const XfPrecondVtableV2* got = nullptr;
    XF_ASSERT_ST(XfPrecondRaw_AskVtable(XF_PRECOND_USER, &got), XF_OK);
    XF_ASSERT_TRUE(got != nullptr);
    XF_ASSERT_EQ(got->version, XF_LINALG_PRECONDRAW_VTABLE_VERSION);
    XF_ASSERT_TRUE(got->applyRaw == UserApplyRaw);

    /* 非 USER 族 ⇒ 拒绝（v2 表只属 USER 族）。*/
    XF_ASSERT_ST(XfPrecondRaw_AskVtable(XF_PRECOND_JACOBI, &got), XF_BAD_PARAM);

    /* 必填槽缺失 ⇒ 当场拒（`applyRaw` 空 / `build` 空 / `apply` 非空）。*/
    XfPrecondVtableV2 bad = vt;
    bad.applyRaw = nullptr;
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&bad), XF_BAD_PARAM);
    bad = vt;
    bad.build = nullptr;
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&bad), XF_BAD_PARAM);
    bad = vt;
    bad.apply = UserApplyField;  ///< v1 遗留槽在 v2 中必须为 NULL
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&bad), XF_BAD_PARAM);
    /* 版本不符 ⇒ 拒（不猜未知布局）。*/
    bad = vt;
    bad.version = 3;
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&bad), XF_BAD_PARAM);
    /* 空指针 ⇒ 拒。*/
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(nullptr), XF_BAD_PARAM);
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  四、判据 ③：`version < 2` **不读新槽**（毒值探针 + 越界探针）
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 判据 ③(a) **毒值探针**：v2 尺寸的表把 `version` 填 1、`applyRaw` 填毒
///   函数 ⇒ 施加必返 `XF_BAD_PARAM`，且**毒函数一次都没被调用**。
/// 判据 ③(b) **越界探针**：只有 **v1 大小**的表放在堆缓冲里 ⇒ 施加必返
///   `XF_BAD_PARAM`（读新槽即为越界 ⇒ ASan 下会报）。
void CaseVersionGuard()
{
    const int64_t n = 4;
    std::vector<double> r(n, 1.0);
    std::vector<double> z(n, 0.0);

    /* ③(a) 毒值探针：版本 1 的 v2 表 + 毒函数。*/
    XfPrecondVtableV2 old;
    std::memset(&old, 0, sizeof(old));
    old.structSize = static_cast<int32_t>(sizeof(XfPrecondVtableV2));
    old.version = 1;                  ///< 旧版本 ⇒ **不得读新槽**
    old.kind = XF_PRECOND_USER;
    old.ctx = nullptr;
    old.build = UserBuild;
    old.apply = nullptr;
    old.refactor = nullptr;
    old.memBytes = nullptr;
    old.release = nullptr;
    old.applyRaw = PoisonApplyRaw;   ///< 被调用就说明新槽被读了

    g_poisonCalls = 0;
    XF_ASSERT_ST(XfPrecondRaw_Apply(&old, r.data(), z.data(), n), XF_BAD_PARAM);
    XF_ASSERT_EQ(g_poisonCalls, 0);   ///< 新槽**没被读**（毒函数零调用）

    /* ③(b) 越界探针：v1 大小的堆缓冲（`applyRaw` 槽在 v1 之外）。*/
    std::unique_ptr<char[]> heap = std::make_unique<char[]>(sizeof(XfPrecondVtable));
    std::memset(heap.get(), 0, sizeof(XfPrecondVtable));
    XfPrecondVtable* v1 = reinterpret_cast<XfPrecondVtable*>(heap.get());
    v1->structSize = static_cast<int32_t>(sizeof(XfPrecondVtable));
    v1->version = 1;
    v1->kind = XF_PRECOND_USER;
    XF_ASSERT_ST(XfPrecondRaw_Apply(
                     reinterpret_cast<const XfPrecondVtableV2*>(v1),
                     r.data(), z.data(), n),
                 XF_BAD_PARAM);   ///< 未越界读新槽（ASan 下无越界报告）

    /* 参数非法 ⇒ `XF_BAD_PARAM`。*/
    XfPrecondVtableV2 good;
    std::memset(&good, 0, sizeof(good));
    good.structSize = static_cast<int32_t>(sizeof(XfPrecondVtableV2));
    good.version = XF_LINALG_PRECONDRAW_VTABLE_VERSION;
    good.kind = XF_PRECOND_USER;
    good.applyRaw = UserApplyRaw;
    XF_ASSERT_ST(XfPrecondRaw_Apply(nullptr, r.data(), z.data(), n), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPrecondRaw_Apply(&good, nullptr, z.data(), n), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPrecondRaw_Apply(&good, r.data(), nullptr, n), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPrecondRaw_Apply(&good, r.data(), z.data(), 0), XF_BAD_PARAM);
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  五、判据 ④（判据 ⑤ 的自证）：裸通道与场级通道**逐位相同**
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 判据 ④：同一张 v2 表、同一矩阵、同一残差 ⇒
///   ① 裸通道（`XfPrecondRaw_Apply`）与场级通道（`XfPrecondRaw_ApplyField`）
///      的结果 **`memcmp` 逐位相同**；
///   ② 两者都与**独立 oracle**（测试内现算的 `r[i]/d[i]`）一致。
void CaseBitwiseIdentical()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const int64_t n = 4;
    const std::vector<double> diag = {2.0, 4.0, 8.0, 16.0};
    const Csr csr = MakeDiagonal(n, diag);
    const XfMat mat = MakeRealMat(arena, csr, XF_MAT_GENERAL, n);
    XF_ASSERT_TRUE(mat != XF_HANDLE_NULL);

    /* 用户的私有上下文：M⁻¹ = 对角逆。*/
    UserCtx ctx;
    ctx.invDiag.resize(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        ctx.invDiag[static_cast<size_t>(i)] = 1.0 / diag[static_cast<size_t>(i)];
    }

    /* 登记 v2 表并跑用户的构造槽（**宿主**的活：测试扮演宿主）。*/
    XfPrecondVtableV2 vt = MakeV2Table(&ctx);
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&vt), XF_OK);

    XfPrecondOpts opts;
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
    opts.kind = XF_PRECOND_USER;
    XF_ASSERT_ST(UserBuild(&ctx, mat, &opts), XF_OK);
    XF_ASSERT_TRUE(ctx.mat == mat);

    /* 同一残差向量。*/
    std::vector<double> r = {1.0, -2.0, 0.5, 3.25};

    /* ① 裸通道。*/
    std::vector<double> zRaw(n, -999.0);
    XF_ASSERT_ST(XfPrecondRaw_Apply(&vt, r.data(), zRaw.data(), n), XF_OK);

    /* ② 场级通道（同一张表、同一残差）。*/
    TestField res;
    TestField out;
    InitField(res, n, 301);
    InitField(out, n, 302);
    for (int64_t i = 0; i < n; ++i) {
        res.buf[static_cast<size_t>(i)] = r[static_cast<size_t>(i)];
        out.buf[static_cast<size_t>(i)] = -999.0;
    }
    XF_ASSERT_ST(XfPrecondRaw_ApplyField(&vt, res.handle, out.handle), XF_OK);

    /* ③ **逐位相同**（`memcmp`，不是容差比较）。*/
    XF_ASSERT_EQ(std::memcmp(zRaw.data(), out.buf.data(),
                             static_cast<size_t>(n) * sizeof(double)),
                 0);
    /* ④ 独立 oracle：M⁻¹·r 的闭式解。*/
    for (int64_t i = 0; i < n; ++i) {
        const double expect = r[static_cast<size_t>(i)] / diag[static_cast<size_t>(i)];
        XF_ASSERT_EQ(zRaw[static_cast<size_t>(i)], expect);
        XF_ASSERT_EQ(out.buf[static_cast<size_t>(i)], expect);
    }

    /* ⑤ 确定性：同一输入两次 ⇒ 逐位相同。*/
    std::vector<double> zRaw2(n, -999.0);
    XF_ASSERT_ST(XfPrecondRaw_Apply(&vt, r.data(), zRaw2.data(), n), XF_OK);
    XF_ASSERT_EQ(std::memcmp(zRaw.data(), zRaw2.data(),
                             static_cast<size_t>(n) * sizeof(double)),
                 0);

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  六、场级通道的失败路径（码与「失败不写出参」）
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 场未绑定 ⇒ `XF_STALE_HANDLE`；长度/值型错配 ⇒ `XF_LINALG_SHAPE`；
///   句柄形态非法 ⇒ `XF_BAD_PARAM`；三种情形**出参逐位保持哨兵**。
void CaseFieldChannelFailures()
{
    UserCtx ctx;
    ctx.invDiag.assign(4, 0.0);
    XfPrecondVtableV2 vt = MakeV2Table(&ctx);
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&vt), XF_OK);

    const int64_t n = 4;
    TestField res;
    TestField out;
    InitField(res, n, 401);
    InitField(out, n, 402);
    for (int64_t i = 0; i < n; ++i) {
        res.buf[static_cast<size_t>(i)] = 1.0;
        out.buf[static_cast<size_t>(i)] = -12345.0;
    }

    /* ① 残差场**从未绑定**数据段 ⇒ XF_STALE_HANDLE，出参不变。*/
    const XfField unbound = XF_MAKE_HANDLE(1, 499, 1);
    XF_ASSERT_ST(XfPrecondRaw_ApplyField(&vt, unbound, out.handle), XF_STALE_HANDLE);
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(out.buf[static_cast<size_t>(i)], -12345.0);
    }
    /* ② 输出场**从未绑定**数据段 ⇒ XF_STALE_HANDLE。*/
    XF_ASSERT_ST(XfPrecondRaw_ApplyField(&vt, res.handle, unbound), XF_STALE_HANDLE);

    /* ③ 长度错配 ⇒ XF_LINALG_SHAPE。*/
    TestField shortOut;
    InitField(shortOut, n - 1, 403);
    XF_ASSERT_ST(XfPrecondRaw_ApplyField(&vt, res.handle, shortOut.handle),
                 XF_LINALG_SHAPE);

    /* ④ 值型错配（F32）⇒ XF_LINALG_SHAPE。*/
    std::vector<float> f32(static_cast<size_t>(n), 0.0f);
    const XfField f32Field = XF_MAKE_HANDLE(1, 404, 1);
    XF_ASSERT_OK(XfField_BindData(f32Field, f32.data(), n, XF_VALUE_F32));
    XF_ASSERT_ST(XfPrecondRaw_ApplyField(&vt, f32Field, out.handle), XF_LINALG_SHAPE);
    for (int64_t i = 0; i < n; ++i) {
        XF_ASSERT_EQ(out.buf[static_cast<size_t>(i)], -12345.0);
    }

    /* ⑤ 句柄形态非法（空句柄）⇒ XF_BAD_PARAM。*/
    XF_ASSERT_ST(XfPrecondRaw_ApplyField(&vt, XF_HANDLE_NULL, out.handle), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPrecondRaw_ApplyField(&vt, res.handle, XF_HANDLE_NULL), XF_BAD_PARAM);
    XF_ASSERT_ST(XfPrecondRaw_ApplyField(nullptr, res.handle, out.handle), XF_BAD_PARAM);
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  七、重登记 = 替换（旧表的 release 被调用恰好一次）
 * ═══════════════════════════════════════════════════════════════════════════ */

void CaseReplaceReleases()
{
    UserCtx ctxA;
    ctxA.invDiag.assign(4, 0.0);
    UserCtx ctxB;
    ctxB.invDiag.assign(4, 0.0);
    XfPrecondVtableV2 vtA = MakeV2Table(&ctxA);
    XfPrecondVtableV2 vtB = MakeV2Table(&ctxB);

    g_releaseCalls = 0;
    const int before = g_releaseCalls;
    /* 登记表里已有一张表（前面的用例登记过）⇒ 本次登记是**替换**
     * ⇒ 旧表的 release 被调用恰好一次。*/
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&vtA), XF_OK);
    XF_ASSERT_EQ(g_releaseCalls - before, 1);   ///< 替换 ⇒ 旧表 release 恰好一次
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&vtB), XF_OK);
    XF_ASSERT_EQ(g_releaseCalls - before, 2);   ///< 再替换 ⇒ 又恰好一次

    const XfPrecondVtableV2* got = nullptr;
    XF_ASSERT_ST(XfPrecondRaw_AskVtable(XF_PRECOND_USER, &got), XF_OK);
    XF_ASSERT_TRUE(got != nullptr);
    XF_ASSERT_TRUE(got->ctx == static_cast<void*>(&ctxB));   ///< 已是新表
}

/* ═══════════════════════════════════════════════════════════════════════════
 *  八、判据 ⑤ 的**端到端**复测（USER 分支改完之后）
 * ═══════════════════════════════════════════════════════════════════════════ */

/// 判据 ⑤ 的**端到端**复测：同一个 USER（v2 布局）预条件器**句柄**上
///   · 场级通道：`XfPrecond_Apply`（**公共入口**）⇒ 走 `XfPrecondRaw_ApplyField`
///   · 裸通道  ：`XfPrec_ApplyRaw`（**层内接缝**）⇒ 走 `XfPrecondRaw_Apply`
///   ⇒ 两者**逐位相同**（同源 ⇒ 构造性事实，不是巧合）。
///
/// ⚠ **为什么必须走 USER 分支复测**：前面的 `CaseBitwiseIdentical` 比的是
///   **同一张 v2 表**上的两条**公共**通道；本用例比的是**同一个预条件器句柄**
///   上的**公共场级入口**与**层内裸接缝** ⇒ 这才是 Krylov 实际走的那条路。
void CaseUserV2EndToEnd()
{
    XfArena* arena = nullptr;
    XF_REQUIRE_ST("XfArena_Create", XfArena_Create(1u << 20, &arena));

    const int64_t n = 4;
    const std::vector<double> diag = {2.0, 4.0, 8.0, 16.0};
    const Csr csr = MakeDiagonal(n, diag);
    const XfMat mat = MakeRealMat(arena, csr, XF_MAT_GENERAL, n);
    XF_ASSERT_TRUE(mat != XF_HANDLE_NULL);

    /* 登记 v2 表（**本用例的 ctx 必须是活的** ⇒ 用户实现把 M⁻¹ 存自己的 ctx）。*/
    UserCtx ctx;
    ctx.invDiag.resize(static_cast<size_t>(n));
    for (int64_t i = 0; i < n; ++i) {
        ctx.invDiag[static_cast<size_t>(i)] = 1.0 / diag[static_cast<size_t>(i)];
    }
    XfPrecondVtableV2 vt = MakeV2Table(&ctx);
    XF_ASSERT_ST(XfPrecondRaw_RegisterVtable(&vt), XF_OK);

    /* 构造 USER 族预条件器（**走 v2 分支**：登记了 v2 表）。*/
    XfPrecondOpts opts;
    std::memset(&opts, 0, sizeof(opts));
    opts.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
    opts.kind = XF_PRECOND_USER;
    PrecondSlot pre;
    XF_REQUIRE_ST("Create(USER)", XfPrecond_Create(arena, mat, &opts, pre.As()));

    /* 同一残差。*/
    std::vector<double> r = {1.0, -2.0, 0.5, 3.25};

    /* ① 场级通道：公共入口 `XfPrecond_Apply`。*/
    TestField res;
    TestField out;
    InitField(res, n, 501);
    InitField(out, n, 502);
    for (int64_t i = 0; i < n; ++i) {
        res.buf[static_cast<size_t>(i)] = r[static_cast<size_t>(i)];
        out.buf[static_cast<size_t>(i)] = -999.0;
    }
    XF_ASSERT_ST(XfPrecond_Apply(pre.AsC(), res.handle, out.handle), XF_OK);

    /* ② 裸通道：层内接缝 `XfPrec_ApplyRaw`（**同一个句柄**）。*/
    std::vector<double> zRaw(n, -999.0);
    std::vector<double> work(n, 0.0);
    XF_ASSERT_ST(XfPrec_ApplyRaw(pre.AsC(), r.data(), zRaw.data(), work.data(), n), XF_OK);

    /* ③ **逐位相同**（判据 ⑤ 的端到端形态）。*/
    XF_ASSERT_EQ(std::memcmp(zRaw.data(), out.buf.data(),
                             static_cast<size_t>(n) * sizeof(double)),
                 0);
    /* ④ 独立 oracle：M⁻¹·r 的闭式解。*/
    for (int64_t i = 0; i < n; ++i) {
        const double expect = r[static_cast<size_t>(i)] / diag[static_cast<size_t>(i)];
        XF_ASSERT_EQ(zRaw[static_cast<size_t>(i)], expect);
        XF_ASSERT_EQ(out.buf[static_cast<size_t>(i)], expect);
    }

    XfMat_Destroy(mat);
    XfArena_Destroy(arena);
}

}  // namespace

int main()
{
    std::printf("=== XF Linalg PrecondRaw 单元测试 ===\n");
    CaseV1TableRejected();
    CaseV2Registered();
    CaseVersionGuard();
    CaseBitwiseIdentical();
    CaseFieldChannelFailures();
    CaseReplaceReleases();
    CaseUserV2EndToEnd();
    XfTest::Report("LinalgPrecondRaw");
    return XfTest::FailCount() == 0 ? 0 : 1;
}
