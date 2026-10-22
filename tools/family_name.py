#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/family_name.py
#  模块:   tools / gate（G-FAMILY-NAME 族名引用口径门禁）
#  职责:   族名（公共头枚举成员）在公共头散文里的**引用口径**门禁：
#          简称不算错，但凡用简称处，其所属族必须在**同一头**可被反查（族锚）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **裁定依据**：`docs/DEFECTS/D-10-dense-rulings.md` 裁定 87
#      （**按符号名搜「裁定 87」定位**）。要点（照做，不自行改判）：
#        ① 简称**不算错**（裁定 173 的全名化制度只针对状态码）⇒ 门禁
#           **不强制全名化** ⇒ 只管「**同头并存收口**」：**凡用简称处，
#           其所属清单的族必须在同一头某处出现一次** ⇒ 读者可反查；
#        ② **分场景**：**表内不动**（密集数据区，简称可读性优先）·
#           **表外散文**才是判定面 ⇒ 判据必须能区分表内 / 表外；
#        ③ **独立新门禁**（**否决**并入 `tools/prose_matrix_check.py`）：
#           负责人实测 `tools/failmatrix.py` 的 `resolve_code` 会把散文里
#           指「单元形状」的 `SHAPE` 解析成状态码 `XF_LINALG_SHAPE` ⇒
#           并入必假 PM001 ⇒ 本门禁**自含解析器**、码集与状态码登记表隔离；
#        ④ **登记 ≠ 豁免**：消歧登记每次运行照常打印、单列计数、
#           `--strict` 可判红、**删掉登记行即恢复判红**（借 ALIASES 范式）；
#        ⑤ `include/XF/Core/Status.h` 的枚举**不算族表**（那是状态码登记表）；
#        ⑥ 两表短名撞名的消歧规则**由本门禁的基线逐条给出**（待负责人裁定）。
#
#      **判据（可机械执行）**：
#        · **族表** = 公共头 `typedef enum XfName { … } XfName;` 的枚举成员
#          （**排除** `Core/Status.h`，裁定 87⑤）；
#        · **简称（tail）** = 成员名去掉该族**公共前缀**（前缀 = 族成员
#          最小/最大名的公共前缀截到最后一个 `_`）；
#        · **符号语境判别**（**不用裸 token**）：含 `_` 的**多词记号**恒为
#          符号引用（英文散文里不存在这种记号 ⇒ 误报面为零）；**单词记号**
#          须有符号语境证据（在反引号内 / 紧邻符号分隔符 / 紧邻另一 ALLCAPS
#          记号），且**单词 tail 只报不判**（与英文散文词不可机械区分）；
#        · **表内 / 表外**：注释块内「首条分隔行～末条分隔行」之间的行
#          （分隔行 = 至少两段 `-`/`=` 组构成的列分隔行）判为**表内**
#          ⇒ 裁定 87②「表内不动」；盒式头的单段 `-----` 分隔线**不算**
#          表分隔行；
#        · **变更记录区**（盒式头「变更:」段之后、含 `YYYY-MM-DD revN`
#          的行）**不判**（裁定 173④「变更记录不改」）；
#        · **族锚**：该头（代码或散文）出现候选族的**族类型名**（`XfXxx`）
#          或该族**任一成员全名**（`XF_...`）⇒ 读者可在同头反查；
#        · **撞名 tail**（族尾 ∩ 状态码末段）**逐条登记域判定**：
#          `FAMILY-DOMAIN`（归族域，锚查族）/ `CODE-DOMAIN`（归码域，锚查
#          码）/ `BOTH`（归并集，锚查任一）—— 域判定由**树内引用证据机械
#          推出**（`--accept` 生成）；**删掉登记行**即改回族域判定 ⇒
#          族锚缺失即判红（裁定 87⑥「登记待裁」的落点）。
#
#      **规则号**（编号空间与 `lint.py` / `plancheck.py` / `failmatrix.py` 独立）：
#        FN001 族锚缺失（表外散文里的**多词**族简称，同头反查不到）⇒ 判红
#        FN002 族名简称清单与公共头族表漂移 ⇒ 判红
#        FN003 消歧登记行缺**域判定**或**理由** ⇒ 判红
#        FN004 撞名 tail **未登记**消歧规则 ⇒ 提示（`--strict` 判红）
#
#      **退出码语义**（对齐 `tools/abi_ptr.py` / `tools/typedef_prose.py`）：
#        `0` = 通过；`1` = 有违规；`2` = **门禁自身不可用**（族名简称清单
#        缺失 / 基线缺失 / 公共头 0 个 / 族 0 个 / 有判不了的声明）⇒
#        「扫了 0 个却显示通过」是最恶劣的假绿。
#
#      **零白名单 / 零豁免**：**没有**「跳过某些头 / 某些族」的名单 ——
#      每个公共头、每个族一律进扫描、进判定。登记只登记**事实**（这个
#      tail 在两表之间撞名 ⇒ 归哪一域），**不放宽**任何判据。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/pathlib/re/sys）
#  导出:   main()（CLI：--root / --check / --accept / --strict / --report /
#          --emit-family-table）
#  不变量: ① 零第三方依赖
#          ② 幂等：同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径）
#          ③ 扫描基数为 0 ⇒ 退出码 2（绝不报「通过」）
#          ④ 登记项每次运行照常打印（登记 ≠ 豁免 ⇒ 不许静默放过）
#          ⑤ 基线路径**由版本宏派生**（不得手写死路径）
#          ⑥ **只写自己的基线**：`--accept` 只写
#             `docs/ABI/XF_<ver>-family-name.txt`，**永不触碰**既有快照
#             （`XF_<ver>-abi.txt` / `XF_<ver>-abi-ptr.txt` / 族名简称清单
#             一个字都不动）
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G-FAMILY-NAME 族名引用口径门禁：族锚判定 +
#                          符号语境判别 + 表内/表外分场景 + 两表撞名消歧
#                          登记；零白名单；自含解析器）
#===============================================================================
from __future__ import annotations

