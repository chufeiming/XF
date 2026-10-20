#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/handle_outdepth.py
#  模块:   tools / gate（GATE-HANDLE-OUTDEPTH 整数句柄族出参深度门禁）
#  职责:   整数句柄族的出参**指针深度**口径守门（深度必须 = 1）
#          + 真指针族的口径隔离（其 T** 是不透明结构体的既有正确惯例）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个工具（盲点的精确机理）**：`tools/abi.py`（G5）的
#      `SIG_RE` 抓的是**整条原型文本** ⇒ 它能看见「形参类型变了」，但它
#      **不知道哪些类型是整数句柄族** ⇒ 「`XfAnalysis**` 退回了双指针」
#      与「`XfAnalysis*` 改成了 `XfStep*`」在它眼里**完全等价**（都只是
#      一次文本替换）⇒ **语义上的口径退化不被任何门禁判红**。
#      裁定 91（`docs/DEFECTS/D-10-dense-rulings.md`）正是为此裁的：
#      **整数句柄族（`typedef XfHandle` 的族类型）的创建型出参全部归一为
#      `T*`（单指针）** ⇒ 0.2.0 批次已把那 8 处 `T**` 全部消除
#      （`XfAssembly_Create` / `XfConstraint_Create` / `XfContact_Create` /
#      `XfLoad_Create` / `XfMatl_Create` / `XfAnalysis_Create` /
#      `XfAnalysis_AddStep` / `XfAnalysis_AskStep`）⇒ ⇒ **本门禁现在可以
#      落地**（裁定 99：**次序约束已解除**）⇒ 本门禁就是**守住这个口径
#      不再退化**的那道牙。
#
#      **两族必须分治（裁定 91 走丙路径）**：
#        · **整数句柄族**（`typedef XfHandle XfXxx;` ⇒ 标量句柄）：
#          载句柄只允许 `T*` 形态 ⇒ `T**` **判红**（HO001）。
#        · **真指针族**（`typedef struct XfXxx XfXxx;` ⇒ **不透明**结构体）：
#          调用方**无法声明该类型对象** ⇒ 其 `T**` 是**标准 C 惯例**
#          （既有正确惯例）⇒ **不判红**（HO005 单列计数）⇒
#          「把真指针族出参改成 `T**`」在本门禁下**不判红**（口径隔离）。
#      ⚠ **分族是「类型语义」分域，不是名单跳过**：族是从公共头**机械识别**
#      的（`typedef XfHandle` / `typedef struct ... ...;`）⇒ **零白名单 /
#      零豁免**（没有「跳过某些头 / 某些族」的名单）。
#
#      **槽位地址惯例单列（登记，不是豁免）**：真指针族里 `XfEigen_Create` /
#      `XfOrder_Create` / `XfPrecond_Create` 用的是**第三种惯例**——`T*`
#      传「槽位地址」（`src/Linalg/Solve/Solve.cpp` 注释记有「实测崩」）。
#      裁定 91 裁的是**登记、不动** ⇒ 本门禁把它们登记为 `R` 行
#      （**理由 + 消零条件**）⇒ **不判红**；但登记项**每次运行照常打印**、
#      汇总里**单列计数**、**删掉 `R` 行即恢复判红**（HO003）
#      ⇒ 登记是**待裁提案**，不是已批准的豁免。
#
#      **本门禁记什么（两级判据）**：
#        ① **HO001 深度口径**（契约级）：整数句柄族的**形参**指针深度 ≥ 2
#           （`T**`）⇒ 判红。⚠ 口径覆盖**出入参**：整数句柄是**标量**
#           （`typedef uint64_t`）⇒ 「二级指针载标量句柄」在任何位置都
#           没有语义 ⇒ 漏标 `@param[out]` 也不会造成假绿。
#        ② **HO002 契约冻结**（契约级）：整数句柄族**出参**的深度/基类型
#           相对基线台账漂移 ⇒ 判红（公开契约变更 ⇒ 须走「提升 minor +
#           接口评审」）。⚠ **新增**出参**不判红**（本 minor 起「只增不改」
#           ⇒ 增项合法，但仍受 HO001 约束）。
#        ③ **HO003 登记闭环**（契约级）：真指针族出参呈「槽位地址」形态
#           且**无 `R` 行** ⇒ 判红。
#        ④ **HO004 登记档漂移**（登记档）：已登记项相对台账漂移 ⇒
#           **单列**、默认**不判红**、`--strict` 判红。
#
#      **退出码语义**（对齐 `tools/abi_ptr.py` / `tools/typedef_prose.py`）：
#        `0` = 一致；`1` = 有违规；`2` = **门禁自身不可用**（公共头 0 个 /
#        识别不到整数句柄族 / 出参形参 0 个 / 基线缺失或为空 / 有判不了的
#        声明）⇒ 「扫了 0 个却显示通过」是最恶劣的假绿。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/pathlib/re/sys）
#  导出:   main()（CLI：--root / --check / --accept / --force / --strict /
#          --register / --unregister / --reason / --clear-condition / --report）
#  不变量: ① 零第三方依赖
#          ② 幂等：同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径）
#          ③ 扫描基数为 0 ⇒ 退出码 2（绝不报「通过」）
#          ④ 登记项每次运行照常打印（登记 ≠ 豁免 ⇒ 不许静默放过）
#          ⑤ 基线路径**由版本宏派生**（不得手写死路径）
#          ⑥ **只写自己的基线**：`--accept` / `--register` 只会写
#             `docs/ABI/XF_<ver>-handle-outdepth.txt`，**永不触碰**既有快照
#             （`XF_<ver>-abi.txt` / `-abi-ptr.txt` / `-typedef-prose.txt` /
#             `-family-name.txt` 一个字都不动）
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（GATE-HANDLE-OUTDEPTH：HO001 深度口径 +
#                          HO002 契约冻结 + HO003 登记闭环 + HO004 登记档；
#                          两族分域；零白名单；基线路径由版本宏派生）
#===============================================================================
from __future__ import annotations

