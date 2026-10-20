#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/matrix_geom.py
#  模块:   tools / gate（G15 失败矩阵块几何门禁）
#  职责:   对每个公共头的「入口失败矩阵」块**逐数据行**做列位几何判定：
#          ① 码列起点 == 分隔线**第二组**起点；② 出参**单元格**起点 == 分隔线
#          **第三组**起点；③ 码列不得侵入出参区（溢出余量 ≥ 1）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这道门禁**：XF 的失败矩阵是**契约表**，而契约表一旦列位
#      歪了，**读表的人与读文的人看到的是两张表**。本仓已经为此付过一次代价：
#      `Solver/LayerCtx.h` 的失败矩阵块**从未做过几何对齐**（标签行「失败状态码」
#      偏 −1、「出参」偏 −6、数据行码列偏 +1、出参偏 +2）⇒ 表内**三者互不齐**，
#      读者无法判断「这一列到底管到哪」（D-10 裁定 76 认定的**唯一真错位块**）。
#      ⇒ 几何正确性**必须机器化**：人眼扫不出「差 1 列」这种缺陷，而机器能。
#
#      **口径（依 D-10 裁定 76，负责人已裁）**：
#        · **锚点 = 单元格起点**（出参区第一个非空白字符），**不取值文本起点**
#          ⇒ `x 保持原值` / `report 回填` 这类带 ASCII 标记词的单元格**不判红**
#          （值文本起点会因标记词宽度假偏差 ⇒ 那是**假红**，假红会让门禁被整体
#          忽略 ⇒ `24 篇 §8`）；
#        · **允许多子项**（同一入口的出参可有多个子项，如 `Linalg/Sparse.h` 的
#          `x 保持原值` / `report 回填` / `status`）——**本门禁只判列位，不判
#          子项个数**（子项语义边界归散文层，由 `prose_matrix_check` 一族承担）；
#        · **零白名单 / 零豁免机制**：本门禁**没有登记表**，也没有 `--strict`
#          可升级的项 ⇒ 判据只许变严，不存在「登记即豁免」的滥用面。
#
#      **列位基准（唯一口径，最易踩坑处）**：几何测量**回到原始行取字符下标**
#      （`failmatrix._strip_comment_prefix` 会 `strip()` 掉行首空白 ⇒ 丢失列位）
#      ⇒ **分隔线的组起点与数据行的列起点都在同一套「原始行字符下标」上比较**。
#      ⚠ **矩阵块有两种行前缀**（全仓 15 个头是第二种）：
#        ① 表头行 / 分隔线行 / 多数数据行：` *   `（**5 字符**）；
#        ② 部分数据行：**3 空格**（无 `*`，如 `Solver/Convergence.h` /
#           `Solver/Fluid.h` / `IO/Stream.h` 等 15 个头）。
#      ⇒ 若把两侧**剥掉前缀**再比列位，两侧基准不一致 ⇒ **整块假红**
#      （差值恰为前缀长度差 2）。⇒ 本工具**只在切词时**跳过前缀
#      （`_content_origin`），**列位下标始终是原始行下标**。
#      ⚠ 切词时跳过前缀这一步**不可省**：块注释的续行前缀 `*` 本身就是一个
#      **非空白 token** ⇒ 不跳过它，续行的首 token 就是 `*` ⇒ 续行的码列
#      起点被读成「没有码」⇒ 该行的出参单元格**整行漏检**（假绿）。
#
#      **余量口径**：「码列 → 出参列的溢出余量」= 出参列起点与**末码末字符**
#      之间的**空列数**（= `G3` − 末码末字符下标 − 1）。全仓最小 = **1**
#      （如 `Comp/Registry.h:213` / `Linalg/Backend.h:405`）⇒ **余量 1 必须
#      放行**（余量 ≤ 0 ⇒ 码列已侵入出参区 ⇒ 判红）。
#      ⚠ **行宽不判红**：块内最宽行 **120 列**（5 个块顶满 lint 硬限）⇒ 本门禁
#      **不**把行宽算作违规（行宽归 `tools/lint.py` 的 L003）。
#
#      **矩阵解析器的唯一来源**：`tools/failmatrix.py` 的 `parse_matrix()`（import
#      复用，**只读**）—— 本仓踩过「自己另写一个解析器 ⇒ 同样的坑再踩一次」
#      的坑（块锚点对措辞不敏感的 rev4 修复就在那个解析器里）
#      ⇒ **本工具不另写矩阵定位逻辑**。
#
#      **退出码语义**（对齐 `tools/abi_ptr.py` / `tools/deadopts.py`）：
#      `0` = 通过（无违规）；`1` = 有违规；`2` = 门禁**自身不可用**
#      （公共头基数为 0 / 扫描到 0 个矩阵块 / 参数错）⇒ 「扫了 0 个块」是 2，
#      **绝不是 0**（假绿纪律）。
#
#      **已知覆盖缺口（宁可承认，不假装覆盖）**：
#      ① **不判入口列（第一组起点）**：全仓 15 个头的数据行用 3 空格前缀 ⇒
#         入口名落在第 3 列而分隔线第一组在第 5 列（**整仓 42 块皆然**）
#         ⇒ 判入口列会对这 15 个头**整块假红** ⇒ 本门禁**只判码列与出参列**
#         （这两列全仓 42 块精确齐平，裁定 76 已复核）。
#      ② **不判标签行（表头）的列位**：标签行含 CJK（`失败状态码` / `出参`）
#         ⇒ 其**字符下标**与**显示列宽**分叉（一个 CJK 字 = 1 下标 / 2 显示列）
#         ⇒ 标签行列位不可靠，判它必然假红 ⇒ 不判。
#      ③ **不判子项个数与子项语义**（见「口径」段）⇒ 多子项的头只要**每个**
#         子项的**单元格起点**齐平即放行。
#      ④ **不判块宽 / 行宽**（归 L003）⇒ 5 个顶满 120 列的块不会被本门禁误伤。
#      ⑤ **只覆盖含失败矩阵块的头**：没有矩阵块的头本门禁**不覆盖**
#         （没有表就没有列位问题）⇒ 头数在汇总行里单列，供人工清点。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/pathlib/re/sys/tempfile）
#           + `tools/failmatrix.py`（**只读复用**其矩阵解析器）
#  导出:   main()（CLI：--root / --check / --selftest）
#  不变量: ① 同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径/遍历序）
#          ② 零第三方依赖
#          ③ 公共头或矩阵块基数为 0 ⇒ 退出码 2（绝不报「通过」）
#          ④ **零白名单 / 零豁免**：没有登记表，也没有可升级项
#          ⑤ 自测样本只落系统临时目录（绝不写进仓库）
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G15 落地：MG001 码列起点错位 / MG002 出参单元格
#                          起点错位 / MG003 分隔线组数异常 / MG004 码列侵入出参区
#                          / MG005 有记号但解析不出块；矩阵解析复用
#                          `failmatrix.parse_matrix`；`--check` + `--selftest`；
#                          退出码语义 0/1/2 对齐 `abi_ptr` / `deadopts`）
#==============================================================================
from __future__ import annotations

