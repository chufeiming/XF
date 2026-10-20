#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestMatrixGeom.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   G15 失败矩阵块几何门禁（`tools/matrix_geom.py`）的**反例自测**：
#          证明每一条「几何歪了就红」的承诺都真能触发（XF 门禁纪律：任何一条
#          规则的「新增即红」承诺，都必须有一条能触发它的反例测试，否则该规则
#          视为未验证）—— **每一类变异都必须先证红、再撤销证绿**
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个文件**：XF 的门禁最怕「假绿」——规则写在纸上、名字挂在
#      门禁表上，却没有任何一条能触发它的反例 ⇒ 门禁坏了也没人知道。
#      本文件是 `tools/matrix_geom.py` 的反例集：**每类变异至少一条会红的反例
#      + 一条不该红的阴性对照**。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库；
#      镜像树用**最小公共头**（一个含失败矩阵块的头）⇒ 判据行为与真实公共头
#      同构，但不受真实公共头演化的影响。
#
#      **判据口径（与被测门禁逐字一致）**：
#        · 码列首字符下标 == 分隔线**第二组**起点（MG001）；
#        · 出参**单元格**起点（下标）== 分隔线**第三组**起点（MG002）；
#        · 分隔线**恰好 3 组**（MG003）；码列不得侵入出参区（MG004，余量 ≥ 1）；
#        · 有「入口失败矩阵」记号却解析不出表 ⇒ 空块（MG005）。
#      **列位下标一律取原始行的字符下标** ⇒ 样本里两种行前缀
#      （` *   ` 5 字符 / 3 空格）**列位下标相同** ⇒ 换前缀**不得假红**。
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（contextlib/io/pathlib/shutil/sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 每类变异至少一条会红的反例 + 一条不该红的阴性对照
#          ③ 每类变异都走「变异 ⇒ 红 ⇒ 撤销 ⇒ 绿」四步
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G15 反例集：码列左移 / 出参右移 / 分隔线组数变化 /
#                          行前缀形态变化 / 空块与无块头 / 溢出余量 1 与 0 /
#                          续行出参错位 / 确定性 / 真实仓库零假红）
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

import matrix_geom  # noqa: E402  （被测门禁）

# ── 最小公共头：一张**列位齐平**的失败矩阵 ────────────────────────────────
# 分隔线组起点：入口列 @5 · 码列 @20 · 出参列 @36
SEP = " *   -------------- --------------- ---------"
ROW = " *   XfSample_Run   XF_BAD_PARAM    保持原值"

# ⚠ **分隔线的另两种组数**（判据要求**恰好 3 组**）：2 组（出参列不可定位）
#   / 4 组（多出一列 ⇒ 口径不再是「三列」）。
SEP_2 = " *   -------------- -----------------------------"
SEP_4 = " *   -------------- --------------- ----- ---------"

SAMPLE_HEADER = """/*==== 盒式头（门禁反例测试用）====*/
#ifndef XF_SAMPLE_H
#define XF_SAMPLE_H

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（反例测试样本）
 *
 *   入口             失败状态码           出参
""" + SEP + """
""" + ROW + """
""" + SEP + """
 */
int32_t XfSample_Run(void);

#endif /* XF_SAMPLE_H */
"""

# ⚠ **另一种行前缀形态**（3 空格、无 `*`）——全仓 15 个头的真实形态。
#   **列位下标不变**（码列 @20 / 出参列 @36）⇒ 换前缀**不得假红**。
ROW_3SP = "   XfSample_Run     XF_BAD_PARAM    保持原值"

# ⚠ **续行**（码列折行、无入口名）：码列 @20 / 出参列 @36。
ROW_CONT = " *                  XF_OOM          保持原值"

# ⚠ **溢出余量 = 1**（末码末字符 @34，出参列 @36，中间空 1 列）⇒ 必须放行。
ROW_SLACK1 = " *   XfSample_Run   XF_BAD_PARAM_XY 保持原值"
# ⚠ **溢出余量 = 0**（末码末字符 @35 == 出参列起点前一列 ⇒ 中间无空列）
#   ⇒ 必须判红。**用续行**（无出参）做这个反例 ⇒ 让 MG004 单独触发
#   （带出参时余量 0 会同时触发 MG002，两条规则互相掩盖）。
ROW_SLACK0 = " *                  XF_BAD_PARAM_XYZ"

# ⚠ **无失败矩阵块的头**：本门禁**不覆盖**（没有表就没有列位问题）。
NO_BLOCK_HEADER = """/*==== 盒式头（无失败矩阵块）====*/
#ifndef XF_NOBLOCK_H
#define XF_NOBLOCK_H

int32_t XfNoBlock_Run(void);

#endif /* XF_NOBLOCK_H */
"""


