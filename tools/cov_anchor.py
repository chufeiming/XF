#!/usr/bin/env python3
# =============================================================================
#  XF G-COVER-ANCHOR：18 篇表 B「断言锚」列 · 标识符存在性门禁（只读）
#------------------------------------------------------------------------------
#  文件:   tools/cov_anchor.py · 模块: tools（门禁 · 读数）
#  职责:   解析正本 `txt/XF/18_功能覆盖矩阵.md` 的**表 B**（各族「表 B-x.y｜XF 落地」
#          表）的**「断言锚」列** ⇒ 逐个锚标识符到 `tests/` 内查找 ⇒ 报读数：
#          **锚总数 / 命中 / 未命中 / 未命中清单（含正本行号）**
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#  口径:   **逐条可复算**（表 B 表按**表头内容**定位锚列 · 锚行 = 末列整格单个
#          标识符 · 扫描面 = tests/ 源文件 · 命中 = 标识符边界出现 · 互异口径与
#          行口径并列）⇒ **完整口径与复算命令见
#          `docs/DEFECTS/evidence/cov_anchor_gate.md`**
#  档位:   常规档（默认）= **只报告不判红** rc=0（仅**量具失明**判红：正本/测试面
#          缺失 rc=2 · 锚列找不到 / 表 B 0 行 / 扫描面 0 源文件 rc=1）；诊断档
#          `--strict` = **未命中锚**判红 rc=1（⚠ 锚列尚未重指 ⇒ 必然红 ⇒ **不得**
#          作 CI 阻断门禁；**常规档才是门禁档**）
#  不变量: ① **只读**仓库 ② **默认档 rc=0** ③ 输出**无时间戳/绝对路径** ⇒ 两次
#           运行**逐字节相同** ④ **排除规则可见** ⑤ 每条读数带**正本行号**
#  依赖:   仅 Python 标准库 · 导出: main()（--root/--matrix/--tests/--json/
#           --strict/--selftest） · 变更: 2026-10-24 rev1 初版
# =============================================================================
from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile

IDENT_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")
TOKEN_RE = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
SEP_RE = re.compile(r"^:?-{3,}:?$")
ROW_RE = re.compile(r"(?<!\\)\|")
SRC_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hpp", ".hxx", ".inl", ".ipp", ".py"}
SKIP_DIRS = {".git", "build", "__pycache__", ".cache", "node_modules"}
ANCHOR_HEADER = "断言锚"
FIRST_COL_HEADER = "编号"
DEFAULT_MATRIX = "txt/XF/18_功能覆盖矩阵.md"


def split_row(line: str) -> list[str]:
    """按 `|` 切表格行 —— **不切转义竖线 `\\|`**（否则列数错位）。"""
    s = line.strip()
    s = s[1:] if s.startswith("|") else s
    return [c.replace("\\|", "|").strip() for c in ROW_RE.split(s)]


def norm(cell: str) -> str:
    """归一化单元格：去空白 / 反引号 / 星号（markdown 装饰层）。"""
    return cell.replace("`", "").replace("*", "").strip()


def is_separator(cells: list[str]) -> bool:
    got = [norm(c) for c in cells if norm(c)]
    return bool(got) and all(SEP_RE.match(c) for c in got)


def parse_matrix(text: str) -> tuple[list[dict], list[dict], dict, list[dict], int]:
    """解析正本 ⇒ (表 B 表, 疑似锚列表, 锚→正本行号, 非锚行, 表 B 数据行数)。"""
    lines = text.split("\n")
    tables, suspicious, lines_of, non_anchor = [], [], {}, []
    total, i = 0, 0
    while i < len(lines):
        raw = lines[i]
        norms = [norm(c) for c in (split_row(raw) if raw.strip().startswith("|") else [])]
        if ANCHOR_HEADER not in norms:
            i += 1
            continue
        col = norms.index(ANCHOR_HEADER)
        if norms[0] != FIRST_COL_HEADER:
            suspicious.append({"header_line": i + 1,
                               "reason": "含「断言锚」字样但非表 B 形态（首列非「编号」）⇒ 排除"})
            i += 1
            continue
        j, rows = i + 1, []
        while j < len(lines) and lines[j].strip().startswith("|"):
            rc = split_row(lines[j])
            if not is_separator(rc):
                rows.append((j + 1, rc))
            j += 1
        for lineno, rc in rows:
            total += 1
            cell = rc[col] if col < len(rc) else ""
            plain = norm(cell)
            if plain and IDENT_RE.match(plain):
                lines_of.setdefault(plain, []).append(lineno)
            else:
                non_anchor.append({"line": lineno, "raw": cell if cell else "<缺列>", "table_header_line": i + 1})
        tables.append({"header_line": i + 1, "col": col})
        i = j
    return tables, suspicious, lines_of, non_anchor, total


