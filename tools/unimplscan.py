#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/unimplscan.py
#  模块:   tools / gate（G12 未达标实现检测）
#  职责:   检测「进了构建但只有桩 / 只有声明 / 无对应测试」的实现缺口
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **这条门禁的由来是一次真实事故**：W1-O800 批次里，一份 3000 行的
#      L2 稀疏实现（Csr/Ordering/Oper）零告警编译通过、四道门禁全绿，
#      我据此判断"可交付"。接入自己的单元测试后**段错误**。
#
#      ⇒ 推出一条纪律：**"能编译 + 门禁全绿" 不等于 "能工作"**。
#        一个实现可交付，至少还要满足下面三条中的两条：
#          ① 有**非桩**的对应实现文件，且**有引用它的测试目标**；
#          ② 该测试目标在 ctest 中被注册（不是"存在但没跑"）；
#          ③ 该测试目标最近一次 ctest 结果是 Passed。
#
#      本脚本只做 ①②（静态可判），③ 交给 ctest 本身。
#      **本门禁不判红**——它只**报告**，因为"尚未实现"不是错误，
#      误报成红会让人学会忽略它（`24 篇 §8`：假红比缺失更危险）；**例外
#      （只加严）**：前提缺失 ⇒ 判红（见 `run()` 末尾的守卫）。
#
#  规则号 `U0xx`（独立编号空间，见 `01 篇 §2`）
#===============================================================================
from __future__ import annotations

import argparse
import pathlib
import re
import sys

# 生成器产的桩带这个哨兵
STUB_MARKER = "XF_STUB_GENERATED"

# CMake 目标名：**捕获整枚记号**（含 `${...}`）⇒ 旧版 `(\w+)` 会截断出幽灵名
EXE_RE = re.compile(r"add_executable\s*\(\s*([^\s\)]+)")
TEST_RE = re.compile(r"add_test\s*\(\s*NAME\s+([^\s\)]+)")
# 功能入口：**解析式**返回类型（任意类型名 + 指针/引用）⇒ 不再枚举白名单
ENTRY_RE = re.compile(
    r"^[ \t]*(?!(?:return|new|throw|co_return|co_await|static|typedef)\b)[A-Za-z_]\w*"
    r"(?:[ \t]+[A-Za-z_]\w*)*[ \t]*[*&]*[ \t]*(Xf[A-Za-z0-9_]+)[ \t]*\(", re.M)


def collect_executables(root: pathlib.Path) -> dict:
    """静态解析 `tests/CMakeLists.txt` ⇒ {exes, tests, unresolved}。"""
    out = {"exes": set(), "tests": set(), "unresolved": []}
    cf = root / "tests" / "CMakeLists.txt"
    text = cf.read_text(encoding="utf-8", errors="replace") if cf.is_file() else ""
    e, t, u = _parse_cmake(text)
    out["exes"] |= e
    out["tests"] |= t
    out["unresolved"] += u
    return out


def collect_real_impls(src: pathlib.Path) -> set[str]:
    """非桩的 .cpp 里定义的 Xf 入口名集合。"""
    names: set[str] = set()
    if not src.is_dir():
        return names
    for f in src.rglob("*.cpp"):
        try:
            text = f.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        if STUB_MARKER in text:
            continue
        names |= _entry_names(text)
    return names


def collect_entries(inc: pathlib.Path) -> set[str]:
    names: set[str] = set()
    if not inc.is_dir():
        return names
    for f in inc.rglob("*.h"):
        try:
            text = f.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        names |= _entry_names(text)
    return names