import argparse
import pathlib
import re
import sys

TOOL_VERSION = "rev1"
TOOL_MARK = "tools/handle_outdepth.py"

# ── 版本宏（基线路径由它派生）──────────────────────────────────────────────
VER_RE = re.compile(r"#define\s+XF_VERSION_(MAJOR|MINOR|PATCH)\s+(\d+)")

# ── 族识别（**从公共头机械识别**，不得硬编码名单）─────────────────────────
#   整数句柄族的**基类**：`typedef uint64_t XfHandle;`
HANDLE_BASE_RE = re.compile(r"^typedef\s+uint64_t\s+XfHandle\s*;$", re.M)
#   整数句柄族的**族类型**：`typedef XfHandle XfXxx;`
HANDLE_FAMILY_RE = re.compile(r"^typedef\s+XfHandle\s+(?P<name>[A-Za-z_]\w*)\s*;",
                              re.M)
#   真指针族（**不透明**结构体）：`typedef struct XfXxx XfXxx;`
OPAQUE_RE = re.compile(r"^typedef\s+struct\s+(?P<tag>[A-Za-z_]\w*)\s+"
                       r"(?P<name>[A-Za-z_]\w*)\s*;$", re.M)

# ── 声明扫描 ──────────────────────────────────────────────────────────────
FUNC_NAME_RE = re.compile(r"\b(Xf[A-Za-z0-9_]*)\s*\(")
RET_RE = re.compile(r"([A-Za-z_][\w \t\*]*)$")
RET_STOP = ("return", "if", "while", "for", "switch", "sizeof", "else",
            "case", "do")
#   形参：类型 + 名字（名字可缺省 ⇒ 不可判定）
PARAM_PTR_RE = re.compile(r"^(?P<type>.*?)(?P<stars>\*+)\s*(?P<name>[A-Za-z_]\w*)$")
PARAM_VAL_RE = re.compile(r"^(?P<type>[A-Za-z_][\w \t]*?)\s+(?P<name>[A-Za-z_]\w*)$")
ARRAY_SUFFIX_RE = re.compile(r"(\s*\[[^\]]*\])+\s*$")
#   文档块里的出参标注：`@param[out] <名字>`
OUT_TAG_RE = re.compile(r"^@param\s*\[out\]\s*(?P<name>[A-Za-z_]\w*)")

# ── 基线行格式 ────────────────────────────────────────────────────────────
P_ROW_RE = re.compile(r"^P\s+(?P<header>\S+)\s+(?P<func>[A-Za-z_]\w*)\s+"
                      r"(?P<param>[A-Za-z_]\w*)\s+(?P<family>[a-z]+)\s+"
                      r"(?P<depth>\d+)\s+(?P<type>.+?)\s*$")
R_ROW_RE = re.compile(r"^R\s+(?P<header>\S+)\s+(?P<func>[A-Za-z_]\w*)\s+"
                      r"(?P<param>[A-Za-z_]\w*)\s+(?P<reason>.+?)\s*$")
#   登记行里「理由」与「消零条件」的分隔（ASCII ⇒ 不受 shell 编码影响）
CLEAR_SEP = " ;; "

FAMILY_HANDLE = "handle"        # 整数句柄族（标量句柄）
FAMILY_TRUEPTR = "trueptr"      # 真指针族（不透明结构体）
FAMILY_OTHER = "other"          # 其余类型（不在本门禁判据内）


class GateUnavailable(Exception):
    """门禁自身不可用（退出码 2）——**绝不静默变绿**。"""


# =============================================================================
# 词法：剥注释（**保留行数与列位置** ⇒ 行号不漂移）
# =============================================================================
def strip_comments(text: str) -> str:
    """剥掉注释，**保留换行与长度**（行号/列位置都不漂移）。"""
    out: list = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            quote = c
            out.append(c)
            i += 1
            while i < n:
                out.append(text[i])
                if text[i] == "\\" and i + 1 < n:
                    out.append(text[i + 1])
                    i += 2
                    continue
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


def split_top_level(text: str) -> list:
    """按**顶层**逗号切分（括号/方括号/花括号内的逗号不算）。"""
    out: list = []
    depth = 0
    cur = ""
    for ch in text:
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur)
    return [p.strip() for p in out if p.strip()]


# =============================================================================
# 形参解析
# =============================================================================
class Param:
    """一个函数形参（类型文本 + 基类型 + 指针深度 + 名字）。"""

    __slots__ = ("name", "base", "depth", "type_text", "const")

    def __init__(self, name: str, base: str, depth: int, type_text: str,
                 const: bool) -> None:
        self.name = name
        self.base = base
        self.depth = depth
        self.type_text = type_text
        self.const = const

    @property
    def key(self) -> str:
        return self.type_text