import argparse
import pathlib
import re
import sys

TOOL_VERSION = "rev1"
TOOL_MARK = "tools/family_name.py"

# ── 路径常量 ──────────────────────────────────────────────────────────────
LIST_DOC = "docs/DEFECTS/evidence/family_name_list.md"
STATUS_HEADER = "include/XF/Core/Status.h"
FAMILY_FENCE = "```family-table"

VER_RE = re.compile(r"#define\s+XF_VERSION_(MAJOR|MINOR|PATCH)\s+(\d+)")

# ── 规则号（与 `lint.py` / `plancheck.py` / `failmatrix.py` 各自独立）────
R_FN001 = "FN001"   # 族锚缺失（表外散文里的多词族简称，同头反查不到）
R_FN002 = "FN002"   # 族名简称清单与公共头族表漂移
R_FN003 = "FN003"   # 消歧登记行缺「规则 + 理由」
R_FN004 = "FN004"   # 撞名 tail 未登记（须逐条给出消歧规则）→ --strict

ENUM_RE = re.compile(r"typedef\s+enum\s+([A-Za-z_][A-Za-z0-9_]*)\s*(?::\s*[A-Za-z_][A-Za-z0-9_]*)?\s*\{")
MEMBER_RE = re.compile(r"^([A-Za-z_][A-Za-z0-9_]*)\s*(=|$)")

# 变更记录区（裁定 173④）
CHANGELOG_MARK = "变更:"
REV_LINE_RE = re.compile(r"20\d\d-\d\d-\d\d\s+rev\d+")
# 表分隔行：至少两段 `-`/`=`/`+`/`*`/`_` 组（盒式头的单段 `-----` **不算**）
TABLE_SEP_RE = re.compile(r"^[-=+*_]{4,}(\s+[-=+*_]{4,})+$")
# 符号语境证据用的分隔符
SYM_SEP = set("/|,;、（）()[]{}<>：:＝=＋+&*·—-")
# 状态码登记表里的码（`#define XF_xxx XF_MAKE_STATUS(...)` 与 `XF_OK`）
STATUS_DEFINE_RE = re.compile(r"^#define\s+(XF_[A-Z0-9_]+)\s+(\(0\)|XF_MAKE_STATUS)")


class GateUnavailable(Exception):
    """门禁自身不可用（退出码 2）——**绝不静默变绿**。"""


# =============================================================================
# 词法：剥注释 / 抽注释
# =============================================================================
def strip_comments(text: str) -> str:
    """源码 → 等长空格串（**保留换行** ⇒ 行号不漂移）。

    ⚠ 字符串/字符字面量内的 `//` 与 `/*` 不是注释 ⇒ 先做字面量状态机。
    """
    out: list = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            q = c
            out.append(c)
            i += 1
            while i < n:
                if text[i] == "\\" and i + 1 < n:
                    out.append(text[i:i + 2])
                    i += 2
                    continue
                out.append(text[i])
                if text[i] == q:
                    i += 1
                    break
                if text[i] == "\n":
                    break
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                out.append(" ")
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            out.append("  ")
            i += 2
            while i < n:
                if text[i] == "*" and i + 1 < n and text[i + 1] == "/":
                    out.append("  ")
                    i += 2
                    break
                out.append("\n" if text[i] == "\n" else " ")
                i += 1
            continue
        out.append(c)
        i += 1
    return "".join(out)


def iter_comments(text: str):
    """产出 (行号, 原始行, 是否块注释, 块号)。"""
    n = len(text)
    i = 0
    block_id = 0
    lineno = 1
    while i < n:
        c = text[i]
        if c == "\n":
            lineno += 1
            i += 1
            continue
        if text.startswith("//", i):
            j = text.find("\n", i)
            j = n if j < 0 else j
            yield (lineno, text[i:j], False, 0)
            i = j
            continue
        if text.startswith("/*", i):
            block_id += 1
            j = text.find("*/", i)
            j = n if j < 0 else j + 2
            body = text[i:j]
            for k, bl in enumerate(body.splitlines()):
                yield (lineno + k, bl, True, block_id)
            lineno += body.count("\n")
            i = j
            continue
        i += 1


def clean_line(raw: str) -> str:
    """剥注释标记（**保留反引号** —— 符号语境判据要用）。"""
    s = raw
    for pre in ("///<", "///", "//!", "//", "/*!", "/*", "*/"):
        if s.lstrip().startswith(pre):
            s = s.lstrip()[len(pre):]
            break
    s = s.lstrip()
    if s.startswith("*") and not s.startswith("**"):
        s = s[1:]
    return s.rstrip()


