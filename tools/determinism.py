#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/determinism.py
#  模块:   tools / gate（G8 确定性门禁）
#  职责:   G8「确定性」门禁：同一输入在 **1/2/4/8 线程**、**重复 N 次**、
#          **两个独立进程**、**不同域划分** 四种条件下 ⇒ 被测 L2 入口的
#          **输出缓冲逐位相同**；出现任何逐位差异即判红
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个工具**：`txt/XF/01_工程与代码规范.md §3` 的门禁表承诺了
#      G8 ⇒ `tools/determinism.py`，而该文件**一直不存在** ⇒ CI 上这一门禁
#      **根本没有跑**，却看上去"门禁全过"。这正是 XF 最在意的那类**假绿**
#      （`txt/XF/24_安全与稳健性设计.md §8`）：门禁表上的名字不等于门禁。
#      `txt/XF/19_开发路线图与里程碑.md` 的 S1 退出条件 **1.7**（「确定性：
#      1/2/4/8 线程结果逐位一致」）至今没有**任何**门禁在看。
#
#      **XF 的头号技术主张就是确定性**（`23 篇 §2`）：同一输入 + 任意线程数
#      ⇒ 逐位相同的输出；归约顺序**不得**依赖调度（按域号升序、层内按行号
#      升序**串行**折叠）。代价是确定性模式下峰值并行效率低 5–15%，
#      XF 明确选确定性。⇒ 本工具就是这条主张的**可执行形态**。
#
#      **本工具查什么**（四条不变性，逐条独立判据）：
#          I1 线程数不变性  同一入口在 1/2/4/8 个**并发执行器线程**下跑同一
#                          输入 ⇒ 每个线程的结果**逐位相同**于串行参考
#          I2 重复不变性    同一输入在同一进程内重复 N 次（默认 100）
#                          ⇒ 每次结果**逐位相同**
#          I3 跨进程不变性  同一输入在**两个独立进程**里跑 ⇒ stdout
#                          **逐字节相同**
#          I4 域划分不变性  同一输入在 1/2/4/8 个装配域下（行→域归属不同、
#                          数值按域分块写入）⇒ 结果**逐位相同**
#
#      **本工具明确不查什么**（写在这里是为了不让"门禁全过"被误读）：
#          ✗ **不查浮点容差内的差异**——本门禁**只比逐位**。数值精度由各单测
#            的容差判据负责（`tests/Unit/**`），把容差搬进门禁会让"同一输入
#            同一结果"这条主张退化成"同一输入大致相同"。
#          ✗ **不查结果是否正确**——正确性由各单测的**独立 oracle**负责
#            （`16 篇 §2` 的"对拍基准是独立的"纪律）。本门禁只问"同输入是否
#            同输出"。
#          ✗ **不查内存安全/数据竞争**——那是 G7（ASan/TSan）的职责。
#          ✗ **不查跨编译器/跨机器一致**——只在本机同一次构建内比。
#          ✗ **不查 XF 内部是否真的开了 N 个线程**——见下面「线程数不变性
#            的真实形态」。
#
#      **线程数不变性的真实形态（重要，勿误读）**：
#          XF 的 `XfPool_ForEach`（`src/Core/Service/Thread.cpp`）目前是
#          **在调用线程直接执行**（不真正并行）⇒ XF **没有**"线程数"参数
#          可传给被测入口 ⇒ "1/2/4/8 线程下的结果"这句话在 XF 当前的实现里
#          **没有直接对应的开关**。
#          ⇒ 故本工具**自己搭一个多线程执行器**（标准库 `std::thread`），
#            把**同一个入口并发地跑 N 次**（每个线程一份独立数据），
#            验证**并发执行下的结果**与串行结果**逐位相同**。
#          ⇒ 这测的是 XF 主张的**真实内核**："结果与执行它的线程数/调度无关"。
#            若 XF 内部存在跨实例共享的可变状态（全局暂存区、全局累加器、
#            哈希序迭代），它会在这里表现为**逐位差异** ⇒ 门禁判红。
#          ⚠ **诚实的边界**：本门禁**不能**证明"XF 内部开 8 线程时结果不变"，
#            因为 XF 内部现在根本不开线程。它证明的是"**并发**执行时结果不变"。
#            等 XF 落地真并行（`XfPool_ForEach` 真 fan-out）后，本门禁的
#            并发执行器即可直接换成"驱动 XF 的真并行域"，判据形态不变。
#
#      **逐位比较的实现形态**（避免"文本格式化掩盖位差异"）：
#          被测入口的**输出缓冲原始字节**由 C++ 侧转成**十六进制**逐字节
#          打印（`DET <case> <mode> <tag> <nbytes> <hex>`），Python 侧把 hex
#          解回 **bytes** 再做**逐字节**比较。
#          ⇒ **不经过任何浮点文本格式化**（`%.17g` 之类）⇒ 位差异不会被
#            四舍五入吃掉；也不存在"散列碰撞"掩盖差异的可能（比的是完整
#            结果字节，不是散列值）。
#
#      **不跑两次 ctest 比输出那种粗粒度做法**（`16 篇 §2` 的纪律）：
#          本工具**直接调用被测函数**（`XfMat_SpMV` / `XfOrder_Create` /
#          `XfPrecond_Apply` / `XfMat_Solve` …）并比较它们的**输出缓冲**，
#          测的是**被测代码**，不是测试脚本。
#
#      **零第三方依赖是硬要求**（`00 篇` 不变式 7）：只用标准库。门禁脚本
#      一旦依赖第三方包，离线环境与最小容器里门禁就会**静默不注册**——
#      CI 显示"门禁通过"而其实一条都没跑，这恰是 XF 最在意的那类假绿。
#
#      **幂等是门禁能常驻的前提**：同一份树重复运行必须输出逐字节相同。故
#      输出里不写时间戳、不写绝对路径、不写"是否重新编译"（那是**状态**，
#      不是**结论**）、不依赖字典遍历顺序（全部显式排序）。
#      ⇒ 编译诊断一律走 **stderr**；**stdout 只有门禁结论**。
#
#      **自证反例是硬要求**（`tools/lint.py` 头注那条纪律）：本工具带
#      `--selftest`：为**每条不变性**准备一个**故意不确定**的样本 ⇒ 工具
#      **必须**抓到它。样本源码以字符串常量写在
#      本文件里（`VIOLATION_SRC`），因此**可复现**；样本**不落进仓库**。
#      ⚠ **反例分两层**（rev2 补齐）：
#        ① **确定性反例**（`viol_i1` / `viol_i2` / `viol_i3` / `viol_i4`）：
#           各**只依赖一个维度**（线程号 / 重复次数 / 进程号 / 域数）⇒
#           门禁可断言「命中目标不变性、且**不**命中其余三条」⇒ **证明
#           四条判据彼此可区分**（不是同一个检查换名字）。**必须**确定性：
#           拿竞态样本做硬断言 = flaky 断言（实测竞态样本的差异条数在
#           287–315 处/轮之间跳）⇒ 门禁自己变成不稳定的东西，比没自证更糟。
#        ② **真实竞态反例**（`viol_racy`）：无锁共享累加器 ⇒ 浮点归约
#           顺序随调度变化 ⇒ 这才是 XF 最怕的形态。对它**只断言「抓到过」**，
#           不锁定条数。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/contextlib/hashlib/io/os/pathlib/
#          shutil/subprocess/sys/dataclasses）
#          + 一个 C++20 编译器（g++ / clang++ / $CXX）
#  导出:   main()（CLI：--check / --root / --report / --selftest / --repeats
#          / --threads / --domains / --cc / --workdir / --verbose）
#  不变量: ① 零第三方依赖
#          ② 幂等：同一份树重复运行 **stdout 逐字节相同**
#          ③ **比较基数为 0 时退出码非 0**（什么都没比却显示通过 = 最恶劣的
#             假绿）——按 `tools/deadopts.py` 的同一口径，基数为 0 属
#             「门禁自身不可用」⇒ 退出码 **2**（rev2：由 1 改为 2，见「变更」）
#          ④ 退出码：0 = 通过；1 = 判红（有逐位差异 / 用例执行失败）；
#             2 = 门禁**自身不可用**（编译器缺失 / 编译失败 / 扫描或比较
#             基数为 0 / 参数错）——同样非 0，但**不是**"有逐位差异"，
#             输出里必须写明（CI 需据此区分「代码有问题」与「门禁没跑起来」）
#          ⑤ **只比逐位**，不设任何浮点容差
#  线程:   immutable（工具本身不持有共享可变状态；被测并发由 C++ 侧承担）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G8 门禁补齐：四条不变性 + 自证反例）
#      2026-10-20  rev2  **自证补齐 + 退出码口径对齐**：
#                        ① `--selftest` 改为**逐条不变性**自证：I1/I2/I3/I4
#                           各一条**确定性**反例（`viol_i1`…`viol_i4`），并断言
#                           「I1/I2/I4 的反例**不**命中其余三条」⇒ 证明四条
#                           判据**彼此可区分**；竞态样本（`viol_racy`）降级为
#                           「只断言抓到过」。**未放宽任何判据**。
#                        ② 新增**假绿纪律自证**：源文件基数 / 用例基数为 0 ⇒
#                           退出码非 0（原先只在头注里承诺，自测未验）。
#                        ③ 基数为 0 的退出码由 1 改为 **2**，与 `tools/deadopts.py`
#                           同口径（基数为 0 = 门禁不可用，不是"有逐位差异"）。
#                           ⚠ **这是语义细化，不是放宽**：改前改后都非 0。
#===============================================================================
from __future__ import annotations

import argparse
import contextlib
import hashlib
import io
import os
import pathlib
import shutil
import subprocess
import sys
from dataclasses import dataclass

TOOL_VERSION = "rev1"
TOOL_MARK = "tools/determinism.py"