def index_tests(root: pathlib.Path, tests_dir: pathlib.Path,
                wanted: set[str]) -> tuple[dict[str, list[dict]], int]:
    """扫描 tests/ ⇒ (锚 → 出现位置清单, 扫描到的源文件数)。"""
    occ: dict[str, list[dict]] = {a: [] for a in wanted}
    files = 0
    for dirpath, dirnames, filenames in os.walk(tests_dir):
        dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIRS)
        for fn in sorted(filenames):
            if os.path.splitext(fn)[1].lower() not in SRC_EXTS:
                continue
            path = pathlib.Path(dirpath) / fn
            files += 1
            try:
                rel = path.relative_to(root).as_posix()
                text = path.read_text(encoding="utf-8", errors="replace")
            except (OSError, ValueError):
                continue
            for lineno, line in enumerate(text.split("\n"), 1):
                for m in TOKEN_RE.finditer(line):
                    tok = m.group(0)
                    if tok in occ:
                        kind = "call" if line[m.end():m.end() + 1] == "(" else "mention"
                        occ[tok].append({"file": rel, "line": lineno, "kind": kind})
    return occ, files


def run(root: pathlib.Path, matrix: pathlib.Path, tests_dir: pathlib.Path,
        strict: bool) -> tuple[int, dict]:
    """跑一次读数 ⇒ (rc, payload)。**只读**。"""
    payload: dict = {"tool": "cov_anchor", "mode": "strict" if strict else "report",
                     "root": ".", "matrix": "", "tests_dir": "", "blind": []}

    def blind(msg: str, rc: int) -> tuple[int, dict]:
        payload["blind"].append(msg)
        payload["rc"] = rc
        return rc, payload

    if not root.is_dir():
        return blind(f"根目录不存在：{root}", 2)
    payload["matrix"] = matrix.relative_to(root).as_posix() if matrix.is_relative_to(root) else str(matrix)
    payload["tests_dir"] = tests_dir.relative_to(root).as_posix() if tests_dir.is_relative_to(root) else str(tests_dir)
    if not matrix.is_file():
        return blind(f"正本不存在：{payload['matrix']}", 2)
    if not tests_dir.is_dir():
        return blind(f"测试面不存在：{payload['tests_dir']}", 2)
    tables, suspicious, lines_of, non_anchor, total = parse_matrix(
        matrix.read_text(encoding="utf-8", errors="replace"))
    if not tables:
        return blind("正本内找不到「断言锚」列（表 B 表 = 0）", 1)
    if total == 0:
        return blind("表 B 解析到 0 数据行", 1)
    occ, files = index_tests(root, tests_dir, set(lines_of))
    if files == 0:
        return blind("扫描面 0 源文件（门禁失明）", 1)
    hits, misses = [], []
    for anchor in sorted(lines_of):
        places = occ.get(anchor, [])
        item = {"anchor": anchor, "matrix_lines": lines_of[anchor]}
        if places:
            item["occurrences"] = places
            hits.append(item)
        else:
            misses.append(item)
    payload.update({
        "tables": {"count": len(tables), "header_lines": [t["header_line"] for t in tables],
                   "anchor_col": sorted({t["col"] for t in tables})},
        "suspicious_tables": suspicious,
        "rows": {"total": total, "anchor_rows": sum(len(v) for v in lines_of.values()),
                 "non_anchor_rows": len(non_anchor)},
        "anchors": {"distinct": len(lines_of), "hit": len(hits), "miss": len(misses),
                    "hit_rows": sum(len(h["matrix_lines"]) for h in hits),
                    "miss_rows": sum(len(m["matrix_lines"]) for m in misses)},
        "scan": {"files": files, "extensions": sorted(SRC_EXTS)},
        "hits": hits, "misses": misses, "non_anchor_rows": non_anchor})
    rc = 1 if (strict and misses) else 0
    payload["rc"] = rc
    return rc, payload