# =============================================================================
# 区域：变更记录区 / 表内 / 表外散文
# =============================================================================
def build_regions(comments: list) -> list:
    """注释行 → 区域（CHANGELOG / TABLE / PLAIN）。

    ⚠ **变更记录区**（裁定 173④）：盒式头「变更:」标记**之后**的行，
      以及任何含 `YYYY-MM-DD revN` 的行 ⇒ 不判（历史记录不可改写）。
    ⚠ **表内**（裁定 87②「表内不动」）：同一注释块内「首条表分隔行～
      末条表分隔行」之间的行（含表头行）⇒ 密集数据区，简称可读性优先。
      表分隔行 = **至少两段** `-`/`=` 组 ⇒ 盒式头的单段 `-----` 分隔线
      **不算**（否则整个盒式头会被误判成表内）。
    """
    blocks: dict = {}
    order: list = []
    for ln, raw, isblk, bid in comments:
        if bid not in blocks:
            blocks[bid] = []
            order.append(bid)
        blocks[bid].append((ln, raw, isblk))
    regions: dict = {}
    for bid in order:
        items = blocks[bid]
        marker = None
        for k, (_ln, raw, _b) in enumerate(items):
            if CHANGELOG_MARK in raw:
                marker = k
                break
        for k, (ln, raw, _b) in enumerate(items):
            if REV_LINE_RE.search(raw) or (marker is not None and k >= marker):
                regions[(ln, raw)] = "CHANGELOG"
                continue
            regions[(ln, raw)] = "PLAIN"
        seps = [k for k, (_ln, raw, _b) in enumerate(items)
                if TABLE_SEP_RE.match(clean_line(raw).strip())]
        if not seps:
            continue
        lo = max(0, min(seps) - 1)      # 表头行也属表内
        hi = max(seps)
        for k in range(lo, hi + 1):
            ln, raw, _b = items[k]
            if regions.get((ln, raw)) != "CHANGELOG":
                regions[(ln, raw)] = "TABLE"
    return [(ln, raw, regions.get((ln, raw), "PLAIN"))
            for ln, raw, _b, _i in comments]


# =============================================================================
# 符号语境判别
# =============================================================================
def in_symbol_ctx(token: str, before: str, after: str) -> bool:
    """该记号是否处于「符号引用语境」（**不用裸 token** 的关键）。

    ① **多词记号**（含 `_`）⇒ **恒为符号语境**（英文散文里不存在这种记号）
       ⇒ 机械零误报面；
    ② **单词记号** ⇒ 须有符号语境证据：在反引号内 / 紧邻符号分隔符 /
       紧邻另一 ALLCAPS 记号（记号并列，允许中间隔空白）。
    """
    if "_" in token:
        return True
    if before.count("`") % 2 == 1:
        return True
    lb = before.rstrip(" \t")
    la = after.lstrip(" \t")
    if (lb[-1] if lb else "") in SYM_SEP:
        return True
    if (la[0] if la else "") in SYM_SEP:
        return True
    m = re.search(r"[A-Za-z0-9_]+$", lb)
    if m and re.fullmatch(r"[A-Z][A-Z0-9_]*", m.group(0)):
        return True
    m = re.match(r"[A-Za-z0-9_]+", la)
    if m and re.fullmatch(r"[A-Z][A-Z0-9_]*", m.group(0)):
        return True
    return False


# =============================================================================
# 族表
# =============================================================================
class Family:
    """一个族 = 一个公共头里的一个 `typedef enum`。"""

    __slots__ = ("type_name", "header", "prefix", "members")

    def __init__(self, type_name: str, header: str, prefix: str,
                 members: list) -> None:
        self.type_name = type_name
        self.header = header
        self.prefix = prefix
        self.members = members      # [(成员全名, tail, 行号)]


def common_prefix(names: list) -> str:
    """族公共前缀 = 最小/最大成员名的公共前缀，截到最后一个 `_`（含）。"""
    if not names:
        return ""
    s1, s2 = min(names), max(names)
    p = ""
    for a, b in zip(s1, s2):
        if a != b:
            break
        p += a
    if "_" in p:
        p = p[:p.rindex("_") + 1]
    return p


def split_commas(text: str) -> list:
    """按**顶层**逗号切分（跳过括号内的逗号）。"""
    out: list = []
    buf: list = []
    depth = 0
    for ch in text:
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        if ch == "," and depth == 0:
            out.append("".join(buf))
            buf = []
            continue
        buf.append(ch)
    out.append("".join(buf))
    return out


def find_enums(code_text: str, header: str) -> list:
    """代码文本 → [Family]（族表来源）。

    ⚠ **判不了的声明 ⇒ 门禁不可用**（退出码 2）：枚举体不闭合、成员行
      解析不出标识符 ⇒ 不猜「大概是哪几个成员」。
    """
    out: list = []
    for m in ENUM_RE.finditer(code_text):
        name = m.group(1)
        start = m.end()
        depth, i = 1, start
        while i < len(code_text) and depth:
            if code_text[i] == "{":
                depth += 1
            elif code_text[i] == "}":
                depth -= 1
            i += 1
        if depth:
            raise GateUnavailable(f"{header}: 枚举 `{name}` 的枚举体未闭合")
        body = code_text[start:i - 1]
        base = code_text.count("\n", 0, start) + 1
        raw_members: list = []
        for off, line in enumerate(body.splitlines()):
            s = line.strip()
            if not s:
                continue
            for chunk in split_commas(s):
                c = chunk.strip()
                if not c:
                    continue
                mm = MEMBER_RE.match(c)
                if not mm:
                    raise GateUnavailable(
                        f"{header}: 枚举 `{name}` 里有判不了的成员声明"
                        f"（`{c[:48]}`）⇒ 归属有歧义 ⇒ 不猜")
                raw_members.append((mm.group(1), base + off))
        if not raw_members:
            raise GateUnavailable(f"{header}: 枚举 `{name}` 解析出 0 个成员")
        pre = common_prefix([x for x, _ in raw_members])
        members = [(x, x[len(pre):], ln) for x, ln in raw_members]
        out.append(Family(name, header, pre, members))
    return out


