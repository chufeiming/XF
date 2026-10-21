#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/abi.py
#  模块:   tools / gate（G5 ABI 冻结）
#  职责:   公共头**签名 / 枚举 / 结构体字段**快照的生成与漂移比对
#          （`txt/XF/22_接口先行与头文件冻结计划.md`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **接口先行（API-First）的强制点就在这里**：公共头先冻结、后实现，
#      冻结证据是 `docs/ABI/XF_<version>-abi.txt` 快照。任何签名或枚举的
#      漂移都会让 G5 判红，逼变更者走"提升 minor + 重新评审"的显式流程。
#
#      **为什么快照是"派生"而不是手写的**：XK 的 G5 基线路径由 `XK_VERSION_*`
#      宏推导而非手写——手写基线路径曾导致改了版本号而基线仍指向旧文件，
#      于是比对永远通过。本工具的快照路径同样由头文件中的版本宏解析得到。
#
#      **快照按族采集，各族的注释待遇不同**（`FN` 原型 / `EN` 枚举成员 /
#      `FL` 结构体字段）—— 注释**不是**一律不入快照：
#        · `EN`（枚举成员）：**整条成员文本入快照**（`ENUM_RE` 只剥 `/* */`
#          块注释）⇒ 成员**行内**的 `//` / `///<` 尾随注释**进 ABI**
#          ⇒ **改枚举成员的尾随注释 = ABI 变更 = 门禁判红**（不得静默改）；
#        · `FL`（结构体字段）：记 **名字 + 类型 + 数组维数 + 尾随行注释**
#          ⇒ **改字段类型 / 维数 / 尾随注释 = ABI 变更 = 门禁判红**；
#        · `FN`（函数原型）：记**整条原型文本**（返回类型 → 终止 `;`）
#          ⇒ **改签名 = ABI 变更 = 门禁判红**；原型**分号之后**的尾随注释
#          不在原型内 ⇒ 改它不判红。
#      **「改文档零成本」只对文档块成立**（头注 / `/** */` 块 / `///` 块）：
#      文档块不命中任何一条采集判据 ⇒ 不进快照 ⇒ 改它不判红、不必重基线。
#      ⚠ 注释计入漂移会让门禁变成"每次改文档都要跑版本流程"—— 那个担心
#      只对**成员行内注释**成立，而它**本来就该**计入（它就是契约文本）。
#      失效的门禁比没有门禁更危险。
#
#      **【rev2】`FL` 采集口径：名字 + 类型 + 数组维数 + 尾随注释**：
#          **为什么改**：rev1 的 `FL` 行**只记字段名** ⇒ 改**字段类型**、改
#          **数组维数**、改**字段尾随注释**这三类**门禁看不见**（取证实测
#          FL-01 / FL-08 / FL-03 判绿；且 `sizeof` 120→128 是**真布局漂移**）
#          ⇒ rev2 把这三类**纳入冻结** ⇒ **净增 3 类检出、0 项放松**
#          （改名字 / 改顺序 / 增删字段仍判红）。
#          **记什么**：`FL <名字> <类型>[<维数>] ///< <尾随注释>`
#            · **类型**：`FIELD_RE` 白名单原样记（`int32_t` / `double` /
#              `const char*` / `XfRegKind` …）⇒ 类型变 ⇒ 判红；
#            · **数组维数**：**逐维**记（`[64]` / `[3][4]`）⇒ 维数变 ⇒ 判红；
#            · **尾随注释**：记**行注释**（`//` / `///<`）全文（空白归一）
#              ⇒ 注释变 ⇒ 判红（与 `EN` 族对齐）。
#          **不记什么（刻意不记）**：**所属结构体（owner）**、**字节偏移**、
#          **绝对宽度**（`sizeof`）⇒ 不引 owner（方案 B 体积 +28%）、不做
#          结构体级布局指纹（那要把本门禁变成**需编译**的门禁 ⇒ 平台口径
#          锁定 + 32/64 位假红风险）。
#          ⚠ **不记 owner 的残留后果（已知未修的诊断缺陷）**：全仓 **48.1%**
#            的字段名被别的结构体共用 ⇒ 改动这些字段时**判红**但**归属不可
#            定位**。rev2 用**按序对齐**（而非集合差）报出「类型 / 维数 /
#            注释 / 改名 / 增删 / 顺序」，保证**诊断不为空**（不再是「打印
#            0 行」）；但**跨结构体的归属**仍然不可知（owner 化**不在**本项）。
#          ⚠ **`FIELD_RE` 的类型白名单一字未动** ⇒ 失明的 22 个非 const 指针
#            字段**仍然失明** ⇒ 与 `tools/abi_ptr.py` 的**互补**关系不变
#            ⇒ `tests/Unit/Gate/TestAbiPtr.py` 的互补性断言仍然成立。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/contextlib/difflib/io/pathlib/re/
#          shutil/sys/tempfile）
#  导出:   main()（CLI：--root / --check / --accept / --selftest）
#  不变量: ① 零第三方依赖
#          ② 幂等：同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径）
#          ③ 退出码语义不变：`0` = 一致（或未执行）/ `1` = 有漂移
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-21  rev2  `FL` 采集口径扩到「名字 + 类型 + 数组维数 + 尾随
#                      注释」（净增 3 类检出、0 项放松）；新增**按序对齐**的
#                      字段级诊断（判红时不再「打印 0 行」）；新增
#                      `--selftest`（正控 11 条 / 负控 2 条 + 迁移自检）。
#===============================================================================
from __future__ import annotations

