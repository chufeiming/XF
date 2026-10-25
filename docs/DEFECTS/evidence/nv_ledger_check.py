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
            # ★★ C5 必须与 C4 **独立**（**不是** `elif`）—— 负责人 2026-10-25 修（裁定 263 ⑯ 同族）：
            #   原写法的 `elif` 使本分支**永不可达** ⇒ 因为 `RETIRED_NO_CANON`
            #   = {NV-02, NV-03, NV-05} ⊆ `RENAMED` ⇒ 上面那个 `if` **必然先命中**
            #   ⇒ ⇒ 「退役号裸奔」这条判据**从来没有生效过** ⇒ ★ **门禁假绿**
            #   （判据在册、工具在跑、却永远不会红 ⇒ 等于没有这条判据）。
            #   ⇒ 两判据**同权**：一行若带旧号且**不是**别名行 ⇒ 它既**不**计入
            #     C4 的「别名留存」（seen_old 不计它）**也**是「退役号裸奔」⇒ C5 报红。
            #   ⇒ **只加严、零放松**：原 `elif` 判不到的情形，现在判得到。
            #   ⇒ **阳性对照（已实测）**：在一次性副本里抹掉一行 NV-02 的「历史别名」标记
            #     ⇒ 修后 rc=1 并精确报出该行；修前恒绿 ⇒ ⇒ 本判据**有牙齿**。
            if token in RETIRED_NO_CANON and not is_alias_line(line):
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
    # ★ C5 的**反例**（负责人 2026-10-25 补）：C5 此前**不可达** ⇒ ⇒ 从未有过能触发它的
    #   反例 ⇒ ⇒ 依「每条门禁规则必须有能触发它的反例测试」，本条必须自带反例，否则
    #   它连「未验证」都不算（是一条**从未被行使**的判据）。
    #   ⇒ 样本：退役号 NV-02 出现在**非别名行**上（别名标记已在上方样本里给过 ⇒
    #   ⇒ C4 的「别名留存」不受影响 ⇒ 只有 C5 该报红）⇒ ⇒ C5 必须报红。
    #   ⚠ **样本本身不能含标记子串**：`is_alias_line` 是**子串**判据 ⇒ 一行里哪怕
    #   出现「历史别名」四个字的**散文**（例如「未标历史别名」）也会被判成别名行
    #   ⇒ ⇒ 写反例时**不得**在行里提这两个词（我第一版就踩了这个 ⇒ 判据不响 ⇒
    #   ⇒ **先怀疑量具/样本**，不是判据失效）。
    bare = list(lines) + [("t.cpp", 9, "// 退役编号 NV-02 出现在这里\n")]
    v_c5, _ = check(canon, good_ledger, bare)
    if not any(code == "C5" for code, _ in v_c5):
        print("SELFTEST FAIL：退役号裸奔未被 C5 抓到 ⇒ C5 判据失效（不可达？）")
        return 1
    # ★ 反向自检：把同一行**加上**标记 ⇒ C5 **必须不再**报红 ⇒ ⇒ 证明 C5 的判据
    #   确实是「有没有别名标记」，而不是「只要出现退役号就报」。
    marked = list(lines) + [("t.cpp", 9, "// 退役编号 NV-02（历史别名）\n")]
    v_c5b, _ = check(canon, good_ledger, marked)
    if any(code == "C5" for code, _ in v_c5b):
        print("SELFTEST FAIL：已标别名的退役号仍被 C5 报红 ⇒ C5 过宽")
        return 1
    print("SELFTEST OK：阳性对照（统一后 0 违规）· 阴性对照（错位被 C2 抓到）"
          " · C5 反例（退役号裸奔被 C5 抓到）· C5 反向自检（标了别名则不报）")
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