# ── 被测的 L2 路径（**逐条对应任务的四条要求**）──────────────────────────
#   spmv_sym / spmv_gen   : `src/Linalg/Sparse/Csr.cpp` 的 SpMV
#   spmvt_sym / spmvt_gen : 转置 SpMV（同上，AMG 限制算子底座）
#   order_*               : `src/Linalg/Ordering/Ordering.cpp` 的排序
#   ilu0/iluk/ilut/ic/jacobi: `src/Linalg/Precond/Precond.cpp` 的预条件器施加
#   solve_lu / solve_ldlt : `src/Linalg/Solve/Solve.cpp` 的直解
#
# ⚠ **排序族一律用对称存储**（XF 的存储契约：对称矩阵**只存下三角**，
#   `Sparse.h` rev4 / `Ordering.cpp` 的 `BuildSymGraph` 注释都这么写）。
#   `order_amd_gen` 是**唯一**用全存储的排序用例：实测在全存储矩阵上
#   `RCM/ND/NDS` 恒返 `XF_LINALG_ORDER_REJECT`（**既有缺陷**，非本门禁
#   的问题，详见 `docs/DEFECTS/evidence/determinism_selftest.md` §6）。
CASES: tuple = (
    "spmv_sym", "spmv_gen", "spmvt_sym", "spmvt_gen",
    "order_amd_sym", "order_amde_sym", "order_colamd_sym",
    "order_rcm_sym", "order_nd_sym", "order_nds_sym", "order_amd_gen",
    "ilu0_gen", "ilu0_sym", "iluk_gen", "ilut_gen", "ic_sym", "jacobi_gen",
    "solve_lu_gen", "solve_ldlt_sym",
)

THREAD_COUNTS: tuple = (1, 2, 4, 8)
REPEAT_COUNT = 100
DOMAIN_COUNTS: tuple = (1, 2, 4, 8)

# ── 编译旗串 ─────────────────────────────────────────────────────────────
# ⚠ `-fno-fast-math`：**默认**就不开，但显式写出来是为了让"本门禁比的是
#   逐位"这件事在旗串层面也成立（fast-math 会允许重排浮点归约）。
# ⚠ `-ffp-contract=off`：GCC/Clang 默认 `-ffp-contract=fast` ⇒ 允许把
#   `a*b+c` 融成 FMA。**同一个表达式在不同上下文里可能被融也可能不被融**
#   ⇒ 位差异。关掉它，门禁的"逐位"口径才是源码级的、可审计的。
# ⚠ `-O1`：与项目 dev 构型同一档；`-O0` 会让 XF 的断言路径与 dev 构型
#   差别过大，`-O3/LTO` 会让编译时间不可接受（门禁要在 CI 里常驻）。
COMMON_FLAGS: tuple = (
    "-std=c++20", "-O1", "-fno-fast-math", "-ffp-contract=off",
    "-fno-omit-frame-pointer",
)
HARNESS_WARN_FLAGS: tuple = ("-Wall", "-Wextra")


