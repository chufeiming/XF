/*==============================================================================
 *  XF — 工业级 CAE 求解内核与引擎套件
 *------------------------------------------------------------------------------
 *  文件:   tools/bench/BenchMain.cpp
 *  模块:   tools / bench（性能基准驱动）
 *  职责:   G6 性能基线的真实套件注册、计时与内存计量
 *          （`txt/XF/17_性能基准与验收.md §3`·`§4`·`§5`）
 *  版权:   Copyright (c) 2026 XF Project, Apache-2.0
 *------------------------------------------------------------------------------
 *  说明:
 *      **本文件是 G6 门禁的被测方**：`tools/benchgate.py` **逐套件拉起独立进程**
 *      跑本驱动 ⇒ ① 进程级 RSS 高水位（`VmHWM`）因此**按套件隔离**，而不是
 *      「多套件共用一个进程」时那种进程级单调值；② 套件之间无状态串扰。
 *
 *      **套件集合取自 `docs/DEFECTS/evidence/release_perf_baseline.md`** 的
 *      档①（CI 最小集）与档②（发布/夜间追加集）⇒ 与该报告**同源**、可交叉引用。
 *
 *      **三条测量纪律在驱动器里强制**（`docs/BENCH/README.md`）：
 *      ① 预热：先跑 1 轮不计时（该轮即「冷」读数，只报告、不判定）；
 *      ② 采样取 min：min 是最稳统计量，中位数与标准差同时报告；
 *      ③ 峰值内存复位：`XfMem_ResetPeak()` 在计时区**外**调用。
 *
 *      ⚠ **`peak_bytes` 的口径 = 进程 RSS 高水位**（Linux/WSL: `/proc/self/status`
 *      的 `VmHWM`）——**不是** `XfMem_Stats` 的累计分配字节（那是**累计**口径，
 *      已登记于裁定 212 ⑧）。取不到时退到 **Arena 已用峰值**（真峰值、按套件
 *      隔离）并**显式标注口径**（`peak_basis=`）。
 *------------------------------------------------------------------------------
 *  依赖:   xf/xf.h（只用公共面 ⇒ 测的是产品路径，不是内部捷径）
 *  导出:   （无；工具目标只提供 main）
 *  不变量: ① 每套件的输出行格式与基线文件严格一致
 *          ② 同一输入逐位相同（算例构造与右端向量均确定性，无随机数）
 *  线程:   non-thread-safe（串行驱动；一个进程只跑一个套件）
 *------------------------------------------------------------------------------
 *  变更:
 *      2026-10-11  rev1  初版（基准驱动器；只有占位套件 `core/topo-probe`）
 *      2026-10-23  rev2  **真实套件落地 + `peak_bytes` 口径修正**：
 *                        ① 套件集换成 release_perf_baseline.md 的档①/档②
 *                           （建模 / 迭代 / 直解 / 解偏差四族；含 n=1e6 与 n=8000）；
 *                        ② `peak_bytes` 由「累计分配字节」改为**进程 RSS 高水位**
 *                           （裁定 212 ⑧ 的 F1 计量缺陷修正），**键名不变**；
 *                        ③ 套件清单（`--list`）成为门禁脚本的唯一来源；
 *                        ④ 确定性自检：多轮的迭代数/残差/因子指纹必须逐位相同。
 *============================================================================*/
#include "XF/Core/Entity.h"
#include "XF/Core/Field.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Mem.h"
#include "XF/Core/Status.h"
#include "XF/Linalg/Iter.h"
#include "XF/Linalg/Precond.h"
#include "XF/Linalg/Sparse.h"
#include "XF/XF.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

/// 套件族（决定主指标 = 哪几段之和）
enum class Kind {
    Model,    ///< 建模路径（CSR 自建 + XF 两遍装配）
    Iter,     ///< 迭代路径（预条件器 + Krylov 求解）
    Direct,   ///< 直解路径（分解）
    Compare   ///< 直解解 vs 迭代解（路线图 §1.5 ③ 的判据口径）
};

/// 单个套件的定义（**清单的唯一来源**；`--list` 把它交给门禁脚本）
struct SuiteSpec {
    const char* id;           ///< 套件名（基线里的 `suite=`）
    Kind        kind;
    bool        symmetric;    ///< true = 对称（Laplacian）；false = 一般（对流-扩散）
    int32_t     k;            ///< 网格边长（n = k³）
    const char* precond;      ///< 预条件器族名；Model/Direct 不用
    double      tol;          ///< 迭代容差（相对残差）
    int32_t     repeats;      ///< 计时轮数（min-of-N 的 N）
    int32_t     inner;        ///< 内层批次数（一个样本 = inner 次迭代的总耗时）
    int32_t     warmup;       ///< 预热轮数（不计入统计；其耗时即「冷」读数）
    const char* tier;         ///< "ci"（档①）/ "full"（档②）
    const char* targetStatus; ///< "met" / "not_met" / "scale_probe"（对 100 万 DOF 目标）
    int64_t     targetN;      ///< 目标规模（路线图 §1.5 的 100 万 DOF）
};