def run(root: pathlib.Path, ctest_root: str = "") -> int:
    got = collect_executables(root)
    exes, tests = got["exes"], got["tests"]
    # ⚠ **未决判据（2026-10-23 改）**：判「源文本里是否含 CMake 变量插值 `${...}`」，
    #   而不是「名字是否合法标识符」——后者恒假 ⇒ `[U000]` 成了死分支。
    unresolved = got["unresolved"]
    exes_var = {u[1] for u in unresolved if u[0] == "exe"}
    tests_var = {u[1] for u in unresolved if u[0] == "test"}
    real = collect_real_impls(root / "src")
    declared = collect_entries(root / "include" / "XF")

    implemented = real & declared
    unimplemented = declared - real

    print(f"unimplscan: 公共头入口 {len(declared)} / 非桩实现覆盖 {len(implemented)} "
          f"/ 仅桩 {len(unimplemented)}")
    print(f"unimplscan: 测试目标 {len(exes)} 个，ctest 用例 {len(tests)} 个")
    rc_reg = _registry_report(root, ctest_root, exes, tests)

    # ⚠ **不做"目标名 ↔ 用例名"的启发式匹配**（子串/后缀）：命名约定一变，
    #   匹配就会悄悄失效 ⇒ 改为**两侧都列出来，由人核对**。
    print(f"  测试目标 : {sorted(exes)}")
    print(f"  ctest 用例: {sorted(tests)}")
    if exes_var or tests_var:
        print(f"  [U000] 因 CMake 变量插值静态不可判的目标: "
              f"{sorted(exes_var | tests_var)}（需人工核对）")
    if exes and tests:
        print(f"  [U001] 测试目标 {len(exes)} 个 vs ctest 用例 {len(tests)} 个 —— "
              f"**数量必须人工核对**；本工具不做名字启发式匹配"
              f"（命名约定一变，匹配就会悄悄失效）")

    if implemented:
        print(f"  [U002] 已有非桩实现的入口 {len(implemented)} 个"
              f"（**这些必须有对应测试**，否则就是 D-01 那类「能编译、门禁全绿、跑不起来」）")
    print("  [U003] 仅桩的入口 "
          f"{len(unimplemented)} 个 —— 这是**进度事实**，不是缺陷")
    return max(_verdict(root, declared, real, exes, tests, unresolved), rc_reg)


# ⚠ **显式豁免开关**（`GATE-PREMISE-SANDBOX-FLAG`）：「前提缺失 ⇒ 判红」的
#   **显式**豁免通道。
#   · 默认 False ⇒ 前提缺失**照旧判红**（判据只加严、不放松的铁律不动）。
#   · 只有命令行**显式**带 `--allow-missing-premise` 时才为 True ⇒ 前提缺失
#     **仍照常打印**（留痕）但**不判红**。
#   · **没有自动识别**：不存在「看起来像沙箱就放过」的隐式兜底 ⇒ 豁免必须
#     由调用方逐点声明（XF 铁律：豁免必须显式）。
#   · ⚠ **落位理由**：本文件的行号被 `docs/DEFECTS/**` 引用（最晚一处是
#     本文件 `_verdict()` 的末行 `return 0`）⇒ 新增代码必须落在
#     **最后一行引用之后**（XF 纪律：行号是移动靶）。
_ALLOW_MISSING_PREMISE = False


def _verdict(root: pathlib.Path, declared: set[str], real: set[str],
             exes: set[str], tests: set[str], unresolved: list) -> int:
    """前提守卫：**四层判据前提缺失 ⇒ 判红**；否则维持「只报告不判红」。

    ⚠ **本工具的契约**：正常情况下**只报告不判红**（"尚未实现"不是错误）。
      但**前提缺失时必须判红**——否则「公共头入口 0 / 非桩实现 0」会被读成
      「一切正常」，而实际上门禁**什么都没检查**（假绿，`24 篇 §8`）。
      ⇒ 与 `tools/depscan.py` 的「扫描基数为 0 ⇒ 判红」同款纪律。
    ⚠ 四层前提（各对应本工具的一个判据源，缺一即判红）：
      ① **公共头层** `include/XF` —— U00x 的「公共头入口」集合来源；
      ② **实现层** `src/` —— U00x 的「非桩实现覆盖」集合来源；
      ③ **测试层** `tests/CMakeLists.txt` —— U00x 的「测试目标 / 用例」来源；
      ④ **未决插值** —— 解析不了的变量插值名 ⇒ 计数**不是事实**。
    """
    reasons = []
    if not (root / "include" / "XF").is_dir() or not declared:
        reasons.append("公共头层缺失或为空（include/XF）")
    if not (root / "src").is_dir() or not real:
        reasons.append("实现层缺失或为空（src/）")
    if not (root / "tests").is_dir() or not exes or not tests:
        reasons.append("测试层缺失或为空（tests/CMakeLists.txt）")
    if unresolved:
        reasons.append("测试层含未解析的 CMake 变量插值名（判据面不完整）")
    if reasons:
        # ⚠ 默认路径措辞逐字一致 ⇒ 判据只加严、不放松（计数器照常打印留痕）。
        tail = ("**已显式豁免**（--allow-missing-premise，不判红）"
                if _ALLOW_MISSING_PREMISE else "判红")
        print(f"unimplscan: 前提缺失 {len(reasons)} 处（" + "；".join(reasons) + "）"
              "—— 门禁未覆盖完整判据面 ⇒ " + tail)
        if not _ALLOW_MISSING_PREMISE:
            return 1
    return 0


