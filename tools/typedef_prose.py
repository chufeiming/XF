#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/typedef_prose.py
#  模块:   tools / gate（G6-prose 回调 typedef 散文承诺门禁）
#  职责:   回调 typedef 的「散文承诺」**合法性**（TP001）与**契约冻结**（TP002）
#          的基线快照与漂移比对
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个工具（盲点的精确机理）**：`tools/prose_matrix_check.py`
#      （PM 门禁）的散文侧用 `DECL_RE` 识别「入口」⇒ 该正则要求
#      「**标识符紧邻左括号**」，而函数指针 typedef 的形态是
#      `typedef <ret> (*Name)(...)` ⇒ **捕获到的是返回类型** ⇒ 实测公共头
#      **55 个**函数指针 typedef 的捕获值分布为 `int32_t` 41 / `void` 7 /
#      `int64_t` 5 / `double` 1 / 无 1 ⇒ **无一**命中
#      `tools/failmatrix.py` 的 `ENTRY_RE`（`^Xf[A-Za-z0-9_]*$`）
#      ⇒ **回调 typedef 不算入口** ⇒ 它们的 `@return` 散文**不进入任何
#      对账面** ⇒ 「它承诺了哪些状态码」**没有被任何门禁冻结**。
#
#      **实测（负责人侧 4 组变异对照；本工具交付侧复现 M2）**：
#        · M1  回调 typedef 的**返回值** `int32_t` → `XfStatus`
#               ⇒ `tools/abi.py --check` **判红**（签名侧有牙）；
#        · M1b 回调 typedef 的**形参**改动 ⇒ `abi.py` **判红**；
#        · M2  回调 typedef 的 **`@return` 承诺码**改动
#               （`XF_MATH_NO_CONVERGE` → `XF_BAD_PARAM`）
#               ⇒ `abi.py` **绿** + `prose_matrix_check` 计数**完全不变**
#               ⇒ **盲区成立**（承诺层无牙）；
#        · M3  对照组：普通**函数入口**的 `@return` 去掉 `XF_BAD_PARAM`
#               ⇒ `prose_matrix_check` 325→**326**（PM004 312→313）
#               ⇒ 门禁对**普通入口**敏感 ⇒ 盲区**特指回调 typedef**。
#      **本工具交付侧复现 M2**（副本树 `build/probe_root`，改动
#      `Solver/Coupled.h` 的 `XfBlockSolveFn` 承诺码）：`abi.py` exit 0
#      （2541 条快照一致）· `abi_ptr.py` exit 0 · `prose_matrix_check`
#      exit 0 且**对账 281 个入口 / 325 处差异**与未改动的树**逐项相同**
#      ⇒ 盲区复现；**本门禁 exit 1**（TP002 契约级：增 `XF_BAD_PARAM`、
#      删 `XF_MATH_NO_CONVERGE`）⇒ 盲区被补上。
#
#      **裁定**：**不改** `prose_matrix_check.py` / `abi.py` / `abi_ptr.py`
#      （既有判据一字不动 ⇒ 零回归风险）⇒ **另立本门禁**。本门禁与
#      `abi_ptr.py` 对 `abi.py` 的**互补**关系同形（各管一段，不重叠）。
#
#      **本门禁记什么（两级判据）**：
#        ① **TP001 合法性**（只许变严）：每个函数指针 typedef 的文档块里
#           `@return` / `@retval` **承诺**的每个状态码，**必须**在
#           `include/XF/Core/Status.h` 的**状态码登记表**里
#           ⇒ 挡掉「散文承诺了一个不存在的码 / 拼错了码」。
#        ② **TP002 契约冻结**：每个 typedef 的「承诺码集合」记一条基线
#           ⇒ 集合的**增 / 删 / 改名**是**公开契约变更** ⇒ 判红
#           ⇒ 须走「提升 minor + 接口评审」。
#
#      **两级档位（范式对齐 `tools/abi_ptr.py` 的挂载点级）**：
#        · **契约级**（有 `P` 行、无 `R` 行）：承诺集合变化 ⇒ **判红**，
#          计入「公共面契约漂移」，**要求**提升 minor。
#        · **默认档**（有 `R` 行 ⇒ 登记为「承诺集合尚未冻结」）：承诺集合
#          变化 ⇒ **单列**（**不计入**「公共面契约漂移」）、**不要求**提升
#          minor、默认**不判红**；`--strict` **判红**（可升级）。
#        · **未登记**（无 `P` 行）：承诺集合**未冻结** ⇒ 同默认档。
#      ⚠ **登记 ≠ 豁免**（与 `tools/abi_ptr.py` / `tools/ghostapi.py` /
#        `tools/deadopts.py` 同一范式）：登记项**每次运行照常打印**、汇总里
#        **单列**计数、`--strict` 可令其判红、**删掉 `R` 行即恢复判红**
#        （删掉后该 typedef 立即变回契约级）。**登记是待裁提案，不是豁免。**
#      ⚠ **零白名单 / 零豁免**：**没有**「跳过某些头 / 某些 typedef」的名单
#        —— 每个公共头、每个函数指针 typedef 一律进扫描、进对账。
#
#      **承诺口径（与 `tools/prose_matrix_check.py` 同款，不得自行放宽）**：
#        · **只有 `@return` / `@retval` 算承诺**（`@note` / `@warning` 不算）；
#        · **否定式提及不算承诺**（「不返 X」）；
#        · **历史引述 / 对比性提及不算承诺**（「原散文写「X」——那是旧事实」）。
#        ⇒ 口径与 PM 门禁**同形**：本门禁只看 PM 门禁**看不见**的那一段
#          （回调 typedef），判据不因此变松。
#
#      **退出码语义**（对齐 `tools/abi_ptr.py`）：`0` = 一致；`1` = 有违规；
#        `2` = **门禁自身不可用**（公共头 0 个 / 状态码登记表 0 个 /
#        回调 typedef 0 个 / 基线缺失 / **同名 typedef** / 短名有歧义 /
#        有判不了的声明）⇒ 「扫了 0 个却显示通过」是最恶劣的假绿。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/pathlib/re/sys）
#  导出:   main()（CLI：--root / --check / --accept / --strict / --report）
#  不变量: ① 零第三方依赖
#          ② 幂等：同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径/遍历序）
#          ③ 扫描基数为 0 ⇒ 退出码 2（绝不报「通过」）
#          ④ 登记项每次运行照常打印（登记 ≠ 豁免 ⇒ 不许静默放过）
#          ⑤ 基线路径**由版本宏派生**（不得手写死路径）
#          ⑥ **只写自己的基线**：`--accept` 只会写
#             `docs/ABI/XF_<ver>-typedef-prose.txt`，**永不触碰**既有快照
#             （`XF_<ver>-abi.txt` / `XF_<ver>-abi-ptr.txt` 一个字都不动）
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G6-prose 回调 typedef 散文承诺门禁：
#                          TP001 合法性 + TP002 契约冻结；契约级/默认档两级；
#                          自含解析器；零白名单）
#===============================================================================
from __future__ import annotations

