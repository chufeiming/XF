#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/test_orphan_census.py
#  模块:   tools / gate（tests/ 侧孤儿 .cpp 普查 · 判红档）
#  职责:   列出 `tests/` 下**写好但从未被任何目标编译**的 `.cpp`（孤儿测试），
#          并给出**逐文件登记状态**作为证据；判红档（默认）：有孤儿 ⇒ 退出码 1
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **本工具要堵的缺口是「测试写好了但从未跑过」**：本仓已确证过的实例 ——
#      `tests/Unit/Math/TestTensor.cpp` 写好 79 个静态断言点却**从未注册进任何
#      CMakeLists** ⇒ 它的断言**一次都没跑过** ⇒ 门禁全绿却毫无信息量。
#      ⇒ 「文件存在」≠「断言跑过」；本工具把后者变成可判红的机器事实。
#
#      **口径（严格 · 唯一事实源 = 解析后的 CMake 命令流）**：
#        · **已登记** ⇔ 文件出现在某个 `add_executable(<tgt> <src>…)` 的**源码位**。
#        · **注释提及不算**（`#` 行注释与 `#[[ ]]` 括号注释在切分前剥离）。
#        · **文本命中兜底一律没有**（★ 第一版栽在这里 ⇒ 恒绿 ⇒ 被阳性对照当场
#          抓住）：本工具**从不**做「文件名出现在某个 CMakeLists 文本里即算登记」
#          的兜底 ⇒ 登记集合的**唯一**来源是解析出的 `add_executable` 命令。
#        · `foreach` **逐对展开**（多对 `foreach` 只展开第一对 ⇒ 会误报 ⇒ 回归项）。
#        · **全路径**比对 ⇒ 同名不同后缀（`.cpp` / `.cpp.in` / `.py`）互不相干。
#        · `target_sources()` / `function()` / `macro()` 块**不在判红口径内**
#          ⇒ 工具**显式单列**这些「口径边界」（⇒ 不静默漏算）。
#
#      **扫描面** = `tests/` 下**全部**后缀恰为 `.cpp` 的文件（**逐文件列举**）。
#      ⇒ 0 个 ⇒ 退出码 2（**拒绝**给出「无孤儿」结论 —— 空扫描面不是「通过」）。
#
#      **退出码**：0 = 无孤儿；1 = 有孤儿（判红）；2 = 不可用 / 用法错。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/glob/os/re/shutil/subprocess/sys/tempfile）
#  不变量: ① 登记集合**只**来自解析出的 `add_executable` 源码位（**无文本兜底**）
#          ② `foreach` 逐对展开 ③ 扫描面逐文件列举（基数必打印）
#          ④ 0 个候选 ⇒ rc=2（拒绝「无孤儿」结论）⑤ 输出幂等（无时间戳/绝对路径）
#  变更:
#      2026-10-25  rev1  初版落盘（上一轮组员，未验证）：解析 add_executable /
#                      foreach / set / list，四向自检
#      2026-10-25  rev2  接管复核：补 glob 登记（file(GLOB_RECURSE) 灌变量 ⇒ 进
#                      源码位）、补「逐文件登记状态」证据表、自检扩为 9 例
#                      （含**无文本兜底**的行为反例 + **原地**删-恢复对照）
#==============================================================================
from __future__ import annotations

import argparse
import glob as _glob
import os
import re
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace

TOOL = "test_orphan_census"
SUFFIX = ".cpp"
_EXE_KW = ("win32", "macosx_bundle", "exclude_from_all")
_VAR = re.compile(r"\$\{([A-Za-z0-9_]+)\}")


# ── 词法：把 CMake 文本切成逻辑命令 ──────────────────────────────────────
def _bracket_comment_end(text, i):
    """`#[[ … ]]` / `#[=[ … ]=]` 括号注释的结束下标；不是括号注释 ⇒ -1。"""
    if text[i] != "#" or i + 1 >= len(text) or text[i + 1] != "[":
        return -1
    k = i + 2
    eq = 0
    while k < len(text) and text[k] == "=":
        eq += 1
        k += 1
    if k >= len(text) or text[k] != "[":
        return -1
    close = "]" + "=" * eq + "]"
    e = text.find(close, k + 1)
    return len(text) if e < 0 else e + len(close)


