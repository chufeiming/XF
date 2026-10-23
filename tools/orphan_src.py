#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/orphan_src.py
#  模块:   tools / gate（构建接线覆盖普查 · 判红档）
#  职责:   列出 `src/` 下**未接线**的 `.cpp`（树上有、构建外）——即「孤儿实现」，
#          按「孤儿目录 / 疑似在飞」分档报告，并打印扫描基数；
#          **判红档**（默认）：未豁免的孤儿 ⇒ 判红（退出码 1）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **本工具要堵的缺口是「目标未编」**：XF 有十三道门禁，而 `lint.py` /
#      `plancheck.py` / `depscan.py` / `ghostapi.py` **全部照扫** `src/` 下的
#      每一个 `.cpp` —— 包括那些**根本没有进 `src/CMakeLists.txt`** 的文件。
#      ⇒ 新增实现忘了接线 ⇒ 它不被编译、不被链接、不产生任何符号 ⇒
#      ⇒ 而四道门禁**全绿** ⇒ 这正是「**全绿本身没有信息量**」的典型形态。
#
#      **口径**（与 `tools/gen_stub.py` 的 `built_sources()` 同口径）：
#      「构建内」= 在 `src/CMakeLists.txt` 的 `SOURCES` 里逐行列出的 `*.cpp`
#      ∪ `file(GLOB_RECURSE …)` 模式所覆盖目录下的全部 `*.cpp`。
#
#      ⚠ **为什么自己实现一份解析**（而不是 `import gen_stub`）：
#        审计器**不得复用被审计者的解析器**——若两处共用同一份解析实现，
#        解析器的缺陷对审计器**不可见**（自己审自己）。故本工具独立实现
#        同规则的解析，再用 `--cross-check` 与 `gen_stub.built_sources()`
#        **逐项对照**：差异必须为 0，或被逐条解释。
#        ⚠ 这是**刻意的二重实现**，不是重复劳动：两者角色不同
#        （gen_stub = 清单的**消费者**；本工具 = 清单的**审计者**）。
#
#      **三档 CLI**（⚠ 常规档 ≠ 诊断档，与全仓 `--strict` 语义一致）：
#        · 默认（**判红档 / 门禁档**）：未豁免的孤儿 / `[O000]` 前提异常 /
#          `[O003]` 清单声明但树内缺失 / 白名单缺失或格式错 ⇒ **退出码 1**。
#        · `--report`（**首档只报告**）：只打印，**退出码恒为 0**（裁定 227 首档口径）。
#        · `--strict`（**诊断档**）：把**软阈告警**（过期登记行 / 空转登记行）
#          也按判红处理 ⇒ 证明软阈没被吞掉 ⇒ **不作门禁档**（AGENTS.md §2.1）。
#
#      ⚠ **「在飞实现白名单」机制**（裁定 227 ⑤ 的前置条件）：
#        判红第一天就会有「在飞实现」（树上有、构建外）被误报 ⇒ ⇒ ⇒ 必须先有
#        豁免通道，否则这次改动等于制造假红。白名单 = `docs/BACKLOG/inflight_allowlist.txt`
#        （**放 `docs/` 不放 `src/`** ⇒ 不被 lint/plancheck/depscan 扫到）。
#        每行格式：`路径 | 登记日期 | 过期日期 | 原因（为什么它不是孤儿） | 登记裁定号 [| 队列项]`
#        · **登记 ≠ 豁免**：每行必带 `expires` ⇒ **过期即失效** ⇒ 该 `.cpp`
#          重新变成孤儿 ⇒ **自动判红**（不靠人工记得删）。
#        · **白名单自身的过期条数走软阈告警**（`[W001]`）⇒ **不判红**
#          ⇒ 避免「白名单过期」本身变成一个让 CI 恒红的理由。
#        · **格式错的行不豁免且判红**（`[O011]`）⇒ 静默忽略 = 登记人以为豁免了、
#          实际没豁免 ⇒ 白名单会变成新的静默缺口。
#
#      ⚠ **基数必须打印**：基数为 0 时「什么都没检查却显示通过」是最恶劣的
#        假绿（`24 篇 §8`）⇒ 本工具每次都打印 总数 / 构建内 / 差集；
#        **判红档把 `[O000]` 转为真红**（裁定 227 ②）。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/dataclasses/datetime/importlib/os/
#          pathlib/re/shutil/subprocess/sys/tempfile）
#  导出:   main()（CLI：--root / --report / --strict / --selftest / --cross-check /
#                  --allowlist）
#  不变量: ① **判红档（默认）**：未豁免的孤儿 / `[O000]` / `[O003]` / 白名单缺失或
#               格式错 ⇒ 退出码 1；**首档（`--report`）退出码恒为 0**
#          ② 每次运行都打印扫描基数（总数 / 构建内 / 差集）
#          ③ 幂等：同一棵树重复运行输出逐字节相同（不打印时间戳 / 绝对路径）
#             ⚠ **唯一例外**：白名单到期判定依赖**当前日期** ⇒ 跨日重跑可能不同
#               （故输出里打印「过期基准日」）
#          ④ 零第三方依赖（仅标准库）
#          ⑤ `--selftest` 的阳性对照**只在临时副本**上做（主树 `src/` 只读）
#          ⑥ **白名单登记 ≠ 豁免**：每行带 `expires` + 登记裁定号 ⇒ 过期自动判红
#  线程:   immutable（纯函数式扫描，无共享可变状态）
#  变更:
#      2026-10-23  rev1  初版（队列项 GATE-ORPHAN-CPP-REPORT · 首档只报告）
#      2026-10-24  rev2  **判红档**（队列项 GATE-ORPHAN-CPP-RED）+ 在飞实现白名单
#                     机制（`expires` + 登记裁定号 · 过期自动判红 · 自身过期软阈告警）
#                     · `[O000]` / `[O003]` 转真红 · 新增 `--report` / `--strict` 档
#==============================================================================
from __future__ import annotations

import argparse
import dataclasses
import datetime
import importlib.util
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

TOOL_VERSION = "rev2"

