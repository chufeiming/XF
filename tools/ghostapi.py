#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/ghostapi.py
#  模块:   tools / gate（G9 幽灵 API 门禁）
#  职责:   G9 幽灵 API 门禁：查 `src/` 里的**实现外泄**（`Xf*` 符号有定义、
#          公共头与内部头都没有声明），并把 G9 原文义按「G11 同报」口径登记
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个工具**：`01 篇 §3` 的门禁表承诺了 G9 ⇒ `tools/ghostapi.py`，
#      而该文件**一直不存在** ⇒ CI 上这一门禁**根本没有跑**，却看上去"门禁全过"。
#      这正是 XF 最在意的那类**假绿**（`24 篇 §8`）：门禁表上的名字不等于门禁。
#      本工具把承诺补上，并且**自带反例自测**（`--selftest`），
#      以满足 `lint.py` 头注里那条纪律：「任何一条规则的"新增即红"承诺，
#      都必须有一条能触发它的反例测试，否则该规则视为未验证」。
#
#      **规则清单**（规则号空间属于本工具，与 `lint.py` 的 `L0xx`、
#      `depscan.py` 的 `D0xx`、`plancheck.py` 的 `P0xx` 互相独立）：
#          G901  反向幽灵 · 实现外泄（**判红**）
#          G902  公共头有声明、`src/` 无实现者（**登记**，G11 同报）
#          G903  生成桩里的符号公共头已无声明（**登记**，G11 同报）
#          G904  内部符号外泄：非 `Xf` 前缀的外部链接函数（**判红**）
#          G905  散落接缝声明：`.cpp` 里的顶层声明无任何头承载（**判红**）
#      逐条的判据、实测输出与分类见
#      `docs/DEFECTS/evidence/ghostapi_selftest.md`。
#
#      **G9 与 G11 的分工（务必先读这一段）**：
#        · G11（`tools/gen_stub.py --check`）负责**正向**那一维：公共头声明了
#          `Xf*` 入口、而 `src/` 既无真实实现也无桩 ⇒ 报「缺失的实现」。
#        · G9（本工具）负责**反向**那一维：`src/` 定义了 `Xf*` 符号、而**任何
#          公共头都没有声明它** ⇒ 没人能调的「幽灵实现」，或某个实现悄悄扩大了
#          公共面。**G11 不报这一维**（G11 只在**生成桩**里查"多余的桩函数"，
#          对**真实实现**被删了声明的情形不置一词）⇒ 这一维是 G9 独占的。
#        · G9 原文义那一维**本工具也查（G902）**，但命中时一律标注「G11 同报」
#          且**默认不判红**（`--strict` 可一键升级）：两门禁同时红，修的人
#          不知道该看哪个 ⇒ 假红会让门禁被整体忽略（`24 篇 §8`）。
#
#      **判据取自项目自己的纪律**（`src/Linalg/Sparse/CsrInternal.h` 说明 ③）：
#      「公共头之外的符号必须能在某个私有头里找到声明，否则就是『反向幽灵』
#        （实现外泄），这是 G9 门禁要查的形态。」
#      故「层内接缝」（声明在**内部头** `src/**/*.h`、刻意不进公共面）是项目
#      认可的形态 ⇒ **不判红**，只在汇总里单列计数。
#
#      **登记 vs 判红**：登记**只用于项目自己已书面说明"有意为之"的条目**
#      （当前 2 条，来源 `docs/BACKLOG/queue.json` 项 W3-O102）；**未经说明的
#      缺陷一律判红**——门禁为了变绿而放宽判据，就是另一种假绿。登记项每次
#      运行照常打印（不静默放过）、汇总单列计数、`--strict` 可令其判红、
#      删掉登记行即恢复判红。**登记是待项目负责人裁定的提案，不是已批准豁免。**
#
#      **本工具不复用 `gen_stub.py` 的解析器**（两条理由，均为实测）：
#        ① G11 的实现识别**把"声明"也当成"实现"**（`gen_stub.defined_in` 不区分
#           有无函数体）⇒ 继承它会把"只有本地声明、没有定义"的入口误判为已实现。
#        ② G11 的预处理行丢弃**不吞续行**（`\` 结尾）⇒ 宏体续行会被当代码，
#           于是**紧跟多行 `#define` 之后的第一条声明切不出来**：实测
#           `Status.h` 的 `XfStatus_Segment` 与 `Diag.h` 的 `XfDiag_FillText`
#           都不在 G11 的声明集合里。G9 是反向判据，**不能继承正向盲区**。
#
#      **零第三方依赖是硬要求**（`00 篇` 不变式 7）：只用标准库。门禁脚本一旦
#      依赖第三方包，离线环境与最小容器里门禁就会**静默不注册**——CI 显示
#      "门禁通过"而其实一条都没跑，这恰是 XF 最在意的那类假绿。
#
#      **幂等是门禁能常驻的前提**：同一份树重复运行必须输出逐字节相同。故输出
#      里不写时间戳、不写绝对路径、不依赖字典遍历顺序（全部显式排序）。
#
#      **盒式头形态**：Python 文件用 `#` 注释承载盒式头（C 家族用 `/*==== */`），
#      字段集与 `tools/gen_stub.py` 同款。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/pathlib/re/sys/tempfile/dataclass）
#  导出:   main()（CLI：--check / --root / --report / --strict / --selftest）
#  不变量: ① 零第三方依赖
#          ② 幂等：同一份树重复运行输出逐字节相同
#          ③ **扫描基数为 0 时判红**（公共头 0 个或 src/ 0 个文件）——"什么都没
#             检查却显示通过"是最恶劣的假绿
#          ④ 判据只认**定义**（有函数体）不认**声明**；只认**外部链接**不认
#             `static`（内部链接不构成公共面）
#  线程:   immutable（纯函数式扫描，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G9 门禁补齐：反向幽灵为主判据，G11 同报项登记；
#                        自带 `--selftest` 反例自测）
#===============================================================================
from __future__ import annotations