# =============================================================================
# C++ 探针（被测入口的逐位指纹产出器）
# =============================================================================
HARNESS_SRC = r'''
//=== xf_det_harness.cpp ====================================================
//  由 tools/determinism.py 生成——**不要手改**（重跑工具即被覆盖）。
//
//  角色：XF L2 被测入口的**逐位指纹**产出器。
//  契约：
//    · 每条记录一行：`DET <case> <mode> <tag> <nbytes> <hex>`
//      `<hex>` 是结果缓冲**原始字节**的十六进制（**不是**格式化后的十进制
//      文本）⇒ Python 侧比的是**完整结果字节**。
//    · stdout 必须**逐字节确定**：无指针、无时间戳、无随机数、无浮点打印。
//      ⇒ 跨进程不变性（I3）才有意义。
//    · 退出码：0 = 正常；2 = 参数错；3 = **用例执行失败**（状态码非 OK）
//      —— 3 必须与 0 严格区分，否则"用例失败"会被当成"通过"（假绿）。
//=== ======================================================================
#include "XF/Core/Mem.h"
#include "XF/Core/Handle.h"
#include "XF/Core/Field.h"
#include "XF/Core/Status.h"
#include "XF/Linalg/Sparse.h"
#include "XF/Linalg/Oper.h"
#include "XF/Linalg/Ordering.h"
#include "XF/Linalg/Precond.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

// ── 句柄槽位 ─────────────────────────────────────────────────────────────
// ⚠ `XfOrdering` / `XfPrecond` 在公共头里只有**前向声明**（不完整类型），
//   调用方无法声明对象；契约形态是「调用方自备指针槽 + 指针进出」，实现
//   按字节写入槽位（与 `tests/Unit/Linalg/TestOrdering.cpp` 的 `OrdSlot`、
//   `TestPrecond.cpp` 的 `PrecondSlot` 同款做法）。
struct OrdSlot {
    void* p = nullptr;
    XfOrdering* As() { return static_cast<XfOrdering*>(static_cast<void*>(&p)); }
};
struct PreSlot {
    void* p = nullptr;
    XfPrecond* As() { return static_cast<XfPrecond*>(static_cast<void*>(&p)); }
};

// ── 场句柄槽位计数器 ─────────────────────────────────────────────────────
// ⚠ 每次绑定用**不重复**的槽位号：L0 的场登记表按句柄键索引，同一键重复
//   绑定会**覆盖**登记（上一轮的解绑会把新一轮的数据一起摘掉）。
uint32_t g_slotSeq = 0;
uint32_t NextFieldSlot()
{
    g_slotSeq += 1;
    return 1000u + (g_slotSeq % 2000u);
}

// ── 原始字节累积 ─────────────────────────────────────────────────────────
void AppendBytes(std::vector<uint8_t>& out, const void* p, size_t n)
{
    const uint8_t* b = static_cast<const uint8_t*>(p);
    out.insert(out.end(), b, b + n);
}

std::string ToHex(const std::vector<uint8_t>& b)
{
    static const char* kHex = "0123456789abcdef";
    std::string s;
    s.resize(b.size() * 2);
    for (size_t i = 0; i < b.size(); ++i) {
        s[2 * i] = kHex[(b[i] >> 4) & 0x0Fu];
        s[2 * i + 1] = kHex[b[i] & 0x0Fu];
    }
    return s;
}

// ── 5 点 Laplacian 的 CSR ────────────────────────────────────────────────
struct Csr {
    std::vector<int64_t> rowPtr;
    std::vector<int32_t> colIdx;
    std::vector<double>  val;
};

int32_t Node(int32_t k, int32_t i, int32_t j) { return j * k + i; }

/// k×k 网格的 5 点 Laplacian。
/// @param symStorage 真 = 只存下三角（`XF_MAT_SYMMETRIC` 的存储契约）；
///                    假 = 存全矩阵（`XF_MAT_GENERAL`）。
/// ⚠ 对角恒 4.0、邻接 −1.0 ⇒ 严格对角占优且行和 < 0 ⇒ SPD，故对称存储
///   那一半也是 SPD 算子（LDLT 路径需要）。
/// ⚠ 行内列索引**必须升序**（`Sparse.h` 的存储契约），故显式排序。
Csr MakeLaplacian(int32_t k, bool symStorage)
{
    Csr c;
    c.rowPtr.push_back(0);
    for (int32_t j = 0; j < k; ++j) {
        for (int32_t i = 0; i < k; ++i) {
            std::vector<std::pair<int32_t, double> > row;
            if (j > 0) { row.push_back(std::make_pair(Node(k, i, j - 1), -1.0)); }
            if (i > 0) { row.push_back(std::make_pair(Node(k, i - 1, j), -1.0)); }
            row.push_back(std::make_pair(Node(k, i, j), 4.0));
            if (!symStorage) {
                if (i + 1 < k) { row.push_back(std::make_pair(Node(k, i + 1, j), -1.0)); }
                if (j + 1 < k) { row.push_back(std::make_pair(Node(k, i, j + 1), -1.0)); }
            }
            std::sort(row.begin(), row.end(),
                      [](const std::pair<int32_t, double>& a,
                         const std::pair<int32_t, double>& b) { return a.first < b.first; });
            for (size_t t = 0; t < row.size(); ++t) {
                c.colIdx.push_back(row[t].first);
                c.val.push_back(row[t].second);
            }
            c.rowPtr.push_back(static_cast<int64_t>(c.colIdx.size()));
        }
    }
    return c;
}

// ── 确定性向量 ───────────────────────────────────────────────────────────
// ⚠ **刻意不用 RNG**：RNG 的种子与调用次序是新的不可复现来源
//   （`Oper.h` 的对称性抽样已因同一理由改成固定散列）。
double Sample(int64_t i) { return 1.0 + static_cast<double>((i * 37) % 23) * 0.125; }

// ── 一次算例的全部对象 ───────────────────────────────────────────────────
struct Ctx {
    XfArena* arena = nullptr;
    XfMat    mat = XF_HANDLE_NULL;
    XfField  hx = XF_HANDLE_NULL;   // 输入：SpMV 的 x / 预条件器的 r / 求解的 b
    XfField  hy = XF_HANDLE_NULL;   // 输出：SpMV 的 y / 求解的 x
    XfField  hz = XF_HANDLE_NULL;   // 预条件器的 z
    std::vector<double> xbuf, ybuf, zbuf;
    int64_t  n = 0;
};

void DestroyCtx(Ctx& c)
{
    if (c.mat != XF_HANDLE_NULL) { XfMat_Destroy(c.mat); c.mat = XF_HANDLE_NULL; }
    if (c.hx != XF_HANDLE_NULL) { XfField_UnbindData(c.hx); c.hx = XF_HANDLE_NULL; }
    if (c.hy != XF_HANDLE_NULL) { XfField_UnbindData(c.hy); c.hy = XF_HANDLE_NULL; }
    if (c.hz != XF_HANDLE_NULL) { XfField_UnbindData(c.hz); c.hz = XF_HANDLE_NULL; }
    if (c.arena != nullptr) { XfArena_Destroy(c.arena); c.arena = nullptr; }
}

/// 造一个算例上下文。
/// @param domains  装配域数（域划分不变性用它）。
/// @param byDomain 真 = 数值**按域分块写入**（模拟"每域只装配自己的行"）。
bool BuildCtx(Ctx& c, int32_t k, bool symStorage, int domains, bool byDomain,
              std::string& err)
{
    const Csr csr = MakeLaplacian(k, symStorage);
    c.n = static_cast<int64_t>(k) * static_cast<int64_t>(k);

    if (XfArena_Create(1u << 21, &c.arena) != XF_OK) {
        err = "XfArena_Create 失败";
        return false;
    }

    // 行 → 域归属：**连续分块**（域 d 拥有 [d*n/D, (d+1)*n/D)）
    std::vector<int32_t> owner(static_cast<size_t>(c.n), 0);
    for (int64_t i = 0; i < c.n; ++i) {
        owner[static_cast<size_t>(i)] =
            static_cast<int32_t>((i * static_cast<int64_t>(domains)) / c.n);
    }

    XfMatDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    desc.structSize = static_cast<int32_t>(sizeof(XfMatDesc));
    desc.symmetry = symStorage ? XF_MAT_SYMMETRIC : XF_MAT_GENERAL;
    desc.valueKind = XF_VALUE_F64;
    desc.rowNums = c.n;
    desc.rowPtrNums = c.n + 1;
    desc.colIdxNums = static_cast<int64_t>(csr.colIdx.size());
    desc.rowPtr = csr.rowPtr.data();
    desc.colIdx = csr.colIdx.data();
    desc.domainNums = static_cast<int64_t>(domains);
    desc.rowOwner = owner.data();

    XfStatus st = XfMat_CreatePattern(c.arena, &desc, &c.mat);
    if (st != XF_OK) {
        err = "XfMat_CreatePattern 失败 st=" + std::to_string(static_cast<int>(st));
        return false;
    }

    void* data = nullptr;
    st = XfMat_Data(c.mat, &data);
    if (st != XF_OK) {
        err = "XfMat_Data 失败 st=" + std::to_string(static_cast<int>(st));
        return false;
    }
    double* v = static_cast<double*>(data);

    if (byDomain) {
        // **按域分块写**：域 d 只写自己那些行；域号升序。
        for (int d = 0; d < domains; ++d) {
            for (int64_t r = 0; r < c.n; ++r) {
                if (owner[static_cast<size_t>(r)] != d) { continue; }
                const int64_t b = csr.rowPtr[static_cast<size_t>(r)];
                const int64_t e = csr.rowPtr[static_cast<size_t>(r) + 1];
                for (int64_t t = b; t < e; ++t) { v[t] = csr.val[static_cast<size_t>(t)]; }
            }
        }
    } else {
        for (size_t t = 0; t < csr.val.size(); ++t) { v[t] = csr.val[t]; }
    }

    // 装配记账：**域号升序**（XF 的归约顺序约定）
    for (int d = 0; d < domains; ++d) {
        st = XfMat_Assemble(c.mat, d);
        if (st != XF_OK) {
            err = "XfMat_Assemble 失败 st=" + std::to_string(static_cast<int>(st));
            return false;
        }
    }

    c.xbuf.assign(static_cast<size_t>(c.n), 0.0);
    c.ybuf.assign(static_cast<size_t>(c.n), 0.0);
    c.zbuf.assign(static_cast<size_t>(c.n), 0.0);
    for (int64_t i = 0; i < c.n; ++i) { c.xbuf[static_cast<size_t>(i)] = Sample(i); }

    c.hx = XF_MAKE_HANDLE(1u, NextFieldSlot(), 1u);
    c.hy = XF_MAKE_HANDLE(1u, NextFieldSlot(), 1u);
    c.hz = XF_MAKE_HANDLE(1u, NextFieldSlot(), 1u);
    if (XfField_BindData(c.hx, c.xbuf.data(), c.n, XF_VALUE_F64) != XF_OK) {
        err = "XfField_BindData(x) 失败"; return false;
    }
    if (XfField_BindData(c.hy, c.ybuf.data(), c.n, XF_VALUE_F64) != XF_OK) {
        err = "XfField_BindData(y) 失败"; return false;
    }
    if (XfField_BindData(c.hz, c.zbuf.data(), c.n, XF_VALUE_F64) != XF_OK) {
        err = "XfField_BindData(z) 失败"; return false;
    }
    return true;
}

// ── 算例表 ───────────────────────────────────────────────────────────────
enum { MAT_SYM = 0, MAT_GEN = 1 };
enum { OP_SPMV = 0, OP_SPMVT = 1, OP_ORDER = 2, OP_PRECOND = 3, OP_SOLVE = 4 };

struct CaseDef {
    const char* name;
    int         mat;
    int         op;
    int         aux;
};

const CaseDef kCases[] = {
    { "spmv_sym",        MAT_SYM, OP_SPMV,    0 },
    { "spmv_gen",        MAT_GEN, OP_SPMV,    0 },
    { "spmvt_sym",       MAT_SYM, OP_SPMVT,   0 },
    { "spmvt_gen",       MAT_GEN, OP_SPMVT,   0 },
    { "order_amd_sym",   MAT_SYM, OP_ORDER,   XF_ORDER_AMD },
    { "order_amde_sym",  MAT_SYM, OP_ORDER,   XF_ORDER_AMDE },
    { "order_colamd_sym",MAT_SYM, OP_ORDER,   XF_ORDER_COLAMD },
    { "order_rcm_sym",   MAT_SYM, OP_ORDER,   XF_ORDER_RCM },
    { "order_nd_sym",    MAT_SYM, OP_ORDER,   XF_ORDER_ND },
    { "order_nds_sym",   MAT_SYM, OP_ORDER,   XF_ORDER_NDS },
    { "order_amd_gen",   MAT_GEN, OP_ORDER,   XF_ORDER_AMD },
    { "ilu0_gen",        MAT_GEN, OP_PRECOND, XF_PRECOND_ILU0 },
    { "ilu0_sym",        MAT_SYM, OP_PRECOND, XF_PRECOND_ILU0 },
    { "iluk_gen",        MAT_GEN, OP_PRECOND, XF_PRECOND_ILUK },
    { "ilut_gen",        MAT_GEN, OP_PRECOND, XF_PRECOND_ILUT },
    { "ic_sym",          MAT_SYM, OP_PRECOND, XF_PRECOND_IC },
    { "jacobi_gen",      MAT_GEN, OP_PRECOND, XF_PRECOND_JACOBI },
    { "solve_lu_gen",    MAT_GEN, OP_SOLVE,   XF_DIRECT_LU },
    { "solve_ldlt_sym",  MAT_SYM, OP_SOLVE,   XF_DIRECT_LDLT },
};
const int kCaseCount = static_cast<int>(sizeof(kCases) / sizeof(kCases[0]));

const CaseDef* FindCase(const std::string& name)
{
    for (int i = 0; i < kCaseCount; ++i) {
        if (name == kCases[i].name) { return &kCases[i]; }
    }
    return nullptr;
}

// ── 单个算例的计算（**直接调用被测函数**）────────────────────────────────
bool Compute(const CaseDef& cd, Ctx& c, std::vector<uint8_t>& out, std::string& err)
{
    XfStatus st = XF_OK;
    switch (cd.op) {
    case OP_SPMV:
        st = XfMat_SpMV(c.mat, c.hx, c.hy, 1.5, -0.25);
        if (st != XF_OK) { err = "XfMat_SpMV st=" + std::to_string(static_cast<int>(st)); return false; }
        AppendBytes(out, c.ybuf.data(), static_cast<size_t>(c.n) * sizeof(double));
        break;
    case OP_SPMVT:
        st = XfMat_SpMVTranspose(c.mat, c.hx, c.hy, 1.5, -0.25);
        if (st != XF_OK) { err = "XfMat_SpMVTranspose st=" + std::to_string(static_cast<int>(st)); return false; }
        AppendBytes(out, c.ybuf.data(), static_cast<size_t>(c.n) * sizeof(double));
        break;
    case OP_ORDER: {
        XfOrderingOpts opts;
        std::memset(&opts, 0, sizeof(opts));
        opts.structSize = static_cast<int32_t>(sizeof(opts));
        std::vector<int32_t> ext;
        if (cd.aux == XF_ORDER_AMDE) {
            // 确定性外部度（**不用 RNG**）
            ext.assign(static_cast<size_t>(c.n), 0);
            for (int64_t i = 0; i < c.n; ++i) {
                ext[static_cast<size_t>(i)] = static_cast<int32_t>((i * 7 + 3) % 11);
            }
            opts.externalDeg = ext.data();
            opts.externalDegNums = static_cast<int32_t>(c.n);
        }
        OrdSlot slot;
        st = XfOrder_Create(c.arena, c.mat, static_cast<XfOrderingKind>(cd.aux), &opts, slot.As());
        if (st != XF_OK) { err = "XfOrder_Create st=" + std::to_string(static_cast<int>(st)); return false; }
        const int32_t* perm = nullptr;
        const int32_t* inv = nullptr;
        st = XfOrder_AskPerm(slot.As(), &perm, &inv);
        if (st != XF_OK || perm == nullptr || inv == nullptr) {
            err = "XfOrder_AskPerm st=" + std::to_string(static_cast<int>(st));
            return false;
        }
        // 置换 + 逆置换的**原始字节**（比指纹更强：指纹只是 64 位滚动散列）
        AppendBytes(out, perm, static_cast<size_t>(c.n) * sizeof(int32_t));
        AppendBytes(out, inv, static_cast<size_t>(c.n) * sizeof(int32_t));
        break;
    }
    case OP_PRECOND: {
        XfPrecondOpts po;
        std::memset(&po, 0, sizeof(po));
        po.structSize = static_cast<int32_t>(sizeof(po));
        po.kind = static_cast<XfPrecondKind>(cd.aux);
        po.iluFill = 2;
        po.iluDropL = 1e-12;
        po.iluDropU = 1e-12;
        PreSlot slot;
        st = XfPrecond_Create(c.arena, c.mat, &po, slot.As());
        if (st == XF_LINALG_PRECOND_APPLIC) {
            /* ⚠ **γ 门（对称声明 + ILU 族 ⇒ 构造期拒绝；D-08 裁定 33 ③ /
             *   裁定 34）**：`ilu0_sym` 这一格的矩阵**声明**为对称 ⇒ ILU0
             *   在构造期被拒 ⇒ **拒绝本身也是确定性结果** ⇒ 记录状态码并
             *   返回（参与逐字节比较），**不是**探针错误。
             *   ⚠ **门禁强度不变**：该格仍参与「线程数 / 重复 / 跨进程 /
             *   域数」四组逐字节比较，只是比的内容从"施加结果"变成
             *   "拒绝状态码"⇒ 拒得稳不稳照样被门禁盯着。*/
            const int32_t code = static_cast<int32_t>(st);
            AppendBytes(out, &code, sizeof(code));
            break;
        }
        if (st != XF_OK) { err = "XfPrecond_Create st=" + std::to_string(static_cast<int>(st)); return false; }
        st = XfPrecond_Apply(slot.As(), c.hx, c.hz);
        if (st != XF_OK) { err = "XfPrecond_Apply st=" + std::to_string(static_cast<int>(st)); return false; }
        AppendBytes(out, c.zbuf.data(), static_cast<size_t>(c.n) * sizeof(double));
        break;
    }
    case OP_SOLVE: {
        XfSolverOpts so;
        std::memset(&so, 0, sizeof(so));
        so.structSize = static_cast<int32_t>(sizeof(so));
        so.kind = static_cast<XfSolverKind>(cd.aux);
        XfSolveReport rep;
        std::memset(&rep, 0, sizeof(rep));
        st = XfMat_Solve(c.mat, c.hx, c.hy, &so, &rep);
        if (st != XF_OK) { err = "XfMat_Solve st=" + std::to_string(static_cast<int>(st)); return false; }
        AppendBytes(out, c.ybuf.data(), static_cast<size_t>(c.n) * sizeof(double));
        break;
    }
    default:
        err = "未知算例类别";
        return false;
    }
    return true;
}

void Emit(const char* name, const char* mode, const std::string& tag,
          const std::vector<uint8_t>& bytes)
{
    std::printf("DET %s %s %s %llu %s\n", name, mode, tag.c_str(),
                static_cast<unsigned long long>(bytes.size()), ToHex(bytes).c_str());
    std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv)
{
    const int32_t kGridK = 12;             // 12×12 ⇒ n = 144
    std::string cname;
    std::string mode = "serial";
    int n = 1;
    int domains = 1;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* next = nullptr;
        if (i + 1 < argc) { next = argv[i + 1]; }
        if (a == "--case") {
            if (next == nullptr) { std::fprintf(stderr, "缺参数：--case\n"); return 2; }
            cname = next; ++i;
        } else if (a == "--mode") {
            if (next == nullptr) { std::fprintf(stderr, "缺参数：--mode\n"); return 2; }
            mode = next; ++i;
        } else if (a == "--n") {
            if (next == nullptr) { std::fprintf(stderr, "缺参数：--n\n"); return 2; }
            n = std::atoi(next); ++i;
        } else if (a == "--domains") {
            if (next == nullptr) { std::fprintf(stderr, "缺参数：--domains\n"); return 2; }
            domains = std::atoi(next); ++i;
        } else {
            std::fprintf(stderr, "未知参数：%s\n", argv[i]);
            return 2;
        }
    }
    if (cname.empty()) { std::fprintf(stderr, "缺 --case\n"); return 2; }

    const CaseDef* cd = FindCase(cname);
    if (cd == nullptr) { std::fprintf(stderr, "未知算例：%s\n", cname.c_str()); return 2; }

    const bool sym = (cd->mat == MAT_SYM);
    std::printf("META grid_k=%d n=%d\n", static_cast<int>(kGridK), kGridK * kGridK);
    std::fflush(stdout);

    std::string err;
    std::vector<uint8_t> out;

    if (mode == "serial") {
        Ctx c;
        if (!BuildCtx(c, kGridK, sym, 1, false, err)) {
            std::fprintf(stderr, "%s: %s\n", cd->name, err.c_str());
            return 3;
        }
        if (!Compute(*cd, c, out, err)) {
            std::fprintf(stderr, "%s: %s\n", cd->name, err.c_str());
            return 3;
        }
        Emit(cd->name, "serial", "ref", out);
        DestroyCtx(c);
        return 0;
    }

    if (mode == "repeat") {
        if (n < 1) { std::fprintf(stderr, "--n 必须 ≥ 1\n"); return 2; }
        for (int r = 0; r < n; ++r) {
            Ctx c;
            out.clear();
            if (!BuildCtx(c, kGridK, sym, 1, false, err) ||
                !Compute(*cd, c, out, err)) {
                std::fprintf(stderr, "%s: %s\n", cd->name, err.c_str());
                return 3;
            }
            Emit(cd->name, "repeat", "r" + std::to_string(r), out);
            DestroyCtx(c);
        }
        return 0;
    }

    if (mode == "domain") {
        if (domains < 1) { std::fprintf(stderr, "--domains 必须 ≥ 1\n"); return 2; }
        Ctx c;
        out.clear();
        if (!BuildCtx(c, kGridK, sym, domains, true, err) ||
            !Compute(*cd, c, out, err)) {
            std::fprintf(stderr, "%s: %s\n", cd->name, err.c_str());
            return 3;
        }
        Emit(cd->name, "domain", "d" + std::to_string(domains), out);
        DestroyCtx(c);
        return 0;
    }

    if (mode == "threads") {
        if (n < 1) { std::fprintf(stderr, "--n 必须 ≥ 1\n"); return 2; }
        // ⚠ **主线程串行建对象**：XF 的矩阵槽位表是**全局无锁**的
        //   （`src/Linalg/Sparse/Csr.cpp` 的 `Table()`）⇒ 并发建矩阵是数据
        //   竞争。XF 的契约是「不同矩阵可被不同线程并发求解」⇒
        //   **建的并发、算的并发**才是被测的那件事。
        std::vector<Ctx> ctxs(static_cast<size_t>(n));
        std::vector<std::string> errs(static_cast<size_t>(n));
        std::vector<std::vector<uint8_t> > outs(static_cast<size_t>(n));
        for (int t = 0; t < n; ++t) {
            if (!BuildCtx(ctxs[static_cast<size_t>(t)], kGridK, sym, 1, false,
                          errs[static_cast<size_t>(t)])) {
                std::fprintf(stderr, "%s: 建上下文失败：%s\n", cd->name,
                             errs[static_cast<size_t>(t)].c_str());
                return 3;
            }
        }
        std::vector<std::thread> th;
        th.reserve(static_cast<size_t>(n));
        for (int t = 0; t < n; ++t) {
            th.push_back(std::thread([cd, &ctxs, &outs, &errs, t]() {
                outs[static_cast<size_t>(t)].clear();
                (void)Compute(*cd, ctxs[static_cast<size_t>(t)],
                              outs[static_cast<size_t>(t)], errs[static_cast<size_t>(t)]);
            }));
        }
        for (size_t t = 0; t < th.size(); ++t) { th[t].join(); }
        // ⚠ **按索引顺序输出**（不是按完成顺序）⇒ stdout 逐字节确定
        for (int t = 0; t < n; ++t) {
            if (!errs[static_cast<size_t>(t)].empty()) {
                std::fprintf(stderr, "%s: 线程 %d 失败：%s\n", cd->name, t,
                             errs[static_cast<size_t>(t)].c_str());
                return 3;
            }
            Emit(cd->name, "threads", "t" + std::to_string(t),
                 outs[static_cast<size_t>(t)]);
        }
        for (int t = 0; t < n; ++t) { DestroyCtx(ctxs[static_cast<size_t>(t)]); }
        return 0;
    }

    std::fprintf(stderr, "未知模式：%s\n", mode.c_str());
    return 2;
}
'''