# 在飞实现白名单（**放 `docs/` 不放 `src/`**：放 `src/` 会被 lint/plancheck/depscan 扫到）
ALLOWLIST_RELPATH = "docs/BACKLOG/inflight_allowlist.txt"

# ── 构建清单解析规则（**照抄** `tools/gen_stub.py` 的 `built_sources()`）────
# ⚠ 这两条正则**必须与参照实现逐字一致**：`--cross-check` 就是靠它们比对。
#   一旦本工具单方面改口径，对照就会报差异 ⇒ 那正是对照机制存在的意义。
CPP_TOKEN_RE = re.compile(r"(?m)^\s*([A-Za-z0-9_][A-Za-z0-9_./-]*\.cpp)\s*$")
GLOB_RE = re.compile(
    r"file\s*\(\s*GLOB(?:_RECURSE)?\s+[^)]*?\$\{CMAKE_CURRENT_SOURCE_DIR\}/"
    r"([A-Za-z0-9_][A-Za-z0-9_./-]*?)/\*\.cpp")

# 白名单的日期字段（ISO `YYYY-MM-DD` ⇒ 字典序 == 时间序，可直接比较）
DATE_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")

# 正控探针（在**临时副本**里生成；主树不含这两个文件）
PROBE_IN_EXISTING_DIR = "Mesh/Mesh/XfOrphanProbe.cpp"      # 同目录另有已接线实现
PROBE_IN_NEW_DIR = "XfProbeLayer/Probe/XfOrphanProbe2.cpp"  # 整目录未接线

PROBE_SOURCE = """//==============================================================================
//  XF — 正控探针（`tools/orphan_src.py --selftest` 专用）
//------------------------------------------------------------------------------
//  文件:   XfOrphanProbe.cpp
//  模块:   src / 正控探针
//  职责:   故意**不接线**，用于证明「未接线的 .cpp 必须被报出」
//  版权:   Copyright (c) 2026 XF Project, Apache-2.0
//------------------------------------------------------------------------------
//  说明:   本文件只存在于临时副本里 ⇒ 永远不被编译 ⇒ 永远不产生任何符号。
//==============================================================================
namespace {

int orphan_probe_value()
{
    return 42;
}

}  // namespace
"""


class ManifestError(RuntimeError):
    """构建清单（`src/CMakeLists.txt`）解析失败。

    ⚠ 这类失败**不得**退化成「全树都算孤儿」——那会把解析故障伪装成
      「仓库里有 78 个孤儿」的假阳性洪水，比假绿更难查。
    ⇒ 故解析失败 ⇒ 差集**标为不可判定**，并在输出里显式标注。
    """


@dataclasses.dataclass
class ScanResult:
    """一次扫描的全部读数（**不可变**，便于断言与对照）。"""

    root: pathlib.Path
    total: int = 0                      # 树内 `src/**/*.cpp` 总数
    wired: int = 0                      # 构建内 `.cpp` 数
    tree: list = dataclasses.field(default_factory=list)      # 树内 `.cpp` 全表
    orphan: list = dataclasses.field(default_factory=list)   # 差集（相对 src/）
    orphan_known: bool = True            # False = 差集不可判定（清单解析失败）
    explicit: list = dataclasses.field(default_factory=list)  # 清单显式成员
    globs: list = dataclasses.field(default_factory=list)      # GLOB 目录前缀
    declared: int = 0                   # 清单声明成员数（含 GLOB 解析出的文件）
    missing: list = dataclasses.field(default_factory=list)    # 声明了但树内不存在
    problems: list = dataclasses.field(default_factory=list)   # [O000] 前提异常


@dataclasses.dataclass
class AllowEntry:
    """白名单的一行登记（**每行必须自解释**）。"""

    path: str          # 仓内相对路径（`src/...`）；以 `/` 结尾 ⇒ 该目录整批
    registered: str    # 登记日期 YYYY-MM-DD
    expires: str       # 过期日期 YYYY-MM-DD（**过期即失效 ⇒ 自动判红**）
    reason: str        # 原因：**为什么它不是孤儿**（在飞队列项 / 实现批次）
    ruling: str        # 登记裁定号
    item: str = ""     # 队列项 id（可选）
    lineno: int = 0    # 行号（报错要能定位）


@dataclasses.dataclass
class Allowlist:
    """白名单文件的解析结果（**不可变**）。"""

    path: pathlib.Path
    present: bool = True
    entries: list = dataclasses.field(default_factory=list)
    malformed: list = dataclasses.field(default_factory=list)  # (行号, 原行, 原因)


@dataclasses.dataclass
class Verdict:
    """判定结果：违规（判红）/ 软阈告警（不判红）/ 已豁免。"""

    violations: list = dataclasses.field(default_factory=list)  # (码, 说明)
    warnings: list = dataclasses.field(default_factory=list)    # (码, 说明)
    exempted: list = dataclasses.field(default_factory=list)    # (文件, 登记行)
    expired_entries: list = dataclasses.field(default_factory=list)
    idle_entries: list = dataclasses.field(default_factory=list)


def parse_manifest(root: pathlib.Path) -> tuple:
    """解析 `src/CMakeLists.txt` → (显式成员集合, GLOB 目录前缀列表)。

    解析规则**照抄** `tools/gen_stub.py` 的 `built_sources()`：① 剥 `#` 行注释；
    ② 只认「整行只有一个路径且以 `.cpp` 结尾」的显式成员；③ `file(GLOB…)`
    的模式转成**目录前缀规则**。
    """
    cm = root / "src" / "CMakeLists.txt"
    try:
        text = cm.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as exc:
        raise ManifestError(f"读不到 {cm.as_posix()}：{exc}") from exc
    lines = []
    for line in text.splitlines():
        h = line.find("#")           # CMake 行注释（路径里不含 '#'）
        lines.append(line[:h] if h >= 0 else line)
    body = "\n".join(lines)
    explicit = set(CPP_TOKEN_RE.findall(body))
    globs = sorted(set(GLOB_RE.findall(body)))
    if not explicit and not globs:
        raise ManifestError(
            f"{cm.as_posix()} 里读不出任何构建成员"
            f"（显式 {len(explicit)} 个 / GLOB {len(globs)} 个）——清单解析失败")
    return explicit, globs


