#!/usr/bin/env python3
# =============================================================================
#  XF G-COVER-STAT：正本「进度事实源」数值自洽门禁（只读）
#  ① 18 篇各「表 B」**符号列**逐行实测 ⇒ 与 §16.1 **逐族**计数**逐格比对**
#     （能力项数 / ● / ▲ / ◐ / ◻ / ✖）⇒ 任一格不符 ⇒ rc=1 + 打印「声称 vs 实测」。
#  ② 16 篇 §4.1.1「**测试实现**」列：每行**非空**；列内标识符须在 `tests/` 内
#     **真实存在**（grep 命中 ≥1）⇒ 空单元格 / 指向不存在的符号 ⇒ rc=1。
#  ③ 16 篇 §4.1.1 **NV 号空间结构**：唯一 + 连续（1..N）⇒ 删行（缺号）/ 撞号
#     （重号）⇒ rc=1。★ **不写死「14」**（号数随正本增补而变 ⇒ 写死 = 自造过期
#     缺陷）⇒ 只查**结构** ⇒ 删行必红 · 正常增补不误报。
#  口径: ★ 列数 = **未转义** `|` 数 − 1（`\|` 是内容）⇒ 切列**不得**用 `split("|")`
#     裸切（会把 `\|` 也切开 ⇒ 列数错位 ⇒ 假红）· 符号列按**表头内容**定位 ⇒ 不写死
#     列序 · 「测试实现」列标识符 = 单元格内全部 `[A-Za-z_][A-Za-z0-9_]*` 词元 ⇒ 散文
#     占位（如 `—（测试侧暂无）`）无词元 ⇒ 不误判；**散文占位 ≠ 空**（正本 §4.1.1
#     明文登记 9 条占位 ⇒ 把占位判红 = 假红）⇒ 只把**真空**单元格判红。
#  出口: rc=0 一致 · rc=1 判据被违反 · **rc=2 不可用**（输入缺失 / 0 行 / 结构不识别）
#     ⇒ **拒绝输出「一致」**（解析器坏掉与「无不一致」现象上不可区分 ⇒ 假绿比假红危
#     险）。依赖: 仅标准库 · --root/--matrix/--method/--tests/--selftest
#  自测: --selftest = **11 项**对照（阴性 1 · 阳性 7 · 不可用 1 · 边界 2）
#  版权: Copyright (c) 2026 XF Project, Apache-2.0 · 2026-10-25 rev2
# =============================================================================
from __future__ import annotations
import argparse, pathlib, re, sys

ROW_RE, SEP_RE = re.compile(r"(?<!\\)\|"), re.compile(r"^:?-{3,}:?$")
IDENT_RE = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
FAM_RE, ITEM_RE, NV_RE = (re.compile(r"^F(\d+)\b"), re.compile(r"^F(\d+)-\d+$"),
                          re.compile(r"^NV-\d+$"))
SYMBOLS = ("●", "▲", "◐", "◻", "✖")
DEF_MATRIX, DEF_METHOD, DEF_TESTS = ("txt/XF/18_功能覆盖矩阵.md",
                                      "txt/XF/16_测试与验证方法学.md", "tests")
SRC_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hpp", ".hxx", ".inl", ".ipp",
            ".py", ".txt", ".in", ".cmake", ".json", ".md"}
SKIP_DIRS = {".git", "build", "__pycache__", ".cache", "node_modules"}


def split_row(line):
    """按**未转义**的 `|` 切表格行（`\\|` 是内容）—— **不得**用 `split("|")` 裸切。"""
    s = line.strip()
    if not s.startswith("|"):
        return []
    cs = ROW_RE.split(s)[1:]
    if cs and not cs[-1].strip() and s.endswith("|"):
        cs = cs[:-1]
    return [c.replace("\\|", "|").strip() for c in cs]


def norm(cell):
    return cell.replace("`", "").replace("*", "").strip()


def iter_tables(lines):
    out, i, n = [], 0, len(lines)
    while i < n:
        if not lines[i].strip().startswith("|"):
            i += 1
            continue
        j, blk = i, []
        while j < n and lines[j].strip().startswith("|"):
            blk.append((j + 1, lines[j]))
            j += 1
        sep = [norm(c) for c in split_row(blk[1][1]) if norm(c)] if len(blk) >= 2 else []
        if sep and all(SEP_RE.match(c) for c in sep):
            out.append((split_row(blk[0][1]), [(ln, split_row(t)) for ln, t in blk[2:]]))
        i = j
    return out


