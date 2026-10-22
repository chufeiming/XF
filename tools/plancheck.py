#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/plancheck.py
#  模块:   tools / gate（G4 结构检查 · 结构与注释配对）
#  职责:   盒式头字段齐全性、Doxygen 块闭合、include 守卫路径派生、
#          盒式头「导出」清单与实际声明的一致性
#          （`txt/XF/01_工程与代码规范.md §3.1`、`txt/XF/24_安全与健壮性设计.md §8`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **本工具的存在理由是一段真实事故**：XF 首版在 `Thread.h` 与 `Mesh.h`
#      各有一处 Doxygen 块写成
#          /**
#           * @brief 硬件事务拓扑快照。[STABLE]
#      typedef struct XfHwTopology {          ← 少了 */
#      于是整个结构体连同其后 15 行全部被吞进注释。编译器的报错却是
#      「'XfHwTopology' was not declared in this scope」——**离真正的成因
#      （少了一个 `*/`）隔着几十行**，且初看像"漏写前置声明"，
#      于是很容易被"补一个 typedef"这种错误修法掩盖过去。
#
#      ⇒ 判据不写成"注释是否闭合到文件尾"（那样查不出：本例的注释最终
#        是闭合的），而写成**语义判据**：
#        「注释块内部不得出现声明起始（typedef/struct/extern/#/函数签名）」
#      这才是本缺陷的真实形态。
#
#      规则号 `P0xx` 与 `lint.py` 的 `L0xx`、`depscan.py` 的 `D0xx` 是三套
#      **互相独立**的编号空间（`01 篇 §2`）。
#===============================================================================
from __future__ import annotations

import argparse
import pathlib
import re
import sys

BOX_FIELDS = ("文件", "模块", "职责", "版权", "依赖", "导出", "不变量", "线程")

# 注释块内部绝不允许出现的行首（声明起始）
DECL_START = re.compile(
    r"^\s*(typedef\b|struct\b|extern\s|enum\s|#[a-z_]|static\s+|const\s+\w+\s+\w+\s*[;(]"
    r"|void\s+\w+\s*\(|int32_t\s+\w+\s*\(|int64_t\s+\w+\s*\(|uint32_t\s+\w+\s*\("
    r"|uint64_t\s+\w+\s*\(|double\s+\w+\s*\(|size_t\s+\w+\s*\(|XfStatus\s+\w+\s*\()"
)

# 公共头的函数声明（用于校验「导出」清单）
#
# ⚠ **2026-10-21 修一处误报**（D-10 裁定 125 · 负责人）：原正则会把**函数指针
#   typedef 的返回类型**当成被声明的符号 —— `typedef XfStatus (*XfCb)(...)` 这行
#   里 `XfStatus` 后面紧跟 `(` ⇒ 被捕获 ⇒ 报「`XfStatus` 有声明但未列入『导出』
#   清单」。但 `XfStatus` 是**别个头**（`Core/Status.h`）的类型，**本头并未声明
#   它** ⇒ 该判红**是假的**（真实触发点：`include/XF/Solver/CoupledFault.h` 的
#   `typedef XfStatus (*XfCoupledBlockFn)(...)`）。
#   ⇒ **修法 = 排除 `typedef` 行**：本正则的职责是找**函数声明**，而**函数声明
#   永远不以 `typedef` 开头** ⇒ 排除它**不损失任何真阳性**；而 typedef 的符号
#   由本文件**另两条专用正则**覆盖（函数指针 `\(\s*\*\s*(\w+)\s*\)` /
#   `typedef ... (\w+);` / `^\}\s*(\w+)\s*;`）⇒ **覆盖面不变**。
#   ⇒ ⚠ **这不是放宽判据**（判据只许变严）：改的是**检测器的误报**，不是它要
#   检测的东西 —— 真实的「有声明未列入」**一条仍判红**（正控见
#   `build/planctl_positive_control.sh`）。
FUNC_DECL = re.compile(
    r"^(?!\s*typedef\b)[A-Za-z_][\w \t\*]*\b(Xf[A-Za-z0-9_]+)\s*\(", re.M
)


def scan_comments(lines: list[str], path: pathlib.Path, out: list[str]) -> None:
    """P001/P002：注释块内不得含声明；块必须闭合"""
    in_comment = False
    block_start = 0
    is_doc = False
    for i, line in enumerate(lines, 1):
        j = 0
        while j < len(line):
            if not in_comment:
                if line[j] == "/" and j + 1 < len(line) and line[j + 1] == "*":
                    in_comment = True
                    is_doc = line[j:].rstrip() == "/**"
                    block_start = i
                    j += 2
                    continue
                if line[j] == "/" and j + 1 < len(line) and line[j + 1] == "/":
                    break
                j += 1
            else:
                if line[j] == "*" and j + 1 < len(line) and line[j + 1] == "/":
                    in_comment = False
                    j += 2
                    continue
                rest = line[j:]
                # ⚠ 同一行内若 `*/` 出现在该"声明"之后（典型如 `} /* extern "C" */`），
                #   则它是**行尾注释**而非未闭合块——不报。
                if DECL_START.match(rest) and "*/" not in rest:
                    kind = "Doxygen 块" if is_doc else "块注释"
                    out.append(
                        f"P001 {path}:{i}: 声明落在{kind}内"
                        f"（块始于第 {block_start} 行）——该{kind}未在声明前闭合: "
                        f"{rest.strip()[:48]}")
                j += 1
    if in_comment:
        out.append(f"P002 {path}: 注释块自第 {block_start} 行起未闭合至文件尾")