# =============================================================================
# 采集：公共头 → 族表 / 简称 / 散文记号
# =============================================================================
class Occurrence:
    """散文里的一个族简称记号。"""

    __slots__ = ("header", "line", "token", "region", "sym", "text")

    def __init__(self, header: str, line: int, token: str, region: str,
                 sym: bool, text: str) -> None:
        self.header = header
        self.line = line
        self.token = token
        self.region = region
        self.sym = sym
        self.text = text


def public_headers(root: pathlib.Path) -> list:
    base = root / "include" / "XF"
    return sorted(base.rglob("*.h")) if base.is_dir() else []


def version_of(texts: list) -> str:
    for text in texts:
        g = {m.group(1): m.group(2) for m in VER_RE.finditer(text)}
        if {"MAJOR", "MINOR", "PATCH"} <= g.keys():
            return f"{g['MAJOR']}.{g['MINOR']}.{g['PATCH']}"
    return "0.0.0"


def status_registry(root: pathlib.Path) -> set:
    """`include/XF/Core/Status.h` 的**状态码登记表**（码名集合）。

    ⚠ 登记表 = 该头里全部 `#define XF_<名>` 宏，但**排除**三类：
      ① 头文件守卫；② 段宏 `XF_SEG_*`；③ 函数式宏（`XF_MAKE_STATUS(...)` /
      `XF_SUCCEEDED(...)`）。
    """
    path = root / STATUS_HEADER
    if not path.is_file():
        raise GateUnavailable(f"找不到状态码登记表 {STATUS_HEADER}")
    try:
        text = path.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as exc:
        raise GateUnavailable(f"状态码登记表读不出来：{exc}") from exc
    guard = ""
    for line in text.split("\n"):
        m = re.match(r"^#ifndef\s+(XF_[A-Z0-9_]+)\s*$", line)
        if m:
            guard = m.group(1)
            break
    codes: set = set()
    for line in text.split("\n"):
        m = re.match(r"^#define\s+(XF_[A-Z0-9_]+)(\s|\()", line)
        if not m:
            continue
        name = m.group(1)
        if m.group(2) == "(":          # 函数式宏（XF_MAKE_STATUS / XF_SUCCEEDED）
            continue
        if name == guard:                # 头文件守卫
            continue
        if name.startswith("XF_SEG_"):   # 段宏（高 16 位模块段，不是状态码）
            continue
        codes.add(name)
    if not codes:
        raise GateUnavailable(f"状态码登记表 {STATUS_HEADER} 里解析出 0 个码")
    return codes


def collect(root: pathlib.Path) -> dict:
    """采集族表、简称、散文记号（**一次扫描**，输出顺序固定）。"""
    headers = public_headers(root)
    if not headers:
        raise GateUnavailable("未找到公共头（include/XF/*.h）——这不是通过，是未执行")
    families: list = []
    owner: dict = {}          # 成员全名 -> [Family]
    dup_members: dict = {}    # 成员全名 -> [声明头]
    texts: dict = {}          # 头相对路径 -> 原文
    for path in headers:
        rel = path.relative_to(root).as_posix()
        try:
            raw = path.read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError) as exc:
            raise GateUnavailable(f"{rel}: 读不出来：{exc}") from exc
        texts[rel] = raw
        code = strip_comments(raw)
        for fam in find_enums(code, rel):
            if rel == STATUS_HEADER:
                continue          # 裁定 87⑤：Status.h 是状态码登记表，不是族表
            for full, _tail, _ln in fam.members:
                owner.setdefault(full, []).append(fam)
                dup_members.setdefault(full, []).append(rel)
            families.append(fam)
    if not families:
        raise GateUnavailable("公共头里解析出 0 个族——这不是通过，是未执行")
    dups = {k: v for k, v in dup_members.items() if len(v) > 1}

    tails: dict = {}          # tail -> [Family]
    for fam in families:
        for full, tail, _ln in fam.members:
            tails.setdefault(tail, [])
            if fam not in tails[tail]:
                tails[tail].append(fam)

    # ── 散文记号 ──
    tok_all = set(tails) | set(owner)
    alt = "|".join(re.escape(k) for k in sorted(tok_all, key=lambda x: (-len(x), x)))
    token_re = re.compile(r"(?<![A-Za-z0-9_])(?:" + alt + r")(?![A-Za-z0-9_])")
    occs: list = []
    for rel in sorted(texts):
        comments = list(iter_comments(texts[rel]))
        regions = build_regions(comments)
        for (ln, raw, region), (_ln2, _raw2, _b, _i) in zip(regions, comments):
            body = clean_line(raw)
            if not body.strip():
                continue
            for mm in token_re.finditer(body):
                tok = mm.group(0)
                if tok in owner:
                    continue          # 全名（不是简称）
                if tok not in tails:
                    continue          # 连字符变体等（不是族符号表成员）
                sym = in_symbol_ctx(tok, body[:mm.start()], body[mm.end():])
                occs.append(Occurrence(rel, ln, tok, region, sym,
                                       body.strip()[:120]))
    return {
        "headers": headers,
        "texts": texts,
        "families": families,
        "tails": tails,
        "owner": owner,
        "dups": dups,
        "occs": occs,
        "version": version_of(list(texts.values())),
        "n_headers": len(headers),
    }


