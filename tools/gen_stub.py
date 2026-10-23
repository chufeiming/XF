#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/gen_stub.py
#  模块:   tools / build（G11 桩同步门禁 · 骨架期桩生成器）
#  职责:   从公共头解析函数声明，为**尚无真实实现**的入口生成
#          `return XF_NOT_IMPLEMENTED` 的桩；`--check` 反向校验桩与头同步
#          （`txt/XF/00_总纲与架构设计.md §8`、`01 篇 §3`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么是生成器而不是几百个手写桩**：手写必然不一致、必然漏，而桩的
#      一致性恰恰是本阶段唯一的安全属性——每个入口都必须恒返回
#      XF_NOT_IMPLEMENTED 且不写出参。漏写一个桩，症状是**链接期的
#      undefined reference**，而不是运行期的明确失败；漏写"某桩忘了加
#      `(void)out;`"，症状是 `-Werror` 下的 unused-parameter。前者只在
#      链接时暴露，后者只在某次旗串变化时暴露，两者都不是"当场看得见"。
#      ⇒ 手写几百个桩的维护成本与它的失败模式不成比例，故本工具是
#        **正式交付物**而非一次性脚本（裁定 D7）。
#
#      **零第三方依赖是硬要求**（`00 篇` 不变式 7）：只用标准库。门禁脚本
#      本身一旦依赖第三方包，离线环境与最小容器里门禁就会**静默不注册**
#      ——CI 显示"门禁通过"而其实一条都没跑，这是 XF 最在意的那类假绿。
#
#      **幂等是门禁能常驻的前提**：同一份头重复生成必须逐字节相同。故输出
#      里不写时间戳、不写绝对路径、不依赖字典遍历顺序（全部显式排序），
#      盒式头的「变更」行固定为生成器自身的版本号而非"今天"。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/re/pathlib/re/sys/dataclass）
#  导出:   main()（CLI：--check / --root / --dry-run）
#  不变量: ① 生成的桩恒返回 XF_NOT_IMPLEMENTED 且不写出参
#          ② 重复运行产生逐字节相同的输出（幂等）
#          ③ 零第三方依赖
#  线程:   immutable（纯函数式生成，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-12  rev1  初版（裁定 D7：生成器 + `--check` 即 G11 门禁）
#      2026-10-23  rev2  增列「真实实现 N」的构成披露（逐入口判桩形态）；
#                    生成物逐字不变 ⇒ `GEN_VERSION` 仍为 rev1（改它会让
#                    全部桩文件变旧 ⇒ `--check` 报「桩与头不同步」而假红）
#      2026-10-23  rev3  修复「预处理指令跨行」盲区：① 指令按**逻辑行**整条
#                    丢弃（`strip_directives`，含反斜杠续行）⇒ 宏体不再把
#                    其后的声明/定义粘进同一条语句；② 头路径与源路径**同一处**
#                    覆盖（`split_statements` 内部统一处理）；③ 伞头
#                    `include/XF/XF.h` 进入覆盖面（但不产出桩文件）。
#                    生成物逐字不变 ⇒ `GEN_VERSION` 仍为 rev1
#==============================================================================
from __future__ import annotations

import argparse
import importlib.util
import pathlib
import re
import sys
from dataclasses import dataclass, field

# ── 生成器自身版本（写入生成文件的盒式头「变更」行；不写时间戳以保幂等）──
GEN_VERSION = "rev1"
GEN_MARK = "tools/gen_stub.py"      # 盒式头「生成」行的识别标记
STUB_MARK = "XF_STUB_GENERATED"     # 文件内哨兵：--check 区分"生成的桩"与"真实实现"

# ── 预处理指令的处置口径（模块级；`--legacy-pp` 可切到修复前的旧口径）────
# ⚠ `"logical"` = 现行口径：指令按**逻辑行**整条丢弃（含反斜杠续行）。
#   `"legacy"` = **修复前**口径：只丢指令的**首行**，续行留作「代码」⇒
#   宏体会把其后的声明/定义粘进同一条语句 ⇒ 入口被吞。
#   ⇒ 仅供 `--selftest` 做**阴性对照**（证明新口径的判别力来自修复本身）。
_PP_MODE = "logical"


class BuildManifestError(RuntimeError):
    """构建清单（`src/CMakeLists.txt`）解析失败。

    ⚠ 这类失败**必须判红且不写盘**：退化路径（全树扫描）会把在飞实现算作"已实现"
    ⇒ 桩被误判多余 ⇒ 门禁假绿，且生成器会批量改桩（裁定 4）。
    """

# ── 层号表：与 tools/depscan.py 的 LAYERS 同源（层序是三处共同事实源）────
LAYERS: dict[str, int] = {
    "Core": 0, "Math": 1, "Linalg": 2, "Mesh": 3, "Field": 4, "Elem": 5,
    "Material": 6, "Form": 7, "Solver": 8, "Post": 9, "Comp": 10,
    "Runtime": 11, "IO": 12,
}

# ── 层中文名（写进盒式头「模块」字段，与各公共头自身的写法一致）──────────
LAYER_CN: dict[str, str] = {
    "Core": "底座", "Math": "数学内核", "Linalg": "线代",
    "Mesh": "网格", "Field": "场", "Elem": "单元",
    "Material": "材料", "Form": "弱形式", "Solver": "求解",
    "Post": "后处理", "Comp": "组件", "Runtime": "运行时",
    "IO": "数据交换",
}

# ── 伞头（聚合头）：`include/XF/XF.h` ────────────────────────────────────
# ⚠ 伞头**不在层号表内**（它不属于任何一层，只是聚合 Core 契约）⇒ 不能按
#   「头名即目录名」给它生成 `src/XF/XF/Stub.cpp`：那会造出一个**不在层号
#   表内的新目录**，违反头目录镜像纪律（见 `module_dir` 上方的事故记述）。
# ⇒ **处置（明确）**：伞头**进入覆盖面**（它的公共入口一样受「缺失的实现」
#   判据约束），但**不产出桩文件**；伞头声明了未实现的入口 ⇒ **显式报出
#   并判红**（不得静默忽略：那正是链接期 undefined reference 的来源）。
UMBRELLA_REL = "XF.h"

# ── 头 → 桩文件的目录映射：**一律用头名**，不做任何特例。
#    早期版本给 `Mesh/Mesh.h`、`Field/Field.h` 映射到既有的 `Data/` 目录，
#    结果生成器**覆盖掉了手写的 `src/Mesh/Data/Stub.cpp`**（含 `XfElem_AskInfo`
#    的真实单元族表）。路径特例是"看起来无害的复用"，代价是删掉一份真实实现。
#    ⇒ 规则：**头名即目录名**，与 `02 篇 §3` 的镜像纪律一致。
def module_dir(h) -> str:
    return h.rel.stem

# 公共函数名形态：`Xf` 前缀 + 模块前缀 + `_` + 动词（`01 篇 §4`）
FUNC_NAME_RE = re.compile(r"^Xf[A-Za-z0-9_]*$")


@dataclass
class Param:
    """一个形参。`name` 为空表示无名形参（如 `void*`），此时不生成 `(void)`。"""
    name: str


@dataclass
class Decl:
    """一个入口的声明 + 派生信息。"""
    name: str
    ret: str                 # 返回类型（归一化空白）
    text: str                # 声明全文（无分号，已归一化空白），可直接作定义头
    params: list = field(default_factory=list)
    line: int = 0            # 1-based，声明首行号（供 --check 报错定位）
    gap: str = ""            # 非空 = 公共头契约缺口，该入口无法生成桩

    @property
    def is_void(self) -> bool:
        return self.ret.strip() == "void"

    @property
    def is_status(self) -> bool:
        return self.ret.strip() == "XfStatus"


# =============================================================================
# 词法：剥注释 / 切语句
# =============================================================================
def strip_comments(text: str) -> str:
    """剥掉注释，**保留换行与列宽**（同行内容替换为空格）。

    ⚠ 保留列宽是刻意的：声明的行号与出错定位都依赖原文位置，改成删掉会让
      所有行号漂移，门禁报错指向错误的行。
    ⚠ 字符串/字符字面量内的 `//` 与 `/*` 不是注释（如路径 "a//b"）。故必须
      先做字面量状态机，再做注释状态机——否则公共头里出现一个字面量路径就
      会让后续整段声明被误吞。
    """
    out: list[str] = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            quote = c
            out.append(c)
            i += 1
            while i < n:
                if text[i] == "\\":
                    out.append(text[i:i + 2])
                    i += 2
                    continue
                out.append(text[i])
                if text[i] == quote:
                    i += 1
                    break
                if text[i] == "\n":       # 未闭合字面量：保守退出，不吞掉后文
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