def scan_tree(src: pathlib.Path) -> list:
    """`src/` 下的全部 `.cpp`（相对 `src/` 的 posix 路径，显式排序）。"""
    if not src.is_dir():
        return []
    return sorted(p.relative_to(src).as_posix() for p in src.rglob("*.cpp")
                  if p.is_file())


def in_build(rel: str, explicit: set, globs: list) -> bool:
    """rel 是相对 `src/` 的 posix 路径（如 `Linalg/Eigen/Eigen.cpp`）。"""
    if rel in explicit:
        return True
    return any(rel.startswith(g + "/") for g in globs)


def scan(root: pathlib.Path) -> ScanResult:
    """扫描一棵仓：树内 `.cpp` 集合 vs 构建内集合 ⇒ 差集。"""
    res = ScanResult(root=root)
    src = root / "src"
    tree = scan_tree(src)
    res.total = len(tree)
    res.tree = list(tree)
    if not src.is_dir():
        res.orphan_known = False
        res.problems.append(f"实现层缺失（{src.as_posix()} 不是目录）")
        return res
    try:
        explicit, globs = parse_manifest(root)
    except ManifestError as exc:
        res.orphan_known = False
        res.problems.append(f"构建清单解析失败：{exc}")
        return res
    res.explicit = sorted(explicit)
    res.globs = list(globs)
    wired = [r for r in tree if in_build(r, explicit, globs)]
    res.wired = len(wired)
    res.orphan = [r for r in tree if not in_build(r, explicit, globs)]
    # 清单声明了、但树内不存在的成员（另一种缺口：接线指向了不存在的文件）
    declared = set(explicit)
    for g in globs:
        for r in tree:
            if r.startswith(g + "/"):
                declared.add(r)
    res.declared = len(declared)
    res.missing = sorted(declared - set(tree))
    if res.total == 0:
        res.problems.append("树内 `.cpp` 总数为 0 —— 本次未检查任何实现文件")
    if res.wired == 0:
        res.problems.append("构建内 `.cpp` 数为 0 —— 构建清单解析结果为空")
    return res


def classify(orphan: list, tree: list) -> tuple:
    """把差集分成两档 → (孤儿目录[(目录, 文件列表)], 疑似在飞[文件])。

    判据：**该文件所在目录下的全部 `.cpp` 都是孤儿** ⇒ 整目录未接线
    （如当年的 `src/Field/Data/`）；否则 ⇒ 该目录另有已接线实现 ⇒ 单文件
    疑似在飞（如「实现已写好但还没接线」的在飞实现）。
    """
    orphan_set = set(orphan)
    by_dir = {}
    for r in tree:
        d = r.rsplit("/", 1)[0] if "/" in r else ""
        by_dir.setdefault(d, []).append(r)
    orphan_dirs = []
    inflight = []
    dirs = sorted({r.rsplit("/", 1)[0] if "/" in r else "" for r in orphan})
    for d in dirs:
        files = sorted(r for r in orphan
                       if (r.rsplit("/", 1)[0] if "/" in r else "") == d)
        siblings = by_dir.get(d, [])
        if siblings and all(s in orphan_set for s in siblings):
            orphan_dirs.append((d, files))
        else:
            inflight.extend(files)
    return orphan_dirs, inflight


# ── 在飞实现白名单 ────────────────────────────────────────────────────────────
def today_iso() -> str:
    """今天（本地日期）· ISO 形式 —— 白名单到期判定的**基准日**（须打印）。"""
    return datetime.date.today().isoformat()


def parse_allowlist(path: pathlib.Path) -> Allowlist:
    """解析在飞实现白名单文件。

    行格式（`|` 分隔，**至少 5 段**）：
        `路径 | 登记日期 | 过期日期 | 原因（为什么它不是孤儿） | 登记裁定号 [| 队列项]`
    · `#` 开头与空行是注释。
    · 路径以 `src/` 开头（仓内相对路径）；**以 `/` 结尾 ⇒ 整目录批次**。
    · ⚠ **格式错的行不豁免且判红**（`[O011]`）⇒ 绝不「静默忽略」
      （静默忽略 = 登记人以为豁免了、实际没豁免 ⇒ 白名单变成新的静默缺口）。
    """
    al = Allowlist(path=path, present=path.is_file())
    if not al.present:
        return al
    try:
        text = path.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError) as exc:
        al.malformed.append((0, "", f"读不到白名单文件：{exc}"))
        return al
    seen = set()
    for lineno, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = [p.strip() for p in line.split("|")]
        if len(parts) < 5:
            al.malformed.append((lineno, line, "字段不足 5 段"
                                 "（路径|登记日期|过期日期|原因|登记裁定号）"))
            continue
        if len(parts) > 6:
            al.malformed.append((lineno, line, "字段多于 6 段"
                                 "（第 6 段只应是队列项）⇒ 疑有未转义的 `|`"))
            continue
        p, reg, exp, reason, ruling = parts[0], parts[1], parts[2], parts[3], parts[4]
        item = parts[5] if len(parts) > 5 else ""
        if not p.startswith("src/") or ".." in p.split("/"):
            bad = "路径必须是以 `src/` 开头的仓内相对路径"
        elif not DATE_RE.match(reg):
            bad = "登记日期必须是 YYYY-MM-DD"
        elif not DATE_RE.match(exp):
            bad = "过期日期必须是 YYYY-MM-DD"
        elif exp < reg:
            bad = "过期日期早于登记日期"
        elif not reason:
            bad = "原因（为什么它不是孤儿）不得为空"
        elif not ruling:
            bad = "登记裁定号不得为空"
        elif p in seen:
            bad = "重复登记同一路径"
        else:
            bad = ""
        if bad:
            al.malformed.append((lineno, line, bad))
            continue
        seen.add(p)
        al.entries.append(AllowEntry(path=p, registered=reg, expires=exp,
                                     reason=reason, ruling=ruling, item=item,
                                     lineno=lineno))
    return al