def render(payload: dict) -> str:
    """人可读渲染（**不含时间戳 / 绝对路径** ⇒ 逐字节可复现）。"""
    out = [f"cov_anchor: 正本 = {payload.get('matrix', '')} · 测试面 = {payload.get('tests_dir', '')}"]
    if payload.get("blind"):
        out.extend(f"  ✘ [失明] {b}" for b in payload["blind"])
        return "\n".join(out)
    t, r, a = payload["tables"], payload["rows"], payload["anchors"]
    out.append(f"cov_anchor: 表 B 表 = {t['count']} 张（表头行 {','.join(map(str, t['header_lines']))}）"
               f" · 锚列索引 = {t['anchor_col']}（按表头内容定位 · 非写死）")
    out.append(f"cov_anchor: 表 B 数据行 = {r['total']} · 锚行 = {r['anchor_rows']}"
               f" · 非锚行 = {r['non_anchor_rows']} · 互异锚 = {a['distinct']}")
    out.append(f"cov_anchor: 扫描面 = {payload['scan']['files']} 个 tests/ 源文件")
    out.append(f"cov_anchor: 命中 = {a['hit']} · 未命中 = {a['miss']}（互异口径）"
               f" ｜ 命中行 = {a['hit_rows']} · 未命中行 = {a['miss_rows']}（行口径）")
    if payload["hits"]:
        out.append("cov_anchor: 命中清单：")
        out.extend(f"    L{','.join(map(str, h['matrix_lines']))}  {h['anchor']}  ← "
                   + "; ".join(f"{o['file']}:{o['line']}[{o['kind']}]" for o in h["occurrences"][:3])
                   + ("" if len(h["occurrences"]) <= 3 else f" …(+{len(h['occurrences']) - 3})")
                   for h in payload["hits"])
    out.append(f"cov_anchor: 未命中清单（正本行号 · 共 {len(payload['misses'])} 个互异锚）：")
    out.extend(f"    L{','.join(map(str, m['matrix_lines']))}  {m['anchor']}" for m in payload["misses"])
    if payload["non_anchor_rows"]:
        out.append(f"cov_anchor: 非锚行（该列非单个标识符 · 不计入分母 · 共 "
                   f"{len(payload['non_anchor_rows'])} 行）：")
        out.extend(f"    L{nr['line']}  {nr['raw']}" for nr in payload["non_anchor_rows"])
    for s in payload["suspicious_tables"]:
        out.append(f"cov_anchor: [排除] L{s['header_line']} {s['reason']}")
    mode_txt = "诊断档 --strict：未命中判红" if payload["mode"] == "strict" else "常规档：只报告不判红"
    out.append(f"cov_anchor: RC={payload['rc']}（{mode_txt}）")
    return "\n".join(out)


# ── 自测：走**真实 CLI 路径**（子进程 + argv）做阳性/阴性对照 ────────────────
FIXTURE_MATRIX = """# 夹具 · 覆盖矩阵
| 编号 | XF | 优先级 | 批次 | 判定标准（可验证） | 断言锚 |
|---|---|---|---|---|---|
| F1-01 | ◐ | P0 | B4 | 判定标准一 | `CaseSelftestReal` |
| F1-02 | ◻ | P0 | B5 | 判定标准二 | TestSelftestBogus_XYZ |
| F1-03 | ◻ | P0 | B5 | 判定标准三 | — |
"""
FIXTURE_TEST = "void CaseSelftestReal() { }\n"


def _cli(script: pathlib.Path, root: pathlib.Path, *extra: str) -> tuple[int, str, str]:
    proc = subprocess.run([sys.executable, str(script), "--root", str(root), *extra],
                          capture_output=True, text=True)
    return proc.returncode, proc.stdout, proc.stderr


