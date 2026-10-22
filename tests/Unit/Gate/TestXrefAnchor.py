#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestXrefAnchor.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   跨文档引用锚点门禁（`tools/xref_anchor.py`）的**反例自测**：
#          证明「**只登记不判红**」这条承诺**真的成立**（默认档恒 rc=0），
#          并且「**显式判红**」这条路**真的能触发**（不假绿）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个文件**：XF 门禁最怕「假绿」——规则写在纸上、名字挂在
#      门禁表上，却没有任何一条能触发它的反例 ⇒ 门禁坏了也没人知道。
#      本文件是 `tools/xref_anchor.py` 的反例集。
#
#      **本门禁的特殊性**：它是**「只登记不判红」档** ⇒ 它的「有牙齿」**不是**
#      「默认会红」，而是「**默认绝不红 + 显式要求时立刻红**」⇒ 两头都要证：
#        ① **阴性对照**：默认档（无 `--strict` / 无 `--red-cat`）⇒ **恒 rc=0**
#           —— 即使树里有悬空 / 越界 / 漂移 / 时点不可复现的引用。
#        ② **阳性对照**：显式判红（`--red-cat <类别>`）⇒ **立刻 rc=1**
#           —— 证明「判红通道是通的」，不是空壳。
#        ③ **量具自检**：阳性对照（已知答案必须复现）+ 阴性对照
#           （明知不该命中的输入必须不命中）。
#        ④ **可复现**：读数取自**钉住 commit 的 git 对象** ⇒ 工作树改动
#           **不影响**读数 ⇒ 改前/改后读数可比。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库。
#      **工具一律用主树那份**（不在隔离副本里跑副本自带的旧工具 ⇒
#      自订正 M 第 7 类量具坑）。
#
#      **覆盖的判据**：
#        ① 默认档 rc=0（树里有 4 类硬命中）
#        ② `--strict` 且**判红集合为空** ⇒ 仍 rc=0（默认判红集合为空）
#        ③ `--red-cat X001` ⇒ rc=1（显式判红通道是通的）
#        ④ 阴性对照：不含引用的段落 ⇒ **零发现**
#        ⑤ 变异对照：目标头顶部插入 3 行 ⇒ X003 命中
#        ⑥ 形态覆盖：F2a / F2b / F2c / F2d 四种行号形态均被提取
#        ⑦ 分类：悬空 / 越界 / 工作区 / 无文件 / 同名多候选
#        ⑧ 可复现：同一 commit 两轮读数逐字相同
#        ⑨ 钉 commit：工作树改动**不影响**读数
#        ⑩ 门禁失明：扫描基数 0 ⇒ 判红
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（contextlib/io/pathlib/shutil/subprocess/sys/
#           tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 默认档恒 rc=0（**只登记不判红**）
#          ③ 显式判红通道可触发（不假绿）
#          ④ 输出逐次相同（不含时间戳/绝对路径）
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（只登记不判红档反例集：默认绿 / 显式红 /
#                          阴性对照 / 变异对照 / 形态覆盖 / 可复现 / 失明）
#      2026-10-22  rev2  负责人订正 N：新增 case 11（口径标注自检）
#===============================================================================
from __future__ import annotations

import contextlib
import io
import pathlib
import shutil
import subprocess
import sys
import tempfile

REPO = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools"))

import xref_anchor as gate  # noqa: E402  （被测门禁）

# ── 最小镜像树的内容 ──────────────────────────────────────────────────────
STATUS_H = "".join("line %d\n" % k for k in range(1, 10))     # 9 行
OK_MD = "正控：`include/XF/Core/Status.h:6` 指向真实行。\n"
MISSING_MD = "负控：`include/XF/Core/__NoSuch__.h:3` 目标不存在。\n"
OOB_MD = "负控：`include/XF/Core/Status.h:999` 行号越界。\n"
BARE_MD = "裸行号：见第 7 行；另见行 4。\n"
DI_MD = "第 N 行形态：`include/XF/Core/Status.h` 的第 2 行。\n"
LINE_MD = "行 N 形态：`include/XF/Core/Status.h` 行 3。\n"
WORKSPACE_MD = "工作区：`build/tmp/gen.h:3`。\n"
NEGATIVE_MD = ("本段不含任何跨文档引用。版本 1.2.3 · 日期 2026-10-22 · "
               "错误码 XF_BAD_PARAM。\n")


