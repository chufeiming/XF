#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/sanitizer_gate.py
#  模块:   tools / gate（G7 消毒器联合构型门禁）
#  职责:   在**显式指定**的消毒器构型下跑 ctest，统计 UBSan / ASan 的
#          runtime error 条数，并据此给出**绿 / 红**判定（`JOINT-SANITIZER-GATE`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **本门禁为什么必须自己管超时、必须显式构型、必须默认不跑**：
#      联合构型（`asan-ubsan`）的 ctest **很慢**（实测单轮数分钟）⇒ ⇒
#      若把它塞进常规 ctest，`tests/CMakeLists.txt` 里那条
#      `set_tests_properties(... TIMEOUT 300)` 会把它**判成假红**
#      （用例没坏，是超时）⇒ ⇒ 故本门禁：
#        ① **自管墙钟预算**（`--timeout`）——超时**自己**判红并说清原因；
#        ② **自管用例超时**（`--ctest-timeout`）——不借用常规 ctest 的 300 s；
#        ③ **默认不构型、不跑**——只有显式 `--run` 才会跑 ⇒ 杜绝误触发长任务；
#        ④ **输出带完整构型标识**——读数能回答"这是哪次构建、哪个工具链、
#           哪个消毒器开关产出的"。
#
#      **判据口径（两条，必须分清）**：
#        · 口径 ①（ctest 通过 / 失败数）：只反映"用例**是否被判失败**"。
#          ⚠ UBSan **默认不中止**（除非 `halt_on_error=1`）⇒ ⇒ 在 recover
#            模式下，一个**打了 runtime error 却仍然通过**的用例会让口径 ①
#            **报绿** ⇒ ⇒ 口径 ① **不能**单独作为 UB 存在性的判据。
#        · 口径 ②（**runtime error 条数**）：**本门禁的判据用它**。
#          ⇒ 与 `halt_on_error` 无关 ⇒ recover 模式下照样抓得到 ⇒ 有牙齿。
#      ⇒ **判定 = 口径 ②（runtime error 条数 > 0 ⇒ 判红）**，并叠加三条守门
#        （旗串自检失败 / ctest 失败数 > 0 / 门禁自身执行失败或超时）
#        —— 否则门禁会在"用例本身红了"或"消毒器根本没生效"时给出绿灯
#        ⇒ 假绿（XK 同族形态）。
#
#      **防假绿的第一道闸 = 旗串自检**：读构建目录的 `compile_commands.json`
#      （或 `CMakeFiles/**/flags.make`），逐条核对 `-fsanitize=<name>`
#      **真的在每一条编译命令里** ⇒ 核验不到 ⇒ **判红**（不产出读数）。
#      这继承 `cmake/XFSanitize.cmake` 的纪律（裁定 193）：验证**旗串**，
#      不是验证**意图**。
#
#      **输出可复现**：报告里**不含时间戳、不含绝对路径**（路径按仓库根
#      相对化）⇒ 同一棵树、同一输入 ⇒ 输出**逐字相同**。
#      ⚠ 唯一的非确定性字段是**耗时**（墙钟）⇒ 故它被单独标注为
#        `[非确定性字段]`，并提供 `--deterministic` 把它整行去掉
#        ⇒ 该模式下输出**逐次逐字相同**。
#
#      **只读**：本脚本**不写**源码树任何文件；`--configure` / `--build`
#      只写**构建目录**（默认落在 `build/` 下，已被 .gitignore 覆盖）。
#==============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/json/os/pathlib/re/shutil/subprocess/
#           sys/tempfile/threading/time）
#  导出:   main()（CLI）/ scan_text() / judge() / render_report() / selftest()
#  不变量: ① 默认档**不构型、不跑**（只出"计划"）
#          ② 判据 = runtime error 条数 > 0 ⇒ 判红（口径 ②）
#          ③ 报告**不含时间戳、不含绝对路径**
#          ④ 每条命中必须打印**文件:行 + 逐字内容**
#          ⑤ 旗串核验不到 ⇒ 判红（不产出读数）
#  线程:   单线程（ctest 子进程并行由 --jobs 控制）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（JOINT-SANITIZER-GATE）：显式构型 + 自管超时
#                          + runtime error 计数判据 + 旗串自检 + 量具自检
#===============================================================================
from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

# ── 消毒器运行时选项（与项目 `asan-ubsan` 预设一致）──────────────────────
# ⚠ `halt_on_error=1` ⇒ UBSan **首错即中止** ⇒ 口径 ①（ctest 失败数）在
#   该模式下才与"存在 UB"同向；但**判据仍是口径 ②**（runtime error 条数）。
# ⚠ `abort_on_error=1` ⇒ ASan 报错后 abort ⇒ 同样让失败可见。
DEFAULT_ASAN_OPTIONS = ("detect_leaks=1:detect_stack_use_after_return=1:"
                        "strict_string_checks=1:check_initialization_order=1:"
                        "halt_on_error=1:abort_on_error=1")
DEFAULT_UBSAN_OPTIONS = "print_stacktrace=1:halt_on_error=1"

# ── 判据用的行形态 ────────────────────────────────────────────────────────
# UBSan：`path:line[:col]: runtime error: <消息>`
# ⚠ 路径部分用**非贪婪**匹配 + `:(\d+)` 约束 ⇒ `C:\x\y.cpp:7:43:` 这类
#   含冒号的路径也能正确回退（实测见 docs/DEFECTS/evidence/joint_sanitizer_gate.md）。
UBSAN_RE = re.compile(
    r"^\s*(?P<path>.+?):(?P<line>\d+):(?:(?P<col>\d+):)?\s*runtime error:\s*(?P<msg>.*)$"
)
# ASan / LSan：`==pid==ERROR: AddressSanitizer: <消息>`
ASAN_RE = re.compile(
    r"^\s*(?:==\d+==)?\s*ERROR:\s*(?P<tool>AddressSanitizer|LeakSanitizer):\s*(?P<msg>.*)$"
)
# TSan（本门禁构型不含 thread ⇒ 只统计、单独报，不混入判据计数）
TSAN_RE = re.compile(r"^\s*(?:==\d+==)?\s*WARNING:\s*ThreadSanitizer:\s*(?P<msg>.*)$")
# UBSan 的 SUMMARY 行：与上方 `runtime error:` 行**同指一次错误**
# ⇒ 单独计数、**不**并入判据（否则同一次错误被数两遍）。
UBSAN_SUMMARY_RE = re.compile(r"^\s*SUMMARY:\s*UndefinedBehaviorSanitizer:")
# 栈帧里的 `path:line[:col]`（ASan 报告的定位信息在帧里，不在 ERROR 行里）
LOC_RE = re.compile(r"(?P<path>[^\s:()\[\]]+):(?P<line>\d+)(?::(?P<col>\d+))?")
FRAME_RE = re.compile(r"^\s*#\d+\s+0x[0-9a-fA-F]+")
# ctest 摘要：`100% tests passed, 0 tests failed out of 68`
CTEST_SUMMARY_RE = re.compile(
    r"(?P<pct>\d+)% tests passed,\s*(?P<failed>\d+) tests failed out of (?P<total>\d+)"
)
# ctest `-V` 的**用例起始标记**：`    Start 1: unit_core` ⇒ 用来给命中**指名用例**
CTEST_START_RE = re.compile(r"^\s*Start\s+(?P<idx>\d+):\s+(?P<name>.+?)\s*$")
# ctest `-V` 的**用例结果行**：`1/68 Test #1: unit_core ....   Passed   0.04 sec`
CTEST_RESULT_RE = re.compile(
    r"^\s*\d+/\d+\s+Test\s+#(?P<idx>\d+):\s+(?P<name>\S+)\s+\.*\s*(?P<status>\S+)"
)
# ⚠ **ctest `-V` 给每个测试的输出行加「用例序号: 」前缀**
#   （实测：`1: src/Linalg/Eigen/Eigen.cpp:2044:19: runtime error: …`）
#   ⇒ ⇒ 不剥掉这个前缀，UBSan 行的**路径部分会被解析成 `1: src/...`**
#      ⇒ 相对化就做不对了（这是实测踩到的坑，不是假想）。
# ⚠ **前缀里的序号就是用例号** ⇒ 并行跑（`-j N`）时，多个用例的输出是
#   **交错**的 ⇒ "最近一个 Start 标记"**不可靠**（实测两次复跑分别归到
#   `unit_linalg_eigengeneral` 与 `unit_linalg_eigen_shift`）⇒ ⇒ 归因
#   必须**按前缀序号查表**，不能按"当前"猜。
CTEST_LINE_PREFIX_RE = re.compile(r"^\s*(?P<num>\d+):\s")