def entry_expired(entry: AllowEntry, today: str) -> bool:
    """登记行是否已过期（**过期即失效**：不再豁免任何文件）。"""
    return entry.expires < today


def entry_exempts(entry: AllowEntry, full_path: str) -> bool:
    """登记行是否覆盖该文件（`full_path` = 仓内相对路径，如 `src/Mesh/A.cpp`）。"""
    if entry.path.endswith("/"):
        return full_path.startswith(entry.path)
    return full_path == entry.path


def judge(res: ScanResult, al: Allowlist, today: str) -> Verdict:
    """判定：未豁免的孤儿 ⇒ 违规（判红）；软阈项 ⇒ 只告警。"""
    v = Verdict()
    # [O000] 前提异常 ⇒ **真红**（裁定 227 ②：判红档落地时该条转真红）
    for p in res.problems:
        v.violations.append(("O000", p))
    # [O003] 清单声明了但树内不存在 ⇒ 真红（构建期也会直接失败）
    for m in res.missing:
        v.violations.append(("O003", f"清单声明但树内不存在：src/{m}"))
    # [O010] 白名单文件缺失 ⇒ 真红（**前提缺失 ⇒ 判红**，与裁定 202 同族）
    if not al.present:
        v.violations.append(("O010", f"在飞实现白名单不存在：{al.path.as_posix()}"
                                   "（豁免机制缺失 ⇒ 判红）"))
    # [O011] 白名单格式错 ⇒ 真红（格式错的行**不豁免**）
    for lineno, line, why in al.malformed:
        v.violations.append(("O011", f"白名单第 {lineno} 行格式非法（{why}）：{line}"))
    # ── 豁免匹配（**只有未过期的登记行才豁免**）────────────────────────
    active = []
    for e in al.entries:
        if entry_expired(e, today):
            v.expired_entries.append(e)
        else:
            active.append(e)
    matched = set()
    for rel in res.orphan:
        full = "src/" + rel
        hits = [i for i, e in enumerate(active) if entry_exempts(e, full)]
        if hits:
            matched.add(hits[0])
            v.exempted.append((full, active[hits[0]]))
        else:
            v.violations.append(("O012", f"未豁免的孤儿 .cpp：{full}"))
    # ── 软阈告警（**不判红**；`--strict` 诊断档才判红）──────────────────
    for e in v.expired_entries:
        v.warnings.append(("W001", f"白名单登记行已过期（{e.path} · expires "
                                   f"{e.expires} · {e.ruling}）⇒ 不再豁免 ⇒ "
                                   "该清白名单了"))
    tree_files = set("src/" + r for r in res.tree)
    tree_dirs = set()
    for r in res.tree:
        parts = r.split("/")
        for i in range(1, len(parts)):
            tree_dirs.add("src/" + "/".join(parts[:i]) + "/")
    for i, e in enumerate(active):
        if i in matched:
            continue
        if e.path.endswith("/"):
            if e.path in tree_dirs:
                # 目录在树上但当前无未接线 `.cpp` ⇒ 批次尚未落地 ⇒ **正常**
                # ⇒ 不告警（否则每次 CI 都为「还没开始」而告警 ⇒ 噪音掩盖真信号）
                continue
            sub = "该目录在树上不存在"
        else:
            sub = ("该文件已接线（批次已落地并接线 ⇒ 该登记行可删）"
                   if e.path in tree_files else "该文件在树上不存在")
        v.warnings.append(("W002", f"白名单登记行当前不豁免任何文件"
                                   f"（{e.path} · {sub}）"))
        v.idle_entries.append(e)
    return v


def render(res: ScanResult) -> list:
    """把扫描结果渲染成**确定性**的报告行（不写时间戳 / 绝对路径）。"""
    out = []
    diff = len(res.orphan) if res.orphan_known else "不可判定"
    out.append(f"orphan_src: 扫描基数 —— src/**/*.cpp 总数 {res.total} / "
               f"构建内 {res.wired} / 差集 {diff}")
    glob_txt = ", ".join(res.globs) if res.globs else "无"
    out.append(f"orphan_src: 构建清单 —— 显式成员 {len(res.explicit)} / "
               f"GLOB 前缀 {len(res.globs)} 个（{glob_txt}）/ "
               f"声明成员 {res.declared} / 树内缺失 {len(res.missing)}")
    for p in res.problems:
        out.append(f"  [O000] 前提异常：{p} —— **结论不可信**（首档不判红）")
    if res.missing:
        for m in res.missing:
            out.append(f"  [O003] 清单声明但树内不存在：src/{m}")
    if res.orphan_known:
        orphan_dirs, inflight = classify(res.orphan, res.tree)
        n_dir_files = sum(len(f) for _, f in orphan_dirs)
        out.append(f"  [O001] 孤儿目录（整目录未接线）: {len(orphan_dirs)} 个目录 / "
                   f"{n_dir_files} 个 .cpp")
        for d, files in orphan_dirs:
            prefix = f"src/{d}/" if d else "src/"
            out.append(f"    {prefix}  ({len(files)} 个 .cpp)")
            for f in files:
                out.append(f"      src/{f}")
        out.append(f"  [O002] 疑似在飞（单文件未接线 · 同目录另有已接线实现）: "
                   f"{len(inflight)} 个 .cpp")
        for f in inflight:
            out.append(f"    src/{f}")
    out.append("orphan_src: 首档只报告不判红（退出码恒为 0）；"
               "判红档位建议见 docs/DEFECTS/evidence/orphan_src_report.md")
    return out