# =============================================================================
# C++ 违规样本（自证反例用）
# =============================================================================
VIOLATION_SRC = r'''
//=== xf_det_violation.cpp =================================================
//  由 tools/determinism.py 生成——**不要手改**。
//
//  角色：**故意不确定**的样本（自证反例）。它**不链接 XF**，只复现 XF 最
//  怕的那种形态：**结果依赖执行它的环境**（线程数 / 重复次数 / 进程 / 域划分）。
//
//  样本分**五种**，各破一条不变性（详见下面 `ViolKind` 处的说明）：
//    viol_i1   结果依赖**线程号**      ⇒ 破「线程数不变性」（I1）
//    viol_i2   结果依赖**重复次数**    ⇒ 破「重复不变性」（I2）
//    viol_i3   结果依赖**进程号(PID)** ⇒ 破「跨进程不变性」（I3）
//    viol_i4   结果依赖**域数**        ⇒ 破「域划分不变性」（I4）
//    viol_racy 无锁共享累加器          ⇒ 归约顺序随调度变化（XF 最怕的真实形态）
//
//  ⚠ **前四条是确定性的**：viol_i1 / viol_i2 / viol_i4 各**只依赖一个维度**
//    ⇒ 门禁可断言「命中目标不变性、且**不**命中其余三条」⇒ 证明四条判据
//      **彼此可区分**；viol_i3 只能靠**进程本地量**（PID）⇒ 它必然同时命中
//      I1/I4（这两条的参考值也取自另一个进程）——这是门禁的**结构性质**，
//      已写进证据文档，不是缺陷。
//
//  viol_racy 的违规点（**故意**）：
//    1. N 个线程把各自的局部和**无锁地**累加进**同一个共享 double**
//       ⇒ 归约顺序由 OS 调度决定 ⇒ 结果逐位不确定。
//    2. 数值取 {1.0, 2^53} 交替：1.0 在 2^53 的 ulp 之下 ⇒ **被吸收**与否
//       取决于累加顺序 ⇒ 顺序一变，**位模式**就变（这是经典的可交换性
//       破缺，不是"看起来差不多"的差异）。
//    3. 共享变量声明为 `volatile` ⇒ 编译器不得把它留在寄存器里 ⇒ 数据
//       竞争**真的**发生在内存上（否则优化器会把竞争消掉，样本就不违规了）。
//    ⚠ **它的差异条数随调度变化**（实测 287–315 处/轮）⇒ 门禁对它**只断言
//      「抓到过」**，不锁定条数（否则门禁自己就 flaky 了）。
//
//  CLI 与真探针**完全一致** ⇒ 门禁可以用**同一套比较逻辑**跑它 ⇒
//  "工具能抓到它"这句话才是可证的。
//=== ======================================================================
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>   // `getpid`（进程本地量）——POSIX；工具已用 `-lpthread`，非跨平台

namespace {

/// 进程号（**进程本地量** ⇒ 两个独立进程必不同 ⇒ 跨进程不变性反例的载荷）。
int32_t GetPid()
{
    return static_cast<int32_t>(getpid());
}

// ⚠ **故意不加锁**的共享累加器（`volatile` 保证每次都真的访存）。
volatile double g_acc = 0.0;

// ── 违规类型表 ───────────────────────────────────────────────────────────
//  ⚠ **每条不变性一条独立的、确定性的反例**（`tools/lint.py` 头注那条纪律：
//    「任何一条规则的『新增即红』承诺，都必须有一条能触发它的反例」）。
//  ⚠ **为什么不能只靠「无锁竞态」一个样本**：竞态样本的差异数**随调度变化**
//    （实测 287–315 处/轮）⇒ 用它断言「某条不变性必被命中」= **flaky 断言**
//    ⇒ 门禁自己变成不稳定的东西，比没有自证更糟。
//    ⇒ 这里给 I1/I2/I4 各准备一个**只依赖该一个维度**的确定性反例
//      （⇒ 可断言「命中目标不变性、且**不**命中其余三条」⇒ 证明四条判据
//        **彼此可区分**，不是同一个检查换名字）；
//      I3（跨进程）只能用**进程本地量**（PID）⇒ 它天然同时命中 I1/I4
//      （这两条的参考值也取自另一个进程）——这一结构性质写进证据文档。
enum ViolKind {
    VK_I1 = 0,     // 结果依赖**线程号** ⇒ 线程数不变性被破
    VK_I2 = 1,     // 结果依赖**重复次数** ⇒ 重复不变性被破
    VK_I3 = 2,     // 结果依赖**进程号** ⇒ 跨进程不变性被破
    VK_I4 = 3,     // 结果依赖**域数** ⇒ 域划分不变性被破
    VK_RACY = 4,   // 无锁共享累加器 ⇒ 归约顺序随调度变化（XF 最怕的真实形态）
    VK_NONE = -1
};

struct ViolDef {
    const char* name;
    int         kind;
};

const ViolDef kViols[] = {
    { "viol_i1",   VK_I1 },
    { "viol_i2",   VK_I2 },
    { "viol_i3",   VK_I3 },
    { "viol_i4",   VK_I4 },
    { "viol_racy", VK_RACY },
};
const int kViolCount = static_cast<int>(sizeof(kViols) / sizeof(kViols[0]));

int32_t ViolKindOf(const std::string& name)
{
    for (int i = 0; i < kViolCount; ++i) {
        if (name == kViols[i].name) { return kViols[i].kind; }
    }
    return VK_NONE;
}

/// 一次**故意不确定**的归约。
void RacyFold(int payload, int nThreads)
{
    const int reps = 24;
    std::vector<std::thread> th;
    th.reserve(static_cast<size_t>(nThreads));
    for (int t = 0; t < nThreads; ++t) {
        th.push_back(std::thread([payload, t, reps]() {
            for (int r = 0; r < reps; ++r) {
                // 载荷：1.0 与 2^53 交替（1.0 会被吸收 ⇒ 顺序敏感）
                g_acc += ((r + t + payload) % 2 == 0) ? 1.0 : 9007199254740992.0;
                std::this_thread::yield();
                g_acc += ((r + t + payload) % 2 == 0) ? 9007199254740992.0 : 1.0;
                std::this_thread::yield();
            }
        }));
    }
    for (size_t t = 0; t < th.size(); ++t) { th[t].join(); }
}

std::string ToHex(const std::vector<uint8_t>& b)
{
    static const char* kHex = "0123456789abcdef";
    std::string s;
    s.resize(b.size() * 2);
    for (size_t i = 0; i < b.size(); ++i) {
        s[2 * i] = kHex[(b[i] >> 4) & 0x0Fu];
        s[2 * i + 1] = kHex[b[i] & 0x0Fu];
    }
    return s;
}

void Emit(const char* name, const char* mode, const std::string& tag,
          const std::vector<uint8_t>& bytes)
{
    std::printf("DET %s %s %s %llu %s\n", name, mode, tag.c_str(),
                static_cast<unsigned long long>(bytes.size()), ToHex(bytes).c_str());
    std::fflush(stdout);
}

std::vector<uint8_t> ResultBytes(double v)
{
    std::vector<uint8_t> out(8);
    std::memcpy(out.data(), &v, 8);
    return out;
}

// ── 各不变性的确定性载荷 ─────────────────────────────────────────────────
//  契约：每个反例**只依赖它要破的那一个维度** ⇒ 于是可以断言
//  「命中目标不变性、且**不**命中其余三条」⇒ 证明四条判据**彼此可区分**。
//  （I3 例外：进程本地量必然也影响与「另一个进程取的参考值」的比较。）
double SerialValue(int32_t kind)
{
    if (kind == VK_I3) { return static_cast<double>(GetPid()); }
    if (kind == VK_RACY) { g_acc = 0.0; RacyFold(0, 4); return g_acc; }
    return 0.0;
}

double ThreadValue(int32_t kind, int t)
{
    if (kind == VK_I1) { return static_cast<double>(t); }
    if (kind == VK_RACY) {
        // **故意不加锁**的每线程累加器（`volatile` 保证每次都真的访存 ⇒
        // 竞争真的发生在内存上，否则优化器会把竞争消掉、样本就不违规了）。
        static volatile double local = 0.0;
        local = 0.0;
        const int reps = 24;
        for (int r = 0; r < reps; ++r) {
            local += ((r + t) % 2 == 0) ? 1.0 : 9007199254740992.0;
            std::this_thread::yield();
            local += ((r + t) % 2 == 0) ? 9007199254740992.0 : 1.0;
            std::this_thread::yield();
        }
        return local;
    }
    return 0.0;
}

double RepeatValue(int32_t kind, int r)
{
    if (kind == VK_I2) { return static_cast<double>(r); }
    if (kind == VK_RACY) { g_acc = 0.0; RacyFold(r, 4); return g_acc; }
    return 0.0;
}

double DomainValue(int32_t kind, int d)
{
    if (kind == VK_I4) { return static_cast<double>(d); }
    if (kind == VK_RACY) { g_acc = 0.0; RacyFold(d, 4); return g_acc; }
    return 0.0;
}

}  // namespace

int main(int argc, char** argv)
{
    std::string cname;
    std::string mode = "serial";
    int n = 1;
    int domains = 1;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* next = (i + 1 < argc) ? argv[i + 1] : nullptr;
        if (a == "--case") {
            if (next == nullptr) { std::fprintf(stderr, "缺参数：--case\n"); return 2; }
            cname = next; ++i;
        } else if (a == "--mode") {
            if (next == nullptr) { std::fprintf(stderr, "缺参数：--mode\n"); return 2; }
            mode = next; ++i;
        } else if (a == "--n") {
            if (next == nullptr) { std::fprintf(stderr, "缺参数：--n\n"); return 2; }
            n = std::atoi(next); ++i;
        } else if (a == "--domains") {
            if (next == nullptr) { std::fprintf(stderr, "缺参数：--domains\n"); return 2; }
            domains = std::atoi(next); ++i;
        } else {
            std::fprintf(stderr, "未知参数：%s\n", argv[i]);
            return 2;
        }
    }
    if (cname.empty()) { std::fprintf(stderr, "缺 --case\n"); return 2; }
    const int32_t kind = ViolKindOf(cname);
    if (kind == VK_NONE) { std::fprintf(stderr, "未知算例：%s\n", cname.c_str()); return 2; }

    std::printf("META grid_k=12 n=144\n");
    std::fflush(stdout);

    if (mode == "serial") {
        Emit(cname.c_str(), "serial", "ref", ResultBytes(SerialValue(kind)));
        return 0;
    }
    if (mode == "repeat") {
        if (n < 1) { std::fprintf(stderr, "--n 必须 ≥ 1\n"); return 2; }
        for (int r = 0; r < n; ++r) {
            Emit(cname.c_str(), "repeat", "r" + std::to_string(r),
                 ResultBytes(RepeatValue(kind, r)));
        }
        return 0;
    }
    if (mode == "domain") {
        if (domains < 1) { std::fprintf(stderr, "--domains 必须 ≥ 1\n"); return 2; }
        Emit(cname.c_str(), "domain", "d" + std::to_string(domains),
             ResultBytes(DomainValue(kind, domains)));
        return 0;
    }
    if (mode == "threads") {
        if (n < 1) { std::fprintf(stderr, "--n 必须 ≥ 1\n"); return 2; }
        std::vector<std::thread> th;
        std::vector<double> vals(static_cast<size_t>(n), 0.0);
        for (int t = 0; t < n; ++t) {
            th.push_back(std::thread([kind, t, &vals]() {
                vals[static_cast<size_t>(t)] = ThreadValue(kind, t);
            }));
        }
        for (size_t t = 0; t < th.size(); ++t) { th[t].join(); }
        for (int t = 0; t < n; ++t) {
            Emit(cname.c_str(), "threads", "t" + std::to_string(t),
                 ResultBytes(vals[static_cast<size_t>(t)]));
        }
        return 0;
    }
    std::fprintf(stderr, "未知模式：%s\n", mode.c_str());
    return 2;
}
'''