EXIT_GREEN = 0
EXIT_RED = 1
EXIT_NOT_RUN = 2


# ══════════════════════════════════════════════════════════════════════════
#  数据结构
# ══════════════════════════════════════════════════════════════════════════
class Finding:
    """一条 runtime error 命中（UBSan 行 / ASan 报告块）。"""

    __slots__ = ("kind", "path", "line", "col", "text", "test")

    def __init__(self, kind: str, path: str, line: int, col: int, text: str,
                 test: str = "") -> None:
        self.kind = kind          # "UBSAN" / "ASAN" / "LEAK"
        self.path = path          # 已相对化（不含绝对路径）
        self.line = line
        self.col = col
        self.text = text          # 逐字内容（消息部分原文）
        self.test = test          # 命中的用例名（ctest `-V` 的 Start 标记）

    @property
    def key(self) -> tuple:
        return (self.kind, self.path, self.line, self.col, self.text)

    @property
    def where(self) -> str:
        if self.line <= 0:
            return self.path if self.path else "(无定位)"
        if self.col > 0:
            return f"{self.path}:{self.line}:{self.col}"
        return f"{self.path}:{self.line}"

    def render(self) -> str:
        """命中行：**文件:行 + 逐字内容**（判据要求逐条可指名）。"""
        where = f"({self.test}) " if self.test else ""
        return f"  [{self.kind}] {where}{self.where}: {self.text}"


class ScanResult:
    """一次扫描的产物：命中清单 + ctest 摘要 + 计数器。"""

    __slots__ = ("findings", "ubsan_summaries", "tsan_warnings",
                 "ctest_total", "ctest_failed", "ctest_pct", "ctest_started")

    def __init__(self) -> None:
        self.findings: list[Finding] = []
        self.ubsan_summaries = 0
        self.tsan_warnings = 0
        self.ctest_total = -1
        self.ctest_failed = -1
        self.ctest_pct = -1
        self.ctest_started = 0

    @property
    def n_ubsan(self) -> int:
        return sum(1 for f in self.findings if f.kind == "UBSAN")

    @property
    def n_asan(self) -> int:
        return sum(1 for f in self.findings if f.kind == "ASAN")

    @property
    def n_leak(self) -> int:
        return sum(1 for f in self.findings if f.kind == "LEAK")

    @property
    def n_runtime_errors(self) -> int:
        """**判据口径 ②**：runtime error 条数（UBSan 行 + ASan 报告 + LSan 报告）。"""
        return len(self.findings)

    @property
    def n_unique(self) -> int:
        """去重后的条数（同一次错误在日志里被打印多遍时只算一次）。"""
        return len({f.key for f in self.findings})


# ══════════════════════════════════════════════════════════════════════════
#  路径处理（输出不得含绝对路径）
# ══════════════════════════════════════════════════════════════════════════
def relativize(path: str, root: pathlib.Path, build: pathlib.Path) -> str:
    """把一条报告里的路径**相对化**（仓库根优先，其次构建目录）。

    ⚠ **为什么必须相对化**：门禁输出要被负责人**逐字比对**、要被写进证据件
      ⇒ 绝对路径（含 `/mnt/e/...` 这类机器专属前缀）会让输出**不可复现**，
      也会把构建机路径泄漏进仓库文档。
    ⚠ **相对路径的判别顺序**（实测踩过坑）：
      ① 以 `../` 开头 ⇒ 一定是**相对构建目录**的（ninja 在 build/ 下跑，
         源文件写作 `../src/...`）⇒ 按构建目录解析；
      ② 否则若**仓库根下确实存在该文件** ⇒ 它已经是**仓库根相对路径**
         ⇒ 原样保留（**不要**再拼构建目录，否则会多出 `build/` 前缀）；
      ③ 否则按构建目录解析；④ 兜底原样（相对路径且不含 `..`）。
    ⚠ 解析不出来（外部路径）⇒ 只留**文件名**并加 `<外部>/` 前缀 ⇒ 宁可
      少信息，也**不吐绝对路径**。
    """
    if not path:
        return "(无定位)"
    p = pathlib.PurePath(path)
    root_r = root.resolve()
    build_r = build.resolve()
    if p.is_absolute():
        cand = pathlib.Path(path)
        try:
            return cand.resolve().relative_to(root_r).as_posix()
        except (ValueError, OSError):
            pass
        try:
            return "<build>/" + cand.resolve().relative_to(build_r).as_posix()
        except (ValueError, OSError):
            pass
        return "<外部>/" + p.name
    if path.startswith("../") or path.startswith("..\\"):
        try:
            return (build_r / path).resolve().relative_to(root_r).as_posix()
        except (ValueError, OSError):
            return "<外部>/" + p.name
    if (root_r / path).exists():
        return pathlib.PurePath(path).as_posix()
    try:
        return (build_r / path).resolve().relative_to(root_r).as_posix()
    except (ValueError, OSError):
        pass
    return pathlib.PurePath(path).as_posix()


def rel_to_root(path: pathlib.Path, root: pathlib.Path) -> str:
    """把**构建目录**相对化（用于命令回显 ⇒ 输出不含绝对路径）。

    ⚠ 在仓库**内**的构建目录（惯例：`build/…`）⇒ 相对路径**可直接复制粘贴**
      ⇒ 输出可复现；仓库**外**的构建目录 ⇒ 只能显示绝对路径（不可避免），
      报告中会照实标注，不假装没有。
    """
    try:
        return path.resolve().relative_to(root.resolve()).as_posix()
    except (ValueError, OSError):
        return str(path)


