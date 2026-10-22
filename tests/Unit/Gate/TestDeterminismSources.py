#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestDeterminismSources.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   G8 确定性门禁（`tools/determinism.py`）**源文件清单缺项**的反例自测：
#          证明清单里点名的源文件被搬家 / 改名时，门禁**点名报出**它并判红，
#          而不是**静默**从清单里消失（⇒ 带着残缺的被测集照样跑 ⇒ 只剩
#          「探针编译失败」这种误导性症状）。
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个文件**：XF 的门禁最怕「假绿」——清单少了一个源文件，
#      门禁**照样绿**（或者只报一句「编译失败」），没人知道被测集已经残缺。
#      本文件是 `tools/determinism.py` 的**清单缺项**反例集：一条会红的反例
#      （缺一个点名文件 ⇒ 点名报出 + 退出码 2）+ 一条**不该红**的阴性对照
#      （清单齐全 ⇒ 不许报缺项）。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库；
#      合成树只造**清单点名的那些**文件 ⇒ 缺一项即可复现 ⇒ **不触发编译**
#      （门禁在编译**之前**就因缺项返回 ⇒ 测试是秒级的）。
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（contextlib/io/pathlib/shutil/sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 一条会红的反例 + 一条不该红的阴性对照
#          ③ 输出逐次相同（不含时间戳/绝对路径）
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（清单缺项点名报出 / 阴性对照 / 真树零缺项）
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

import determinism as dt  # noqa: E402  （被测门禁）

# ⚠ **缺项消息的锚点**（门禁输出里的固定措辞）⇒ 断言用**子串**匹配，
#   不依赖整行格式（格式可演进，**语义**不可丢）。
# ⚠ 锚点取「缺项」这个**语义词**（不是整句）⇒ 措辞微调不至于让本测试失效。
MSG_MISSING = "缺项"


class Result:
    """一次门禁调用的结果（退出码 + 输出）。"""

    __slots__ = ("code", "err")

    def __init__(self, code: int, err: str) -> None:
        self.code, self.err = code, err


def synth_tree(base: pathlib.Path, drop: str | None) -> pathlib.Path:
    """造一棵「清单点名的东西」的合成树；`drop` 非空 ⇒ 删掉那一个点名文件。"""
    for rel in dt.XF_NAMED_DIRS:
        (base / "src" / rel).mkdir(parents=True, exist_ok=True)
    for rel in dt.XF_NAMED_SOURCES:
        p = base / "src" / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text("", encoding="utf-8")
    if drop is not None:
        (base / "src" / drop).unlink()
    return base


def run_gate(root: pathlib.Path) -> Result:
    """在合成树里跑门禁的**主流程**（缺项分支在编译**之前**返回 ⇒ 秒级）。"""
    buf = io.StringIO()
    with contextlib.redirect_stderr(buf):
        code = dt.run_gate(root, root / "_wd", "g++", (1,), 2, (1,), (), False)
    return Result(code, buf.getvalue())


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
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_det_sources_"))
    try:
        dropped = dt.XF_NAMED_SOURCES[1]

        # ── ① 阳性：清单缺一个点名文件 ⇒ **点名报出** + 判红（退出码 2）────
        s.begin("CaseMissingNamedSourceIsNamed")
        r = run_gate(synth_tree(tmp / "missing", dropped))
        s.check(r.code == 2, f"清单缺项应 exit=2（门禁不可用），实为 {r.code}")
        s.contains(r.err, MSG_MISSING)
        s.contains(r.err, f"src/{dropped}")

        # ── ② 阴性对照：清单齐全 ⇒ **不许**报缺项 ──────────────────────────
        s.begin("CaseCompleteManifestNoFalseAlarm")
        r = run_gate(synth_tree(tmp / "complete", None))
        s.check(MSG_MISSING not in r.err,
                "清单齐全却报「缺项」（误报）")

        # ── ③ 阴性对照：真树 ⇒ **零缺项**（且源文件基数不为 0）────────────
        s.begin("CaseRealRepoNoMissing")
        missing = dt.xf_missing_sources(REPO)
        s.check(missing == [], f"真树不应有缺项，实为 {missing}")
        s.check(len(dt.xf_sources(REPO)) > 0, "真树的源文件基数不应为 0")

        # ── ④ 确定性：同一棵树两次跑 ⇒ 输出逐字节相同 ─────────────────────
        s.begin("CaseDeterminism")
        tree = synth_tree(tmp / "det", dropped)
        a = run_gate(tree)
        b = run_gate(tree)
        s.check(a.err == b.err, "两次运行输出应逐字节相同")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestDeterminismSources: asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