class Result:
    """一次工具调用的结果（退出码 + 输出）。"""

    __slots__ = ("code", "out")

    def __init__(self, code: int, out: str) -> None:
        self.code = code
        self.out = out


def run_gate(root: pathlib.Path, extra: list | None = None) -> Result:
    """在沙箱树里跑门禁（走真实 CLI 路径 ⇒ 退出码可测）。"""
    argv = sys.argv
    sys.argv = ["xref_anchor.py"] + (extra or []) + ["--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = gate.main()
    finally:
        sys.argv = argv
    return Result(code, buf.getvalue())


def _write(path: pathlib.Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def _git(root: pathlib.Path, *args: str) -> None:
    subprocess.run(["git", "-C", str(root)] + list(args), check=True,
                   capture_output=True)


def make_tree(base: pathlib.Path) -> pathlib.Path:
    """造一棵最小沙箱树（含 git 历史 ⇒ 可钉 commit ⇒ 可复现）。"""
    base.mkdir(parents=True, exist_ok=True)
    _git(base, "init", "-q")
    _git(base, "config", "user.email", "selftest@xf.local")
    _git(base, "config", "user.name", "xf selftest")
    _write(base / "include" / "XF" / "Core" / "Status.h", STATUS_H)
    _write(base / "docs" / "ok.md", OK_MD)
    _write(base / "docs" / "missing.md", MISSING_MD)
    _write(base / "docs" / "oob.md", OOB_MD)
    _write(base / "docs" / "bare.md", BARE_MD)
    _write(base / "docs" / "di.md", DI_MD)
    _write(base / "docs" / "line.md", LINE_MD)
    _write(base / "docs" / "workspace.md", WORKSPACE_MD)
    _write(base / "docs" / "negative.md", NEGATIVE_MD)
    _write(base / "docs" / "dup_a" / "Same.h", "x\n")
    _write(base / "docs" / "dup_b" / "Same.h", "y\n")
    _write(base / "docs" / "ambig.md", "同名多候选：`Same.h:1`。\n")
    _git(base, "add", "-A")
    _git(base, "commit", "-q", "-m", "fixture")
    return base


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


def _scan_categories(tree: pathlib.Path) -> dict:
    """直接调扫描器（拿分类计数，不经 CLI）。"""
    pinned = subprocess.run(["git", "-C", str(tree), "rev-parse", "HEAD"],
                            capture_output=True, text=True).stdout.strip()
    data = gate.scan(tree, pinned, drift=True)
    cats: dict[str, list] = {}
    for f in data["findings"]:
        cats.setdefault(f.cat, []).append(f)
    return data, cats


def main() -> int:
    s = Suite()
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_xref_anchor_"))
    try:
        base = make_tree(tmp / "base")

        # ── 1 默认档：**恒 rc=0**（树里有悬空 / 越界 / 漂移候选）────────
        s.begin("CaseDefaultAlwaysGreen")
        r = run_gate(base)
        s.check(r.code == 0,
                f"默认档（只登记不判红）应 exit=0，实为 {r.code}")
        s.contains(r.out, "判红集合 = ∅")
        s.contains(r.out, "[X001]")
        s.contains(r.out, "[X002]")

        # ── 2 `--strict` 且**判红集合为空** ⇒ 仍 rc=0 ──────────────────
        s.begin("CaseStrictWithEmptyRegistry")
        r = run_gate(base, ["--strict"])
        s.check(r.code == 0,
                f"--strict 但判红集合为空时应 exit=0，实为 {r.code}")

        # ── 3 **显式**判红通道可触发（不假绿）──────────────────────────
        s.begin("CaseExplicitRedChannel")
        r = run_gate(base, ["--strict", "--red-cat", "X001"])
        s.check(r.code == 1, f"显式判红 X001 应 exit=1，实为 {r.code}")
        s.contains(r.out, "X001")

        # ── 4 阴性对照：不含引用的段落 ⇒ 零发现 ─────────────────────────
        s.begin("CaseNegativeControl")
        data, cats = _scan_categories(base)
        neg = [f for f in data["findings"] if f.src == "docs/negative.md"]
        s.check(not neg, f"阴性对照段落不应产生任何判据，实为 {len(neg)} 处")
        neg_rows = [r for r in data["rows"]
                    if r["src"] == "docs/negative.md"
                    and r["form"] in ("F1", "F2a", "F2b", "F2c", "F2d")]
        s.check(not neg_rows,
                f"阴性对照段落不应产生任何行号类形态，实为 {len(neg_rows)} 处")

        # ── 5 变异对照：目标头顶部插入 3 行 ⇒ X003 命中 ─────────────────
        s.begin("CaseMutationDrift")
        tree = tmp / "m_drift"
        shutil.copytree(base, tree)
        p = tree / "include" / "XF" / "Core" / "Status.h"
        _write(p, "ins 1\nins 2\nins 3\n" + p.read_text(encoding="utf-8"))
        _git(tree, "add", "-A")
        _git(tree, "commit", "-q", "-m", "mutate")
        data2, cats2 = _scan_categories(tree)
        s.check(len(cats2.get("X003", [])) >= 1,
                f"变异后应命中 X003，实为 {len(cats2.get('X003', []))} 处")

        # ── 6 形态覆盖：F2a / F2b / F2c / F2d 四种行号形态 ──────────────
        s.begin("CaseFormCoverage")
        forms = set(r["form"] for r in data["rows"])
        for fid in ("F1", "F2a", "F2b", "F2c", "F2d"):
            s.check(fid in forms, f"形态 {fid} 未被提取（实得：{sorted(forms)}）")

        # ── 7 分类：悬空 / 越界 / 工作区 / 无文件 / 同名多候选 ───────────
        s.begin("CaseClassification")
        s.check(len(cats.get("X001", [])) >= 1, "应有 X001 悬空目标")
        s.check(len(cats.get("X002", [])) == 1, "应有 1 处 X002 行号越界")
        s.check(len(cats.get("WORKSPACE", [])) >= 1, "应有工作区引用")
        s.check(len(cats.get("NOFILE", [])) >= 1, "应有无文件（裸行号）")
        s.check(len(data["ambig_rows"]) >= 1, "应有同名多候选")

        # ── 8 可复现：同一 commit 两轮读数**逐字相同** ───────────────────
        s.begin("CaseDeterministic")
        r1 = run_gate(base)
        r2 = run_gate(base)
        s.check(r1.out == r2.out, "同一 commit 两轮读数应逐字相同")

        # ── 9 钉 commit：工作树改动**不影响**读数 ───────────────────────
        s.begin("CasePinnedCommitIgnoresWorktree")
        tree = tmp / "m_dirty"
        shutil.copytree(base, tree)
        _write(tree / "docs" / "missing.md",
               MISSING_MD + "再引 `include/XF/Core/__NoAlso__.h:9`。\n")
        r3 = run_gate(tree)
        r4 = run_gate(base)
        s.check(r3.out == r4.out,
                "工作树改动**未提交** ⇒ 钉住 commit 的读数应不受影响")

        # ── 10 门禁失明：扫描基数 0 ⇒ 判红 ──────────────────────────────
        s.begin("CaseBlindZeroBase")
        tree = tmp / "m_blind"
        shutil.copytree(base, tree)
        _write(tree / "docs" / "missing.md", "本段不含任何跨文档引用。\n")
        _write(tree / "docs" / "oob.md", "本段不含任何跨文档引用。\n")
        _write(tree / "docs" / "ok.md", "本段不含任何跨文档引用。\n")
        _write(tree / "docs" / "di.md", "本段不含任何跨文档引用。\n")
        _write(tree / "docs" / "line.md", "本段不含任何跨文档引用。\n")
        _write(tree / "docs" / "workspace.md", "本段不含任何跨文档引用。\n")
        _write(tree / "docs" / "ambig.md", "本段不含任何跨文档引用。\n")
        _write(tree / "docs" / "bare.md", "本段不含任何跨文档引用。\n")
        _git(tree, "add", "-A")
        _git(tree, "commit", "-q", "-m", "blind")
        r = run_gate(tree)
        s.check(r.code == 1, f"扫描基数 0 ⇒ 门禁失明应 exit=1，实为 {r.code}")
        s.contains(r.out, "[X005]")

        # ── 11 口径标注（负责人订正 N）：参数改变读数时必须自报边界 ──────
        s.begin("CaseNoDriftCaveat")
        rn = run_gate(base, ["--no-drift"])
        s.check(rn.code == 0,
                f"--no-drift 档默认仍应 rc=0，实为 {rn.code}")
        s.contains(rn.out, "本档口径")
        s.contains(rn.out, "不可比")
        s.contains(rn.out, "不得用本档")
        # 默认档必须区分「内容判红集合」与「前提守卫 X005」
        s.contains(r.out, "**内容**判红集合 = ∅")
        s.contains(r.out, "前提守卫 **X005**")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestXrefAnchor: asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