def scrub(text: str, root: pathlib.Path, build: pathlib.Path) -> str:
    """把正文里的**已知绝对路径前缀**替换成占位符（其余逐字保留）。

    ⚠ 命中消息的**正文**逐字保留是判据要求（要能指名到具体形态）；
      但消息里若嵌了机器专属绝对路径，输出就不再可复现 ⇒ 故只替换
      **仓库根**与**构建目录**这两个已知前缀，其余一个字不动。
    """
    out = text
    for needle, token in ((str(build.resolve()), "<build>"),
                           (str(root.resolve()), "<repo>")):
        if needle and needle in out:
            out = out.replace(needle, token)
    return out


def extract_loc(line: str) -> tuple[str, int, int]:
    """从一条栈帧行里抽出**最后一个** `path:line[:col]`（ASan 定位在帧里）。"""
    matches = list(LOC_RE.finditer(line))
    if not matches:
        return ("", 0, 0)
    m = matches[-1]
    col = int(m.group("col")) if m.group("col") else 0
    return (m.group("path"), int(m.group("line")), col)


# ══════════════════════════════════════════════════════════════════════════
#  扫描器（流式；ASan 报告的定位在**后续栈帧**里 ⇒ 需要前瞻窗口）
# ══════════════════════════════════════════════════════════════════════════
class Scanner:
    """流式扫描 ctest 输出，抽出 runtime error 命中 + ctest 摘要。"""

    # ASan 的 ERROR 行与它的栈帧之间最多隔几行（实测：紧邻，偶有 1 空行）
    FRAME_WINDOW = 40

    def __init__(self, root: pathlib.Path, build: pathlib.Path) -> None:
        self.root = root
        self.build = build
        self.res = ScanResult()
        self._pending: list[Finding] = []      # 等定位的 ASan/LSan 命中
        self._window = 0
        # 用例序号 → 用例名（并行时按**序号**归因，不按"当前"）
        self._test_by_num: dict[int, str] = {}

    def feed(self, raw_line: str) -> None:
        line = raw_line.rstrip("\r\n")

        # ── 用例序号表（`Start N: name` ⇒ N → name）─────────────────────
        # ⚠ **并行时输出是交错的** ⇒ 归因必须**按序号查表**，不能按"当前"。
        m = CTEST_START_RE.match(line)
        if m:
            self._test_by_num[int(m.group("idx"))] = m.group("name").strip()
        else:
            m = CTEST_RESULT_RE.match(line)
            if m:
                self.res.ctest_started += 1
                self._test_by_num[int(m.group("idx"))] = m.group("name").strip()

        # ⚠ **剥掉 ctest `-V` 的「用例序号: 」前缀**（实测踩过的坑）：
        #   不剥 ⇒ UBSan 行的路径会被解析成 `1: src/...` ⇒ 相对化做不对。
        #   剥之前先**记住序号** ⇒ 归因按序号查表（并行下也准）。
        pm = CTEST_LINE_PREFIX_RE.match(line)
        num = int(pm.group("num")) if pm else None
        line = CTEST_LINE_PREFIX_RE.sub("", line, count=1)
        test = self._test_by_num.get(num, "") if num is not None else ""

        # ── ctest 摘要 ───────────────────────────────────────────────────
        m = CTEST_SUMMARY_RE.search(line)
        if m:
            self.res.ctest_pct = int(m.group("pct"))
            self.res.ctest_failed = int(m.group("failed"))
            self.res.ctest_total = int(m.group("total"))

        # ── UBSan 的 `runtime error:` 行（判据的主来源）──────────────────
        m = UBSAN_RE.match(line)
        if m:
            raw = m.group("path").strip()
            path = relativize(raw, self.root, self.build)
            msg = scrub(m.group("msg"), self.root, self.build)
            # ⚠ **逐字内容保留 `runtime error:` 这段原文** ⇒ 渲染出来的行与
            #   消毒器原始日志行**逐字同形**（只是路径被相对化）⇒ 便于与
            #   历史证据件（如 enum_fixed_underlying_type.md 的 10 条）逐条对照。
            self.res.findings.append(Finding(
                "UBSAN", path, int(m.group("line")),
                int(m.group("col")) if m.group("col") else 0,
                f"runtime error: {msg}", test))
            return

        # ── UBSan 的 SUMMARY 行（同指一次错误 ⇒ 不并入判据计数）──────────
        if UBSAN_SUMMARY_RE.match(line):
            self.res.ubsan_summaries += 1
            return

        # ── ASan / LSan 的 ERROR 行（定位在后续栈帧里）───────────────────
        m = ASAN_RE.match(line)
        if m:
            tool = m.group("tool")
            kind = "LEAK" if tool == "LeakSanitizer" else "ASAN"
            msg = scrub(m.group("msg"), self.root, self.build)
            f = Finding(kind, "(栈帧待定)", 0, 0, f"ERROR: {tool}: {msg}", test)
            self.res.findings.append(f)
            self._pending.append(f)
            self._window = self.FRAME_WINDOW
            return

        # ── TSan（本构型不含 thread ⇒ 单独计数，不混入判据）──────────────
        if TSAN_RE.match(line):
            self.res.tsan_warnings += 1
            return

        # ── 给在等的 ASan 命中补定位（取窗口内第一条栈帧）────────────────
        if self._pending and FRAME_RE.match(line):
            path, ln, col = extract_loc(line)
            if path:
                for f in self._pending:
                    f.path = relativize(path, self.root, self.build)
                    f.line = ln
                    f.col = col
                self._pending = []
                self._window = 0
                return
        if self._pending:
            self._window -= 1
            if self._window <= 0:
                for f in self._pending:
                    f.path = "<无栈帧>"
                self._pending = []
                self._window = 0

    def finish(self) -> ScanResult:
        """流结束：未定位的 ASan 命中补占位（不留悬空）。"""
        for f in self._pending:
            if f.path == "(栈帧待定)":
                f.path = "<无栈帧>"
        self._pending = []
        return self.res


def scan_text(text: str, root: pathlib.Path, build: pathlib.Path) -> ScanResult:
    """扫描一段文本（供量具自检与反例自测直接调用）。"""
    sc = Scanner(root, build)
    for line in text.splitlines():
        sc.feed(line)
    return sc.finish()


# ══════════════════════════════════════════════════════════════════════════
#  构型标识（编译器 / 消毒器开关 / 旗串自检 / 源码时点）
# ══════════════════════════════════════════════════════════════════════════
def parse_cmake_cache(cache: pathlib.Path) -> dict:
    """解析 `CMakeCache.txt`（键 → 值）。"""
    out: dict = {}
    try:
        raw = cache.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return out
    for line in raw.splitlines():
        s = line.strip()
        if not s or s.startswith("//") or s.startswith("#"):
            continue
        if "=" not in s:
            continue
        key, _, val = s.partition("=")
        if ":" in key:
            key = key.split(":", 1)[0]
        out[key.strip()] = val
    return out