# =============================================================================
# 锚点：同头反查
# =============================================================================
def family_anchor(text: str, tail: str, tails: dict) -> str:
    """该头是否有**族锚**（候选族的族类型名或任一成员全名）⇒ 返回锚标识。

    ⚠ **同头反查**（裁定 87①「读者可反查」）：读者在该头里看到 `SA_AMG`
      时，必须能在**同一头**找到它属于哪个族（族类型名 `XfPrecondKind` 或
      族成员全名 `XF_PRECOND_SA_AMG`）⇒ 否则简称无处落地。
    """
    for fam in tails.get(tail, []):
        if re.search(r"(?<![A-Za-z0-9_])" + re.escape(fam.type_name)
                     + r"(?![A-Za-z0-9_])", text):
            return fam.type_name
        for full, _t, _l in fam.members:
            if re.search(r"(?<![A-Za-z0-9_])" + re.escape(full)
                         + r"(?![A-Za-z0-9_])", text):
                return full
    return ""


def code_hits(tok: str, registry: set) -> list:
    """码记号 → 可解析它的状态码（与 `tools/failmatrix.py` 的后缀匹配同形）。"""
    return sorted(c for c in registry
                  if c == "XF_" + tok or c.endswith("_" + tok))


def code_anchor(text: str, tok: str, registry: set) -> str:
    """该头是否有**码锚**（后缀可解析该记号的状态码全名）⇒ 返回该全名。"""
    for c in code_hits(tok, registry):
        if re.search(r"(?<![A-Za-z0-9_])" + re.escape(c) + r"(?![A-Za-z0-9_])",
                     text):
            return c
    return ""


def status_tails(registry: set) -> set:
    """状态码的**末段**（`XF_<段>_<末段>` ⇒ 末段；`XF_OK` 无末段）。"""
    out: set = set()
    for c in registry:
        parts = c.split("_")
        if len(parts) >= 3:
            out.add("_".join(parts[2:]))
    return out


# =============================================================================
# 族名简称清单（门禁的前提）
# =============================================================================
def parse_list_doc(root: pathlib.Path) -> list:
    """读族名简称清单的**机器可读族表块** ⇒ [(族类型名, 头, 成员, 简称)]。

    ⚠ **清单缺失 / 块缺失 / 行判不了 ⇒ 门禁不可用**（退出码 2）：
      清单是本门禁基线的**前提**，前提不在 ⇒ 无从判定（不是「通过」）。
    """
    path = root / LIST_DOC
    if not path.is_file():
        raise GateUnavailable(
            f"族名简称清单缺失：{LIST_DOC} —— 门禁基线的前提不在 ⇒ 不可用")
    try:
        text = path.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as exc:
        raise GateUnavailable(f"族名简称清单读不出来：{exc}") from exc
    lines = text.split("\n")
    try:
        start = next(i for i, ln in enumerate(lines)
                     if ln.strip() == FAMILY_FENCE)
    except StopIteration:
        raise GateUnavailable(
            f"族名简称清单里没有机器可读族表块（`{FAMILY_FENCE}`）⇒ 不可用")
    rows: list = []
    for ln in lines[start + 1:]:
        s = ln.strip()
        if s.startswith("```"):
            break
        if not s or s.startswith("#"):
            continue
        parts = s.split()
        if len(parts) != 5 or parts[0] != "F":
            raise GateUnavailable(
                f"族名简称清单的族表行判不了（`{s[:60]}`）⇒ 不可用")
        rows.append((parts[1], parts[2], parts[3], parts[4]))
    if not rows:
        raise GateUnavailable("族名简称清单的族表块是空的 ⇒ 不可用")
    return rows


def list_drift(rows: list, families: list) -> list:
    """清单族表 vs 公共头族表 ⇒ 漂移行（逐条可核）。

    口径 = **四元组**（族类型名 · 声明头 · 成员全名 · 简称）⇒ 同一成员名
    在两个头各有一族时（仓库实况：`XF_ORDER_NATURAL`）也不会被折叠。
    """
    out: list = []
    listed = {(r[0], r[1], r[2], r[3]) for r in rows}
    actual = {(f.type_name, f.header, full, tail)
              for f in families for full, tail, _l in f.members}
    for key in sorted(listed - actual):
        out.append(("清单多出", key[2], key[3]))
    for key in sorted(actual - listed):
        out.append(("公共头多出", key[2], key[3]))
    return out


# =============================================================================
# 基线（消歧登记 + 计数快照）
# =============================================================================
class Registration:
    """一条消歧登记（**登记 ≠ 豁免**）。"""

    __slots__ = ("tail", "rule", "families", "codes", "reason")

    def __init__(self, tail: str, rule: str, families: str, codes: str,
                 reason: str) -> None:
        self.tail = tail
        self.rule = rule
        self.families = families
        self.codes = codes
        self.reason = reason

    def __str__(self) -> str:
        return (f"R {self.tail} {self.rule} {self.families} {self.codes} "
                f"{self.reason}")


def baseline_path(root: pathlib.Path, ver: str) -> pathlib.Path:
    """基线路径**由版本宏派生**（不得手写死路径）。"""
    return root / "docs" / "ABI" / f"XF_{ver}-family-name.txt"