# ═══════════════════════════════════════════════════════════════════════════
#  §2  2026-10-23 增补（缺陷 `GATE-UNIMPLSCAN-U000`）
#     ⚠ **落位理由**：本文件的 1..171 行被 `docs/DEFECTS/**` 引用
#       （`:36` / `:69` / `:77` / `:97` / `:100-122` / `:154-171`）⇒ 新增代码
#       **一律落在此处之后**，以免引用面漂移（XF 纪律：行号是移动靶）。
# ═══════════════════════════════════════════════════════════════════════════

# CMake 变量引用（`${name}`）
_VAR_RE = re.compile(r"\$\{([A-Za-z_][A-Za-z0-9_]*)\}")


def _unquote(tok: str) -> str:
    """去掉一对外层双引号（CMake 的引号记号）。"""
    if len(tok) >= 2 and tok[0] == '"' and tok[-1] == '"':
        return tok[1:-1]
    return tok


def _cmake_split(line: str) -> list[str]:
    """一行 CMake ⇒ 记号列表（尊重双引号与 `#` 注释；括号单独成记号）。"""
    out: list[str] = []
    cur = ""
    started = False
    in_str = False
    i = 0
    n = len(line)
    while i < n:
        ch = line[i]
        if in_str:
            cur += ch
            if ch == '"':
                in_str = False
            i += 1
            continue
        if ch == '"':
            in_str = True
            started = True
            cur += ch
            i += 1
            continue
        if ch == "#":
            break
        if ch in "()":
            if started:
                out.append(cur)
                cur = ""
                started = False
            out.append(ch)
            i += 1
            continue
        if ch.isspace():
            if started:
                out.append(cur)
                cur = ""
                started = False
            i += 1
            continue
        cur += ch
        started = True
        i += 1
    if started:
        out.append(cur)
    return out


def _cmake_commands(text: str) -> list[tuple[str, list[str], int]]:
    """CMake 文本 ⇒ [(命令名, 参数记号, 起始行号)]（括号配平，跨行可拼）。"""
    toks: list[tuple[str, int]] = []
    for lineno, raw in enumerate(text.splitlines(), 1):
        for t in _cmake_split(raw):
            toks.append((t, lineno))
    cmds: list[tuple[str, list[str], int]] = []
    i = 0
    while i < len(toks):
        name, lineno = toks[i]
        i += 1
        if name == "(":
            continue
        args: list[str] = []
        if i < len(toks) and toks[i][0] == "(":
            i += 1
            level = 1
            while i < len(toks):
                t = toks[i][0]
                i += 1
                if t == "(":
                    level += 1
                    args.append(t)
                elif t == ")":
                    level -= 1
                    if level == 0:
                        break
                    args.append(t)
                else:
                    args.append(t)
        cmds.append((name, args, lineno))
    return cmds


def _subst(tok: str, env: dict[str, str]) -> tuple[str, bool]:
    """展开 `${var}` ⇒ (结果, 是否全部可解)。不可解 ⇒ 原样保留并置 False。"""
    ok = True

    def repl(m: "re.Match") -> str:
        nonlocal ok
        key = m.group(1)
        if key in env:
            return env[key]
        ok = False
        return m.group(0)

    return _VAR_RE.sub(repl, tok), ok


def _cmake_tree(cmds: list[tuple[str, list[str], int]]) -> list:
    """把命令流折成树（`foreach` … `endforeach` ⇒ 一个节点）。"""
    root: list = []
    stack: list[list] = [root]
    for name, args, lineno in cmds:
        if name == "foreach" and args:
            node = {"args": args, "body": []}
            stack[-1].append(node)
            stack.append(node["body"])
        elif name == "endforeach":
            if len(stack) > 1:
                stack.pop()
        else:
            stack[-1].append((name, args, lineno))
    return root