def compiler_banner(compiler: str) -> str:
    """编译器身份（`<compiler> --version` 的首行；**不含路径**）。"""
    exe = compiler
    if not exe or not os.path.isfile(exe):
        exe = shutil.which(compiler) or ""
    if not exe:
        return "(未知：编译器路径不可用)"
    try:
        out = subprocess.run([exe, "--version"], capture_output=True, text=True,
                             timeout=60)
    except (OSError, subprocess.SubprocessError):
        return "(未知：编译器不可执行)"
    first = (out.stdout or out.stderr or "").strip().splitlines()
    return first[0].strip() if first else "(未知：编译器无版本输出)"


def compiler_id_version(build: pathlib.Path, cache: dict) -> tuple[str, str]:
    """从 CMake 的编译器信息文件里取 `(ID, VERSION)`（取不到 ⇒ 空串）。"""
    files = sorted(build.glob("CMakeFiles/*/CMakeCXXCompiler.cmake"))
    for f in files:
        try:
            text = f.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        cid = re.search(r'set\(CMAKE_CXX_COMPILER_ID "([^"]*)"\)', text)
        cver = re.search(r'set\(CMAKE_CXX_COMPILER_VERSION "([^"]*)"\)', text)
        if cid:
            return (cid.group(1), cver.group(1) if cver else "")
    return ("", "")


def git_state(root: pathlib.Path) -> tuple[str, str]:
    """源码时点：`(短 SHA, 工作树状态)`。取不到 ⇒ `("未知", "未知")`。

    ⚠ **必须确认 root 本身就是仓库根**：若 root 只是仓库**子目录**
      （如隔离副本放在仓库的 `build/` 下）⇒ `git -C root rev-parse` 会
      **向上找到上层仓库** ⇒ 报出的 SHA **对不上这份树的内容**
      ⇒ ⇒ 那种情况下**必须说出来**（标「上层仓库」），否则时点标注是假的。
    """
    try:
        sha = subprocess.run(["git", "-C", str(root), "rev-parse", "--short", "HEAD"],
                             capture_output=True, text=True, timeout=60)
        if sha.returncode != 0:
            return ("未知", "未知")
        top = subprocess.run(["git", "-C", str(root), "rev-parse", "--show-toplevel"],
                             capture_output=True, text=True, timeout=60)
        if top.returncode == 0:
            top_path = pathlib.Path(top.stdout.strip()).resolve()
            if top_path != root.resolve():
                return (sha.stdout.strip(), "上层仓库（根非仓库根 ⇒ SHA 与本树内容不对应）")
        out = subprocess.run(["git", "-C", str(root), "status", "--porcelain"],
                             capture_output=True, text=True, timeout=60)
        dirty = "有未提交改动" if out.stdout.strip() else "干净"
        return (sha.stdout.strip(), dirty)
    except (OSError, subprocess.SubprocessError):
        return ("未知", "未知")


def collect_compile_commands(build: pathlib.Path) -> tuple[str, list[str]]:
    """收集编译命令（旗串自检的事实来源）。

    返回 `(来源名, 命令列表)`；两个来源都取不到 ⇒ `("无", [])`。
    ⚠ 优先 `compile_commands.json`（CMake 的事实来源）；退化到
      `CMakeFiles/**/flags.make` 里的 `CXX_FLAGS` 行。
    """
    cc = build / "compile_commands.json"
    if cc.is_file():
        try:
            data = json.loads(cc.read_text(encoding="utf-8", errors="replace"))
        except (OSError, ValueError):
            data = []
        cmds: list[str] = []
        for e in data if isinstance(data, list) else []:
            if not isinstance(e, dict):
                continue
            cmd = e.get("command")
            if isinstance(cmd, str):
                cmds.append(cmd)
                continue
            args = e.get("arguments")
            if isinstance(args, list):
                cmds.append(" ".join(str(a) for a in args))
        if cmds:
            return ("compile_commands.json", cmds)
    cmds = []
    for f in sorted(build.glob("CMakeFiles/**/*.flags.make")):
        try:
            text = f.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        for m in re.finditer(r"^CXX_FLAGS\s*=\s*(.+)$", text, re.M):
            cmds.append(m.group(1))
    if cmds:
        return ("CMakeFiles/**/flags.make", cmds)
    return ("无", [])


def check_sanitizer_flags(build: pathlib.Path, sanitizers: list[str]) -> dict:
    """旗串自检：逐条编译命令核对 `-fsanitize=<name>`。

    ⚠ **这是防假绿的第一道闸**：项目自带的 `xf_verify_toolchain()` 在
      **配置期**核对旗串；本函数在**运行期**复核"这棵构建树的编译命令
      里确实有旗串" ⇒ 两处独立 ⇒ 一处失效还有一处兜底。
    ⚠ 核验不到（没有编译命令可查）⇒ **判红**：没有证据支撑
      "消毒器跑过了"这句话。
    """
    source, cmds = collect_compile_commands(build)
    per: dict = {}
    missing_all = 0
    for name in sanitizers:
        flag = f"-fsanitize={name}"
        hit = sum(1 for c in cmds if flag in c)
        per[name] = hit
        missing_all += len(cmds) - hit
    ok = bool(cmds) and all(per[n] == len(cmds) for n in sanitizers)
    return {
        "source": source,
        "total": len(cmds),
        "per": per,
        "missing": missing_all,
        "ok": ok,
        "reason": "" if ok else (
            "无编译命令可核验 ⇒ 旗串是否存在无证据支撑"
            if not cmds else
            f"有 {missing_all} 条编译命令缺消毒器旗串 ⇒ 插桩不完整"
        ),
    }


def collect_identity(root: pathlib.Path, build: pathlib.Path, config: str) -> dict:
    """收集构型标识（编译器 / 消毒器开关 / 构建类型 / 源码时点）。"""
    cache = parse_cmake_cache(build / "CMakeCache.txt")
    san_raw = cache.get("XF_SANITIZE", "")
    sanitizers = [s.strip() for s in san_raw.split(",") if s.strip()]
    cid, cver = compiler_id_version(build, cache)
    sha, dirty = git_state(root)
    return {
        "config": config,
        "build_dir": build,
        "cache_found": bool(cache),
        "build_type": cache.get("CMAKE_BUILD_TYPE", "(未知)"),
        "sanitize_raw": san_raw,
        "sanitizers": sanitizers,
        "compiler_path": cache.get("CMAKE_CXX_COMPILER", ""),
        "compiler_id": cid,
        "compiler_version": cver,
        "compiler_banner": compiler_banner(cache.get("CMAKE_CXX_COMPILER", "")),
        "git_sha": sha,
        "git_dirty": dirty,
    }