def parse_baseline(path: pathlib.Path) -> tuple:
    """基线文本 → (登记列表, 计数快照)。"""
    try:
        text = path.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as exc:
        raise GateUnavailable(f"基线读不出来：{exc}") from exc
    regs: list = []
    counts: dict = {}
    for line in text.split("\n"):
        s = line.strip()
        if not s or s.startswith("#"):
            continue
        if s.startswith("C "):
            for kv in s[2:].split():
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    counts[k] = v
            continue
        if s.startswith("R "):
            parts = s.split(" ", 5)
            if len(parts) != 6:
                raise GateUnavailable(
                    f"基线里的登记行判不了（`{s[:60]}`）⇒ 不可用")
            regs.append(Registration(parts[1], parts[2], parts[3], parts[4],
                                     parts[5]))
            continue
        raise GateUnavailable(f"基线里有判不了的行（`{s[:60]}`）⇒ 不可用")
    return regs, counts


def render_baseline(regs: list, counts: dict) -> str:
    head = [
        "# XF 族名引用口径门禁基线（G-FAMILY-NAME）· 版本 {ver}",
        "# 由 `python3 tools/family_name.py --accept` 生成；**请勿手工编辑**。",
        "# 记录内容：",
        "#   · `C` 行：普查计数快照（族 / 成员 / 简称 / 歧义 tail / 撞名 tail）",
        "#   · `R` 行：**消歧登记**（族尾 ∩ 状态码末段的撞名 tail；逐条给出",
        "#     **域判定**（FAMILY-DOMAIN / CODE-DOMAIN / BOTH）、候选族、",
        "#     可解析它的状态码、理由与消零条件）—— 裁定 87⑥「登记待裁」",
        "#     的落点",
        "# ⚠ **登记 ≠ 豁免**：`R` 行**不跳过任何扫描**（零白名单 / 零豁免）：",
        "#   · 登记项**每次运行照常打印**、汇总里**单列计数**；",
        "#   · **未登记**的撞名 tail ⇒ FN004（`--strict` 判红）；",
        "#   · **删掉登记行即恢复判红**（该 tail 改回按族域判定 ⇒ 族锚缺失",
        "#     即 FN001）。",
    ]
    out = [ln.format(ver=counts.get("version", "0.0.0")) for ln in head]
    out.append("C " + " ".join(f"{k}={counts[k]}" for k in sorted(counts)))
    for r in regs:
        out.append(str(r))
    return "\n".join(out) + "\n"


def auto_registrations(tails: dict, collide: list, registry: set,
                       evidence: dict) -> list:
    """撞名 tail ⇒ 消歧登记行（**由两表机械推出**，不是手工名单）。

    **域判定（逐条、按树内证据推导）**：
      · 族域 = 族类型名 / 族成员全名；码域 = 状态码登记表（后缀命中）。
      · 树内表外散文里该 tail 的引用**全部有族锚、无码锚** ⇒ `FAMILY-DOMAIN`；
      · **全部有码锚、无族锚** ⇒ `CODE-DOMAIN`；其余（含树内无引用）⇒ `BOTH`。
    ⇒ 该 tail 在族域是否作族简称使用，按登记的域判定（**逐条待裁**，
      裁定 87⑥）。
    """
    out: list = []
    for tail in sorted(collide):
        dom, n, fam, code = evidence.get(tail, ("BOTH", 0, 0, 0))
        fams = ",".join(sorted(f.type_name for f in tails.get(tail, [])))
        codes = ",".join(code_hits(tail, registry))
        if dom == "FAMILY-DOMAIN":
            reason = (f"树内 {n} 处表外散文引用全部有族锚、无码锚 ⇒ 归族域"
                      "（裁定 87⑥ 待裁）；消零条件：码域语义可分离后由负责人"
                      "裁定并删本行")
        elif dom == "CODE-DOMAIN":
            reason = (f"树内 {n} 处表外散文引用全部有码锚、无族锚 ⇒ 归码域"
                      "（裁定 87⑥ 待裁）；消零条件：族域语义可分离后由负责人"
                      "裁定并删本行")
        else:
            reason = (f"树内 {n} 处表外散文引用（族锚 {fam} 处 / 码锚 {code} 处）"
                      "⇒ 归并集（裁定 87⑥ 待裁）；消零条件：两域语义可分离后"
                      "由负责人裁定并删本行")
        out.append(Registration(tail, dom, fams or "-", codes or "-", reason))
    return out


# =============================================================================
# 判定
# =============================================================================
class Finding:
    """一条门禁发现。"""

    __slots__ = ("rule", "where", "detail")

    def __init__(self, rule: str, where: str, detail: str) -> None:
        self.rule = rule
        self.where = where
        self.detail = detail

    def __str__(self) -> str:
        return f"[{self.rule}] {self.where} —— {self.detail}"


def anchor_by_domain(domain: str, text: str, tok: str, tails: dict,
                     registry: set) -> str:
    """按**域**查锚：族域 / 码域 / 并集 ⇒ 返回锚标识（空串 = 无锚）。"""
    if domain == "FAMILY-DOMAIN":
        return family_anchor(text, tok, tails)
    if domain == "CODE-DOMAIN":
        return code_anchor(text, tok, registry)
    return (family_anchor(text, tok, tails)
            or code_anchor(text, tok, registry))


