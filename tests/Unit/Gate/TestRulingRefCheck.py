#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestRulingRefCheck.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   裁定号引用自检门禁（`tools/ruling_ref_check.py`）的**反例自测**：
#          证明每一条「新增即红」的承诺都真能触发（XF 门禁纪律：任何一条规则的
#          "新增即红"承诺，都必须有一条能触发它的反例测试，否则该规则视为未验证）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个文件**：XF 的门禁最怕「假绿」——规则写在纸上、名字挂在
#      门禁表上，却没有任何一条能触发它的反例 ⇒ 门禁坏了也没人知道。本文件是
#      `tools/ruling_ref_check.py` 的反例集：**每条判据至少一条会红的反例 + 一条
#      不该红的阴性对照**。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库；镜像树用
#      **最小台账**（一个 D-10 台账 + 一个 D-09 台账 + 一个引用文件）⇒ 判据
#      行为与真实台账同构，但不受真实台账演化的影响。
#
#      **覆盖的判据**：
#        ① R001 撞号：台账里同一号出现两次 ⇒ 红
#        ② R002 悬空引用：引一个不存在的号 ⇒ 红；引**别的台账**没有的号 ⇒ 红
#        ③ R003 门禁失明：台账标题基数 0 ⇒ 红
#        ④ 阴性对照：子裁定（「裁定 N 订正」）**不**计入撞号 ⇒ 绿
#        ⑤ 阴性对照：日期（`裁定 2026-10-20`）与章节锚点（`§裁定 6`）⇒ 绿
#        ⑥ 阴性对照：区间标题（`## 裁定 20~26`）⇒ 26 存在 ⇒ 绿
#        ⑦ 登记项**不是豁免**：已登记文件里**别的号**照样判红 ⇒ 红
#        ⑧ 阴性对照：干净树 ⇒ 绿
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（contextlib/io/pathlib/shutil/sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 每条判据至少一条会红的反例 + 一条不该红的阴性对照
#          ③ 输出逐次相同（不含时间戳/绝对路径）
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（裁定号引用门禁反例集：撞号 / 悬空 / 跨台账悬空 /
#                          失明判红 / 子裁定 / 日期 / 章节锚点 / 区间标题 /
#                          登记项非豁免 / 阴性对照）
#===============================================================================
from __future__ import annotations

import contextlib
import io
import pathlib
import shutil
import sys
import tempfile

REPO = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools"))

import ruling_ref_check as gate  # noqa: E402  （被测门禁）

# ── 最小镜像树：一个 D-10 台账 + 一个 D-09 台账 + 一个引用文件 ──────────────
D10_LEDGER = "# 迷你台账\n\n## 裁定 10：甲\n\n## 裁定 20：乙\n\n" \
             "## 裁定 20 订正：乙的订正\n"
D09_LEDGER = "# 迷你台账 09\n\n## 裁定 5：丙\n"
NOTE = "引用 `docs/DEFECTS/D-10-dense-rulings.md` 裁定 10 与裁定 20。\n"


class Result:
    """一次工具调用的结果（退出码 + 输出）。"""

    __slots__ = ("code", "out")

    def __init__(self, code: int, out: str) -> None:
        self.code = code
        self.out = out