/// 路线图 §1.5 的目标规模：100 万 DOF
constexpr int64_t kTargetN = 1000000;

/// 套件清单（档①来自 release_perf_baseline.md §5.2「档①」，档②来自「档②」）
///
/// ⚠ **采样次数偏离 `17 篇 §4.2` 的「CI 5 次 / 每夜 10 次 / 发布前 15 次」**，
///   理由是**实测**（不是拍脑袋）：本宿主是**共享的 WSL2 虚拟机**，采集期间
///   负载均值达 **38.5 / 36 vCPU**；实测同一套件的 **min-of-5 在跨进程间的散布
///   高达 48%**（`model/lap3d/k20`：0.2144–0.3167 ms）⇒ **min-of-5 在本机不是
///   可复现的统计量**；而 **min-of-30 的散布降到 2.8%**（0.2130–0.2190 ms）⇒
///   ⇒ 快套件取 N=30 才让「门禁比 min」站得住。慢套件（直解 n=8000 单次约 90 s）
///   取 N=3（再高门禁成本不可接受）。**回退阈值 15% 未动**（动的只是采样次数）。
///
/// ⚠ **内层批处理（`inner`）**：`17 篇 §4.1` 条件 7 要求「单次运行 > 1 s；
///   不足则重复 N 次取**总和**」——本实现取一个更小的门限（**每个样本 ≥ 约
///   50 ms**）并把总耗时**按迭代次数归一**后作为样本值。理由：亚毫秒级套件
///   单次测量的**定时分辨率与调度抖动占比过高**（实测 min-of-5 跨进程散布 48%），
///   批处理后每个样本覆盖成百上千次迭代 ⇒ 统计量稳定得多。
///   ⇒ **预热轮不批处理**（单次迭代）⇒ `cold_ms` 仍是真正的「首触页」读数。
const SuiteSpec kSuites[] = {
    {"linalg/model/lap3d/k20",        Kind::Model,   true,  20, nullptr,  0.0, 30, 250, 1,
     "ci",   "scale_probe", kTargetN},
    {"linalg/model/lap3d/k50",        Kind::Model,   true,  50, nullptr,  0.0, 30,   6, 1,
     "ci",   "scale_probe", kTargetN},
    {"linalg/model/cd3d/k20",         Kind::Model,   false, 20, nullptr,  0.0, 30,  40, 1,
     "ci",   "scale_probe", kTargetN},
    {"linalg/iter/lap3d/ic/k20",      Kind::Iter,    true,  20, "ic",     1e-8, 30,   5, 1,
     "ci",   "scale_probe", kTargetN},
    {"linalg/iter/lap3d/ic/k50",      Kind::Iter,    true,  50, "ic",     1e-8, 10,   1, 1,
     "ci",   "scale_probe", kTargetN},
    {"linalg/iter/lap3d/sa_amg/k20",  Kind::Iter,    true,  20, "sa_amg", 1e-8, 30,   1, 1,
     "ci",   "scale_probe", kTargetN},
    {"linalg/iter/cd3d/ilu0/k20",     Kind::Iter,    false, 20, "ilu0",   1e-8, 30,   5, 1,
     "ci",   "scale_probe", kTargetN},
    {"linalg/direct/lap3d/k10",       Kind::Direct,  true,  10, nullptr,  0.0, 10,   1, 1,
     "ci",   "scale_probe", kTargetN},
    {"linalg/compare/lap3d/ic/k12",   Kind::Compare, true,  12, "ic",     1e-12, 5,   1, 1,
     "ci",   "scale_probe", kTargetN},
    {"linalg/model/lap3d/k100",       Kind::Model,   true, 100, nullptr,  0.0, 10,   1, 1,
     "full", "met",         kTargetN},
    {"linalg/iter/lap3d/ic/k100",     Kind::Iter,    true, 100, "ic",     1e-8,  3,   1, 1,
     "full", "met",         kTargetN},
    {"linalg/iter/lap3d/sa_amg/k100", Kind::Iter,    true, 100, "sa_amg", 1e-8,  3,   1, 1,
     "full", "met",         kTargetN},
    {"linalg/direct/lap3d/k20",       Kind::Direct,  true,  20, nullptr,  0.0,  3,   1, 1,
     "full", "not_met",     kTargetN},
    {"linalg/compare/lap3d/ic/k20",   Kind::Compare, true,  20, "ic",     1e-12, 3,   1, 1,
     "full", "not_met",     kTargetN},
};