# ══════════════════════════════════════════════════════════════════════════
#  判定
# ══════════════════════════════════════════════════════════════════════════
def judge(res: ScanResult, flag_ok: bool, flag_reason: str,
          timed_out: bool, ctest_rc: int) -> tuple[bool, list[str]]:
    """判定（**绿 = True**）。

    ⚠ **判据 = runtime error 条数 > 0 ⇒ 判红**（口径 ②）。
    ⚠ 另叠三条守门：旗串自检失败 / ctest 失败数 > 0 / 执行失败或超时
      —— 否则门禁会在"用例本身红了""消毒器没生效""门禁自己没跑完"
      这三种情形下给出**绿灯** ⇒ 假绿。
    """
    reasons: list[str] = []
    if res.n_runtime_errors > 0:
        reasons.append(
            f"runtime error 条数 {res.n_runtime_errors} > 0"
            f"（UBSan {res.n_ubsan} · ASan {res.n_asan} · LSan {res.n_leak}）"
            " ⇒ 判红（判据口径 ②）")
    if not flag_ok:
        reasons.append(f"旗串自检未通过：{flag_reason} ⇒ 判红")
    if res.ctest_failed > 0:
        reasons.append(f"ctest 失败用例 {res.ctest_failed} 个 ⇒ 判红")
    elif res.ctest_failed < 0:
        reasons.append("ctest 摘要缺失（未取到通过/失败计数）⇒ 判红（不可推定为绿）")
    if timed_out:
        reasons.append("门禁墙钟预算耗尽（超时）⇒ 判红")
    elif ctest_rc not in (0,):
        reasons.append(f"ctest 退出码 {ctest_rc}（非 0）⇒ 判红")
    if res.tsan_warnings > 0:
        reasons.append(f"ThreadSanitizer 告警 {res.tsan_warnings} 处 ⇒ 判红")
    return (not reasons, reasons)


# ══════════════════════════════════════════════════════════════════════════
#  报告渲染（**不含时间戳、不含绝对路径**）
# ══════════════════════════════════════════════════════════════════════════
def render_report(ident: dict, res: ScanResult, flags: dict, verdict: bool,
                  reasons: list[str], elapsed: float,
                  deterministic: bool = False) -> str:
    """渲染门禁报告。

    ⚠ **确定性纪律**：除 `[非确定性字段]` 的耗时行外，报告**逐字可复现**
      ⇒ 不含时间戳、不含绝对路径（路径已相对化）。
    """
    san = ident["sanitizers"]
    san_disp = ",".join(san) if san else "(未取到 XF_SANITIZE)"
    lines: list[str] = []
    lines.append("XF 消毒器门禁报告")
    lines.append("=" * 72)
    lines.append(f"构型标识      : {ident['config']} · 消毒器={san_disp} · "
                 f"构建类型={ident['build_type']}")
    lines.append(f"编译器        : {ident['compiler_banner']}")
    if ident["compiler_id"]:
        lines.append(f"编译器 ID/版本: {ident['compiler_id']} {ident['compiler_version']}")
    lines.append(f"消毒器开关    : XF_SANITIZE={ident['sanitize_raw'] or '(空)'}"
                 + (f" → {' '.join('-fsanitize=' + s for s in san)}" if san else ""))
    lines.append(f"源码时点      : git {ident['git_sha']} · 工作树 {ident['git_dirty']}")
    if flags["total"]:
        per = " · ".join(f"{k} {v}/{flags['total']}" for k, v in flags["per"].items())
        lines.append(f"旗串自检      : 来源 {flags['source']} · 编译命令 {flags['total']} 条 · "
                     f"命中 {per} ⇒ {'通过' if flags['ok'] else '未通过'}")
    else:
        lines.append(f"旗串自检      : 来源 {flags['source']} · 无编译命令可核验 ⇒ 未通过")
    if res.ctest_total >= 0:
        passed = res.ctest_total - res.ctest_failed
        lines.append(f"CTest 结果    : {res.ctest_total} 项 · 通过 {passed} · 失败 {res.ctest_failed}")
    else:
        lines.append("CTest 结果    : 摘要缺失（未取到通过/失败计数）")
    # ⚠ **口径交叉核对**：摘要里的总数与「实际跑出结果行的用例数」应当一致；
    #   不一致 ⇒ 有用例没跑完（如被超时打断）⇒ 必须**说出来**而不是默认它绿。
    if res.ctest_total >= 0 and res.ctest_started != res.ctest_total:
        lines.append(f"⚠ 用例计数交叉核对: 结果行 {res.ctest_started} 条 ≠ 摘要 "
                     f"{res.ctest_total} 项 ⇒ 有用例未跑完（超时/中断？）")
    lines.append(f"runtime error : {res.n_runtime_errors} 条"
                 f"（UBSan {res.n_ubsan} · ASan {res.n_asan} · LSan {res.n_leak}）"
                 f" · 去重后 {res.n_unique} 条")
    lines.append(f"判据口径      : 口径②（runtime error 条数 > 0 ⇒ 判红）"
                 f"；口径①（ctest 失败数）作为守门条件一并计入")
    if res.ubsan_summaries:
        lines.append(f"UBSan SUMMARY : {res.ubsan_summaries} 行（同指前述错误，不重复计数）")
    if res.tsan_warnings:
        lines.append(f"TSan 告警     : {res.tsan_warnings} 处")
    if res.findings:
        lines.append("")
        lines.append("runtime error 命中（逐条 · 文件:行 + 逐字内容）：")
        for f in res.findings:
            lines.append(f.render())
    if reasons:
        lines.append("")
        lines.append("判红理由：")
        for r in reasons:
            lines.append(f"  · {r}")
    lines.append("")
    lines.append(f"判定          : {'绿（门禁通过）' if verdict else '红（门禁不通过）'}")
    if not deterministic:
        lines.append(f"耗时          : {elapsed:.1f} s   [非确定性字段 · 不参与判定 · "
                     "消毒器构型的耗时不是性能数据]")
    return "\n".join(lines)


# ══════════════════════════════════════════════════════════════════════════
#  子进程执行（流式 + 墙钟预算）
# ══════════════════════════════════════════════════════════════════════════
class Deadline:
    """墙钟预算（门禁**自管**超时 ⇒ 不借用常规 ctest 的 300 s）。"""

    __slots__ = ("end",)

    def __init__(self, seconds: float) -> None:
        self.end = time.monotonic() + max(0.0, float(seconds))

    def remaining(self) -> float:
        return self.end - time.monotonic()

    def expired(self) -> bool:
        return self.remaining() <= 0.0


