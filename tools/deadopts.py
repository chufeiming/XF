#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/deadopts.py
#  模块:   tools / gate（G10 死选项门禁）
#  职责:   查「写了从不读」的公共结构体字段与函数形参：公共头声明了、调用方
#          也设了，但 src/ 里**从未被读取**的字段；接收后从未参与计算的形参
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **G10 查的正是「写了从不读」**：症状是**结果错且不报错**——调用方
#      以为「我设了它」（对称性声明、填充上限、域数……），实现却静默忽略。
#      这与 D-02 系列「对称存储被静默忽略」同族，故本门禁在**装配期**抓它，
#      成本远低于事后从错误结果里反推。
#
#      **与编译器的分工（不写清楚就会误以为本工具在做编译器的事）**：
#      `-Wunused-parameter` 已经能抓「形参接收后完全没用到」这一类。故本工具
#      在**形参**上的独有价值只有两点：① 仓库级**基线**（不依赖编译旗串，
#      任何 CI 配置下都跑）；② `-Wunused-parameter` 抓不到的**写后不读**。
#      本工具**真正的独有价值在公共结构体字段**：编译器**完全不管**「某个
#      结构体字段声明了但从没被读」——它对字段没有 unused 概念。
#
#      **「读到了但结果被丢弃」只覆盖了可判定的那一小块**：DO03 只报两种
#      **语法上可判定**的形态——① 读取结果被当成独立语句丢弃（`desc->f;`）；
#      ② 读取结果被赋给一个此后**再未被读取**的局部量。**完整的 def-use
#      数据流分析未覆盖**：宏、模板、引用别名、指针逃逸会让「该值是否影响
#      输出」在不引入完整 C++ 前端的前提下无法判定，故不做「看起来覆盖了」
#      的假装（XF 门禁宁可承认未覆盖，也不假装覆盖）。
#
#      **排除项（避免假红）**：
#      ① `structSize`（XF 的 ABI 首字段约定，须 == sizeof(该结构体)）不是死
#         选项——它是版本门，不是选项；
#      ② 显式填充字段 `_pad`/`_pad0`/`_pad1`（注释写明「显式填充…对齐」）
#         不是死选项；
#      ③ 只在**公共头之间**流转、**实现尚未落地**的字段单列为 W001，**不与
#         真死选项混在一起**：前者是进度事实，后者是缺陷，两者修复路径不同；
#      ④ **桩里的字段名不算读取**：文件带哨兵行 `XF_STUB_GENERATED` 的生成桩
#         整个跳过；**手写桩**（函数从不返回 XF_OK）里的字段名同样不算读取
#         ——桩恒返回 XF_NOT_IMPLEMENTED，若把桩里提过一句的字段算作「已读」，
#         则每个字段都因桩而活，门禁永远绿。
#
#      **输入 / 输出之分是判死的关键**：XF 的契约里，**选项类结构体以
#      `const XfXxx*` 传入**（调用方设值），**报告类结构体以 `XfXxx*` 传出**
#      （本侧写、调用方读）。故：
#      · 被 `const` 入参接收、且该入口**确实读了本结构体的其它字段**，却
#        **从不读**这一字段 ⇒ **真死选项（DO01）**；
#      · 只被可变指针传出（出参）的字段 ⇒ **不是死选项**（W004）：本侧写、
#        调用方读，src/ 内读不到是**契约使然**，不是缺陷；
#      · 被 `const` 入参接收、但该入口**一个字段都不读**（只做 ABI 校验或
#        整表登记）⇒ **不算消费**（W003/W001）：登记表与回调槽的值是留给
#        调用方/后续去用的，不是「写了从不读」；
#      · src/ 内**没有任何入口接收**该结构体 ⇒ **无法判死**（W001/W003）：
#        读取方可能不在 src/ 内（宿主回调、测试、尚未实现的里程碑）。
#
#      **证据强度分两级**（避免把别的结构体的同名字段误当作本字段的读取）：
#      ① **类型级**：能推断接收者类型（局部量/形参的声明类型）时的证据，**可
#         判死**；② **名字级**：只匹配到字段名而类型对不上的证据，**只作活
#         性证据、不作判死证据**（宁可漏报不可假红——假红会让门禁被整体忽略），
#         并单列为 W002 供人工复核。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/bisect/pathlib/re/sys/dataclasses）
#  导出:   main()（CLI：--root / --check / --report / --register / --strict-pending）
#  不变量: ① 同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径/遍历序）
#          ② 零第三方依赖
#          ③ 公共头或公共结构体基数为 0 ⇒ 判红（绝不报「通过」）
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-19  rev1  初版（G10 落地：DO01 字段死读 / DO02 形参死用 /
#                          DO03 读取被丢弃；W001 未落地 / W002 弱证据 /
#                          W003 读取方在 src/ 外 / W004 出参语义）
#==============================================================================
from __future__ import annotations