def tab_b_tables(lines):
    """各「表 B」：表头含「编号」+「XF」⇒ XF 列**按表头定位**（不写死列序）。"""
    return [(h.index("XF"), body) for hdr, body in iter_tables(lines)
            for h in [[norm(c) for c in hdr]] if len(h) >= 2 and h[0] == "编号" and "XF" in h]


def parse_stats(lines):
    """§16.1 统计表：按表头定位「能力项数」列与 5 个符号列 ⇒ 不写死列序。"""
    for hdr, body in iter_tables(lines):
        h = [norm(c) for c in hdr]
        if "能力项数" not in h:
            continue
        scol = {s: next((i for i, c in enumerate(h) if c.startswith(s)), None) for s in SYMBOLS}
        if any(v is None for v in scol.values()):
            continue
        icol = h.index("能力项数")
        used = set(scol.values()) | {icol}
        fcol = next((i for i in range(len(h)) if i not in used), 0)
        cols = [icol] + [scol[s] for s in SYMBOLS]
        fams = {}
        for ln, cs in body:
            key = norm(cs[fcol]) if len(cs) > fcol else ""
            mm = FAM_RE.match(key)
            if key != "合计" and not mm:
                continue
            try:
                vals = [int(norm(cs[c])) for c in cols]
            except (IndexError, ValueError):
                continue
            fams["合计" if key == "合计" else "F" + mm.group(1)] = (ln, "合计行" if key == "合计" else key, vals)
        if fams:
            return {"fams": fams, "icol": icol, "scol": scol}
    return None


def check_matrix(lines):
    """18 篇：逐行实测表 B 符号列 ⇒ 与 §16.1 逐族计数逐格比对 ⇒ (实测, 违规, 统计表)。"""
    per, tables, rows = {}, 0, 0
    for xi, body in tab_b_tables(lines):
        tables += 1
        for ln, cs in body:
            mm = ITEM_RE.match(norm(cs[0])) if cs else None
            if not mm:
                continue
            rows += 1
            sym = norm(cs[xi]) if xi < len(cs) else ""
            if sym not in SYMBOLS:
                continue  # 非法/空符号 ⇒ 该行不计入 ⇒ 能力项数格不符（仍判红）
            fam = "F" + mm.group(1)
            per.setdefault(fam, {})
            per[fam][sym] = per[fam].get(sym, 0) + 1
    meas = {"tables": tables, "rows": rows, "per": per,
            "tot": {s: sum(p.get(s, 0) for p in per.values()) for s in SYMBOLS}}
    st = parse_stats(lines)
    viol = []
    if tables == 0:
        viol.append(("量具", "不可用", "18 篇未定位到表 B（表头含「编号」+「XF」）", "—", "—"))
    elif rows == 0:
        viol.append(("量具", "不可用", f"18 篇表 B 解析到 0 行（表数 = {tables}）⇒ 拒绝输出「一致」", "—", "—"))
    elif st is None:
        viol.append(("量具", "不可用", "18 篇未定位到 §16.1 统计表（表头含「能力项数」+ 5 个符号列）", "—", "—"))
    else:
        order = lambda f: (1, 0) if f == "合计" else (0, int(f[1:]))
        tot = {"能力项数": rows}
        tot.update({s: meas["tot"][s] for s in SYMBOLS})
        if "合计" not in st["fams"]:
            viol.append(("18篇 §16.1", "合计", "合计行", "<缺失>", "—"))
        for fam in sorted(st["fams"], key=order):
            _, label, cl = st["fams"][fam]
            got = tot if fam == "合计" else per.get(fam, {})
            gitems = tot["能力项数"] if fam == "合计" else sum(got.values())
            if cl[0] != gitems:
                viol.append(("18篇 §16.1", "能力项数", label, str(cl[0]), str(gitems)))
            for k, s in enumerate(SYMBOLS):
                if cl[k + 1] != got.get(s, 0):
                    viol.append(("18篇 §16.1", s, label, str(cl[k + 1]), str(got.get(s, 0))))
        for fam in sorted(set(per) - set(st["fams"]), key=order):
            viol.append(("18篇 §16.1", "族", fam, "<无该族>", str(sum(per[fam].values()))))
    return meas, viol, st