def _add_name(kind: str, raw: str, env: dict[str, str], sink: set[str],
              unresolved: list, lineno: int) -> None:
    """记号 ⇒ 名字；**插值解不了 ⇒ 记为未决**（绝不让截断名冒充真名）。"""
    val, ok = _subst(_unquote(raw), env)
    if not ok or "${" in val:
        unresolved.append((kind, raw, lineno))
        return
    sink.add(val)


def _eval_cmake(nodes: list, env: dict[str, str], exes: set[str],
                tests: set[str], unresolved: list) -> None:
    """执行（**可解析的那部分**）CMake 命令流 ⇒ 目标名 / 用例名 / 未决项。"""
    for node in nodes:
        if isinstance(node, dict):
            var = _unquote(node["args"][0])
            for arg in node["args"][1:]:
                # ⚠ CMake 实测（`foreach(x "a;b" "c;d")` ⇒ **2 次**迭代）：
                #   引用实参**按一枚记号**取值，`;` 不拆迭代项。
                val, _ = _subst(_unquote(arg), env)
                sub = dict(env)
                sub[var] = val
                _eval_cmake(node["body"], sub, exes, tests, unresolved)
            continue
        name, args, lineno = node
        if name == "set" and len(args) >= 2 and "CACHE" not in args \
                and "PARENT_SCOPE" not in args:
            key = _unquote(args[0])
            vals = []
            for a in args[1:]:
                v, _ = _subst(_unquote(a), env)
                vals.append(v)
            env[key] = ";".join(vals)
        elif name == "list" and len(args) >= 2:
            sub = args[0]
            if sub == "GET" and len(args) >= 4:
                # ⚠ `list(GET <列表变量> <下标> <出参>)`：第一个参数是**变量名**，
                #   不是值 ⇒ 必须查环境，不能当字面量插值（否则取到变量名本身）。
                src = env.get(_unquote(args[1]), "")
                items = src.split(";")
                try:
                    k = int(args[2])
                except ValueError:
                    k = -1
                if 0 <= k < len(items):
                    env[_unquote(args[3])] = items[k]
            elif sub == "APPEND" and len(args) >= 3:
                key = _unquote(args[1])
                v, _ = _subst(_unquote(args[2]), env)
                old = env.get(key, "")
                env[key] = (old + ";" + v) if old else v
        elif name == "add_executable" and args:
            raw = name + "(" + " ".join(args) + ")"
            m = EXE_RE.search(raw)
            tok = m.group(1) if m else args[0]
            _add_name("exe", tok, env, exes, unresolved, lineno)
        elif name == "add_test" and args:
            raw = name + "(" + " ".join(args) + ")"
            m = TEST_RE.search(raw)
            if m:
                tok = m.group(1)
            elif args[0] == "NAME" and len(args) >= 2:
                tok = args[1]
            else:
                tok = args[0]
            _add_name("test", tok, env, tests, unresolved, lineno)


def _parse_cmake(text: str) -> tuple[set[str], set[str], list]:
    """`tests/CMakeLists.txt` ⇒ (可执行目标, ctest 用例, 未决项)。"""
    exes: set[str] = set()
    tests: set[str] = set()
    unresolved: list = []
    _eval_cmake(_cmake_tree(_cmake_commands(text)), {}, exes, tests, unresolved)
    return exes, tests, unresolved


def _strip_comments(text: str) -> str:
    """去掉 C/C++ 注释（尊重字符串/字符字面量）⇒ 注释里的「示例声明」不算入口。"""
    out: list[str] = []
    i = 0
    n = len(text)
    while i < n:
        ch = text[i]
        if ch == '"' or ch == "'":
            quote = ch
            out.append(ch)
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
                i += 1
            continue
        if ch == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                i += 1
            continue
        if ch == "/" and i + 1 < n and text[i + 1] == "*":
            i += 2
            while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                if text[i] == "\n":
                    out.append("\n")
                i += 1
            i += 2
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def _entry_names(text: str) -> set[str]:
    """一个源文件里定义的 Xf 入口名集合（**解析式**返回类型）。"""
    return set(ENTRY_RE.findall(_strip_comments(text)))