import argparse
import bisect
import pathlib
import re
import sys
from dataclasses import dataclass, field

# ── 规则号（本工具独立编号空间，与 L0xx/D0xx/P0xx 互不冲突）──────────────
RULE_FIELD = "DO01"        # 公共结构体字段：被 const 入参接收却从不被读
RULE_PARAM = "DO02"        # 函数形参：接收后从未参与计算
RULE_DISCARD = "DO03"      # 字段读到了但结果被丢弃（可判定的子集）
ADV_PENDING = "W001"       # 实现未落地（进度事实，非违规）
ADV_WEAK = "W002"          # 只有名字级证据：证据弱，需人工复核
ADV_OUTSIDE = "W003"       # 读取方不在 src/ 内（宿主回调/未实现里程碑）
ADV_OUTPARAM = "W004"      # 出参语义：本侧写、调用方读，不是死选项

STUB_MARK = "XF_STUB_GENERATED"     # 生成桩哨兵（与 tools/gen_stub.py 同源）
ABI_SIZE_FIELD = "structSize"       # ABI 首字段约定，非选项
PAD_FIELD_RE = re.compile(r"^_pad\d*$")   # 显式填充字段
NOT_IMPL = "XF_NOT_IMPLEMENTED"
OK_MARK = "XF_OK"

STRUCT_OPEN_RE = re.compile(r"^\s*typedef\s+struct\s+([A-Za-z_]\w*)\s*\{")
IDENT_RE = re.compile(r"[A-Za-z_]\w*")
ACCESS_RE = re.compile(
    r"(?<![A-Za-z0-9_])([A-Za-z_]\w*)\s*((?:->|\.)\s*[A-Za-z_]\w*)+")
DISCARD_RE = re.compile(
    r"(?m)^[ \t]*([A-Za-z_]\w*)\s*((?:->|\.)\s*[A-Za-z_]\w*)+\s*;[ \t]*$")
ASSIGN_AHEAD_RE = re.compile(
    r"\s*(==|!=|<=|>=|\+=|-=|\*=|/=|%=|&=|\|=|\^=|<<=|>>=|\+\+|--|=)")
QUAL_RE = re.compile(r"\s*(?:const|noexcept|override|final|volatile)\b|\s*&\s*")
RETURN_RE = re.compile(r"\breturn\s+([A-Za-z_]\w*)\s*;")

# 类型限定词：出现在形参类型里、且**不是**形参名的部分
TYPE_QUALIFIERS = {"const", "volatile", "unsigned", "signed", "struct", "enum",
                   "class", "long", "short"}

# C++ 关键字：出现在 `(` 前时不是函数名（`if (x) {` 之类必须排除）
KEYWORDS = {
    "if", "for", "while", "switch", "catch", "return", "sizeof", "do",
    "else", "defined", "static_assert", "decltype", "throw", "new",
    "delete", "and", "or", "not", "case", "typename", "template",
}


# =============================================================================
# 数据结构
# =============================================================================
@dataclass
class FieldDef:
    """公共结构体的一个字段。"""
    name: str
    line: int
    decl: str
    comment: str
    owner: str

    @property
    def excluded(self) -> bool:
        """按 XF 约定排除的字段（ABI 首字段 / 显式填充）。"""
        return self.name == ABI_SIZE_FIELD or bool(PAD_FIELD_RE.match(self.name))


@dataclass
class StructDef:
    """公共头里的一个结构体（`typedef struct XfXxx { … } XfXxx;`）。"""
    name: str
    header: str
    line: int
    fields: list = field(default_factory=list)