def parse_param(text: str) -> Param:
    """一个形参文本 → Param。

    ⚠ **判不了的形参**：`void`（空参表）与 `...`（可变参数）**不是**形参；
      其余任何解析不出「类型 + 名字」的形态 ⇒ 判不了 ⇒ 门禁不可用。
    """
    t = " ".join(text.split())
    if t in ("void", "...", ""):
        raise GateUnavailable(f"形参形态判不了：{text!r}")
    t = ARRAY_SUFFIX_RE.sub("", t).strip()
    m = PARAM_PTR_RE.match(t)
    if m:
        typ = " ".join(m.group("type").split())
        stars = m.group("stars")
        const = "const" in typ.split()
        base = typ.replace("const", " ").replace("*", " ").split()
        base = base[-1] if base else ""
        # ⚠ **类型文本须含 `*`**（`XfArena**` 与 `XfArena` 是两回事 ⇒ 台账要能
        #   逐字核出深度）⇒ 归一化后不带空格。
        return Param(m.group("name"), base, len(stars), typ + stars, const)
    m = PARAM_VAL_RE.match(t)
    if m:
        typ = " ".join(m.group("type").split())
        const = "const" in typ.split()
        base = typ.replace("const", " ").split()
        base = base[-1] if base else ""
        return Param(m.group("name"), base, 0, typ, const)
    raise GateUnavailable(f"形参形态判不了：{text!r}")


# =============================================================================
# 文档块：出参标注
# =============================================================================
def find_doc_out_params(lines: list, decl_line: int) -> list:
    """声明行 `decl_line`（0 基）**正上方**的文档块里的 `@param[out]` 参数名。

    ⚠ **只认「最近的、正上方的」文档块**：从声明行往上跳过空行 ⇒
      ① 命中 `*/` 结尾 ⇒ 往上找 `/**` 的块；
      ② 命中 `///` 行 ⇒ 往上收集**连续**的 `///` 行组；
      ③ 命中代码 ⇒ **无文档块**（该入口没有出参标注）。
    """
    j = decl_line - 1
    while j >= 0 and not lines[j].strip():
        j -= 1
    if j < 0:
        return []
    raw = lines[j].strip()
    names: list = []
    if raw.endswith("*/"):
        k = j
        while k >= 0:
            s = lines[k].strip()
            if "/**" in s:
                break
            if s and not s.startswith("*") and not s.startswith("/*"):
                return []
            k -= 1
        if k < 0:
            return []
        for idx in range(k, j + 1):
            s = lines[idx].strip()
            if s.startswith("*"):
                s = s[1:].strip()
            m = OUT_TAG_RE.match(s)
            if m:
                names.append(m.group("name"))
        return names
    if raw.startswith("///"):
        k = j
        while k >= 0 and lines[k].strip().startswith("///"):
            k -= 1
        for idx in range(k + 1, j + 1):
            s = lines[idx].strip()[3:].strip()
            m = OUT_TAG_RE.match(s)
            if m:
                names.append(m.group("name"))
    return names


# =============================================================================
# 采集
# =============================================================================
class Func:
    """一个公共头里的函数声明。"""

    __slots__ = ("header", "name", "line", "ret", "params", "out_names")

    def __init__(self, header: str, name: str, line: int, ret: str) -> None:
        self.header = header
        self.name = name
        self.line = line
        self.ret = ret
        self.params: list = []
        self.out_names: list = []


class OutParam:
    """一个**出参形参**（本门禁的记账单位）。"""

    __slots__ = ("header", "func", "param", "family", "depth", "base",
                 "type_text", "line")

    def __init__(self, header: str, func: str, param: str, family: str,
                 depth: int, base: str, type_text: str, line: int) -> None:
        self.header = header
        self.func = func
        self.param = param
        self.family = family
        self.depth = depth
        self.base = base
        self.type_text = type_text
        self.line = line

    @property
    def key(self) -> str:
        return f"{self.header}|{self.func}|{self.param}"


def public_headers(root: pathlib.Path) -> list:
    base = root / "include" / "XF"
    return sorted(base.rglob("*.h")) if base.is_dir() else []


def version_of(root: pathlib.Path, headers: list) -> str:
    """版本号（**由版本宏派生**；优先 `include/XF/XF.h`，否则扫公共头）。"""
    primary = root / "include" / "XF" / "XF.h"
    candidates = []
    if primary.is_file():
        candidates.append(primary)
    candidates.extend(h for h in headers if h != primary)
    for path in candidates:
        try:
            text = path.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        g = {m.group(1): m.group(2) for m in VER_RE.finditer(text)}
        if {"MAJOR", "MINOR", "PATCH"} <= g.keys():
            return f"{g['MAJOR']}.{g['MINOR']}.{g['PATCH']}"
    raise GateUnavailable("读不到 XF_VERSION_* 版本宏（基线路径由它派生）")


def detect_families(root: pathlib.Path, headers: list) -> tuple:
    """机械识别两族 → (整数句柄族集合, 基类所在头, 真指针族集合)。"""
    handle: dict = {}
    opaque: dict = {}
    base_header = ""
    for h in headers:
        rel = h.relative_to(root).as_posix()
        try:
            code = strip_comments(h.read_text(encoding="utf-8"))
        except (UnicodeDecodeError, OSError) as exc:
            raise GateUnavailable(f"{rel}: 读不出来：{exc}") from exc
        if not base_header and HANDLE_BASE_RE.search(code):
            base_header = rel
        for m in HANDLE_FAMILY_RE.finditer(code):
            handle.setdefault(m.group("name"), rel)
        for m in OPAQUE_RE.finditer(code):
            opaque.setdefault(m.group("name"), rel)
    if not base_header:
        raise GateUnavailable(
            "公共头里识别不到整数句柄族的基类 `typedef uint64_t XfHandle;`")
    if not handle:
        raise GateUnavailable(
            "公共头里识别不到整数句柄族（`typedef XfHandle XfXxx;` 形态）")
    if not opaque:
        raise GateUnavailable(
            "公共头里识别不到真指针族（`typedef struct XfXxx XfXxx;` 形态）")
    return handle, base_header, opaque