def run_gate(root: pathlib.Path, extra: list | None = None) -> Result:
    """在沙箱树里跑门禁（走真实 CLI 路径 ⇒ 退出码可测）。"""
    argv = sys.argv
    sys.argv = ["ruling_ref_check.py"] + (extra or []) + ["--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = gate.main()
    finally:
        sys.argv = argv
    return Result(code, buf.getvalue())


def make_tree(base: pathlib.Path) -> pathlib.Path:
    """造一棵最小沙箱树。"""
    (base / "docs" / "DEFECTS").mkdir(parents=True, exist_ok=True)
    (base / "docs" / "DEFECTS" / "D-10-dense-rulings.md").write_text(
        D10_LEDGER, encoding="utf-8")
    (base / "docs" / "DEFECTS" / "D-09-dense-contract-rulings.md").write_text(
        D09_LEDGER, encoding="utf-8")
    (base / "docs" / "note.md").write_text(NOTE, encoding="utf-8")
    return base


def append(path: pathlib.Path, text: str) -> None:
    with open(path, "a", encoding="utf-8") as f:
        f.write(text)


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
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_ruling_ref_"))
    try:
        base = make_tree(tmp / "base")

        # ── 0 阴性对照：零变异 ⇒ 绿 ─────────────────────────────────────────
        s.begin("CaseBaselineGreen")
        r = run_gate(base)
        s.check(r.code == 0, f"零变异应 exit=0，实为 {r.code}")
        s.contains(r.out, "撞号检测：无")

        # ── 1 撞号：台账里同一号出现两次 ⇒ 红 ──────────────────────────────
        s.begin("CaseCollision")
        tree = tmp / "m_collision"
        shutil.copytree(base, tree)
        append(tree / "docs" / "DEFECTS" / "D-10-dense-rulings.md",
               "\n## 裁定 10：重复的甲\n")
        r = run_gate(tree)
        s.check(r.code == 1, f"撞号应 exit=1，实为 {r.code}")
        s.contains(r.out, "[撞号]")
        s.contains(r.out, "裁定 10")

        # ── 2 悬空引用：引一个不存在的号 ⇒ 红 ──────────────────────────────
        s.begin("CaseDangling")
        tree = tmp / "m_dangling"
        shutil.copytree(base, tree)
        append(tree / "docs" / "note.md",
               "再引 `D-10-dense-rulings.md` 裁定 999。\n")
        r = run_gate(tree)
        s.check(r.code == 1, f"悬空引用应 exit=1，实为 {r.code}")
        s.contains(r.out, "[悬空]")
        s.contains(r.out, "裁定 999")

        # ── 3 跨台账悬空：引 D-09 没有的号 ⇒ 红 ────────────────────────────
        s.begin("CaseCrossLedgerDangling")
        tree = tmp / "m_cross"
        shutil.copytree(base, tree)
        (tree / "docs" / "note.md").write_text(
            "引 `docs/DEFECTS/D-09-dense-contract-rulings.md` 裁定 10。\n",
            encoding="utf-8")
        r = run_gate(tree)
        s.check(r.code == 1, f"跨台账悬空应 exit=1，实为 {r.code}")
        s.contains(r.out, "D-09 台账无此号")

        # ── 4 门禁失明：台账标题基数 0 ⇒ 红 ────────────────────────────────
        s.begin("CaseBlindZeroHeadings")
        tree = tmp / "m_blind"
        shutil.copytree(base, tree)
        (tree / "docs" / "DEFECTS" / "D-10-dense-rulings.md").write_text(
            "# 没有裁定的台账\n", encoding="utf-8")
        r = run_gate(tree)
        s.check(r.code == 1, f"标题基数 0 应 exit=1（门禁失明即红），实为 {r.code}")
        s.contains(r.out, "[失明]")

        # ── 5 阴性对照：子裁定（「裁定 N 订正」）不计入撞号 ⇒ 绿 ────────────
        s.begin("CaseSubRulingNotCollision")
        tree = tmp / "m_sub"
        shutil.copytree(base, tree)
        append(tree / "docs" / "DEFECTS" / "D-10-dense-rulings.md",
               "\n## 裁定 20 订正二：再订正\n")
        r = run_gate(tree)
        s.check(r.code == 0, f"子裁定不计入撞号，应 exit=0，实为 {r.code}")

        # ── 6 阴性对照：日期 / 章节锚点不是裁定引用 ⇒ 绿 ───────────────────
        s.begin("CaseDateAndSectionAnchor")
        tree = tmp / "m_date"
        shutil.copytree(base, tree)
        (tree / "docs" / "note.md").write_text(
            "负责人裁定 2026-10-20 的口径；另见 `D-10-dense-rulings.md` §裁定 6。\n",
            encoding="utf-8")
        r = run_gate(tree)
        s.check(r.code == 0, f"日期 / 章节锚点不应判红，应 exit=0，实为 {r.code}")

        # ── 7 阴性对照：区间标题（## 裁定 20~26）⇒ 26 存在 ⇒ 绿 ───────────
        s.begin("CaseRangeHeading")
        tree = tmp / "m_range"
        shutil.copytree(base, tree)
        (tree / "docs" / "DEFECTS" / "D-10-dense-rulings.md").write_text(
            "# 台账\n\n## 裁定 20~26：区间标题\n", encoding="utf-8")
        (tree / "docs" / "note.md").write_text(
            "引 `D-10-dense-rulings.md` 裁定 26。\n", encoding="utf-8")
        r = run_gate(tree)
        s.check(r.code == 0, f"区间标题 20~26 ⇒ 26 存在，应 exit=0，实为 {r.code}")

        # ── 8 登记项**不是豁免**：已登记的（文件 + 号）放行，**别的号**照样红 ──
        # ⚠ **夹具自带登记**（2026-10-22 负责人订正）：本用例原先**依赖真实树里的在途登记**
        #   （`tools/dispatch.py` + 179）⇒ ⇒ 那些登记一旦因「台账条目已落盘」被删除 ⇒
        #   **本用例就失效**（机制本身没坏，是夹具过期）⇒ ⇒ **改为在运行时给模块的登记表
        #   追加一条夹具项**（`run_gate` 跑的是**已导入的真实模块** ⇒ ⇒ 改它的表即可）
        #   ⇒ ⇒ 机制测试**不再耦合真实树的登记内容**（真实树能删登记 ⇒ 夹具不受影响）。
        s.begin("CaseRegisteredIsNotExempt")
        tree = tmp / "m_registered"
        shutil.copytree(base, tree)
        (tree / "tools").mkdir(parents=True, exist_ok=True)
        saved = gate.REGISTERED_FILES
        gate.REGISTERED_FILES = saved + (("tools/dispatch.py", 179, "**自测夹具登记**"),)
        try:
            (tree / "tools" / "dispatch.py").write_text(
                "在途引用 裁定 179。\n", encoding="utf-8")
            r = run_gate(tree)
            s.check(r.code == 0,
                    f"已登记的（文件 + 号）应放行，应 exit=0，实为 {r.code}")
            s.contains(r.out, "[登记]")
            # 同一文件里的**别的号**未登记 ⇒ 必须判红
            (tree / "tools" / "dispatch.py").write_text(
                "在途引用 裁定 179；另有 裁定 888。\n", encoding="utf-8")
            r = run_gate(tree)
            s.check(r.code == 1, f"未登记的号应 exit=1，实为 {r.code}")
        finally:
            gate.REGISTERED_FILES = saved
        s.contains(r.out, "裁定 888")

        # ── 9 登记项机制本身：`--strict` 把登记项一并判红 ⇒ 红 ────────────
        s.begin("CaseStrictReArmsRegistry")
        tree = tmp / "m_strict"
        shutil.copytree(base, tree)
        append(tree / "docs" / "DEFECTS" / "D-10-dense-rulings.md",
               "\n## 裁定 10：重复的甲\n")
        r = run_gate(tree, ["--strict"])
        s.check(r.code == 1, f"`--strict` 下登记项应 exit=1，实为 {r.code}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestRulingRefCheck: asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