import argparse
import pathlib
import re
import sys

TOOL_VERSION = "rev1"
TOOL_MARK = "tools/typedef_prose.py"

# ── 状态码登记表（**唯一来源**：公共头 `Core/Status.h`）──────────────────
STATUS_HEADER = "include/XF/Core/Status.h"
DEFINE_RE = re.compile(r"^#define\s+(?P<name>XF_[A-Z0-9_]+)(?P<sep>\s|\()")
IFNDEF_RE = re.compile(r"^#ifndef\s+(?P<name>XF_[A-Z0-9_]+)\s*$")
# ⚠ **段宏不是状态码**（`XF_SEG_*` 是「高 16 位模块段」的定义）⇒ 排除。
SEG_PREFIX = "XF_SEG_"

VER_RE = re.compile(r"#define\s+XF_VERSION_(MAJOR|MINOR|PATCH)\s+(\d+)")

# ── 解析用的正则 ──────────────────────────────────────────────────────────
# 函数指针 typedef：`typedef <ret> (*Name)(<params>);`（可跨行）
FN_TYPEDEF_RE = re.compile(
    r"typedef\s+[^;{}]*?\(\s*\*\s*(?P<name>[A-Za-z_]\w*)\s*\)\s*\(")
# ⚠ **判不了的形态**：`typedef` 行里出现了 `(*` 却没有可提取的名字
#   （例如 `typedef int32_t (*)(void);` 这类无名函数指针）⇒ 门禁不可用。
FN_TYPEDEF_BROKEN_RE = re.compile(r"typedef\s+[^;{}]*?\(\s*\*[^)]*\)\s*\(")

# ── 散文抽取的形态常量（**与 `tools/prose_matrix_check.py` 同款**）────────
DOC_BLOCK_OPEN = "/**"
SLASH_DOC = "///"
TAG_RE = re.compile(r"^@([A-Za-z_][A-Za-z0-9_]*)[ \t]*(.*)$")
# 码记号：全名（`XF_` 前缀）或短名（至少含一个下划线 ⇒ 排除 `OK` 这类单词）
CODE_TOKEN_RE = re.compile(r"\b(?:XF_[A-Z0-9_]+|[A-Z][A-Z0-9]*(?:_[A-Z0-9]+)+)\b")
CLAUSE_SEP = "；;，,。：:！!？?"
# 否定式措辞：**否定词必须与返回动词相邻** ⇒「参数非法返回」里的「非」不算。
NEG_RE = re.compile(
    r"(?:不会|不再|不能|不得|不应|无须|无需|不|非)[ \t]*"
    r"(?:会|再|能|应|得)?[ \t]*"
    r"(?:改写|换写|转写|写|返回|返|产生|列|承诺|给出|报|用|取|带|含|涉及|触及|包含)"
    r"(?:成|出|为)?[ \t]*(?:该)?(?:状态)?码?[ \t]*$")