def scan_guard(path: pathlib.Path, lines: list[str], root: pathlib.Path, out: list[str]) -> None:
    """P003：include 守卫存在、形态互斥、按路径派生"""
    if path.suffix != ".h":
        return
    inc_root = root / "include"
    try:
        rel = path.relative_to(inc_root).as_posix()
    except ValueError:
        # 非公共头（tests/ 与 src/ 下的私有头）：只查"有守卫"，不查路径派生。
        # 理由：私有头的路径不具备全局唯一性，用它派生宏名可能与公共头撞名。
        if not re.search(r"#ifndef\s+XF_[A-Z0-9_]+_H\s*\n#define\s+", "\n".join(lines)):
            out.append(f"P003 {path}: 私有头缺少 `#ifndef XF_..._H` 守卫")
        return
    text = "\n".join(lines)
    has_pragma = "#pragma once" in text
    m = re.search(r"#ifndef\s+(\w+)\s*\n#define\s+(\w+)", text)
    if has_pragma and m:
        out.append(f"P003 {path}: 守卫形态互斥：#pragma once 与 #ifndef 不得并存")
        return
    if not m:
        out.append(f"P003 {path}: 缺少路径派生的 #ifndef 守卫")
        return
    if m.group(1) != m.group(2):
        out.append(f"P003 {path}: 守卫名不一致：{m.group(1)} vs {m.group(2)}")
    want = rel[:-2].replace("/", "_").upper() + "_H"
    if m.group(1) != want:
        out.append(
            f"P003 {path}: 守卫名未按路径派生：实为 {m.group(1)}，应为 {want}"
            f"（01 篇 §11.1）")


def scan_box(path: pathlib.Path, lines: list[str], out: list[str]) -> None:
    """P004：盒式头字段齐全（对 .h 与 .cpp 均适用）"""
    if not lines or not lines[0].startswith("/*===="):
        return
    found = set()
    for line in lines[:46]:
        m = re.match(r"^\s*\*\s{2}([^:：*]+)[:：]\s", line)
        if m:
            found.add(m.group(1).strip())
    missing = [f for f in BOX_FIELDS if f not in found]
    if missing:
        out.append(f"P004 {path}:2: 盒式头缺字段：{'、'.join(missing)}")


def scan_exports(path: pathlib.Path, lines: list[str], out: list[str]) -> None:
    """P005/P006：「导出」清单与实际声明双向一致（幽灵 API 的静态前置检查）

    **清单抽取必须跨行**：XF 的「导出」字段常常超过一行（末尾用 `、` 续行），
    只取首行会把后半段的符号全判成"有声明未列入"，造成假红——而假红会让
    门禁被整体忽略（`24 篇 §8`）。故抽取区间取「导出:」到下一个盒式字段。
    """
    if path.suffix != ".h":
        return
    text = "\n".join(lines)
    m = re.search(r"^\s*\*\s{2}导出:\s*(.*?)(?=^\s*\*\s{2}\S+?:)", text,
                  re.M | re.S)
    if not m:
        return
    blob = m.group(1).replace("\n", " ").replace("*", " ")
    listed = set(re.findall(r"\b(Xf[A-Za-z0-9_]+)\b", blob))

    # 已声明标识符：函数 + 类型（typedef 名 / struct 标签 / 枚举名）
    declared: set[str] = set()
    for fn in FUNC_DECL.findall(text):
        declared.add(fn)
    declared |= set(re.findall(r"typedef\s+(?:struct\s+)?\w*\s*\**(\w+)\s*;", text))
    declared |= set(re.findall(r"typedef\s+enum\s+(\w+)", text))
    # 带体的结构体/联合：typedef struct Xxx { ... } Xxx;  ← 上面那条匹配不到
    declared |= set(re.findall(r"^\}\s*(\w+)\s*;", text, re.M))
    # 函数指针 typedef：typedef void (*XfAllocFn)(void*, size_t, size_t);
    declared |= set(re.findall(r"\(\s*\*\s*(\w+)\s*\)", text))
    # 命名空间不是"声明"，不算漏列
    declared |= set(re.findall(r"\bnamespace\s+(\w+)", text))
    declared |= set(re.findall(r"#define\s+(Xf[A-Za-z0-9_]+)\s", text))

    for name in sorted(listed - declared):
        out.append(f"P005 {path}: 「导出」清单列出 {name}，但本头无声明（幽灵 API）")
    for name in sorted(declared - listed):
        out.append(f"P006 {path}: {name} 有声明但未列入「导出」清单")