def _return_type(code: str, name_start: int) -> tuple:
    """名字之前的返回类型 → (返回类型文本, 返回类型的起始偏移)。"""
    head = code[:name_start]
    cut = max(head.rfind(";"), head.rfind("}"), head.rfind("{"))
    seg = head[cut + 1:]
    m = RET_RE.search(seg)
    if not m:
        return "", name_start
    rt = " ".join(m.group(1).split())
    if not rt or rt.split()[-1] in RET_STOP:
        return "", name_start
    start = name_start - (len(seg) - m.start(1))
    return rt, start


def collect_funcs(root: pathlib.Path, headers: list) -> list:
    """扫出全部**函数声明**（含其形参与 `@param[out]` 出参名）。"""
    funcs: list = []
    for h in headers:
        rel = h.relative_to(root).as_posix()
        try:
            raw = h.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError) as exc:
            raise GateUnavailable(f"{rel}: 读不出来：{exc}") from exc
        code = strip_comments(raw)
        lines = raw.split("\n")
        if len(code.split("\n")) != len(lines):
            raise GateUnavailable(f"{rel}: 剥注释后行数漂移（解析器判不了）")
        for m in FUNC_NAME_RE.finditer(code):
            name = m.group(1)
            if name.upper() == name:
                continue                      # 宏（XF_*）不是函数声明
            i = m.end() - 1
            depth = 0
            while i < len(code):
                if code[i] == "(":
                    depth += 1
                elif code[i] == ")":
                    depth -= 1
                    if depth == 0:
                        break
                i += 1
            if i >= len(code):
                continue
            j = i + 1
            while j < len(code) and code[j] in " \t":
                j += 1
            if j >= len(code) or code[j] != ";":
                continue                      # 不是声明（调用/定义/片段）
            ret, start = _return_type(code, m.start())
            if not ret:
                continue
            fn = Func(rel, name, code.count("\n", 0, start) + 1, ret)
            for piece in split_top_level(code[m.end():i]):
                if piece in ("void", "..."):
                    continue                  # 空参表 / 可变参数
                fn.params.append(parse_param(piece))
            fn.out_names = find_doc_out_params(lines, fn.line - 1)
            by_name = {p.name: p for p in fn.params}
            for pn in fn.out_names:
                if pn not in by_name:
                    raise GateUnavailable(
                        f"{rel}:{fn.line}: 出参标注 `@param[out] {pn}` "
                        f"在本入口的形参里找不到（判不了）")
            funcs.append(fn)
    return funcs


def collect(root: pathlib.Path) -> tuple:
    """采集 → (出参形参表, 全部形参表, 整数句柄族, 基类所在头, 真指针族,
    版本, 公共头数, 函数声明数)。"""
    headers = public_headers(root)
    handle, base_header, opaque = detect_families(root, headers)
    funcs = collect_funcs(root, headers)
    out_params: list = []
    all_params: list = []
    for fn in funcs:
        by_name = {p.name: p for p in fn.params}
        for p in fn.params:
            if p.base in handle or p.base == "XfHandle":
                family = FAMILY_HANDLE
            elif p.base in opaque:
                family = FAMILY_TRUEPTR
            else:
                family = FAMILY_OTHER
            all_params.append((fn, p, family))
        for pn in fn.out_names:
            p = by_name[pn]
            if p.base in handle or p.base == "XfHandle":
                family = FAMILY_HANDLE
            elif p.base in opaque:
                family = FAMILY_TRUEPTR
            else:
                family = FAMILY_OTHER
            out_params.append(OutParam(fn.header, fn.name, pn, family,
                                       p.depth, p.base, p.type_text, fn.line))
    out_params.sort(key=lambda o: (o.header, o.func, o.param))
    ver = version_of(root, headers)
    return (out_params, all_params, handle, base_header, opaque, ver,
            len(headers), len(funcs))


# =============================================================================
# 快照：渲染与解析
# =============================================================================
SNAP_HEADER = (
    "# XF 整数句柄族出参深度门禁基线（GATE-HANDLE-OUTDEPTH）· 版本 {ver}",
    "# 由 `python3 tools/handle_outdepth.py --accept` 生成；**请勿手工编辑**。",
    "# 记录内容：两族（整数句柄族 / 真指针族）的**出参形参**台账。",
    "#   · `P` 行 = 一个出参形参的「族 / 指针深度 / 类型」；",
    "#   · `R` 行 = **登记**（真指针族的「槽位地址」惯例）——理由 + 消零条件。",
    "# 判据（照裁定 91 的口径，**零白名单**）：",
    "#   · HO001（契约级）：整数句柄族形参的指针深度 ≥ 2（`T**`）⇒ 判红。",
    "#     整数句柄是**标量**（`typedef uint64_t`）⇒ 载句柄只允许 `T*`。",
    "#   · HO002（契约级）：整数句柄族出参的深度/基类型相对本台账漂移 ⇒ 判红",
    "#     （公开契约变更 ⇒ 须走「提升 minor + 接口评审」）。**新增**出参不判红",
    "#     （本 minor 起「只增不改」）⇒ 但仍受 HO001 约束。",
    "#   · HO003（契约级）：真指针族出参呈「槽位地址」形态（`T*`）且**无 `R` 行**",
    "#     ⇒ 判红 ⇒ **删掉 `R` 行即恢复判红**。",
    "#   · HO004（登记档）：已登记项相对本台账漂移 ⇒ **单列**、默认不判红、",
    "#     `--strict` 判红（登记 ≠ 豁免）。",
    "# 两级档位（范式对齐 `tools/typedef_prose.py` / `tools/abi_ptr.py`）：",
    "#   · **契约级**：HO001 / HO002 / HO003 ⇒ 判红。",
    "#   · **登记档**：HO004 ⇒ 单列、默认不判红、`--strict` 判红。",
    "# ⚠ **真指针族不动**（裁定 91 丙路径）：真指针族（不透明结构体）的 `T**` 是",
    "#   **既有正确惯例**（标准 C）⇒ 本门禁**不判红**（HO005 单列计数）⇒",
    "#   「把真指针族出参改成 `T**`」在本门禁下**不判红**（口径隔离）。",
    "# ⚠ **零白名单 / 零豁免**：**没有**「跳过某些头 / 某些族」的名单——每个",
    "#   公共头的每个出参形参一律进扫描、进台账；分族是**类型语义**分域。",
)