NEG_NOT_RE = re.compile(r"不是[ \t]*$")
# **非承诺提及**的措辞表：历史引述 / 对比性提及 ⇒ 不计入承诺集。
NON_PROMISE_MARKERS = (
    "原散文写", "原散文", "原写", "原句", "原措辞", "原口径", "旧散文",
    "旧事实", "旧措辞", "旧口径", "旧写法", "曾写", "曾承诺", "此前写",
    "先前写", "已撤回", "已订正", "已改为", "现已改",
    "是两件事", "是两码", "是另一", "是别的", "另一码", "不是同一",
    "并非同一", "不同于", "区别于", "而非本", "不是本入口", "不是本层",
)


class GateUnavailable(Exception):
    """门禁自身不可用（退出码 2）——**绝不静默变绿**。"""


# =============================================================================
# 词法：剥注释（**保留行数与列位置** ⇒ 行号不漂移）
# =============================================================================
def strip_comments(text: str) -> str:
    """剥掉注释，**保留换行与长度**（行号/列位置都不漂移）。

    ⚠ 字符串/字符字面量内的 `//` 与 `/*` 不是注释 ⇒ 必须先做字面量状态机。
    """
    out: list = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            quote = c
            out.append(c)
            i += 1
            while i < n:
                if text[i] == "\\" and i + 1 < n:
                    out.append(text[i:i + 2])
                    i += 2
                    continue
                out.append(text[i])
                if text[i] == quote:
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


def _strip_markup(text: str) -> str:
    """去掉行内标记（`**` 强调 / `` ` `` 反引号）⇒ 否定式识别不被标记打断。"""
    return text.replace("**", "").replace("`", "").replace("*", "")


def _is_negated(window: str) -> bool:
    """紧邻码记号的窗口文本是否是**否定式**提及（⇒ 不算承诺）。"""
    return bool(NEG_NOT_RE.search(window) or NEG_RE.search(window))


def _is_non_promise(window: str) -> bool:
    """窗口文本是否表明该提及是**历史引述 / 对比性提及**（⇒ 不算承诺）。"""
    return any(m in window for m in NON_PROMISE_MARKERS)


def _before_window(text: str, start: int, span: int = 40) -> str:
    """码记号**之前**的窗口：自上一个子句分隔符起，最多 `span` 个字符。"""
    bstart = max((text.rfind(c, 0, start) for c in CLAUSE_SEP)) + 1
    return text[max(bstart, start - span):start]


def _after_window(text: str, end: int, span: int = 40) -> str:
    """码记号**之后**的窗口：到下一个子句分隔符止，最多 `span` 个字符。"""
    ends = [p for p in (text.find(c, end) for c in CLAUSE_SEP) if p >= 0]
    aend = min(ends) if ends else len(text)
    return text[end:min(aend, end + span)]


# =============================================================================
# 状态码登记表
# =============================================================================
def status_registry(root: pathlib.Path) -> set:
    """`include/XF/Core/Status.h` 的**状态码登记表**（码名集合）。

    ⚠ **登记表 = 该头里全部 `#define XF_<名>` 宏**，但**排除**三类：
      ① **头文件守卫**（`#ifndef XF_CORE_STATUS_H` 后的那个 `#define`）；
      ② **段宏** `XF_SEG_*`（高 16 位模块段，不是状态码）；
      ③ **函数式宏**（`XF_MAKE_STATUS(...)` / `XF_SUCCEEDED(...)`）。
    ⇒ 实测公共头登记表共 **60** 个码（`XF_OK` + 59 个失败码）。
    """
    path = root / STATUS_HEADER
    if not path.is_file():
        raise GateUnavailable(f"找不到状态码登记表 {STATUS_HEADER}")
    try:
        text = path.read_text(encoding="utf-8")
    except (UnicodeDecodeError, OSError) as exc:
        raise GateUnavailable(f"状态码登记表读不出来：{exc}") from exc
    lines = text.split("\n")
    guard = ""
    for line in lines:
        m = IFNDEF_RE.match(line)
        if m:
            guard = m.group("name")
            break
    codes: set = set()
    for line in lines:
        m = DEFINE_RE.match(line)
        if not m:
            continue
        name = m.group("name")
        if m.group("sep") == "(":        # 函数式宏（XF_MAKE_STATUS / XF_SUCCEEDED）
            continue
        if name == guard:                # 头文件守卫
            continue
        if name.startswith(SEG_PREFIX):   # 段宏
            continue
        codes.add(name)
    if not codes:
        raise GateUnavailable(f"状态码登记表 {STATUS_HEADER} 里解析出 0 个码")
    return codes


def resolve_code(token: str, registry: set) -> tuple:
    """码记号 → (全名 | None, 是否歧义)。

    · 全名 `XF_X` 在登记表里 ⇒ (全名, False)；
    · 全名不在登记表里 ⇒ (None, False) ⇒ **TP001 违规**（未登记 / 拼错）；
    · **短名** `X_Y` ⇒ 在登记表里按「`XF_` + 短名」或「后缀 `_短名`」找：
      恰好 1 个 ⇒ (该全名, False)；0 个 ⇒ (None, False)（未登记 / 拼错）；
      **多个 ⇒ 歧义 ⇒ 门禁不可用**（不猜 ⇒ 退出码 2）。
    """
    if token.startswith("XF_"):
        return (token, False) if token in registry else (None, False)
    hits = sorted(c for c in registry
                  if c == "XF_" + token or c.endswith("_" + token))
    if len(hits) == 1:
        return (hits[0], False)
    if not hits:
        return (None, False)
    return (None, True)