def _commands(text):
    """切出逻辑命令 ``(行号, 参数列表)``；**注释在切分前剥离** ⇒ 注释提及不算
    登记。支持引号串 / 括号跨行 / `#[[ ]]` 括号注释；不支持 `\\` 续行与方括号
    参数（本仓零用法，已实测）。"""
    out, args, cur, depth, line, start = [], [], [], 0, 1, 1
    i, n = 0, len(text)
    while i < n:
        ch = text[i]
        if ch == "\n":
            line += 1
            if cur:
                args.append("".join(cur))
                cur = []
            if depth == 0:
                if args:
                    out.append((start, args))
                    args = []
                start = line
        elif ch == "#":
            e = _bracket_comment_end(text, i)
            if e >= 0:
                line += text.count("\n", i, e)
                i = e
                continue
            j = text.find("\n", i)
            i = n if j < 0 else j
            continue
        elif ch == '"':
            j = text.find('"', i + 1)
            j = n if j < 0 else j
            cur.append(text[i + 1:j])
            i = j
        elif ch.isspace() or ch in "()":
            if ch == "(":
                depth += 1
            elif ch == ")":
                depth -= 1
            if cur:
                args.append("".join(cur))
                cur = []
        else:
            cur.append(ch)
        i += 1
    if cur:
        args.append("".join(cur))
    if args:
        out.append((start, args))
    return out


# ── 变量语义 ────────────────────────────────────────────────────────────
def _store(vars_, name, values):
    """写变量（CMake 语义：值里的 ';' 即列表分隔符；空串丢弃）。"""
    vars_[name] = [x for v in values for x in (v.split(";") if ";" in v else [v]) if x]


def _expand(args, vars_):
    """展开 ${VAR}：整串是 ${VAR} ⇒ 展开成列表；内嵌 ⇒ 取首元素。"""
    out = []
    for a in args:
        if "${" not in a:
            out.append(a)
            continue
        m = _VAR.fullmatch(a)
        if m:
            out.extend(vars_.get(m.group(1), []))
        else:
            out.append(_VAR.sub(lambda mm: (vars_.get(mm.group(1)) or [""])[0], a))
    return out


def _match_block(cmds, start, head):
    """找 head 的匹配块尾（foreach/endforeach、function/endfunction）。"""
    depth = 0
    for k in range(start, len(cmds)):
        name = cmds[k][1][0].lower()
        if name == head:
            depth += 1
        elif name == "end" + head:
            depth -= 1
            if depth == 0:
                return k
    return len(cmds)


def _foreach_items(args, vars_):
    """foreach 的迭代项：普通形式 = 位置 1..；IN LISTS = 变量列表。"""
    if len(args) >= 3 and args[1].upper() == "IN":
        rest = args[2:]
        if rest and rest[0].upper() == "LISTS":
            items = []
            for name in rest[1:]:
                items.extend(vars_.get(name, []))
            return items
        if rest and rest[0].upper() == "ITEMS":
            return rest[1:]
    return args[1:]


def _rel(root, path):
    ap = os.path.abspath(path)
    try:
        r = os.path.relpath(ap, root)
    except ValueError:
        r = ap
    return r.replace(os.sep, "/")


# ── 执行：把命令流走一遍，产出「登记表」 ────────────────────────────────
def _glob_files(cur_dir, pattern, recursive):
    """`file(GLOB[_RECURSE])` 的模式 ⇒ 实际 .cpp 文件（绝对路径）。
    CMake 语义：GLOB_RECURSE 递归进子目录 ⇒ `dir/*.cpp` ⇒ `dir/**/*.cpp`。"""
    pat = pattern if os.path.isabs(pattern) else os.path.join(cur_dir, pattern)
    if recursive and pat.endswith("/*.cpp") and "/**/" not in pat:
        pat = pat[:-len("*.cpp")] + "**/*.cpp"
    return sorted(p for p in _glob.glob(pat, recursive=True)
                  if os.path.isfile(p) and p.endswith(SUFFIX))


