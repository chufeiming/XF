#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/abi_ptr.py
#  模块:   tools / gate（G5-ptr 指针字段门禁）
#  职责:   公共结构体**指针字段**槽位（存在性 · 序号 · 指针类别）的快照与漂移比对
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个工具（盲点的精确机理）**：`tools/abi.py`（G5）的
#      `FIELD_RE` 类型候选表里**没有 `void`** ⇒ **非 const 的 `void*` 字段整行
#      不匹配** ⇒ 不进主快照 ⇒ 该字段的**增 / 删 / 改名 / 重排**全不被 G5 捕获
#      （⚠ `const void*` 反而命中候选 `const \w+\*?` ⇒ **是被捕获的** ⇒ 盲区
#      只覆盖**非 const** `void*`）。实测：全仓 16 个 `void` 指针字段里 **12 个在
#      盲区**，另有 **10 个**同机理失明的非 const 指针字段 ⇒ **失明总数 22**。
#      事实基座（15 组变异对照与失明清单）：`docs/DEFECTS/evidence/
#      abi_voidptr_impact.md`。
#
#      **裁定**（`docs/DEFECTS/D-10-dense-rulings.md` 裁定 70 · 路线 C）：
#      **不动 `FIELD_RE`**（主快照 2541 条零重基线；0.1.0 基线与其「名字级契约」
#      语义完整保留、历史可比）⇒ **另立本门禁**。本门禁是**有牙齿的独立门禁**，
#      不是「不管了」。
#
#      **本门禁记什么（三项）**：
#        ① **存在性**：这个指针槽位在不在；
#        ② **序号**：它是结构体的第几个成员（= 布局槽位；宿主按偏移填表 ⇒ 序号
#           变了就是偏移变了）；
#        ③ **指针类别**：指向什么（`void` / `const void` / `double` / `const char` /
#           `XfArena` …）—— 类别变了，宿主对**同一个槽位**的解读就变了
#           （`const void*` ↔ `const char*` 是典型的静默语义漂移）。
#           ⚠ **回调槽（函数指针 typedef 成员）同样算指针字段**：它也是**一个指针
#           槽**（宿主按偏移填它 ⇒ 槽位存在性与序号是布局事实）⇒ 其「类别」记作
#           `fnptr:<typedef 名>`（实测公共头 55 个回调 typedef / 56 个回调槽成员）。
#
#      **本门禁不记什么（刻意不记；写下来是为了防止被误读成「覆盖更广」）**：
#        · **绝对宽度**（`sizeof` / 指针宽度 / 成员**字节偏移**）：XF 的 `structSize`
#          已由宿主按 `sizeof` 校验 ⇒ 宽度进快照只会在 32 位构建上**假红**
#          （裁定 70 明采信此理由）⇒ 本门禁记「**序号**」不记「字节偏移」：
#          序号是**源码级**量（与位宽无关），字节偏移是**平台级**量。
#        · **标量字段的绝对宽度**（`sizeof` / 字节偏移）：**刻意不记**（32/64 位
#          假红，理由同上）⇒ 但**字段类型**已由 **G5 rev2 纳入冻结** ⇒ ⇒ 本门禁与
#          G5 在「标量类型」上**不再互补**（**G5 独管**）⇒ 本门禁**独管**的是
#          **指针槽的存在性 / 序号 / 类别** ⇒ 两者**仍是不同维度**（G5 看**字段**，
#          本门禁看**指针槽**）⇒ ⇒ ⚠ 原「标量类型是 G5 的更大盲区」那条**已知缺口**
#          **已于 G5 rev2 闭合**（裁定 149）⇒ 此处只登记**宽度**仍不记。
#        · **数组长度**（`char* name[8]` 的 `[8]`）、**回调 typedef 的签名**
#          （参数表：回调槽的**存在性 / 序号 / typedef 名**已冻结，但**签名本身**
#          没有 —— 相邻盲点，见 `docs/DEFECTS/evidence/abi_voidptr_impact.md` §2.4）、
#          **函数指针成员**（当前公共头无此形态；一旦出现按 `funcptr` 归类）。
#
#      **两级判据（挂载点级 vs 契约级）**：
#        · **契约级**：公共面契约里的指针槽位 ⇒ 增 / 删 / 改名 / 重排 / 类别变化
#          ⇒ **判红**，并提示「须走『提升 minor + 接口评审』」。
#        · **挂载点级**：**内核私有挂载点**（如 `XfSolverCtx.familyState`，头注明写
#          「**宿主不得解引用**」「公共面只承诺『为空或非空』」）⇒ **不得**升格为
#          公共契约：**指针类别不冻结**（类别变化 = 提示，不判红；`--strict` 判红），
#          **存在性与序号仍冻结**（槽位增删/改名/重排 = **布局变化** ⇒ 判红，但
#          **单列为挂载点级**，不计入「公共面契约漂移」、**不要求**提升 minor）。
#          ⇒ 私有挂载点**有存在性记录**，但**不据此判定公共面契约变化**。
#
#      **登记 ≠ 豁免（与 `tools/ghostapi.py` / `tools/deadopts.py` 同一范式）**：
#      挂载点登记表 `MOUNT_SLOTS` 里的条目**每次运行照常打印**、汇总里**单列
#      计数**、`--strict` 可令其判红、**删掉登记行即恢复判红**（删掉后该槽位按
#      普通契约级指针字段处理：类别也冻结、变更计入公共面契约漂移）。
#      登记是**待项目负责人裁定的提案**，不是已批准的豁免。
#
#      **解析口径（自含解析器，不复用 `tools/deadopts.py` 的）**：理由有二——
#        ① 本门禁要的是**成员序号**，而 G10 的解析器是为「字段有没有被读」优化的
#           （它把 `struct` 体按行切分），两者口径不同；
#        ② 门禁之间**不共享可变实现**（G9 头注已记此纪律：`gen_stub.py` 的解析器
#           缺陷曾被 G9 继承）。⇒ 本工具自带解析器，并在交付时与 G10 的解析器
#           **对拍**（实测见交付报告）。
#      ⚠ **判据只许变严**：本工具**不放宽**任何既有判据（G5 的 `FIELD_RE` 一字未动，
#        主快照零重基线）。
#
#      **退出码语义**：`0` = 通过；`1` = 有漂移；`2` = **门禁自身不可用**
#        （公共头 0 个 / 指针槽位 0 个 / 基线缺失 / 公共头里有本解析器判不了的成员）
#        ⇒ 「扫了 0 个却显示通过」是最恶劣的假绿（`24 篇 §8`）。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/pathlib/re/sys）
#  导出:   main()（CLI：--root / --check / --accept / --strict / --report）
#  不变量: ① 零第三方依赖
#          ② 幂等：同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径/遍历序）
#          ③ 扫描基数为 0 ⇒ 退出码 2（绝不报「通过」）
#          ④ 登记项每次运行照常打印（登记 ≠ 豁免 ⇒ 不许静默放过）
#          ⑤ 快照路径**由版本宏派生**（不得手写死路径 —— `tools/abi.py` 头注
#             记的教训：手写基线路径曾导致改了版本号而基线仍指向旧文件）
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G5-ptr 指针字段门禁：存在性 + 序号 + 指针类别；
#                          不收绝对宽度；挂载点级/契约级两级判据；挂载点登记 +
#                          `--strict`；自含解析器）
#===============================================================================
from __future__ import annotations

