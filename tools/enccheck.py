#!/usr/bin/env python3
# =============================================================================
#  XF 编码门禁：全仓 U+FFFD 替换字符 + 非 UTF-8 文件
#------------------------------------------------------------------------------
#  文件:   enccheck.py
#  模块:   tools（门禁）
#  职责:   扫描仓库内的文本文件，报告两类编码损坏：
#            ① U+FFFD 替换字符（Unicode 码位 U+FFFD，UTF-8 字节 EF BF BD）
#               —— 中文经模型输出通道写回文件时部分 UTF-8 字节被替换所致
#               （D-10 登记 B：17 处、15 处出生即损坏、机制至今仍在复发）；
#            ② **非 UTF-8 文件**（解码失败）—— 任何以非 UTF-8 落盘的中文都会
#               在跨平台/跨工具链时变成乱码或 U+FFFD。
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  判据:   命中即红（退出码非 0）。
#          **不提供豁免机制**：本门禁的作用是**机制性封堵**编码损坏，
#          一旦引入「登记即豁免」，损坏就会重新堆积。
#          ⚠ 文档若要**举例**说明 U+FFFD，必须**用码位/字节描述**
#            （如「U+FFFD」或「EF BF BD」），**不得嵌入原始替换字符** ——
#            否则本门禁会命中该文档而自指失效。
#  依赖:   仅 Python 标准库（零第三方依赖）
#  线程:   单进程、串行
# =============================================================================
"""XF 编码门禁。"""

from __future__ import annotations

import argparse
import os
import sys
import tempfile

TEXT_EXTS = {
    ".h", ".hpp", ".c", ".cpp", ".cc", ".cxx",
    ".md", ".py", ".txt", ".json", ".cmake", ".yml", ".yaml", ".sh",
}
SKIP_DIRS = {".git", "build", "__pycache__", ".cache", "node_modules"}
U_FFFD = chr(0xFFFD)          # 用码位构造，避免在本文件里嵌入原始替换字符（否则本门禁会命中自己）
FFFD_BYTES = b"\xef\xbf\xbd"


def scan_file(path: str, rel: str) -> list[tuple[str, int, str]]:
    """返回该文件的命中清单 [(种类, 行号, 上下文)]；解码失败也算命中。"""
    hits: list[tuple[str, int, str]] = []
    try:
        with open(path, "rb") as fh:
            raw = fh.read()
    except OSError as exc:
        return [("READ", 0, f"读取失败：{exc}")]
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError as exc:
        return [("NON-UTF8", 0, f"非 UTF-8 文件：{exc}")]
    for i, line in enumerate(text.splitlines(), 1):
        if U_FFFD in line:
            hits.append(("FFFD", i, line.strip()[:200]))
    return hits


def scan_tree(root: str) -> tuple[int, list[tuple[str, str, int, str]]]:
    files = 0
    out: list[tuple[str, str, int, str]] = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for fn in sorted(filenames):
            if os.path.splitext(fn)[1].lower() not in TEXT_EXTS:
                continue
            path = os.path.join(dirpath, fn)
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            files += 1
            for kind, lineno, ctx in scan_file(path, rel):
                out.append((kind, rel, lineno, ctx))
    return files, out


def selftest() -> int:
    """自测：构造样本 ⇒ 必须报出；干净目录 ⇒ 必须不报。"""
    fails: list[str] = []
    with tempfile.TemporaryDirectory() as tmp:
        root = os.path.join(tmp, "repo")
        os.makedirs(root)

        # ① 含 U+FFFD 的文件 ⇒ 必须报出，且行号正确
        p1 = os.path.join(root, "a.h")
        with open(p1, "wb") as fh:
            fh.write("ok\n".encode("utf-8") + ("bad" + U_FFFD + "tail\n").encode("utf-8"))
        # ② 非 UTF-8 文件 ⇒ 必须报出
        p2 = os.path.join(root, "b.md")
        with open(p2, "wb") as fh:
            fh.write(b"caf\xe9 latin1\n")
        # ③ 干净文件 ⇒ 不得报出
        p3 = os.path.join(root, "c.txt")
        with open(p3, "wb") as fh:
            fh.write("干净的 UTF-8 中文内容\n".encode("utf-8"))
        # ④ build/ 与 .git/ 下的损坏文件 ⇒ 必须被跳过
        for skip in ("build", ".git"):
            d = os.path.join(root, skip)
            os.makedirs(d, exist_ok=True)
            with open(os.path.join(d, "x.h"), "wb") as fh:
                fh.write(("z" + U_FFFD).encode("utf-8"))

        files, hits = scan_tree(root)
        kinds = {(k, rel) for k, rel, _, _ in hits}
        if ("FFFD", "a.h") not in kinds:
            fails.append("含替换字符的 a.h 未被报出")
        if ("NON-UTF8", "b.md") not in kinds:
            fails.append("非 UTF-8 的 b.md 未被报出")
        if any(rel == "c.txt" for _, rel, _, _ in hits):
            fails.append("干净文件 c.txt 被误报")
        if any(rel.startswith("build/") or rel.startswith(".git/") for _, rel, _, _ in hits):
            fails.append("build/ 或 .git/ 下的文件未被跳过")
        line = next((ln for k, rel, ln, _ in hits if k == "FFFD" and rel == "a.h"), 0)
        if line != 2:
            fails.append(f"a.h 的命中行号应为 2，实得 {line}")
        if files != 3:
            fails.append(f"应扫描 3 个文件（跳过 build/.git），实得 {files}")

    if fails:
        for f in fails:
            print(f"enccheck --selftest: ✘ {f}")
        return 1
    print("enccheck --selftest: 通过（含替换字符 ⇒ 报出 · 非 UTF-8 ⇒ 报出 · "
          "干净 ⇒ 不报 · build/.git ⇒ 跳过 · 行号正确）")
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="XF 编码门禁：U+FFFD 与非 UTF-8 文件")
    ap.add_argument("--root", default=".", help="仓库根目录（默认当前目录）")
    ap.add_argument("--selftest", action="store_true", help="跑门禁自测")
    ap.add_argument("--quiet", action="store_true", help="只输出汇总行")
    args = ap.parse_args(argv)

    if args.selftest:
        return selftest()

    root = os.path.abspath(args.root)
    if not os.path.isdir(root):
        print(f"enccheck: 根目录不存在：{root}", file=sys.stderr)
        return 2

    files, hits = scan_tree(root)
    if not args.quiet:
        for kind, rel, lineno, ctx in hits:
            if kind == "FFFD":
                print(f"  {rel}:{lineno}: [FFFD] 行内含 U+FFFD 替换字符（中文曾被截断）")
                print(f"      {ctx}")
            elif kind == "NON-UTF8":
                print(f"  {rel}: [NON-UTF8] {ctx}")
            else:
                print(f"  {rel}: [{kind}] {ctx}")
    n_fffd = sum(1 for k, _, _, _ in hits if k == "FFFD")
    n_bad = sum(1 for k, _, _, _ in hits if k == "NON-UTF8")
    print(f"enccheck: 扫描 {files} 个文本文件，发现 {len(hits)} 处"
          f"（替换字符 {n_fffd} · 非 UTF-8 {n_bad}）")
    if hits:
        print("  ⚠ 命中即红：U+FFFD 意味着中文曾被截断（模型输出通道丢字节）；"
              "非 UTF-8 意味着该文件不是 UTF-8 落盘 ⇒ 两者都须就地订正。")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