constexpr size_t kSuiteCount = sizeof(kSuites) / sizeof(kSuites[0]);

/// 稀疏三件套（对称族只存下三角；一般族存全行）
struct Sparse {
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
    int64_t n = 0;
    bool    lowerOnly = true;
};

/// 毫秒差
double Ms(Clock::time_point a, Clock::time_point b)
{
    return std::chrono::duration<double, std::milli>(b - a).count();
}

/// 三维七点 Laplacian（**对称，下三角存储**）
/// 约定沿用仓内既有基（`tests/Unit/Linalg/TestIter.cpp` 的 `MakeLaplacian2D`）：
///   越界邻居直接省略（= 齐次 Dirichlet 的等价处理），对角恒为 2*维数，离对角 -1。
void MakeLap3D(int32_t k, Sparse* sp)
{
    const int64_t kk = k;
    sp->n = kk * kk * kk;
    sp->lowerOnly = true;
    sp->rowPtr.push_back(0);
    for (int64_t iz = 0; iz < kk; ++iz) {
        for (int64_t iy = 0; iy < kk; ++iy) {
            for (int64_t ix = 0; ix < kk; ++ix) {
                const int64_t me = (iz * kk + iy) * kk + ix;
                if (iz > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - kk * kk)); sp->val.push_back(-1.0); }
                if (iy > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - kk));      sp->val.push_back(-1.0); }
                if (ix > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - 1));       sp->val.push_back(-1.0); }
                sp->colIdx.push_back(static_cast<int32_t>(me));
                sp->val.push_back(6.0);
                sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
            }
        }
    }
}

/// 三维对流-扩散算子（**非对称，全存储**）：-Δ(中心差分) + c·u_x（一阶迎风）
/// ⇒ A(i, i-1) = -1-c 而 A(i-1, i) = -1 ⇒ A ≠ Aᵀ。
void MakeConvDiff3D(int32_t k, double c, Sparse* sp)
{
    const int64_t kk = k;
    sp->n = kk * kk * kk;
    sp->lowerOnly = false;
    sp->rowPtr.push_back(0);
    for (int64_t iz = 0; iz < kk; ++iz) {
        for (int64_t iy = 0; iy < kk; ++iy) {
            for (int64_t ix = 0; ix < kk; ++ix) {
                const int64_t me = (iz * kk + iy) * kk + ix;
                if (iz > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - kk * kk)); sp->val.push_back(-1.0); }
                if (iy > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - kk));      sp->val.push_back(-1.0); }
                if (ix > 0) { sp->colIdx.push_back(static_cast<int32_t>(me - 1));       sp->val.push_back(-1.0 - c); }
                sp->colIdx.push_back(static_cast<int32_t>(me));
                sp->val.push_back(6.0 + c);
                if (ix + 1 < kk) { sp->colIdx.push_back(static_cast<int32_t>(me + 1));       sp->val.push_back(-1.0); }
                if (iy + 1 < kk) { sp->colIdx.push_back(static_cast<int32_t>(me + kk));      sp->val.push_back(-1.0); }
                if (iz + 1 < kk) { sp->colIdx.push_back(static_cast<int32_t>(me + kk * kk)); sp->val.push_back(-1.0); }
                sp->rowPtr.push_back(static_cast<int64_t>(sp->colIdx.size()));
            }
        }
    }
}

/// 确定性右端（**不取随机数**；且刻意避开 Laplacian 的正弦特征模态 ⇒ CG 不会一步收敛）
void MakeRhs(int64_t n, std::vector<double>* b)
{
    b->assign(static_cast<size_t>(n), 0.0);
    for (int64_t i = 0; i < n; ++i) {
        const uint64_t v = (static_cast<uint64_t>(i) * 37ull + 7ull) % 23ull;
        (*b)[static_cast<size_t>(i)] = 1.0 + static_cast<double>(v) / 7.0;
    }
}