import argparse
import contextlib
import io
import pathlib
import re
import shutil
import sys
import tempfile

_HERE = pathlib.Path(__file__).resolve().parent
if str(_HERE) not in sys.path:
    sys.path.insert(0, str(_HERE))

import failmatrix as fm            # ← 矩阵解析器的**唯一**来源（只读复用）

# ── 规则号（本工具独立编号空间，与 L0xx/P0xx/PM0xx/F0xx/DO0xx 互不冲突）────
RULE_CODE_COL = "MG001"      # 码列起点 ≠ 分隔线第二组起点
RULE_OUT_COL = "MG002"       # 出参单元格起点 ≠ 分隔线第三组起点
RULE_GROUPS = "MG003"        # 分隔线组数 ≠ 3（列位不可定位）
RULE_OVERFLOW = "MG004"      # 码列侵入出参区（溢出余量 < 1）
RULE_EMPTY_BLOCK = "MG005"   # 有「入口失败矩阵」记号但解析不出表（空块）

RULES = (RULE_CODE_COL, RULE_OUT_COL, RULE_GROUPS, RULE_OVERFLOW,
         RULE_EMPTY_BLOCK)

# ── 形态常量 ───────────────────────────────────────────────────────────────
DASH_CHARS = "-─—"           # 分隔线的三种横线字符（与 failmatrix 同款）
TOKEN_RE = re.compile(r"\S+")
BLANK = " \t"