def render_red(res: ScanResult, al: Allowlist, v: Verdict, today: str,
               strict: bool) -> list:
    """判红档的报告行（**确定性**：排序固定 / 无时间戳 / 无绝对路径）。"""
    out = []
    diff = len(res.orphan) if res.orphan_known else "不可判定"
    out.append(f"orphan_src: 判红档 —— 扫描基数 —— src/**/*.cpp 总数 {res.total} / "
               f"构建内 {res.wired} / 差集 {diff}")
    glob_txt = ", ".join(res.globs) if res.globs else "无"
    out.append(f"orphan_src: 构建清单 —— 显式成员 {len(res.explicit)} / "
               f"GLOB 前缀 {len(res.globs)} 个（{glob_txt}）/ "
               f"声明成员 {res.declared} / 树内缺失 {len(res.missing)}")
    n_active = len(al.entries) - len(v.expired_entries)
    out.append(f"orphan_src: 在飞实现白名单 —— {al.path.name} / 条目 "
               f"{len(al.entries)} / 生效 {n_active} / 过期 {len(v.expired_entries)}"
               f" / 格式错 {len(al.malformed)} / 过期基准日 {today}")
    if res.orphan_known:
        orphan_dirs, inflight = classify(res.orphan, res.tree)
        n_dir_files = sum(len(f) for _, f in orphan_dirs)
        out.append(f"  [O001] 孤儿目录（整目录未接线）: {len(orphan_dirs)} 个目录 / "
                   f"{n_dir_files} 个 .cpp")
        for d, files in orphan_dirs:
            prefix = f"src/{d}/" if d else "src/"
            out.append(f"    {prefix}  ({len(files)} 个 .cpp)")
            for f in files:
                out.append(f"      src/{f}")
        out.append(f"  [O002] 疑似在飞（单文件未接线 · 同目录另有已接线实现）: "
                   f"{len(inflight)} 个 .cpp")
        for f in inflight:
            out.append(f"    src/{f}")
    out.append(f"  [O013] 白名单豁免的在飞实现: {len(v.exempted)} 个")
    for full, e in v.exempted:
        out.append(f"    {full}  ← {e.path}（{e.ruling} · expires {e.expires}）")
    codes = {}
    for code, msg in v.violations:
        codes.setdefault(code, []).append(msg)
    for code in sorted(codes):
        out.append(f"  [{code}] 违规: {len(codes[code])} 项")
        for msg in codes[code]:
            out.append(f"    {msg}")
    wcodes = {}
    for code, msg in v.warnings:
        wcodes.setdefault(code, []).append(msg)
    for code in sorted(wcodes):
        tag = "软阈告警（--strict 才判红）" if not strict else "软阈告警（--strict ⇒ 判红）"
        out.append(f"  [{code}] {tag}: {len(wcodes[code])} 项")
        for msg in wcodes[code]:
            out.append(f"    {msg}")
    n_v = len(v.violations)
    n_w = len(v.warnings)
    if strict:
        n_v += n_w
    verdict = "判红" if n_v else "通过"
    out.append(f"orphan_src: 判定 —— 违规 {len(v.violations)} 项 / 软阈告警 "
               f"{n_w} 项 / 计入判红 {n_v} 项 ⇒ **{verdict}**")
    out.append("orphan_src: 白名单机制见 docs/BACKLOG/inflight_allowlist.txt；"
               "判红档证据见 docs/DEFECTS/evidence/orphan_src_red.md")
    return out


def cross_check(root: pathlib.Path, res: ScanResult) -> list:
    """与 `tools/gen_stub.py` 的 `built_sources()` **逐项对照**。

    ⚠ 对照对象是**参照实现**，不是「真相」：若两者不一致，差异必须被
      **逐条解释**（见证据件），而不是被悄悄抹平。
    ⚠ 本函数**不得**让对照失败影响主流程（它是附加信息，不是判据）。
    """
    out = []
    ref_path = root / "tools" / "gen_stub.py"
    if not ref_path.is_file():
        out.append(f"  [O004] 参照实现不可用：tools/gen_stub.py 不存在 —— 对照未做")
        return out
    try:
        spec = importlib.util.spec_from_file_location("xf_ref_gen_stub", ref_path)
        if spec is None or spec.loader is None:
            raise ImportError("spec_from_file_location 返回空")
        mod = importlib.util.module_from_spec(spec)
        # ⚠ **必须先登记进 `sys.modules`**：参照实现带 `from __future__ import
        #   annotations` + `@dataclass`，而 dataclass 在解析字符串注解时要去
        #   `sys.modules[cls.__module__].__dict__` 取模块全局 ⇒ 不登记 ⇒
        #   `sys.modules.get(...)` 返回 None ⇒ 抛
        #   `AttributeError: 'NoneType' object has no attribute '__dict__'`
        # ⇒ **对照根本跑不起来**（本工具的第一版就踩了这个）。
        sys.modules[spec.name] = mod
        spec.loader.exec_module(mod)
        ref_explicit, ref_globs = mod.built_sources(root)
    except Exception as exc:            # 对照失败只报不抛（附加信息）
        out.append(f"  [O004] 参照实现加载失败：{type(exc).__name__}: {exc} "
                   f"—— 对照未做")
        return out
    only_mine = sorted(set(res.explicit) - set(ref_explicit))
    only_ref = sorted(set(ref_explicit) - set(res.explicit))
    gl_mine = sorted(res.globs)
    gl_ref = sorted(ref_globs)
    out.append(f"  对照 · 显式成员：本工具 {len(res.explicit)} / 参照 "
               f"{len(ref_explicit)} / 仅本工具 {len(only_mine)} / 仅参照 "
               f"{len(only_ref)}")
    out.append(f"  对照 · GLOB 前缀：本工具 {gl_mine} / 参照 {gl_ref} / "
               f"{'一致' if gl_mine == gl_ref else '**不一致**'}")
    for x in only_mine:
        out.append(f"    仅本工具: {x}")
    for x in only_ref:
        out.append(f"    仅参照  : {x}")
    n_diff = len(only_mine) + len(only_ref) + (0 if gl_mine == gl_ref else 1)
    out.append(f"  对照结论：差异 {n_diff} 项"
               f"{'（逐个一致）' if n_diff == 0 else '（**须逐条解释**）'}")
    return out