import argparse
import pathlib
import re
import sys

TOOL_VERSION = "rev1"
TOOL_MARK = "tools/abi_ptr.py"

VER_RE = re.compile(r"#define\s+XF_VERSION_(MAJOR|MINOR|PATCH)\s+(\d+)")

# ── 挂载点登记表（**内核私有挂载点**；待项目负责人裁定，不是已批准的豁免）──
#   纪律（与 `tools/ghostapi.py` / `tools/deadopts.py` 同款）：
#     · 表内条目**每次运行照常打印**（不静默放过），汇总里**单列计数**；
#     · `--strict` 让「挂载点类别变化」也判红；
#     · **删掉本表中的一行 ⇒ 该槽位立即变回契约级**（类别也冻结、变更计入
#       「公共面契约漂移」）⇒ 判据在表里，不在代码里。
#   ⚠ **登记纪律**：登记只登记**事实**（这个槽位是内核私有挂载点），**不放宽**
#     存在性与序号的冻结 —— 槽位增删/改名/重排仍判红（布局变化），只是**单列**、
#     **不要求**提升 minor。登记理由必须写清「为什么现在不是公共契约」与
#     「公共面到底承诺什么」两件事。
MOUNT_SLOTS: dict = {
    "XfSolverCtx.familyState":
        "内核私有族状态表的挂载点（`include/XF/Solver/LayerCtx.h` 头注明写"
        "「**宿主不得解引用**」「公共面只承诺『为空或非空』」）⇒ **指针类别不冻结**"
        "（类别变化 = 提示，不判红；`--strict` 判红）；**存在性与序号仍冻结**"
        "（槽位增删/改名/重排 = 布局变化 ⇒ 判红，但单列为挂载点级，不计入"
        "「公共面契约漂移」、**不要求**提升 minor）",
}