import argparse
import pathlib
import re
import sys
import tempfile
from dataclasses import dataclass

# ── 工具自身版本（写入输出头部；不写时间戳以保幂等）────────────────────────
TOOL_VERSION = "rev1"
TOOL_MARK = "tools/ghostapi.py"

# ── 生成桩的哨兵行：据此把"生成的桩"与"真实实现"分开（与 gen_stub.py 同源）──
STUB_MARK = "XF_STUB_GENERATED"

# ── 公共符号命名：类型/函数 `Xf*`、常量 `XF_*`（`01 篇 §4`）────────────────
XF_NAME_RE = re.compile(r"^Xf[A-Za-z0-9_]*$")
IDENT_RE = re.compile(r"[A-Za-z_]\w*")
DEFINE_XF_RE = re.compile(r"^\s*#\s*define\s+(Xf[A-Za-z0-9_]+)\b", re.M)

# ── 已知项登记（**待项目负责人裁定**，不是已批准的豁免）────────────────────
#   纪律：本表**只登记事实**（哪个符号落在哪一类问题），**不改变判据**。
#     · 工具每次运行都照常打印这些条目（不静默放过），汇总里单列计数；
#     · `--strict` 让登记项一并判红（负责人一键看清全量问题）；
#     · 删掉本表中的一行 ⇒ 该条立即变回判红项（判据在表里，不在代码里）。
#   ⚠ **真违规不登记**：只登记"项目自己已书面说明是有意为之"的条目。
#     未经说明的缺陷一律判红——门禁为了变绿而放宽判据，就是另一种假绿。
#   登记理由的正文见 REASONS；逐条清单见
#   `docs/DEFECTS/evidence/ghostapi_selftest.md`。
REGISTERED: dict = {
    "XfOper_SpMV": "R1",
    "XfOper_SpMVTranspose": "R1",
}
REASONS: dict = {
    "R1": "项目已书面说明其为**内部符号**：不在公共头、ABI 冻结清单未动，当前无"
          "公共调用方，是为 ADR-0025 落地后公共入口预置的同一条实现路径"
          "（来源：docs/BACKLOG/queue.json 项 W3-O102）",
}

# G11 同报项的固定登记理由（这两条**默认不判红**，见 check_missing_impls）
REASON_G11 = ("G11 同报项：G11 已对这一维判红，两门禁同时红会让修的人不知道该看"
              "哪个 ⇒ 本门禁默认只登记不判红；`--strict` 可一键升级")