class Finding:
    """一条判红发现（格式与 `failmatrix.Finding` 同款）。"""

    __slots__ = ("path", "line", "rule", "msg")

    def __init__(self, path: str, line: int, rule: str, msg: str) -> None:
        self.path, self.line, self.rule, self.msg = path, line, rule, msg

    def __str__(self) -> str:
        return f"{self.path}:{self.line}: [{self.rule}] {self.msg}"


# =============================================================================
# 基础工具
# =============================================================================
def _read_lines(path: pathlib.Path) -> list[str]:
    try:
        return path.read_text(encoding="utf-8").splitlines()
    except (UnicodeDecodeError, OSError):
        return []


def _rel(root: pathlib.Path, path: pathlib.Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()


def _content_origin(raw: str) -> int:
    """返回**内容起点**（列位下标仍在原始行上）。

    跳过：① 行首空白；② 块注释续行前缀的 `*` 及其后的空白。
    ⚠ **只用于切词的起点**，**不是**列位基准 —— 列位一律用原始行字符下标
    （见文件头「列位基准」段）。
    ⚠ **跳过 `*` 不可省**：`*` 本身是一个非空白 token ⇒ 不跳过它，续行的首
    token 就是 `*` ⇒ 续行被读成「无码行」⇒ 出参单元格整行漏检（假绿）。
    """
    i = 0
    n = len(raw)
    while i < n and raw[i] in BLANK:
        i += 1
    if i < n and raw[i] == "*":
        i += 1
        while i < n and raw[i] in BLANK:
            i += 1
    return i


def _dash_groups(raw: str) -> list:
    """分隔线里各组横线的 (起点下标, 长度) —— **起点是原始行下标**。"""
    out: list = []
    i = 0
    n = len(raw)
    while i < n:
        if raw[i] in DASH_CHARS:
            j = i
            while j < n and raw[j] in DASH_CHARS:
                j += 1
            out.append((i, j - i))
            i = j
        else:
            i += 1
    return out


def _analyse_row(raw: str) -> tuple:
    """分析一行码行 ⇒ (入口起点, 码列首字符下标, 码列末字符下标+1, 出参起点)。

    · **码列** = 入口名之后**连续**的「码 token 或 `/`」的一段；
    · **码列首字符下标** = 第一个**码 token** 的起点（`/` 不算码）；
    · **出参起点** = 码列末字符之后（或入口名之后）的**第一个非空白字符**；
      码列为空且无入口名时无出参起点（-1）。
    ⚠ **出参起点取「码列之后」而不是「G3 之后」**：否则码列一旦侵入出参区
    （MG004），出参起点会被读成码列里的字符 ⇒ 两条规则互相掩盖。
    """
    origin = _content_origin(raw)
    toks = [(m.start(), m.end(), m.group())
            for m in TOKEN_RE.finditer(raw, origin)]
    entry_i = -1
    for k, (_s, _e, t) in enumerate(toks):
        if fm.ENTRY_RE.match(t):
            entry_i = k
            break
    k = entry_i + 1 if entry_i >= 0 else 0
    code_first = -1
    code_end = -1
    while k < len(toks):
        t = toks[k][2]
        if t == "/":
            if code_first >= 0:
                code_end = toks[k][1]
            k += 1
            continue
        if fm.CODE_TOKEN_RE.match(t):
            if code_first < 0:
                code_first = toks[k][0]
            code_end = toks[k][1]
            k += 1
            continue
        break
    base = code_end
    if base < 0 and entry_i >= 0:
        base = toks[entry_i][1]
    out_start = -1
    if base >= 0:
        m = TOKEN_RE.search(raw, base)
        if m:
            out_start = m.start()
    ent_start = toks[entry_i][0] if entry_i >= 0 else -1
    return ent_start, code_first, code_end, out_start


def _separator_index(lines: list[str], block_line: int) -> int:
    """定位矩阵块的**分隔线行**（0 基下标；-1 = 找不到）。

    ⚠ **口径与 `failmatrix._parse_matrix_at` 逐字一致**：从块锚点（记号行）
    往下找**第一条**分隔线 ⇒ 本工具定位到的表区间与 G14 门禁**同构**。
    """
    for i in range(block_line - 1, min(len(lines), block_line - 1 + 400)):
        if fm._is_separator(fm._strip_comment_prefix(lines[i])):
            return i
    return -1


def _code_lines(rows: list, orphans: list) -> set:
    """本块的**码行**行号集合（1 基）：入口行 ∪ 码所在行 ∪ 孤儿码行。

    ⚠ **集合来源一律取自 `failmatrix.parse_matrix` 的返回值** ⇒ 本工具
      **不另写一份表区间规则**（另写 ⇒ 同样的坑再踩一次）。
    """
    out: set = set()
    for r in rows:
        out.add(r.line)
        for _tok, ln in r.codes:
            out.add(ln)
    for ln, _tok in orphans:
        out.add(ln)
    return out


# =============================================================================
# 主体
# =============================================================================
def analyze(root: pathlib.Path) -> dict:
    """扫整棵树：逐块定位 ⇒ 逐数据行做列位几何判定。"""
    inc = root / "include" / "XF"
    headers: list = []
    if inc.is_dir():
        headers = sorted(inc.rglob("*.h"))
    findings: list = []
    blocks = 0
    no_block = 0
    empty_block = 0
    n_rows = 0            # 入口数据行（每行一个入口）
    n_cont = 0            # 续行（码列折行，无入口名）
    n_lines = 0           # 被判定的码行总数
    n_cells = 0           # 出参单元格数
    for h in headers:
        rel = _rel(root, h)
        lines = _read_lines(h)
        rows, orphans, block_line = fm.parse_matrix(lines)
        marks = [i + 1 for i, ln in enumerate(lines) if fm.MATRIX_MARK in ln]
        if not rows and not orphans:
            if marks:
                empty_block += 1
                findings.append(Finding(
                    rel, marks[0], RULE_EMPTY_BLOCK,
                    "本头有「入口失败矩阵」记号，但**解析不出表**（空块）⇒ "
                    "失败矩阵契约缺失（记号在 ⇒ 读者以为有表）"))
            else:
                no_block += 1
            continue
        blocks += 1
        sep = _separator_index(lines, block_line)
        if sep < 0:
            findings.append(Finding(
                rel, block_line, RULE_GROUPS,
                "矩阵块**找不到分隔线行** ⇒ 列位无从定位（不猜）"))
            continue
        groups = _dash_groups(lines[sep])
        if len(groups) != 3:
            findings.append(Finding(
                rel, sep + 1, RULE_GROUPS,
                f"分隔线有 **{len(groups)} 组**（应为 3 组：入口列 / 码列 / 出参列）"
                f" ⇒ 列位口径不可定位"))
            if len(groups) < 3:
                continue
        g2 = groups[1][0]
        g3 = groups[2][0]
        code_lines = _code_lines(rows, orphans)
        entry_lines = {r.line for r in rows}
        n_rows += len(rows)
        n_cont += len(code_lines) - len(entry_lines)
        n_lines += len(code_lines)
        for ln in sorted(code_lines):
            raw = lines[ln - 1]
            _ent, code_first, code_end, out_start = _analyse_row(raw)
            if code_first >= 0 and code_first != g2:
                findings.append(Finding(
                    rel, ln, RULE_CODE_COL,
                    f"码列首字符 @ **{code_first}** ≠ 分隔线第二组起点 @ **{g2}**"
                    f"（偏差 {code_first - g2:+d}）⇒ 该行的失败状态码不在码列"))
            if code_end >= 0:
                slack = g3 - code_end
                if slack < 1:
                    findings.append(Finding(
                        rel, ln, RULE_OVERFLOW,
                        f"码列末字符 @ **{code_end - 1}** 与出参列起点 @ **{g3}** "
                        f"之间**无空列**（溢出余量 {slack} < 1）⇒ 码列侵入出参区"))
            if out_start >= 0:
                n_cells += 1
                if out_start != g3:
                    findings.append(Finding(
                        rel, ln, RULE_OUT_COL,
                        f"出参单元格起点 @ **{out_start}** ≠ 分隔线第三组起点 "
                        f"@ **{g3}**（偏差 {out_start - g3:+d}）⇒ 该行的出参"
                        f"不在出参列"))
    return {"headers": len(headers), "blocks": blocks, "no_block": no_block,
            "empty_block": empty_block,
            "rows": n_rows, "cont": n_cont, "lines": n_lines,
            "cells": n_cells, "findings": findings}


def run(root: pathlib.Path) -> tuple:
    """门禁主体：分析 → 打印 → 退出码。返回 (退出码, 分析结果)。"""
    res = analyze(root)
    if res["headers"] == 0:
        print("matrix_geom: 未找到公共头（include/XF/*.h）——这不是通过，是未执行",
              file=sys.stderr)
        return 2, res
    if res["blocks"] == 0 and not res["findings"]:
        print("matrix_geom: 扫到 **0 个**失败矩阵块——这不是通过，是未执行",
              file=sys.stderr)
        return 2, res
    for fd in res["findings"]:
        print(f"  {fd}")
    tally: dict = {}
    for fd in res["findings"]:
        tally[fd.rule] = tally.get(fd.rule, 0) + 1
    parts = "、".join(f"{r} {tally[r]}" for r in RULES if tally.get(r)) or "0"
    print(f"matrix_geom: 扫描 {res['headers']} 个公共头"
          f"（{res['blocks']} 个含失败矩阵块 / {res['no_block']} 个无块，"
          f"本门禁不覆盖"
          + (f" / {res['empty_block']} 个空块" if res["empty_block"] else "")
          + "）")
    print(f"matrix_geom: 判定 {res['lines']} 个码行"
          f"（{res['rows']} 个入口数据行 / {res['cont']} 个续行）"
          f" / {res['cells']} 个出参单元格")
    print(f"matrix_geom: 发现 {len(res['findings'])} 处违规（{parts}）")
    return (1 if res["findings"] else 0), res


# =============================================================================
# 自测：反例样本（`--selftest`）
# =============================================================================
# ⚠ **样本的列位是手工排的** ⇒ 自测先断言「正例真的齐平」（零违规），
#   排歪了自测立刻红（⇒ 样本自身不可能是假绿）。
#   分隔线组起点：入口列 @5 · 码列 @20 · 出参列 @36。
SAMPLE_HEADER = """/*==== 盒式头（门禁自测样本）====*/
#ifndef XF_SAMPLE_H
#define XF_SAMPLE_H

/* ---------------------------------------------------------------------------
 *  入口失败矩阵（自测样本）
 *
 *   入口             失败状态码           出参
 *   -------------- --------------- ---------
 *   XfSample_Run   XF_BAD_PARAM    保持原值
 *   -------------- --------------- ---------
 */
int32_t XfSample_Run(void);

#endif /* XF_SAMPLE_H */
"""

# ⚠ **另一种行前缀形态**（3 空格、无 `*`）——全仓 15 个头的真实形态：
#   **列位下标不变**（码列 @20 / 出参列 @36）⇒ 必须**零违规**（不得假红）。
SAMPLE_HEADER_3SP = SAMPLE_HEADER.replace(
    " *   XfSample_Run   XF_BAD_PARAM    保持原值",
    "   XfSample_Run     XF_BAD_PARAM    保持原值")


def _write_sample(base: pathlib.Path, text: str) -> pathlib.Path:
    inc = base / "include" / "XF"
    inc.mkdir(parents=True, exist_ok=True)
    (inc / "Sample.h").write_text(text, encoding="utf-8")
    return base


def selftest() -> int:
    """反例自测：正例必须绿、反例必须红（样本只落系统临时目录）。"""
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_matrix_geom_"))
    ok = True

    def expect(label: str, text: str, want: int) -> None:
        nonlocal ok
        tree = _write_sample(tmp / label, text)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code, res = run(tree)
        if code != want:
            print(f"  ✘ {label}：应 exit={want}，实为 {code}"
                  f"（{[str(f) for f in res['findings']]}）", file=sys.stderr)
            ok = False

    try:
        # 正例：5 字符前缀 ⇒ 零违规
        expect("good", SAMPLE_HEADER, 0)
        # 正例：3 空格前缀（列位下标不变）⇒ **不得假红**
        expect("good3sp", SAMPLE_HEADER_3SP, 0)
        # 反例：码列起点左移 1 ⇒ 必须红
        expect("bad_code", SAMPLE_HEADER.replace(
            "XfSample_Run   XF_BAD_PARAM", "XfSample_Run  XF_BAD_PARAM"), 1)
        # 反例：出参单元格起点右移 1 ⇒ 必须红
        expect("bad_out", SAMPLE_HEADER.replace(
            "XF_BAD_PARAM    保持原值", "XF_BAD_PARAM     保持原值"), 1)
        # 反例：分隔线组数变化（3 组 → 2 组）⇒ 必须红
        expect("bad_groups", SAMPLE_HEADER.replace(
            "-------------- --------------- ---------",
            "-------------- ----------------------- ---------"), 1)
        # 反例：3 空格前缀下码列左移 1 ⇒ 必须红（证明换前缀后门禁仍有牙齿）
        expect("bad3sp_code", SAMPLE_HEADER_3SP.replace(
            "XfSample_Run     XF_BAD_PARAM", "XfSample_Run    XF_BAD_PARAM"), 1)
        # 反例：空块（有记号但无数据行）⇒ 必须红
        expect("bad_empty", SAMPLE_HEADER.replace(
            " *   XfSample_Run   XF_BAD_PARAM    保持原值\n", ""), 1)
        # 无矩阵块的头 ⇒ 不覆盖（零违规），但**整棵树无块** ⇒ 退出码 2
        empty = tmp / "empty"
        (empty / "include" / "XF").mkdir(parents=True)
        (empty / "include" / "XF" / "Empty.h").write_text(
            "#ifndef XF_EMPTY_H\n#define XF_EMPTY_H\n#endif\n", encoding="utf-8")
        code, _res = run(empty)
        if code != 2:
            print(f"  ✘ 无矩阵块应 exit=2（门禁不可用），实为 {code}",
                  file=sys.stderr)
            ok = False
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print(f"matrix_geom --selftest: {'通过' if ok else '失败'}")
    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G15：失败矩阵块几何门禁（码列 / 出参列的列位判定）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true",
                    help="只校验（默认行为，本工具从不写盘）：有违规返回非 0")
    ap.add_argument("--selftest", action="store_true",
                    help="跑反例自测：造违规样本 ⇒ 必须被抓到（样本只在临时目录）")
    args = ap.parse_args()
    if args.selftest:
        return selftest()
    root = pathlib.Path(args.root).resolve()
    if not root.is_dir():
        print(f"matrix_geom: 仓库根不存在：{root}", file=sys.stderr)
        return 2
    code, _res = run(root)
    return code


if __name__ == "__main__":
    sys.exit(main())
