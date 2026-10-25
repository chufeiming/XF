#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""NV 编号唯一性判据（唯一化完成判据 U1/U2/U3 的可执行形式）。

用途
----
把 `docs/DEFECTS/evidence/nv_ledger_unify.md` §5.5 的完成判据变成可复算的门禁候选：
正本 `txt/XF/16_测试与验证方法学.md` §4.1.1 的 NV 台账（**唯一权威编号空间**）
与测试侧 `tests/Numeric/Framework/Analytic.h` 的 `kLedger[]`（实现侧台账）
必须逐条**同号同义**；测试侧独有条目必须带**辅助前缀**且不得占用 NV 号空间；
旧编号必须**以历史别名留存**（不得直接删号）。

用法
----
    python3 docs/DEFECTS/evidence/nv_ledger_check.py --root .
    python3 docs/DEFECTS/evidence/nv_ledger_check.py --root . --selftest

退出码
------
    0 = 唯一化已落地（两侧逐条同号同义 · 别名留存 · 无裸奔退役号）
    1 = 存在违规（逐条打印）
    2 = 用法错

⚠ 现状（commit `cfb82eb`）：本判据**必红**（实测 C2 违规 7 条 + 别名/退役号违规若干）
   ⇒ 这是「它有牙齿」的证据，**不是**新缺陷 ⇒ ⇒ 改名落地后转绿 ⇒ ⇒ 才可考虑注册进 ctest
   （★ 先落地唯一化、再注册门禁，顺序反了 ⇒ 门禁必红 ⇒ CI 假失败）。