import argparse
import contextlib
import difflib
import io
import pathlib
import re
import shutil
import sys
import tempfile

TOOL_VERSION = "rev2"

VER_RE = re.compile(r"#define\s+XF_VERSION_(MAJOR|MINOR|PATCH)\s+(\d+)")
SIG_RE = re.compile(r"^[A-Za-z_][\w \t\*]*\bXf[A-Za-z0-9_]+\s*\([^;{]*\)\s*;", re.M)
ENUM_RE = re.compile(r"typedef\s+enum\s+(\w+)\s*\{(.*?)\}\s*\1\s*;", re.S)
# ⚠ **rev2 只把 rev1 的捕获组改成具名组**（`FIELD_RE` 的**匹配集合与 rev1
#   逐条相同**）⇒ 类型白名单**一字未动** ⇒ 失明集合不变 ⇒ 可比性成立。
FIELD_RE = re.compile(
    r"^\s{4}(?P<type>int32_t|int64_t|uint32_t|uint64_t|double|float|char|"
    r"size_t|Xf\w+|const \w+\*?)\s+(?P<ptr>\**)(?P<name>\w+)\s*(?P<tail>\[|;)",
    re.M)

# ── 快照文本的解析（读回基线，用于字段级诊断）────────────────────────────
FL_LINE_RE = re.compile(r"^FL\s+(\S+)\s*(.*)$")


# =============================================================================
# 采集：字段事实（类型 / 维数 / 尾随注释）
# =============================================================================
def _norm_ws(text: str) -> str:
    """空白归一（连续空白折成单空格 + 去首尾）⇒ 排版改动不算契约漂移。"""
    return " ".join(text.split())


def field_facts(text: str, m: re.Match) -> tuple:
    """一个 `FL` 匹配 → (类型, 维数列表, 尾随注释)。

    ⚠ **维数**：`FIELD_RE` 在 `[` 处收尾（`tail` 组吃掉**第一个**方括号）
      ⇒ 这里从 `m.end()` 起读**方括号对**（逐维；`[3][4]` ⇒ 两个维数）。
    ⚠ **尾随注释**：只取**行注释**（`//` / `///<`）⇒ 与 `EN` 族同款
      （`/* */` 块注释**不记**）⇒ 改块注释（散文噪音）仍判绿。
    """
    typ = _norm_ws(m.group("type")) + m.group("ptr")
    dims: list = []
    pos = m.end()
    if m.group("tail") == "[":
        while True:
            close = text.find("]", pos)
            if close < 0:
                break
            dims.append(_norm_ws(text[pos:close]))
            pos = close + 1
            if pos < len(text) and text[pos] == "[":
                pos += 1
                continue
            break
    eol = text.find("\n", pos)
    line = text[pos:eol] if eol >= 0 else text[pos:]
    note = ""
    if "//" in line:
        note = _norm_ws(line[line.index("//"):])
    return typ, dims, note