# =============================================================================
# 文档块与标签
# =============================================================================
def _doc_body(lines: list, start: int, end: int) -> list:
    """文档块的正文行（**去掉**注释外壳，保留原行号）。

    · `/** … */` 块：首行取 `/**` 之后、末行取 `*/` 之前；
    · `///` 行组：每行取 `///` 之后。
    """
    out: list = []
    for idx in range(start, end):
        raw = lines[idx]
        s = raw
        if idx == start and DOC_BLOCK_OPEN in s:
            s = s.split(DOC_BLOCK_OPEN, 1)[1]
        if idx == end - 1 and "*/" in s:
            s = s.split("*/", 1)[0]
        s = s.strip()
        if s.startswith(SLASH_DOC) and not s.startswith(SLASH_DOC + "<"):
            s = s[len(SLASH_DOC):]
        out.append((idx + 1, s.strip()))
    return out


def find_doc(lines: list, decl_line: int) -> list:
    """typedef 声明行 `decl_line`（0 基）**正上方**的文档块正文。

    ⚠ **只认「最近的、正上方的」文档块**：从声明行往上跳过空行 ⇒
      ① 命中 `*/` 结尾 ⇒ 往上找 `/**` 的块；
      ② 命中 `///` 行 ⇒ 往上收集**连续**的 `///` 行组；
      ③ 命中代码 ⇒ **无文档块**（本 typedef 的承诺集为空）。
    ⇒ 「文档块在 typedef 上面但中间隔了别的声明」不会被误认领。
    """
    j = decl_line - 1
    while j >= 0 and not lines[j].strip():
        j -= 1
    if j < 0:
        return []
    raw = lines[j].strip()
    if raw.endswith("*/"):
        k = j
        while k >= 0:
            s = lines[k].strip()
            if DOC_BLOCK_OPEN in s:
                return _doc_body(lines, k, j + 1)
            if s and not s.startswith("*") and not s.startswith("/*"):
                return []          # 中间是代码 ⇒ 这不是本 typedef 的文档块
            k -= 1
        return []
    if raw.startswith(SLASH_DOC) and not raw.startswith(SLASH_DOC + "<"):
        k = j
        while k >= 0:
            s = lines[k].strip()
            if not (s.startswith(SLASH_DOC) and not s.startswith(SLASH_DOC + "<")):
                break
            k -= 1
        return _doc_body(lines, k + 1, j + 1)
    return []


def _tags(body: list) -> list:
    """把文档块拆成标签：[(标签名, [(行号, 文本)])]（续行归入上一个标签）。"""
    tags: list = []
    cur_name = ""
    cur: list = []
    for ln, text in body:
        s = text.strip()
        if s.startswith("*"):
            s = s[1:].strip()
        m = TAG_RE.match(s)
        if m:
            if cur_name:
                tags.append((cur_name, cur))
            cur_name = m.group(1)
            cur = [(ln, m.group(2).strip())]
        elif cur_name:
            cur.append((ln, s))
    if cur_name:
        tags.append((cur_name, cur))
    return tags


def _join_tag(items: list) -> tuple:
    """把一个标签的多行正文拼成一段文本，并给出「字符 → 行号」的映射。"""
    buf: list = []
    line_of: list = []
    for k, (ln, text) in enumerate(items):
        if k:
            buf.append("\n")
            line_of.append(ln)
        buf.append(text)
        line_of.extend([ln] * len(text))
    return "".join(buf), line_of


# =============================================================================
# 采集：一个回调 typedef 的承诺集
# =============================================================================
class Typedef:
    """一个函数指针 typedef（= 一个回调槽的类型）。"""

    __slots__ = ("name", "header", "line", "promised", "has_return",
                 "unregistered", "negated", "quoted")

    def __init__(self, name: str, header: str, line: int) -> None:
        self.name = name
        self.header = header
        self.line = line
        self.promised: dict = {}      # 全名 -> (标签, 行号, 记号)
        self.has_return = False
        self.unregistered: list = []  # [(记号, 行号)]：未登记 / 拼错的码
        self.negated = 0              # 否定式提及数（消音不消迹）
        self.quoted = 0               # 历史引述 / 对比性提及数

    @property
    def key(self) -> str:
        return self.name

    @property
    def codes(self) -> frozenset:
        return frozenset(self.promised)