def _cli(root: pathlib.Path, *extra: str) -> tuple:
    """走**真实 CLI 路径**跑一次本工具 → (退出码, stdout)。"""
    env = dict(os.environ)
    env["PYTHONIOENCODING"] = "utf-8"
    proc = subprocess.run(
        [sys.executable, str(pathlib.Path(__file__).resolve()), "--root",
         str(root), *extra],
        capture_output=True, text=True, encoding="utf-8", errors="replace",
        env=env, timeout=600)
    return proc.returncode, proc.stdout


def _copy_tree(src: pathlib.Path, dst: pathlib.Path) -> None:
    """复制一棵树，**刻意不保留 mtime**（`shutil.copy` 而非 `copy2`）。

    ⚠ 与 `cp -a` 的区别不是洁癖：`cp -a` 保留 mtime ⇒ 新文件看起来"旧"，
      任何**依赖时间戳**的量具都会读到与真实新增不同的状态。`cp -r` 不保留
      ⇒ 与「真实新增一个文件」的状态一致。本工具当前不读时间戳，但正控
      样本的**状态**必须与真实新增一致，否则正控证明的不是正控。
    """
    shutil.copytree(src, dst, copy_function=shutil.copy, dirs_exist_ok=True)


# ── 自检用的白名单样本 ───────────────────────────────────────────────────────
def _allowlist_text(lines: list) -> str:
    """把登记行拼成白名单文件内容（带表头，便于人工核对格式）。"""
    head = ("# 在飞实现白名单（自检样本）\n"
            "# 路径 | 登记日期 | 过期日期 | 原因 | 登记裁定号 | 队列项\n")
    return head + "\n".join(lines) + "\n"


def _write_allowlist(root: pathlib.Path, lines: list) -> pathlib.Path:
    """把白名单写进（副本的）仓根 ⇒ 返回其路径。"""
    p = root / ALLOWLIST_RELPATH
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(_allowlist_text(lines), encoding="utf-8")
    return p