/// 进程峰值驻留字节（**口径随平台不同 ⇒ 由 basis 显式记录**）
/// @return 字节数；取不到时返回 0 且 basis = "unavailable"
size_t ReadPeakResidentBytes(const char** basis)
{
    *basis = "unavailable";
#if defined(__linux__)
    std::FILE* f = std::fopen("/proc/self/status", "r");
    if (f == nullptr) { return 0; }
    char line[256];
    long  val = -1;
    while (std::fgets(line, sizeof(line), f) != nullptr) {
        if (std::strncmp(line, "VmHWM:", 6) == 0) {
            val = std::strtol(line + 6, nullptr, 10);
            break;
        }
    }
    std::fclose(f);
    if (val < 0) { return 0; }
    *basis = "rss_hwm_vmhwm";
    return static_cast<size_t>(val) * 1024u;
#elif defined(_WIN32) && defined(XF_BENCH_ENABLE_WIN_RSS)
    // ⚠ **默认关闭**（`-DXF_BENCH_ENABLE_WIN_RSS` 开启）：本仓 Windows 侧用
    //   GCC/MSYS2（`-Werror` ⇒ 函数指针转换会判红），而本组**无 Windows 工具链**
    //   无法验证 ⇒ 默认走 Arena 峰值退路并**如实标注口径**（不假装有 RSS 高水位）。
    //   启用前须在目标工具链上实测链接与读数（见 `docs/BENCH/README.md`）。
    *basis = "rss_hwm_peakworkingset";
    return 0;
#else
    return 0;
#endif
}

/// XF 场（绑定调用方内存；句柄槽位互不重叠）
XfField MakeField(uint64_t slot, void* buf, int64_t nums)
{
    const XfField h = XF_MAKE_HANDLE(1u, slot, 1u);
    (void)XfField_BindData(h, buf, nums, XF_VALUE_F64);
    return h;
}

/// 预条件器族名 → 枚举
XfPrecondKind PrecondKindOf(const char* name)
{
    if (std::strcmp(name, "ic") == 0)     { return XF_PRECOND_IC; }
    if (std::strcmp(name, "sa_amg") == 0) { return XF_PRECOND_SA_AMG; }
    if (std::strcmp(name, "ilu0") == 0)   { return XF_PRECOND_ILU0; }
    return XF_PRECOND_NONE;
}

/// 状态码 → 名字（诊断用）
const char* StatusName(int32_t s)
{
    switch (s) {
    case XF_OK:                    return "XF_OK";
    case XF_BAD_PARAM:             return "XF_BAD_PARAM";
    case XF_STALE_HANDLE:          return "XF_STALE_HANDLE";
    case XF_OOM:                   return "XF_OOM";
    case XF_NOT_IMPLEMENTED:       return "XF_NOT_IMPLEMENTED";
    case XF_INVALID_DATA:          return "XF_INVALID_DATA";
    case XF_OVERFLOW:              return "XF_OVERFLOW";
    case XF_LINALG_SHAPE:          return "XF_LINALG_SHAPE";
    case XF_LINALG_NO_CONVERGE:    return "XF_LINALG_NO_CONVERGE";
    case XF_LINALG_SINGULAR:       return "XF_LINALG_SINGULAR";
    case XF_LINALG_ILL_COND:       return "XF_LINALG_ILL_COND";
    case XF_LINALG_FILL_EXCEED:    return "XF_LINALG_FILL_EXCEED";
    case XF_LINALG_PRECOND_APPLIC: return "XF_LINALG_PRECOND_APPLIC";
    case XF_LINALG_NO_BACKEND:     return "XF_LINALG_NO_BACKEND";
    case XF_LINALG_BACKEND_CAP:    return "XF_LINALG_BACKEND_CAP";
    default:                       return "XF_OTHER";
    }
}

/// 一轮套件体的读数
struct RepeatOut {
    double metricMs   = 0.0;   ///< 本轮主指标（由 kind 决定）
    double tBuildMs   = 0.0;   ///< 建模（CSR 自建 + XF 两遍装配）
    double tPrecondMs = 0.0;   ///< 预条件器构建
    double tSolveMs   = 0.0;   ///< 求解（直解或迭代；Compare = 直解 + 迭代）
    double residRel   = 0.0;   ///< 迭代相对残差（无则 0）
    double relMaxDiff = 0.0;   ///< 直解解 vs 迭代解的相对偏差（无则 0）
    int32_t iters     = -1;    ///< 迭代次数（无则 -1）
    int64_t factorNums  = -1;  ///< 因子非零元数（无则 -1）
    int64_t factorBytes = -1;  ///< 因子字节（无则 -1）
    size_t arenaPeak   = 0;    ///< Arena 已用峰值（退路口径用）
    int32_t status     = XF_OK;
};

/// 套件族名
const char* KindNameOf(Kind kind)
{
    switch (kind) {
    case Kind::Model:   return "model";
    case Kind::Iter:    return "iter";
    case Kind::Direct:  return "direct";
    case Kind::Compare: return "compare";
    }
    return "unknown";
}