def collect_header(path: pathlib.Path, rel: str, registry: set) -> list:
    """一个公共头 → [Typedef]（承诺集已抽取）。"""
    try:
        raw = path.read_text(encoding="utf-8")
    except (UnicodeDecodeError, OSError) as exc:
        raise GateUnavailable(f"{rel}: 读不出来：{exc}") from exc
    lines = raw.split("\n")
    code = strip_comments(raw)
    code_lines = code.split("\n")
    if len(code_lines) != len(lines):
        raise GateUnavailable(f"{rel}: 剥注释后行数漂移（解析器判不了）")

    # ── 找出所有函数指针 typedef 声明 ──
    decls: list = []          # [(起始行号, 名字)]
    for m in FN_TYPEDEF_RE.finditer(code):
        decls.append((code.count("\n", 0, m.start()), m.group("name")))
    broken = FN_TYPEDEF_BROKEN_RE.search(code)
    if broken and not FN_TYPEDEF_RE.match(code, broken.start()):
        raise GateUnavailable(
            f"{rel}:{code.count(chr(10), 0, broken.start()) + 1}: "
            f"判不了的函数指针 typedef（无名 / 形态异常）")

    out: list = []
    for start_line, name in decls:
        td = Typedef(name, rel, start_line + 1)
        body = find_doc(lines, start_line)
        for tag, items in _tags(body):
            if tag not in ("return", "retval"):
                continue
            td.has_return = True
            text, line_of = _join_tag(items)
            for m in CODE_TOKEN_RE.finditer(text):
                tok = m.group(0)
                code_name, ambiguous = resolve_code(tok, registry)
                if ambiguous:
                    raise GateUnavailable(
                        f"{rel}:{start_line + 1}: 短名 `{tok}` 在登记表里有多个"
                        f"候选（歧义 ⇒ 不猜）")
                ln = line_of[m.start()] if m.start() < len(line_of) else 0
                before = _strip_markup(_before_window(text, m.start()))
                after = _strip_markup(_after_window(text, m.end()))
                if _is_negated(before):
                    td.negated += 1
                    continue
                if _is_non_promise(before + " " + after):
                    td.quoted += 1
                    continue
                if code_name is None:
                    td.unregistered.append((tok, ln))
                    continue
                td.promised.setdefault(code_name, (tag, ln, tok))
        out.append(td)
    return out


def public_headers(root: pathlib.Path) -> list:
    base = root / "include" / "XF"
    return sorted(base.rglob("*.h")) if base.is_dir() else []


def version_of(texts: dict) -> str:
    for text in texts.values():
        g = {m.group(1): m.group(2) for m in VER_RE.finditer(text)}
        if {"MAJOR", "MINOR", "PATCH"} <= g.keys():
            return f"{g['MAJOR']}.{g['MINOR']}.{g['PATCH']}"
    return "0.0.0"


def collect(root: pathlib.Path) -> tuple:
    """采集全部回调 typedef 的承诺集 → (typedefs, registry, version, 头数)。

    ⚠ **排序固定**（按头路径 → typedef 名）⇒ 输出逐字节可复现。
    """
    headers = public_headers(root)
    registry = status_registry(root)
    typedefs: list = []
    texts: dict = {}
    for h in headers:
        rel = h.relative_to(root).as_posix()
        try:
            texts[h] = h.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            pass
        typedefs.extend(collect_header(h, rel, registry))
    typedefs.sort(key=lambda t: (t.header, t.name))
    # ⚠ **同名 typedef ⇒ 承诺集归属有歧义**（C++ 里本就非法）⇒ 不猜 ⇒ 不可用。
    seen: dict = {}
    for t in typedefs:
        if t.name in seen:
            raise GateUnavailable(
                f"同名回调 typedef `{t.name}`（{seen[t.name]} 与 {t.header}）"
                f"⇒ 承诺集归属有歧义 ⇒ 不猜")
        seen[t.name] = t.header
    return typedefs, registry, version_of(texts), len(headers)


# =============================================================================
# 快照：渲染与解析
# =============================================================================
SNAP_HEADER = (
    "# XF 回调 typedef 散文承诺门禁基线（G6-PROSE）· 版本 {ver}",
    "# 由 `python3 tools/typedef_prose.py --accept` 生成；**请勿手工编辑**。",
    "# 记录内容：每个**函数指针 typedef** 的「`@return`/`@retval` 散文承诺的",
    "#   状态码集合」（**逐条可核**：一行一个 typedef，码名按字典序）。",
    "# 判据：",
    "#   · TP001 合法性：承诺的每个码必须在 `include/XF/Core/Status.h` 的",
    "#     状态码登记表里（未登记 / 拼错 ⇒ 判红）。",
    "#   · TP002 契约冻结：承诺码集合的**增 / 删 / 改名**是公开契约变更。",
    "# 两级档位（范式对齐 `tools/abi_ptr.py`）：",
    "#   · **契约级**（有 `P` 行、无 `R` 行）：集合变化 ⇒ 判红，计入",
    "#     「公共面契约漂移」⇒ 须走「提升 minor + 接口评审」。",
    "#   · **默认档**（有 `R` 行）：集合变化 ⇒ **单列**、**不要求**提升 minor、",
    "#     默认**不判红**（`--strict` 判红）。**删掉 `R` 行即恢复判红**。",
    "#   · **未登记**（无 `P` 行）：承诺集合未冻结 ⇒ 同默认档。",
    "# ⚠ **登记 ≠ 豁免**：`R` 行不跳过任何扫描（零白名单 / 零豁免），只是把",
    "#   该 typedef 的承诺集合标为「尚未冻结」⇒ 每次运行照常打印、单列计数。",
)