def selftest(root: pathlib.Path) -> int:
    """自检：**阴性**（未改动）+ **阳性**（临时副本注入未接线 `.cpp`）+ 恢复。

    ⚠ **阳性对照只在临时副本上做**：主树 `src/` **只读**。
    ⚠ 断言必须**双向**：既要求「注入的孤儿被报出」，也要求「恢复后回到基线」
      ——只做前半句，正控可能因为「工具恒报所有文件」而假通过。
    ⚠ **阳性对照的参照物不能是被对照逻辑自己跳过的对象**：注入的探针
      **不得**出现在副本的白名单里 ⇒ 否则红的原因会变成「白名单没生效」
      而不是「孤儿被报出」⇒ 本自检**断言红的原因码是 `[O012]`**。
    """
    checks = []

    def expect(name, ok, detail=""):
        checks.append((name, bool(ok), detail))

    print("orphan_src: === 自检开始（阴性 → 阳性 → 白名单 → 恢复 → 幂等）===")

    # ── 阴性对照：主树，未做任何改动 ───────────────────────────────────
    base = scan(root)
    base_out = render(base)
    base_al = parse_allowlist(root / ALLOWLIST_RELPATH)
    base_v = judge(base, base_al, today_iso())
    print(f"  [阴性·主树] 总数 {base.total} / 构建内 {base.wired} / 差集 "
          f"{len(base.orphan) if base.orphan_known else '不可判定'}")
    expect("阴性·主树·树内 .cpp 总数非 0", base.total > 0, f"total={base.total}")
    expect("阴性·主树·构建内 .cpp 数非 0", base.wired > 0, f"wired={base.wired}")
    expect("阴性·主树·构建清单可解析", not base.problems, "; ".join(base.problems))
    expect("阴性·主树·差集为空（当前仓库事实）", base.orphan == [],
           f"差集 {len(base.orphan)} 个")
    expect("阴性·主树·白名单文件存在（豁免机制在位）", base_al.present,
           "白名单文件缺失 ⇒ 判红档会因 [O010] 判红")
    expect("阴性·主树·白名单无格式错行", not base_al.malformed,
           f"{len(base_al.malformed)} 行格式错")
    expect("阴性·主树·白名单豁免后无未豁免孤儿（当前仓库事实）",
           not [m for c, m in base_v.violations if c == "O012"],
           f"未豁免孤儿 {len([m for c, m in base_v.violations if c == 'O012'])} 个")
    if base.orphan:
        print("  ⚠ 主树当前存在孤儿 .cpp（判红档按白名单豁免后判定）: "
              f"{len(base.orphan)} 个")

    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_orphan_selftest_"))
    try:
        # ── 副本：与主树同源（注入前）──────────────────────────────────
        for sub in ("include", "src", "tools"):
            s = root / sub
            if s.is_dir():
                _copy_tree(s, tmp / sub)
        # 副本的白名单：**登记一条与探针无关的路径** ⇒ 阳性对照的红因只能是
        # 「孤儿被报出」，不可能是「白名单缺文件 / 格式错 / 过期」。
        _write_allowlist(tmp, [
            "src/Mesh/Symmetry/ | 2026-10-01 | 2099-12-31 | 自检样本："
            "与探针无关的在飞批次 | 裁定 227 | GATE-ORPHAN-CPP-RED"])
        copy0 = scan(tmp)
        print(f"  [阳性·副本·注入前] 总数 {copy0.total} / 构建内 {copy0.wired} / "
              f"差集 {len(copy0.orphan) if copy0.orphan_known else '不可判定'}")
        expect("副本·注入前·基数非 0（总数）", copy0.total > 0,
               f"total={copy0.total}")
        expect("副本·注入前·基数非 0（构建内）", copy0.wired > 0,
               f"wired={copy0.wired}")
        expect("副本·注入前·与主树同源（差集逐个相同）",
               copy0.orphan == base.orphan,
               f"副本 {len(copy0.orphan)} vs 主树 {len(base.orphan)}")

        # ── 阳性对照：注入两个未接线的 .cpp ────────────────────────────
        p1 = tmp / "src" / PROBE_IN_EXISTING_DIR
        p2 = tmp / "src" / PROBE_IN_NEW_DIR
        for p in (p1, p2):
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(PROBE_SOURCE, encoding="utf-8")
        copy1 = scan(tmp)
        dirs1, inflight1 = classify(copy1.orphan, scan_tree(tmp / "src"))
        dir_files1 = {f for _, files in dirs1 for f in files}
        print(f"  [阳性·副本·注入后] 总数 {copy1.total} / 构建内 {copy1.wired} / "
              f"差集 {len(copy1.orphan)}")
        expect("阳性·注入后·差集增加 2 个", len(copy1.orphan) == len(copy0.orphan) + 2,
               f"{len(copy0.orphan)} → {len(copy1.orphan)}")
        expect("阳性·注入后·报出既有目录内的未接线文件",
               PROBE_IN_EXISTING_DIR in copy1.orphan,
               f"未出现在差集里: {PROBE_IN_EXISTING_DIR}")
        expect("阳性·注入后·报出新目录内的未接线文件",
               PROBE_IN_NEW_DIR in copy1.orphan,
               f"未出现在差集里: {PROBE_IN_NEW_DIR}")
        expect("阳性·注入后·分档正确（既有目录文件归『疑似在飞』）",
               PROBE_IN_EXISTING_DIR in inflight1,
               f"分档: 疑似在飞 {inflight1}")
        expect("阳性·注入后·分档正确（新目录文件归『孤儿目录』）",
               PROBE_IN_NEW_DIR in dir_files1,
               f"孤儿目录文件: {sorted(dir_files1)}")
        # 判红档（默认档）：**真红**
        rc1, out1 = _cli(tmp)
        expect("阳性·判红档·退出码 1（真红）", rc1 == 1, f"rc={rc1}")
        expect("阳性·判红档·红因是 [O012]（孤儿未被豁免）", "[O012]" in out1,
               "stdout 未出现 [O012]")
        expect("阳性·判红档·不是因白名单缺文件/格式错而红",
               "[O010]" not in out1 and "[O011]" not in out1,
               "stdout 出现 [O010]/[O011]")
        expect("阳性·判红档·报告点名既有目录的孤儿",
               f"src/{PROBE_IN_EXISTING_DIR}" in out1, "stdout 未点名")
        expect("阳性·判红档·报告点名新目录的孤儿",
               f"src/{PROBE_IN_NEW_DIR}" in out1, "stdout 未点名")
        expect("阳性·判红档·报告分档标题出现",
               "[O001]" in out1 and "[O002]" in out1, "stdout 缺分档标题")
        expect("阳性·判红档·打印扫描基数", "扫描基数" in out1, "stdout 缺扫描基数")
        # 首档（--report）：**只报告，不判红**（裁定 227 首档口径）
        rcr, outr = _cli(tmp, "--report")
        expect("阳性·首档(--report)·退出码 0（只报告不判红）", rcr == 0, f"rc={rcr}")
        expect("阳性·首档(--report)·报告点名既有目录的孤儿",
               f"src/{PROBE_IN_EXISTING_DIR}" in outr, "stdout 未点名")
        expect("阳性·首档(--report)·报告点名新目录的孤儿",
               f"src/{PROBE_IN_NEW_DIR}" in outr, "stdout 未点名")
        expect("阳性·首档(--report)·报告分档标题出现",
               "[O001]" in outr and "[O002]" in outr, "stdout 缺分档标题")

        # ── 白名单：有效登记 ⇒ 豁免 ⇒ 不红 ────────────────────────────
        # ⚠ 目录形态的登记行必须指向**目录**（探针 2 的目录是 `XfProbeLayer/Probe/`）
        probe_dir2 = PROBE_IN_NEW_DIR.rsplit("/", 1)[0] + "/"
        _write_allowlist(tmp, [
            f"src/{PROBE_IN_EXISTING_DIR} | 2026-10-01 | 2099-12-31 | "
            "自检样本：在飞实现（接线由集成批统一做）| 裁定 227 | GATE-ORPHAN-CPP-RED",
            f"src/{probe_dir2} | 2026-10-01 | 2099-12-31 | "
            "自检样本：整目录批次 | 裁定 227 | GATE-ORPHAN-CPP-RED"])
        rc2, out2 = _cli(tmp)
        expect("白名单·有效登记·退出码 0（豁免生效不判红）", rc2 == 0, f"rc={rc2}")
        expect("白名单·有效登记·报告列出示例豁免", "[O013]" in out2 and
               f"src/{PROBE_IN_EXISTING_DIR}" in out2, "stdout 未列豁免")
        expect("白名单·有效登记·无未豁免孤儿", "[O012]" not in out2,
               "stdout 出现 [O012]")

        # ── 白名单：过期登记 ⇒ 豁免失效 ⇒ 自动判红 ────────────────────
        _write_allowlist(tmp, [
            f"src/{PROBE_IN_EXISTING_DIR} | 2020-01-01 | 2020-02-01 | "
            "自检样本：已过期的登记 | 裁定 227 | GATE-ORPHAN-CPP-RED",
            f"src/{probe_dir2} | 2020-01-01 | 2020-02-01 | "
            "自检样本：已过期的登记 | 裁定 227 | GATE-ORPHAN-CPP-RED"])
        rc3, out3 = _cli(tmp)
        expect("白名单·过期登记·退出码 1（过期自动判红）", rc3 == 1, f"rc={rc3}")
        expect("白名单·过期登记·过期条数走软阈告警 [W001]", "[W001]" in out3,
               "stdout 未出现 [W001]")
        expect("白名单·过期登记·孤儿重新被报出", "[O012]" in out3,
               "stdout 未出现 [O012]")

        # ── 白名单自身过期 ⇒ **只告警不判红**（软阈）──────────────────
        # ⚠ 两条登记行分别覆盖两种软阈：**过期**（[W001]）与**空转**
        #   （[W002]：未过期但当前不豁免任何文件 ⇒ 路径在树上不存在）。
        p1.unlink()
        p2.unlink()
        p2.parent.rmdir()
        p2.parent.parent.rmdir()
        _write_allowlist(tmp, [
            "src/NotOnTree/Nothing.cpp | 2020-01-01 | 2020-02-01 | "
            "自检样本：过期且已失效的登记 | 裁定 227 | GATE-ORPHAN-CPP-RED",
            "src/NotOnTree/Idle.cpp | 2026-10-01 | 2099-12-31 | "
            "自检样本：未过期但当前不豁免任何文件 | 裁定 227 | GATE-ORPHAN-CPP-RED"])
        rc4, out4 = _cli(tmp)
        expect("白名单·自身过期·退出码 0（软阈只告警不判红）", rc4 == 0, f"rc={rc4}")
        expect("白名单·自身过期·打印 [W001] 告警", "[W001]" in out4,
               "stdout 未出现 [W001]")
        expect("白名单·自身过期·打印空转告警 [W002]", "[W002]" in out4,
               "stdout 未出现 [W002]")
        rc4s, out4s = _cli(tmp, "--strict")
        expect("白名单·自身过期·--strict 诊断档退出码 1（软阈也判红）",
               rc4s == 1, f"rc={rc4s}")
        expect("白名单·自身过期·--strict 诊断档仍点名 [W001]", "[W001]" in out4s,
               "stdout 未出现 [W001]")

        # ── 白名单格式错 ⇒ 不豁免且判红 ────────────────────────────────
        _write_allowlist(tmp, [
            "src/Mesh/Symmetry/ | 2026-10-01 | 2099-12-31 | 缺裁定号"])
        rc5, out5 = _cli(tmp)
        expect("白名单·格式错·退出码 1（格式错的行不豁免且判红）", rc5 == 1,
               f"rc={rc5}")
        expect("白名单·格式错·打印 [O011]", "[O011]" in out5, "stdout 未出现 [O011]")

        # ── [O000] 基数塌 0 ⇒ 真红 ────────────────────────────────────
        tmp0 = pathlib.Path(tempfile.mkdtemp(prefix="xf_orphan_zero_"))
        try:
            (tmp0 / "src").mkdir(parents=True, exist_ok=True)
            rc6, out6 = _cli(tmp0)
            expect("[O000]·基数塌 0·退出码 1（真红）", rc6 == 1, f"rc={rc6}")
            expect("[O000]·基数塌 0·打印 [O000]", "[O000]" in out6,
                   "stdout 未出现 [O000]")
            expect("[O000]·基数塌 0·打印扫描基数", "扫描基数" in out6,
                   "stdout 缺扫描基数")
        finally:
            shutil.rmtree(tmp0, ignore_errors=True)

        # ── 恢复：删掉注入 ⇒ 回到基线 ──────────────────────────────────
        copy2 = scan(tmp)
        print(f"  [恢复·副本] 总数 {copy2.total} / 构建内 {copy2.wired} / "
              f"差集 {len(copy2.orphan)}")
        expect("恢复·差集回到注入前基线", copy2.orphan == copy0.orphan,
               f"{len(copy2.orphan)} vs 基线 {len(copy0.orphan)}")
        expect("恢复·总数回到注入前基线", copy2.total == copy0.total,
               f"{copy2.total} vs 基线 {copy0.total}")

        # ── 幂等：同一棵树连续两次输出逐字节相同 ────────────────────────
        _, oa = _cli(tmp)
        _, ob = _cli(tmp)
        expect("幂等·两次 CLI 输出逐字节相同", oa == ob, "输出不一致")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    # ── 主树未被改动（自检跑完再验一次）────────────────────────────────
    after = scan(root)
    expect("主树·自检后读数与自检前逐字节相同",
           render(after) == base_out, "主树读数发生变化")

    failed = [c for c in checks if not c[1]]
    print("orphan_src: === 自检结束 ===")
    for name, ok, detail in checks:
        mark = "PASS" if ok else "FAIL"
        line = f"  [{mark}] {name}"
        if detail and not ok:
            line += f" —— {detail}"
        print(line)
    print(f"orphan_src: selftest 断言 {len(checks)} 项，失败 {len(failed)} 项")
    if failed:
        print("orphan_src: ⚠ **工具自检失败 ⇒ 量具失能，或主树存在未豁免孤儿**"
              "（见上方 FAIL 行）", file=sys.stderr)
        return 1
    return 0