def fl_line(name: str, typ: str, dims: list, note: str) -> str:
    """`FL` 条目文本：`FL <名字> <类型>[<维数>] ///< <尾随注释>`。

    ⚠ **名字放在最前** ⇒ 与 rev1 的 `FL <名字>` **逐条可迁移**（同名同序
      ⇒ 一一对应，不删不合并）。
    """
    d = "".join(f"[{x}]" for x in dims)
    line = f"FL {name} {typ}{d}"
    if note:
        line += " " + note
    return line


def parse_fl_line(line: str) -> tuple:
    """`FL` 条目文本 → (名字, 类型, 维数文本, 尾随注释)。

    ⚠ **兼容 rev1 旧格式**（`FL <名字>`）：类型/维数/注释解析为空串 ⇒
      旧基线与新快照比对时**逐条**报出差异（迁移期**看得见**，不静默）。
    """
    m = FL_LINE_RE.match(line)
    if not m:
        return ("", "", "", "")
    name, rest = m.group(1), m.group(2)
    note = ""
    if "//" in rest:
        i = rest.index("//")
        note = rest[i:].strip()
        rest = rest[:i].rstrip()
    dims = ""
    if "[" in rest:
        i = rest.index("[")
        dims = rest[i:].strip()
        rest = rest[:i].rstrip()
    return (name, rest.strip(), dims, note)


# =============================================================================
# 快照
# =============================================================================
def public_headers(root: pathlib.Path) -> list[pathlib.Path]:
    base = root / "include" / "XF"
    return sorted(base.rglob("*.h")) if base.is_dir() else []


def version_of(texts: dict[pathlib.Path, str]) -> str:
    for text in texts.values():
        g = {m.group(1): m.group(2) for m in VER_RE.finditer(text)}
        if {"MAJOR", "MINOR", "PATCH"} <= g.keys():
            return f"{g['MAJOR']}.{g['MINOR']}.{g['PATCH']}"
    return "0.0.0"


def snapshot(root: pathlib.Path) -> str:
    out: list[str] = []
    for h in public_headers(root):
        try:
            text = h.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        rel = h.relative_to(root).as_posix()
        out.append(f"# {rel}")
        for m in SIG_RE.finditer(text):
            out.append("FN " + " ".join(m.group(0).split()))
        for m in ENUM_RE.finditer(text):
            body = re.sub(r"/\*.*?\*/", "", m.group(2), flags=re.S)
            for item in body.split(","):
                item = item.strip()
                if item:
                    out.append(f"EN {m.group(1)}.{item}")
        for m in FIELD_RE.finditer(text):
            typ, dims, note = field_facts(text, m)
            out.append(fl_line(m.group("name"), typ, dims, note))
    return "\n".join(out) + "\n"


# =============================================================================
# 比对诊断：字段级（**按序对齐**，不是集合差）
# =============================================================================
def fl_entries(text: str) -> list:
    """(所属头文件, 条目文本) 逐条（按快照顺序）。"""
    out: list = []
    header = ""
    for line in text.splitlines():
        if line.startswith("# "):
            header = line[2:].strip()
        elif line.startswith("FL "):
            out.append((header, line))
    return out


def _attr_findings(header: str, old_line: str, new_line: str) -> list:
    """同名字段的两条条目 → 属性级差异（类型 / 维数 / 尾随注释）。"""
    on, ot, od, onc = parse_fl_line(old_line)
    _, nt, nd, nnc = parse_fl_line(new_line)
    out: list = []
    if ot != nt:
        out.append(f"  [字段·类型变化] {header}：{on}"
                   f"（{ot or '（未记）'} → {nt or '（未记）'}）")
    if od != nd:
        out.append(f"  [字段·维数变化] {header}：{on}"
                   f"（{od or '（无）'} → {nd or '（无）'}）")
    if onc != nnc:
        out.append(f"  [字段·尾随注释变化] {header}：{on}"
                   f"（{onc or '（无）'} → {nnc or '（无）'}）")
    return out