def strip_directives(text: str) -> str:
    """删掉全部**预处理指令**（含反斜杠续行），**保持行数与列位置不变**。

    ⚠ **为什么必须按「逻辑行」删**：一条 `#define` 的宏体可以跨多行（行尾
      `\\` 续行）。若只删掉指令的**首行**，宏体就以「代码」身份留在语句
      缓冲区里，把**其后的真实声明粘进同一条语句** ⇒ 那条声明随后被
      `parse_decls` 的某条守卫**整条丢弃** ⇒ **公共入口从门禁视野里消失**。
      症状链：实现丢了也不判红 → 推迟到链接期才炸 undefined reference。
      ⇒ 实测受影响的入口（修前）：`XfDiag_FillText` / `XfDiag_AssertFail` /
        `XfStatus_Segment`（见 `docs/DEFECTS/evidence/gen_stub_ppd_boundary.md`）。
    ⚠ **保持行数与列位置**：声明的行号与报错定位都依赖原文位置；删字符会让
      所有行号漂移，门禁报错指向错误的行 ⇒ 用**等长空格**替换被删内容。
    ⚠ **字符串字面量里的 `#` 不是指令**（如 `"#define"`）⇒ 必须先做字面量
      状态机，再判指令。
    ⚠ 续行判定按「行末非空白字符是**奇数**个反斜杠」——偶数个反斜杠是
      字面量里的**一个**反斜杠，不是续行符（C 的规则）。
    """
    out: list[str] = []
    i, n = 0, len(text)
    line_start_ws = True        # 本物理行至今只有空白 ⇒ 下一个非空白可能是指令
    while i < n:
        c = text[i]
        if c == "\n":
            out.append(c)
            line_start_ws = True
            i += 1
            continue
        if c == "\"'":
            quote = c
            out.append(c)
            i += 1
            while i < n:
                ch = text[i]
                out.append(ch)
                if ch == "\\" and i + 1 < n:
                    out.append(text[i + 1])
                    i += 2
                    continue
                i += 1
                if ch == quote:
                    break
                if ch == "\n":
                    break
            line_start_ws = False
            continue
        if c == "#" and line_start_ws:
            # 整条**逻辑行**（首行 + 全部续行）抹成等长空格
            j = i
            while True:
                k = j
                while k < n and text[k] != "\n":
                    k += 1
                seg = text[j:k]
                out.append(" " * len(seg))
                tail = seg.rstrip()
                nb = 0
                while nb < len(tail) and tail[len(tail) - 1 - nb] == "\\":
                    nb += 1
                cont = (nb % 2) == 1            # 奇数个反斜杠 ⇒ 续行
                if k >= n:
                    j = k
                    break
                out.append("\n")
                j = k + 1
                if not cont:
                    break
            i = j
            line_start_ws = True
            continue
        out.append(c)
        if not c.isspace():
            line_start_ws = False
        i += 1
    return "".join(out)


def split_statements(code: str, pp_mode: str = "") -> list:
    """切成顶层语句（括号/花括号深度均为 0 处以 `;` 或 `}` 断句）。

    ⚠ `pp_mode`：**预处理指令的处置口径**（默认取模块级 `_PP_MODE`）。
      · `"logical"`（现行口径）= 指令按**逻辑行**整条丢弃（`strip_directives`）
        ⇒ 宏体不再把其后的声明/定义粘进同一条语句 ⇒ 公共入口与真实实现
        **都不再被吞**（修前实测漏 3 个公共入口 + 漏认 .cpp 里的真实实现 ⇒
        后者会让生成器给**已实现**的入口再出一份桩 ⇒ 链接期 multiple
        definition）。
      · `"legacy"` = **修复前**口径（逐字保留旧行为：只丢指令的**首行**，
        续行留作代码）⇒ **仅供 `--selftest` 做阴性对照**，用来证明新口径
        的判别力来自修复本身，而不是夹具写错。
    ⚠ `extern "C" {` 的花括号**不计入深度**：XF 公共头全部函数声明都在
      `extern "C" {` 内，若把它当普通块，那些声明的深度恒为 1，一条都切
      不出来——而症状是"生成 0 个桩且不报错"，即最恶劣的假绿。
    ⚠ **函数定义没有结尾分号**（`void F() { ... }`）。只按 `;` 断句会把整个
      .cpp 的所有函数粘成一条语句，于是"真实实现"一个都认不出来 ⇒ Core
      全层被当成待桩、生成出与真实实现**重复**的桩，链接期才报 multiple
      definition。故顶层 `}` 也是断点。
    ⚠ 结构体成员声明（`int64_t nodeNums;`）处深度 > 0，天然被排除。
    """
    mode = pp_mode or _PP_MODE
    if mode == "logical":
        code = strip_directives(code)
    stmts: list = []
    buf: list[str] = []
    depth = 0
    i, n = 0, len(code)
    line = 1
    cur_start = 1
    at_stmt_start = True

    def emit(end_line: int) -> None:
        nonlocal buf
        text = " ".join("".join(buf).split())
        if text:
            stmts.append((text, cur_start))
        buf = []

    while i < n:
        c = code[i]
        if c == "\n":
            line += 1
        if c == '"' or c == "'":
            quote = c
            buf.append(c)
            i += 1
            while i < n:
                buf.append(code[i])
                if code[i] == quote and code[i - 1] != "\\":
                    i += 1
                    break
                if code[i] == "\n":
                    break
                i += 1
            continue
        # `extern "C" {` 整段跳过：该 `{` **不计入深度**（XF 公共头全部
        # 函数声明都在其内，若计入则深度恒为 1，一条声明都切不出来）。
        # ⚠ 这里**不能**再置"待跳一个 `{`"的标志：上面的正则已经把 `{` 吃掉
        #   了，标志会**误吞第一个函数体的 `{`**，于是那条函数定义的签名
        #   与函数体粘在一起、`statement_head` 切在函数体内的第一个 `{` 上。
        #   症状极隐蔽：该文件的**其余**函数都能识别，唯独**每个文件的第一
        #   个**函数被漏掉 ⇒ 生成器会给已真实实现的入口再出一份桩，链接期
        #   才报 multiple definition。
        if at_stmt_start and code.startswith('extern "C"', i):
            m = re.match(r'extern\s+"C"\s*\{', code[i:])
            if m:
                i += m.end()
                continue
        if c == "{":
            depth += 1
            buf.append(c)
            i += 1
            at_stmt_start = True
            continue
        if c == "}":
            depth -= 1 if depth else 0
            buf.append(c)
            i += 1
            at_stmt_start = True
            if depth <= 0:
                emit(line)            # 函数定义 / 块结束即断点
                cur_start = line
            continue
        if c == ";" and depth == 0:
            emit(line)
            buf = []
            cur_start = line
            at_stmt_start = True
            i += 1
            continue
        if c == "#" and at_stmt_start:
            # **兜底**：指令的正式处置已上移到 `strip_directives`（逻辑行口径）。
            # 这里只在 `pp_mode="legacy"`（修复前口径）下真正生效，或遇到
            # `strip_directives` 未能覆盖的畸形输入 ⇒ 至少不把 `#` 当代码。
            while i < n and code[i] != "\n":
                i += 1
            continue
        if c in "([":
            depth += 1
        elif c in ")]":
            depth -= 1 if depth else 0
        if not c.isspace():
            at_stmt_start = False
        buf.append(c)
        i += 1
    emit(line)
    return stmts