def render(out_params: list, ver: str, reg_rows: dict) -> str:
    """渲染基线文本（`P` 行 = 台账；`R` 行 = 登记）。

    ⚠ **登记行原样保留**（`--accept` 不得抹掉人的登记）⇒ 登记是**待裁提案**，
      不是工具自己生成的结论。
    """
    out: list = [line.format(ver=ver) for line in SNAP_HEADER]
    cur = None
    for o in out_params:
        if o.family == FAMILY_OTHER:
            continue                       # 不在本门禁判据内 ⇒ 不进台账
        if o.header != cur:
            cur = o.header
            out.append(f"# {cur}")
        out.append(f"P {o.header} {o.func} {o.param} {o.family} "
                   f"{o.depth} {o.type_text}")
        reason = reg_rows.get(o.key)
        if reason:
            out.append(f"R {o.header} {o.func} {o.param} {reason}")
    for key in sorted(reg_rows):
        if any(o.key == key for o in out_params):
            continue
        header, func, param = key.split("|")
        out.append(f"R {header} {func} {param} {reg_rows[key]}")
    return "\n".join(out) + "\n"


def parse_snapshot(text: str) -> tuple:
    """解析基线文本 → ({台账键: (族, 深度, 基类型)}, {登记键: 理由})。"""
    rows: dict = {}
    reg: dict = {}
    for line in text.splitlines():
        if line.startswith("P "):
            m = P_ROW_RE.match(line)
            if not m:
                continue
            key = f"{m.group('header')}|{m.group('func')}|{m.group('param')}"
            rows[key] = (m.group("family"), int(m.group("depth")),
                         m.group("type").strip())
        elif line.startswith("R "):
            m = R_ROW_RE.match(line)
            if not m:
                continue
            key = f"{m.group('header')}|{m.group('func')}|{m.group('param')}"
            reg[key] = m.group("reason").strip()
    return rows, reg


def split_reason(reason: str) -> tuple:
    """登记理由 → (理由, 消零条件)。"""
    if CLEAR_SEP in reason:
        head, tail = reason.rsplit(CLEAR_SEP, 1)
        return head.strip(), tail.strip()
    return reason.strip(), ""


# =============================================================================
# 比对
# =============================================================================
class Finding:
    """一条发现。"""

    __slots__ = ("level", "rule", "kind", "key", "detail")

    def __init__(self, level: str, rule: str, kind: str, key: str,
                 detail: str) -> None:
        self.level = level        # "contract" | "advisory" | "note"
        self.rule = rule
        self.kind = kind
        self.key = key
        self.detail = detail

    def __str__(self) -> str:
        return f"[{self.level}] {self.rule} {self.kind}：{self.key}（{self.detail}）"