def field_findings(old_text: str, new_text: str) -> list:
    """基线 vs 当前 → **字段级**诊断（顺序固定：按快照位置）。

    ⚠ **为什么不用集合差**：rev1 的集合差在「字段名被别的结构体共用」时
      （全仓 48.1%）会把改动**顶替**掉 ⇒ 判红却**打印 0 行**。本函数改用
      **按序对齐**（`difflib`）⇒ 每一处改动都能定位到**头文件 + 字段 + 属性**
      ⇒ **诊断不为空**。
    ⚠ **改名配对是位置启发式**：`FL` 行**不带 owner** ⇒ 改名后的新名字若
      与别处同名，归属仍不可知（本项**不引 owner** ⇒ 已知未修的诊断缺陷）。
    """
    old_entries = fl_entries(old_text)
    new_entries = fl_entries(new_text)
    old_lines = [l for _, l in old_entries]
    new_lines = [l for _, l in new_entries]
    old_names = [parse_fl_line(l)[0] for _, l in old_entries]
    new_names = [parse_fl_line(l)[0] for _, l in new_entries]
    findings: list = []
    # ── ① 纯重排（**名字多重集相同、次序不同**）⇒ 单独识别 ──────────────
    #   ⚠ 为什么不交给 `difflib`：它的 LCS 贪心会把「a b ⇒ b a」拆成
    #     「删 a / 增 a」⇒ 读起来像「凭空新增+消失」⇒ 误导。
    if old_names and new_names and sorted(old_names) == sorted(new_names) \
            and old_names != new_names:
        findings.append(f"  [字段·顺序变化] 字段次序变了："
                        f"{' → '.join(old_names[:12])}… ⇒ "
                        f"{' → '.join(new_names[:12])}…")
        # ⚠ **纯重排时不再逐名配对**：条目文本集合相同 ⇒ 属性没变 ⇒ 配对只会
        #   把**不同结构体的同名字段**错配（`FL` 行无 owner ⇒ 全仓 48.1% 的
        #   名字被共用）⇒ 报出**伪**属性变化。⇒ 文本集合不同（重排之外还有
        #   属性改动）时，才交给下面的窗口逻辑逐条比对。
        if sorted(old_lines) != sorted(new_lines):
            findings.extend(_window_findings(old_entries, new_entries,
                                             old_lines, new_lines))
        return findings
    # ── ② 其余情形：按序对齐（属性变化 / 改名 / 增删）──────────────────
    findings.extend(_window_findings(old_entries, new_entries,
                                     old_lines, new_lines))
    return findings