"""

import argparse
import os
import re
import sys

# 正本编号 → 该号在测试侧台账里**必须**出现的主题关键词（任一命中即算同义）。
# 依据：nv_ledger_unify.md §2.3 合并对照表（正本 NV-01/04/06/07/08 与测试侧同题）。
KEYWORDS = {
    "NV-01": ("悬臂梁",),
    "NV-04": ("厚壁圆筒", "Lamé"),
    "NV-06": ("层流平板", "平板层流", "Nusselt"),
    "NV-07": ("声腔",),
    "NV-08": ("半无限体", "热传导"),
}

# 测试侧旧编号 → 目标编号（5 条重编号 + 3 条加前缀）。
# 旧编号中的 7 个（NV-02..NV-08）**必须以历史别名留存**（不得直接删号）。
RENAMED = {
    "NV-01": "NV-01",
    "NV-03": "NV-04",
    "NV-04": "NV-08",
    "NV-05": "NV-06",
    "NV-06": "NV-07",
    "NV-02": "AX-01",
    "NV-07": "AX-02",
    "NV-08": "AX-03",
}

# 退役且**不再承载任何正本语义**的旧编号 ⇒ 只允许以「历史别名」形态出现。
RETIRED_NO_CANON = ("NV-02", "NV-03", "NV-05")

ALIAS_MARKERS = ("历史别名", "alias")

CANON_RE = re.compile(r"^[|\s]*\|[ ]*(NV-\d{2})[ ]*\|[ ]*([^|]+?)[ ]*\|", re.M)
LEDGER_RE = re.compile(r"\{[ ]*\"(NV-\d{2}|AX-\d{2})\"[ ]*,[ ]*\"([^\"]*)\"")
ID_RE = re.compile(r"(NV-\d{2}|AX-\d{2})")

CANON_REL = os.path.join("txt", "XF", "16_测试与验证方法学.md")
LEDGER_REL = os.path.join("tests", "Numeric", "Framework", "Analytic.h")
SCAN_REL = os.path.join("tests", "Numeric")


def parse_canon(text):
    """正本台账 → {编号: 主题}（后出现的同号不覆盖 ⇒ C1 单独自查）。"""
    table = {}
    dups = []
    for m in CANON_RE.finditer(text):
        cid = m.group(1)
        if cid in table:
            dups.append(cid)
        table[cid] = m.group(2)
    return table, dups


def parse_ledger(text):
    """测试侧台账 → [(编号, 主题)]。"""
    return [(m.group(1), m.group(2)) for m in LEDGER_RE.finditer(text)]


def is_alias_line(line):
    return any(mk in line for mk in ALIAS_MARKERS)


def check(canon_text, ledger_text, scan_lines):
    """返回 (violations, stats)。violations = [(检查码, 说明)]。"""
    viol = []
    canon, dups = parse_canon(canon_text)
    for cid in sorted(set(dups)):
        viol.append(("C1", "正本台账编号重复：%s" % cid))

    ledger = parse_ledger(ledger_text)
    for cid, topic in ledger:
        if cid.startswith("AX-"):
            continue
        if cid not in KEYWORDS:
            viol.append(("C2", "测试侧台账条目 %s（%s）不在正本对齐表内，"
                               "且未带辅助前缀 ⇒ 撞号风险" % (cid, topic)))
            continue
        if not any(k in topic for k in KEYWORDS[cid]):
            viol.append(("C2", "测试侧台账条目 %s（%s）与正本同号主题不符："
                               "正本 %s = %s" % (cid, topic, cid, canon.get(cid, "?"))))

    for cid in canon:
        if cid.startswith("AX-"):
            viol.append(("C3", "辅助前缀编号 %s 出现在正本号空间内" % cid))

    # 旧号留存（不得直接删号）+ 退役号不得裸奔
    seen_old = set()
    for path, lineno, line in scan_lines:
        for token in ID_RE.findall(line):
            if token in RENAMED and token != "NV-01":
                if is_alias_line(line):
                    seen_old.add(token)
            elif token in RETIRED_NO_CANON and not is_alias_line(line):
                viol.append(("C5", "%s:%d 退役编号 %s 未标为历史别名：%s"
                             % (path, lineno, token, line.strip()[:60])))
    for old in sorted(set(RENAMED) - {"NV-01"}):
        if old not in seen_old:
            viol.append(("C4", "旧编号 %s 在测试侧已无「历史别名」留存 ⇒ 违反"
                              "「不得直接删号」" % old))
    return viol, {"canon": len(canon), "ledger": len(ledger), "lines": len(scan_lines)}


def read(root):
    cpath = os.path.join(root, CANON_REL)
    lpath = os.path.join(root, LEDGER_REL)
    for p in (cpath, lpath):
        if not os.path.isfile(p):
            sys.stderr.write("缺少文件：%s\n" % p)
            return None, None, None
    with open(cpath, encoding="utf-8") as f:
        canon_text = f.read()
    with open(lpath, encoding="utf-8") as f:
        ledger_text = f.read()
    scan = []
    base = os.path.join(root, SCAN_REL)
    for dirpath, _dirs, files in os.walk(base):
        for name in sorted(files):
            if not name.endswith((".h", ".cpp")):
                continue
            p = os.path.join(dirpath, name)
            rel = os.path.relpath(p, root).replace(os.sep, "/")
            with open(p, encoding="utf-8") as f:
                for i, line in enumerate(f, 1):
                    scan.append((rel, i, line))
    return canon_text, ledger_text, scan


def selftest():
    """阳性对照（统一后必须绿）+ 阴性对照（植入错位必须红）。"""
    canon = "| NV-01 | 悬臂梁端部集中力 |\n| NV-04 | 厚壁圆筒 Lamé |\n"
    good_ledger = ('{ "NV-01", "悬臂梁端部集中力", "x" }\n'
                   '{ "NV-04", "厚壁圆筒轴对称拉伸", "x" }\n')
    bad_ledger = '{ "NV-01", "层流平板", "x" }\n'
    lines = [("t.cpp", 1, "// 正本 NV-01（悬臂梁）\n"),
             ("t.cpp", 2, "// 旧编号 NV-03（历史别名）\n"),
             ("t.cpp", 3, "// 旧编号 NV-04（历史别名）\n"),
             ("t.cpp", 4, "// 旧编号 NV-02（历史别名）\n"),
             ("t.cpp", 5, "// 旧编号 NV-05（历史别名）\n"),
             ("t.cpp", 6, "// 旧编号 NV-06（历史别名）\n"),
             ("t.cpp", 7, "// 旧编号 NV-07（历史别名）\n"),
             ("t.cpp", 8, "// 旧编号 NV-08（历史别名）\n")]
    v_ok, _ = check(canon, good_ledger, lines)
    v_bad, _ = check(canon, bad_ledger, lines)
    if v_ok:
        print("SELFTEST FAIL：统一后的样本仍判红 %s" % v_ok)
        return 1
    if not any(code == "C2" for code, _ in v_bad):
        print("SELFTEST FAIL：植入错位未被 C2 抓到")
        return 1
    print("SELFTEST OK：阳性对照（统一后 0 违规）· 阴性对照（错位被 C2 抓到）")
    return 0


def main(argv):
    ap = argparse.ArgumentParser(add_help=True)
    ap.add_argument("--root", default=".")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args(argv)
    if args.selftest:
        return selftest()
    root = args.root
    canon_text, ledger_text, scan = read(root)
    if canon_text is None:
        return 2
    viol, stats = check(canon_text, ledger_text, scan)
    print("NV 编号唯一性判据：正本 %d 条 · 测试侧台账 %d 条 · 扫描 %d 行"
          % (stats["canon"], stats["ledger"], stats["lines"]))
    if not viol:
        print("唯一化已落地：两侧逐条同号同义 · 旧号以历史别名留存 · 无裸奔退役号")
        return 0
    for code, msg in viol:
        print("[%s] %s" % (code, msg))
    print("违规 %d 条 ⇒ 唯一化未完成" % len(viol))
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