def domain_evidence(data: dict, registry: set, tails: dict,
                    collide: list) -> dict:
    """撞名 tail 的**域判定证据**（逐条 · 按树内表外散文引用统计）。"""
    out: dict = {}
    for tail in collide:
        n = fam = code = 0
        for occ in data["occs"]:
            if occ.token != tail or not occ.sym or occ.region != "PLAIN":
                continue
            n += 1
            text = data["texts"][occ.header]
            if family_anchor(text, tail, tails):
                fam += 1
            if code_anchor(text, tail, registry):
                code += 1
        if n == 0:
            dom = "BOTH"
        elif fam == n and code == 0:
            dom = "FAMILY-DOMAIN"
        elif code == n and fam == 0:
            dom = "CODE-DOMAIN"
        else:
            dom = "BOTH"
        out[tail] = (dom, n, fam, code)
    return out


def judge(data: dict, registry: set, regs: list, list_rows: list) -> dict:
    """判定：FN001 / FN002 / FN003 / FN004。

    判定面 = **表外散文**（PLAIN）+ **符号语境** + **多词族简称**。
    ⚠ **单词 tail 只报不判**（与英文散文词不可机械区分 ⇒ 判红必误报）。
    """
    texts = data["texts"]
    tails = data["tails"]
    reg_by_tail = {r.tail: r for r in regs}
    collide = sorted(t for t in tails if t in status_tails(registry))
    findings: list = []
    n_word = 0
    n_word_bad = 0
    word_bad: dict = {}

    for occ in data["occs"]:
        if not occ.sym:
            continue
        if occ.region != "PLAIN":
            continue                      # 表内不动 / 变更记录不改
        tok = occ.token
        text = texts[occ.header]
        if "_" not in tok:
            # 单词 tail：只报不判（符号语境判别只影响**是否计数**，不影响判定）
            n_word += 1
            if not family_anchor(text, tok, tails) and not code_anchor(
                    text, tok, registry):
                n_word_bad += 1
                word_bad[tok] = word_bad.get(tok, 0) + 1
            continue
        # 多词 tail：判定面
        if tok in reg_by_tail:
            domain = reg_by_tail[tok].rule
        else:
            domain = "FAMILY-DOMAIN"      # 未登记 ⇒ 严格按族域（删行即恢复判红）
        if not anchor_by_domain(domain, text, tok, tails, registry):
            findings.append(Finding(
                R_FN001, f"{occ.header}:{occ.line}",
                f"族简称 `{tok}`（多词记号）在该头按「{domain}」判据**无锚**"
                f"⇒ 读者无从反查其所属族"))

    # 撞名 tail **未登记** ⇒ 须逐条给出消歧规则（裁定 87⑥ · D4）
    for tok in collide:
        if tok not in reg_by_tail:
            findings.append(Finding(
                R_FN004, "基线",
                f"撞名 tail `{tok}`（族尾 ∩ 状态码末段）**未登记**消歧规则"
                f"⇒ 须逐条登记（--strict 判红）"))

    # 清单漂移（族名简称清单是门禁的前提）
    for kind, full, tail in list_drift(list_rows, data["families"]):
        findings.append(Finding(
            R_FN002, LIST_DOC,
            f"{kind}：成员 `{full}`（简称 `{tail}`）—— 清单与公共头族表漂移"
            f"⇒ 须重新生成清单的族表块"))

    # 登记行完整性（裁定 87④：登记行写法 ⇒ 借 ALIASES 范式）
    for r in regs:
        if (r.rule not in ("FAMILY-DOMAIN", "CODE-DOMAIN", "BOTH")
                or not r.reason or r.reason == "-"):
            findings.append(Finding(
                R_FN003, f"基线 R {r.tail}",
                "登记行缺**域判定**（FAMILY-DOMAIN / CODE-DOMAIN / BOTH）或"
                "**理由** ⇒ 登记必须写清「为什么现在不是缺陷」与「什么时候"
                "必须消零」"))
    return {
        "findings": findings,
        "word_total": n_word,
        "word_bad": n_word_bad,
        "word_bad_tokens": word_bad,
        "collide": collide,
    }


# =============================================================================
# 报告
# =============================================================================
def print_registrations(regs: list, used: dict) -> None:
    """消歧登记**每次运行照常打印**（登记 ≠ 豁免 ⇒ 不许静默放过）。"""
    if not regs:
        return
    print(f"family_name: 消歧登记（{len(regs)} 项；登记 ≠ 豁免；每项照常打印）：")
    for r in regs:
        print(f"  {r.tail} —— 域 {r.rule}｜族 {r.families}｜码 {r.codes}"
              f"｜表外散文引用 {used.get(r.tail, 0)} 处")
        print(f"      理由：{r.reason}")


def report(data: dict, res: dict, regs: list, counts: dict) -> None:
    tails = data["tails"]
    multi = [t for t in tails if "_" in t]
    single = [t for t in tails if "_" not in t]
    ambiguous = [t for t in tails if len(tails[t]) >= 2]
    fam_types = {f.type_name for f in data["families"]}
    n_members = sum(len(f.members) for f in data["families"])
    n_occ = len(data["occs"])
    n_sym = sum(1 for o in data["occs"] if o.sym)
    by_region: dict = {}
    for o in data["occs"]:
        if o.sym:
            by_region[o.region] = by_region.get(o.region, 0) + 1
    print(f"family_name: 版本 {data['version']} · 公共头 {data['n_headers']} 个"
          f" · 族 {len(fam_types)} 个（{len(data['families'])} 处声明）"
          f" · 成员 {n_members} 条 · 简称 {len(tails)} 个"
          f"（多词 {len(multi)} / 单词 {len(single)}）"
          f" · 歧义 tail {len(ambiguous)} 个 · 两表撞名 {len(res['collide'])} 个")
    print(f"family_name: 散文记号命中 {n_occ} 处（符号语境 {n_sym} 处）＝ "
          + " / ".join(f"{k} {by_region.get(k, 0)}"
                       for k in ("PLAIN", "CHANGELOG", "TABLE")))
    print(f"family_name: 提示（单词 tail · **只报不判**）：表外散文里符号语境 "
          f"{res['word_total']} 处，其中同头无锚 {res['word_bad']} 处"
          + (f"（记号 {len(res['word_bad_tokens'])} 个）" if res['word_bad_tokens']
             else ""))
    print_registrations(regs, counts.get("used", {}))