def selftest(script: pathlib.Path) -> int:
    """阳性对照（不存在的标识符必须被报出）+ 阴性对照（真实 Case* 必须被认作命中）。"""
    ok = True

    def check(cond: bool, ok_msg: str, fail_msg: str) -> None:
        nonlocal ok
        if cond:
            print(f"cov_anchor --selftest: {ok_msg}")
        else:
            ok = False
            print(f"  ✘ {fail_msg}", file=sys.stderr)

    with tempfile.TemporaryDirectory(prefix="covanchor-selftest-") as tmp:
        base = pathlib.Path(tmp) / "repo"
        (base / "txt" / "XF").mkdir(parents=True)
        (base / "tests" / "Unit").mkdir(parents=True)
        (base / "txt" / "XF" / "18_功能覆盖矩阵.md").write_text(FIXTURE_MATRIX, encoding="utf-8")
        (base / "tests" / "Unit" / "Sample.cpp").write_text(FIXTURE_TEST, encoding="utf-8")
        bogus = "TestSelftestBogus_XYZ"
        rc, out, _ = _cli(script, base, "--json")
        try:
            data = json.loads(out)
        except json.JSONDecodeError as exc:
            print(f"  ✘ --json 输出不可解析：{exc}", file=sys.stderr)
            return 1
        miss_anchors = [m["anchor"] for m in data["misses"]]
        hit_anchors = [h["anchor"] for h in data["hits"]]
        print(f"cov_anchor --selftest: 互异锚 = {data['anchors']['distinct']} · 命中 = {data['anchors']['hit']} · "
              f"未命中 = {data['anchors']['miss']} · 非锚行 = {data['rows']['non_anchor_rows']}")
        _, out_text, _ = _cli(script, base)
        rc_strict, _, _ = _cli(script, base, "--strict")
        rc1, out1, _ = _cli(script, base)
        rc2, out2, _ = _cli(script, base)
        blind_root = pathlib.Path(tmp) / "blind"
        (blind_root / "txt" / "XF").mkdir(parents=True)
        (blind_root / "txt" / "XF" / "18_功能覆盖矩阵.md").write_text(FIXTURE_MATRIX, encoding="utf-8")
        rc_blind, _, _ = _cli(script, blind_root)
        rows = data["rows"]
        check(rc == 0, f"常规档 rc={rc}（应 0：报告档不判红）", "常规档判红（应 0）")
        check(bogus in miss_anchors, f"阳性对照 ✓ {bogus} 被报出（未命中清单）", f"阳性对照失败：{bogus} 未被报出")
        check("CaseSelftestReal" in hit_anchors, "阴性对照 ✓ CaseSelftestReal 被认作命中", "阴性对照失败：真实 Case* 未命中")
        check(rows["total"] == 3 and rows["anchor_rows"] == 2, f"表 B 行数口径 ✓ total=3 锚行=2", f"表 B 行数口径错：{rows}")
        check(data["misses"][0]["matrix_lines"] == [5], "正本行号 ✓ 未命中项带 L5", "未命中项缺正本行号")
        check(bogus in out_text, "文本输出 ✓ 未命中锚已列出", "文本输出未列出未命中锚")
        check(rc_strict == 1, f"诊断档 --strict rc={rc_strict}（应 1：未命中判红）", "--strict 未判红 ⇒ 工具没牙齿")
        check((rc1, out1) == (rc2, out2), "幂等性 ✓ 两次运行输出逐字节相同", "两次运行输出不一致")
        check(rc_blind != 0, f"测试面缺失 rc={rc_blind}（应非 0：失明须判红）", "测试面缺失却判绿（假绿）")
    print(f"cov_anchor --selftest: {'通过' if ok else '失败'}（每条判据都有能触发它的对照）")
    return 0 if ok else 1


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="XF G-COVER-ANCHOR：18 篇表 B 断言锚 · 标识符存在性门禁")
    ap.add_argument("--root", default=".", help="仓库根目录（默认当前目录）")
    ap.add_argument("--matrix", default=DEFAULT_MATRIX, help=f"正本相对路径（默认 {DEFAULT_MATRIX}）")
    ap.add_argument("--tests", default="tests", help="测试面相对路径（默认 tests）")
    ap.add_argument("--strict", action="store_true", help="诊断档：**未命中锚**按判红处理（默认只报不判红）")
    ap.add_argument("--json", action="store_true", help="机器可读输出（CI / 派工器读）")
    ap.add_argument("--selftest", action="store_true", help="跑阳性/阴性对照（走真实 CLI 路径）")
    args = ap.parse_args(argv)
    if args.selftest:
        return selftest(pathlib.Path(__file__).resolve())
    root = pathlib.Path(args.root).resolve()
    matrix, tests = pathlib.Path(args.matrix), pathlib.Path(args.tests)
    matrix = matrix if matrix.is_absolute() else root / matrix
    tests = tests if tests.is_absolute() else root / tests
    rc, payload = run(root, matrix, tests, args.strict)
    print(json.dumps(payload, ensure_ascii=False, indent=2, sort_keys=False) if args.json
          else render(payload))
    return rc


if __name__ == "__main__":
    sys.exit(main())