def run(root: pathlib.Path) -> int:
    findings: list[str] = []
    scanned, missing = 0, []
    for sub in ("include", "src", "tests", "tools"):
        base = root / sub
        if not base.is_dir():
            missing.append(sub)
        for f in sorted(base.rglob("*")):
            if f.suffix not in (".h", ".cpp"):
                continue
            if "__pycache__" in f.parts:
                continue
            try:
                lines = f.read_text(encoding="utf-8").splitlines()
            except (UnicodeDecodeError, OSError):
                continue
            scanned += 1
            scan_comments(lines, f, findings)
            scan_guard(f, lines, root, findings)
            scan_box(f, lines, findings)
            scan_exports(f, lines, findings)

    for x in findings:
        print(f"  {x}")
    print(f"plancheck: 扫描 {scanned} 文件，发现 {len(findings)} 处")
    return _verdict(findings, missing, scanned)


# ⚠ **显式豁免开关**（`GATE-PREMISE-SANDBOX-FLAG`）：「前提缺失 ⇒ 判红」的
#   **显式**豁免通道。
#   · 默认 False ⇒ 前提缺失**照旧判红**（判据只加严、不放松的铁律不动）。
#   · 只有命令行**显式**带 `--allow-missing-premise` 时才为 True ⇒ 前提缺失
#     **仍照常打印**（留痕）但**不判红**。
#   · **没有自动识别**：不存在「看起来像沙箱就放过」的隐式兜底 ⇒ 豁免必须
#     由调用方逐点声明（XF 铁律：豁免必须显式）。
#   · ⚠ **落位理由**：本文件的行号被 `docs/DEFECTS/**` 引用（最晚一处是
#     本文件 `_verdict()` 上方的 `return _verdict(...)` 一行）⇒ 新增代码必须
#     落在**最后一行引用之后**（XF 纪律：行号是移动靶）。
_ALLOW_MISSING_PREMISE = False


def _verdict(findings: list[str], missing: list[str], scanned: int) -> int:
    """前提守卫：**扫描面前提缺失 ⇒ 判红**（假绿守卫）；否则按原判据返回。

    ⚠ **为什么放在 `run()` 之后**：本文件的行号被 `docs/DEFECTS/**` 引用
      （`plancheck.py:38` / `:53` / `:120` / `:126` / `:128` / `:150` / `:159` /
      `:171` / `:175` / `:180` / `:189` / `:210-211`）
      ⇒ 新增代码必须落在**最后一行引用之后**，否则引用面漂移
      （XF 纪律：行号是移动靶，见 `tools/deadopts.py:437`）。

    ⚠ **判据只加严、不放松**：既有断言一条不动；**只在前提确实缺失**
      （扫描根不存在 / 扫描基数为 0）时**新增**判红。
    ⚠ 口径与 `tools/depscan.py` 既有家规一致（「扫描基数为 0 ⇒ 判红」）。
    """
    reasons = []
    if missing:
        reasons.append("缺失扫描根：" + "、".join(missing))
    if scanned == 0:
        reasons.append("扫描基数为 0")
    if reasons:
        # ⚠ **默认路径的输出与既有实现逐字一致**（尾部恒为「判红」）⇒ 判据
        #   只加严、不放松；带 `--allow-missing-premise` 时**只改尾部措辞**，
        #   「前提缺失 N 处」这个**计数器**在两种模式下都照常打印（留痕）。
        tail = ("**已显式豁免**（--allow-missing-premise，不判红）"
                if _ALLOW_MISSING_PREMISE else "判红")
        print(f"plancheck: 前提缺失 {len(reasons)} 处（" + "；".join(reasons) + "）"
              "—— 门禁未覆盖完整扫描面 ⇒ " + tail)
        if not _ALLOW_MISSING_PREMISE:
            return 1
    return 1 if findings else 0


def main() -> int:
    global _ALLOW_MISSING_PREMISE
    ap = argparse.ArgumentParser(description="XF G4 结构检查（盒式头/守卫/导出清单/注释配对）")
    ap.add_argument("--root", default=".")
    ap.add_argument("--allow-missing-premise", action="store_true",
                    help="**显式**豁免「判据前提缺失 ⇒ 判红」：前提缺失仍照常"
                         "打印（留痕），但不再判红（只给故意构造的沙箱树用）")
    args = ap.parse_args()
    _ALLOW_MISSING_PREMISE = args.allow_missing_premise
    return run(pathlib.Path(args.root).resolve())


if __name__ == "__main__":
    sys.exit(main())
