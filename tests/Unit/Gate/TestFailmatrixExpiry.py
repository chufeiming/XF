#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestFailmatrixExpiry.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   G14 失败矩阵门禁（`tools/failmatrix.py`）**登记项到期判据**的
#          反例自测：证明「到期判据」既**不会因头文件搬家而失能**（路径无关），
#          又**不会因前提缺失而静默**（前提缺失 ⇒ 判红），且**既有的保守口径
#          一条都没被放松**。
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个文件**：XF 的门禁最怕「假绿」——规则写在纸上、名字挂在
#      门禁表上，却没有任何一条能触发它的反例 ⇒ 门禁坏了也没人知道。
#      本文件是 `tools/failmatrix.py` 的**到期判据**反例集：每条判据至少一条
#      会红的反例 + 一条**不该红**的阴性对照。
#
#      **它锁住的三件事**（缺一不可）：
#        ① **路径无关**（根治）：头**搬家**（路径变了、内容与 rev 不变）⇒
#           到期判据**仍然活着** ⇒ 仍按「已到期」判红 ⇒ **不是**「因为路径
#           缺失才红」⇒ 判据没有退化成「永远不红」。
#        ② **前提缺失 ⇒ 判红**（加严）：判据所指之物（声明该符号的公共头）
#           在当前树里不存在 ⇒ 判据**失能** ⇒ **判红**（旧行为是「永不到期 ⇒
#           保守不报」⇒ 伪装成「还没到期」）。
#        ③ **既有保守口径一条未放松**：路径依赖类别 `头rev` 的「读不出来 ⇒
#           永不到期 + 显式点出」**逐字不变**（工具不猜 ⇒ 不假红）。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库；
#      样本头是**盒式头**（变更记录 + 失败矩阵块 + 真实声明）⇒ 判据行为与真实
#      公共头同构，但不受真实公共头演化的影响。
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（contextlib/io/pathlib/shutil/sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 每条判据至少一条会红的反例 + 一条不该红的阴性对照
#          ③ **只许加严**：既有口径（`头rev` 读不出来 ⇒ 不判红）一条未放松
#          ④ 输出逐次相同（不含时间戳/绝对路径）
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（到期判据反例集：路径无关 / 前提缺失判红 /
#                          既有保守口径未放松 / 阴性对照 / 确定性）
#===============================================================================
from __future__ import annotations

import contextlib
import io
import pathlib
import re
import shutil
import sys
import tempfile

REPO = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools"))

import failmatrix as fm  # noqa: E402  （被测门禁）

# ── 盒式样本头：失败矩阵块 + **代码区**里的真实声明 + 变更记录 ────────────
# ⚠ **代码区必须有声明**（`int32_t XfDemo_Run(void);`）⇒ 「按符号定位」的
#   判据才找得到这个头 ⇒ 头搬家后判据**仍然活着**（① 的前提）。
# ⚠ 变更记录的条目行形态与真实公共头同款（` *      2026-10-21  rev4  …`）
#   ⇒ `_header_rev` 只认条目行 ⇒ 本样本的当前 rev = 4。
SAMPLE_HEADER = """/*==== 盒式头（符号锚定的到期判据）====*/
#ifndef XF_LINALG_DEMO_H
#define XF_LINALG_DEMO_H
/* ---------------------------------------------------------------------------
 *  入口失败矩阵
 *
 *   入口              失败状态码                       出参
 *   ---------------- ------------------------------- --------
 *   XfDemo_Run        BAD_PARAM / XF_MATH_SINGULAR /   保持原值
 *                     XF_LINALG_SINGULAR / XF_STALE_HANDLE
 *   ---------------- ------------------------------- --------
 * ------------------------------------------------------------------------- */
int32_t XfDemo_Run(void);
/* ---------------------------------------------------------------------------
 *  变更:
 *      2026-10-21  rev4  盒式样本：矩阵承诺了三个码，实现都不返。
 * ========================================================================== */
#endif
"""

# ⚠ **rev5 形态**（把变更记录的条目行 rev4 改成 rev5 ⇒ 当前 rev = 5 ⇒
#   阈值 4 ⇒ **严格大于** ⇒ 已到期）。
HEADER_REV5 = SAMPLE_HEADER.replace("2026-10-21  rev4  ", "2026-10-21  rev5  ")

# ⚠ **符号被改名**（**代码区**的声明改名 ⇒ 没有任何公共头声明该符号 ⇒
#   「前提缺失」）⇒ 矩阵块**保留** ⇒ W005 发现仍在 ⇒ 判据失能可被观测。
HEADER_NO_SYMBOL = SAMPLE_HEADER.replace(
    "int32_t XfDemo_Run(void);", "int32_t XfDemo_RunRenamed(void);")