# =============================================================================
# 编译
# =============================================================================
def find_compiler(explicit: str | None) -> str:
    """找 C++ 编译器：显式指定 > $CXX > g++ / clang++ / c++。"""
    cands: list = []
    if explicit:
        cands.append(explicit)
    env_cxx = os.environ.get("CXX")
    if env_cxx:
        cands.append(env_cxx)
    cands += ["g++", "clang++", "c++"]
    for c in cands:
        found = shutil.which(c)
        if found:
            return found
    return ""


# ⚠ **点名的源文件**（**必须存在**）：搬家 / 改名 ⇒ **显式点名报出**（修法⑤）
#   ⇒ 不再「静默消失」⇒ 门禁不会带着**残缺的**被测集还装作通过。
XF_NAMED_SOURCES = ("Linalg/Sparse/Csr.cpp",
                    "Linalg/Oper/Oper.cpp",
                    "Linalg/Ordering/Ordering.cpp",
                    "Linalg/Precond/Precond.cpp",
                    # ⚠ `PrecondRaw.cpp` 必须同列：探针**自建**可执行文件 ⇒ 漏了它 ⇒
                    #   `Precond.cpp` 里的 `XfPrecondRaw_*` 引用**链接失败** ⇒ 症状是
                    #   「探针编译/链接报错」而**不是**「逐位差异」⇒ 归因时极易误判（裁定 147）。
                    "Linalg/Precond/PrecondRaw.cpp",
                    "Linalg/Solve/Solve.cpp",
                    "Linalg/Backend/Stub.cpp")
# ⚠ **点名的目录**（**必须存在**）：整类消失 ⇒ 同样**显式点名报出**。
XF_NAMED_DIRS = ("Core/Service", "Math")