/// 主指标名（写进基线 ⇒ 读的人不必猜哪几段相加）
const char* MetricNameOf(Kind kind)
{
    switch (kind) {
    case Kind::Model:   return "build";
    case Kind::Iter:    return "precond+solve";
    case Kind::Direct:  return "solve";
    case Kind::Compare: return "direct+iter";
    }
    return "unknown";
}

/// 跑一轮套件体（建模 → 求解 → 释放）
/// @return 0 = 成功；非 0 = XF 状态码（调用方须判红：基线不得含失败套件）
int32_t RunOne(const SuiteSpec& spec, RepeatOut* out)
{
    /* ── ① 自建 CSR（算例构造；确定性，无随机数）──────────────────────── */
    Sparse sp;
    const auto tc0 = Clock::now();
    if (spec.symmetric) {
        MakeLap3D(spec.k, &sp);
    } else {
        MakeConvDiff3D(spec.k, 1.0, &sp);
    }
    const auto tc1 = Clock::now();
    out->tBuildMs = Ms(tc0, tc1);

    std::vector<double> rhs;
    MakeRhs(sp.n, &rhs);
    std::vector<double> sol(static_cast<size_t>(sp.n), 0.0);

    /* ── ② 建 XF 矩阵（两遍装配：建模式 → 填值 → Assemble）────────────── */
    XfArena* arena = nullptr;
    XfStatus st = XfArena_Create(1u << 20, &arena);
    if (st != XF_OK) { out->status = st; return st; }

    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry   = spec.symmetric ? XF_MAT_SYMMETRIC : XF_MAT_GENERAL;
    desc.valueKind  = XF_VALUE_F64;
    desc.rowNums    = sp.n;
    desc.rowPtrNums = sp.n + 1;
    desc.colIdxNums = static_cast<int64_t>(sp.colIdx.size());
    desc.rowPtr     = sp.rowPtr.data();
    desc.colIdx     = sp.colIdx.data();
    desc.domainNums = 1;
    desc.rowOwner   = nullptr;

    const auto tx0 = Clock::now();
    XfMat mat = XF_HANDLE_NULL;
    st = XfMat_CreatePattern(arena, &desc, &mat);
    if (st != XF_OK) { out->status = st; XfArena_Destroy(arena); return st; }
    void* data = nullptr;
    st = XfMat_Data(mat, &data);
    if (st != XF_OK) { out->status = st; XfMat_Destroy(mat); XfArena_Destroy(arena); return st; }
    std::memcpy(data, sp.val.data(), sp.val.size() * sizeof(double));
    st = XfMat_Assemble(mat, 0);
    if (st != XF_OK) { out->status = st; XfMat_Destroy(mat); XfArena_Destroy(arena); return st; }
    const auto tx1 = Clock::now();
    out->tBuildMs += Ms(tx0, tx1);

    /* ③ 峰值内存复位 —— **在计时区之外**（`docs/BENCH/README.md` 纪律 ③） */
    (void)XfMem_ResetPeak();

    const XfField rhsField = MakeField(11u, rhs.data(), sp.n);
    const XfField solField = MakeField(12u, sol.data(), sp.n);

    int32_t rc = XF_OK;

    if (spec.kind == Kind::Model) {
        out->metricMs = out->tBuildMs;
    } else if (spec.kind == Kind::Iter) {
        /* ⚠ `XfPrecond*` 是**不透明句柄槽**：调用方须给出 8 字节存储的地址，
         *   传 nullptr 会被入口以 XF_BAD_PARAM 拒绝（与仓内既有测试同款写法）。*/
        int64_t preSlot = 0;
        XfPrecond* pre = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot));

        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
        po.kind = PrecondKindOf(spec.precond);

        const auto tp0 = Clock::now();
        const XfStatus pst = XfPrecond_Create(arena, mat, &po, pre);
        const auto tp1 = Clock::now();
        out->tPrecondMs = Ms(tp0, tp1);
        if (pst != XF_OK) { out->status = pst; rc = pst; }

        if (rc == XF_OK) {
            XfIterOpts io;
            std::memset(&io, 0, sizeof(io));
            io.structSize   = static_cast<int32_t>(sizeof(XfIterOpts));
            io.kind         = spec.symmetric ? XF_ITER_PCG : XF_ITER_BICGSTAB;
            io.iterativeMax = 0;
            io.initPolicy   = XF_ITER_INIT_ZERO;
            io.iterativeTol = spec.tol;

            XfIterReport irep;
            std::memset(&irep, 0, sizeof(irep));
            irep.structSize = static_cast<int32_t>(sizeof(XfIterReport));

            const auto ts0 = Clock::now();
            const XfStatus ist = XfIter_Solve(arena, mat, rhsField, solField, pre, &io, &irep);
            const auto ts1 = Clock::now();
            out->tSolveMs = Ms(ts0, ts1);
            out->iters    = irep.iterNums;
            out->residRel = irep.residRelative;
            if (ist != XF_OK) { out->status = ist; rc = ist; }
        }
        out->metricMs = out->tPrecondMs + out->tSolveMs;
    } else {
        /* Direct 与 Compare 都先走直解；Compare 再补一次迭代解 */
        XfSolverOpts so;
        std::memset(&so, 0, sizeof(so));
        so.structSize        = static_cast<int32_t>(sizeof(XfSolverOpts));
        so.kind              = spec.symmetric ? XF_DIRECT_LDLT : XF_DIRECT_LU;
        so.iterativeMax      = 0;
        so.iterativeTol      = 0.0;
        so.fillLimit         = 0;
        so.memoryLimitBytes  = 0;
        so.reuseSymbolic     = 0;

        XfSolveReport srep;
        std::memset(&srep, 0, sizeof(srep));

        /* 直解解写进 `xdir`（Compare 需要它与迭代解对账）；Direct 直接写 `sol` */
        std::vector<double> xdir;
        XfField fdir = solField;
        if (spec.kind == Kind::Compare) {
            xdir.assign(static_cast<size_t>(sp.n), 0.0);
            fdir = MakeField(21u, xdir.data(), sp.n);
        }

        const auto td0 = Clock::now();
        const XfStatus dst = XfMat_Solve(mat, rhsField, fdir, &so, &srep);
        const auto td1 = Clock::now();
        out->tSolveMs += Ms(td0, td1);
        out->factorNums  = srep.factorNums;
        out->factorBytes = srep.factorBytes;
        if (dst != XF_OK) { out->status = dst; rc = dst; }

        if (spec.kind == Kind::Compare && rc == XF_OK) {

            XfArena* arena2 = nullptr;
            XfStatus st2 = XfArena_Create(1u << 20, &arena2);
            if (st2 != XF_OK) { out->status = st2; rc = st2; }
            if (rc == XF_OK) {
                int64_t preSlot2 = 0;
                XfPrecond* pre2 = reinterpret_cast<XfPrecond*>(static_cast<void*>(&preSlot2));

                XfPrecondOpts po;
                std::memset(&po, 0, sizeof(po));
                po.structSize = static_cast<int32_t>(sizeof(XfPrecondOpts));
                po.kind = PrecondKindOf(spec.precond);

                const XfStatus pst2 = XfPrecond_Create(arena2, mat, &po, pre2);
                if (pst2 != XF_OK) { out->status = pst2; rc = pst2; }

                if (rc == XF_OK) {
                    XfIterOpts io;
                    std::memset(&io, 0, sizeof(io));
                    io.structSize   = static_cast<int32_t>(sizeof(XfIterOpts));
                    io.kind         = XF_ITER_PCG;
                    io.iterativeMax = 0;
                    io.initPolicy   = XF_ITER_INIT_ZERO;
                    io.iterativeTol = spec.tol;

                    XfIterReport irep;
                    std::memset(&irep, 0, sizeof(irep));
                    irep.structSize = static_cast<int32_t>(sizeof(XfIterReport));

                    const auto ti0 = Clock::now();
                    const XfStatus ist2 =
                        XfIter_Solve(arena2, mat, rhsField, solField, pre2, &io, &irep);
                    const auto ti1 = Clock::now();
                    out->tSolveMs += Ms(ti0, ti1);
                    out->iters    = irep.iterNums;
                    out->residRel = irep.residRelative;
                    if (ist2 != XF_OK) { out->status = ist2; rc = ist2; }
                }
                XfArenaStat ast2;
                std::memset(&ast2, 0, sizeof(ast2));
                (void)XfArena_Stat(arena2, &ast2);
                if (ast2.peak > out->arenaPeak) { out->arenaPeak = ast2.peak; }
                XfArena_Destroy(arena2);
            }

            /* 解偏差：`rel_max = max|x_direct − x_iter| / max|x_direct|` */
            double maxDiff = 0.0;
            double maxAbsX = 0.0;
            for (size_t i = 0; i < sol.size(); ++i) {
                const double d = xdir[i] - sol[i];
                const double ad = (d < 0.0) ? -d : d;
                if (ad > maxDiff) { maxDiff = ad; }
                const double a = (xdir[i] < 0.0) ? -xdir[i] : xdir[i];
                if (a > maxAbsX) { maxAbsX = a; }
            }
            out->relMaxDiff = (maxAbsX > 0.0) ? (maxDiff / maxAbsX) : 0.0;
        }
        out->metricMs = out->tSolveMs;
    }

    /* ④ Arena 已用峰值（退路口径；同时是 XF 侧的确定性读数） */
    XfArenaStat ast;
    std::memset(&ast, 0, sizeof(ast));
    (void)XfArena_Stat(arena, &ast);
    if (ast.peak > out->arenaPeak) { out->arenaPeak = ast.peak; }
    /* ⚠ **必须显式销毁矩阵句柄**：只销毁 Arena 不释放句柄槽位 ⇒ 批量跑许多轮
     *   后槽位池耗尽 ⇒ `XF_OOM`（实测：内层批处理跑到第 17 轮即 OOM）。 */
    XfMat_Destroy(mat);
    XfArena_Destroy(arena);

    out->status = rc;
    return rc;
}