def nv_id_violations(ids):
    """NV 号空间结构：唯一 + 连续（1..N）⇒ 缺号 / 重号 ⇒ rc=1。

    ★ **不写死「14」**：号数会随正本增补而变 ⇒ 写死 = 自造过期缺陷 ⇒
    ⇒ 只查**结构**（连续 + 唯一）⇒ 删行 / 撞号必红 · 正常增补不误报。
    """
    nums, dup = {}, []
    for i in ids:
        m = re.match(r"^NV-(\d+)$", i)
        if not m:
            continue
        n = int(m.group(1))
        if n in nums:
            dup.append(i)
        else:
            nums[n] = i
    if not nums:
        return []
    w = max(len(i.split("-")[1]) for i in nums.values())
    out = [("重号", i) for i in dup]
    out += [("缺号", "NV-%0*d" % (w, n)) for n in range(1, max(nums) + 1) if n not in nums]
    return out


def measure_method(lines, blob):
    """§4.1.1「测试实现」列：每行非空 + 列内标识符须在 `tests/` 内真实存在。

    口径：**非空** = 单元格非空白 ⇒ 散文占位（如 `—（测试侧暂无）`）**不算空**
    （正本 §4.1.1 明文登记 9 条占位 ⇒ 把占位判红 = 假红）⇒ ⇒ 只把**真空**
    单元格判红 · 有标识符者另查 `tests/` 命中。
    """
    cands = []
    for hdr, body in iter_tables(lines):
        h = [norm(c) for c in hdr]
        if "测试实现" not in h:
            continue
        col = h.index("测试实现")
        rows = [(ln, cs) for ln, cs in body if cs and NV_RE.match(norm(cs[0]))]
        if rows:
            cands.append((col, rows))
    if len(cands) != 1:
        return {"error": f"16 篇「测试实现」列候选表 = {len(cands)}（须恰为 1）⇒ 结构不可识别"}
    col, rows = cands[0]
    empty, missing, checked, hits = [], [], 0, 0
    ids = [norm(cs[0]) for _, cs in rows]
    for ln, cs in rows:
        ident, cell = norm(cs[0]), (cs[col].strip() if col < len(cs) else "")
        if not cell:
            empty.append((ln, ident))
            continue
        toks = IDENT_RE.findall(cell)
        checked += len(toks)
        hits += sum(1 for t in toks if t in blob)
        missing += [(ln, ident, t) for t in toks if t not in blob]
    return {"rows": len(rows), "empty": empty, "missing": missing, "checked": checked,
            "hits": hits, "ids": ids, "idviol": nv_id_violations(ids)}


def analyze_lines(m_lines, d_lines, blob):
    """⇒ 结果：rc + 违规清单 + 实测量（确定性；同一输入逐位相同）。"""
    fac, viol = {}, []
    meas, mv, st = check_matrix(m_lines)
    viol += mv
    fac.update(tabb_tables=meas["tables"], tabb_rows=meas["rows"], tabb_fams=len(meas["per"]))
    if st is not None:
        fac.update(stat_fams=len(st["fams"]) - ("合计" in st["fams"]),
                   stat_total="有" if "合计" in st["fams"] else "缺",
                   measured_items=meas["rows"], measured_symbols=meas["tot"])
    mm = measure_method(d_lines, blob)
    if mm.get("error"):
        viol.append(("量具", "不可用", mm["error"], "—", "—"))
    else:
        fac.update(nv_rows=mm["rows"], nv_checked=mm["checked"], nv_hits=mm["hits"],
                   nv_ids="%s..%s" % (mm["ids"][0], mm["ids"][-1]) if mm["ids"] else "—")
        viol += [("16篇 §4.1.1", "测试实现", f"{i}（第 {ln} 行 · 该列为空）", "非空", "<空>")
                 for ln, i in mm["empty"]]
        viol += [("16篇 §4.1.1", "符号不存在", f"{i}（第 {ln} 行 · {t}）", "tests/ 内命中 ≥1", "0 命中")
                 for ln, i, t in mm["missing"]]
        viol += [("16篇 §4.1.1", "NV 编号", f"{i}（{k}）", "唯一且连续", k)
                 for k, i in mm["idviol"]]
    rc = 2 if any(v[1] == "不可用" for v in viol) else (1 if viol else 0)
    return {"rc": rc, "viol": viol, "facts": fac}


