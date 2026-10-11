#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/abi.py
#  模块:   tools / gate（G5 ABI 冻结）
#  职责:   公共头签名/枚举快照的生成与漂移比对
#          （`txt/XF/22_接口先行与头文件冻结计划.md`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **接口先行（API-First）的强制点就在这里**：公共头先冻结、后实现，
#      冻结证据是 `docs/ABI/XF_<version>-abi.txt` 快照。任何签名或枚举的
#      漂移都会让 G5 判红，逼变更者走"提升 minor + 重新评审"的显式流程。
#
#      **为什么快照是"派生"而不是手写的**：XK 的 G5 基线路径由 `XK_VERSION_*`
#      宏推导而非手写——手写基线路径曾导致改了版本号而基线仍指向旧文件，
#      于是比对永远通过。本工具的快照路径同样由头文件中的版本宏解析得到。
#
#      **快照内容只取签名与枚举，不取注释**：注释会随澄清频繁改动，把它计入
#      漂移会让门禁变成"每次改文档都要跑版本流程"，很快就会被台账化绕过——
#      失效的门禁比没有门禁更危险。
#===============================================================================
from __future__ import annotations

import argparse
import pathlib
import re
import sys

VER_RE = re.compile(r"#define\s+XF_VERSION_(MAJOR|MINOR|PATCH)\s+(\d+)")
SIG_RE = re.compile(r"^[A-Za-z_][\w \t\*]*\bXf[A-Za-z0-9_]+\s*\([^;{]*\)\s*;", re.M)
ENUM_RE = re.compile(r"typedef\s+enum\s+(\w+)\s*\{(.*?)\}\s*\1\s*;", re.S)
FIELD_RE = re.compile(r"^\s{4}(?:int32_t|int64_t|uint32_t|uint64_t|double|float|char|"
                      r"size_t|Xf\w+|const \w+\*?)\s+\**(\w+)\s*(?:\[|;)", re.M)


def public_headers(root: pathlib.Path) -> list[pathlib.Path]:
    base = root / "include" / "XF"
    return sorted(base.rglob("*.h")) if base.is_dir() else []


def version_of(texts: dict[pathlib.Path, str]) -> str:
    for text in texts.values():
        g = {m.group(1): m.group(2) for m in VER_RE.finditer(text)}
        if {"MAJOR", "MINOR", "PATCH"} <= g.keys():
            return f"{g['MAJOR']}.{g['MINOR']}.{g['PATCH']}"
    return "0.0.0"


def snapshot(root: pathlib.Path) -> str:
    out: list[str] = []
    for h in public_headers(root):
        try:
            text = h.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        rel = h.relative_to(root).as_posix()
        out.append(f"# {rel}")
        for m in SIG_RE.finditer(text):
            out.append("FN " + " ".join(m.group(0).split()))
        for m in ENUM_RE.finditer(text):
            body = re.sub(r"/\*.*?\*/", "", m.group(2), flags=re.S)
            for item in body.split(","):
                item = item.strip()
                if item:
                    out.append(f"EN {m.group(1)}.{item}")
        for m in FIELD_RE.finditer(text):
            out.append(f"FL {m.group(1)}")
    return "\n".join(out) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description="XF G5 ABI 快照门禁")
    ap.add_argument("--root", default=".")
    ap.add_argument("--check", action="store_true", help="与基线比对（漂移即红）")
    ap.add_argument("--accept", action="store_true", help="以当前快照覆盖基线")
    args = ap.parse_args()

    root = pathlib.Path(args.root).resolve()
    headers = public_headers(root)
    if not headers:
        print("abi: 未找到公共头，跳过（这不是通过，是未执行）", file=sys.stderr)
        return 0

    texts = {h: h.read_text(encoding="utf-8", errors="replace") for h in headers}
    ver = version_of(texts)
    cur = snapshot(root)

    docs = root / "docs" / "ABI"
    baseline = docs / f"XF_{ver}-abi.txt"

    if args.accept:
        docs.mkdir(parents=True, exist_ok=True)
        baseline.write_text(cur, encoding="utf-8")
        print(f"abi: 已接受基线 {baseline.relative_to(root).as_posix()}（{len(cur.splitlines())} 条）")
        return 0

    if args.check:
        if not baseline.exists():
            print(f"abi: 基线不存在 {baseline.relative_to(root).as_posix()}", file=sys.stderr)
            print("      请以 `abi.py --accept` 生成首个基线。", file=sys.stderr)
            return 1
        old = baseline.read_text(encoding="utf-8")
        if old == cur:
            print(f"abi: 快照一致（版本 {ver}，{len(cur.splitlines())} 条）")
            return 0
        old_set, new_set = set(old.splitlines()), set(cur.splitlines())
        for line in sorted(old_set - new_set)[:40]:
            print(f"  - 删除：{line}")
        for line in sorted(new_set - old_set)[:40]:
            print(f"  + 新增：{line}")
        print("abi: 公共头契约漂移。变更须走「提升 minor + 接口评审」。", file=sys.stderr)
        return 1

    print(cur, end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