def _window_findings(old_entries: list, new_entries: list,
                     old_lines: list, new_lines: list) -> list:
    """按序对齐（`difflib` 窗口）→ 字段级诊断（属性变化 / 改名 / 增删）。"""
    findings: list = []
    # ⚠ **同头同名的「补配对」通道**：`FL` 行**不带 owner** ⇒ 全局按名字配对
    #   会把**不同结构体的同名字段**错配 ⇒ 属性变化会报在**别的**字段上。
    #   ⇒ 用「(头文件, 名字)」当归属键（头文件是快照里**已知**的层级），
    #     且**只在该头文件内该名字唯一**时配对（多处同名 ⇒ 归属不可知 ⇒ 不猜）。
    old_by_key: dict = {}
    for h, l in old_entries:
        old_by_key.setdefault((h, parse_fl_line(l)[0]), []).append((h, l))
    new_by_key: dict = {}
    for h, l in new_entries:
        new_by_key.setdefault((h, parse_fl_line(l)[0]), []).append((h, l))
    supplement: dict = {}
    for key, olist in old_by_key.items():
        nlist = new_by_key.get(key)
        if nlist and len(olist) == 1 and len(nlist) == 1:
            supplement[key] = (olist[0], nlist[0])
    used: set = set()
    sm = difflib.SequenceMatcher(None, old_lines, new_lines, autojunk=False)
    # ⚠ **先把相邻的变化合成「窗口」**：重排与增删混在一起时，`difflib` 会把
    #   同一处改动拆成「delete + insert」两个 opcode ⇒ 合成窗口后再按名字配对。
    windows: list = []
    prev_equal = True
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == "equal":
            prev_equal = True
            continue
        if windows and not prev_equal:
            w = windows[-1]
            windows[-1] = (min(w[0], i1), max(w[1], i2),
                           min(w[2], j1), max(w[3], j2))
        else:
            windows.append((i1, i2, j1, j2))
        prev_equal = False
    for i1, i2, j1, j2 in windows:
        ob = old_entries[i1:i2]
        nb = new_entries[j1:j2]
        # 窗口内：先按**名字**配对（同名 ⇒ 属性变化），余下的按位置配对（改名）
        old_by_name: dict = {}
        for h, l in ob:
            old_by_name.setdefault(parse_fl_line(l)[0], []).append((h, l))
        new_by_name: dict = {}
        for h, l in nb:
            new_by_name.setdefault(parse_fl_line(l)[0], []).append((h, l))
        leftover_old: list = []
        leftover_new: list = []
        for name, olist in old_by_name.items():
            nlist = new_by_name.get(name)
            if not nlist:
                leftover_old.extend(olist)
                continue
            for (oh, ol), (nh, nl) in zip(olist, nlist):
                used.add((oh, name))
                findings.extend(_attr_findings(oh, ol, nl))
            leftover_new.extend(nlist[len(olist):])
        for name, nlist in new_by_name.items():
            if name not in old_by_name:
                leftover_new.extend(nlist)
        pairs = min(len(leftover_old), len(leftover_new))
        for k in range(pairs):
            (oh, ol), (nh, nl) = leftover_old[k], leftover_new[k]
            on = parse_fl_line(ol)[0]
            nn = parse_fl_line(nl)[0]
            findings.append(f"  [字段·改名] {oh}：{on} → {nn}")
            findings.extend(_attr_findings(oh, ol, nl))
        for h, l in leftover_old[pairs:]:
            if (h, parse_fl_line(l)[0]) in supplement:
                continue          # 由「补配对」通道报属性差异（更准）
            findings.append(f"  [字段·消失] {h}：{l}")
        for h, l in leftover_new[pairs:]:
            if (h, parse_fl_line(l)[0]) in supplement:
                continue
            findings.append(f"  [字段·新增] {h}：{l}")
        on_names = [parse_fl_line(l)[0] for _, l in ob]
        nn_names = [parse_fl_line(l)[0] for _, l in nb]
        if on_names and nn_names and sorted(on_names) == sorted(nn_names) \
                and on_names != nn_names:
            findings.append(f"  [字段·顺序变化] {ob[0][0]}："
                            f"{' → '.join(on_names)} ⇒ {' → '.join(nn_names)}")
    # ── 补配对：窗口里没配上的「同头同名」字段 ⇒ 报属性差异 ──────────────
    for key, ((oh, ol), (nh, nl)) in sorted(supplement.items()):
        if key in used:
            continue
        findings.extend(_attr_findings(oh, ol, nl))
    return findings


def baseline_is_legacy(old_text: str) -> bool:
    """基线里存在**只有名字**的 `FL` 行 ⇒ 基线是 rev1 的「名字级契约」。"""
    for line in old_text.splitlines():
        if line.startswith("FL "):
            if not parse_fl_line(line)[1]:
                return True
    return False