def xf_sources(root: pathlib.Path) -> list:
    """被测 L2 路径 + 其依赖的 L0/L1 实现（**只编译本门禁要用的那些**）。

    ⚠ **缺项不再静默**（修法⑤）：清单里点名的文件 / 目录不见了 ⇒ 由
      `xf_missing_sources` **逐项点名报出**并让门禁判红（退出码 2）⇒ 不再
      「静默从清单里消失 ⇒ 带着残缺的被测集照样跑」。
      本函数**仍只返回存在的文件**（语义不变），缺项检查在 `xf_missing_sources`。
    """
    srcs = sorted((root / "src" / "Core" / "Service").glob("*.cpp"))
    math_dir = root / "src" / "Math"
    if math_dir.is_dir():
        srcs += sorted(math_dir.rglob("*.cpp"))
    for rel in XF_NAMED_SOURCES:
        srcs.append(root / "src" / rel)
    return [s for s in srcs if s.is_file()]


def xf_missing_sources(root: pathlib.Path) -> list:
    """**点名报出**清单里缺失的源文件 / 目录（修法⑤：缺项不再静默吞掉）。

    返回 `[(类别, 仓库相对路径)]`：
      · `("文件", "src/Linalg/Sparse/Csr.cpp")` —— 点名的源文件不见了；
      · `("目录", "src/Core/Service")` —— 点名的目录不见了（整类消失）。
    ⚠ **为什么必须点名**：清单少一个文件 ⇒ 探针**少编一个 TU** ⇒ 症状是
      「编译 / 链接失败」（退出码 2）**或**「覆盖变窄却照样绿」⇒ 归因时极易
      误判 ⇒ 修法⑤：**缺项先说清楚是谁缺**。
    ⚠ **静态量**：只看当前树的文件是否存在 ⇒ 同树必同解（不依赖时间 / 顺序）。
    """
    missing: list = []
    for rel in XF_NAMED_SOURCES:
        if not (root / "src" / rel).is_file():
            missing.append(("文件", f"src/{rel}"))
    for rel in XF_NAMED_DIRS:
        if not (root / "src" / rel).is_dir():
            missing.append(("目录", f"src/{rel}"))
    return missing


def _digest(paths: list, cc: str) -> str:
    h = hashlib.sha256()
    h.update(cc.encode("utf-8"))
    h.update("|".join(COMMON_FLAGS).encode("utf-8"))
    for p in paths:
        h.update(p.name.encode("utf-8"))
        try:
            h.update(p.read_bytes())
        except OSError:
            h.update(b"<unreadable>")
    return h.hexdigest()


def compile_probe(root: pathlib.Path, workdir: pathlib.Path, name: str,
                  source_text: str, extra_sources: list, cc: str,
                  verbose: bool) -> tuple:
    """把探针编成可执行文件。

    返回 (可执行文件路径, 是否已编译)。**产物一律落在 `build/` 之下**
    （gitignored）⇒ 仓库根不会留下任何 `.o`。
    """
    workdir.mkdir(parents=True, exist_ok=True)
    src_path = workdir / f"{name}.cpp"
    src_path.write_text(source_text, encoding="utf-8", newline="\n")
    bin_path = workdir / name
    stamp_path = workdir / f"{name}.stamp"

    watched = [src_path] + list(extra_sources)
    stamp = _digest(watched, cc)
    if bin_path.exists() and stamp_path.exists():
        try:
            if stamp_path.read_text(encoding="utf-8").strip() == stamp:
                return bin_path, False
        except OSError:
            pass

    cmd = [cc, *COMMON_FLAGS, *HARNESS_WARN_FLAGS,
           "-I", str(root / "include"),
           "-I", str(root / "src"),
           "-I", str(root / "src" / "Linalg"),
           "-o", str(bin_path), str(src_path)]
    cmd += [str(s) for s in extra_sources]
    cmd.append("-lpthread")
    try:
        proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    except OSError as exc:
        return None, f"编译器无法启动：{exc}"
    if proc.stdout:
        sys.stderr.write(proc.stdout)
    if proc.stderr:
        sys.stderr.write(proc.stderr)
    if proc.returncode != 0:
        return None, f"编译失败（退出码 {proc.returncode}）"
    try:
        stamp_path.write_text(stamp + "\n", encoding="utf-8", newline="\n")
    except OSError:
        pass
    if verbose:
        sys.stderr.write(f"determinism: 已编译 {bin_path}\n")
    return bin_path, False


# =============================================================================
# 跑探针 + 比较
# =============================================================================
@dataclass
class Record:
    case: str
    mode: str
    tag: str
    data: bytes


@dataclass
class Finding:
    case: str
    invariance: str
    detail: str

    @property
    def code(self) -> str:
        """判据编号：I1 / I2 / I3 / I4；参考值本身取不到 ⇒ `REF`。"""
        head = self.invariance[:2]
        return head if head in ("I1", "I2", "I3", "I4") else "REF"

    def render(self) -> str:
        return f"  ✘ {self.case} / {self.invariance}：{self.detail}"


def parse_records(stdout: bytes) -> tuple:
    """解析探针 stdout ⇒ (记录列表, META 字典)。"""
    records: list = []
    meta: dict = {}
    for line in stdout.decode("ascii", errors="replace").splitlines():
        if line.startswith("META "):
            for kv in line[5:].split():
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    meta[k] = v
            continue
        if not line.startswith("DET "):
            continue
        parts = line.split(" ")
        if len(parts) != 6:
            raise ValueError(f"探针记录行格式异常：{line[:120]}")
        nbytes = int(parts[4])
        data = bytes.fromhex(parts[5])
        if len(data) != nbytes:
            raise ValueError(f"探针记录长度不符：声明 {nbytes} B，实得 {len(data)} B")
        records.append(Record(parts[1], parts[2], parts[3], data))
    return records, meta


def first_diff(a: bytes, b: bytes) -> int:
    """第一个不同的字节下标；完全相同返回 −1。"""
    n = min(len(a), len(b))
    for i in range(n):
        if a[i] != b[i]:
            return i
    return n if len(a) != len(b) else -1


def run_probe(binary: pathlib.Path, case: str, mode: str, n: int = 1,
              domains: int = 1) -> tuple:
    """跑一次探针 ⇒ (stdout 原始字节, 记录列表, 失败信息)。"""
    cmd = [str(binary), "--case", case, "--mode", mode,
           "--n", str(n), "--domains", str(domains)]
    try:
        proc = subprocess.run(cmd, capture_output=True)
    except OSError as exc:
        return b"", [], f"探针无法启动：{exc}"
    if proc.returncode != 0:
        err = proc.stderr.decode("utf-8", errors="replace").strip()
        return proc.stdout, [], f"探针退出码 {proc.returncode}：{err[:300]}"
    try:
        records, _ = parse_records(proc.stdout)
    except ValueError as exc:
        return proc.stdout, [], f"探针输出解析失败：{exc}"
    return proc.stdout, records, ""


@dataclass
class CaseOutcome:
    case: str
    ok: dict = None          # 四条不变性各自的结果
    notes: list = None       # 逐条说明
    findings: list = None
    ref_len: int = 0


def run_suite(binary: pathlib.Path, cases: tuple, threads: tuple,
              repeats: int, domains: tuple) -> tuple:
    """跑完整门禁 ⇒ (发现列表, 逐用例结果, 比较总次数)。"""
    findings: list = []
    outcomes: list = []
    total_cmp = 0

    for case in cases:
        res = CaseOutcome(case=case, ok={}, notes=[], findings=[])
        res.ok = {"I1": True, "I2": True, "I3": True, "I4": True}

        # ── 串行参考 ────────────────────────────────────────────────────
        out0, recs0, err = run_probe(binary, case, "serial")
        if err:
            res.ok = {k: False for k in res.ok}
            res.notes.append(f"串行参考失败：{err}")
            res.findings.append(Finding(case, "参考", err))
            findings.extend(res.findings)
            outcomes.append(res)
            continue
        if len(recs0) != 1:
            res.ok = {k: False for k in res.ok}
            msg = f"串行参考记录数异常：{len(recs0)}（应为 1）"
            res.notes.append(msg)
            res.findings.append(Finding(case, "参考", msg))
            findings.extend(res.findings)
            outcomes.append(res)
            continue
        ref = recs0[0].data
        res.ref_len = len(ref)

        # ── I1 线程数不变性 ─────────────────────────────────────────────
        for t in threads:
            _, recs, err = run_probe(binary, case, "threads", n=t)
            if err:
                res.ok["I1"] = False
                msg = f"线程 {t} 执行失败：{err}"
                res.notes.append(msg)
                res.findings.append(Finding(case, "I1 线程数不变性", msg))
                continue
            if len(recs) != t:
                res.ok["I1"] = False
                msg = f"线程 {t} 的记录数异常：{len(recs)}（应为 {t}）"
                res.notes.append(msg)
                res.findings.append(Finding(case, "I1 线程数不变性", msg))
                continue
            for rec in recs:
                total_cmp += 1
                off = first_diff(ref, rec.data)
                if off >= 0:
                    res.ok["I1"] = False
                    msg = (f"线程 {t} 的 {rec.tag} 与串行参考**逐位不同**："
                           f"首个差异在字节 {off}（参考 {len(ref)} B，"
                           f"本次 {len(rec.data)} B）")
                    res.notes.append(msg)
                    res.findings.append(Finding(case, "I1 线程数不变性", msg))

        # ── I2 重复不变性 ───────────────────────────────────────────────
        _, recs, err = run_probe(binary, case, "repeat", n=repeats)
        if err:
            res.ok["I2"] = False
            msg = f"重复执行失败：{err}"
            res.notes.append(msg)
            res.findings.append(Finding(case, "I2 重复不变性", msg))
        else:
            if len(recs) != repeats:
                res.ok["I2"] = False
                msg = f"重复 {repeats} 次的记录数异常：{len(recs)}"
                res.notes.append(msg)
                res.findings.append(Finding(case, "I2 重复不变性", msg))
            for rec in recs:
                total_cmp += 1
                off = first_diff(ref, rec.data)
                if off >= 0:
                    res.ok["I2"] = False
                    msg = (f"第 {rec.tag} 次重复与首次**逐位不同**："
                           f"首个差异在字节 {off}")
                    res.notes.append(msg)
                    res.findings.append(Finding(case, "I2 重复不变性", msg))

        # ── I3 跨进程不变性（**stdout 逐字节**）────────────────────────
        outA, recsA, err = run_probe(binary, case, "serial")
        if err:
            res.ok["I3"] = False
            msg = f"跨进程第二跑失败：{err}"
            res.notes.append(msg)
            res.findings.append(Finding(case, "I3 跨进程不变性", msg))
        else:
            total_cmp += 1
            off = first_diff(out0, outA)
            if off >= 0:
                res.ok["I3"] = False
                msg = (f"两个独立进程的 stdout **逐字节不同**："
                       f"首个差异在字节 {off}（{len(out0)} B vs {len(outA)} B）")
                res.notes.append(msg)
                res.findings.append(Finding(case, "I3 跨进程不变性", msg))
            elif len(recsA) != 1:
                res.ok["I3"] = False
                msg = f"跨进程第二跑的记录数异常：{len(recsA)}"
                res.notes.append(msg)
                res.findings.append(Finding(case, "I3 跨进程不变性", msg))

        # ── I4 域划分不变性 ─────────────────────────────────────────────
        for d in domains:
            _, recs, err = run_probe(binary, case, "domain", domains=d)
            if err:
                res.ok["I4"] = False
                msg = f"域数 {d} 执行失败：{err}"
                res.notes.append(msg)
                res.findings.append(Finding(case, "I4 域划分不变性", msg))
                continue
            if len(recs) != 1:
                res.ok["I4"] = False
                msg = f"域数 {d} 的记录数异常：{len(recs)}（应为 1）"
                res.notes.append(msg)
                res.findings.append(Finding(case, "I4 域划分不变性", msg))
                continue
            total_cmp += 1
            off = first_diff(ref, recs[0].data)
            if off >= 0:
                res.ok["I4"] = False
                msg = (f"域数 {d} 与串行参考**逐位不同**："
                       f"首个差异在字节 {off}")
                res.notes.append(msg)
                res.findings.append(Finding(case, "I4 域划分不变性", msg))

        findings.extend(res.findings)
        outcomes.append(res)

    return findings, outcomes, total_cmp