def compare(rows: dict, reg: dict, out_params: list, all_params: list) -> list:
    """基线台账 vs 当前树 → 发现列表（顺序固定）。"""
    findings: list = []
    cur = {o.key: o for o in out_params}

    # ── HO001：整数句柄族形参的指针深度 ≥ 2（出入参同口径）────────────
    for fn, p, family in all_params:
        if family != FAMILY_HANDLE:
            continue
        if p.depth >= 2:
            findings.append(Finding(
                "contract", "HO001", "整数句柄族形参深度超限",
                f"{fn.header} {fn.name} {p.name}",
                f"`{p.type_text}`（深度 {p.depth}）——整数句柄是**标量**"
                f"（`typedef uint64_t`）⇒ 载句柄只允许 `T*` 形态"
                f"（裁定 91）⇒ 须改回单指针（破坏性变更 ⇒ 走「提升 minor + "
                f"接口评审」）"))

    # ── HO002：整数句柄族出参相对台账漂移 ─────────────────────────────
    for key in sorted(rows):
        family, depth, type_text = rows[key]
        if family != FAMILY_HANDLE:
            continue
        o = cur.get(key)
        if o is None:
            findings.append(Finding(
                "contract", "HO002", "整数句柄族出参消失", key.replace("|", " "),
                f"台账记的出参（`{type_text}`，深度 {depth}）在公共头里不见了"
                f"⇒ 公开契约变更"))
            continue
        if o.family != FAMILY_HANDLE or o.depth != depth \
                or o.type_text != type_text:
            findings.append(Finding(
                "contract", "HO002", "整数句柄族出参漂移",
                key.replace("|", " "),
                f"台账 `{type_text}`（深度 {depth}）⇒ 现为 `{o.type_text}`"
                f"（深度 {o.depth}）⇒ 公开契约变更（须走「提升 minor + "
                f"接口评审」）"))
    for key in sorted(cur):
        o = cur[key]
        if o.family != FAMILY_HANDLE:
            continue
        if key not in rows:
            findings.append(Finding(
                "note", "HO002", "新增整数句柄族出参", key.replace("|", " "),
                f"`{o.type_text}`（深度 {o.depth}）不在台账里 ⇒ 本 minor 起"
                f"「只增不改」⇒ **不判红**（但仍受 HO001 约束）"))

    # ── HO003 / HO004：真指针族出参（槽位地址 vs 标准 C 惯例）─────────
    for key in sorted(cur):
        o = cur[key]
        if o.family != FAMILY_TRUEPTR:
            continue
        registered = key in reg
        if o.depth == 1:
            if not registered:
                findings.append(Finding(
                    "contract", "HO003", "槽位地址形态未登记",
                    key.replace("|", " "),
                    f"`{o.type_text}`（深度 1）——真指针族出参的「槽位地址」"
                    f"形态**须登记**（裁定 91：登记 + 消零条件）⇒ 登记行缺失"
                    f"⇒ 判红（补登记或改回标准 C 惯例）"))
            else:
                fam, depth, type_text = rows.get(key, (None, None, None))
                if fam is not None and (depth != o.depth or
                                        type_text != o.type_text):
                    findings.append(Finding(
                        "advisory", "HO004", "登记项漂移",
                        key.replace("|", " "),
                        f"台账 `{type_text}`（深度 {depth}）⇒ 现为 "
                        f"`{o.type_text}`（深度 {o.depth}）⇒ 登记项已漂移"
                        f"（单列；`--strict` 判红）"))
        elif o.depth == 2:
            if registered:
                fam, depth, type_text = rows.get(key, (None, None, None))
                if fam is not None and (depth != o.depth or
                                        type_text != o.type_text):
                    findings.append(Finding(
                        "advisory", "HO004", "登记项漂移",
                        key.replace("|", " "),
                        f"台账 `{type_text}`（深度 {depth}）⇒ 现为 "
                        f"`{o.type_text}`（深度 {o.depth}）⇒ 登记项已漂移；"
                        f"且「槽位地址」形态已消失 ⇒ 该登记**可消零**"))
                else:
                    findings.append(Finding(
                        "note", "HO005", "登记项已不适用",
                        key.replace("|", " "),
                        f"现为 `{o.type_text}`（深度 2 = 标准 C 惯例）⇒ "
                        f"登记的「槽位地址」形态已消失 ⇒ 登记**可消零**"))
            else:
                findings.append(Finding(
                    "note", "HO005", "真指针族标准 C 惯例",
                    key.replace("|", " "),
                    f"`{o.type_text}`（深度 2）——不透明结构体的 `T**` 是"
                    f"**既有正确惯例** ⇒ **不判红**（口径隔离）"))
        else:
            findings.append(Finding(
                "note", "HO005", "真指针族出参按值传",
                key.replace("|", " "),
                f"`{o.type_text}`（深度 {o.depth}）——不透明结构体按值传"
                f"在 C++ 里不可能编译 ⇒ 形似声明瑕疵 ⇒ 不判红"))

    # ── HO004：登记项与台账/当前树失配 ────────────────────────────────
    for key in sorted(reg):
        if key in cur:
            continue
        findings.append(Finding(
            "note", "HO004", "登记项失配", key.replace("|", " "),
            "登记的出参在公共头里不见了 ⇒ 登记**可消零**（不判红）"))
    return findings


# =============================================================================
# CLI
# =============================================================================
def baseline_path(root: pathlib.Path, ver: str) -> pathlib.Path:
    """基线路径**由版本宏派生**（不得手写死路径）。"""
    return root / "docs" / "ABI" / f"XF_{ver}-handle-outdepth.txt"


def print_registry(out_params: list, reg: dict) -> None:
    """登记项**每次运行照常打印**（登记 ≠ 豁免 ⇒ 不许静默放过）。"""
    if not reg:
        return
    cur = {o.key: o for o in out_params}
    print(f"  登记项（{len(reg)} 项；登记 ≠ 豁免；`--strict` 判红；"
          f"**删掉登记行即恢复判红**）：")
    for key in sorted(reg):
        reason, clear = split_reason(reg[key])
        o = cur.get(key)
        state = (f"当前形态：`{o.type_text}`（深度 {o.depth}）"
                 if o else "当前：**该出参不在公共头里**")
        print(f"    {key.replace('|', ' ')} —— {reason}")
        print(f"      {state}")
        print(f"      消零条件：{clear or '（未写）'}")