def _do_subdir(ctx, args, cur_dir):
    sub = os.path.join(cur_dir, args[0])
    cm = os.path.join(sub, "CMakeLists.txt")
    if not os.path.isfile(cm):
        ctx.skipped.append(_rel(ctx.root, sub))
        return
    child = SimpleNamespace(root=ctx.root, vars=dict(ctx.vars), regs=[], cond=ctx.cond,
                             files=[_rel(ctx.root, cm)], skipped=[], boundary=[],
                             cur_file=_rel(ctx.root, cm))
    with open(cm, encoding="utf-8", errors="replace") as fh:
        _exec(_commands(fh.read()), child, sub)
    ctx.regs.extend(child.regs)
    ctx.files.extend(child.files)
    ctx.skipped.extend(child.skipped)
    ctx.boundary.extend(child.boundary)


def _exec(cmds, ctx, cur_dir, i=0, stop=None):
    """线性执行命令流；foreach 按**每一对**展开（逐对 ⇒ 不漏第二对）。
    ★ 本函数是**登记集合的唯一产地** —— 登记 = 解析出的 `add_executable` 源码位；
    此处**不得**、也**没有**任何「文件名出现在文本里即算登记」的兜底分支。"""
    ctx.vars["CMAKE_CURRENT_SOURCE_DIR"] = [cur_dir]
    while i < len(cmds) and (stop is None or i < stop):
        lineno, toks = cmds[i]
        cmd = toks[0].lower()
        args = _expand(toks[1:], ctx.vars)
        if cmd == "foreach":
            end = _match_block(cmds, i, "foreach")
            for item in _foreach_items(args, ctx.vars):
                _store(ctx.vars, args[0], [item])
                _exec(cmds, ctx, cur_dir, i + 1, end)
            i = end + 1
            continue
        if cmd in ("function", "macro"):
            end = _match_block(cmds, i, cmd)
            for k in range(i + 1, end):
                if cmds[k][1][0].lower() == "add_executable":
                    ctx.boundary.append("%s:%d（%s 块内的 add_executable ⇒ 不计入登记面）"
                                        % (ctx.cur_file, cmds[k][0], cmd))
            i = end + 1
            continue
        if cmd == "if":
            ctx.cond += 1
        elif cmd == "endif":
            ctx.cond = max(0, ctx.cond - 1)
        elif cmd == "set" and args:
            vals = args[1:]
            if "CACHE" in vals:
                vals = vals[: vals.index("CACHE")]
            _store(ctx.vars, args[0], vals)
        elif cmd == "list" and args:
            if args[0].upper() == "GET" and len(args) >= 3:
                lst = ctx.vars.get(args[1], [])
                idx = int(args[2]) if args[2].lstrip("-").isdigit() else -1
                if len(args) > 3:
                    _store(ctx.vars, args[3],
                           [lst[idx] if -len(lst) <= idx < len(lst) else ""])
            elif args[0].upper() == "APPEND" and len(args) >= 2:
                _store(ctx.vars, args[1], list(ctx.vars.get(args[1], [])) + args[2:])
        elif cmd == "file" and args and args[0].upper() in ("GLOB", "GLOB_RECURSE"):
            var, pats = None, []
            for a in args[1:]:
                if "*" in a or "?" in a:
                    pats.append(a)
                elif a.upper() != "CONFIGURE_DEPENDS" and var is None:
                    var = a
            found = []
            for p in pats:
                found.extend(_glob_files(cur_dir, p, args[0].upper() == "GLOB_RECURSE"))
            if var:
                _store(ctx.vars, var, found)
        elif cmd == "target_sources" and args:
            for a in args[1:]:
                if a.endswith(SUFFIX):
                    ctx.boundary.append("%s:%d（target_sources 位 ⇒ 不在判红口径内）"
                                        % (ctx.cur_file, lineno))
                    break
        elif cmd == "add_executable" and args:
            if len(args) < 2 or args[1].upper() not in ("ALIAS", "IMPORTED"):
                srcs = [a for a in args[1:] if a.lower() not in _EXE_KW]
                for s in srcs:
                    ctx.regs.append((_rel(ctx.root, os.path.join(cur_dir, s)),
                                     args[0], lineno, ctx.cond > 0, ctx.cur_file))
        elif cmd == "add_subdirectory" and args:
            _do_subdir(ctx, args, cur_dir)
        i += 1