class Result:
    """一次工具调用的结果（退出码 + 输出）。"""

    __slots__ = ("code", "out")

    def __init__(self, code: int, out: str) -> None:
        self.code, self.out = code, out


def run_gate(root: pathlib.Path, extra: list | None = None) -> Result:
    """在沙箱树里跑 `tools/matrix_geom.py`（走真实 CLI 路径 ⇒ 退出码可测）。"""
    argv = sys.argv
    sys.argv = ["matrix_geom.py"] + (extra if extra is not None else ["--check"]) \
        + ["--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = matrix_geom.main()
    finally:
        sys.argv = argv
    return Result(code, buf.getvalue())


def write_header(base: pathlib.Path, text: str) -> pathlib.Path:
    """（重）写沙箱里的公共头。"""
    inc = base / "include" / "XF"
    inc.mkdir(parents=True, exist_ok=True)
    (inc / "Sample.h").write_text(text, encoding="utf-8")
    return base


def sample_with(row: str) -> str:
    """把样本的数据行换成 `row`（其余部分不动）。"""
    return SAMPLE_HEADER.replace(ROW, row)


def make_tree(base: pathlib.Path, text: str) -> pathlib.Path:
    """造一棵最小沙箱树（公共头 + 失败矩阵块）。"""
    return write_header(base, text)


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
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_matrix_geom_"))
    try:
        base = make_tree(tmp / "base", SAMPLE_HEADER)

        # ── 0 对照：零变异 ⇒ 绿 ───────────────────────────────────────────
        s.begin("CaseBaselineGreen")
        r = run_gate(base)
        s.check(r.code == 0, f"零变异应 exit=0，实为 {r.code}")
        s.contains(r.out, "发现 0 处违规")
        s.contains(r.out, "1 个含失败矩阵块")

        # ── ① 码列起点左移 1 ⇒ 红 ⇒ 撤销 ⇒ 绿 ────────────────────────────
        s.begin("CaseCodeColShiftLeft")
        tree = make_tree(tmp / "m_code", sample_with(
            " *   XfSample_Run  XF_BAD_PARAM    保持原值"))
        r = run_gate(tree)
        s.check(r.code == 1, f"码列左移应 exit=1，实为 {r.code}")
        s.contains(r.out, "MG001")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree)
        s.check(r.code == 0, f"撤销码列左移后应 exit=0，实为 {r.code}")

        # ── ② 出参单元格起点右移 1 ⇒ 红 ⇒ 撤销 ⇒ 绿 ───────────────────────
        s.begin("CaseOutColShiftRight")
        tree = make_tree(tmp / "m_out", sample_with(
            " *   XfSample_Run   XF_BAD_PARAM     保持原值"))
        r = run_gate(tree)
        s.check(r.code == 1, f"出参右移应 exit=1，实为 {r.code}")
        s.contains(r.out, "MG002")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree)
        s.check(r.code == 0, f"撤销出参右移后应 exit=0，实为 {r.code}")

        # ── ③ 分隔线组数变化（3 → 2 / 3 → 4）⇒ 红 ⇒ 撤销 ⇒ 绿 ───────────
        s.begin("CaseSeparatorGroupCount")
        tree = make_tree(tmp / "m_grp", SAMPLE_HEADER.replace(SEP, SEP_2))
        r = run_gate(tree)
        s.check(r.code == 1, f"分隔线 2 组应 exit=1，实为 {r.code}")
        s.contains(r.out, "MG003")
        write_header(tree, SAMPLE_HEADER.replace(SEP, SEP_4))
        r = run_gate(tree)
        s.check(r.code == 1, f"分隔线 4 组应 exit=1，实为 {r.code}")
        s.contains(r.out, "MG003")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree)
        s.check(r.code == 0, f"撤销组数变化后应 exit=0，实为 {r.code}")

        # ── ④ 行前缀形态变化（表头/数据行前缀不一致）──────────────────────
        #    ④-a：数据行换成 3 空格前缀 ⇒ **不得假红**（阴性对照）
        s.begin("CaseRowPrefixFormChange")
        tree = make_tree(tmp / "m_pref", sample_with(ROW_3SP))
        r = run_gate(tree)
        s.check(r.code == 0, f"换行前缀不得假红，应 exit=0，实为 {r.code}")
        s.contains(r.out, "发现 0 处违规")
        #    ④-b：3 空格前缀下码列左移 1 ⇒ **必须红**（换前缀后门禁仍有牙齿）
        tree = make_tree(tmp / "m_pref_bad", sample_with(
            "   XfSample_Run    XF_BAD_PARAM    保持原值"))
        r = run_gate(tree)
        s.check(r.code == 1, f"3 空格前缀下码列左移应 exit=1，实为 {r.code}")
        s.contains(r.out, "MG001")
        #    ④-c：3 空格前缀下出参右移 1 ⇒ 必须红
        tree = make_tree(tmp / "m_pref_bad2", sample_with(
            "   XfSample_Run     XF_BAD_PARAM     保持原值"))
        r = run_gate(tree)
        s.check(r.code == 1, f"3 空格前缀下出参右移应 exit=1，实为 {r.code}")
        s.contains(r.out, "MG002")
        #    ④-d：撤销 ⇒ 绿
        write_header(tree, sample_with(ROW_3SP))
        r = run_gate(tree)
        s.check(r.code == 0, f"撤销前缀形态变异后应 exit=0，实为 {r.code}")

        # ── ⑤ 空块 / 无失败矩阵块的头 ─────────────────────────────────────
        s.begin("CaseEmptyBlock")
        tree = make_tree(tmp / "m_empty", sample_with(""))
        r = run_gate(tree)
        s.check(r.code == 1, f"空块（有记号无表）应 exit=1，实为 {r.code}")
        s.contains(r.out, "MG005")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree)
        s.check(r.code == 0, f"撤销空块变异后应 exit=0，实为 {r.code}")

        s.begin("CaseHeaderWithoutMatrixBlock")
        tree = tmp / "m_noblock"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "NoBlock.h").write_text(
            NO_BLOCK_HEADER, encoding="utf-8")
        r = run_gate(tree)
        s.check(r.code == 0, f"无矩阵块的头不应判红，应 exit=0，实为 {r.code}")
        s.contains(r.out, "1 个无块")

        s.begin("CaseNoMatrixBlockAtAllIsExit2")
        tree = tmp / "m_none"
        (tree / "include" / "XF").mkdir(parents=True)
        (tree / "include" / "XF" / "NoBlock.h").write_text(
            NO_BLOCK_HEADER, encoding="utf-8")
        r = run_gate(tree)
        s.check(r.code == 2, f"整棵树无矩阵块应 exit=2（门禁不可用），实为 {r.code}")

        # ── ⑥ 溢出余量：余量 1 必须放行；余量 0 必须判红 ──────────────────
        s.begin("CaseOverflowSlack")
        tree = make_tree(tmp / "m_slack1", sample_with(ROW_SLACK1))
        r = run_gate(tree)
        s.check(r.code == 0, f"溢出余量 = 1 必须放行，应 exit=0，实为 {r.code}")
        tree = make_tree(tmp / "m_slack0", sample_with(
            ROW + "\n" + ROW_SLACK0))
        r = run_gate(tree)
        s.check(r.code == 1, f"溢出余量 = 0 必须判红，应 exit=1，实为 {r.code}")
        s.contains(r.out, "MG004")
        write_header(tree, sample_with(ROW_SLACK1))
        r = run_gate(tree)
        s.check(r.code == 0, f"撤销余量 0 变异后应 exit=0，实为 {r.code}")

        # ── ⑦ 续行（码列折行）：出参错位必须判红（证明续行没被漏检）──────
        s.begin("CaseContinuationRow")
        tree = make_tree(tmp / "m_cont", sample_with(ROW + "\n" + ROW_CONT))
        r = run_gate(tree)
        s.check(r.code == 0, f"齐平的续行不应判红，应 exit=0，实为 {r.code}")
        tree = make_tree(tmp / "m_cont_bad", sample_with(
            ROW + "\n *                  XF_OOM            保持原值"))
        r = run_gate(tree)
        s.check(r.code == 1, f"续行出参右移应 exit=1，实为 {r.code}")
        s.contains(r.out, "MG002")
        write_header(tree, sample_with(ROW + "\n" + ROW_CONT))
        r = run_gate(tree)
        s.check(r.code == 0, f"撤销续行变异后应 exit=0，实为 {r.code}")

        # ── ⑧ 确定性：两次输出逐字节相同 ─────────────────────────────────
        s.begin("CaseDeterminism")
        a = run_gate(base)
        b = run_gate(base)
        s.check(a.out == b.out, "两次运行输出应逐字节相同")

        # ── ⑨ 真实仓库：**零假红**（当前基线）────────────────────────────
        s.begin("CaseRealRepoZeroFalseRed")
        r = run_gate(REPO)
        s.check(r.code == 0, f"真实仓库应零违规（exit=0），实为 {r.code}")
        s.contains(r.out, "发现 0 处违规")
        res = matrix_geom.analyze(REPO)
        s.check(res["blocks"] > 0, "真实仓库应扫到失败矩阵块")
        s.check(res["lines"] > 0, "真实仓库应判到码行")
        s.check(res["cells"] > 0, "真实仓库应判到出参单元格")
        s.check(len(res["findings"]) == 0,
                f"真实仓库不应有违规，实为 {len(res['findings'])}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestMatrixGeom: asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