# ── 解析用的正则 ──────────────────────────────────────────────────────────
STRUCT_TYPEDEF_RE = re.compile(r"typedef\s+struct\b")
MEMBER_RE = re.compile(
    r"^(?P<type>.*?)\s*(?P<name>[A-Za-z_]\w*)\s*(?P<arr>(?:\[[^\]]*\])*)"
    r"\s*(?P<bits>:\s*\d+)?\s*$", re.S)
FUNCPTR_RE = re.compile(r"\(\s*\*\s*(?P<name>[A-Za-z_]\w*)\s*\)")
PP_LINE_RE = re.compile(r"^[ \t]*#")


# =============================================================================
# 词法：剥注释 / 剥预处理指令
# =============================================================================
def strip_comments(text: str) -> str:
    """剥掉注释，**保留换行**（行号不漂移）。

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
    """丢弃预处理指令**及其续行**（行尾 `\\`），保留行数（行号不漂移）。"""
    lines = text.split("\n")
    out: list = []
    i = 0
    while i < len(lines):
        if PP_LINE_RE.match(lines[i]):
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


# =============================================================================
# 结构体与成员
# =============================================================================
class Slot:
    """一个指针字段槽位（= 结构体里的一个指针成员）。"""

    __slots__ = ("struct", "field", "index", "kind", "header")

    def __init__(self, struct: str, field: str, index: int, kind: str,
                 header: str) -> None:
        self.struct = struct
        self.field = field
        self.index = index          # 1-based 成员序号（布局槽位）
        self.kind = kind            # 指针类别（归一化后的指向类型）
        self.header = header        # 仓库相对路径

    @property
    def key(self) -> str:
        return f"{self.struct}.{self.field}"


class ParseError(Exception):
    """公共头里有本解析器判不了的成员 ⇒ 门禁不可用（退出码 2），不猜。"""


def split_top_level(text: str, sep: str) -> list:
    """按顶层分隔符切分（跳过 `()[]{}` 内的分隔符）。"""
    out: list = []
    buf: list = []
    depth = 0
    for ch in text:
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        if ch == sep and depth == 0:
            out.append("".join(buf))
            buf = []
            continue
        buf.append(ch)
    out.append("".join(buf))
    return out


def parse_members(body: str, header: str, struct: str) -> list:
    """结构体体 → [(成员类型文本, 成员名)]（顺序 = 声明顺序 = 布局顺序）。"""
    decls: list = []
    buf: list = []
    depth = 0
    for ch in body:
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        if ch == ";" and depth == 0:
            decls.append("".join(buf))
            buf = []
            continue
        buf.append(ch)
    tail = "".join(buf).strip()
    if tail:
        raise ParseError(f"{header}: {struct}: 结构体体结尾有多余内容（`{tail[:40]}`）")

    members: list = []
    for decl in decls:
        chunks = [c.strip() for c in split_top_level(decl, ",")]
        chunks = [c for c in chunks if c]
        if not chunks:
            continue
        base_type = ""
        for pos, chunk in enumerate(chunks):
            if FUNCPTR_RE.search(chunk):
                m = FUNCPTR_RE.search(chunk)
                members.append((chunk, m.group("name")))
                continue
            m = MEMBER_RE.match(chunk)
            if not m:
                raise ParseError(
                    f"{header}: {struct}: 判不了的成员声明（`{chunk[:60]}`）")
            name = m.group("name")
            ctype = m.group("type").strip()
            if pos == 0:
                base_type = ctype
            elif not ctype:
                ctype = base_type          # 多声明符：沿用首个声明符的类型
            members.append((ctype, name))
    # ⚠ **同名成员 ⇒ 槽位映射有歧义**（C++ 里本就非法）⇒ 不猜 ⇒ 门禁不可用。
    seen: dict = {}
    for ctype, name in members:
        if name in seen:
            raise ParseError(
                f"{header}: {struct}: 结构体里有**同名成员** `{name}`"
                f"（槽位映射有歧义 ⇒ 不猜）")
        seen[name] = True
    return members


def parse_structs(code: str, header: str) -> list:
    """一个头文件 → [(结构体名, [(成员类型, 成员名)])]。"""
    out: list = []
    pos = 0
    n = len(code)
    while True:
        m = STRUCT_TYPEDEF_RE.search(code, pos)
        if not m:
            break
        brace = code.find("{", m.end())
        if brace == -1:
            break
        inner = re.match(r"\s*([A-Za-z_]\w*)", code[m.end():brace])
        inner_name = inner.group(1) if inner else ""
        depth = 0
        k = brace
        while k < n:
            if code[k] == "{":
                depth += 1
            elif code[k] == "}":
                depth -= 1
                if depth == 0:
                    break
            k += 1
        if k >= n:
            raise ParseError(f"{header}: 结构体体未闭合")
        body = code[brace + 1:k]
        tail = re.match(r"\s*([A-Za-z_]\w*)?\s*;", code[k + 1:])
        outer_name = ""
        if tail:
            outer_name = tail.group(1) or ""
        name = outer_name or inner_name
        if not name:
            raise ParseError(f"{header}: 匿名结构体（无名字）无法定位")
        # ⚠ **结构体体里出现预处理指令 ⇒ 成员集合依赖编译配置 ⇒ 序号不可复现**
        #   ⇒ 门禁不可用（退出码 2），不猜「大概率是哪几个成员」。
        for line in body.split("\n"):
            if PP_LINE_RE.match(line):
                raise ParseError(
                    f"{header}: {name}: 结构体体内有预处理指令（成员集合依赖编译配置）")
        out.append((name, parse_members(body, header, name)))
        pos = k + 1
    return out


def pointer_kind(type_text: str) -> str:
    """成员类型文本 → 指针类别；不是指针则返回空串。

    类别 = **归一化后的指向类型**：`void` / `const void` / `double` / `const char` /
    `XfArena` …（`const` 一律前置；`T const*` 与 `const T*` 同类 ⇒ 避免同义不同形
    造成的假红）。
    """
    t = " ".join(type_text.split())
    if not t:
        return ""
    if FUNCPTR_RE.search(t):
        return "funcptr"
    if not t.endswith("*"):
        return ""
    pointee = t[:-1].strip()
    if not pointee:
        return ""
    m = re.match(r"^(?P<base>.+?)\s+const$", pointee)
    if m:
        return "const " + m.group("base").strip()
    m = re.match(r"^const\s+(?P<base>.+)$", pointee)
    if m:
        return "const " + m.group("base").strip()
    return pointee


def member_kind(type_text: str, fnptr: set, dataptr: set) -> str:
    """成员类型 → 指针类别（**含以 typedef 名书写的指针**）；不是指针返回空串。

    ⚠ **回调槽（函数指针 typedef）也算指针字段**：它同样是**一个指针槽**（宿主按
      偏移填它 ⇒ 槽位存在性与序号是布局事实）⇒ 若不收，门禁会漏掉一整类指针槽
      （实测公共头有 55 个回调 typedef / 56 个回调槽成员）。
      类别 = `fnptr:<typedef 名>`（**回调的签名本身仍不冻结** —— 那是相邻盲点，
      见 `docs/DEFECTS/evidence/abi_voidptr_impact.md` §2.4）。
    ⚠ **数据指针 typedef**（`typedef T* Name;`）同理收进来（`ptr:<typedef 名>`），
      当前公共头实测 **0 个**，但留着这条分支是为了**不留静默的洞**。
    """
    kind = pointer_kind(type_text)
    if kind:
        return kind
    t = " ".join(type_text.split())
    m = re.match(r"^(?:const\s+)?([A-Za-z_]\w*)$", t)
    if not m:
        return ""
    name = m.group(1)
    if name in fnptr:
        return "fnptr:" + name
    if name in dataptr:
        return "ptr:" + name
    return ""


def pointer_typedefs(headers: list) -> tuple:
    """扫全部公共头 → (函数指针 typedef 名集合, 数据指针 typedef 名集合)。"""
    fnptr: set = set()
    dataptr: set = set()
    for h in headers:
        try:
            raw = h.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        code = strip_preprocessor(strip_comments(raw))
        for m in re.finditer(r"typedef\s+[^;{]*?\(\s*\*\s*([A-Za-z_]\w*)\s*\)\s*\(",
                             code):
            fnptr.add(m.group(1))
        for m in re.finditer(r"typedef\s+([A-Za-z_][\w: ]*?)\s*\*\s*([A-Za-z_]\w*)\s*;",
                             code):
            dataptr.add(m.group(2))
    return fnptr, dataptr


# =============================================================================
# 采集：公共头的指针槽位
# =============================================================================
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
    """采集全部公共结构体的指针槽位 → (slots, version, header_count)。

    ⚠ **排序固定**（按头路径 → 结构体名 → 成员序号）⇒ 输出逐字节可复现，
      不依赖字典遍历序或哈希序。
    """
    headers = public_headers(root)
    fnptr, dataptr = pointer_typedefs(headers)
    texts: dict = {}
    slots: list = []
    for h in headers:
        rel = h.relative_to(root).as_posix()
        try:
            raw = h.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        texts[h] = raw
        code = strip_preprocessor(strip_comments(raw))
        for sname, members in parse_structs(code, rel):
            for idx, (ctype, fname) in enumerate(members, start=1):
                kind = member_kind(ctype, fnptr, dataptr)
                if not kind:
                    continue
                slots.append(Slot(sname, fname, idx, kind, rel))
    slots.sort(key=lambda s: (s.header, s.struct, s.index, s.field))
    return slots, version_of(texts), len(headers)


# =============================================================================
# 快照：渲染与解析
# =============================================================================
SNAP_HEADER = (
    "# XF 指针字段门禁基线（G-ABI-PTR）· 版本 {ver}",
    "# 由 `python3 tools/abi_ptr.py --accept` 生成；**请勿手工编辑**。",
    "# 记录内容：公共结构体**指针字段**槽位的「存在性 · 序号 · 指针类别」。",
    "# ⚠ **不记绝对宽度**（sizeof / 指针宽度 / 成员字节偏移）：XF 的 `structSize`",
    "#   已由宿主按 `sizeof` 校验 ⇒ 记宽度会在 32 位构建上造成**假红**；本基线记",
    "#   **成员序号**（源码级量，与位宽无关）而不记字节偏移（平台级量）。",
)


def render(slots: list, ver: str) -> str:
    out: list = [line.format(ver=ver) for line in SNAP_HEADER]
    cur = None
    for s in slots:
        if s.header != cur:
            cur = s.header
            out.append(f"# {cur}")
        out.append(f"P {s.struct}.{s.field} slot={s.index} kind={s.kind}")
    return "\n".join(out) + "\n"


def parse_snapshot(text: str) -> dict:
    """解析基线文本 → {key: (struct, field, index, kind)}。"""
    out: dict = {}
    for line in text.splitlines():
        if not line.startswith("P "):
            continue
        m = re.match(r"^P\s+(?P<key>\S+)\s+slot=(?P<slot>\d+)\s+kind=(?P<kind>.+?)\s*$",
                     line)
        if not m:
            continue
        struct, _, field = m.group("key").partition(".")
        out[m.group("key")] = (struct, field, int(m.group("slot")),
                               m.group("kind"))
    return out


# =============================================================================
# 比对
# =============================================================================
class Finding:
    """一条漂移发现。"""

    __slots__ = ("level", "kind", "key", "detail")

    def __init__(self, level: str, kind: str, key: str, detail: str) -> None:
        self.level = level        # "contract" | "mount"
        self.kind = kind          # 新增 / 删除 / 改名 / 序号变化 / 类别变化
        self.key = key
        self.detail = detail

    def __str__(self) -> str:
        return f"[{self.level}] {self.kind}：{self.key}（{self.detail}）"


def compare(base: dict, cur: dict) -> list:
    """基线 vs 当前 → 发现列表（顺序固定）。

    ⚠ **改名配对**：同结构体、同序号上「一删一增」⇒ 判为**改名**（而不是两条
      无关的增删）⇒ 诊断可读（`tools/abi.py` 的集合差诊断在纯重排时会打印空，
      见 `docs/DEFECTS/evidence/abi_voidptr_impact.md` §1.5）。
    """
    findings: list = []
    base_keys = set(base)
    cur_keys = set(cur)

    removed = sorted(base_keys - cur_keys)
    added = sorted(cur_keys - base_keys)

    # ── 改名配对（同结构体 + 同序号）──
    removed_by_slot: dict = {}
    for key in removed:
        struct, field, index, kind = base[key]
        removed_by_slot.setdefault((struct, index), []).append(key)
    added_by_slot: dict = {}
    for key in added:
        struct, field, index, kind = cur[key]
        added_by_slot.setdefault((struct, index), []).append(key)

    renamed_pairs: dict = {}
    for slot_key in sorted(set(removed_by_slot) & set(added_by_slot)):
        rk = removed_by_slot[slot_key][0]
        ak = added_by_slot[slot_key][0]
        renamed_pairs[rk] = ak
        renamed_pairs[ak] = rk

    for key in removed:
        if key in renamed_pairs and renamed_pairs[key] in added:
            continue                      # 已在「改名」里报过
        struct, field, index, kind = base[key]
        findings.append(Finding(
            _level(key, base), "删除", key,
            f"槽位 {index}（{kind}）在公共头中消失（删除或改名未配对）"))
    for key in added:
        if key in renamed_pairs and renamed_pairs[key] in removed:
            continue
        struct, field, index, kind = cur[key]
        findings.append(Finding(
            _level(key, cur), "新增", key,
            f"槽位 {index}（{kind}）在公共头中新增（新增或改名未配对）"))
    for key in sorted(base_keys & cur_keys):
        b_struct, b_field, b_index, b_kind = base[key]
        c_struct, c_field, c_index, c_kind = cur[key]
        if b_index != c_index:
            findings.append(Finding(
                _level(key, base), "序号变化", key,
                f"成员序号 {b_index} → {c_index}（布局槽位偏移变了）"))
        if b_kind != c_kind:
            findings.append(Finding(
                _level(key, base), "类别变化", key,
                f"指针类别 {b_kind} → {c_kind}（宿主对同一槽位的解读变了）"))
    # 改名发现（与其它发现一起按固定键排序 ⇒ 输出顺序稳定）
    for rk in sorted(renamed_pairs):
        ak = renamed_pairs[rk]
        if rk not in base or ak not in cur:
            continue
        if rk not in base_keys - cur_keys:
            continue
        b_struct, b_field, b_index, b_kind = base[rk]
        c_struct, c_field, c_index, c_kind = cur[ak]
        # ⚠ 改名可能把**挂载点**改成别的名字 ⇒ 只要**任一侧**是登记的挂载点，
        #   这条发现就是挂载点级（不得据此要求提升 minor）。
        level = "mount" if (rk in MOUNT_SLOTS or ak in MOUNT_SLOTS) else "contract"
        findings.append(Finding(
            level, "改名", f"{rk} → {ak}",
            f"槽位 {b_index}（{b_kind}）被改名（公共面契约里的字段名变了）"))
    findings.sort(key=lambda f: (f.level, f.kind, f.key))
    return findings


def _level(key: str, table: dict) -> str:
    """该槽位是契约级还是挂载点级（挂载点登记表命中 ⇒ 挂载点级）。"""
    if key in MOUNT_SLOTS:
        return "mount"
    return "contract"


# =============================================================================
# CLI
# =============================================================================
def baseline_path(root: pathlib.Path, ver: str) -> pathlib.Path:
    """基线路径**由版本宏派生**（不得手写死路径）。"""
    return root / "docs" / "ABI" / f"XF_{ver}-abi-ptr.txt"


def print_registry(slots: list, findings: list) -> None:
    """挂载点登记表**每次运行照常打印**（登记 ≠ 豁免 ⇒ 不许静默放过）。"""
    if not MOUNT_SLOTS:
        return
    print(f"  挂载点登记（{len(MOUNT_SLOTS)} 项；登记 ≠ 豁免）：")
    for key in sorted(MOUNT_SLOTS):
        cur = next((s for s in slots if s.key == key), None)
        state = (f"当前：slot={cur.index} kind={cur.kind}" if cur
                 else "当前：**该槽位不在公共头里**")
        print(f"    {key} —— {MOUNT_SLOTS[key]}")
        print(f"      {state}")


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G5-ptr 指针字段门禁（存在性 + 序号 + 指针类别）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true", help="与基线比对（漂移即红）")
    ap.add_argument("--accept", action="store_true", help="以当前状态覆盖基线")
    ap.add_argument("--strict", action="store_true",
                    help="挂载点级别的**类别变化**也判红（登记项不是豁免）")
    ap.add_argument("--report", action="store_true",
                    help="打印当前全部指针槽位（人工复核用）")
    args = ap.parse_args()

    root = pathlib.Path(args.root).resolve()
    try:
        slots, ver, n_headers = collect(root)
    except ParseError as exc:
        print(f"abi_ptr: 门禁不可用：{exc}", file=sys.stderr)
        print("        （公共头里有本解析器判不了的成员 ⇒ 不猜 ⇒ 退出码 2）",
              file=sys.stderr)
        return 2

    if n_headers == 0:
        print("abi_ptr: 未找到公共头（include/XF/*.h）——这不是通过，是未执行",
              file=sys.stderr)
        return 2
    if not slots:
        print("abi_ptr: 公共头里没有解析到任何指针槽位——这不是通过，是未执行",
              file=sys.stderr)
        return 2

    n_structs = len({s.struct for s in slots})
    baseline = baseline_path(root, ver)

    if args.report:
        print(f"abi_ptr: 版本 {ver} · 公共头 {n_headers} 个 · "
              f"指针槽位 {len(slots)} 条 / 结构体 {n_structs} 个")
        for s in slots:
            tier = "挂载点级" if s.key in MOUNT_SLOTS else "契约级"
            print(f"  {tier}  {s.key} slot={s.index} kind={s.kind}  ({s.header})")
        print_registry(slots, [])
        return 0

    if args.accept:
        docs = root / "docs" / "ABI"
        docs.mkdir(parents=True, exist_ok=True)
        text = render(slots, ver)
        baseline.write_text(text, encoding="utf-8")
        print(f"abi_ptr: 已接受基线 {baseline.relative_to(root).as_posix()}"
              f"（{len(slots)} 条槽位 / {n_structs} 个结构体 / 版本 {ver}）")
        return 0

    if not args.check:
        print(render(slots, ver), end="")
        return 0

    if not baseline.exists():
        print(f"abi_ptr: 基线不存在 {baseline.relative_to(root).as_posix()}",
              file=sys.stderr)
        print("        请以 `python3 tools/abi_ptr.py --accept --root .` 建立基线。",
              file=sys.stderr)
        return 2
    old = baseline.read_text(encoding="utf-8")
    base_tab = parse_snapshot(old)
    cur_tab = {s.key: (s.struct, s.field, s.index, s.kind) for s in slots}
    findings = compare(base_tab, cur_tab)

    contract = [f for f in findings if f.level == "contract"]
    mount = [f for f in findings if f.level == "mount"]
    # 挂载点级里，「类别变化」默认只提示（不判红）；`--strict` 一并判红。
    mount_kind = [f for f in mount if f.kind == "类别变化"]
    mount_layout = [f for f in mount if f.kind != "类别变化"]
    strict_extra = mount_kind if args.strict else []

    if not findings:
        print(f"abi_ptr: 指针字段契约一致（版本 {ver}，{len(slots)} 条槽位 / "
              f"{n_structs} 个结构体）")
        print_registry(slots, findings)
        if old != render(slots, ver):
            print("abi_ptr: 提示：快照文本与基线有差异但**无判据级变化**"
                  "（仅记录性字段变动）⇒ 请以 `--accept` 同步基线（不改判据）。")
        return 0

    for f in findings:
        if f.level == "mount" and f.kind == "类别变化" and not args.strict:
            print(f"  [提示·挂载点级] {f.kind}：{f.key}（{f.detail}）"
                  f" —— 不判红（挂载点类别不冻结）；`--strict` 判红")
            continue
        print(f"  {f}")

    print_registry(slots, findings)
    print(f"abi_ptr: 公共面契约漂移 {len(contract)} 项 · 挂载点级布局变化 "
          f"{len(mount_layout)} 项 · 挂载点类别提示 {len(mount_kind)} 项"
          + (f" · `--strict` 追加判红 {len(strict_extra)} 项" if args.strict else ""))
    if contract:
        print("abi_ptr: 公共面契约漂移。变更须走「提升 minor + 接口评审」。",
              file=sys.stderr)
    if mount_layout:
        print("abi_ptr: 挂载点级槽位变化（**内核私有挂载点**：这是**布局变化**，"
              "宿主 `structSize` 校验会发现；**不是**公共面契约变更 ⇒ "
              "**不要求**提升 minor，但须登记复核）。", file=sys.stderr)
    if strict_extra:
        print("abi_ptr: `--strict`：挂载点级类别变化一并判红。", file=sys.stderr)
    # ⚠ **只有判红级发现才返回 1**：挂载点级的**类别变化**默认是**提示**（不判红）
    #   ⇒ 「登记项默认不判红，但照常打印、单列计数、`--strict` 可判红」。
    if contract or mount_layout or strict_extra:
        return 1
    print("abi_ptr: 仅有挂载点级**提示**（默认不判红）；`--strict` 可令其判红。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