def tests_blob(tests_dir):
    files = [p for p in sorted(tests_dir.rglob("*")) if p.is_file()
             and p.suffix.lower() in SRC_EXTS and not any(x in SKIP_DIRS for x in p.parts)]
    return "\n".join(p.read_text(encoding="utf-8", errors="ignore") for p in files), len(files)


def analyze(matrix, method, tests_dir):
    """读盘入口：缺失输入 ⇒ rc=2（不可用）；否则 ⇒ analyze_lines。"""
    bad = [f"{key} 不存在：{p}" for p, key in ((matrix, "18 篇"), (method, "16 篇"))
           if not p.is_file()]
    if not tests_dir.is_dir():
        bad.append(f"测试面目录不存在：{tests_dir}")
    if bad:
        return {"rc": 2, "viol": [("量具", "不可用", m, "—", "—") for m in bad], "facts": {}}
    blob, n = tests_blob(tests_dir)
    if not n:
        msg = f"测试面无文本源文件：{tests_dir}"
        return {"rc": 2, "viol": [("量具", "不可用", msg, "—", "—")], "facts": {}}
    res = analyze_lines(matrix.read_text(encoding="utf-8").splitlines(),
                         method.read_text(encoding="utf-8").splitlines(), blob)
    res["facts"]["tests_files"] = n
    return res


def render(res, stream=sys.stdout):
    """打印事实 + 违规（声称 vs 实测）+ 出口码语义。"""
    fac, out = res["facts"], ["covstat：正本「进度事实源」数值自洽门禁（只读）"]
    out += [f"  {k:8s} : {fac[k]}" for k in ("root", "matrix", "method", "tests") if k in fac]
    if "tabb_rows" in fac:
        ms = fac.get("measured_symbols", {})
        out.append(f"  实测     : 表 B 表数 = {fac['tabb_tables']} · 能力项行数 = {fac['tabb_rows']} · "
                   f"族数 = {fac['tabb_fams']} · §16.1 族行数 = {fac.get('stat_fams', 0)} · 合计行 = "
                   f"{fac.get('stat_total', '—')} · 能力项 = {fac.get('measured_items', 0)}"
                   + "".join(f" · {s} {ms.get(s, 0)}" for s in SYMBOLS))
    if "nv_rows" in fac:
        out.append(f"  16篇4.1.1: 行数 = {fac['nv_rows']} · 号段 = {fac.get('nv_ids', '—')} · 校验标识符 = "
                   f"{fac['nv_checked']} · 命中 = {fac['nv_hits']} · tests/ 文本文件 = "
                   f"{fac.get('tests_files', 0)}")
    for where, kind, target, claimed, measured in res["viol"]:
        out.append(f"✘ [{where}] {target} ⇒ {kind}"
                   if kind in ("不可用", "测试实现", "符号不存在", "NV 编号")
                   else f"✘ [{where}] {target} · {kind}：声称 {claimed} · 实测 {measured}")
    out.append("covstat: 一致（rc=0）" if res["rc"] == 0 else
               "covstat: 不可用（rc=2）⇒ 拒绝输出「一致」" if res["rc"] == 2 else
               f"covstat: 不一致（rc=1）· 违规 {len(res['viol'])} 处")
    print("\n".join(out), file=stream)


def set_cell(text, line_no, col, value):
    lines = text.splitlines()
    cs = split_row(lines[line_no - 1])
    cs[col] = value
    lines[line_no - 1] = "| " + " | ".join(c.replace("|", "\\|") for c in cs) + " |"
    return "\n".join(lines) + ("\n" if text.endswith("\n") else "")


def drop_line(text, line_no):
    """删掉第 line_no 行（1-based）⇒ 阳性对照「删行必红」。"""
    lines = text.splitlines()
    del lines[line_no - 1]
    return "\n".join(lines) + ("\n" if text.endswith("\n") else "")