def run_streaming(argv: list[str], env: dict, deadline: Deadline | None,
                  scanner: Scanner | None = None,
                  cwd: pathlib.Path | None = None) -> tuple[int, bool]:
    """跑一个子进程并**流式**读它的输出（可选地喂给扫描器）。

    返回 `(退出码, 是否超时)`。
    ⚠ 超时 ⇒ 杀进程 ⇒ **自己**判红（不把超时伪装成"用例失败"）。
    """
    timed_out = {"v": False}

    def kill() -> None:
        timed_out["v"] = True
        try:
            proc.kill()
        except OSError:
            pass

    try:
        proc = subprocess.Popen(argv, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, env=env, cwd=cwd,
                                text=True, errors="replace", bufsize=1)
    except OSError as exc:
        print(f"  [执行失败] {argv[0]}: {exc}", file=sys.stderr)
        return (127, False)
    timer = None
    if deadline is not None:
        left = deadline.remaining()
        if left <= 0:
            kill()
        else:
            timer = threading.Timer(left, kill)
            timer.daemon = True
            timer.start()
    try:
        if proc.stdout is not None:
            for line in proc.stdout:
                if scanner is not None:
                    scanner.feed(line)
    finally:
        if timer is not None:
            timer.cancel()
        proc.wait()
    return (proc.returncode, timed_out["v"])


# ══════════════════════════════════════════════════════════════════════════
#  量具自检（正控 + 负控）
# ══════════════════════════════════════════════════════════════════════════
# ⚠ **正控探针的形态说明（实测得出，见证据件 §4）**：
#   「越界读取一个枚举值」要**真的被 UBSan 抓到**，必须满足两条：
#     ① 枚举**没有固定底层类型**（有固定底层类型 ⇒ 值域 = 底层类型值域
#        ⇒ 该值**合法** ⇒ 不是 UB ⇒ UBSan **不报**——实测 0 条）；
#     ② 越界值来自**运行时**（不是常量折叠得掉的常量）**且被装载**：
#        实测「局部变量装载」会被 GCC 折叠掉（0 条），而「**结构体字段装载**」
#        会真的触发（1 条）——这正是 XF 那 10 个红灯的形态
#        （`load of value 99, which is not a valid value for type 'XfEigenKind'`）。
PROBE_ENUM_PLAIN = """\
typedef enum E { A = 0, B = 1 } E;
struct S { E kind; };
int main() {
    volatile int src = 200;
    S s;
    s.kind = static_cast<E>(src);
    volatile int raw = static_cast<int>(s.kind);
    return raw == 200 ? 0 : 1;
}
"""

# 负控：同一形态，但**加了固定底层类型** ⇒ 该值合法 ⇒ 不是 UB ⇒ 0 条。
# ⚠ 这条负控同时是**裁定 198 根因修复的独立复现**（枚举加固定底层类型后，
#   同样的越界读取不再触发 UBSan）。
PROBE_ENUM_FIXED = """\
typedef enum E : int { A = 0, B = 1 } E;
struct S { E kind; };
int main() {
    volatile int src = 200;
    S s;
    s.kind = static_cast<E>(src);
    volatile int raw = static_cast<int>(s.kind);
    return raw == 200 ? 0 : 1;
}
"""

# 正控：有符号整数溢出（与枚举语义无关的确定性触发）
PROBE_OVERFLOW = """\
int main() {
    volatile int y = 1;
    y = y * 2147483647 * 2;
    return y == 0 ? 0 : 1;
}
"""

# 负控：干净程序
PROBE_CLEAN = """\
int main() {
    volatile int x = 1;
    x = x + 1;
    return x == 2 ? 0 : 1;
}
"""


def find_compiler() -> str:
    """找一个可用的 C++ 编译器（`$CXX` 优先）。"""
    env = os.environ.get("CXX", "").strip()
    if env:
        exe = shutil.which(env) or env
        if os.path.isfile(exe):
            return exe
    for name in ("g++", "c++", "clang++"):
        exe = shutil.which(name)
        if exe:
            return exe
    return ""


def run_probe(cc: str, workdir: pathlib.Path, name: str, source: str) -> tuple[int, str]:
    """编译并运行一个探针 ⇒ 返回 `(运行退出码, 合并后的输出)`。"""
    src = workdir / f"{name}.cpp"
    exe = workdir / name
    src.write_text(source, encoding="utf-8")
    cflags = ["-std=c++20", "-fsanitize=undefined", "-fno-omit-frame-pointer",
              "-g", "-O0"]
    cp = subprocess.run([cc] + cflags + [str(src), "-o", str(exe)],
                        capture_output=True, text=True, timeout=300)
    if cp.returncode != 0:
        return (-1, "COMPILE_FAILED\n" + (cp.stderr or ""))
    env = dict(os.environ)
    env["UBSAN_OPTIONS"] = "print_stacktrace=1:halt_on_error=0"
    rp = subprocess.run([str(exe)], capture_output=True, text=True, timeout=300,
                        env=env)
    return (rp.returncode, (rp.stdout or "") + (rp.stderr or ""))


def ctest_ok_fixture(res: ScanResult) -> ScanResult:
    """把扫描结果补成"一次**全过**的 ctest 运行"（自检里的负控需要它）。

    ⚠ **为什么要补**：真实门禁流程里 ctest 摘要必然存在；而"摘要缺失"
      是门禁的一条**守门**（不可推定为绿）⇒ ⇒ 自检的负控若不带摘要，
      会被这条守门判红 ⇒ 那测的就不是"runtime error 条数为 0 ⇒ 绿"，
      而是"摘要缺失 ⇒ 红" ⇒ **测错了东西**。
    """
    res.ctest_total = 68
    res.ctest_failed = 0
    res.ctest_pct = 100
    return res


class SelftestSuite:
    """极简断言套件（与 XF 自研 C++ 框架同款输出形态）。"""

    def __init__(self) -> None:
        self.asserts = 0
        self.failed = 0

    def check(self, cond: bool, msg: str) -> bool:
        self.asserts += 1
        if not cond:
            self.failed += 1
            print(f"  [FAIL] {msg}")
            return False
        return True

    def contains(self, text: str, needle: str, msg: str) -> bool:
        self.asserts += 1
        if needle not in text:
            self.failed += 1
            print(f"  [FAIL] {msg}（输出里没有 {needle!r}）")
            return False
        return True