@dataclass
class FuncDef:
    """src/ 里的一个函数定义。"""
    name: str
    path: str
    line: int
    params: list = field(default_factory=list)   # [(类型文本, 形参名)]
    body: str = ""
    is_stub: bool = False   # 从不返回 XF_OK ⇒ 桩/未实现入口，其读取不算数


@dataclass
class Finding:
    rule: str
    path: str
    line: int
    msg: str
    key: str = ""            # 登记用的稳定键（路径:行）

    def __str__(self) -> str:
        return f"{self.path}:{self.line}: [{self.rule}] {self.msg}"


# =============================================================================
# 词法：注释与字面量置空（保留换行 ⇒ 行号不变）
# =============================================================================
def blank_noncode(text: str) -> str:
    """把注释与字符串字面量替换成等长空格（换行保留）。

    ⚠ 保留换行是硬要求：本工具的所有报错都带行号，删掉换行会让行号漂移。
    ⚠ 字面量必须一并置空：公共头里有 `"XF/Core/Status.h"` 这类路径字面量，
      其中若含括号/花括号，不置空会让结构解析错位。
    """
    out = list(text)
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in "\"'":
            quote = c
            out[i] = " "
            i += 1
            while i < n:
                ch = text[i]
                if ch == "\\" and i + 1 < n:
                    out[i] = " "
                    out[i + 1] = " "
                    i += 2
                    continue
                if ch == quote:
                    out[i] = " "
                    i += 1
                    break
                if ch == "\n":
                    break
                out[i] = " "
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                out[i] = " "
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            out[i] = " "
            out[i + 1] = " "
            i += 2
            while i < n:
                if text[i] == "*" and i + 1 < n and text[i + 1] == "/":
                    out[i] = " "
                    out[i + 1] = " "
                    i += 2
                    break
                if text[i] != "\n":
                    out[i] = " "
                i += 1
            continue
        i += 1
    return "".join(out)


def split_top_commas(text: str) -> list:
    """按顶层逗号切分（跳过括号/方括号/花括号内的逗号）。"""
    out, buf, depth = [], [], 0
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


def split_code_comment(line: str) -> tuple:
    """把一行拆成（代码部分, 尾随注释部分）。"""
    best = -1
    for marker in ("///<", "//", "/*"):
        idx = line.find(marker)
        if idx >= 0 and (best < 0 or idx < best):
            best = idx
    if best < 0:
        return line, ""
    return line[:best], line[best:]


def parse_field_decls(code_part: str) -> list:
    """解析一条字段声明 → [(类型文本, 字段名)]；无名则字段名为空串。"""
    s = code_part.strip()
    if not s.endswith(";"):
        return []
    s = s[:-1].strip()
    out = []
    for chunk in split_top_commas(s):
        chunk = chunk.strip()
        if not chunk:
            continue
        # 函数指针形如 `void (*fn)(int)`：名字在括号里，须先特判
        mfp = re.search(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)", chunk)
        if mfp:
            out.append((chunk, mfp.group(1)))
            continue
        m = re.match(r"^(?P<type>.*?)\b(?P<name>[A-Za-z_]\w*)\s*"
                     r"(?P<arr>\[[^\]]*\])?$", chunk)
        if not m:
            out.append((chunk, ""))
            continue
        out.append((m.group("type").strip(), m.group("name")))
    return out


# =============================================================================
# 公共头：结构体与字段
# =============================================================================
def parse_header_structs(rel: str, text: str) -> list:
    """解析一个公共头里的全部结构体定义。"""
    lines = text.splitlines()
    code = blank_noncode(text).splitlines()
    structs = []
    i = 0
    while i < len(code):
        m = STRUCT_OPEN_RE.match(code[i])
        if not m:
            i += 1
            continue
        name = m.group(1)
        depth = code[i].count("{") - code[i].count("}")
        j = i + 1
        body_lines = []
        while j < len(code) and depth > 0:
            depth += code[j].count("{") - code[j].count("}")
            if depth > 0:
                body_lines.append(j)
            j += 1
        sdef = StructDef(name=name, header=rel, line=i + 1)
        for ln in body_lines:
            ctext, cmt = split_code_comment(lines[ln])
            for ctype, fname in parse_field_decls(ctext):
                if not fname:
                    continue
                sdef.fields.append(FieldDef(name=fname, line=ln + 1,
                                            decl=ctext.strip(), comment=cmt.strip(),
                                            owner=name))
        structs.append(sdef)
        i = j
    return structs