P_ROW_RE = re.compile(r"^P\s+(?P<name>[A-Za-z_]\w*)\s*(?P<codes>[A-Za-z0-9_ ]*?)\s*$")
R_ROW_RE = re.compile(r"^R\s+(?P<name>[A-Za-z_]\w*)\s+(?P<reason>.+?)\s*$")


def render(typedefs: list, ver: str, registry_rows: dict) -> str:
    """渲染基线文本（`P` 行 = 承诺码集合；`R` 行 = 默认档登记）。

    ⚠ **默认档登记行原样保留**（`--accept` 不得抹掉人的登记）⇒ 登记是
      **待裁提案**，不是工具自己生成的结论。
    """
    out: list = [line.format(ver=ver) for line in SNAP_HEADER]
    cur = None
    for t in typedefs:
        if t.header != cur:
            cur = t.header
            out.append(f"# {cur}")
        codes = " ".join(sorted(t.codes))
        out.append(("P " + t.name + " " + codes).rstrip())
        reason = registry_rows.get(t.name)
        if reason:
            out.append(f"R {t.name} {reason}")
    return "\n".join(out) + "\n"


def parse_snapshot(text: str) -> tuple:
    """解析基线文本 → ({typedef名: 码集合}, {typedef名: 登记理由})。"""
    sets: dict = {}
    registry: dict = {}
    for line in text.splitlines():
        if line.startswith("P "):
            m = P_ROW_RE.match(line)
            if not m:
                continue
            codes = frozenset(m.group("codes").split()) if m.group("codes") else frozenset()
            sets[m.group("name")] = codes
        elif line.startswith("R "):
            m = R_ROW_RE.match(line)
            if not m:
                continue
            registry[m.group("name")] = m.group("reason")
    return sets, registry


# =============================================================================
# 比对
# =============================================================================
class Finding:
    """一条发现。"""

    __slots__ = ("level", "rule", "kind", "key", "detail")

    def __init__(self, level: str, rule: str, kind: str, key: str,
                 detail: str) -> None:
        self.level = level        # "legality" | "contract" | "advisory"
        self.rule = rule          # "TP001" | "TP002"
        self.kind = kind          # 变化种类（可读）
        self.key = key
        self.detail = detail

    def __str__(self) -> str:
        return f"[{self.level}] {self.rule} {self.kind}：{self.key}（{self.detail}）"


def compare(base: dict, registry_rows: dict, typedefs: list) -> list:
    """基线 vs 当前 → 发现列表（顺序固定）。

    ⚠ **档位判定**：
      · 有 `P` 行 + 无 `R` 行 ⇒ **契约级**（变化 ⇒ 判红，计入契约漂移）；
      · 有 `R` 行 ⇒ **默认档**（变化 ⇒ 单列、默认不判红，`--strict` 判红）；
      · 无 `P` 行 ⇒ **未登记**（同默认档）。
    """
    findings: list = []
    cur = {t.name: t for t in typedefs}

    # ── TP001：承诺的码必须在登记表里 ──
    for t in typedefs:
        for tok, ln in t.unregistered:
            findings.append(Finding(
                "legality", "TP001", "未登记的码", t.name,
                f"`{tok}` 不在状态码登记表里（{t.header}:{ln}）"
                f"——散文承诺了一个不存在的码"))

    # ── TP002：承诺码集合的增 / 删 / 改名 ──
    for name in sorted(set(base) | set(cur)):
        t = cur.get(name)
        old = base.get(name)
        if t is None:
            findings.append(Finding(
                "advisory" if name in registry_rows else "contract",
                "TP002", "回调 typedef 消失", name,
                f"回调 typedef 消失了（基线承诺 {', '.join(sorted(old)) or '（空）'}）"
                f"⇒ 公开契约变更"))
            continue
        new = t.codes
        if old is None:
            if not new:
                # ⚠ **未登记 + 承诺集为空** ⇒ 散文**没有承诺任何码**
                #   ⇒ 没有可冻结的东西 ⇒ **不报**（新增一个不承诺任何码的回调
                #   是合法的；它的**存在性**由 `tools/abi.py` 管，不在本门禁范围）。
                continue
            findings.append(Finding(
                "advisory", "TP002", "未登记的回调 typedef", name,
                f"未登记的回调 typedef（当前承诺 {', '.join(sorted(new))}）"
                f"⇒ 承诺集合未冻结"))
            continue
        if old == new:
            continue
        added = sorted(new - old)
        removed = sorted(old - new)
        detail = []
        if added:
            detail.append("增 " + ", ".join(added))
        if removed:
            detail.append("删 " + ", ".join(removed))
        level = "advisory" if name in registry_rows else "contract"
        findings.append(Finding(
            level, "TP002", "承诺码变化", name,
            "承诺码集合变化（" + "；".join(detail) + f"）· {t.header}:{t.line}"))
    findings.sort(key=lambda f: (f.level, f.rule, f.key))
    return findings