# =============================================================================
# 解析：一个头 → 入口声明列表
# =============================================================================
def fnptr_typedef_names(code: str) -> set:
    """本头内**函数指针 typedef** 的名字（`typedef ... (*XfXxxFn)(...)`）。

    这些名字形态上与函数完全一样（`名字 + 形参表`），若不排除会把回调类型
    当成要实现的入口，生成一个 `XfStreamReadFn(...)` 的**函数定义**——
    症状是链接期 "cannot declare XfStreamReadFn to be a function"。"""
    return set(re.findall(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)\s*\(", code))


def split_params(argtext: str) -> list:
    """按顶层逗号切形参（跳过嵌套括号与字面量内的逗号）。"""
    out, buf, depth = [], [], 0
    i, n = 0, len(argtext)
    while i < n:
        c = argtext[i]
        if c in "\"'":
            quote = c
            buf.append(c)
            i += 1
            while i < n:
                buf.append(argtext[i])
                if argtext[i] == quote and argtext[i - 1] != "\\":
                    i += 1
                    break
                i += 1
            continue
        if c in "(<[":
            depth += 1
        elif c in ")>]":
            depth -= 1
        if c == "," and depth == 0:
            out.append("".join(buf))
            buf = []
            i += 1
            continue
        buf.append(c)
        i += 1
    out.append("".join(buf))
    return [s.strip() for s in out if s.strip()]


def param_name(chunk: str) -> str:
    """取一个形参的名字；无名形参返回空串。

    覆盖 4 种 XF 真实出现的形态：
      · `XfMesh* mesh`               → `mesh`
      · `const double* coords`       → `coords`
      · `double min[3]`（数组参数）  → `min`
      · `const char* path`           → `path`
    并对无名的 `void*` 返回空串——此时不能生成 `(void)void;`（编译不过）。
    """
    s = chunk.strip()
    if not s or s == "void":
        return ""
    if s.endswith("..."):          # C 变参：`(void)__VA_ARGS__;` 不合法
        return ""
    m = re.search(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)\s*\(", s)   # 函数指针形参
    if m:
        return m.group(1)
    s = re.sub(r"\[[^\]]*\]", " ", s)          # 去数组后缀，名字在它之前
    s = re.sub(r"\s*=\s*[^,]+$", "", s)        # 去默认值
    m = re.findall(r"[A-Za-z_]\w*", s)
    return m[-1] if m else ""


def find_outer_parens(text: str):
    """返回 (左括号下标, 右括号下标, 深度0标志)：定位**声明名之后**的形参表。"""
    depth = 0
    open_idx = None
    for i, c in enumerate(text):
        if c == "(":
            if depth == 0 and open_idx is None:
                open_idx = i
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0 and open_idx is not None:
                return open_idx, i
    return None, None


def parse_decls(text: str, opaque: set) -> tuple:
    """解析一个公共头，返回 (`Decl` 列表, 契约缺口列表)。

    缺口列表形如 `[(入口名, 原因)]`，是"公共头声明了但**无法实现**"的入口。
    """
    code = strip_comments(text)
    fnptrs = fnptr_typedef_names(code)
    decls: list = []
    gaps: list = []
    for stmt, line in split_statements(code):
        s = stmt.strip()
        if not s or s.startswith("#"):
            continue
        if s.startswith(("typedef", "struct", "union", "enum", "namespace",
                         "extern", "static", "using", "return", "goto")):
            continue
        if "(" not in s or "=" in s or "{" in s:
            continue                      # 非函数：赋值/定义体/宏
        open_i, close_i = find_outer_parens(s)
        if open_i is None or close_i is None:
            continue
        if not s.endswith(")"):
            continue                      # 声明必以 `)` 收尾（无 `;`）
        head = s[:open_i]
        m = re.search(r"([A-Za-z_]\w*)\s*$", head)
        if not m:
            continue
        name = m.group(1)
        if not FUNC_NAME_RE.match(name) or name in fnptrs:
            continue
        ret = head[: m.start()].strip()
        if not ret:
            continue
        # 声明不得带存储类（`inline`/`static`/限定符）——XF 公共头全为纯声明
        if re.search(r"\b(inline|static|extern|constexpr)\b", ret):
            continue
        params = split_params(s[open_i + 1:close_i])
        reason = by_value_opaque(params, opaque)
        if reason:
            gaps.append((name, reason))
        decls.append(Decl(
            name=name,
            ret=ret,
            text=s,
            params=[Param(param_name(p)) for p in params],
            line=line,
            gap=reason,
        ))
    return decls, gaps


def opaque_types(texts: list) -> set:
    """全仓**不透明类型**名（`typedef struct X X;` —— 只有前向声明、无体）。

    这类类型按 XF 纪律只能经 `Xf*_*` 接口、以**指针**传递。"""
    found: set = set()
    for t in texts:
        found |= set(re.findall(r"typedef\s+struct\s+(\w+)\s+\1\s*;", t))
    return found


def by_value_opaque(params: list, opaque: set) -> str:
    """形参里是否出现"不透明类型**按值**传递"——那使该入口**无法定义**。

    ⚠ 这是生成器必须自己发现、而不是硬编码名单的一类契约缺口：
      `Linalg/Ordering.h` 的 `XfOrder_AskPerm(XfOrdering order, ...)` 把不透明
      结构体按值传参，而 C++ 要求**定义**的参数类型完整。症状链极长：
      头文件独立编译**通过**（声明允许不完整类型）→ 桩生成成功 →
      编译桩时报 "has incomplete type"，错误文本完全不指明"是公共头按值传了
      不透明类型"。故在此判掉并如实报出，桩里**不生成**这类入口。
    """
    for chunk in params:
        s = chunk.strip()
        if "*" in s or "(" in s or s == "void":
            continue
        # 最后一个标识符是**形参名**（`XfOrdering order`），类型在它**前一个**：
        # 只看最后一个标识符会把形参名当类型，缺口一条也发现不了。
        words = re.findall(r"[A-Za-z_]\w*", s)
        if len(words) >= 2 and words[-2] in opaque:
            return f"形参类型 {words[-2]} 是不透明类型却按值传递（无法定义）"
    return ""


# =============================================================================
# 源侧：谁已经有真实实现
# =============================================================================
def is_generated(path: pathlib.Path) -> bool:
    """生成文件自带哨兵行；据此把"生成的桩"与"真实实现"分开。"""
    try:
        head = path.read_text(encoding="utf-8")[:4000]
    except (UnicodeDecodeError, OSError):
        return False
    return STUB_MARK in head


def statement_head(stmt: str) -> str:
    """取一条语句的"签名部分"：截掉函数体（顶层 `{` 及其后全部内容）。

    ⚠ 必须截体：`split_statements` 只在顶层 `;` 处断句，而函数体内部的 `;`
      都在花括号深度 1，故一个函数定义是**一整条**语句（含整个函数体）。
      若不截体，`{` 会把定义误判成"块"而全部漏掉——症状是"真实实现 0 个"，
      于是 Core 全层被当成待桩，重新生成出**与真实实现重复的桩**，链接期
      报 multiple definition。"""
    depth = 0
    for i, ch in enumerate(stmt):
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        elif ch == "{" and depth <= 0:
            return stmt[:i].strip()
    return stmt.strip()


def defined_in(path: pathlib.Path) -> set:
    """一个 .cpp 中定义的函数名集合（只认 XF 前缀，且排除调用点）。"""
    try:
        code = strip_comments(path.read_text(encoding="utf-8"))
    except (UnicodeDecodeError, OSError):
        return set()
    # ⚠ **不再按行首 `#` 过滤指令**：那会把一条宏的**续行**留成「代码」，
    #   把其后的**函数定义**粘进同一条语句 ⇒ `statement_head` 截出来的签名
    #   不对 ⇒ 真实实现被漏认 ⇒ 生成器给**已实现**的入口再出一份桩 ⇒
    #   链接期 multiple definition。指令的处置已统一到 `split_statements`
    #   （`strip_directives`，逻辑行口径）⇒ 头路径与源路径**同一处**覆盖。
    names: set = set()
    for stmt, _ in split_statements(code):
        head = statement_head(stmt)
        if not head.endswith(")") or "(" not in head:
            continue
        open_i, close_i = find_outer_parens(head)
        if open_i is None or close_i != len(head) - 1:
            continue
        m = re.search(r"([A-Za-z_]\w*)\s*$", head[:open_i])
        if m and FUNC_NAME_RE.match(m.group(1)):
            names.add(m.group(1))
    return names


def built_sources(root: pathlib.Path) -> tuple:
    """解析 `src/CMakeLists.txt` → (显式构建的 .cpp 相对路径集合, GLOB 前缀列表)。

    **为什么需要它**（裁定 4，见 `docs/DEFECTS/D-04-linalg-eigen-precond-rulings.md`）：
    「公共头有声明 ⇒ 必须有实现或桩」这条判据里，「实现」必须是**构建里的实现**。
    在飞实现（`01 篇 §8`「实现未达标就不进构建」允许其存在于树上）若被算作"已实现"，
    则它对应的桩会被判成「多余的桩」⇒ 照着门禁删桩 ⇒ 公共头声明了、实现里没有
    ⇒ 链接期 undefined reference（比多一个桩严重得多）。

    解析口径：SOURCES 里逐行列出的 `*.cpp` 是显式成员；`file(GLOB_RECURSE …)`
    的模式转成**目录前缀规则**（`Math/*.cpp` ⇒ `Math/` 下的 .cpp 全部在构建里）。

    ⚠ **解析失败必须判红且不写任何文件**：若一个构建成员都读不出来，
      退化成"全树扫描"会把在飞实现重新算作已实现 ⇒ 门禁假绿 + 生成器批量改桩。
      故此处失败一律 raise，由调用方转成退出码 2（不写盘）。
    """
    cm = root / "src" / "CMakeLists.txt"
    try:
        text = cm.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as exc:
        raise BuildManifestError(f"读不到 {cm.as_posix()}：{exc}") from exc
    lines = []
    for line in text.splitlines():
        h = line.find("#")           # CMake 行注释（路径里不含 '#'）
        lines.append(line[:h] if h >= 0 else line)
    body = "\n".join(lines)
    explicit = set(re.findall(r"(?m)^\s*([A-Za-z0-9_][A-Za-z0-9_./-]*\.cpp)\s*$", body))
    globs = re.findall(
        r"file\s*\(\s*GLOB(?:_RECURSE)?\s+[^)]*?\$\{CMAKE_CURRENT_SOURCE_DIR\}/"
        r"([A-Za-z0-9_][A-Za-z0-9_./-]*?)/\*\.cpp", body)
    if not explicit and not globs:
        raise BuildManifestError(
            f"{cm.as_posix()} 里读不出任何构建成员（显式 {len(explicit)} 个 / "
            f"GLOB {len(globs)} 个）——构建清单解析失败，**不写盘**")
    return explicit, sorted(set(globs))


def in_build(rel: str, explicit: set, globs: list) -> bool:
    """rel 是相对 `src/` 的 posix 路径（如 `Linalg/Eigen/Eigen.cpp`）。"""
    if rel in explicit:
        return True
    return any(rel.startswith(g + "/") for g in globs)


def real_implementations(src: pathlib.Path) -> dict:
    """扫**构建成员**里的真实实现（不含生成文件）→ {函数名: 定义文件相对路径}。

    ⚠ 只认**在构建里**的实现（见 `built_sources` 的说明）：树上有、构建外的
    在飞实现不算"已实现"，否则它的桩会被误判成多余的。
    """
    real: dict = {}
    if not src.is_dir():
        return real
    explicit, globs = built_sources(src.parent)
    for f in sorted(src.rglob("*.cpp")):
        if is_generated(f):
            continue
        if not in_build(f.relative_to(src).as_posix(), explicit, globs):
            continue          # 在飞实现（树上有、构建外）⇒ 其桩仍必需
        for name in defined_in(f):
            real.setdefault(name, f.as_posix())
    return real


def generated_definitions(src: pathlib.Path) -> dict:
    """扫 `src/**/*.cpp`（只取生成文件）→ {函数名: 生成文件相对路径}。"""
    out: dict = {}
    if not src.is_dir():
        return out
    for f in sorted(src.rglob("*.cpp")):
        if not is_generated(f):
            continue
        for name in defined_in(f):
            out.setdefault(name, f.as_posix())
    return out


# =============================================================================
# 源侧：桩形态判据 + 「真实实现」构成披露（**只披露，不判红**）
# =============================================================================
# ⚠ 这一段存在的唯一理由：`--check` 打印的「真实实现 N」是**构建内非生成文件
#   所定义的入口数**，而这些文件里**可能混着手写桩**（人工写的、恒返回失败
#   哨兵的实现文件）⇒ 只看 N 会以为能力比实际多。本段把 N 的构成摊开。
#   ★ **口径不变**：本段**不改动**「真实实现 / 桩」两个计数的定义，
#     **不参与**退出码（桩不同步仍判红、契约缺口仍只告警）——它只**增行**。
#
# ⚠ **判据只许变严，不许放松**：既有计数与退出码语义一条不动；本段是
#   **纯披露**，即便数字难看也不改任何判定。

# 桩形态判据：函数体**只有** `(void)形参;` 抑制语句与**至多一个**哨兵返回。
#   哨兵三形态与 `stub_return` 同源：状态码 / 文本串 / 0；void 入口**无返回**。
_STUB_CAST = r"(?:\(\s*void\s*\)\s*[A-Za-z_]\w*\s*;\s*)*"
_STUB_BODY_RE = re.compile(
    r"^\{\s*" + _STUB_CAST +
    r"(?:return\s+(?P<sent>XF_NOT_IMPLEMENTED|\"NOT_IMPLEMENTED\"|0)\s*;\s*)?\}$")


def stmt_body(stmt: str) -> str:
    """取语句的**函数体**原文（自函数体的 `{` 到语句末尾）。

    ⚠ 必须找**括号深度 0 处的第一个 `{`**：形参里可能有函数指针
      `void (*fn)(void)`，朴素的「第一个 `{`」会把函数体的 `{` 找错。
    """
    depth = 0
    for i, ch in enumerate(stmt):
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        elif ch == "{" and depth <= 0:
            return stmt[i:]
    return ""


def definitions_with_body(path: pathlib.Path) -> dict:
    """一个 .cpp 中定义的 (入口名 → (返回类型, 函数体原文)) 映射。

    ⚠ **必须逐入口取体，不能按文件判**：真实实现**合法地**返回
      `XF_NOT_IMPLEMENTED`（错误分支是常态，如 `src/Solver/Heat/Heat.cpp`
      的 `st == nullptr` 分支）⇒ 若按**文件**判「含哨兵 ⇒ 是桩」，整份真实
      实现会被误判成桩；按文件判还会把同一文件里的真实现与桩混成一谈。
    """
    out: dict = {}
    try:
        code = strip_comments(path.read_text(encoding="utf-8"))
    except (UnicodeDecodeError, OSError):
        return out
    # ⚠ 同 `defined_in`：指令**不在此**按行首 `#` 过滤（那会留下续行 ⇒ 粘连）。
    #   统一交给 `split_statements` 的 `strip_directives`（逻辑行口径）。
    for stmt, _ in split_statements(code):
        head = statement_head(stmt)
        if not head.endswith(")") or "(" not in head:
            continue
        open_i, close_i = find_outer_parens(head)
        if open_i is None or close_i != len(head) - 1:
            continue
        m = re.search(r"([A-Za-z_]\w*)\s*$", head[:open_i])
        if m and FUNC_NAME_RE.match(m.group(1)):
            ret = head[: m.start()].strip()
            out.setdefault(m.group(1), (ret, stmt_body(stmt)))
    return out


def stub_body_sentinel(body: str) -> tuple:
    """函数体是否**纯桩形态** → (是否纯桩, 哨兵文本或 None)。

    纯桩形态 = 函数体**只有** `(void)形参;` 抑制语句与**至多一个**哨兵返回。
    """
    m = _STUB_BODY_RE.match(body)
    if not m:
        return (False, None)
    return (True, m.group("sent"))


def is_pure_stub(ret: str, body: str) -> bool:
    """该入口是否**整体**就是一个桩（与生成器会写出的形态**逐项一致**）。

    ⚠ 判据是「形态与生成器产物一致」，**不是**「返回值恰好等于哨兵」——
      后者会把「恒返回 0 的判定型入口」与「指针型入口」漏掉，也会把真实实现
      里的一句错误分支误当成桩。
    """
    matched, sent = stub_body_sentinel(body)
    if not matched:
        return False
    r = ret.strip()
    if r == "void":
        return sent is None              # void 桩**没有**返回语句
    return sent == stub_return_for(r)


def real_composition(root: pathlib.Path, real: dict) -> dict:
    """把「真实实现」集合按**桩形态**拆开（**只披露，不判红**）。

    ⚠ **基集与 `real_implementations` 完全一致**（构建成员内的非生成文件所
      定义的入口）⇒ 拆出的两部分之和恒等于「真实实现 N」，口径不漂移。
    """
    cache: dict = {}
    pure: list = []        # [(名, 相对路径, 哨兵或 None)]
    literal: list = []     # [(名, 相对路径)] —— 函数体里字面出现哨兵
    for name, abspath in sorted(real.items()):
        p = pathlib.Path(abspath)
        if p not in cache:
            cache[p] = definitions_with_body(p)
        item = cache[p].get(name)
        if item is None:
            continue
        ret, body = item
        try:
            rel = p.relative_to(root).as_posix()
        except ValueError:
            rel = p.as_posix()
        if "XF_NOT_IMPLEMENTED" in body:
            literal.append((name, rel))
        if is_pure_stub(ret, body):
            pure.append((name, rel, stub_body_sentinel(body)[1]))
    return {"pure": pure, "literal": literal}


def report_real_composition(root: pathlib.Path, real: dict) -> None:
    """**增行披露**「真实实现 N」的构成（不改既有口径、不影响退出码）。

    ⚠ 三个数的关系必须**在输出里就说清**，否则读者只能靠猜：
      · N1 = 手写文件内**字面含** `XF_NOT_IMPLEMENTED` 的入口数（**上界**，
        含真实实现里把哨兵当错误分支用的情形）；
      · N2 = 手写文件内**整体为桩形态**的入口数（= 「真实实现 N 里有多少
        其实是桩」的**真值**）；
      · N1 与 N2 **不是同一个数**：差额由「两者皆计 / 仅 N1 / 仅 N2」三段
        逐条给出。
    """
    comp = real_composition(root, real)
    pure = comp["pure"]
    literal = comp["literal"]
    lit_names = {n for n, _ in literal}
    pure_names = {n for n, _, _ in pure}
    overlap = [p for p in pure if p[0] in lit_names]
    only_literal = [(n, r) for n, r in literal if n not in pure_names]
    only_pure = [p for p in pure if p[0] not in lit_names]
    print(f"gen_stub --check: 口径：上一行的「真实实现 N」= 构建成员内"
          f"**非生成文件**所定义的入口数（**含手写桩**）；"
          f"「桩 M」= 生成桩文件（哨兵 {STUB_MARK}）所覆盖的入口数")
    print(f"gen_stub --check: 真实实现构成：纯桩形态 {len(pure)} 个（N2）/ "
          f"真实现 {len(real) - len(pure)} 个（N-N2）")
    print(f"gen_stub --check: 手写文件内字面含 XF_NOT_IMPLEMENTED 的入口 "
          f"{len(literal)} 个（N1）")
    print(f"gen_stub --check: N1/N2 差值构成：同计 {len(overlap)} 个；"
          f"仅 N1（字面含哨兵但整体非桩形态 ⇒ 真实实现，哨兵出现在其"
          f"分支/标签里）{len(only_literal)} 个；仅 N2（纯桩形态但哨兵非 "
          f"XF_NOT_IMPLEMENTED）{len(only_pure)} 个")
    for name, rel in only_literal:
        print(f"  [构成] 仅 N1（真实实现，**不是桩**）：{name} ← {rel}")
    for name, rel, sent in pure:
        label = sent if sent is not None else "void 桩（无返回）"
        print(f"  [构成] 纯桩形态（N2）：{name} ← {rel}（哨兵 {label}）")


# =============================================================================
# 归属：一个入口属于哪个头 / 哪个 Stub.cpp
# =============================================================================
# =============================================================================
# 渲染
# =============================================================================
def wrap_box_field(name: str, text: str, sep: str = " ", width: int = 98) -> list:
    """渲染一个盒式头字段（`名称:` + 续行），按显示宽度折行。

    ⚠ `sep` 必须显式给出：`导出` 字段用顿号 `、` 连接符号串，而 `、` 两侧
      **没有空格**。若按空格切词，整串符号会变成"一个超长单词"，于是既不折行
      又直接触发 lint L003 行宽判红（生成器自己的产物让门禁判红，是最坏的
      交付形态——读者会怀疑门禁而不是怀疑生成器）。
    ⚠ 中文按 **2 列**计宽：`lint.py` 的 L003 用 `len()` 计数（中文算 1 列），
      而人工阅读与终端按列宽看，两者的余量必须同时留出，故折行按显示宽度算
      ——宁可短一点，不可让门禁判红。"""
    prefix = f" *  {name}:   "
    cont = " *          "
    lines: list = []
    cur = prefix
    toks = text.split(sep)
    # 分隔符**贴回每个 token 末尾**：`str.split` 会把分隔符吃掉，直接拼 token
    # 会得到 `XfStream_RegisterXfStream_Open` 这种连成一坨的导出清单——而它
    # 仍然"看着像对"，是最难被发现的一类生成缺陷。贴末尾（而非贴下一个 token
    # 开头）则保证折行后行首不会是孤立的顿号。
    pieces = [tok + (sep if i < len(toks) - 1 else "")
              for i, tok in enumerate(toks)]
    for i, piece in enumerate(pieces):
        joiner = "" if i == 0 or sep != " " else " "
        cand = cur + joiner + piece
        if i and disp_width(cand) > width:
            lines.append(cur)
            cur = cont + piece
        else:
            cur = cand
    lines.append(cur)
    return [ln.rstrip() for ln in lines]


def disp_width(s: str) -> int:
    """显示宽度：CJK 与全角标点按 2 列。"""
    return sum(2 if ord(ch) > 0x2E7F else 1 for ch in s)


def render_stub(h, stub_decls: list, entry_count: int,
                real_n: int = 0, gap_n: int = 0) -> str:
    """渲染一个头的桩文件全文（幂等：不含时间戳与绝对路径）。"""
    layer_dir = h.rel.parts[0]
    layer_cn = LAYER_CN[layer_dir]
    moddir = module_dir(h)
    inc_path = f"XF/{h.rel.as_posix()}"          # 编译期 include 路径
    doc_path = f"include/{inc_path}"             # 盒式头「依赖」用的仓库路径

    # ── 覆盖范围措辞：**部分摘桩**时不得再自称"全部入口"（那是事实错误）──
    # ⚠ 这不是措辞洁癖：桩文件的「职责 / 说明 / 变更」三处都会声明它覆盖了
    #   多少入口。一旦该头的部分入口被真实实现摘掉，桩文件仍写"全部 N 个
    #   入口"，则**同一份文件自证假账**——读者会以为该头还全无实现。
    #   `Mesh/Mesh.h`（9 声明 / 8 真实 / 1 桩）是第一个暴露该问题的头。
    # ⇒ 全量情形**逐字保留**原措辞（不制造无谓 diff），仅部分情形改用实数。
    full = len(stub_decls) == entry_count
    if full:
        duty = (f"骨架期桩实现：实现 {h.rel.stem}.h 全部入口，恒返回 "
                "XF_NOT_IMPLEMENTED 且不写出参")
        scope_note = f"**本文件实现 {h.rel.stem}.h 的全部 {entry_count} 个入口**"
        changelog = f"自动生成（覆盖 {entry_count} 个入口）"
    else:
        rest = []
        if real_n:
            rest.append(f"{real_n} 个已有真实实现")
        if gap_n:
            rest.append(f"{gap_n} 个因公共头契约缺口不生成桩")
        rest.append(f"本文件覆盖 {len(stub_decls)} 个待桩入口")
        duty = (f"骨架期桩实现：实现 {h.rel.stem}.h 的 {len(stub_decls)} 个待桩入口，"
                "恒返回 XF_NOT_IMPLEMENTED 且不写出参")
        scope_note = (f"**本文件实现 {h.rel.stem}.h 的 {len(stub_decls)} 个待桩入口**"
                      f"（该头共 {entry_count} 个入口：" + "、".join(rest) + "）")
        changelog = (f"自动生成（覆盖 {len(stub_decls)} 个待桩入口 / "
                     f"该头共 {entry_count} 个）")

    L: list = []
    a = L.append
    a("/*==============================================================================")
    a(" *  XF — 工业级 CAE 求解内核与引擎套件")
    a(" *------------------------------------------------------------------------------")
    a(f" *  文件:   src/{layer_dir}/{moddir}/Stub.cpp")
    a(f" *  模块:   {layer_dir.lower()}（L{h.layer} {layer_cn}） / "
      f"{moddir.lower()}（桩实现）")
    for ln in wrap_box_field("职责", duty):
        a(ln)
    a(" *  版权:   Copyright (c) 2026 XF Project, Apache-2.0")
    a(" *------------------------------------------------------------------------------")
    a(" *  说明:")
    for para in (
        scope_note + "：公共头与"
        "实现是**一份**契约，桩按头聚合，可让「头删了声明」这类漂移在 "
        "`--check` 里当场暴露，而不是散落在几十个手写文件里等人对账。",
        "**为什么是桩而不是「暂时返回 0」**：返回 XF_OK 并写出参（哪怕是全零）"
        "会让并行开发期出现「编译过、测试过、结果错」的假绿灯——而这类假绿灯"
        "往往在几十个批次之后才暴露，代价是整条时间线。故失败语义唯一："
        "**恒返回 XF_NOT_IMPLEMENTED，一个出参都不写**。",
        "**不写出参的理由**（两段式查询契约）：失败即「无此结果」，写 0 与"
        "「结果为空」不可区分，调用方无从分辨。",
    ):
        for ln in wrap_para(para):
            a(" *      " + ln)
        a(" *")
    a(" *------------------------------------------------------------------------------")
    a(f" *  依赖:   {layer_dir.lower()}/{moddir.lower()}、core/diag"
      f"（{doc_path}）")
    for ln in wrap_box_field("导出", "、".join(d.name for d in stub_decls),
                             sep="、"):
        a(ln)
    a(" *  不变量: 本文件所有可失败入口恒返回 XF_NOT_IMPLEMENTED 且**不写出参**")
    a(" *  线程:   immutable（桩期无状态）")
    a(" *------------------------------------------------------------------------------")
    a(" *  生成:   " + GEN_MARK + f"（自动生成，{GEN_VERSION}；**请勿手改**）")
    a(" *          改动入口请改公共头后重跑生成器，或改生成器本身")
    a(" *  变更:")
    a(f" *      2026-10-12  {GEN_VERSION}  {changelog}")
    a(" *============================================================================*/")

    a(f"// {STUB_MARK} 1 —— 哨兵行：`gen_stub.py --check` 据本行区分"
      "「生成的桩」与「真实实现」。**勿删**。")
    a(f'#include "{inc_path}"')
    a('#include "XF/Core/Diag.h"')
    a("")
    a("extern \"C\" {")
    a("")

    for d in stub_decls:
        a(wrap_signature(d.text))
        a("{")
        for ln in wrap_casts(d):
            a(ln)
        if d.is_void:
            # void 入口没有「状态码」可返回，桩期空操作是安全的：桩期无对象可
            # 释放、无资源可提交（与既有母本 `XfMesh_Destroy` 的处理一致）。
            a("    // void 入口：桩期无对象可释放，空操作")
        else:
            a(f"    return {stub_return(d)};")
        a("}")
        a("")

    a("}  // extern \"C\"")
    return "\n".join(L) + "\n"


def wrap_para(text: str, width: int = 90) -> list:
    """说明段折行：中文按 2 列计宽，**优先在空格处断**，超长单词才硬切。

    ⚠ 不能纯按字符断：`XF_NOT_IMPLEMENTED` 这类标识符被切成两行虽在注释里
      无害，但会让读者以为是两个不同的东西——门禁日志里尤其有害。"""
    lines: list = []
    cur = ""
    for token in text.split(" "):
        cand = cur + " " + token if cur else token
        if disp_width(cand) <= width:
            cur = cand
            continue
        if cur:
            lines.append(cur)
            cur = ""
        while disp_width(token) > width:
            lines.append(token[:width])
            token = token[width:]
        cur = token
    if cur:
        lines.append(cur)
    return lines


def wrap_casts(d: Decl) -> list:
    """把每个形参的 `(void)name;` 按母本风格打包折行（≤110 列）。"""
    items = [f"(void){p.name};" for p in d.params if p.name]
    if not items:
        return []
    lines: list = []
    cur = ""
    for it in items:
        cand = cur + " " + it if cur else it
        if cur and len(cand) > 110:
            lines.append("    " + cur)
            cur = it
        else:
            cur = cand
    lines.append("    " + cur)
    return lines


def stub_return_for(ret: str) -> str:
    """给定返回类型，返回**生成器会写出的桩返回语句**（桩形态判据的**同源**实现）。

    ⚠ 必须与 `stub_return` **逐字同源**：若「是不是桩」另用一套判据，
      披露出来的数字就不可复核——两套口径必然漂移（XF 纪律：口径唯一）。
    """
    r = ret.strip()
    if r == "XfStatus":
        return "XF_NOT_IMPLEMENTED"
    if r.endswith("*"):
        return '"NOT_IMPLEMENTED"'
    return "0"


def stub_return(d: Decl) -> str:
    """桩的返回值。**只有 XfStatus 入口能返回 XF_NOT_IMPLEMENTED**。

    ⚠ 非 XfStatus 返回值不能硬套状态码（类型都不同，编译不过）。这些入口返回
      **契约内的失败值**而不是"看起来成功"的值：判定型返回 0（假），文本型
      返回显式哨兵串。理由与 `00 篇 §8` 同一：宁可给调用方一个可分辨的失败，
      也不给一个能被误当成有效计算结果的数。"""
    return stub_return_for(d.ret)


def wrap_signature(text: str) -> str:
    """按行宽上限折行签名，续行对齐到左括号后（与既有母本风格一致）。

    ⚠ 折行必须发生在**顶层逗号**处：形参本身可能含嵌套括号（函数指针）或
      数组维度（`const double axis[3]`），按字符硬折会切出语法上非法的签名。
    ⚠ **收尾的 `)` 必须补回**。漏补的症状极隐蔽：文件仍能生成、能通过
      `--check`（它只比对文本），却**编译不过**；更糟的是括号不平衡会让
      下文若干个函数定义被解析成一条语句，于是 `--check` 反而报告
      "缺失的实现"——**门禁指向的错误与真正的成因隔了好几层**。
    """
    if len(text) <= 110:
        return text
    open_i = text.index("(")
    head = text[: open_i + 1]
    indent = " " * len(head)
    chunks = split_params(text[open_i + 1:-1])
    lines, cur = [], head
    for i, chunk in enumerate(chunks):
        piece = chunk + ("," if i < len(chunks) - 1 else "")
        cand = cur + ("" if i == 0 else " ") + piece
        if i and len(cur) > len(indent) and len(cand) > 110:
            lines.append(cur)
            cur = indent + piece
        else:
            cur = cand
    lines.append(cur)
    return "\n".join(lines) + ")"


# =============================================================================
# 主流程
# =============================================================================
@dataclass
class Header:
    rel: pathlib.PurePosixPath
    layer: int
    decls: list
    gaps: list = field(default_factory=list)
    aggregate: bool = False     # 伞头：进覆盖面，但**不产出桩文件**（无层 ⇒ 无镜像目录）


def collect_headers(inc: pathlib.Path) -> list:
    raw = {}
    for f in sorted(inc.rglob("*.h")):
        rel = f.relative_to(inc)
        if rel.as_posix() == UMBRELLA_REL:
            # 伞头：**单独收纳**，不按「层目录」过滤掉（它不在层号表内）。
            # ⚠ 伞头进覆盖面但**不产出桩文件**（见 `UMBRELLA_REL` 的处置说明）。
            raw[rel.as_posix()] = f.read_text(encoding="utf-8")
            continue
        if rel.parts[0] not in LAYERS:
            print(f"  gen_stub: 跳过 {rel.as_posix()}（层目录不在层号表内）",
                  file=sys.stderr)
            continue
        raw[rel.as_posix()] = f.read_text(encoding="utf-8")
    # 不透明类型要**跨头**判定：某个类型可能在本头只被按值使用、在另一头才有
    # 完整定义。故先把全部公共头读完再统一算。
    opaque = opaque_types(list(raw.values()))
    headers = []
    for rel, text in raw.items():
        decls, gaps = parse_decls(text, opaque)
        headers.append(Header(rel=pathlib.PurePosixPath(rel),
                              layer=LAYERS.get(rel.split("/")[0], -1),
                              decls=decls, gaps=gaps,
                              aggregate=(rel == UMBRELLA_REL)))
    return headers


def target_path(root: pathlib.Path, h: Header) -> pathlib.Path:
    return root / "src" / h.rel.parts[0] / module_dir(h) / "Stub.cpp"


def writable(path: pathlib.Path) -> bool:
    """目标路径可写吗？——**已存在但不是本生成器产物时，一律拒绝覆盖**。

    ⚠ 这条不是洁癖，是一次真实事故：早期版本把 `Mesh/Mesh.h` 映射到既有的
      `src/Mesh/Data/Stub.cpp`，于是某次公共头新增入口后，生成器把那份
      **手写**文件整体覆盖，`XfElem_AskInfo` 的真实单元族表（23 族编译期
      常量）被静默删除。症状出现在很久之后：单元库/IO/后处理突然链接到桩。
      ⇒ 规则：**生成器只刷新带自己哨兵的文件**；撞上手写文件时报错并停下，
        绝不"顺手覆盖"。
    """
    return not path.exists() or is_generated(path)


def render_all(root: pathlib.Path, headers: list) -> tuple:
    """返回 ({目标路径: (文件全文, 桩入口名列表)}, 重复声明名集合, 冲突路径集)。

    ⚠ 跨头去重是硬需求：同一入口被两个头各声明一次时，若两边都出桩，就是
      链接期 "multiple definition"。去重规则是**按排序后的头序取首次**
      （`headers` 已排序），故结果与文件系统遍历顺序无关，幂等成立。
      重复本身也报出来——那通常是公共头的契约重叠，值得看见一次。"""
    real = real_implementations(root / "src")
    out: dict = {}
    seen: set = set()
    dupes: set = set()
    conflicts: set = set()
    for h in headers:
        if h.aggregate:
            # 伞头：**不产出桩文件**（伞头无层 ⇒ 无「头目录镜像」位置 ⇒ 生成
            # `src/XF/XF/Stub.cpp` 会造出一个**不在层号表内的新目录**）。
            # 它的入口照样进入覆盖面：由 `run()` 的「缺失的实现」判据点名，
            # 并由伞头披露行显式报出（**不静默忽略**）。
            continue
        stubs: list = []
        for d in h.decls:
            if d.name in real or d.gap:
                continue          # 契约缺口：无法定义，不生成桩（如实报出）
            if d.name in seen:
                dupes.add(d.name)
                continue
            seen.add(d.name)
            stubs.append(d)
        if not stubs:
            continue
        path = target_path(root, h)
        if not writable(path):
            conflicts.add(path)
            continue
        real_n = sum(1 for d in h.decls if d.name in real)
        gap_n = sum(1 for d in h.decls if d.gap)
        out[path] = (render_stub(h, stubs, len(h.decls), real_n, gap_n),
                     [d.name for d in stubs])
    return out, dupes, conflicts


def report(root: pathlib.Path, headers: list) -> int:
    """逐头打印「声明数 / 已有真实实现 / 待桩数 / 目标文件」（交付清单用）。

    ⚠ 报告必须打印**扫描基数**：XF 有一条硬纪律——门禁输出基数为 0 时一律
      判红，因为"什么都没检查却显示通过"是最恶劣的假绿（`24 篇 §8.2`）。"""
    wanted, _, conflicts = render_all(root, headers)
    real = real_implementations(root / "src")
    files = 0
    for h in headers:
        done = [d for d in h.decls if d.name in real]
        todo = [d for d in h.decls if d.name not in real]
        if h.aggregate:
            print(f"  {h.rel.as_posix():<34} 声明 {len(h.decls):>3} / "
                  f"真实 {len(done):>3} / 待实现 {len(todo):>3}  → "
                  f"（伞头：进覆盖面，**不产出桩文件**）")
            continue
        path = target_path(root, h)
        mark = "—" if not todo else path.relative_to(root).as_posix()
        if todo:
            files += 1
            if not writable(path):
                mark += "  ← 手写文件，生成器拒绝覆盖"
        print(f"  {h.rel.as_posix():<34} 声明 {len(h.decls):>3} / "
              f"真实 {len(done):>3} / 桩 {len(todo):>3}  → {mark}")
    print(f"gen_stub --report: 公共头 {len(headers)} 个；"
          f"待桩文件 {files} 个；真实实现 {len(real)} 个；"
          f"覆盖冲突 {len(conflicts)} 个")
    return 0 if headers else 1


def run(root: pathlib.Path, check: bool, strict_gaps: bool = False) -> int:
    inc = root / "include" / "XF"
    if not inc.is_dir():
        print(f"gen_stub: 公共头目录不存在：{inc}", file=sys.stderr)
        return 2
    headers = collect_headers(inc)
    if not headers:
        print("gen_stub: 公共头基数为 0 —— 未解析任何头（门禁假绿，判红）",
              file=sys.stderr)
        return 1

    try:
        wanted, dupes, conflicts = render_all(root, headers)
    except BuildManifestError as exc:
        print(f"gen_stub: {exc}", file=sys.stderr)
        print("  => build members unknown => no file written, gate RED.",
              file=sys.stderr)
        return 2
    declared = {d.name for h in headers for d in h.decls}
    total_entries = sum(len(h.decls) for h in headers)
    real = real_implementations(root / "src")
    stubbed = sum(len(names) for _, names in wanted.values())

    # ── 伞头披露（**显式**，不静默）：伞头进覆盖面，但**不产出桩文件** ─────
    # ⚠ 声明归属表：用于「缺失的实现」的报错点名**声明在哪个头**（伞头的
    #   未实现入口据此单独点名 ⇒ 不得静默忽略）。
    decl_owner: dict = {}
    for h in headers:
        for d in h.decls:
            decl_owner.setdefault(d.name, h.rel.as_posix())
    _prefix = "gen_stub --check: " if check else "gen_stub: "
    for h in [x for x in headers if x.aggregate]:
        _todo = sorted(d.name for d in h.decls if d.name not in real)
        print(f"{_prefix}伞头 {h.rel.as_posix()}：{len(h.decls)} 个入口**进入覆盖面**；"
              f"已实现 {len(h.decls) - len(_todo)} 个 / 待实现 {len(_todo)} 个；"
              f"**伞头不产出桩文件**（伞头无层 ⇒ 无「头目录镜像」位置）"
              + (f"；待实现入口：{'、'.join(_todo)}"
                 f"（须在层内公共头声明并随该层实现，或补上真实实现）"
                 if _todo else ""))

    if not check:
        changed, stale = 0, []
        for path, (text, _) in sorted(wanted.items()):
            old = path.read_text(encoding="utf-8") if path.exists() else None
            if old != text:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding="utf-8", newline="\n")
                changed += 1
                print(f"  写入 {path.relative_to(root).as_posix()}")
        for f in sorted((root / "src").rglob("Stub.cpp")):
            if is_generated(f) and f not in wanted:
                stale.append(f)
                f.unlink()
                print(f"  删除 {f.relative_to(root).as_posix()}"
                      "（对应的公共头已无待桩入口）")
        for name in sorted(dupes):
            print(f"  提示：{name} 被多个公共头声明，已按头序只生成一次")
        for path in sorted(conflicts):
            print(f"  拒绝覆盖 {path.relative_to(root).as_posix()}"
                  "（已存在且非本生成器产物——手写文件不被覆盖）",
                  file=sys.stderr)
        print(f"gen_stub: 公共头 {len(headers)} 个 / 入口 {total_entries} 个"
              f"；真实实现 {len(real)} 个 / 桩 {stubbed} 个；"
              f"写入 {changed} 个、删除 {len(stale)} 个；"
              f"覆盖冲突 {len(conflicts)} 个")
        return 1 if conflicts else 0

    # ── --check：桩与头不同步即判红；缺失与多余都要点名 ──────────────────
    # ⚠ **两类问题必须分开**：
    #   ① 桩同步问题（`sync_problems`）——G11 的判红项，责任方是本组；
    #   ② 公共头契约缺口（`gaps`）——不透明类型按值传递，**永远无法定义**，
    #      责任方是头文件组，修复路径与①完全不同。
    #   两者混在同一个退出码里，G11 会因为一件本组无法修复的事长期红——而
    #   **假红会让门禁被整体忽略**（`24 篇 §8`）。故默认②只告警并给出修复
    #   方式，`--strict-gaps` 供项目负责人一键升级为判红。
    sync_problems: list = []
    gaps: list = []
    generated = generated_definitions(root / "src")
    have = set(real) | set(generated)
    gap_names: set = set()
    for h in headers:
        for name, reason in h.gaps:
            if name in have:
                continue          # 已有实现，不是缺口
            gap_names.add(name)
            gaps.append(f"契约缺口 {name}（{h.rel.as_posix()}）：{reason}"
                        " —— 公共头须改为按指针传递不透明类型")
    for path, (text, names) in sorted(wanted.items()):
        rel = path.relative_to(root).as_posix()
        if not path.exists():
            sync_problems.append(
                f"缺失的桩文件 {rel}（本应含 {len(names)} 个入口的桩："
                + "、".join(names) + "）")
        elif path.read_text(encoding="utf-8") != text:
            sync_problems.append(f"桩与头不同步 {rel}（公共头已变，请重跑生成器）")
    for path in sorted(conflicts):
        sync_problems.append(f"覆盖冲突 {path.relative_to(root).as_posix()}"
                             "（目标已存在且非生成物；请改用手写实现或换目录名）")
    for f in sorted((root / "src").rglob("Stub.cpp")):
        if is_generated(f) and f not in wanted:
            sync_problems.append(f"多余的桩 {f.relative_to(root).as_posix()}"
                                 "（公共头已无待桩入口，本文件应删除）")
    for name in sorted(set(generated) - declared - set(real)):
        sync_problems.append(f"多余的桩函数 {name}（公共头已无该声明）")
    for name in sorted(declared - have - gap_names):
        extra = ""
        if decl_owner.get(name) == UMBRELLA_REL:
            extra = ("；**伞头声明**（伞头不产出桩文件 ⇒ 该入口须在层内公共头"
                     "声明并随该层实现，或补上真实实现）")
        sync_problems.append(
            f"缺失的实现 {name}（公共头有声明、无真实实现、也无桩）{extra}")
    for p in sync_problems:
        print(f"  {p}")
    for p in gaps:
        print(f"  [告警·非判红项] {p}")
    print(f"gen_stub --check: 公共头 {len(headers)} 个 / 入口 {total_entries} 个"
          f"；真实实现 {len(real)} 个 / 桩 {stubbed} 个")
    print(f"gen_stub --check: 桩同步问题 {len(sync_problems)} 处"
          f"；公共头契约缺口 {len(gaps)} 处"
          + ("（--strict-gaps：已按判红处理）" if strict_gaps else "（默认只告警）"))
    # ── 构成披露（**只增行**：不改上面任何一行、不改退出码语义）────────────
    report_real_composition(root, real)
    if gaps and not strict_gaps:
        print("  ⚠ 上述契约缺口是**公共头缺陷**（不透明类型按值传递 ⇒ 无法定义），"
              "责任方是头文件组；", file=sys.stderr)
        print("    修复方式：把形参改为指针传递。G11 只判「桩与头同步」，故不判红；"
              "加 --strict-gaps 可将其一并判红。", file=sys.stderr)
    return 1 if (sync_problems or (gaps and strict_gaps)) else 0


# =============================================================================
# 量具自检（阳性对照 + 阴性对照）
# =============================================================================
# ⚠ 走**真实 CLI 路径**（子进程跑本脚本自身），与 `tools/unimplscan.py
#   --selftest` / `tools/orphan_src.py --selftest` 同款 ⇒ 判据不靠
#   「直接调函数」蒙混。
# ⚠ 沙箱只落**系统临时目录**；**不写仓内任何受管基线**（`docs/ABI/`、
#   `docs/BENCH/` 一律不碰）。

# ── 夹具：最小样本「宏体后紧跟声明 / 函数定义」 ─────────────────────────
# ⚠ 形态逐字照抄真树里出问题的那类（`include/XF/Core/Diag.h` 的
#   `#define XF_DIAG_TEXT(rec, ...)` + 其后的 `XfDiag_FillText` 声明）：
#   宏体**跨行**（行尾 `\` 续行）且**无分号** ⇒ 修复前把声明/定义粘走。
_FIX_HEADER = (
    "#ifndef XF_FIXTURE_H\n"
    "#define XF_FIXTURE_H\n"
    "\n"
    "#define XF_FIXTURE_TEXT(rec, ...)                                            \\\n"
    "    (XfFixture_FillText((rec)->text, sizeof((rec)->text), __VA_ARGS__))\n"
    "\n"
    "int32_t XfFixture_FillText(char* buf, int32_t cap, const char* fmt, ...);\n"
    "\n"
    "int32_t XfFixture_Plain(int32_t v);\n"
    "\n"
    "int32_t XfFixture_Src(int32_t v);\n"
    "\n"
    "#endif /* XF_FIXTURE_H */\n"
)

# ⚠ 源路径夹具：`XfFixture_Plain` 的**定义**被宏体粘住（头路径侧被粘的是
#   `XfFixture_FillText` 的**声明**）⇒ 旧口径认不出这个真实实现 ⇒ 生成器
#   会给**已实现**的入口再出一份桩 ⇒ 链接期 multiple definition。
#   `XfFixture_Src` 是**正常**声明 + **正常**定义 ⇒ 阴性对照（两种口径下
#   都不得被判成待桩 ⇒ 证明对照不是恒真）。
_FIX_SOURCE = (
    "#define XF_FIXTURE_SHIFT(x)                                                  \\\n"
    "    ((x) + 1)\n"
    "\n"
    "int32_t XfFixture_Plain(int32_t v)\n"
    "{\n"
    "    return XF_FIXTURE_SHIFT(v);\n"
    "}\n"
    "\n"
    "int32_t XfFixture_Src(int32_t v)\n"
    "{\n"
    "    return v;\n"
    "}\n"
)

# 伞头夹具：伞头声明了一个**未实现**的入口（⇒ 必须被显式报出，不得静默忽略）
_FIX_UMBRELLA = (
    "#ifndef XF_XF_H\n"
    "#define XF_XF_H\n"
    "\n"
    "#ifdef __cplusplus\n"
    "extern \"C\" {\n"
    "#endif\n"
    "\n"
    "int32_t XfFixture_Version(void);\n"
    "\n"
    "#ifdef __cplusplus\n"
    "}\n"
    "#endif\n"
    "\n"
    "#endif /* XF_XF_H */\n"
)

# 层内头夹具（伞头沙箱用）：声明一个未实现入口 ⇒ 应当**照常**产出层内桩
_FIX_LAYER_HEADER = (
    "#ifndef XF_FIXTURE_LAYER_H\n"
    "#define XF_FIXTURE_LAYER_H\n"
    "\n"
    "int32_t XfFixture_Layer(int32_t v);\n"
    "\n"
    "#endif /* XF_FIXTURE_LAYER_H */\n"
)

_FIX_LAYER_SOURCE = (
    "int32_t XfFixture_Other(int32_t v)\n"
    "{\n"
    "    return v;\n"
    "}\n"
)


def _selftest_sandbox(base: pathlib.Path, umbrella: bool = False) -> pathlib.Path:
    """造一份最小树（沙箱只落系统临时目录）。

    ⚠ 夹具必须让 `built_sources()` 读得出构建成员，否则 `run()` 走
      `BuildManifestError` 分支（rc=2）⇒ 断言全部落空、看不出是判据问题。
    """
    (base / "include" / "XF" / "Core").mkdir(parents=True, exist_ok=True)
    (base / "src" / "Core").mkdir(parents=True, exist_ok=True)
    (base / "include" / "XF" / "Core" / "Fixture.h").write_text(
        _FIX_HEADER, encoding="utf-8")
    (base / "src" / "Core" / "Fixture.cpp").write_text(
        _FIX_SOURCE, encoding="utf-8")
    (base / "src" / "CMakeLists.txt").write_text(
        "Core/Fixture.cpp\n", encoding="utf-8")
    if umbrella:
        (base / "include" / "XF" / "XF.h").write_text(
            _FIX_UMBRELLA, encoding="utf-8")
        (base / "include" / "XF" / "Core" / "Layer.h").write_text(
            _FIX_LAYER_HEADER, encoding="utf-8")
        (base / "src" / "Core" / "Layer.cpp").write_text(
            _FIX_LAYER_SOURCE, encoding="utf-8")
        (base / "src" / "CMakeLists.txt").write_text(
            "Core/Fixture.cpp\nCore/Layer.cpp\n", encoding="utf-8")
    return base


def selftest(root: pathlib.Path) -> int:
    """量具自检：**阳性对照**（宏体后紧跟声明/定义 ⇒ 必须认得出）
    + **阴性对照**（修复前的旧口径 ⇒ 必须认不出 ⇒ 证明对照有判别力）。

    ⚠ 走**真实 CLI 路径**（子进程跑本脚本自身）⇒ 判据不靠「直接调函数」
      蒙混；旧口径用 `--legacy-pp` 走**同一条 CLI 路径**（不是另写一份
      模拟器）⇒ 对照公平。
    ⚠ 沙箱只落**系统临时目录**；**不写仓内任何受管基线**。
    """
    import shutil
    import subprocess
    import tempfile

    results: list = []

    def check(name: str, ok: bool, detail: str) -> None:
        results.append((name, ok, detail))
        print(f"[selftest] {'✔' if ok else '✘'}  {name}：{detail}")

    def cli(base: pathlib.Path, extra: list = ()) -> tuple[int, str]:
        cmd = [sys.executable, str(pathlib.Path(__file__).resolve()),
               "--root", str(base)] + list(extra)
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              encoding="utf-8", errors="replace")
        return proc.returncode, (proc.stdout or "") + (proc.stderr or "")

    def stub_names(out: str) -> list:
        """从「缺失的桩文件 …（本应含 N 个入口的桩：a、b）」里取出入口名。

        ⚠ 取**待桩名单**而不是「缺失的实现」名单：待桩名单 = 「头有声明
          **且** 当前没有真实实现」的入口 ⇒ **已实现却被漏认**的入口正好
          落在这里（那正是 multiple definition 的来源）。
        """
        names: list = []
        for m in re.finditer(r"缺失的桩文件[^\n]*（本应含 \d+ 个入口的桩：([^）]*)）",
                             out):
            names += [s for s in m.group(1).split("、") if s]
        return names

    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf-genstub-selftest-"))
    try:
        # ① **旧口径（修复前）**：宏体后的声明**认不出** ⇒ 阳性对照有判别力
        rc_old, out_old = cli(_selftest_sandbox(tmp / "old"),
                              ["--check", "--legacy-pp"])
        old_stubs = stub_names(out_old)
        check("① 旧口径判红（头路径 · 阳性对照的判别力）",
              "XfFixture_FillText" not in out_old and "XfFixture_Plain" in out_old,
              f"旧口径**漏认** XfFixture_FillText（宏体粘连）；"
              f"同一夹具里的普通声明 XfFixture_Plain 仍认得出 ⇒ 对照不是恒真"
              f"（rc={rc_old}）")

        # ② **新口径**：同一夹具 ⇒ 必须认得出
        rc_new, out_new = cli(_selftest_sandbox(tmp / "new"), ["--check"])
        new_stubs = stub_names(out_new)
        check("② 新口径判绿（头路径）",
              "缺失的实现 XfFixture_FillText" in out_new,
              f"新口径**认出** XfFixture_FillText（宏体不再粘连）；"
              f"待桩名单 = {new_stubs}（rc={rc_new}）")

        # ③ **旧口径在源路径上也漏认真实实现** ⇒ 生成器会给**已实现**的入口
        #    再出一份桩 ⇒ 链接期 multiple definition（修前事故形态）
        check("③ 旧口径漏认真实实现（源路径）",
              "XfFixture_Plain" in old_stubs and "真实实现 1 个" in out_old,
              f"旧口径把**已实现**的 XfFixture_Plain 判成待桩（待桩名单 = "
              f"{old_stubs}）⇒ 会再出一份桩 ⇒ 链接期 multiple definition")

        # ④ **新口径在源路径上认得出真实实现** ⇒ 不再误报、也不再多出桩
        check("④ 新口径认出真实实现（源路径）",
              "XfFixture_Plain" not in new_stubs and "真实实现 2 个" in out_new,
              f"新口径认出 XfFixture_Plain 的真实实现（待桩名单 = {new_stubs}，"
              f"真实实现 2 个）⇒ 不再多出桩（rc={rc_new}）")

        # ⑤ 阴性对照：**正常**声明 + **正常**定义 ⇒ 两种口径下都不得被判成
        #    待桩（证明上面几条不是恒真）
        check("⑤ 阴性对照（正常声明/定义不受影响）",
              "XfFixture_Src" not in old_stubs and "XfFixture_Src" not in new_stubs,
              f"正常实现 XfFixture_Src 在两种口径下都不被判成待桩"
              f"（旧 {old_stubs} / 新 {new_stubs}）")

        # ⑥ 伞头：进入覆盖面 **且** 未实现的入口被**显式报出**（不静默忽略）
        rc_umb, out_umb = cli(_selftest_sandbox(tmp / "umb", umbrella=True),
                              ["--check"])
        check("⑥ 伞头进入覆盖面并显式报出未实现入口",
              "XfFixture_Version" in out_umb and "伞头" in out_umb,
              f"伞头入口 XfFixture_Version 被显式点名（rc={rc_umb}）")

        # ⑦ 伞头**不得**产出桩文件（无层 ⇒ 无「头目录镜像」位置）
        gen_base = _selftest_sandbox(tmp / "gen", umbrella=True)
        rc_gen, out_gen = cli(gen_base)
        src_root = gen_base / "src"
        stray = sorted(p.relative_to(gen_base).as_posix()
                       for p in src_root.rglob("*")
                       if p.is_file()
                       and any(part.upper().startswith("XF")
                               for part in p.relative_to(src_root).parts[:-1]))
        layer_stub = src_root / "Core" / "Layer" / "Stub.cpp"
        check("⑦ 伞头不产出桩文件（层内头照常产出）",
              not stray and layer_stub.is_file(),
              f"无 src/XF*/ 桩文件（stray={stray}）；层内头仍产出 "
              f"{layer_stub.relative_to(gen_base).as_posix()}（rc={rc_gen}）")

        # ⑧ **树级集合相等**：gen_stub 入口集合 == unimplscan 入口集合
        #    ⚠ **集合相等**（不是计数相等）：两个方向的差集都**打印出来**，
        #      空差集本身也要有输出（不能只报一个布尔值）。
        inc = root / "include" / "XF"
        us_path = root / "tools" / "unimplscan.py"
        if not inc.is_dir() or not us_path.is_file():
            check("⑧ 集合相等（gen_stub ↔ unimplscan）", False,
                  f"判据前提缺失：{inc.as_posix()} 或 {us_path.as_posix()} 不存在")
        else:
            spec = importlib.util.spec_from_file_location(
                "xf_selftest_unimplscan", us_path)
            us = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(us)
            gs_names = {d.name for h in collect_headers(inc) for d in h.decls}
            us_names = us.collect_entries(inc)
            only_gs = sorted(gs_names - us_names)
            only_us = sorted(us_names - gs_names)
            print(f"[selftest]   gen_stub 入口 {len(gs_names)} 个 / "
                  f"unimplscan 入口 {len(us_names)} 个")
            print(f"[selftest]   差集 gen_stub - unimplscan = {only_gs}"
                  f"（{len(only_gs)} 个）")
            print(f"[selftest]   差集 unimplscan - gen_stub = {only_us}"
                  f"（{len(only_us)} 个）")
            check("⑧ 集合相等（gen_stub ↔ unimplscan）",
                  not only_gs and not only_us,
                  f"两向差集均为空（gen_stub {len(gs_names)} / "
                  f"unimplscan {len(us_names)}）")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    failed = sum(1 for _, ok, _ in results if not ok)
    print(f"[selftest] 合计 {len(results)} 项，失败 {failed}")
    return 1 if failed else 0


def main() -> int:
    global _PP_MODE
    ap = argparse.ArgumentParser(
        description="XF G11：按公共头生成骨架期桩（恒返回 XF_NOT_IMPLEMENTED）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true",
                    help="只校验不写盘：桩与头不同步则返回非 0")
    ap.add_argument("--report", action="store_true",
                    help="逐头打印声明/真实实现/待桩清单（只读）")
    ap.add_argument("--dry-run", action="store_true", help="等同 --check")
    ap.add_argument("--strict-gaps", action="store_true",
                    help="把「公共头契约缺口」也按判红处理（默认只告警）")
    ap.add_argument("--legacy-pp", action="store_true",
                    help="**修复前的旧口径**（预处理指令只丢首行 ⇒ 宏体把其后的"
                         "声明/定义粘走 ⇒ 覆盖面更小）——**不得**用于门禁；"
                         "仅供 `--selftest` 做对照")
    ap.add_argument("--selftest", action="store_true",
                    help="量具自检：阳性对照（宏体后紧跟声明/定义 ⇒ 必须认得出）"
                         "+ 阴性对照（修复前旧口径 ⇒ 必须认不出）"
                         "+ 伞头处置 + gen_stub↔unimplscan 集合相等")
    args = ap.parse_args()
    root = pathlib.Path(args.root).resolve()
    if args.selftest:
        # ⚠ 自检的**树级**对照（第 ⑧ 项）固定用**现行口径**；旧口径只由自检
        #   自己 spawn 的子进程显式带 `--legacy-pp` 触发 ⇒ 两种口径永远可比。
        err = selftest_root_error(root)
        if err:
            print(err, file=sys.stderr)
            return 2
        return selftest(root)
    if args.legacy_pp:
        _PP_MODE = "legacy"
        print("gen_stub: ⚠ **旧口径**（预处理指令只丢首行）——覆盖面比修复前小，"
              "**不得**用于门禁；仅供自检对照。", file=sys.stderr)
    if args.report:
        inc = root / "include" / "XF"
        headers = collect_headers(inc) if inc.is_dir() else []
        return report(root, headers)
    if args.dry_run:
        args.check = True
    return run(root, args.check, args.strict_gaps)


# ── `--root` 前置校验（**只**服务于 `--selftest` 分支）─────────────────────
# ⚠ **为什么放在 `main()` 之后**：本文件的行号被 `docs/DEFECTS/**` 与
#   `tests/CMakeLists.txt` 引用（如 `gen_stub.py:1603-1611` ⇒ `selftest(root)`）
#   ⇒ ⇒ 新增代码必须落在**最后一行引用之后**（XF 纪律：行号是移动靶）。
def selftest_root_error(root: pathlib.Path) -> str:
    """`--root` 前置校验（返回空串 = 通过；否则返回**明确**的报错文案）。

    ⚠ **为什么要有这一道**（裁定 235 · 批 2）：`--selftest` 缺 `--root` 时，
      旧行为报的是「判据前提缺失」/ 桩数对不上 ⇒ **像真缺陷** ⇒ 归因极易
      误判（实测踩到：ctest 的默认工作目录是 `build/dev/tests` ⇒ `root`
      落到那里）。⇒ ⇒ 改成明确报「`--root` 未给或给错」。
      ⚠ **不是**放宽判据：判据一字未动，只是**症状**说真话。
    """
    if (root / "include" / "XF").is_dir():
        return ""
    return ("gen_stub: ✘ `--root` 未给或给错："
            f"{root} 不是仓库根（缺 include/XF）⇒ 本自检不成立"
            "（这不是真缺陷：请显式给 `--root <仓库根>`）")


if __name__ == "__main__":
    sys.exit(main())