def dup_line(text, line_no):
    """复制第 line_no 行并插在其后 ⇒ 阳性对照「撞号必红」。"""
    lines = text.splitlines()
    lines.insert(line_no, lines[line_no - 1])
    return "\n".join(lines) + ("\n" if text.endswith("\n") else "")


def selftest(root):
    """对照自测（11 项）：阴性 1 · 阳性 7（§16.1 格错 / 表 B 符号错 / 测试实现清空 /
    用例名不存在 / NV 删行 / NV 撞号 / 表 B 符号非法）· 不可用 1（0 行 ⇒ rc=2）·
    边界 2（未转义竖线口径 vs 朴素 split("|")）。"""
    matrix, method, tests = root / DEF_MATRIX, root / DEF_METHOD, root / DEF_TESTS
    if not matrix.is_file() or not method.is_file():
        print("✘ covstat --selftest: 正本缺失 ⇒ 无法自测", file=sys.stderr)
        return 1
    m_text, d_text = matrix.read_text(encoding="utf-8"), method.read_text(encoding="utf-8")
    m_lines, d_lines = m_text.splitlines(), d_text.splitlines()
    blob, _ = tests_blob(tests)
    st0 = parse_stats(m_lines)
    if st0 is None:
        print("✘ covstat --selftest: 18 篇未定位到 §16.1 统计表", file=sys.stderr)
        return 1
    fam0 = sorted(st0["fams"])[0]
    sym0 = next((s for s in SYMBOLS
                 if any(norm(cs[0]).startswith(fam0 + "-") and norm(cs[xi]) == s
                        for xi, body in tab_b_tables(m_lines) for _, cs in body)), None)
    if sym0 is None:
        print("✘ covstat --selftest: 18 篇未找到可作对照样本的符号行", file=sys.stderr)
        return 1
    c0 = st0["fams"][fam0][2][SYMBOLS.index(sym0) + 1]
    tb = [(xi, ln) for xi, body in tab_b_tables(m_lines) for ln, cs in body
          if cs and norm(cs[0]).startswith(fam0 + "-") and norm(cs[xi]) == sym0][0]
    nvs = [(norm(cs[0]), ln, h.index("测试实现")) for hdr, body in iter_tables(d_lines)
           for ln, cs in body if cs and NV_RE.match(norm(cs[0]))
           for h in [[norm(c) for c in hdr]] if "测试实现" in h]
    nv = next(((ln, col) for ident, ln, col in nvs if ident == "NV-01"), None)
    nv5 = next(((ln, col) for ident, ln, col in nvs if ident == "NV-05"), None)
    if nv is None or nv5 is None:
        print("✘ covstat --selftest: 16 篇未定位到 NV-01 / NV-05 行", file=sys.stderr)
        return 1
    tb_bad = [(xi, ln) for xi, body in tab_b_tables(m_lines) for ln, cs in body
              if cs and norm(cs[0]).startswith(fam0 + "-")][0]
    strip = "\n".join(l for l in m_lines if not (l.strip().startswith("|")
                     and ITEM_RE.match(norm(split_row(l)[0] if split_row(l) else ""))))
    # (名称, 18 篇文本, 16 篇文本, 期望 rc, 期望 (kind, target 前缀), (声称, 实测) 校验)
    cases = [
        ("阴性（真实数据）", m_text, d_text, 0, [], None),
        ("阳性①：§16.1 单格错", set_cell(m_text, st0["fams"][fam0][0], st0["scol"][sym0], str(c0 - 1)),
         d_text, 1, [(sym0, fam0)], (str(c0 - 1), str(c0))),
        ("阳性①b：表 B 符号错", set_cell(m_text, tb[1], tb[0], "◻"), d_text, 1,
         [(sym0, fam0), ("◻", fam0)], None),
        ("阳性②：测试实现清空", m_text, set_cell(d_text, nv[0], nv[1], ""), 1,
         [("测试实现", "NV-01")], None),
        ("阳性③：用例名不存在", m_text, set_cell(d_text, nv[0], nv[1], "`CaseNV01Ghost_NotExisting`"),
         1, [("符号不存在", "NV-01")], None),
        ("阳性④：NV 行被删（缺号）", m_text, drop_line(d_text, nv5[0]), 1,
         [("NV 编号", "NV-05")], None),
        ("阳性⑤：NV 行被复制（重号）", m_text, dup_line(d_text, nv5[0]), 1,
         [("NV 编号", "NV-05")], None),
        ("阳性⑥：表 B 符号非法", set_cell(m_text, tb_bad[1], tb_bad[0], "◆"), d_text, 1,
         [("能力项数", fam0)], None),
        ("不可用：0 行 ⇒ rc=2", strip, d_text, 2, [("不可用", "")], None),
    ]
    ok = tot = 0
    for name, mt, dt, exp_rc, exp, pair in cases:
        tot += 1
        res = analyze_lines(mt.splitlines(), dt.splitlines(), blob)
        hit = [v for v in res["viol"] if any(v[1] == k and v[2].startswith(p) for k, p in exp)]
        changed = mt != m_text or dt != d_text
        good = changed == (exp_rc != 0) and res["rc"] == exp_rc and len(hit) == len(exp)
        if good and pair:
            good = any(v[3] == pair[0] and v[4] == pair[1] for v in hit)
        ok += 1 if good else 0
        print(("  ✓ " if good else "  ✘ ") + f"{name}（rc={res['rc']} · 报出 "
              + " ".join(f"{v[1]}@{v[2]}" for v in res["viol"]) + "）")
    probe = "| a | b \\| c | d |"
    cells, naive = split_row(probe), len(probe.strip().strip("|").split("|"))
    for good, msg in ((len(cells) == 3 and cells[1] == "b | c",
                       f"边界：未转义竖线口径正确（{len(cells)} 列）"),
                      (naive != len(cells),
                       f"边界：朴素 split(\"|\") 得 {naive} 列 ⇒ 假红风险成立")):
        tot += 1
        ok += 1 if good else 0
        print(("  ✓ " if good else "  ✘ ") + msg)
    print(f"covstat --selftest: {'通过' if ok == tot else '失败'}（{ok}/{tot} 项对照通过）")
    return 0 if ok == tot else 1