# ⚠ **实现**：定义了 `XfDemo_Run` 但**从不返** `XF_LINALG_SINGULAR`
#   ⇒ W005 反向落差成立 ⇒ 登记项的到期判据才有得判。
SAMPLE_SRC = """/*==== 盒式实现（从不返 XF_LINALG_SINGULAR）====*/
#include "XF/Linalg/Demo.h"
int32_t XfDemo_Run(void)
{
    return XF_BAD_PARAM;
}
"""

# ⚠ **登记项**：码 = `XF_LINALG_SINGULAR`（矩阵列了、实现不返 ⇒ 有 W005 发现）。
#   判据用**符号锚定**（`头rev@符号`）⇒ **与头路径无关**。
CODE = "XF_LINALG_SINGULAR"
CRITERION_SYMBOL = "到期判据=头rev@符号:XfDemo_Run>4 | 盒式样本：符号锚定的判据"
# ⚠ **路径依赖**的旧类别（`头rev`）⇒ 既有保守口径的钉子（③）。
CRITERION_PATH = "到期判据=头rev:include/XF/Linalg/Demo.h>4 | 盒式样本：路径锚定的判据"

# ── 判别量：**stdout 里的计数器**（不是退出码）────────────────────────────
# ⚠ 为什么不用退出码当判别量：`--strict` 下既有告警会一并判红 ⇒ 退出码恒 1
#   ⇒ 退出码**不能**区分「到期判红」与「别的原因红了」。计数器是逐项可读的量。
RE_COUNTERS = re.compile(
    r"已到期判红\s+(\d+)\s+项\s*·\s*声明不可解析\s+(\d+)\s+项")
RE_BROKEN = re.compile(r"前提缺失判红(?:\*\*)?\s*(\d+)\s+项")


class Result:
    """一次门禁调用的结果（退出码 + 输出 + 三个计数器）。"""

    __slots__ = ("code", "out", "n_expired", "n_bad", "n_broken")

    def __init__(self, code: int, out: str) -> None:
        self.code = code
        self.out = out
        m = RE_COUNTERS.search(out)
        self.n_expired = int(m.group(1)) if m else -1
        self.n_bad = int(m.group(2)) if m else -1
        mb = RE_BROKEN.search(out)
        self.n_broken = int(mb.group(1)) if mb else 0


def make_tree(base: pathlib.Path, header: str = SAMPLE_HEADER,
              header_name: str = "Demo.h") -> pathlib.Path:
    """造一棵最小沙箱树（状态码登记表 + 公共头 + 实现）。"""
    inc = base / "include" / "XF" / "Core"
    lin = base / "include" / "XF" / "Linalg"
    sdir = base / "src" / "Linalg"
    for d in (inc, lin, sdir):
        d.mkdir(parents=True, exist_ok=True)
    (inc / "Status.h").write_bytes(fm.SAMPLE_STATUS.encode("utf-8"))
    (lin / header_name).write_bytes(header.encode("utf-8"))
    (sdir / "Demo.cpp").write_bytes(SAMPLE_SRC.encode("utf-8"))
    return base