def _registry_report(root: pathlib.Path, ctest_root: str, exes: set[str],
                     tests: set[str]) -> int:
    """`--ctest-root` ⇒ 以 `ctest -N` 的**实际注册表**做权威对照。

    ⚠ **为什么要有这条路**：静态解析（本工具的主路径）能展开 `foreach`，
      但**注册表才是事实**（正本 `18 篇 §1.3` 的「ctest 项数」以 `ctest -N`
      实测为准）⇒ 显式给出构建目录时，**以注册表为准并逐名比对**。
    ⚠ 不一致 ⇒ 判红：此时静态计数**不是事实**，正是本工具要防的失效。
    """
    if not ctest_root:
        return 0
    import subprocess
    bd = pathlib.Path(ctest_root).resolve()
    try:
        proc = subprocess.run(["ctest", "--test-dir", str(bd), "-N"],
                              capture_output=True, text=True, errors="replace",
                              timeout=600)
    except (OSError, subprocess.SubprocessError) as exc:
        print(f"  [U004] 注册表实测失败：ctest 不可用（{exc}）⇒ **判据面不完整**")
        return 1
    names = set(re.findall(r"^\s*Test\s+#\d+:\s+(\S+)\s*$", proc.stdout, re.M))
    if proc.returncode != 0 or not names:
        print(f"  [U004] 注册表实测失败：ctest -N rc={proc.returncode}、"
              f"用例数 {len(names)} ⇒ **判据面不完整**")
        return 1
    only_reg = sorted(names - tests)
    only_static = sorted(tests - names)
    if not only_reg and not only_static:
        print(f"  [U004] 注册表实测（ctest -N，{bd}）：ctest 用例 {len(names)} 个 "
              f"⇒ 与静态解析**逐名一致**（静态解析同样 {len(tests)} 个）")
        return 0
    print(f"  [U004] 注册表实测（ctest -N，{bd}）：ctest 用例 {len(names)} 个 "
          f"vs 静态解析 {len(tests)} 个 ⇒ **不一致**")
    if only_reg:
        print(f"         仅注册表有: {only_reg}")
    if only_static:
        print(f"         仅静态解析有: {only_static}")
    return 1


# ── 量具自检（阳性对照 + 阴性对照）────────────────────────────────────────
# ⚠ 自检夹具里那个 `foreach` 块**逐字照抄** `tests/CMakeLists.txt` 的写法
#   （`tests/CMakeLists.txt:576-586`）⇒ 展开行为与真树一致。
FOREACH_FIXTURE = (
    'foreach(_pair "analytic;TestNumericAnalytic" "convergence;TestNumericConvergence")\n'
    "    list(GET _pair 0 _s)\n"
    "    list(GET _pair 1 _src)\n"
    "    add_executable(xf_tests_numeric_${_s} Numeric/${_src}.cpp)\n"
    "    add_test(NAME numeric_${_s} COMMAND xf_tests_numeric_${_s})\n"
    "endforeach()\n"
)


def _selftest_fixture(base: pathlib.Path, extra: str = "") -> pathlib.Path:
    """造一份「前提齐全」的最小树（沙箱只落系统临时目录）。"""
    (base / "include" / "XF").mkdir(parents=True, exist_ok=True)
    (base / "src").mkdir(parents=True, exist_ok=True)
    (base / "tests").mkdir(parents=True, exist_ok=True)
    (base / "include" / "XF" / "Demo.h").write_text(
        "void XfDemo_Run(const XfDemoOpts* opts);\n", encoding="utf-8")
    (base / "src" / "Demo.cpp").write_text(
        "int32_t XfDemo_Run(const XfDemoOpts* opts)\n{\n    return 0;\n}\n",
        encoding="utf-8")
    (base / "tests" / "CMakeLists.txt").write_text(
        "add_executable(demo Demo.cpp)\n"
        "add_test(NAME demo COMMAND demo)\n" + extra, encoding="utf-8")
    return base