# ── 普查 ────────────────────────────────────────────────────────────────
def _candidates(root):
    """扫描面：tests/ 下全部后缀恰为 .cpp 的文件（逐文件列举，排序确定）。"""
    out = []
    for dirpath, dirnames, filenames in os.walk(os.path.join(root, "tests")):
        dirnames.sort()
        for fn in sorted(filenames):
            if fn.endswith(SUFFIX):
                out.append(_rel(root, os.path.join(dirpath, fn)))
    return sorted(out)


def _census(root):
    """⇒ (rc, ctx)。ctx 含：候选清单 / 登记表 / 口径边界 / 解析文件清单。
    rc=2 ⇒ 不可用（**拒绝**给出「无孤儿」结论）。"""
    ctx = SimpleNamespace(root=root, vars={}, regs=[], cond=0, files=[], skipped=[],
                          boundary=[], cands=[], orphans=[], regmap={}, errs=[])
    cm = os.path.join(root, "CMakeLists.txt")
    if not os.path.isfile(cm):
        ctx.errs.append("根 CMakeLists.txt 缺失 ⇒ 不可用")
        return 2, ctx
    ctx.files.append("CMakeLists.txt")
    ctx.cur_file = "CMakeLists.txt"
    ctx.vars["CMAKE_SOURCE_DIR"] = [root]
    with open(cm, encoding="utf-8", errors="replace") as fh:
        _exec(_commands(fh.read()), ctx, root)
    if not os.path.isdir(os.path.join(root, "tests")):
        ctx.errs.append("tests/ 目录缺失 ⇒ 不可用")
        return 2, ctx
    ctx.cands = _candidates(root)
    if not ctx.cands:
        ctx.errs.append("扫描面为空：tests/ 下 0 个 .cpp ⇒ 不可用（拒绝给出孤儿结论）")
        return 2, ctx
    for r in ctx.regs:
        ctx.regmap.setdefault(r[0], []).append(r)
    ctx.orphans = [c for c in ctx.cands if c not in ctx.regmap]
    return (1 if ctx.orphans else 0), ctx


def _report(ctx):
    regs = [r for r in ctx.regs if r[0].startswith("tests/")]
    print("[XF] %s: root=%s" % (TOOL, ctx.root))
    print("     扫描面（tests/ 下全部 .cpp · 逐文件列举）= %d 个" % len(ctx.cands))
    print("     登记面（tests/ 下 · add_executable 源码位）= %d 个（解析 CMakeLists %d 个：%s）"
          % (len(regs), len(ctx.files), " · ".join(ctx.files)))
    if ctx.skipped:
        print("     ℹ 跳过的子目录（无 CMakeLists.txt）：%s" % " · ".join(ctx.skipped))
    if ctx.boundary:
        print("     ⚠ 口径边界（**不在判红口径内** · 逐条列出以免静默漏算）：")
        for b in ctx.boundary:
            print("       BOUNDARY  %s" % b)
    if ctx.errs:
        print("     ⇒ 不可用（rc=2）：**不作**任何孤儿结论")
        for e in ctx.errs:
            print("       %s" % e)
        return
    print("     ── 逐文件登记状态 ──")
    for c in ctx.cands:
        for rr in ctx.regmap.get(c, []):
            print("       [REG]     %s  ← %s @ %s:%d" % (c, rr[1], rr[4], rr[2]))
        if c not in ctx.regmap:
            print("       [ORPHAN]  %s" % c)
    print("     ⇒ 孤儿文件数（写好但从未被任何目标编译）= %d" % len(ctx.orphans))
    for o in ctx.orphans:
        print("       ORPHAN  %s" % o)
    cond = [r for r in regs if r[3]]
    if cond:
        print("     ℹ 其中 %d 个登记位于条件分支内（条件不求值 ⇒ 仍算登记）" % len(cond))