# =============================================================================
# CLI
# =============================================================================
def main() -> int:
    ap = argparse.ArgumentParser(description="XF G5 ABI 快照门禁")
    ap.add_argument("--root", default=".")
    ap.add_argument("--check", action="store_true", help="与基线比对（漂移即红）")
    ap.add_argument("--accept", action="store_true", help="以当前快照覆盖基线")
    ap.add_argument("--selftest", action="store_true", help="跑门禁自测")
    args = ap.parse_args()

    if args.selftest:
        return selftest()

    root = pathlib.Path(args.root).resolve()
    headers = public_headers(root)
    if not headers:
        print("abi: 未找到公共头，跳过（这不是通过，是未执行）", file=sys.stderr)
        return 0

    texts = {h: h.read_text(encoding="utf-8", errors="replace") for h in headers}
    ver = version_of(texts)
    cur = snapshot(root)

    docs = root / "docs" / "ABI"
    baseline = docs / f"XF_{ver}-abi.txt"

    if args.accept:
        docs.mkdir(parents=True, exist_ok=True)
        baseline.write_text(cur, encoding="utf-8")
        print(f"abi: 已接受基线 {baseline.relative_to(root).as_posix()}"
              f"（{len(cur.splitlines())} 条）")
        return 0

    if args.check:
        if not baseline.exists():
            print(f"abi: 基线不存在 {baseline.relative_to(root).as_posix()}",
                  file=sys.stderr)
            print("      请以 `abi.py --accept` 生成首个基线。", file=sys.stderr)
            return 1
        old = baseline.read_text(encoding="utf-8")
        if old == cur:
            print(f"abi: 快照一致（版本 {ver}，{len(cur.splitlines())} 条）")
            return 0
        old_set, new_set = set(old.splitlines()), set(cur.splitlines())
        if baseline_is_legacy(old):
            print("  [口径提示] 基线是 **rev1 名字级契约**（`FL` 行无类型/维数/"
                  "注释）⇒ 本工具现按「名字+类型+维数+尾随注释」级契约比对 ⇒ "
                  "**须以 `--accept` 重基线**（历史可比性口径变更）。")
        for line in sorted(old_set - new_set)[:40]:
            print(f"  - 删除：{line}")
        for line in sorted(new_set - old_set)[:40]:
            print(f"  + 新增：{line}")
        findings = field_findings(old, cur)
        for line in findings[:80]:
            print(line)
        if len(findings) > 80:
            print(f"  …（字段级诊断其余 {len(findings) - 80} 条略）")
        print("abi: 公共头契约漂移。变更须走「提升 minor + 接口评审」。",
              file=sys.stderr)
        return 1

    print(cur, end="")
    return 0


# =============================================================================
# 自测（`--selftest`）：正控 11 条 / 负控 2 条 + 迁移自检
# =============================================================================
SELFTEST_HEADER = """/*==============================================================================
 *  XF — 最小公共头（`tools/abi.py --selftest` 用）
 *============================================================================*/
#ifndef XF_SAMPLE_H
#define XF_SAMPLE_H

#define XF_VERSION_MAJOR 0
#define XF_VERSION_MINOR 1
#define XF_VERSION_PATCH 0

/**
 * @brief 样例回调。
 * @param[in] ctx 上下文。
 */
typedef void (*XfSampleFn)(void* ctx);

/**
 * @brief 样例枚举。
 */
typedef enum XfSampleKind {
    XfSampleKindNone = 0,
    XfSampleKindFull = 1   ///< 全量
} XfSampleKind;

/**
 * @brief 样例函数。
 * @param[in] ctx 上下文。
 * @return 0 成功。
 */
int32_t XfSample_Run(void* ctx);

typedef struct XfSample {
    int32_t     structSize;  ///< 首字段：尺寸
    double      value;       ///< 数值
    char        text[64];    ///< 文本缓冲
    XfSampleFn  onEvent;     ///< 回调槽
} XfSample;

#endif /* XF_SAMPLE_H */
"""

MEM_VALUE = "    double      value;       ///< 数值\n"
MEM_TEXT = "    char        text[64];    ///< 文本缓冲\n"