def detect_root(explicit):
    """根目录定位：显式 `--root` 优先 ⇒ 否则从**脚本自身所在目录**向上找含正本的
    目录 ⇒ ⇒ ctest 的默认工作目录（实测 `build/dev/tests`）下也能跑 ⇒ 否则
    「找不到正本」= **假红**（量具不可用 ≠ 判据被违反）。"""
    if explicit:
        return pathlib.Path(explicit).resolve()
    here = pathlib.Path(__file__).resolve().parent
    for p in [here] + list(here.parents):
        if (p / DEF_MATRIX).is_file():
            return p
    return pathlib.Path(".").resolve()


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="XF G-COVER-STAT：18 篇 §16.1 统计 vs 全表实测 · 16 篇 §4.1.1「测试实现」列完整性门禁")
    ap.add_argument("--root", default=None,
                    help="仓库根目录（默认：脚本自身向上自动定位含正本的目录）")
    ap.add_argument("--matrix", default=DEF_MATRIX, help=f"18 篇相对路径（默认 {DEF_MATRIX}）")
    ap.add_argument("--method", default=DEF_METHOD, help=f"16 篇相对路径（默认 {DEF_METHOD}）")
    ap.add_argument("--tests", default=DEF_TESTS, help=f"测试面目录（默认 {DEF_TESTS}）")
    ap.add_argument("--selftest", action="store_true", help="对照自测（11 项：阴性/阳性/不可用/边界）")
    args = ap.parse_args(argv)
    root = detect_root(args.root)
    matrix, method, tests = (pathlib.Path(x) for x in (args.matrix, args.method, args.tests))
    matrix, method, tests = (p if p.is_absolute() else root / p for p in (matrix, method, tests))
    if args.selftest:
        return selftest(root)
    res = analyze(matrix, method, tests)
    rel = lambda p: str(p.relative_to(root)) if p.is_relative_to(root) else str(p)
    res["facts"].update(root=str(root), matrix=rel(matrix), method=rel(method), tests=rel(tests))
    render(res)
    return res["rc"]


if __name__ == "__main__":
    sys.exit(main())