def selftest() -> int:
    """量具自检：**正控**（真探针必须命中）+ **负控**（干净输入必须 0 条）。

    ⚠ 正控用**真编译真运行**的探针（不是合成文本）⇒ 证明的是"这条判据
      在真编译器上抓得住真 UB"，而不是"我的正则能匹配我编的字符串"。
    """
    s = SelftestSuite()
    root = pathlib.Path(__file__).resolve().parents[1]
    build = root / "build"
    cc = find_compiler()
    print("sanitizer_gate --selftest: 量具自检（正控 = 真探针 / 负控 = 干净输入）")
    if not cc:
        s.check(False, "找不到 C++ 编译器 ⇒ 正控无法执行 ⇒ 不放行"
                       "（不静默通过：没有编译器就等于没有牙齿）")
        print(f"sanitizer_gate --selftest: asserts={s.asserts} failed={s.failed}")
        return EXIT_RED
    s.check(True, "编译器可用")
    print(f"  编译器: {cc}")

    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_sanitizer_gate_selftest_"))
    try:
        # ── 正控 1：枚举越界读取（结构体字段装载 · 无固定底层类型）────────
        rc, out = run_probe(cc, tmp, "pos_enum", PROBE_ENUM_PLAIN)
        s.check(rc >= 0, f"正控探针（枚举越界）应编译通过，实际 rc={rc}")
        res = scan_text(out, root, build)
        s.check(res.n_ubsan >= 1,
                f"正控探针（枚举越界）应报 UBSan runtime error，实际 {res.n_ubsan} 条")
        s.check(res.n_runtime_errors >= 1,
                f"正控探针的 runtime error 总数应 ≥ 1，实际 {res.n_runtime_errors}")
        s.contains(out, "runtime error:", "正控探针输出应含 `runtime error:` 行")
        s.contains(out, "not a valid value for type",
                   "正控探针应是枚举类越界读取")
        if res.findings:
            f0 = res.findings[0]
            s.check(f0.line > 0, f"正控命中的行号应 > 0，实际 {f0.line}")
            s.check(f0.path.endswith(".cpp"),
                    f"正控命中的文件应是 .cpp，实际 {f0.path}")
        # 判据通道有牙齿：正控样本 ⇒ 判红
        ok, reasons = judge(res, True, "", False, 0)
        s.check(not ok, "正控样本必须判红")
        s.check(any("runtime error" in r for r in reasons),
                "判红理由必须指名 runtime error 条数")

        # ── 负控 1：同形态 + 固定底层类型 ⇒ 该值合法 ⇒ 0 条 ──────────────
        rc, out = run_probe(cc, tmp, "neg_enum_fixed", PROBE_ENUM_FIXED)
        s.check(rc >= 0, f"负控探针（固定底层类型）应编译通过，实际 rc={rc}")
        res_fixed = scan_text(out, root, build)
        s.check(res_fixed.n_runtime_errors == 0,
                f"负控探针（固定底层类型）应为 0 条 runtime error，"
                f"实际 {res_fixed.n_runtime_errors}")
        ok, _ = judge(ctest_ok_fixture(res_fixed), True, "", False, 0)
        s.check(ok, "负控样本必须判绿")

        # ── 正控 2：有符号整数溢出（与枚举语义无关）──────────────────────
        rc, out = run_probe(cc, tmp, "pos_overflow", PROBE_OVERFLOW)
        s.check(rc >= 0, f"正控探针（有符号溢出）应编译通过，实际 rc={rc}")
        res_ovf = scan_text(out, root, build)
        s.check(res_ovf.n_runtime_errors >= 1,
                f"正控探针（有符号溢出）应有 runtime error，实际 {res_ovf.n_runtime_errors}")
        s.contains(out, "runtime error:", "正控探针（有符号溢出）输出应含 `runtime error:`")

        # ── 负控 2：干净程序 ⇒ 0 条 ⇒ 判绿 ───────────────────────────────
        rc, out = run_probe(cc, tmp, "neg_clean", PROBE_CLEAN)
        s.check(rc >= 0, f"负控探针（干净程序）应编译通过，实际 rc={rc}")
        res_clean = scan_text(out, root, build)
        s.check(res_clean.n_runtime_errors == 0,
                f"负控探针（干净程序）应为 0 条 runtime error，"
                f"实际 {res_clean.n_runtime_errors}")
        ok, _ = judge(ctest_ok_fixture(res_clean), True, "", False, 0)
        s.check(ok, "负控样本（干净程序）必须判绿")

        # ── 空输入 ⇒ 判绿（不得因"没数据"而假红，也不得因"没数据"而假绿）──
        res_empty = scan_text("", root, build)
        s.check(res_empty.n_runtime_errors == 0, "空输入应为 0 条 runtime error")
        ok, reasons = judge(res_empty, True, "", False, 0)
        s.check(not ok, "空输入缺 ctest 摘要 ⇒ 守门应判红（不可推定为绿）")

        # ── 输出确定性：同一输入两次渲染逐字相同 ───────────────────────
        ident = {"config": "selftest", "build_type": "(自检)", "sanitizers": ["undefined"],
                 "sanitize_raw": "undefined", "compiler_banner": "(自检)",
                 "compiler_id": "", "compiler_version": "", "git_sha": "(自检)",
                 "git_dirty": "(自检)"}
        flags = {"source": "compile_commands.json", "total": 1, "per": {"undefined": 1},
                 "missing": 0, "ok": True, "reason": ""}
        r1 = render_report(ident, res, flags, True, [], 1.0, deterministic=True)
        r2 = render_report(ident, res, flags, True, [], 2.0, deterministic=True)
        s.check(r1 == r2, "同一输入两次渲染（deterministic 模式）应逐字相同")
        s.check("耗时" not in r1, "deterministic 模式不应输出耗时行")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"sanitizer_gate --selftest: asserts={s.asserts} failed={s.failed}")
    return EXIT_RED if s.failed else EXIT_GREEN


# ══════════════════════════════════════════════════════════════════════════
#  CLI
# ══════════════════════════════════════════════════════════════════════════
EPILOG = """\
判定口径（两条，必须分清）
  口径①（ctest 通过/失败数）：只反映"用例是否被判失败"。
      ⚠ UBSan 默认不中止（除非 halt_on_error=1）⇒ recover 模式下"打了
        runtime error 却仍然通过"的用例会让口径①报绿 ⇒ 口径①不能单独
        作为"存在 UB"的判据。
  口径②（runtime error 条数）：**本门禁的判据用它** ⇒ 与 halt_on_error
      无关 ⇒ recover 模式下照样抓得到。

判定 = 口径②（runtime error 条数 > 0 ⇒ 判红），并叠加三条守门：
  · 旗串自检失败（核验不到 -fsanitize=<name> 真的在编译命令里 ⇒ 不产出读数）
  · ctest 失败数 > 0
  · 门禁自身执行失败或墙钟预算耗尽（超时 ⇒ 自己判红）
  ⇒ 否则门禁会在"用例本身红了""消毒器没生效""门禁没跑完"时给出绿灯（假绿）。

退出码
  0 = 绿（门禁通过）    1 = 红（门禁不通过）    2 = 未执行 / 用法错误

默认档（不带 --run）**只出计划**：不构型、不跑、不产出读数 ⇒ 退出码 2
（明确"未执行"而不是给一个容易被误当成"通过"的 0）。

复现（联合构型）
  cmake --preset asan-ubsan -B build/w29_asan_ubsan
  cmake --build build/w29_asan_ubsan -j 8
  python3 tools/sanitizer_gate.py --build-dir build/w29_asan_ubsan \\
      --config asan-ubsan --run --timeout 3600
"""