def _run(root: pathlib.Path, extra: list) -> tuple:
    """在沙箱树里跑本工具的**真实 CLI 路径** ⇒ 退出码可测。"""
    argv = sys.argv
    sys.argv = ["abi.py"] + extra + ["--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = main()
    finally:
        sys.argv = argv
    return code, buf.getvalue()


def _make_tree(base: pathlib.Path, header: str) -> pathlib.Path:
    """造一棵最小沙箱树（公共头 + 已接受的基线）。"""
    inc = base / "include" / "XF"
    inc.mkdir(parents=True, exist_ok=True)
    (inc / "Sample.h").write_text(header, encoding="utf-8")
    (base / "docs" / "ABI").mkdir(parents=True, exist_ok=True)
    code, out = _run(base, ["--accept"])
    if code != 0:
        raise RuntimeError(f"沙箱树基线接受失败：{out}")
    return base


def selftest() -> int:
    """门禁自测：正控（新增检出 4 + 不放松 4 + 不回归 3）/ 负控 2 / 迁移自检。

    ⚠ 沙箱落**系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库。
    """
    asserts = 0
    failed = 0
    positives = 0
    negatives = 0

    def check(cond: bool, msg: str) -> None:
        nonlocal asserts, failed
        asserts += 1
        if not cond:
            failed += 1
            print(f"  [FAIL] {msg}")

    def contains(text: str, needle: str, msg: str) -> None:
        nonlocal asserts, failed
        asserts += 1
        if needle not in text:
            failed += 1
            print(f"  [FAIL] {msg}（输出里没有 {needle!r}）\n"
                  f"         ---- 输出 ----\n{text}\n         ---- 结束 ----")

    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_abi_selftest_"))
    try:
        base = _make_tree(tmp / "base", SELFTEST_HEADER)

        # ── 0 对照：零变异 ⇒ 绿 ───────────────────────────────────────────
        code, out = _run(base, ["--check"])
        check(code == 0, f"零变异应 exit=0，实为 {code}")
        contains(out, "快照一致", "零变异应报「快照一致」")

        # ── 1 正控：字段类型变（int32_t → double）⇒ 红 ──────────────────
        positives += 1
        tree = tmp / "m_type"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("    int32_t     structSize;",
                                     "    double      structSize;"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段类型变应 exit=1，实为 {code}")
        contains(out, "类型变化", "字段类型变的诊断应含「类型变化」")

        # ── 2 正控：字段类型变（int32_t → int64_t，历史真实形态）⇒ 红 ──
        positives += 1
        tree = tmp / "m_type64"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("    int32_t     structSize;",
                                     "    int64_t     structSize;"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段类型变（int64_t）应 exit=1，实为 {code}")
        contains(out, "类型变化", "字段类型变（int64_t）的诊断应含「类型变化」")

        # ── 3 正控：数组维数变（[64] → [65]）⇒ 红 ───────────────────────
        positives += 1
        tree = tmp / "m_dims"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("[64]", "[65]"), encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"数组维数变应 exit=1，实为 {code}")
        contains(out, "维数变化", "数组维数变的诊断应含「维数变化」")

        # ── 4 正控：字段尾随注释改 ⇒ 红（与 `EN` 族对齐）────────────────
        positives += 1
        tree = tmp / "m_note"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("///< 数值", "///< 数值（改过）"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段尾随注释改应 exit=1，实为 {code}")
        contains(out, "尾随注释变化", "尾随注释改的诊断应含「尾随注释变化」")

        # ── 5 正控：字段改名 ⇒ 红（**不放松**：名字没丢）────────────────
        positives += 1
        tree = tmp / "m_rename"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("    double      value;",
                                     "    double      amount;"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段改名应 exit=1，实为 {code}")
        contains(out, "改名", "字段改名的诊断应含「改名」")

        # ── 6 正控：字段顺序交换 ⇒ 红（**不放松**）──────────────────────
        positives += 1
        tree = tmp / "m_reorder"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(MEM_VALUE + MEM_TEXT, MEM_TEXT + MEM_VALUE),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段顺序交换应 exit=1，实为 {code}")
        contains(out, "顺序变化", "字段顺序交换的诊断应含「顺序变化」")

        # ── 7 正控：字段新增 ⇒ 红（**不放松**）──────────────────────────
        positives += 1
        tree = tmp / "m_add"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(
                "} XfSample;",
                "    int32_t     extra;      ///< 新增字段\n} XfSample;"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段新增应 exit=1，实为 {code}")
        contains(out, "字段·新增", "字段新增的诊断应含「字段·新增」")

        # ── 8 正控：字段删除 ⇒ 红（**不放松**）──────────────────────────
        positives += 1
        tree = tmp / "m_del"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(MEM_VALUE, ""), encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段删除应 exit=1，实为 {code}")
        contains(out, "字段·消失", "字段删除的诊断应含「字段·消失」")

        # ── 9 正控：`EN` 族尾随注释改 ⇒ 仍红（**不回归**）──────────────
        positives += 1
        tree = tmp / "m_enum"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("///< 全量", "///< 全量（改过）"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"`EN` 族尾随注释改应仍 exit=1，实为 {code}")

        # ── 10 正控：`FN` 原型文本改 ⇒ 仍红（**不回归**）────────────────
        positives += 1
        tree = tmp / "m_fn"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("int32_t XfSample_Run(void* ctx);",
                                     "int32_t XfSample_Run(const void* ctx);"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"`FN` 原型改应仍 exit=1，实为 {code}")

        # ── 11 正控：`FL` 行的**名字集合**在类型/维数/注释变化时不变 ────
        positives += 1
        tree = tmp / "m_names"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("    double      value;",
                                     "    float       value;"),
            encoding="utf-8")
        old_names = [parse_fl_line(l)[0]
                     for l in (base / "docs" / "ABI" / "XF_0.1.0-abi.txt")
                     .read_text(encoding="utf-8").splitlines()
                     if l.startswith("FL ")]
        code, out = _run(tree, [])
        new_names = [parse_fl_line(l)[0] for l in out.splitlines()
                     if l.startswith("FL ")]
        check(old_names == new_names,
              "改字段类型时 `FL` 名字序列应逐条不变（不丢条目）")

        # ── 12 负控：改散文（块注释 / `@note`）⇒ 仍绿 ──────────────────
        negatives += 1
        tree = tmp / "m_prose"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(
                " * @brief 样例枚举。",
                " * @brief 样例枚举。\n * @note 这是一段散文（改动不应判红）。"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 0, f"改散文（块注释）应 exit=0，实为 {code}")

        # ── 13 负控：改无关文件 ⇒ 仍绿 ─────────────────────────────────
        negatives += 1
        tree = tmp / "m_unrelated"
        shutil.copytree(base, tree)
        (tree / "docs" / "README.md").write_text("无关内容\n", encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 0, f"改无关文件应 exit=0，实为 {code}")

        # ── 14 迁移自检：rev1 口径的字段名序列 == rev2 口径的字段名序列 ──
        legacy = re.compile(r"^\s{4}(?:int32_t|int64_t|uint32_t|uint64_t|double|"
                            r"float|char|size_t|Xf\w+|const \w+\*?)\s+"
                            r"\**(\w+)\s*(?:\[|;)", re.M)
        legacy_names: list = []
        for h in sorted((base / "include" / "XF").rglob("*.h")):
            legacy_names.extend(m.group(1)
                                for m in legacy.finditer(
                                    h.read_text(encoding="utf-8")))
        code, out = _run(base, [])
        new_names = [parse_fl_line(l)[0] for l in out.splitlines()
                     if l.startswith("FL ")]
        check(legacy_names == new_names,
              f"迁移自检：rev1 名字序列应与 rev2 逐条相同"
              f"（{len(legacy_names)} vs {len(new_names)}）")

        # ── 15 确定性：两次运行输出逐字节相同 ───────────────────────────
        code1, out1 = _run(base, [])
        code2, out2 = _run(base, [])
        check(out1 == out2, "两次快照输出应逐字节相同")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"abi --selftest: 正控 {positives} 条 / 负控 {negatives} 条 · "
          f"asserts={asserts} failed={failed}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