# =============================================================================
# 报告
# =============================================================================
MARK = {True: "同", False: "异"}


def print_report(outcomes: list, total_cmp: int, threads: tuple, repeats: int,
                 domains: tuple, cases: tuple, meta: dict) -> None:
    print("determinism: G8 确定性门禁（**逐位比较**；不查浮点容差内的差异）")
    grid = meta.get("grid_k", "?")
    n = meta.get("n", "?")
    print(f"determinism:   网格        {grid}×{grid}（n={n}）5 点 Laplacian")
    print(f"determinism:   用例        {len(cases)} 个")
    print(f"determinism:   线程数      {', '.join(str(t) for t in threads)}")
    print(f"determinism:   重复        {repeats} 次")
    print(f"determinism:   域数        {', '.join(str(d) for d in domains)}")
    print(f"determinism:   比较次数    {total_cmp}（全部为**逐字节**比较）")
    for res in outcomes:
        ok = res.ok
        print(f"  {res.case:<14} 参考 {res.ref_len:>6} B | "
              f"线程数[{','.join(str(t) for t in threads)}]={MARK[ok['I1']]} | "
              f"重复[{repeats}]={MARK[ok['I2']]} | "
              f"跨进程={MARK[ok['I3']]} | "
              f"域数[{','.join(str(d) for d in domains)}]={MARK[ok['I4']]}")


# =============================================================================
# 自测（反例自证）
# =============================================================================
#: 每条不变性一条**确定性**反例（样本内置于 `VIOLATION_SRC`）。
#: ⚠ 刻意**不用**竞态样本做硬断言：竞态样本的差异条数随调度变化
#:   （实测 287–315 处/轮）⇒ 拿它断言「某条不变性必被命中」= flaky 断言。
#:   ⇒ 竞态样本只断言「抓到过」；逐条硬断言交给下面这四条确定性反例。
VIOLATION_TARGETS: tuple = (
    ("viol_i1", "I1"),   # 结果依赖线程号
    ("viol_i2", "I2"),   # 结果依赖重复次数
    ("viol_i3", "I3"),   # 结果依赖进程号
    ("viol_i4", "I4"),   # 结果依赖域数
)

#: `viol_i3` 之外的确定性反例**只依赖一个维度** ⇒ 其余三条不变性必须安静。
#: ⇒ 断言「命中目标、且不命中其余」= 证明四条判据**彼此可区分**。
#: ⚠ `viol_i3` 例外：进程本地量必然也影响与「另一个进程取的参考值」的比较
#:   （I1/I4 的参考值也取自另一个进程）⇒ 这三条同时命中是**结构性质**。
ISOLATED_TARGETS: tuple = ("I1", "I2", "I4")


def selftest(root: pathlib.Path, workdir: pathlib.Path, cc: str,
             verbose: bool) -> int:
    """造违规样本 ⇒ 工具**必须**抓到它；再跑真样本 ⇒ 必须**不**报。

    ⚠ 关键：违规样本走的是**门禁自己的比较逻辑**（`run_suite`）⇒
      "工具能抓到它"这句话是**可证的**，而不是"另一个脚本说它抓到了"。

    覆盖四件事：
      ① **正例**：真探针 ⇒ 0 差异、退出码 0（工具不过灵敏）；
      ② **逐条不变性**：I1/I2/I3/I4 各有一条**确定性**反例 ⇒ 必须被判红；
         且 I1/I2/I4 的反例**不得**命中其余三条 ⇒ 四条判据彼此可区分；
      ③ **真实竞态**：无锁共享累加器 ⇒ 必须被抓到（条数随调度变化，只断言
         「抓到过」）；
      ④ **假绿纪律**：源文件基数为 0 / 用例基数为 0 ⇒ 退出码非 0；
      ④-B **缺项点名**（修法⑤）：清单里点名的源文件不见 ⇒ **点名报出**它
           ⇒ 退出码 2（不是「静默从清单里消失」）；
      ⑤ **比较器单测**：差 1 bit 必报、同字节必不报。
    """
    print("determinism --selftest: 反例自测（违规样本 vs 正例样本）")
    print(f"determinism --selftest: 样本源码内置于 {TOOL_MARK}（可复现）；"
          "样本只落在 build/ 之下，不进仓库")

    real_bin, err = compile_probe(root, workdir, "xf_det_harness", HARNESS_SRC,
                                  xf_sources(root), cc, verbose)
    if real_bin is None:
        print(f"determinism --selftest: ✘ 编译真探针失败：{err}", file=sys.stderr)
        return 2
    viol_bin, err = compile_probe(root, workdir, "xf_det_violation", VIOLATION_SRC,
                                  [], cc, verbose)
    if viol_bin is None:
        print(f"determinism --selftest: ✘ 编译违规样本失败：{err}", file=sys.stderr)
        return 2

    ok = True

    # ── ① 正例：真探针 ⇒ 必须无差异 ──────────────────────────────────────
    real_findings, _, real_cmp = run_suite(real_bin, CASES, THREAD_COUNTS,
                                           REPEAT_COUNT, DOMAIN_COUNTS)
    print(f"determinism --selftest: 正例（真探针）比较 {real_cmp} 次，"
          f"差异 {len(real_findings)} 处")
    for f in real_findings:
        print(f"  {f.render()}")
    if real_findings:
        print("determinism --selftest: ✘ 正例本应 0 差异（工具过灵敏）",
              file=sys.stderr)
        ok = False

    # ── ② 逐条不变性：每条一条确定性反例 ⇒ 必须被判红 ───────────────────
    for case, code in VIOLATION_TARGETS:
        findings, _, cmp_ = run_suite(viol_bin, (case,), THREAD_COUNTS,
                                      8, DOMAIN_COUNTS)
        hit = sorted({f.code for f in findings})
        print(f"determinism --selftest: 反例 {case} ⇒ 比较 {cmp_} 次，"
              f"差异 {len(findings)} 处，命中不变性 {hit}")
        if code not in hit:
            print(f"determinism --selftest: ✘ 反例 {case} **未命中** {code}"
                  f" ⇒ {code} 这条判据视为**未验证**", file=sys.stderr)
            ok = False
        if code in ISOLATED_TARGETS:
            noise = [c for c in ("I1", "I2", "I3", "I4")
                     if c != code and c in hit]
            if noise:
                print(f"determinism --selftest: ✘ 反例 {case} 只应命中 {code}，"
                      f"却也命中了 {noise} ⇒ 四条判据不可区分",
                      file=sys.stderr)
                ok = False

    # ── ③ 真实竞态样本：差异条数随调度变化 ⇒ 只断言「抓到过」 ───────────
    racy_findings, _, racy_cmp = run_suite(viol_bin, ("viol_racy",),
                                            THREAD_COUNTS, 8, DOMAIN_COUNTS)
    print(f"determinism --selftest: 反例 viol_racy（无锁共享累加器）比较 "
          f"{racy_cmp} 次，差异 {len(racy_findings)} 处"
          f"（条数随调度变化 ⇒ 只断言「抓到过」，不锁定条数）")
    if not racy_findings:
        print("determinism --selftest: ✘ 竞态样本**未被抓到** ⇒ "
              "本门禁的检出能力视为**未验证**", file=sys.stderr)
        ok = False

    # ── ④ 假绿纪律自证：基数为 0 ⇒ 必须判红（退出码非 0）─────────────────
    empty_root = workdir / "_selftest_empty_root"
    empty_root.mkdir(parents=True, exist_ok=True)
    buf = io.StringIO()
    with contextlib.redirect_stderr(buf):
        code_empty = run_gate(empty_root, workdir / "_selftest_empty", cc,
                              THREAD_COUNTS, 8, DOMAIN_COUNTS, CASES, False)
    print(f"determinism --selftest: 源文件基数为 0 ⇒ 退出码 {code_empty}"
          f"（应非 0：扫了 0 个待测实现不是「通过」）")
    if code_empty == 0:
        print("determinism --selftest: ✘ 源文件基数为 0 却未判红（假绿）",
              file=sys.stderr)
        ok = False
    with contextlib.redirect_stderr(buf):
        # ⚠ 用**真 root**（有源文件）⇒ 才能走到「用例基数为 0」那一支；
        #   该支在编译探针**之前**返回 ⇒ 不会触发编译。
        code_nocase = run_gate(root, workdir / "_selftest_empty", cc,
                               THREAD_COUNTS, 8, DOMAIN_COUNTS, (), False)
    print(f"determinism --selftest: 用例基数为 0 ⇒ 退出码 {code_nocase}"
          f"（应非 0：什么都没比却显示通过不是「通过」）")
    if code_nocase == 0:
        print("determinism --selftest: ✘ 用例基数为 0 却未判红（假绿）",
              file=sys.stderr)
        ok = False

    # ── ④-B **缺项点名**自证（修法⑤）──────────────────────────────────────
    #   造一棵「**只缺一个点名文件**」的合成树 ⇒ 门禁必须**点名报出**它
    #   ⇒ **不许**静默从清单里消失（那会让门禁带着**残缺的**被测集照样跑，
    #   症状只剩「探针编译失败」⇒ 归因极易误判）。
    miss_root = workdir / "_selftest_missing_src"
    for rel in XF_NAMED_DIRS:
        (miss_root / "src" / rel).mkdir(parents=True, exist_ok=True)
    for rel in XF_NAMED_SOURCES:
        p = miss_root / "src" / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text("", encoding="utf-8")
    dropped = XF_NAMED_SOURCES[1]
    (miss_root / "src" / dropped).unlink()
    buf2 = io.StringIO()
    with contextlib.redirect_stderr(buf2):
        code_miss = run_gate(miss_root, workdir / "_selftest_empty", cc,
                             THREAD_COUNTS, 8, DOMAIN_COUNTS, CASES, False)
    msg_miss = buf2.getvalue()
    print(f"determinism --selftest: 清单缺项（`src/{dropped}` 不见）⇒ 退出码 "
          f"{code_miss}（应 2：门禁不可用）")
    if code_miss != 2:
        print("determinism --selftest: ✘ 清单缺项未判红（假绿：残缺被测集照样跑）",
              file=sys.stderr)
        ok = False
    if f"src/{dropped}" not in msg_miss:
        print("determinism --selftest: ✘ 清单缺项**未被点名报出**（静默吞掉 ⇒ "
              "只剩误导性的症状）", file=sys.stderr)
        ok = False

    # ── ⑤ 比较器自证：差 1 bit 必报、同字节必不报（**确定性的那一半**）──
    a = bytes(range(256))
    b = bytearray(a)
    b[137] ^= 0x01
    if first_diff(a, bytes(b)) != 137:
        print("determinism --selftest: ✘ 比较器自证失败（差 1 bit 未报出）",
              file=sys.stderr)
        ok = False
    if first_diff(a, a) != -1:
        print("determinism --selftest: ✘ 比较器自证失败（同字节误报）",
              file=sys.stderr)
        ok = False
    if ok:
        print("determinism --selftest: 比较器自证 ✓（差 1 bit 报出、同字节不报）")

    print("determinism --selftest: 逐条不变性自证 ⇒ I1/I2/I3/I4 各有"
          "一条**确定性**反例，且 I1/I2/I4 的反例**只**命中目标"
          "（⇒ 四条判据彼此可区分）")
    print("determinism --selftest: "
          f"{'通过' if ok else '失败'}（每条规则都有能触发它的反例）")
    return 0 if ok else 1