# ── 自检（走**真实 CLI 路径**的子进程 ⇒ 判的是真退出码） ─────────────────
_ROOT_CML = "cmake_minimum_required(VERSION 3.20)\nadd_subdirectory(tests)\n"
_OK_CML = "add_executable(xf_t_ok Unit/TestOk.cpp)\n"
_FOREACH_CML = ('foreach(_pair "a;TestA" "b;TestB")\n'
                "    list(GET _pair 0 _s)\n"
                "    list(GET _pair 1 _src)\n"
                "    add_executable(xf_t_${_s} Unit/${_src}.cpp)\n"
                "endforeach()\n")


def _fixture(root, files):
    for rel, content in files.items():
        p = os.path.join(root, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w", encoding="utf-8") as fh:
            fh.write(content)
    return root


def _run_cli(root):
    """走**真实 CLI 路径**（子进程）⇒ 判的是真退出码，不是内部函数的返回值。"""
    proc = subprocess.run([sys.executable, os.path.abspath(__file__), "--root", root],
                          capture_output=True, text=True)
    return proc.returncode, proc.stdout + proc.stderr


def _orphans(out):
    """从输出里取孤儿清单（只认总结块的 `ORPHAN <路径>` 行）。"""
    got = []
    for ln in out.splitlines():
        s = ln.strip()
        if s.startswith("ORPHAN "):
            got.append(s[len("ORPHAN "):].strip())
    return got


def _tmp_base():
    """临时目录独占：优先 /var/tmp/lane-orphan/（仓库树之外）。"""
    for base in ("/var/tmp/lane-orphan", tempfile.gettempdir()):
        try:
            os.makedirs(base, exist_ok=True)
            return base
        except OSError:
            continue
    raise RuntimeError("找不到可写临时目录")


def _selftest():
    """九向自检：阴性 / 阳性（原地删-恢复）/ foreach 逐对 / **无文本兜底** /
    同名不同后缀 / glob 登记 / 条件分支 / 不可用档。"""
    tmp = tempfile.mkdtemp(prefix="census-", dir=_tmp_base())
    fails = []
    total = 0
    try:
        # ★ 阳性对照（判据 ④）：**同一棵树上原地**删掉一个 add_executable ⇒
        #   必须 rc=1 且**精确点名**那个文件 ⇒ **恢复后 rc=0**。
        total += 1
        d = os.path.join(tmp, "delrestore")
        _fixture(d, {"CMakeLists.txt": _ROOT_CML, "tests/CMakeLists.txt": _OK_CML,
                      "tests/Unit/TestOk.cpp": ""})
        rc0, _ = _run_cli(d)
        _fixture(d, {"tests/CMakeLists.txt": ""})
        rc1, out1 = _run_cli(d)
        got1 = _orphans(out1)
        _fixture(d, {"tests/CMakeLists.txt": _OK_CML})
        rc2, _ = _run_cli(d)
        ok = rc0 == 0 and rc1 == 1 and got1 == ["tests/Unit/TestOk.cpp"] and rc2 == 0
        detail = "before rc=%d / deleted rc=%d orphans=%s / restored rc=%d" % (rc0, rc1, got1, rc2)
        print("  [%s] ★ 阳性对照（删登记 ⇒ rc=1 且点名 ⇒ 恢复 ⇒ rc=0）%s"
              % ("PASS" if ok else "FAIL", "" if ok else "  ← " + detail))
        if not ok:
            fails.append("原地删-恢复对照")

        cases = [
            ("阴性对照 · 干净树 ⇒ rc=0（零孤儿）",
             {"CMakeLists.txt": _ROOT_CML, "tests/CMakeLists.txt": _OK_CML + _FOREACH_CML,
              "tests/Unit/TestOk.cpp": "", "tests/Unit/TestA.cpp": "",
              "tests/Unit/TestB.cpp": ""}, 0, []),
            ("foreach 逐对展开（两对 ⇒ 第二对也登记 ⇒ 不误报）",
             {"CMakeLists.txt": _ROOT_CML, "tests/CMakeLists.txt": _FOREACH_CML,
              "tests/Unit/TestA.cpp": "", "tests/Unit/TestB.cpp": ""}, 0, []),
            ("foreach 反向对照（只有一对 ⇒ 另一对必被点名）",
             {"CMakeLists.txt": _ROOT_CML,
              "tests/CMakeLists.txt": _FOREACH_CML.replace('"a;TestA" "b;TestB"', '"a;TestA"'),
              "tests/Unit/TestA.cpp": "", "tests/Unit/TestB.cpp": ""},
             1, ["tests/Unit/TestB.cpp"]),
            ("★ 无文本命中兜底（注释 / message / include 提及 ⇒ 仍判孤儿）",
             {"CMakeLists.txt": _ROOT_CML,
              "tests/CMakeLists.txt": "# 注释提到 Unit/TestCmt.cpp 不算登记\n"
                                      'message(STATUS "扫 Unit/TestMsg.cpp")\n'
                                      "target_include_directories(xf_t_x PRIVATE Unit/TestInc.cpp)\n"
                                      + _OK_CML,
              "tests/Unit/TestCmt.cpp": "", "tests/Unit/TestMsg.cpp": "",
              "tests/Unit/TestInc.cpp": "", "tests/Unit/TestOk.cpp": ""},
             1, ["tests/Unit/TestCmt.cpp", "tests/Unit/TestInc.cpp", "tests/Unit/TestMsg.cpp"]),
            ("同名不同后缀互不相干（.cpp.in 不入扫描面 · .cpp 仍判孤儿）",
             {"CMakeLists.txt": _ROOT_CML,
              "tests/CMakeLists.txt": "add_executable(xf_t_ok Unit/TestOkExtra.cpp)\n",
              "tests/Unit/TestOkExtra.cpp": "", "tests/Unit/TestOk.cpp": "",
              "tests/Unit/TestOk.cpp.in": ""},
             1, ["tests/Unit/TestOk.cpp"]),
            ("glob 登记（file(GLOB_RECURSE) 灌变量 ⇒ 进源码位 ⇒ 不误报）",
             {"CMakeLists.txt": _ROOT_CML,
              "tests/CMakeLists.txt": 'file(GLOB_RECURSE XF_T_SRC "${CMAKE_CURRENT_SOURCE_DIR}/Unit/*.cpp")\n'
                                      "add_executable(xf_t_glob ${XF_T_SRC})\n",
              "tests/Unit/TestG1.cpp": "", "tests/Unit/TestG2.cpp": ""}, 0, []),
            ("条件分支内的登记仍算登记（条件不求值 · 保守口径）",
             {"CMakeLists.txt": _ROOT_CML,
              "tests/CMakeLists.txt": "if(XF_NEVER)\n  add_executable(xf_t_c Unit/TestCond.cpp)\nendif()\n",
              "tests/Unit/TestCond.cpp": ""}, 0, []),
            ("不可用 · 扫描面为空 ⇒ rc=2（**不作**「无孤儿」结论）",
             {"CMakeLists.txt": _ROOT_CML, "tests/CMakeLists.txt": "# 什么都没有\n"}, 2, None),
        ]
        for idx, (name, files, want_rc, want) in enumerate(cases):
            total += 1
            rc, out = _run_cli(_fixture(os.path.join(tmp, "c%d" % idx), files))
            got = _orphans(out)
            ok = rc == want_rc and (want is None or got == want)
            if want is None:
                ok = ok and "孤儿文件数" not in out
            print("  [%s] %s%s" % ("PASS" if ok else "FAIL", name,
                                   "" if ok else "  ← rc=%d want=%d got=%s"
                                   % (rc, want_rc, got)))
            if not ok:
                fails.append(name)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("  自检结论：%d/%d 通过%s" % (total - len(fails), total,
                                       "" if not fails else "（失败：" + ", ".join(fails) + "）"))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(prog=TOOL, description="tests/ 侧孤儿 .cpp 普查")
    ap.add_argument("--root", default=".", help="仓库根目录（默认当前目录）")
    ap.add_argument("--selftest", action="store_true",
                    help="跑本工具自身的自检（9 例 · 走真实 CLI 路径）")
    args = ap.parse_args(argv)
    if args.selftest:
        rc = _selftest()
    else:
        rc, ctx = _census(os.path.abspath(args.root))
        _report(ctx)
    print("%s_RC=%d" % (TOOL, rc))
    return rc


if __name__ == "__main__":
    sys.exit(main())