def run_gate(root: pathlib.Path) -> Result:
    """在沙箱树里跑 `tools/failmatrix.py`（走真实 CLI 路径 ⇒ 退出码可测）。"""
    argv = sys.argv
    sys.argv = ["failmatrix.py", "--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = fm.main()
    finally:
        sys.argv = argv
    return Result(code, buf.getvalue())


def run_with_criterion(root: pathlib.Path, criterion: str) -> Result:
    """**临时**登记一条 `PROMISED` 判据 ⇒ 跑一次 ⇒ 撤掉（与门禁自测同款）。"""
    fm.PROMISED[CODE] = criterion
    try:
        return run_gate(root)
    finally:
        fm.PROMISED.pop(CODE, None)


class Suite:
    """极简断言套件（与 XF 自研 C++ 框架同款输出形态）。"""

    def __init__(self) -> None:
        self.asserts = 0
        self.failed = 0
        self.case = ""

    def begin(self, name: str) -> None:
        self.case = name

    def check(self, cond: bool, msg: str) -> None:
        self.asserts += 1
        if not cond:
            self.failed += 1
            print(f"  [FAIL] {self.case}: {msg}")

    def contains(self, text: str, needle: str) -> bool:
        self.asserts += 1
        if needle not in text:
            self.failed += 1
            print(f"  [FAIL] {self.case}: 输出里没有 {needle!r}\n"
                  f"         ---- 输出 ----\n{text}\n         ---- 结束 ----")
            return False
        return True


def main() -> int:
    s = Suite()
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_failmatrix_expiry_"))
    try:
        # ── ① 阴性对照：前提存在但**未到期**（rev 4 == 阈值 4）⇒ 不判红 ──
        s.begin("CaseNotExpiredGreen")
        base = make_tree(tmp / "base")
        r = run_with_criterion(base, CRITERION_SYMBOL)
        s.check(r.code == 0, f"未到期（rev 4 == 阈值 4）应 exit=0，实为 {r.code}")
        s.check(r.n_expired == 0, f"未到期应「已到期判红 0 项」，实为 {r.n_expired}")
        s.check(r.n_bad == 0, f"判据可解析应「声明不可解析 0 项」，实为 {r.n_bad}")
        s.check(r.n_broken == 0, f"前提齐备应「前提缺失判红 0 项」，实为 {r.n_broken}")

        # ── ② 阳性：rev 5 > 阈值 4 ⇒ **已到期** ⇒ 判红 ─────────────────────
        s.begin("CaseExpiredRed")
        tree = make_tree(tmp / "rev5", HEADER_REV5)
        r = run_with_criterion(tree, CRITERION_SYMBOL)
        s.check(r.code == 1, f"已到期应 exit=1，实为 {r.code}")
        s.check(r.n_expired == 1, f"应「已到期判红 1 项」，实为 {r.n_expired}")
        s.contains(r.out, "已到期")

        # ── ③ **路径无关**（根治）：头**搬家** ⇒ 判据**仍然活着** ⇒ 仍判红 ──
        #    ⚠ 判别点：**不是**「因为路径缺失才红」，而是「**已到期**」⇒
        #      「声明不可解析」必须仍为 **0**（判据活着 ⇒ 没有失能）。
        s.begin("CaseMovedHeaderStillExpires")
        tree = make_tree(tmp / "moved", HEADER_REV5, "Demo_moved.h")
        r = run_with_criterion(tree, CRITERION_SYMBOL)
        s.check(r.code == 1, f"头搬家后到期判据应仍 exit=1，实为 {r.code}")
        s.check(r.n_expired == 1, f"头搬家后应「已到期判红 1 项」，实为 {r.n_expired}")
        s.check(r.n_bad == 0,
                f"头搬家后判据应**仍然可解析**（0 项），实为 {r.n_bad}")
        s.check(r.n_broken == 0, f"头搬家后不应「前提缺失」，实为 {r.n_broken}")
        s.contains(r.out, "已到期")

        # ── ④ **前提缺失 ⇒ 判红**（加严）：符号无处声明 ⇒ 判据失能 ⇒ 判红 ──
        s.begin("CaseBrokenPremiseRed")
        tree = make_tree(tmp / "broken", HEADER_NO_SYMBOL)
        r = run_with_criterion(tree, CRITERION_SYMBOL)
        s.check(r.code == 1, f"前提缺失应 exit=1（判红），实为 {r.code}")
        s.check(r.n_broken == 1, f"应「前提缺失判红 1 项」，实为 {r.n_broken}")
        s.check(r.n_expired == 0,
                f"前提缺失**不是**「已到期」（两栏不混），实为 {r.n_expired}")
        s.contains(r.out, "前提缺失")

        # ── ⑤ **既有保守口径未放松**：路径依赖类别「读不出来 ⇒ 不判红」─────
        s.begin("CaseLegacyPathClassUnchanged")
        tree = make_tree(tmp / "legacy_missing", HEADER_REV5, "Demo_moved.h")
        r = run_with_criterion(tree, CRITERION_PATH)
        s.check(r.code == 0,
                f"`头rev` 头路径不存在时应仍 exit=0（保守不报），实为 {r.code}")
        s.check(r.n_expired == 0, f"应「已到期判红 0 项」，实为 {r.n_expired}")
        s.check(r.n_bad == 1, f"应「声明不可解析 1 项」，实为 {r.n_bad}")
        s.contains(r.out, "到期判据不可解析")

        # ── ⑥ **既有保守口径未放松**：路径依赖类别**读得到** ⇒ 照常判到期 ──
        s.begin("CaseLegacyPathClassStillExpires")
        tree = make_tree(tmp / "legacy_ok", HEADER_REV5)
        r = run_with_criterion(tree, CRITERION_PATH)
        s.check(r.code == 1, f"`头rev` 已到期应 exit=1，实为 {r.code}")
        s.check(r.n_expired == 1, f"应「已到期判红 1 项」，实为 {r.n_expired}")

        # ── ⑦ 确定性：两次输出逐字节相同（同树必同解）────────────────────
        s.begin("CaseDeterminism")
        a = run_with_criterion(make_tree(tmp / "det"), CRITERION_SYMBOL)
        b = run_with_criterion(make_tree(tmp / "det"), CRITERION_SYMBOL)
        s.check(a.out == b.out, "两次运行输出应逐字节相同")

        # ── ⑧ 真实仓库：**零假红**（当前基线）────────────────────────────
        s.begin("CaseRealRepoZeroFalseRed")
        r = run_gate(REPO)
        s.check(r.code == 0, f"真实仓库应零违规（exit=0），实为 {r.code}")
        s.contains(r.out, "发现 0 处违规")
        s.check(r.n_broken == 0,
                f"真实仓库不应有「前提缺失判红」，实为 {r.n_broken}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestFailmatrixExpiry: asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