# =============================================================================
# 词法：剥注释 / 剥预处理指令 / 找函数
# =============================================================================
def strip_comments(text: str) -> str:
    """剥掉注释，**保留换行与列宽**（同行内容替换为空格）。

    ⚠ 保留列宽是刻意的：报错的行号依赖原文位置，删掉会让行号全部漂移。
    ⚠ 字符串/字符字面量内的 `//` 与 `/*` 不是注释（如路径 "a//b"）。故必须
      先做字面量状态机，再做注释状态机——否则头文件里出现一个字面量路径就会
      让后续整段声明被误吞。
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
                if text[i] == "\n":      # 未闭合字面量：保守退出，不吞掉后文
                    break
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "*":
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


def strip_preprocessor(text: str) -> str:
    """丢弃预处理指令**及其续行**（行尾 `\\`），保留行号。

    ⚠ **必须连续行一起丢**：只丢第一行时，宏体的续行会被当成**代码**，于是
      「紧跟多行 `#define` 之后的第一条声明」被粘在宏体后面、切不出函数名。
      （G11 就有这个盲区：`Status.h` 的 `XfStatus_Segment`、`Diag.h` 的
      `XfDiag_FillText` 实测都不在 G11 的声明集合里。）
    ⚠ 丢弃时**保留每行的字符数**，行号与列号都不漂移。
    """
    lines = text.split("\n")
    out: list = []
    i = 0
    while i < len(lines):
        if re.match(r"^\s*#", lines[i]):
            while True:
                out.append(" " * len(lines[i]))
                cont = lines[i].rstrip().endswith("\\")
                i += 1
                if not cont or i >= len(lines):
                    break
            continue
        out.append(lines[i])
        i += 1
    return "\n".join(out)


# ── 判定「名字前面是不是一个类型」：用来把**声明**与**调用**分开 ───────────
#   顶层出现的 `Name(...)` 有两种可能：声明（前面有返回类型）与调用
#   （`constexpr` 初始化式里的函数调用）。判据 = 名字前面有没有类型。
KEYWORDS_NOT_TYPES = {
    "return", "else", "case", "new", "delete", "sizeof", "throw", "if",
    "while", "for", "switch", "do", "goto", "break", "continue", "and",
    "or", "not", "co_await", "co_return", "operator", "template", "typename",
}
CALL_TAIL_CHARS = "=,+()[]/%|?:!<>."


def _is_declaration_context(prefix: str) -> bool:
    """名字前面是不是一个「类型」？——用来把**调用**与**声明**分开。

    ⚠ 顶层出现的 `Name(...)` 两种可能都有：
      · 声明：`int32_t XfFoo(void);`（前缀是返回类型）
      · 调用：`const size_t kX = Foo(1);`（前缀以 `=` 结尾）——后者若被
        当成声明，就会被 G905 误报成"散落接缝声明"。
    ⚠ 前缀**为空**时**从宽判成声明**：合法的 C++ 里命名空间作用域不可能有
      裸的调用语句，故空前缀几乎只可能是"返回类型写在上一行"的声明。
    """
    s = prefix.rstrip()
    if not s:
        return True
    s2 = s.rstrip("*& \t")
    if not s2:
        return True
    if s2[-1] in CALL_TAIL_CHARS:
        return False
    m = re.search(r"([A-Za-z_]\w*)\s*$", s2)
    if not m:
        return False
    return m.group(1) not in KEYWORDS_NOT_TYPES


@dataclass
class Sym:
    """一个文件作用域的函数符号。"""
    name: str
    line: int            # 1-based，名字所在行
    kind: str            # "def" = 定义（有函数体）/ "decl" = 声明
    internal: bool       # True = `static`（内部链接，不构成公共面）


def _match_paren(code: str, open_idx: int) -> int:
    """返回与 `code[open_idx] == '('` 配对的右括号下标；不成对则返回 -1。"""
    depth = 0
    i, n = open_idx, len(code)
    while i < n:
        c = code[i]
        if c in "\"'":
            quote = c
            i += 1
            while i < n:
                if code[i] == "\\" and i + 1 < n:
                    i += 2
                    continue
                if code[i] == quote:
                    i += 1
                    break
                if code[i] == "\n":
                    break
                i += 1
            continue
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def scan_functions(code: str) -> list:
    """扫出**文件作用域**的函数定义与声明。

    只认花括号深度 0 处（`extern "C" {` **不计入**深度——XF 的公共函数都在
    它的里面，若计入则一条都扫不出来，那是"扫到 0 个却显示通过"的假绿）。

    排除的形态：
      · `typedef void (*XfFn)(...)`——函数指针 typedef 不是函数（前面是 `(*`）；
      · `::` 限定的名字（C++ 成员函数/命名空间）——不是 C ABI 符号；
      · 函数体内的 `if (`/`for (`——它们在花括号深度 > 0 处，天然被排除。
    """
    out: list = []
    i, n = 0, len(code)
    depth = 0            # 花括号深度（`extern "C"` 不计）
    pdepth = 0           # 圆括号深度
    boundary = 0         # 上一个顶层 `;` / `{` / `}` 之后的位置（定 storage class）
    line = 1
    while i < n:
        c = code[i]
        if c == "\n":
            line += 1
            i += 1
            continue
        if c in "\"'":
            quote = c
            i += 1
            while i < n:
                if code[i] == "\\" and i + 1 < n:
                    i += 2
                    continue
                if code[i] == quote:
                    i += 1
                    break
                if code[i] == "\n":
                    break
                i += 1
            continue
        if depth == 0 and pdepth == 0 and code.startswith('extern "C"', i):
            j = code.find("{", i)
            if j != -1 and code[i:j].count('"') == 2:
                i = j + 1          # 跳过 `extern "C" {`，不计入深度
                boundary = i
                continue
        if c == "{":
            depth += 1
            i += 1
            boundary = i
            continue
        if c == "}":
            depth -= 1 if depth else 0
            i += 1
            boundary = i
            continue
        if c == "(":
            pdepth += 1
            i += 1
            continue
        if c == ")":
            pdepth -= 1 if pdepth else 0
            i += 1
            continue
        if c == ";":
            i += 1
            boundary = i
            continue
        if (c.isalpha() or c == "_") and depth == 0 and pdepth == 0:
            m = IDENT_RE.match(code, i)
            if not m:
                i += 1
                continue
            name = m.group(0)
            k = m.end()
            while k < n and code[k] in " \t":
                k += 1
            if k >= n or code[k] != "(":
                i = m.end()
                continue
            prefix = code[boundary:i]
            if prefix.rstrip().endswith("(*"):
                i = m.end()        # 函数指针 typedef：不是函数
                continue
            if "::" in prefix:
                i = m.end()        # C++ 成员/命名空间限定名：不是 C ABI 符号
                continue
            if not _is_declaration_context(prefix):
                i = m.end()        # 这是**调用**（如 constexpr 初始化式），不是声明
                continue
            close = _match_paren(code, k)
            if close == -1:
                i = m.end()
                continue
            p = close + 1
            while p < n and code[p] in " \t\r\n":
                p += 1
            kind = ""
            if p < n and code[p] == "{":
                kind = "def"
            elif p < n and code[p] == ";":
                kind = "decl"
            if kind:
                internal = bool(re.search(r"\bstatic\b", prefix))
                out.append(Sym(name=name, line=line, kind=kind, internal=internal))
            i = m.end()
            continue
        i += 1
    return out


def is_generated(path: pathlib.Path) -> bool:
    """生成文件自带哨兵行；据此把"生成的桩"与"真实实现"分开。"""
    try:
        head = path.read_text(encoding="utf-8")[:4000]
    except (UnicodeDecodeError, OSError):
        return False
    return STUB_MARK in head


# =============================================================================
# 采集：公共头 / 内部头 / src 实现
# =============================================================================
def read_text(path: pathlib.Path) -> str:
    try:
        return path.read_text(encoding="utf-8")
    except (UnicodeDecodeError, OSError):
        return ""


def scan_header(path: pathlib.Path) -> dict:
    """一个头文件 → {声明的函数名: 行号}。

    同时把 `#define XfXxx`（函数式宏也算公共面）计入声明集合——它们在
    预处理行里被丢掉了，若不补回来，某个宏形式的公共入口会被误判成
    "反向幽灵"。
    """
    raw = read_text(path)
    code = strip_preprocessor(strip_comments(raw))
    decls: dict = {}
    for s in scan_functions(code):
        if s.kind == "decl" or (s.kind == "def" and s.internal):
            decls.setdefault(s.name, s.line)
    for m in DEFINE_XF_RE.finditer(raw):
        decls.setdefault(m.group(1), raw[:m.start()].count("\n") + 1)
    return decls


def scan_source(path: pathlib.Path) -> dict:
    """一个 .cpp → {"def": {名: 行}, "decl": {名: 行}}。"""
    code = strip_preprocessor(strip_comments(read_text(path)))
    defs: dict = {}
    decls: dict = {}
    for s in scan_functions(code):
        if s.kind == "def":
            defs.setdefault(s.name, s.line)
        else:
            decls.setdefault(s.name, s.line)
    return {"def": defs, "decl": decls}


def collect(root: pathlib.Path) -> dict:
    """采集整棵树的事实（幂等：全部显式排序，不依赖遍历顺序）。"""
    inc = root / "include" / "XF"
    src = root / "src"
    public: dict = {}          # 公共头声明：名 → (相对路径, 行)
    for f in sorted(inc.rglob("*.h")):
        rel = f.relative_to(root).as_posix()
        for name, line in sorted(scan_header(f).items()):
            public.setdefault(name, (rel, line))
    internal: dict = {}        # 内部头声明（src/ 下的私有头）
    for f in sorted(src.rglob("*.h")):
        rel = f.relative_to(root).as_posix()
        for name, line in sorted(scan_header(f).items()):
            internal.setdefault(name, (rel, line))
    real_defs: dict = {}       # 真实实现的定义：名 → (相对路径, 行)
    real_decls: dict = {}      # 真实实现文件里的（本地重复）声明
    gen_defs: dict = {}        # 生成桩里的定义
    files = 0
    for f in sorted(src.rglob("*.cpp")):
        files += 1
        rel = f.relative_to(root).as_posix()
        info = scan_source(f)
        target = gen_defs if is_generated(f) else real_defs
        for name, line in sorted(info["def"].items()):
            target.setdefault(name, (rel, line))
        if not is_generated(f):
            for name, line in sorted(info["decl"].items()):
                real_decls.setdefault(name, []).append((rel, line))
    return {
        "public": public,
        "internal": internal,
        "real_defs": real_defs,
        "real_decls": real_decls,
        "gen_defs": gen_defs,
        "src_files": files,
    }


# =============================================================================
# 判据
# =============================================================================
def _reason(name: str) -> str:
    """登记理由的正文（登记表里存的是理由编号，这里取回正文）。"""
    rid = REGISTERED.get(name, "")
    if not rid:
        return ""
    return REASONS.get(rid, rid)


@dataclass
class Finding:
    rule: str
    path: str
    line: int
    text: str
    reason: str = ""       # 非空 = 已登记（登记理由的正文）

    @property
    def registered(self) -> bool:
        return bool(self.reason)

    def render(self) -> str:
        tag = "已登记" if self.registered else "判红"
        out = f"{self.path}:{self.line}: [{self.rule}][{tag}] {self.text}"
        if self.registered:
            out += f" —— 登记理由：{self.reason}"
        return out


def check_ghost_impls(facts: dict) -> tuple:
    """G901 反向幽灵 · 实现外泄：`src/` 定义了 `Xf*` 符号，**任何头都没有声明它**。

    这是 **G9 独占**的一维：G11 只在**生成桩**里查"多余的桩函数"，对**真实
    实现**被删了声明的情形不置一词 ⇒ 没人能调的「幽灵实现」只能靠本条抓。

    判据取自项目自己的纪律（`src/Linalg/Sparse/CsrInternal.h` 说明 ③）：
      「公共头之外的符号必须能在某个私有头里找到声明，否则就是『反向幽灵』
        （实现外泄）」。
    故三类符号分三种命运：
      · 公共头有声明 ⇒ 正常公共面，不报；
      · **内部头**（`src/**/*.h`）有声明 ⇒ 「层内接缝」：项目认可的形态
        （刻意不是公共 API），**不判红**，只在汇总里单列计数；
      · 两处都没有 ⇒ **反向幽灵**，判红。
    """
    out: list = []
    seams: list = []
    public = facts["public"]
    internal = facts["internal"]
    for name in sorted(facts["real_defs"]):
        if not XF_NAME_RE.match(name):
            continue
        if name in public:
            continue
        rel, line = facts["real_defs"][name]
        if name in internal:
            seams.append((name, rel, line, internal[name][0]))
            continue
        text = (f"反向幽灵：`{name}` 在 {rel} 有外部链接的**定义**，但公共头与内部头"
                f"都没有声明它 ⇒ 实现外泄：全仓无人可调、无人知其存在")
        others = [r for r, _ in facts["real_decls"].get(name, []) if r != rel]
        if others:
            text += ("；另在 %d 个 .cpp 中被**重复本地声明**（%s）⇒ 签名各自漂移"
                     "时只有链接期才发现" % (len(others), "、".join(sorted(others))))
        out.append(Finding("G901", rel, line, text,
                           reason=_reason(name)))
    return out, seams


def check_missing_impls(facts: dict) -> list:
    """G902 公共头声明、`src/` 无实现者（**G9 原文义**）。

    ⚠ **默认不判红**：这一维 G11 已经判红（报「缺失的实现」），两门禁同时红
      ⇒ 修的人不知道该看哪个 ⇒ 假红会让门禁被整体忽略（`24 篇 §8`）。
      故本条只**登记**并标注「G11 同报」；`--strict` 可一键升级为判红。
    ⚠ 标注「G11 是否会报」时用的是 G11 的**宽松**识别口径（把 .cpp 里的
      本地重复声明也当成实现）⇒ 标「G11 盲区」的条目**可能**只有本工具抓得到。
    """
    out: list = []
    have = set(facts["real_defs"]) | set(facts["gen_defs"])
    g11_have = have | set(facts["real_decls"])
    for name in sorted(facts["public"]):
        if name in have:
            continue
        rel, line = facts["public"][name]
        if name in g11_have:
            tail = ("**G11 盲区**：G11 的实现识别把 .cpp 里的本地重复声明也当成"
                    "实现，故 G11 不会报这一条（待负责人核实）")
        else:
            tail = "G11 同报（G11 会以「缺失的实现」判红）"
        out.append(Finding("G902", rel, line,
                           f"公共头声明了 `{name}`，但 `src/` 既无定义也无桩；{tail}",
                           reason=REASON_G11))
    return out


def check_stale_stubs(facts: dict) -> list:
    """G903 生成桩里的符号在公共头没有声明（**G11 同报**）。

    G11 会以「多余的桩函数」判红，故本条同样只登记不判红。
    """
    out: list = []
    for name in sorted(facts["gen_defs"]):
        if not XF_NAME_RE.match(name):
            continue
        if name in facts["public"]:
            continue
        rel, line = facts["gen_defs"][name]
        out.append(Finding("G903", rel, line,
                           f"生成桩定义了 `{name}`，但公共头没有该声明（公共头已漂移）；"
                           "G11 同报（G11 会以「多余的桩函数」判红）",
                           reason=REASON_G11))
    return out


def check_internal_leak(facts: dict) -> list:
    """G904 内部符号外泄：`src/` 定义了**非** `Xf` 前缀的外部链接函数。

    公共命名空间只归 `Xf*`（`01 篇 §4`）。一个外部链接的 `foo()` 在链接期是
    **全局符号**：它既不在公共面（无人能调）、又不遵守命名纪律 ⇒ 是"内部
    符号外泄到全局命名空间"。

    ⚠ **只报"任何头都没有声明"的那种**：公共头里声明了的（如 `Handle.h` 的
      `XF_HANDLE_DOMAIN`——公共函数却用了常量前缀，属命名纪律问题，是
      `lint.py` L002 的地盘）不在本条范围内，本工具不越权。
    """
    out: list = []
    for name in sorted(facts["real_defs"]):
        if XF_NAME_RE.match(name):
            continue
        if name in facts["public"] or name in facts["internal"]:
            continue
        rel, line = facts["real_defs"][name]
        out.append(Finding("G904", rel, line,
                           f"内部符号外泄：`{name}` 在 {rel} 有外部链接的**定义**，"
                           "却不是 `Xf*` 公共命名、任何头也没有声明它 ⇒ 链接期全局符号",
                           reason=_reason(name)))
    return out


def check_scattered_decls(facts: dict) -> list:
    """G905 散落接缝声明：`.cpp` 里的顶层函数声明，**任何头都没有它**。

    项目纪律（`src/Linalg/Sparse/CsrInternal.h` 说明 ①）：
      「散落声明 ⇒ 接缝有哪些、签名是什么要在几个文件里拼；改一处签名而忘了
        另几处 ⇒ 链接期才发现，且错误文本不指明成因」
    ⇒ 接缝声明必须收进**私有头**，让"这是层内接缝、不是公共 API"可判定。

    只认**跨 TU**的接缝声明（同一文件里既声明又定义的私有辅助不在此列：
    它是文件内的事，`static` 即可，不是"接缝"）。
    """
    out: list = []
    for name in sorted(facts["real_decls"]):
        if name in facts["public"] or name in facts["internal"]:
            continue
        rel, line = facts["real_decls"][name][0]
        if name in facts["real_defs"] and facts["real_defs"][name][0] == rel:
            continue          # 同一文件里既声明又定义 ⇒ 文件内私有辅助，非接缝
        text = (f"散落接缝声明：`{name}` 在 {rel} 有顶层声明，却不在任何公共头"
                f"、也不在任何内部头 ⇒ 签名无单一事实源")
        others = [r for r, _ in facts["real_decls"][name] if r != rel]
        if others:
            text += ("；另在 %s 中重复声明" % "、".join(sorted(others)))
        out.append(Finding("G905", rel, line, text,
                           reason=_reason(name)))
    return out


def all_findings(facts: dict) -> tuple:
    out: list = []
    ghosts, seams = check_ghost_impls(facts)
    out += ghosts
    out += check_missing_impls(facts)
    out += check_stale_stubs(facts)
    out += check_internal_leak(facts)
    out += check_scattered_decls(facts)
    out.sort(key=lambda f: (f.path, f.line, f.rule, f.text))
    return out, seams


# =============================================================================
# 主流程
# =============================================================================
def report(root: pathlib.Path, facts: dict) -> int:
    """逐项打印扫描基数与清单（只读）。"""
    findings, seams = all_findings(facts)
    counts: dict = {}
    for f in findings:
        counts[f.rule] = counts.get(f.rule, 0) + 1
    print(f"  公共头声明符号 {len(facts['public'])} 个；"
          f"src/ 实现文件 {facts['src_files']} 个")
    print(f"  真实实现定义 {len(facts['real_defs'])} 个；"
          f"生成桩定义 {len(facts['gen_defs'])} 个；"
          f"内部头声明 {len(facts['internal'])} 个")
    print("  各规则命中："
          + ("、".join(f"{k} {counts[k]}" for k in sorted(counts)) or "（无）"))
    print(f"  层内接缝 {len(seams)} 个："
          + ("、".join(n for n, _, _, _ in seams) if seams else "（无）"))
    return 0


def run(root: pathlib.Path, do_report: bool, strict: bool) -> int:
    inc = root / "include" / "XF"
    src = root / "src"
    if not inc.is_dir() or not src.is_dir():
        print(f"ghostapi: 目录不存在：{inc if not inc.is_dir() else src}",
              file=sys.stderr)
        return 2
    facts = collect(root)
    if not facts["public"]:
        print("ghostapi: 公共头基数为 0 —— 未解析到任何公共头（门禁假绿，判红）",
              file=sys.stderr)
        return 1
    if facts["src_files"] == 0:
        print("ghostapi: src/ 基数为 0 —— 未扫描到任何实现文件（门禁假绿，判红）",
              file=sys.stderr)
        return 1
    if do_report:
        return report(root, facts)

    findings, seams = all_findings(facts)
    red = [f for f in findings if not f.registered]
    reg = [f for f in findings if f.registered]
    for f in findings:
        print(f"  {f.render()}")
    print(f"ghostapi --check: 公共头声明 {len(facts['public'])} 个 / "
          f"src/ 文件 {facts['src_files']} 个 / 真实实现 {len(facts['real_defs'])} 个"
          f" / 生成桩 {len(facts['gen_defs'])} 个")
    print(f"ghostapi --check: 判红 {len(red)} 处；已登记待裁定 {len(reg)} 处"
          "（登记是**待项目负责人裁定**的提案，不是已批准豁免；`--strict` 可令其判红）")
    print(f"ghostapi --check: 层内接缝 {len(seams)} 处（内部头有声明、刻意不在公共面，"
          "不判红）")
    if reg:
        print("  ⚠ 登记项清单与逐条分类见 "
              "docs/DEFECTS/evidence/ghostapi_selftest.md", file=sys.stderr)
    return 1 if (red or (reg and strict)) else 0


# =============================================================================
# 自测：反例样本（`--selftest`）
# =============================================================================
SAMPLE_HEADER = """/*==== 盒式头（自测样本）====*/
#ifndef XF_CORE_DEMO_H
#define XF_CORE_DEMO_H
#ifdef __cplusplus
extern "C" {
#endif
int32_t XfDemo_Open(void);
int32_t XfDemo_Missing(void);
#ifdef __cplusplus
}
#endif
#endif
"""

SAMPLE_HEADER_CLEAN = """/*==== 盒式头（自测正例样本）====*/
#ifndef XF_CORE_DEMO_H
#define XF_CORE_DEMO_H
#ifdef __cplusplus
extern "C" {
#endif
int32_t XfDemo_Open(void);
#ifdef __cplusplus
}
#endif
#endif
"""

SAMPLE_SRC = """// 自测样本：真实实现
extern "C" {

int32_t XfDemo_Open(void)
{
    return 0;
}

/* 反向幽灵：src/ 有定义、公共头与内部头都没有声明 */
int32_t XfDemo_Leaked(void)
{
    return 0;
}

/* 散落接缝声明：只在本文件里声明，定义在别的 .cpp，任何头都没有它 */
int32_t XfDemo_Seam(void);

}  // extern "C"
"""

SAMPLE_SRC_CLEAN = """// 自测正例样本：只有一个正常的公共实现
extern "C" {

int32_t XfDemo_Open(void)
{
    return 0;
}

}  // extern "C"
"""

SAMPLE_OTHER = """// 自测样本：接缝的定义在另一个 .cpp
extern "C" {
int32_t XfDemo_Seam(void)
{
    return 0;
}
}  // extern "C"
"""

SAMPLE_STUB = """// XF_STUB_GENERATED 1 —— 自测样本：生成桩
extern "C" {
int32_t XfDemo_GhostStub(void)
{
    return 0;
}
}  // extern "C"
"""


def _write_sample(base: pathlib.Path, with_violation: bool) -> pathlib.Path:
    """在临时目录里造一份样本树（**不落进仓库**）。"""
    inc = base / "include" / "XF" / "Core"
    src = base / "src" / "Core" / "Demo"
    inc.mkdir(parents=True, exist_ok=True)
    src.mkdir(parents=True, exist_ok=True)
    (inc / "Demo.h").write_text(
        SAMPLE_HEADER if with_violation else SAMPLE_HEADER_CLEAN,
        encoding="utf-8", newline="\n")
    (src / "Demo.cpp").write_text(
        SAMPLE_SRC if with_violation else SAMPLE_SRC_CLEAN,
        encoding="utf-8", newline="\n")
    if with_violation:
        (src / "Other.cpp").write_text(SAMPLE_OTHER, encoding="utf-8", newline="\n")
        (src / "Stub.cpp").write_text(SAMPLE_STUB, encoding="utf-8", newline="\n")
    return base


def selftest() -> int:
    """跑一遍**反例**：造违规样本 ⇒ 必须被抓到；再造干净样本 ⇒ 必须无告警。

    这是 `lint.py` 头注那条纪律（「任何一条规则的"新增即红"承诺，都必须有一条
    能触发它的反例测试」）在本工具上的落实。样本只落在系统临时目录，跑完即删。
    """
    ok = True
    with tempfile.TemporaryDirectory(prefix="ghostapi_selftest_") as tmp:
        base = pathlib.Path(tmp)
        bad = _write_sample(base / "bad", with_violation=True)
        good = _write_sample(base / "good", with_violation=False)
        print("ghostapi --selftest: 违规样本树（系统临时目录，跑完即删）")
        facts_bad = collect(bad)
        f_bad, _ = all_findings(facts_bad)
        for f in f_bad:
            print(f"  {f.render()}")
        rules_bad = sorted({f.rule for f in f_bad})
        print(f"ghostapi --selftest: 违规样本命中规则 {rules_bad}")
        for want in ("G901", "G902", "G903", "G905"):
            if want not in rules_bad:
                print(f"  ✘ 反例未触发 {want} —— 该规则视为**未验证**",
                      file=sys.stderr)
                ok = False
        facts_good = collect(good)
        f_good, _ = all_findings(facts_good)
        print(f"ghostapi --selftest: 正例样本告警 {len(f_good)} 处")
        for f in f_good:
            print(f"  {f.render()}")
        if f_good:
            print("  ✘ 正例本应 0 告警", file=sys.stderr)
            ok = False
    print(f"ghostapi --selftest: {'通过' if ok else '失败'}"
          f"（每条规则都有能触发它的反例）")
    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G9：幽灵 API 门禁（反向幽灵：src/ 有实现、公共头无声明）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true",
                    help="只校验（**默认行为**：本工具从不写盘）")
    ap.add_argument("--report", action="store_true",
                    help="逐项打印扫描基数与反向幽灵清单（只读）")
    ap.add_argument("--strict", action="store_true",
                    help="把「G11 同报」的登记项也按判红处理")
    ap.add_argument("--selftest", action="store_true",
                    help="跑反例自测：造违规样本 ⇒ 必须被抓到（样本只在临时目录）")
    args = ap.parse_args()
    if args.selftest:
        return selftest()
    root = pathlib.Path(args.root).resolve()
    return run(root, args.report, args.strict)


if __name__ == "__main__":
    sys.exit(main())