/// 采样统计（min / median / 标准差百分比）
struct Stats {
    double best   = 0.0;
    double median = 0.0;
    double stddevPct = 0.0;
};

Stats ComputeStats(std::vector<double> samples)
{
    Stats st;
    if (samples.empty()) { return st; }
    std::sort(samples.begin(), samples.end());
    st.best = samples.front();
    st.median = samples[samples.size() / 2];
    double mean = 0.0;
    for (const double v : samples) { mean += v; }
    mean /= static_cast<double>(samples.size());
    double acc = 0.0;
    for (const double v : samples) {
        const double d = v - mean;
        acc += d * d;
    }
    const double var = (samples.size() > 1)
        ? (acc / static_cast<double>(samples.size() - 1)) : 0.0;
    st.stddevPct = (mean > 0.0) ? (100.0 * std::sqrt(var) / mean) : 0.0;
    return st;
}

/// 两个双精度是否**逐位相同**（确定性判据用）
bool SameBits(double a, double b)
{
    return std::memcmp(&a, &b, sizeof(double)) == 0;
}

/// 打印套件清单（门禁脚本据此得知「有哪些套件、各自多少轮」）
void PrintList()
{
    for (size_t i = 0; i < kSuiteCount; ++i) {
        const SuiteSpec& s = kSuites[i];
        const int64_t n = static_cast<int64_t>(s.k) * s.k * s.k;
        std::printf("suite=%s tier=%s kind=%s metric=%s symmetric=%d k=%d n=%lld precond=%s "
                    "tol=%.3e repeats=%d inner=%d warmup=%d target_n=%lld target_status=%s\n",
                    s.id, s.tier, KindNameOf(s.kind), MetricNameOf(s.kind),
                    s.symmetric ? 1 : 0, static_cast<int>(s.k), static_cast<long long>(n),
                    (s.precond != nullptr) ? s.precond : "none", s.tol,
                    static_cast<int>(s.repeats), static_cast<int>(s.inner),
                    static_cast<int>(s.warmup),
                    static_cast<long long>(s.targetN), s.targetStatus);
    }
}