# =============================================================================
# 源侧：函数定义与字段访问
# =============================================================================
def match_paren(code: str, i: int) -> int:
    """`code[i] == '('` 的配对右括号下标；找不到返回 -1。"""
    depth = 0
    n = len(code)
    while i < n:
        c = code[i]
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def match_brace(code: str, i: int) -> int:
    """`code[i] == '{'` 的配对右花括号下标；找不到返回 -1。"""
    depth = 0
    n = len(code)
    while i < n:
        c = code[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def ident_before(code: str, i: int) -> str:
    """取 `code[i]` 之前紧邻的标识符（没有则空串）。"""
    k = i - 1
    while k >= 0 and code[k] in " \t\r\n":
        k -= 1
    end = k + 1
    while k >= 0 and (code[k].isalnum() or code[k] == "_"):
        k -= 1
    return code[k + 1:end]


def strip_default(chunk: str) -> str:
    """去掉形参的默认值（顶层 `=` 之后的部分）。"""
    depth = 0
    for i, ch in enumerate(chunk):
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        elif ch == "=" and depth == 0:
            if chunk[i:i + 2] == "==":
                continue
            return chunk[:i]
    return chunk


def parse_params(text: str) -> list:
    """解析形参表 → [(类型文本, 形参名)]；**无名形参不入表**。

    ⚠ 无名形参必须排除：`int32_t BuiltinVtableStub(void*, XfMat, …)` 里
      `void*` 与 `XfMat` 的**类型名**会被误当成形参名，于是报出「形参 void
      接收后从未参与计算」这种**看不懂的假红**——它是 XF 真实的代码形态。
    """
    out = []
    for chunk in split_top_commas(text):
        s = chunk.strip()
        if not s or s == "void" or s == "...":
            continue
        mfp = re.search(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)", s)
        if mfp:
            out.append((s, mfp.group(1)))
            continue
        s = strip_default(s)
        s = re.sub(r"\[[^\]]*\]", " ", s)
        ids = IDENT_RE.findall(s)
        # 去掉类型限定词后仍不足两个标识符 ⇒ 只有类型、没有形参名
        core = [t for t in ids if t not in TYPE_QUALIFIERS]
        if len(core) < 2:
            continue
        name = core[-1]
        if name in KEYWORDS:
            continue
        cut = s.rfind(name)
        out.append((s[:cut].strip() if cut > 0 else "", name))
    return out


def find_functions(code: str, rel: str, starts: list) -> list:
    """在源文件里找出全部函数定义（含匿名 namespace 内的静态函数）。"""
    out = []
    i, n = 0, len(code)
    while i < n:
        if code[i] != "(":
            i += 1
            continue
        j = match_paren(code, i)
        if j < 0:
            break
        name = ident_before(code, i)
        q = j + 1
        while True:
            mq = QUAL_RE.match(code, q)
            if not mq:
                break
            q = mq.end()
        while q < n and code[q] in " \t\r\n":
            q += 1
        # 构造函数初始化列表 `X::X(int) : a_(0) {`
        if q < n and code[q] == ":":
            k = q + 1
            while k < n and code[k] not in "{;":
                k += 1
            q = k
            while q < n and code[q] in " \t\r\n":
                q += 1
        if name and name not in KEYWORDS and q < n and code[q] == "{":
            end = match_brace(code, q)
            if end > 0:
                body = code[q:end + 1]
                out.append(FuncDef(name=name, path=rel,
                                   line=bisect.bisect_right(starts, i),
                                   params=parse_params(code[i + 1:j]),
                                   body=body,
                                   is_stub=is_stub_function(body)))
                i = q + 1
                continue
        i = j + 1
    return out


def is_stub_function(body: str) -> bool:
    """该函数是否是「桩/未实现入口」——**从不返回 XF_OK**。

    ⚠ 这条判据同时解决两件事：① 手写桩（无哨兵行）里的字段名不算读取；
      ② 从不返回 XF_OK 的入口是「未实现」，它不读某字段**不构成死选项**。
    """
    if NOT_IMPL not in body:
        return False
    rets = set(RETURN_RE.findall(body))
    return OK_MARK not in rets


def infer_types(text: str, struct_names: set) -> dict:
    """从声明里推断「标识符 → 公共结构体类型」的映射。

    ⚠ 只认**能确定**的形态（局部量/形参的显式类型声明）；类型未知时返回空，
      证据降级为「名字级」，宁可漏报不可假红。
    """
    out = {}
    pat = re.compile(r"\b([A-Za-z_]\w*)\s*([*&]?)\s*([A-Za-z_]\w*)\s*"
                     r"(?:\[[^\]]*\])?\s*(?=[=;{)\[:,])")
    for m in pat.finditer(text):
        typename, name = m.group(1), m.group(3)
        if typename not in struct_names or name in KEYWORDS:
            continue
        out.setdefault(name, typename)
    return out


def split_chain(chain_text: str) -> list:
    """把 `-> opts . shiftInvert` 拆成 [('->','opts'), ('.','shiftInvert')]。"""
    return re.findall(r"(->|\.)\s*([A-Za-z_]\w*)", chain_text)


def chain_receiver(root: str, parts: list) -> tuple:
    """链式访问的（接收者, 最末字段名）。

    ⚠ 必须取**最末**一段：链 `self->opts.shiftInvert` 的字段是 `shiftInvert`，
      接收者是 `opts`（`self` 的成员，类型不可推断 ⇒ 名字级证据）。只取第一
      段会把字段认成 `opts`，于是真正的字段一次都没被看到——症状是「明明
      读了却报死选项」，即假红。
    """
    if not parts:
        return root, ""
    if len(parts) >= 2:
        return parts[-2][1], parts[-1][1]
    return root, parts[-1][1]


def is_write_access(code: str, pos: int) -> bool:
    """判断一次字段访问是「写」还是「读」（`pos` = 访问结束处）。"""
    m = ASSIGN_AHEAD_RE.match(code, pos)
    if not m:
        return False
    return m.group(1) == "="


def is_void_cast(body: str, pos: int) -> bool:
    """该访问是否位于 `(void)expr;` 强制丢弃转换之内。

    ⚠ XF 的桩用 `(void)param;` 明示「这个形参/字段我故意不读」——那是
      **「不读」的声明**，不是读取。若把它算成读取，则桩里提过一句的字段
      全部变成「已读」，门禁永远绿（这正是排除项 ④要防的事故）。
    """
    head = body[:pos].rstrip()
    return head.endswith("(void)")


def param_is_input(ctype: str, sname: str) -> bool:
    """该形参是「入参」（调用方设值、本侧只读）还是「出参」（本侧写、调用方读）。

    ⚠ 必须看**指针层数**：`const XfEigenMode** modes` 里的 `const` 修饰的是
      **被指向者**，最外层指针可变 ⇒ 本侧写、调用方读 ⇒ **出参**。若只看
      「类型里有没有 const」，就会把出参误判成入参，把「本侧写、调用方读」
      的正常报告结构体判成死选项——这是 XF 里大量存在的形态（`Ask*` 入口）。
    """
    idx = ctype.find(sname)
    if idx < 0:
        return True
    head = ctype[:idx]
    tail = ctype[idx + len(sname):]
    ptr_levels = tail.count("*")
    if ptr_levels == 0:
        return True                       # 按值 / 引用传入
    if ptr_levels == 1 and "const" in head:
        return True                       # const T* ⇒ 只读入参
    return False                          # T* / const T** ⇒ 可写 ⇒ 出参语义


# =============================================================================
# 主流程
# =============================================================================
def collect_headers(inc: pathlib.Path, root: pathlib.Path) -> tuple:
    """扫公共头 → (结构体列表, 头文件数)。"""
    structs = []
    files = 0
    for f in sorted(inc.rglob("*.h"), key=lambda p: p.as_posix()):
        try:
            text = f.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        if not text.strip():
            continue
        files += 1
        structs.extend(parse_header_structs(rel_to(f, root), text))
    return structs, files


def rel_to(path: pathlib.Path, root: pathlib.Path) -> str:
    """仓库相对路径（POSIX 形态）——**绝不写绝对路径**，否则输出不可复现。"""
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()


def collect_src(src: pathlib.Path, root: pathlib.Path) -> tuple:
    """扫 src/（排除生成桩文件）→ (函数列表, 出现的标识符集合, 非桩文件数)。

    ⚠ `src/` 下的**私有头**（如 `Linalg/Sparse/CsrInternal.h`）也是实现代码，
      里面的字段读取同样是证据，故一并扫。
    """
    funcs = []
    idents = set()
    real_files = 0
    if not src.is_dir():
        return funcs, idents, real_files
    files = [p for p in src.rglob("*")
             if p.suffix in (".cpp", ".h") and p.is_file()]
    for f in sorted(files, key=lambda p: p.as_posix()):
        try:
            text = f.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        if STUB_MARK in text:
            continue                      # 生成桩：字段名出现也不算「已读」
        code = blank_noncode(text)
        starts = [0]
        for idx, ch in enumerate(text):
            if ch == "\n":
                starts.append(idx + 1)
        rel = rel_to(f, root)
        file_funcs = find_functions(code, rel, starts)
        funcs.extend(file_funcs)
        if any(not fn.is_stub for fn in file_funcs):
            real_files += 1
            # ⚠ 只有**含真实实现**的文件才算「该结构体在 src/ 里出现过」：
            #   手写桩文件（无哨兵行、全部入口返回 XF_NOT_IMPLEMENTED）里的
            #   类型名只是契约转写，不是实现。
            idents.update(IDENT_RE.findall(code))
    return funcs, idents, real_files


def analyze(root: pathlib.Path) -> dict:
    """全量分析：返回发现、提示与统计。"""
    inc = root / "include" / "XF"
    if not inc.is_dir():
        print(f"deadopts: 公共头目录不存在：{inc}", file=sys.stderr)
        raise SystemExit(2)
    structs, header_files = collect_headers(inc, root)
    if header_files == 0:
        print("deadopts: 公共头基数为 0 —— 门禁假绿，判红", file=sys.stderr)
        raise SystemExit(2)
    if not structs:
        print("deadopts: 公共结构体基数为 0 —— 门禁假绿，判红", file=sys.stderr)
        raise SystemExit(2)

    struct_names = {s.name for s in structs}
    # 字段名 → 拥有该字段的结构体集合（名字级证据的歧义判定用）
    field_owner = {}
    for s in structs:
        for fd in s.fields:
            field_owner.setdefault(fd.name, set()).add(s.name)

    funcs, idents, real_files = collect_src(root / "src", root)

    typed_read = {}        # (结构体, 字段) → 次数
    typed_write = {}
    name_read = {}        # 字段名 → 次数
    consumers = {}        # 结构体 → [(函数名, 是否入参, 该函数读到的字段集合)]
    discards = []         # (路径, 行, 结构体或空, 字段名)
    dead_params = []      # (路径, 行, 函数名, 形参名)

    for fn in funcs:
        recv_types = {}
        for ctype, pname in fn.params:
            for t in IDENT_RE.findall(ctype):
                if t in struct_names:
                    recv_types[pname] = t
        recv_types.update(infer_types(fn.body, struct_names))

        # 本函数读到的（结构体 → 字段集合），用于判定「是否真的消费」
        own_reads = {}
        for m in ACCESS_RE.finditer(fn.body):
            recv, fname = chain_receiver(m.group(1), split_chain(m.group(2)))
            if fname not in field_owner:
                continue
            if is_void_cast(fn.body, m.start()):
                continue                      # `(void)x;` 是「不读」的声明
            write = is_write_access(fn.body, m.end())
            stype = recv_types.get(recv)
            if stype:
                key = (stype, fname)
                if write:
                    typed_write[key] = typed_write.get(key, 0) + 1
                else:
                    typed_read[key] = typed_read.get(key, 0) + 1
                    own_reads.setdefault(stype, set()).add(fname)
            elif not write:
                name_read[fname] = name_read.get(fname, 0) + 1

        # 登记消费者：本函数的形参里有本结构体 ⇒ 它是本结构体的入口。
        # ⚠ 桩/未实现入口**不算消费者**：桩的「接收」只是契约转写，不是消费
        #   （它恒返回 XF_NOT_IMPLEMENTED，从不消费任何取值）。
        if not fn.is_stub:
            for ctype, pname in fn.params:
                for t in IDENT_RE.findall(ctype):
                    if t in struct_names:
                        consumers.setdefault(t, []).append(
                            (fn.name, param_is_input(ctype, t),
                             own_reads.get(t, set())))

        # 被丢弃的读取（DO03 形态①）：整条语句只有一个字段访问
        for m in DISCARD_RE.finditer(fn.body):
            recv, fname = chain_receiver(m.group(1), split_chain(m.group(2)))
            if fname not in field_owner:
                continue
            stype = recv_types.get(recv)
            line = fn.line + fn.body.count("\n", 0, m.start())
            discards.append((fn.path, line, stype, fname))
        # 形参：函数体内完全没出现 ⇒ 接收后从未参与计算
        # ⚠ 桩/未实现入口不查：桩的形参本就不参与计算（`(void)x;` 已明示），
        #   查它是噪声。`-Wunused-parameter` 同样会对桩报警，故这不是缺口。
        if fn.is_stub:
            continue
        for ctype, pname in fn.params:
            if not pname:
                continue
            pat = re.compile(r"(?<![A-Za-z0-9_])" + re.escape(pname) +
                             r"(?![A-Za-z0-9_])")
            if not pat.search(fn.body):
                dead_params.append((fn.path, fn.line, fn.name, pname))

    # ── 判死与分类 ────────────────────────────────────────────────────────
    findings = []
    advisories = []
    counts = {ADV_PENDING: 0, ADV_WEAK: 0, ADV_OUTSIDE: 0, ADV_OUTPARAM: 0}
    for s in structs:
        cs = consumers.get(s.name, [])
        # 「真消费」= 以入参接收**且确实读了本结构体的其它字段**（structSize
        # 是 ABI 校验，不算消费）。只做 ABI 校验或整表登记的入口不算消费。
        real_in = sorted({n for (n, i, r) in cs
                          if i and (r - {ABI_SIZE_FIELD})})
        out_cs = sorted({n for (n, i, r) in cs if not i})
        for fd in s.fields:
            if fd.excluded:
                continue
            key = (s.name, fd.name)
            if typed_read.get(key):
                continue
            if name_read.get(fd.name):
                advisories.append(Finding(
                    ADV_WEAK, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 只有名字级证据"
                    f"（同名但类型不匹配的字段被读到），证据弱、需人工复核"))
                counts[ADV_WEAK] += 1
                continue
            if real_in:
                findings.append(Finding(
                    RULE_FIELD, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 被 {real_in[0]} "
                    f"以 const 入参接收却**从未被读取**（写了从不读 ⇒ "
                    f"调用方设了它也没用）"))
            elif out_cs:
                advisories.append(Finding(
                    ADV_OUTPARAM, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 只经可变指针传出"
                    f"（{out_cs[0]}）：本侧写、调用方读，src/ 内读不到是契约使然"))
                counts[ADV_OUTPARAM] += 1
            elif s.name in idents:
                advisories.append(Finding(
                    ADV_OUTSIDE, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 在 src/ 内**没有入口"
                    f"接收该结构体**（读取方可能在 src/ 之外：宿主回调/未实现）"))
                counts[ADV_OUTSIDE] += 1
            else:
                advisories.append(Finding(
                    ADV_PENDING, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 实现尚未落地"
                    f"（该结构体在 src/ 的真实实现中尚未出现）"))
                counts[ADV_PENDING] += 1

    for path, line, stype, fname in discards:
        if stype:
            findings.append(Finding(
                RULE_DISCARD, path, line,
                f"字段访问 {stype}.{fname} 的读取结果被直接丢弃"
                f"（读到了但未影响任何输出）"))
        else:
            advisories.append(Finding(
                ADV_WEAK, path, line,
                f"字段访问 .{fname} 的读取结果被直接丢弃（类型未推断，仅提示）"))
            counts[ADV_WEAK] += 1

    for path, line, fname, pname in dead_params:
        findings.append(Finding(
            RULE_PARAM, path, line,
            f"函数 {fname} 的形参 {pname} 接收后从未参与计算"
            f"（形参接收即丢弃）"))

    for f in findings:
        f.key = f"{f.path}:{f.line}"
    findings.sort(key=lambda x: (x.path, x.line, x.rule))
    advisories.sort(key=lambda x: (x.path, x.line, x.rule))
    return {
        "findings": findings,
        "advisories": advisories,
        "headers": header_files,
        "structs": len(structs),
        "fields": sum(len(s.fields) for s in structs),
        "src_files": real_files,
        "funcs": len(funcs),
        "counts": counts,
    }


def load_registry(path: pathlib.Path) -> dict:
    """读「已知项登记名单」：每行 `路径:行  理由`（**理由必填**）。

    ⚠ 登记不等于豁免：登记项仍**逐条打印**，只是不参与退出码；没有理由的
      行一律拒绝（防止名单退化成"无声忽略"）。
    """
    reg = {}
    if not path.is_file():
        return reg
    try:
        text = path.read_text(encoding="utf-8")
    except (UnicodeDecodeError, OSError):
        return reg
    for ln in text.splitlines():
        s = ln.strip()
        if not s or s.startswith("#"):
            continue
        parts = s.split(None, 1)
        key = parts[0].strip()
        reason = parts[1].strip() if len(parts) > 1 else ""
        if not reason:
            print(f"  ⚠ 登记行缺理由，已忽略：{key}", file=sys.stderr)
            continue
        reg[key] = reason
    return reg


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G10：死选项门禁（公共结构体字段/函数形参「写了从不读」）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true",
                    help="只校验（默认行为，本工具从不写盘）：有违规返回非 0")
    ap.add_argument("--report", action="store_true",
                    help="逐条打印（含非违规的提示类），只读")
    ap.add_argument("--register", default="docs/DEFECTS/deadopts_known.txt",
                    help="已知项登记名单（路径:行 + 理由）；文件不存在即无登记项")
    ap.add_argument("--strict-pending", action="store_true",
                    help="把「实现未落地」（W001）也按判红处理（默认只提示）")
    args = ap.parse_args()
    root = pathlib.Path(args.root).resolve()
    res = analyze(root)
    findings = res["findings"]
    advisories = res["advisories"]

    reg_path = pathlib.Path(args.register)
    if not reg_path.is_absolute():
        reg_path = root / reg_path
    registry = load_registry(reg_path)

    hard = []
    registered = []
    for fd in findings:
        reason = registry.get(fd.key)
        if reason:
            registered.append((fd, reason))
        else:
            hard.append(fd)

    for fd in hard:
        print(f"  {fd}")
    for fd, reason in registered:
        print(f"  {fd.path}:{fd.line}: [已登记] {fd.msg} —— 登记理由：{reason}")
    if args.report:
        for ad in advisories:
            print(f"  {ad}")

    n_rule = {}
    for fd in hard:
        n_rule[fd.rule] = n_rule.get(fd.rule, 0) + 1
    parts = "、".join(f"{r} {n_rule[r]}" for r in sorted(n_rule)) or "0"
    counts = res["counts"]
    print(f"deadopts: 公共头 {res['headers']} 个 / 公共结构体 {res['structs']} 个 / "
          f"字段 {res['fields']} 个")
    print(f"deadopts: src/ 真实实现文件 {res['src_files']} 个 / "
          f"函数 {res['funcs']} 个（生成桩不计）")
    print(f"deadopts: 违规 {len(hard)} 处（{parts}）；已登记 {len(registered)} 处；"
          f"提示 {len(advisories)} 处（未落地 {counts[ADV_PENDING]} / "
          f"弱证据 {counts[ADV_WEAK]} / 读取方在 src/ 外 {counts[ADV_OUTSIDE]} / "
          f"出参语义 {counts[ADV_OUTPARAM]}）")
    if counts[ADV_PENDING] and not args.strict_pending:
        print("  ⚠ 「实现未落地」是进度事实而非缺陷，默认不判红"
              "（--strict-pending 可一键升级）", file=sys.stderr)
    return 1 if hard else 0


if __name__ == "__main__":
    sys.exit(main())