def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(
        prog="sanitizer_gate.py",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        description="XF 消毒器联合构型门禁（JOINT-SANITIZER-GATE）："
                    "显式构型 + 自管超时 + runtime error 计数判据。",
        epilog=EPILOG)
    ap.add_argument("--root", default="",
                    help="仓库根目录（默认：脚本所在仓库的根）")
    ap.add_argument("--build-dir", default="",
                    help="构建目录（默认：<root>/build/asan-ubsan）"
                         "—— 只读，不构型")
    ap.add_argument("--config", default="asan-ubsan",
                    help="构型名（写入报告的构型标识；默认 asan-ubsan）")
    ap.add_argument("--preset", default="",
                    help="CMake 预设名（仅 --configure 用；如 asan-ubsan）")
    ap.add_argument("--configure", action="store_true",
                    help="**显式**执行 cmake 配置（默认不构型）")
    ap.add_argument("--build", action="store_true",
                    help="**显式**执行 cmake --build（默认不构建）")
    ap.add_argument("--run", action="store_true",
                    help="**显式**执行 ctest（默认不跑 ⇒ 只出计划）")
    ap.add_argument("--jobs", type=int, default=1,
                    help="ctest 并发度（默认 1 ⇒ 串行；构建并行度同此值）")
    ap.add_argument("--filter", default="",
                    help="ctest -R 正则（默认：全量；例：unit_linalg）")
    ap.add_argument("--timeout", type=float, default=3600.0,
                    help="门禁**自管**的墙钟预算（秒，默认 3600）"
                         "—— 超时自己判红，不借用常规 ctest 的 TIMEOUT 300")
    ap.add_argument("--ctest-timeout", type=float, default=1800.0,
                    help="ctest **单用例**超时（秒，默认 1800）")
    ap.add_argument("--ubsan-halt-on-error", type=int, choices=(0, 1), default=1,
                    help="UBSAN_OPTIONS 的 halt_on_error（默认 1 ⇒ 首错即中止）")
    ap.add_argument("--ubsan-print-stacktrace", type=int, choices=(0, 1), default=1,
                    help="UBSAN_OPTIONS 的 print_stacktrace（默认 1）")
    ap.add_argument("--asan-options", default=DEFAULT_ASAN_OPTIONS,
                    help="ASAN_OPTIONS（默认与项目 asan-ubsan 预设一致）")
    ap.add_argument("--deterministic", action="store_true",
                    help="抑制非确定性的耗时行 ⇒ 输出**逐次逐字相同**")
    ap.add_argument("--selftest", action="store_true",
                    help="量具自检（正控 = 真探针必须命中 / 负控 = 干净输入必须 0 条）")
    return ap


def main() -> int:
    ap = build_parser()
    args = ap.parse_args()
    if args.selftest:
        return selftest()

    root = pathlib.Path(args.root).resolve() if args.root else \
        pathlib.Path(__file__).resolve().parents[1]
    build = pathlib.Path(args.build_dir).resolve() if args.build_dir else \
        root / "build" / "asan-ubsan"
    deadline = Deadline(args.timeout)

    # ── 计划模式（默认档）：不构型、不跑，只报"将要做什么" ──────────────
    build_disp = rel_to_root(build, root)
    if not args.run and not args.configure and not args.build:
        ident = collect_identity(root, build, args.config)
        print("XF 消毒器门禁 · 计划（默认档）")
        print("=" * 72)
        print(f"构型标识      : {ident['config']} · "
              f"消毒器={ident['sanitize_raw'] or '(未取到)'} · "
              f"构建类型={ident['build_type']}")
        print(f"构建目录      : {build_disp}")
        print(f"旗串自检      : {'通过' if check_sanitizer_flags(build, ident['sanitizers'])['ok'] else '未通过'}")
        print(f"将要执行      : ctest --test-dir {build_disp} -V "
              f"--timeout {int(args.ctest_timeout)} "
              f"{('-R ' + args.filter) if args.filter else '(全量)'}")
        print(f"墙钟预算      : {args.timeout:.0f} s（超时 ⇒ 门禁自己判红）")
        print("")
        print("状态          : **未执行**（默认档不构型、不跑、不产出读数）")
        print("              ⇒ 需要显式 --run 才是门禁判定（退出码 2 ≠ 通过）")
        return EXIT_NOT_RUN

    if not build.is_dir():
        print(f"  [执行失败] 构建目录不存在：{build}", file=sys.stderr)
        return EXIT_RED

    env = dict(os.environ)
    env["UBSAN_OPTIONS"] = (f"print_stacktrace={args.ubsan_print_stacktrace}:"
                             f"halt_on_error={args.ubsan_halt_on_error}")
    env["ASAN_OPTIONS"] = args.asan_options

    # ── 显式配置 / 构建 ────────────────────────────────────────────────
    if args.configure:
        if args.preset:
            cmd = ["cmake", "--preset", args.preset, "-B", build_disp]
        else:
            cmd = ["cmake", "-S", rel_to_root(root, root), "-B", build_disp,
                   "-DCMAKE_BUILD_TYPE=Dev"]
        print(f"[配置] {' '.join(cmd)}")
        rc, to = run_streaming(cmd, env, deadline, None, cwd=root)
        if rc != 0 or to:
            print(f"  [执行失败] configure rc={rc} 超时={to}", file=sys.stderr)
            return EXIT_RED
    if args.build:
        cmd = ["cmake", "--build", build_disp, "-j", str(max(1, args.jobs))]
        print(f"[构建] {' '.join(cmd)}")
        rc, to = run_streaming(cmd, env, deadline, None, cwd=root)
        if rc != 0 or to:
            print(f"  [执行失败] build rc={rc} 超时={to}", file=sys.stderr)
            return EXIT_RED

    ident = collect_identity(root, build, args.config)
    if not ident["sanitizers"]:
        print("  [执行失败] 构建目录的 CMakeCache 里没有 XF_SANITIZE ⇒ "
              "无法判定构型 ⇒ 判红（不静默按'无消毒器'跑一遍）", file=sys.stderr)
        return EXIT_RED

    flags = check_sanitizer_flags(build, ident["sanitizers"])

    scanner = Scanner(root, build)
    cmd = ["ctest", "--test-dir", str(build), "-V",
           "--timeout", str(int(args.ctest_timeout))]
    if args.filter:
        cmd += ["-R", args.filter]
    if args.jobs > 1:
        cmd += ["-j", str(args.jobs)]
    # ⚠ **命令回显用相对路径** ⇒ 输出不含绝对路径（实测踩到：回显里的
    #   绝对构建目录会让"输出逐次相同且不含绝对路径"这条承诺破掉）。
    print(f"[ctest] ctest --test-dir {build_disp} -V "
          f"--timeout {int(args.ctest_timeout)} "
          f"{('-R ' + args.filter) if args.filter else ''}"
          f"{(' -j ' + str(args.jobs)) if args.jobs > 1 else ''}")
    t0 = time.monotonic()
    ctest_rc, timed_out = run_streaming(cmd, env, deadline, scanner, cwd=root)
    elapsed = time.monotonic() - t0
    res = scanner.finish()

    verdict, reasons = judge(res, flags["ok"], flags["reason"], timed_out, ctest_rc)
    print(render_report(ident, res, flags, verdict, reasons, elapsed,
                        deterministic=args.deterministic))
    return EXIT_GREEN if verdict else EXIT_RED


if __name__ == "__main__":
    sys.exit(main())