# =============================================================================
# 主流程
# =============================================================================
def run_gate(root: pathlib.Path, workdir: pathlib.Path, cc: str,
             threads: tuple, repeats: int, domains: tuple, cases: tuple,
             verbose: bool) -> int:
    sources = xf_sources(root)
    missing = xf_missing_sources(root)
    if missing:
        # ⚠ **修法⑤：缺项 ⇒ 点名报出 ⇒ 判红**（退出码 2 = 门禁不可用）。
        #   ⚠ **不是**「探针编译失败」（那个症状会把人引向**编译器**，
        #   而真实原因是**清单缺项** ⇒ 归因极易误判）。
        print("determinism: **点名清单有缺项**（源文件被搬家 / 改名 ⇒ 门禁不可用，"
              "退出码 2）—— 逐项点名：", file=sys.stderr)
        for kind, rel in missing:
            print(f"determinism:   ✘ 缺{kind}：`{rel}`（清单里点名的它不见了）",
                  file=sys.stderr)
        print("determinism: ⚠ 缺项**不静默**：带着残缺的被测集跑 ⇒ 症状会被误判成"
              "「逐位差异」或「探针编译失败」⇒ 请同步更新 `tools/determinism.py` "
              "的源清单（`XF_NAMED_SOURCES` / `XF_NAMED_DIRS`）", file=sys.stderr)
        return 2
    if len(sources) == 0:
        print("determinism: 源文件基数为 0 —— 未找到任何待测实现（门禁不可用，退出码 2）",
              file=sys.stderr)
        return 2
    if len(cases) == 0:
        print("determinism: 用例基数为 0 —— 什么都没比却显示通过（门禁不可用，退出码 2）",
              file=sys.stderr)
        return 2

    binary, err = compile_probe(root, workdir, "xf_det_harness", HARNESS_SRC,
                                 sources, cc, verbose)
    if binary is None:
        print(f"determinism: ✘ 工具故障（不是逐位差异）：编译探针失败：{err}",
              file=sys.stderr)
        return 2

    findings, outcomes, total_cmp = run_suite(binary, cases, threads, repeats, domains)

    meta: dict = {}
    if outcomes:
        _, meta = parse_records(
            run_probe(binary, cases[0], "serial")[0] or b"")

    if total_cmp == 0:
        print("determinism: 比较基数为 0 —— 什么都没比却显示通过（门禁不可用，退出码 2）",
              file=sys.stderr)
        return 2

    print_report(outcomes, total_cmp, threads, repeats, domains, cases, meta)
    if findings:
        print(f"determinism: 发现 {len(findings)} 处**逐位差异**：")
        for f in findings:
            print(f.render())
        print("determinism: 判红（G8 确定性不成立：同一输入出现了不同的逐位结果）")
        return 1
    print("determinism: 判绿（四条不变性全部成立：线程数 / 重复 / 跨进程 / 域划分）")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G8：确定性门禁（逐位比较；1/2/4/8 线程 · 重复 · 跨进程 · 域划分）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true",
                    help="只校验（**默认行为**：本工具从不改源码）")
    ap.add_argument("--report", action="store_true",
                    help="逐用例打印比对明细（**默认已打印**；此开关保留兼容）")
    ap.add_argument("--selftest", action="store_true",
                    help="跑反例自测：造违规样本 ⇒ 工具必须抓到它")
    ap.add_argument("--repeats", type=int, default=REPEAT_COUNT,
                    help=f"重复不变性的次数（默认 {REPEAT_COUNT}）")
    ap.add_argument("--threads", default=",".join(str(t) for t in THREAD_COUNTS),
                    help="线程数列表（默认 1,2,4,8）")
    ap.add_argument("--domains", default=",".join(str(d) for d in DOMAIN_COUNTS),
                    help="域数列表（默认 1,2,4,8）")
    ap.add_argument("--cc", default=None, help="C++ 编译器（默认 $CXX 或 g++/clang++）")
    ap.add_argument("--workdir", default=None,
                    help="编译产物目录（默认 <root>/build/determinism）")
    ap.add_argument("--verbose", action="store_true", help="打印编译诊断")
    args = ap.parse_args()

    if hasattr(sys.stdout, "reconfigure"):
        try:
            sys.stdout.reconfigure(encoding="utf-8")
            sys.stderr.reconfigure(encoding="utf-8")
        except Exception:       # pragma: no cover —— 老解释器没有该接口
            pass

    root = pathlib.Path(args.root).resolve()
    workdir = (pathlib.Path(args.workdir).resolve() if args.workdir
               else root / "build" / "determinism")

    cc = find_compiler(args.cc)
    if not cc:
        print("determinism: ✘ 工具故障（不是逐位差异）：找不到 C++ 编译器"
              "（试 --cc / $CXX / g++ / clang++）", file=sys.stderr)
        return 2

    def parse_int_list(text: str) -> tuple:
        out = []
        for part in text.split(","):
            part = part.strip()
            if not part:
                continue
            v = int(part)
            if v < 1:
                raise ValueError(f"取值必须 ≥ 1：{part}")
            out.append(v)
        return tuple(out)

    try:
        threads = parse_int_list(args.threads)
        domains = parse_int_list(args.domains)
    except ValueError as exc:
        print(f"determinism: 参数错：{exc}", file=sys.stderr)
        return 2
    if not threads or not domains or args.repeats < 1:
        print("determinism: 参数错：线程数/域数/重复次数均须 ≥ 1", file=sys.stderr)
        return 2

    if args.selftest:
        err = selftest_root_error(root)
        if err:
            print(err, file=sys.stderr)
            return 2
        return selftest(root, workdir, cc, args.verbose)
    return run_gate(root, workdir, cc, threads, args.repeats, domains, CASES,
                    args.verbose)


# ── `--root` 前置校验（**只**服务于 `--selftest` 分支）─────────────────────
# ⚠ **为什么放在 `main()` 之后**：本文件的行号被 `docs/DEFECTS/**` 与
#   `tests/CMakeLists.txt` 引用（如 `determinism.py:1614-1616` ⇒ `root` 决定
#   编译产物目录与探针的 `-I`）⇒ ⇒ 新增代码必须落在**最后一行引用之后**
#   （XF 纪律：行号是移动靶）。
def selftest_root_error(root: pathlib.Path) -> str:
    """`--root` 前置校验（返回空串 = 通过；否则返回**明确**的报错文案）。

    ⚠ **为什么要有这一道**（裁定 235 · 批 2）：`--selftest` 缺 `--root` 时，
      旧行为报的是「编译探针失败：XF/Core/Mem.h: No such file or directory」
      ⇒ **像环境坏** ⇒ 归因极易误判（实测踩到：ctest 的默认工作目录是
      `build/dev/tests` ⇒ `root` 落到那里）。⇒ ⇒ 改成明确报「`--root`
      未给或给错」。
      ⚠ **不是**放宽判据：判据一字未动，只是**症状**说真话。
    """
    if (root / "include" / "XF").is_dir():
        return ""
    return ("determinism: ✘ `--root` 未给或给错："
            f"{root} 不是仓库根（缺 include/XF）⇒ 本自测不成立"
            "（这不是真缺陷：请显式给 `--root <仓库根>`）")


if __name__ == "__main__":
    sys.exit(main())