def main() -> int:
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(
        description="XF 构建接线覆盖普查（孤儿 .cpp · 默认判红档 · --report 只报告）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--report", action="store_true",
                    help="首档只报告（退出码恒为 0）—— 裁定 227 首档口径")
    ap.add_argument("--strict", action="store_true",
                    help="诊断档：软阈告警（过期/空转登记行）也按判红处理")
    ap.add_argument("--allowlist", default=None,
                    help=f"在飞实现白名单路径（默认 <root>/{ALLOWLIST_RELPATH}）")
    ap.add_argument("--selftest", action="store_true",
                    help="工具自检：阴性（未改动）+ 阳性（临时副本注入未接线 .cpp）"
                         "+ 白名单三态 + [O000] + 恢复 + 幂等")
    ap.add_argument("--cross-check", action="store_true",
                    help="附加：与 tools/gen_stub.py 的 built_sources() 逐项对照")
    args = ap.parse_args()
    root = pathlib.Path(args.root).resolve()
    if args.selftest:
        return selftest(root)
    res = scan(root)
    if args.report:
        # 首档：只报告 ⇒ 退出码恒为 0（裁定 227）
        for line in render(res):
            print(line)
        if args.cross_check:
            for line in cross_check(root, res):
                print(line)
        return 0
    if args.allowlist:
        al_path = pathlib.Path(args.allowlist).resolve()
    else:
        al_path = root / ALLOWLIST_RELPATH
    al = parse_allowlist(al_path)
    today = today_iso()
    v = judge(res, al, today)
    for line in render_red(res, al, v, today, args.strict):
        print(line)
    if args.cross_check:
        for line in cross_check(root, res):
            print(line)
    n_red = len(v.violations) + (len(v.warnings) if args.strict else 0)
    return 1 if n_red else 0


if __name__ == "__main__":
    sys.exit(main())