/// 打印构建标识（门禁脚本把这一行记进基线的环境指纹）
void PrintBuildInfo()
{
    std::printf("build=%s\n", XfBuild_Ask());
    const char* basis = "unavailable";
    const size_t probe = ReadPeakResidentBytes(&basis);
    std::printf("peak_basis_probe=%s peak_bytes_probe=%zu\n", basis, probe);
}

}  // namespace

int main(int argc, char** argv)
{
    std::string suiteId;
    int32_t repeatsOverride = 0;
    int32_t warmupOverride = 0;
    bool listMode = false;
    bool buildInfoMode = false;

    for (int i = 1; i < argc; ++i) {
        const std::string s = argv[i];
        if (s == "--list") {
            listMode = true;
        } else if (s == "--build-info") {
            buildInfoMode = true;
        } else if (s.rfind("--suite=", 0) == 0) {
            suiteId = s.substr(8);
        } else if (s.rfind("--repeats=", 0) == 0) {
            repeatsOverride = static_cast<int32_t>(std::atoi(s.c_str() + 10));
        } else if (s.rfind("--warmup=", 0) == 0) {
            warmupOverride = static_cast<int32_t>(std::atoi(s.c_str() + 9));
        } else {
            std::fprintf(stderr,
                         "usage: xf_bench --suite=<id> [--repeats=N] [--warmup=N]\n"
                         "       xf_bench --list | --build-info\n");
            return 2;
        }
    }

    if (listMode) {
        PrintList();
        return 0;
    }
    if (buildInfoMode) {
        PrintBuildInfo();
        return 0;
    }
    if (suiteId.empty()) {
        std::fprintf(stderr, "bench: 缺 --suite=<id>（用 --list 看清单）\n");
        return 2;
    }

    const SuiteSpec* spec = nullptr;
    for (size_t i = 0; i < kSuiteCount; ++i) {
        if (suiteId == kSuites[i].id) { spec = &kSuites[i]; break; }
    }
    if (spec == nullptr) {
        std::fprintf(stderr, "bench: 未知套件 %s\n", suiteId.c_str());
        return 2;
    }

    const int32_t repeats = (repeatsOverride > 0) ? repeatsOverride : spec->repeats;
    const int32_t warmup  = (warmupOverride  > 0) ? warmupOverride : spec->warmup;

    std::vector<double> samples;
    samples.reserve(static_cast<size_t>(repeats));
    double coldMs = 0.0;
    RepeatOut first;
    RepeatOut last;
    bool detStable = true;
    bool haveFirst = false;

    for (int32_t r = 0; r < warmup + repeats; ++r) {
        /* 预热轮**不批处理**（单次迭代）⇒ `cold_ms` 是真正的「首触页」读数；
           计时轮按 `inner` 批处理 ⇒ 一个样本 = inner 次迭代的归一化耗时。 */
        const int32_t inner = (r < warmup) ? 1 : spec->inner;
        double totalMs = 0.0;
        RepeatOut o;
        for (int32_t it = 0; it < inner; ++it) {
            RepeatOut oi;
            const int32_t rc = RunOne(*spec, &oi);
            if (rc != XF_OK) {
                std::fprintf(stderr, "bench: 套件 %s 第 %d 轮失败：%s\n",
                             spec->id, static_cast<int>(r), StatusName(oi.status));
                return 3;
            }
            totalMs += oi.metricMs;
            o = oi;
        }
        o.metricMs = totalMs / static_cast<double>(inner);
        if (r < warmup) {
            coldMs = o.metricMs;   // 冷读数：只报告、不判定（17 篇 §4.2）
            continue;
        }
        samples.push_back(o.metricMs);
        if (!haveFirst) {
            first = o;
            haveFirst = true;
        } else {
            if (o.iters != first.iters ||
                o.factorNums != first.factorNums ||
                o.factorBytes != first.factorBytes ||
                !SameBits(o.residRel, first.residRel) ||
                !SameBits(o.relMaxDiff, first.relMaxDiff)) {
                detStable = false;
            }
        }
        last = o;
    }

    const Stats st = ComputeStats(samples);

    /* 峰值内存：优先进程 RSS 高水位；取不到则退到 Arena 已用峰值（**口径显式标注**） */
    const char* basis = "unavailable";
    size_t peak = ReadPeakResidentBytes(&basis);
    if (peak == 0) {
        peak = last.arenaPeak;
        basis = "arena_peak";
    }

    const int64_t n = static_cast<int64_t>(spec->k) * spec->k * spec->k;

    std::printf("suite=%s metric=%s best_ms=%.4f median_ms=%.4f cold_ms=%.4f stddev_pct=%.3f "
                "samples=%d inner=%d warmup=%d peak_bytes=%zu peak_basis=%s "
                "arena_peak_bytes=%zu n=%lld target_n=%lld target_gap=%lld target_status=%s "
                "t_build_ms=%.4f t_precond_ms=%.4f t_solve_ms=%.4f "
                "det_stable=%d status=%s",
                spec->id, MetricNameOf(spec->kind), st.best, st.median, coldMs, st.stddevPct,
                static_cast<int>(repeats), static_cast<int>(spec->inner),
                static_cast<int>(warmup), peak, basis, last.arenaPeak,
                static_cast<long long>(n), static_cast<long long>(spec->targetN),
                static_cast<long long>(spec->targetN / n), spec->targetStatus,
                last.tBuildMs, last.tPrecondMs, last.tSolveMs,
                detStable ? 1 : 0, StatusName(last.status));

    if (last.iters >= 0) {
        std::printf(" iters=%d resid_rel=%.6e", static_cast<int>(last.iters), last.residRel);
    }
    if (last.factorNums >= 0) {
        std::printf(" factor_nums=%lld factor_bytes=%lld",
                    static_cast<long long>(last.factorNums),
                    static_cast<long long>(last.factorBytes));
    }
    if (spec->kind == Kind::Compare) {
        std::printf(" rel_max_diff=%.6e", last.relMaxDiff);
    }
    std::printf("\n");
    return 0;
}