def edit_registry_rows(text: str, key: str, reason: str | None) -> str:
    """基线文本 → 改完的基线文本（**只动 `R` 行**，`P` 行逐字不动**）。"""
    header, func, param = key.split("|")
    lines = text.split("\n")
    out: list = []
    inserted = False
    for line in lines:
        m = R_ROW_RE.match(line)
        if m and f"{m.group('header')}|{m.group('func')}|{m.group('param')}" == key:
            if reason is not None:
                out.append(f"R {header} {func} {param} {reason}")
                inserted = True
            continue                    # 取消登记 ⇒ 删行
        out.append(line)
        if reason is not None and not inserted and line.startswith("P "):
            pm = P_ROW_RE.match(line)
            if pm and f"{pm.group('header')}|{pm.group('func')}|" \
                    f"{pm.group('param')}" == key:
                out.append(f"R {header} {func} {param} {reason}")
                inserted = True
    if reason is not None and not inserted:
        out.append(f"R {header} {func} {param} {reason}")
    return "\n".join(out)


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF GATE-HANDLE-OUTDEPTH 整数句柄族出参深度门禁"
                    "（HO001 深度口径 + HO002 契约冻结 + HO003 登记闭环）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true", help="与基线比对（违规即红）")
    ap.add_argument("--accept", action="store_true", help="以当前状态写基线")
    ap.add_argument("--force", action="store_true",
                    help="配合 `--accept`：允许覆盖**已存在**的基线"
                         "（默认拒绝 ⇒ 防「顺手重新基线化」把漂移洗掉）")
    ap.add_argument("--strict", action="store_true",
                    help="登记档（已登记项漂移）也判红")
    ap.add_argument("--register", metavar="KEY",
                    help="登记一个出参（KEY = 「头路径 函数名 形参名」三段）"
                         "：真指针族的「槽位地址」形态**须登记**⇒ 登记行缺失"
                         "即判红（**删掉登记行即恢复判红**）")
    ap.add_argument("--unregister", metavar="KEY",
                    help="取消该出参的登记 ⇒ 恢复判红")
    ap.add_argument("--reason", default="",
                    help="配合 `--register`：登记**理由**（必填）")
    ap.add_argument("--clear-condition", default="",
                    help="配合 `--register`：**消零条件**（必填）——"
                         "登记项在什么条件下可以消零")
    ap.add_argument("--report", action="store_true",
                    help="打印当前两族的出参台账（人工复核用）")
    args = ap.parse_args()

    root = pathlib.Path(args.root).resolve()
    try:
        (out_params, all_params, handle, base_header, opaque, ver,
         n_headers, n_funcs) = collect(root)
    except GateUnavailable as exc:
        print(f"handle_outdepth: 门禁不可用：{exc}", file=sys.stderr)
        print("        （判不了 ⇒ 不猜 ⇒ 退出码 2；**绝不静默变绿**）",
              file=sys.stderr)
        return 2

    if n_headers == 0:
        print("handle_outdepth: 未找到公共头（include/XF/*.h）"
              "——这不是通过，是未执行", file=sys.stderr)
        return 2
    n_out = len(out_params)
    if n_out == 0:
        print("handle_outdepth: 公共头里没有解析到任何 `@param[out]` 出参形参"
              "——这不是通过，是未执行", file=sys.stderr)
        return 2

    n_handle = len([o for o in out_params if o.family == FAMILY_HANDLE])
    n_true = len([o for o in out_params if o.family == FAMILY_TRUEPTR])
    n_other = n_out - n_handle - n_true
    n_handle_params = len([1 for _f, _p, fam in all_params
                            if fam == FAMILY_HANDLE])
    n_handle_deep = len([1 for _f, p, fam in all_params
                          if fam == FAMILY_HANDLE and p.depth >= 2])
    n_true_c = len([o for o in out_params
                     if o.family == FAMILY_TRUEPTR and o.depth == 2])
    n_true_slot = len([o for o in out_params
                       if o.family == FAMILY_TRUEPTR and o.depth == 1])
    n_handle_val = len([o for o in out_params
                        if o.family == FAMILY_HANDLE and o.depth == 0])
    baseline = baseline_path(root, ver)

    rows: dict = {}
    reg: dict = {}
    if baseline.exists():
        try:
            rows, reg = parse_snapshot(baseline.read_text(encoding="utf-8"))
        except (UnicodeDecodeError, OSError) as exc:
            print(f"handle_outdepth: 基线读不出来：{exc}", file=sys.stderr)
            return 2

    if args.report:
        print(f"handle_outdepth: 版本 {ver} · 公共头 {n_headers} 个 · "
              f"函数声明 {n_funcs} 个 · 整数句柄族 {len(handle)} 个"
              f"（基类 `XfHandle` 声明于 {base_header}）· "
              f"真指针族 {len(opaque)} 个")
        print(f"handle_outdepth: 出参形参 {n_out} 个（整数句柄族 {n_handle} + "
              f"真指针族 {n_true} + 其它 {n_other}）· "
              f"整数句柄族形参 {n_handle_params} 个（深度 ≥ 2 的 {n_handle_deep} 个）")
        for o in out_params:
            if o.family == FAMILY_OTHER:
                continue
            print(f"  {o.header} {o.func} {o.param}  {o.family}  "
                  f"深度={o.depth}  {o.type_text}")
        print_registry(out_params, reg)
        return 0

    if args.accept:
        if baseline.exists() and rows and not args.force:
            print(f"handle_outdepth: 基线已存在 "
                  f"{baseline.relative_to(root).as_posix()}"
                  f"（{len(rows)} 条台账）——加 `--force` 才覆盖", file=sys.stderr)
            return 2
        keep = {k: v for k, v in reg.items()
                if any(o.key == k for o in out_params)}
        dropped = sorted(set(reg) - set(keep))
        docs = root / "docs" / "ABI"
        docs.mkdir(parents=True, exist_ok=True)
        text = render(out_params, ver, keep)
        baseline.write_text(text, encoding="utf-8")
        print(f"handle_outdepth: 已接受基线 "
              f"{baseline.relative_to(root).as_posix()}"
              f"（{n_handle + n_true} 条台账 / {len(keep)} 条登记 / 版本 {ver}）")
        if dropped:
            print(f"handle_outdepth: 提示：{len(dropped)} 条登记对应的出参已不在"
                  f"公共头里 ⇒ 已丢弃（{', '.join(dropped)}）")
        return 0

    if args.register or args.unregister:
        if not baseline.exists():
            print(f"handle_outdepth: 基线不存在 "
                  f"{baseline.relative_to(root).as_posix()}", file=sys.stderr)
            return 2
        parts = (args.register or args.unregister).split()
        if len(parts) != 3:
            print("handle_outdepth: `--register` / `--unregister` 的 KEY 必须是"
                  "「头路径 函数名 形参名」三段", file=sys.stderr)
            return 2
        key = "|".join(parts)
        if not any(o.key == key for o in out_params):
            print(f"handle_outdepth: 公共头里没有该出参 `{key}`", file=sys.stderr)
            return 2
        if args.register:
            if not args.reason.strip():
                print("handle_outdepth: `--register` 必须给 `--reason`"
                      "（登记理由写进基线 ⇒ 判据在表里，不在代码里）",
                      file=sys.stderr)
                return 2
            if not args.clear_condition.strip():
                print("handle_outdepth: `--register` 必须给 `--clear-condition`"
                      "（**消零条件**是登记的必备要件）", file=sys.stderr)
                return 2
            reason = (args.reason.strip() + CLEAR_SEP
                      + args.clear_condition.strip())
            new_text = edit_registry_rows(baseline.read_text(encoding="utf-8"),
                                          key, reason)
            print(f"handle_outdepth: 已登记 {key.replace('|', ' ')}"
                  f"（登记 ≠ 豁免；`--strict` 判红；删掉这一行即恢复判红）")
        else:
            new_text = edit_registry_rows(baseline.read_text(encoding="utf-8"),
                                          key, None)
            print(f"handle_outdepth: 已取消 {key.replace('|', ' ')} 的登记"
                  f"⇒ 恢复判红")
        baseline.write_text(new_text, encoding="utf-8")
        return 0

    if not args.check:
        print(render(out_params, ver, reg), end="")
        return 0

    if not baseline.exists():
        print(f"handle_outdepth: 基线不存在 "
              f"{baseline.relative_to(root).as_posix()}", file=sys.stderr)
        print("        请以 `python3 tools/handle_outdepth.py --accept --root .` "
              "建立基线。", file=sys.stderr)
        return 2
    if not rows:
        print(f"handle_outdepth: 基线 {baseline.relative_to(root).as_posix()} "
              f"里没有台账行 ⇒ 门禁不可用（不是「通过」）", file=sys.stderr)
        return 2

    findings = compare(rows, reg, out_params, all_params)
    contract = [f for f in findings if f.level == "contract"]
    advisory = [f for f in findings if f.level == "advisory"]
    notes = [f for f in findings if f.level == "note"]
    strict_extra = advisory if args.strict else []

    print(f"handle_outdepth: 版本 {ver} · 公共头 {n_headers} 个 · "
          f"函数声明 {n_funcs} 个 · 整数句柄族 {len(handle)} 个"
          f"（基类 `XfHandle` 声明于 {base_header}）· 真指针族 {len(opaque)} 个")
    print(f"handle_outdepth: 扫描的出参形参 {n_out} 个（整数句柄族 {n_handle} + "
          f"真指针族 {n_true} + 其它类型 {n_other}〔不在本门禁判据内〕）")
    print(f"handle_outdepth: 整数句柄族形参 {n_handle_params} 个"
          f"（深度 ≥ 2 的 {n_handle_deep} 个）· 整数句柄族出参：深度 1 的 "
          f"{n_handle - n_handle_val} 个 + 按值传的 {n_handle_val} 个")
    print(f"handle_outdepth: 真指针族出参 {n_true} 个（标准 C 惯例 `T**` "
          f"{n_true_c} 个 + 槽位地址形态 `T*` {n_true_slot} 个）")
    print(f"handle_outdepth: 提示项 {len(notes)} 个 · 判红 {len(contract)} 项"
          + (f" · `--strict` 追加判红 {len(strict_extra)} 项" if args.strict
             else ""))

    if not findings:
        print(f"handle_outdepth: 出参深度口径一致（整数句柄族出参深度恒为 1；"
              f"真指针族 `T**` 惯例不判红）")
        print_registry(out_params, reg)
        return 0

    for f in findings:
        if f.level == "advisory" and not args.strict:
            print(f"  [提示·登记档] {f.rule} {f.kind}：{f.key}"
                  f"（{f.detail}） —— 不判红（登记 ≠ 豁免）；`--strict` 判红")
            continue
        print(f"  {f}")

    print_registry(out_params, reg)
    if not contract and not strict_extra:
        print(f"handle_outdepth: 出参深度口径一致（整数句柄族出参深度恒为 1；"
              f"真指针族 `T**` 惯例不判红；以上仅为提示项）")
    print(f"handle_outdepth: 判红 {len(contract)} 项（HO001 深度违规 / "
          f"HO002 契约漂移 / HO003 登记缺失）· 登记档漂移 {len(advisory)} 项"
          + (f" · `--strict` 追加判红 {len(strict_extra)} 项" if args.strict
             else "") + f" · 提示 {len(notes)} 项")
    if contract:
        print("handle_outdepth: 整数句柄族出参深度口径被破坏（裁定 91）。",
              file=sys.stderr)
    if strict_extra:
        print("handle_outdepth: `--strict`：登记档漂移一并判红。", file=sys.stderr)
    if contract or strict_extra:
        return 1
    print("handle_outdepth: 仅有登记档**提示**（默认不判红）；`--strict` 可令其判红。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