# =============================================================================
# CLI
# =============================================================================
def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G-FAMILY-NAME 族名引用口径门禁（族锚 · 分场景 · 消歧登记）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true", help="判定（违规即红）")
    ap.add_argument("--accept", action="store_true",
                    help="以当前状态覆盖基线（只写自己的基线文件）")
    ap.add_argument("--strict", action="store_true",
                    help="登记项在树中站不住 / 撞名未登记 也判红")
    ap.add_argument("--report", action="store_true",
                    help="打印全部散文记号（人工复核用）")
    ap.add_argument("--emit-family-table", action="store_true",
                    help="打印族名简称清单的机器可读族表块（供重新生成清单）")
    args = ap.parse_args()

    root = pathlib.Path(args.root).resolve()
    try:
        data = collect(root)
        registry = status_registry(root)
    except GateUnavailable as exc:
        print(f"family_name: 门禁不可用：{exc}", file=sys.stderr)
        print("        （这不是通过，是未执行 ⇒ 退出码 2）", file=sys.stderr)
        return 2

    tails = data["tails"]
    collide = sorted(t for t in tails if t in status_tails(registry))

    if args.emit_family_table:
        out = []
        for fam in data["families"]:
            for full, tail, _ln in fam.members:
                out.append(f"F {fam.type_name} {fam.header} {full} {tail}")
        sys.stdout.write("\n".join(out) + "\n")
        return 0

    try:
        list_rows = parse_list_doc(root)
    except GateUnavailable as exc:
        print(f"family_name: 门禁不可用：{exc}", file=sys.stderr)
        print("        （这不是通过，是未执行 ⇒ 退出码 2）", file=sys.stderr)
        return 2

    ver = data["version"]
    baseline = baseline_path(root, ver)
    fam_types = {f.type_name for f in data["families"]}
    n_members = sum(len(f.members) for f in data["families"])
    ambiguous = [t for t in tails if len(tails[t]) >= 2]

    if args.accept:
        evidence = domain_evidence(data, registry, tails, collide)
        regs = auto_registrations(tails, collide, registry, evidence)
        counts = {
            "version": ver,
            "families": len(fam_types),
            "declarations": len(data["families"]),
            "members": n_members,
            "tails": len(tails),
            "ambiguous": len(ambiguous),
            "collide": len(collide),
            "headers": data["n_headers"],
        }
        baseline.parent.mkdir(parents=True, exist_ok=True)
        baseline.write_text(render_baseline(regs, counts), encoding="utf-8")
        print(f"family_name: 已接受基线 {baseline.relative_to(root).as_posix()}"
              f"（{len(regs)} 条消歧登记 / 族 {len(fam_types)} 个 / 简称 "
              f"{len(tails)} 个）")
        return 0

    if not baseline.exists():
        print(f"family_name: 基线不存在 {baseline.relative_to(root).as_posix()}",
              file=sys.stderr)
        print("        请以 `python3 tools/family_name.py --accept --root .` "
              "建立基线。", file=sys.stderr)
        return 2
    regs, base_counts = parse_baseline(baseline)

    res = judge(data, registry, regs, list_rows)
    findings = res["findings"]
    used: dict = {}
    for occ in data["occs"]:
        if occ.sym and occ.region == "PLAIN":
            used[occ.token] = used.get(occ.token, 0) + 1
    counts = dict(base_counts)
    counts["used"] = used
    report(data, res, regs, counts)

    if args.report:
        print("family_name: 全部散文记号（符号语境）：")
        for occ in data["occs"]:
            if not occ.sym:
                continue
            print(f"  {occ.header}:{occ.line} [{occ.region}] {occ.token}"
                  f" :: {occ.text}")
        return 0

    red = [f for f in findings
           if f.rule != R_FN004 or args.strict]
    advisory = [f for f in findings if f not in red]
    by_rule: dict = {}
    for f in findings:
        by_rule[f.rule] = by_rule.get(f.rule, 0) + 1
    for f in findings:
        if f not in red:
            print(f"  [提示] {f}")
    for f in red:
        print(f"  {f}")
    print("family_name: 判定：" + " · ".join(
        f"{k} {by_rule.get(k, 0)}" for k in
        (R_FN001, R_FN002, R_FN003, R_FN004))
        + f" · 判红 {len(red)} 处 · 提示 {len(advisory)} 处")
    if red:
        print("family_name: 族名引用口径不一致：表外散文里的族简称必须在"
              "**同一头**可被反查（族锚）。", file=sys.stderr)
        return 1
    print("family_name: 一致（族名引用口径通过）")
    return 0


if __name__ == "__main__":
    sys.exit(main())