def print_registry(typedefs: list, registry_rows: dict) -> None:
    """默认档登记**每次运行照常打印**（登记 ≠ 豁免 ⇒ 不许静默放过）。"""
    if not registry_rows:
        return
    cur = {t.name: t for t in typedefs}
    print(f"  默认档登记（{len(registry_rows)} 项；登记 ≠ 豁免）：")
    for name in sorted(registry_rows):
        t = cur.get(name)
        state = ("当前承诺：" + (", ".join(sorted(t.codes)) or "（空）")) if t \
            else "当前：**该 typedef 不在公共头里**"
        print(f"    {name} —— {registry_rows[name]}")
        print(f"      {state}")


# =============================================================================
# CLI
# =============================================================================
def baseline_path(root: pathlib.Path, ver: str) -> pathlib.Path:
    """基线路径**由版本宏派生**（不得手写死路径）。"""
    return root / "docs" / "ABI" / f"XF_{ver}-typedef-prose.txt"


def edit_registry_rows(text: str, name: str, reason: str | None) -> str:
    """基线文本 → 改完的基线文本（**只动 `R` 行**，`P` 行逐字不动**）。

    · `reason` 非空 ⇒ 登记（已有则替换；无则插在该 typedef 的 `P` 行之后）；
    · `reason` 为 `None` ⇒ 取消登记（删掉那一行 ⇒ **恢复判红**）。
    """
    lines = text.split("\n")
    out: list = []
    inserted = False
    for line in lines:
        if line.startswith("R ") and R_ROW_RE.match(line) \
                and R_ROW_RE.match(line).group("name") == name:
            if reason is not None:
                out.append(f"R {name} {reason}")
                inserted = True
            continue                    # 取消登记 ⇒ 删行；登记 ⇒ 替换
        out.append(line)
        if reason is not None and not inserted and line.startswith("P ") \
                and P_ROW_RE.match(line) \
                and P_ROW_RE.match(line).group("name") == name:
            out.append(f"R {name} {reason}")
            inserted = True
    if reason is not None and not inserted:
        out.append(f"R {name} {reason}")
    return "\n".join(out)


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G6-prose 回调 typedef 散文承诺门禁"
                    "（TP001 合法性 + TP002 契约冻结）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true", help="与基线比对（漂移即红）")
    ap.add_argument("--accept", action="store_true", help="以当前状态覆盖基线")
    ap.add_argument("--force", action="store_true",
                    help="配合 `--accept`：允许覆盖**已存在**的基线"
                         "（默认拒绝 ⇒ 防「顺手重新基线化」把漂移洗掉）")
    ap.add_argument("--strict", action="store_true",
                    help="默认档的**承诺码集合变化**也判红（登记项不是豁免）")
    ap.add_argument("--register", metavar="TYPEDEF",
                    help="把该回调 typedef 登记为**默认档**（承诺码集合未冻结）"
                         "：变化只单列、不要求提升 minor、默认不判红"
                         "（`--strict` 判红）；**删掉登记行即恢复判红**")
    ap.add_argument("--unregister", metavar="TYPEDEF",
                    help="取消该回调 typedef 的**默认档登记** ⇒ 回到契约级"
                         "⇒ 恢复判红")
    ap.add_argument("--reason", default="",
                    help="配合 `--register`：登记理由（**必填**，写进基线）")
    ap.add_argument("--report", action="store_true",
                    help="打印当前全部回调 typedef 的承诺集合（人工复核用）")
    args = ap.parse_args()

    root = pathlib.Path(args.root).resolve()
    try:
        typedefs, registry, ver, n_headers = collect(root)
    except GateUnavailable as exc:
        print(f"typedef_prose: 门禁不可用：{exc}", file=sys.stderr)
        print("        （判不了 ⇒ 不猜 ⇒ 退出码 2；**绝不静默变绿**）",
              file=sys.stderr)
        return 2

    if n_headers == 0:
        print("typedef_prose: 未找到公共头（include/XF/*.h）——这不是通过，是未执行",
              file=sys.stderr)
        return 2
    if not typedefs:
        print("typedef_prose: 公共头里没有解析到任何函数指针 typedef"
              "——这不是通过，是未执行", file=sys.stderr)
        return 2

    n_with = len([t for t in typedefs if t.has_return])
    n_codes = sum(len(t.codes) for t in typedefs)
    n_distinct = len({c for t in typedefs for c in t.codes})
    n_unreg = sum(len(t.unregistered) for t in typedefs)
    baseline = baseline_path(root, ver)

    # ── 读基线（`--accept` / `--report` 也要读：默认档登记行必须原样保留）──
    old_sets: dict = {}
    old_rows: dict = {}
    if baseline.exists():
        try:
            old_sets, old_rows = parse_snapshot(
                baseline.read_text(encoding="utf-8"))
        except (UnicodeDecodeError, OSError) as exc:
            print(f"typedef_prose: 基线读不出来：{exc}", file=sys.stderr)
            return 2

    if args.report:
        print(f"typedef_prose: 版本 {ver} · 公共头 {n_headers} 个 · "
              f"函数指针 typedef {len(typedefs)} 个 · "
              f"有 @return/@retval 承诺 {n_with} 个 · "
              f"对账承诺码 {n_codes} 个（去重 {n_distinct} 个）")
        for t in typedefs:
            codes = ", ".join(sorted(t.codes)) or "（无）"
            print(f"  {t.name}  承诺={codes}  "
                  f"[{'有@return' if t.has_return else '无@return'}]  "
                  f"({t.header}:{t.line})")
        print_registry(typedefs, old_rows)
        return 0

    if args.accept:
        if baseline.exists() and old_sets and not args.force:
            print(f"typedef_prose: 基线已存在 {baseline.relative_to(root).as_posix()}"
                  f"（{len(old_sets)} 条登记）——加 `--force` 才覆盖",
                  file=sys.stderr)
            return 2
        keep = {k: v for k, v in old_rows.items()
                if any(t.name == k for t in typedefs)}
        dropped = sorted(set(old_rows) - set(keep))
        docs = root / "docs" / "ABI"
        docs.mkdir(parents=True, exist_ok=True)
        text = render(typedefs, ver, keep)
        baseline.write_text(text, encoding="utf-8")
        print(f"typedef_prose: 已接受基线 {baseline.relative_to(root).as_posix()}"
              f"（{len(typedefs)} 个 typedef / {n_codes} 个承诺码 / 版本 {ver}）")
        if keep:
            print(f"typedef_prose: 保留默认档登记 {len(keep)} 项（登记 ≠ 豁免）")
        if dropped:
            print(f"typedef_prose: 提示：{len(dropped)} 条默认档登记对应的 typedef "
                  f"已不在公共头里 ⇒ 已丢弃（{', '.join(dropped)}）")
        return 0

    # ── 登记 / 取消登记（**只动基线里的 `R` 行**；`P` 行逐字不动）──
    if args.register or args.unregister:
        if not baseline.exists():
            print(f"typedef_prose: 基线不存在 {baseline.relative_to(root).as_posix()}",
                  file=sys.stderr)
            return 2
        name = args.register or args.unregister
        if not any(t.name == name for t in typedefs):
            print(f"typedef_prose: 公共头里没有回调 typedef `{name}`", file=sys.stderr)
            return 2
        if args.register and not args.reason.strip():
            print("typedef_prose: `--register` 必须给 `--reason`"
                  "（登记理由写进基线 ⇒ 判据在表里，不在代码里）", file=sys.stderr)
            return 2
        text = baseline.read_text(encoding="utf-8")
        if args.register:
            new_text = edit_registry_rows(text, name, args.reason.strip())
            print(f"typedef_prose: 已登记 {name} 为默认档（登记 ≠ 豁免；"
                  f"`--strict` 判红；删掉这一行即恢复判红）")
        else:
            new_text = edit_registry_rows(text, name, None)
            print(f"typedef_prose: 已取消 {name} 的默认档登记 ⇒ 回到契约级"
                  f"（承诺码集合变化恢复判红）")
        baseline.write_text(new_text, encoding="utf-8")
        return 0

    if not args.check:
        print(render(typedefs, ver, old_rows), end="")
        return 0

    if not baseline.exists():
        print(f"typedef_prose: 基线不存在 {baseline.relative_to(root).as_posix()}",
              file=sys.stderr)
        print("        请以 `python3 tools/typedef_prose.py --accept --root .` "
              "建立基线。", file=sys.stderr)
        return 2

    findings = compare(old_sets, old_rows, typedefs)
    legality = [f for f in findings if f.level == "legality"]
    contract = [f for f in findings if f.level == "contract"]
    advisory = [f for f in findings if f.level == "advisory"]
    strict_extra = advisory if args.strict else []

    if not findings:
        print(f"typedef_prose: 回调 typedef 散文承诺一致（版本 {ver}，"
              f"{len(typedefs)} 个 typedef / {n_with} 个有承诺 / "
              f"{n_codes} 个对账码）")
        print_registry(typedefs, old_rows)
        return 0

    for f in findings:
        if f.level == "advisory" and not args.strict:
            print(f"  [提示·默认档] {f.rule} {f.kind}：{f.key}"
                  f"（{f.detail}） —— 不判红（该 typedef 登记为「承诺集合"
                  f"尚未冻结」）；`--strict` 判红")
            continue
        print(f"  {f}")

    print_registry(typedefs, old_rows)
    print(f"typedef_prose: TP001 违规 {len(legality)} 项 · "
          f"公共面契约漂移 {len(contract)} 项 · "
          f"默认档承诺变化 {len(advisory)} 项"
          + (f" · `--strict` 追加判红 {len(strict_extra)} 项" if args.strict else ""))
    if legality:
        print("typedef_prose: 散文承诺了不存在的状态码 ⇒ 判红。", file=sys.stderr)
    if contract:
        print("typedef_prose: 公共面契约漂移。变更须走「提升 minor + 接口评审」。",
              file=sys.stderr)
    if strict_extra:
        print("typedef_prose: `--strict`：默认档的承诺码集合变化一并判红。",
              file=sys.stderr)
    # ⚠ **只有判红级发现才返回 1**：默认档的承诺集合变化默认是**提示**。
    if legality or contract or strict_extra:
        return 1
    print("typedef_prose: 仅有默认档**提示**（默认不判红）；`--strict` 可令其判红。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