def selftest(root: pathlib.Path) -> int:
    """量具自检：**阳性对照**（注入变量插值名 ⇒ 必须报出）+ **阴性对照**。

    ⚠ 走**真实 CLI 路径**（子进程跑本脚本自身），与 `tools/benchgate.py
      --selftest` 同款 ⇒ 判据不靠「直接调函数」蒙混。
    ⚠ 沙箱只落**系统临时目录**；**不写仓内任何受管基线**（`docs/ABI/`、
      `docs/BENCH/` 一律不碰）。
    """
    import shutil
    import subprocess
    import tempfile

    results: list[tuple[str, bool, str]] = []

    def check(name: str, ok: bool, detail: str) -> None:
        results.append((name, ok, detail))
        print(f"[selftest] {'✔' if ok else '✘'}  {name}：{detail}")

    def cli(base: pathlib.Path) -> tuple[int, str]:
        cmd = [sys.executable, str(pathlib.Path(__file__).resolve()),
               "--root", str(base)]
        proc = subprocess.run(cmd, capture_output=True, text=True)
        return proc.returncode, proc.stdout + proc.stderr

    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf-unimplscan-selftest-"))
    try:
        # ① 阴性对照（**注入前**）：没有插值 ⇒ **不得**报 [U000]
        rc, out = cli(_selftest_fixture(tmp / "before"))
        check("① 阴性对照（注入前）", "[U000]" not in out,
              f"未报 [U000]（rc={rc}）")
        check("① 计数基线", "测试目标 1 个，ctest 用例 1 个" in out,
              "静态解析 = 1 个目标 / 1 个用例")

        # ② 阳性对照：注入**含变量插值**的名 ⇒ **必须**报出，且不得混进名单
        rc2, out2 = cli(_selftest_fixture(
            tmp / "trunc", "add_test(NAME trunc_${_undefined} COMMAND demo)\n"))
        check("② 阳性对照（注入插值名）",
              "[U000]" in out2 and "trunc_${_undefined}" in out2,
              f"[U000] 报出未决记号（rc={rc2}）")
        check("② 幽灵名不入名单",
              "'trunc_'" not in out2 and "ctest 用例 1 个" in out2,
              "截断名 'trunc_' 未混入 ctest 用例名单")

        # ③ foreach 展开对照：展开出 2 个用例，**不得**留下幽灵名 'numeric_'
        rc3, out3 = cli(_selftest_fixture(tmp / "foreach", FOREACH_FIXTURE))
        check("③ foreach 展开",
              "numeric_analytic" in out3 and "numeric_convergence" in out3
              and "'numeric_'" not in out3,
              f"展开出 2 个用例且无幽灵名（rc={rc3}）")

        # ④ 恢复后：回到注入前状态 ⇒ **不得**报 [U000]（证明对照不是恒真）
        rc4, out4 = cli(_selftest_fixture(tmp / "after"))
        check("④ 恢复后", "[U000]" not in out4
              and "测试目标 1 个，ctest 用例 1 个" in out4,
              f"回到注入前读数（rc={rc4}）")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    failed = sum(1 for _, ok, _ in results if not ok)
    print(f"[selftest] 合计 {len(results)} 项，失败 {failed}")
    return 1 if failed else 0


def main() -> int:
    global _ALLOW_MISSING_PREMISE
    ap = argparse.ArgumentParser(description="XF G12 未达标实现检测（只报告不判红）")
    ap.add_argument("--root", default=".", help="仓库根目录（默认当前目录）")
    ap.add_argument("--allow-missing-premise", action="store_true",
                    help="**显式**豁免「判据前提缺失 ⇒ 判红」：前提缺失仍照常"
                         "打印（留痕），但不再判红（只给故意构造的沙箱树用）")
    ap.add_argument("--ctest-root", default="",
                    help="**显式**指定 ctest 构建目录 ⇒ 以 `ctest -N` 的**实际注册表**"
                         "做权威对照（逐名比对，不一致 ⇒ 判红；缺省则不做对照）")
    ap.add_argument("--selftest", action="store_true",
                    help="量具自检：阳性对照（注入 CMake 变量插值名 ⇒ 必须报出）"
                         "+ 阴性对照（注入前 / 恢复后 ⇒ 必须不报）")
    args = ap.parse_args()
    _ALLOW_MISSING_PREMISE = args.allow_missing_premise
    if args.selftest:
        return selftest(pathlib.Path(args.root).resolve())
    return run(pathlib.Path(args.root).resolve(), args.ctest_root)


if __name__ == "__main__":
    sys.exit(main())
