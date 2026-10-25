#!/usr/bin/env python3
# =============================================================================
#  XF 编码门禁：全仓 U+FFFD 替换字符 + 非 UTF-8 文件 + C0 控制字符
#------------------------------------------------------------------------------
#  文件:   enccheck.py · 模块: tools（门禁）· 版权: Copyright (c) 2026 XF Project, Apache-2.0
#  职责:   扫描仓库内的文本文件，报告三类字节级损坏：
#            ① U+FFFD 替换字符（码位 U+FFFD，UTF-8 字节 EF BF BD）—— 中文经模型输出
#               通道写回文件时部分 UTF-8 字节被替换所致（D-10 登记 B：17 处、15 处
#               出生即损坏、机制至今仍在复发）；
#            ② **非 UTF-8 文件**（解码失败）—— 任何以非 UTF-8 落盘的中文都会在跨
#               平台/跨工具链时变成乱码或 U+FFFD；
#            ③ ★ **C0 控制字符**（U+0000–U+001F，排除 TAB 0x09 / LF 0x0A / CR 0x0D）
#               —— ⚠ **0x0B（垂直制表符）是合法 UTF-8** ⇒ ① ② 都**查不到**它
#               ⇒ ⇒ 而本仓大量判据用「文件:行」定位 ⇒ 文件里一个 0x0B 就让**其后
#               所有行号引用静默错位**（`splitlines()` 把 0x0B 当行分隔符）
#               ⇒ ⇒ 行号错位**不报错、只是指错** ⇒ ⇒ 必须由本门禁封堵。
#  判据:   命中即红（退出码非 0）。
#  豁免:   ① ② **无任何豁免**（对编码损坏是**机制性封堵**：一旦「登记即豁免」，损坏
#            就会重新堆积）。③ **逐路径显式豁免**（`C0_EXEMPTIONS`）——
#            ★ **不得**提供「整类 / 按目录 / 按扩展名 / 按通配符」的粗粒度放行；
#            ★ **可过期即判红**：被豁免路径一旦**不再含** C0（或已消失）⇒ **报红**
#              ⇒ 豁免**只能由显式删除登记项**来消长（「登记 ≠ 豁免」体例）；
#            ★ 被豁免的命中**必须打印出来**（**不得静默跳过**；`--quiet` 也不例外）。
#  行号:   统一 **LF 切分**（`split("\n")`）⇒ 与 `grep -n` 同口径。
#          ⚠ **不用** `str.splitlines()`：它把 0x0B / 0x0C / 0x1C–0x1E / 0x85 /
#          U+2028 / U+2029 也当行分隔符 ⇒ 行号与 `grep -n` 相差 ≥1 ⇒ 引用**静默错位**。
#  ⚠ 文档若要**举例**说明 U+FFFD，必须**用码位/字节描述**（如「U+FFFD」或「EF BF BD」），
#     **不得嵌入原始替换字符** —— 否则本门禁会命中该文档而自指失效。
#  扫描面: **闭合白名单**（`TEXT_EXTS` 扩展名 + `TEXT_NAMES` 无扩展名/点文件名）
#          ⇒ 未列入者**一律排除**（二进制 / 非文本）⇒ ⇒ **不靠内容嗅探** ⇒ 排除面
#          明确、可审计（★ 量具自检：白名单不得混入二进制类型）。
#          ★ 排除面另含 `SCAN_EXCLUDE_PREFIXES`：`tests/Gate/cases/` 是**他门禁的
#            正/负控夹具**目录 ⇒ 那些夹具**故意**违规 ⇒ 纳入 ⇒ 与那些门禁**耦合**
#            （本门禁假红）⇒ ⇒ 整目录排除。
#            ★ 排除按**路径段边界**匹配 ⇒ `--root` 指到仓库根**之上**时**仍**排除
#              ⇒ ⇒ 排除保证**不被调用方式绕过**。
#  空面:   扫描面为空（0 个文本文件）⇒ **rc=2**（拒绝输出「无问题」）⇒ 「不可判定」
#          的状态**不得**伪装成「全绿」（★ 「全绿」本身没有信息量）。
#  依赖:   仅 Python 标准库（零第三方依赖）· 单进程、串行
# =============================================================================
"""XF 编码门禁。"""

from __future__ import annotations

import argparse
import contextlib
import io
import os
import sys
import tempfile

# ★ **扫描面 = 闭合白名单**：未列入者**一律排除**（二进制 / 非文本不会被误扫）
#   ⇒ ⇒ **不靠内容嗅探** ⇒ 排除面明确、可审计。
#   纳入准则：**纯文本格式**（不含任何二进制容器类型）。
TEXT_EXTS = {
    # —— 源码（C/C++/内联头/汇编；★ `.S` 经 `.lower()` 与 `.s` 同项）——
    ".h", ".hpp", ".hh", ".hxx", ".inc", ".inl", ".ipp",
    ".c", ".cpp", ".cc", ".cxx", ".c++", ".s", ".asm",
    # —— 脚本 ——
    ".py", ".pyi", ".sh", ".bash", ".ps1", ".bat", ".cmd", ".tcl",
    # —— 数据 / 配置（纯文本）——
    ".json", ".jsonl", ".yml", ".yaml", ".toml", ".ini", ".cfg", ".conf", ".cmake",
    ".tsv", ".csv",
    # —— 文档 ——
    ".md", ".markdown", ".txt", ".rst", ".adoc",
}
# ★ 无扩展名 / 点文件的纯文本文件（**闭合集合**；键 = 文件名，精确匹配）。
#   ⚠ 闭合 ⇒ 新增此类文件须**显式登记**（否则落在扫描面外 ⇒ 漏检）。
TEXT_NAMES = {
    ".clang-format", ".editorconfig", ".gitignore", ".gitattributes",
    "LICENSE", "LICENCE", "NOTICE", "COPYING", "Makefile",
    "README", "CHANGELOG", "AUTHORS", "CONTRIBUTING", "CODEOWNERS",
}
# ★ 排除面（路径前缀）：`tests/Gate/cases/` 是**他门禁的正/负控夹具**目录 ⇒ 那些
#   夹具**故意**违规（负控）⇒ 纳入本门禁 ⇒ 与那些门禁**耦合**（本门禁假红）
#   ⇒ ⇒ 整目录排除（该目录当前只有 `.in` 模板 ⇒ 与「`.in` 不在白名单」互为独立冗余）。
SCAN_EXCLUDE_PREFIXES = ("tests/Gate/cases/",)
SKIP_DIRS = {".git", "build", "__pycache__", ".cache", "node_modules"}
U_FFFD = chr(0xFFFD)          # 用码位构造，避免在本文件里嵌入原始替换字符（否则本门禁会命中自己）
FFFD_BYTES = b"\xef\xbf\xbd"

# ── ③ C0 控制字符判据：C0 = U+0000..U+001F；TAB(0x09)/LF(0x0A)/CR(0x0D) 是正常文本字节 ⇒ 排除 ──
C0_MAX = 0x1F
C0_ALLOWED = frozenset({0x09, 0x0A, 0x0D})

# ★ 逐路径显式豁免登记（**仅**作用于 ③ C0 判据；① ② 一律无豁免）。
#   键 = **仓库相对路径**（`/` 分隔，精确匹配）；值 = 豁免理由（必填 ⇒ 登记即自解释）。
#   ★ **不得**改成「按目录 / 按扩展名 / 按通配符」放行 —— 那等于把整类放行。
#   ★ 豁免**可过期即判红**：目标不再含 C0（或已消失）⇒ 报红 ⇒ 只能靠**显式删除**
#     本登记项来消长。
C0_EXEMPTIONS: dict[str, str] = {
    "docs/DEFECTS/evidence/Ordering.amd-fixed.cpp": (
        "取证快照不得篡改（裁定 240 体例）：本文件是 ORDER-SYMGRAPH 修复后的 "
        "`Ordering.cpp` 快照（登记见 docs/DEFECTS/evidence/README.md），"
        "与**未跟踪残留副本**（旧编译行的工作副本 · 位于 `build/` 下）**逐字相同**"
        "（该对应关系 · 含两侧 md5 实测值 · 作为证据记录在 "
        "docs/DEFECTS/evidence/run_l2_fix_report.md:47）"
        "⇒ 改动它即破坏两者的取证对应关系 ⇒ 登记逐路径豁免"),
    # ⚠ **本文件不得写陈旧路径的字面量**（指 `tools/verify/residual_refs.sh` 扫描的
    #   那一个模式串）：本文件**不在**该门禁的**留痕面清单**内 ⇒ ⇒ 其中任何一处
    #   字面量命中都会被判「**活表述**」⇒ ⇒ 门禁 `gate_verify_residual_refs` 判红
    #   （实测实录：2026-10-25 Lane B 初版在下方豁免理由里写了该路径字面量 ⇒ 该门禁红）。
    #   ⇒ ⇒ **正确写法**：陈旧路径的字面量只落在**留痕面**文件里（证据件 / 台账 /
    #   裁定原文），本文件**指向**那一处即可（语义零损失）。
    #   ⇒ ⇒ ⚠ **不得**反过来把 `tools/enccheck.py` 加进该门禁的留痕面清单 —— 那是
    #   **放宽判据**（违「判据只许变严」）。
    #   ⇒ ⇒ ⚠ **本注释自身亦不得写出该字面量**（否则本门禁会命中自己 ⇒ 假红）。
}


def _is_excluded(rel: str) -> bool:
    """该相对路径是否落在**排除面**（`SCAN_EXCLUDE_PREFIXES`）内。

    ★ 按**路径段边界**匹配（不是裸前缀）⇒ 与扫描根无关 ⇒ 即使 `--root` 指到
      仓库根**之上**（相对路径带前缀目录），该夹具目录**仍**被排除
      ⇒ ⇒ 排除保证**不被调用方式绕过**（否则那些夹具会重新耦合进本门禁）。
    """
    segs = rel.split("/")
    for prefix in SCAN_EXCLUDE_PREFIXES:
        want = prefix.rstrip("/").split("/")
        n = len(want)
        if any(segs[i:i + n] == want for i in range(len(segs) - n + 1)):
            return True
    return False


def _is_text_file(rel: str) -> bool:
    """该相对路径是否在**文本扫描面**内。

    ★ **闭合判定**：扩展名命中 `TEXT_EXTS` **或** 文件名命中 `TEXT_NAMES` ⇒ 文本；
      其余（含二进制）**一律排除** ⇒ ⇒ 排除面明确（**不靠内容嗅探**）。
    ★ 排除前缀（`SCAN_EXCLUDE_PREFIXES`）优先 ⇒ 他门禁的夹具目录不参与扫描。
    """
    if _is_excluded(rel):
        return False
    base = rel.rsplit("/", 1)[-1]
    if os.path.splitext(base)[1].lower() in TEXT_EXTS:
        return True
    return base in TEXT_NAMES


def _is_c0(ch: str) -> bool:
    """该字符是否属 C0 控制字符（排除 TAB/LF/CR）。"""
    o = ord(ch)
    return o <= C0_MAX and o not in C0_ALLOWED


def _split_lines(text: str) -> list[str]:
    """按 **LF** 切分（与 `grep -n` 同口径）。

    ⚠ **不用** `str.splitlines()`：它把 0x0B / 0x0C / 0x1C–0x1E / 0x85 / U+2028 /
    U+2029 也当行分隔符 ⇒ 含这些字符的文件，其行号与 `grep -n` 相差 ≥1 ⇒ 引用**静默错位**。
    """
    return text.split("\n")


def _esc_c0(s: str) -> str:
    """C0 控制字符渲染成 `<U+XXXX>`（**绝不**输出原字节 ⇒ 输出自身是干净文本）。

    ⚠ 裸 `\\r`（CRLF 行的行尾）**丢弃**：它是行尾噪声，放进输出会让终端覆盖该行。
    """
    return "".join(f"<U+{ord(c):04X}>" if _is_c0(c) else c for c in s if c != "\r")


def scan_file(path: str, rel: str) -> list[tuple[str, int, int, str]]:
    """返回该文件的命中清单 [(种类, 行号, 码位, 上下文)]；解码失败也算命中。"""
    hits: list[tuple[str, int, int, str]] = []
    try:
        with open(path, "rb") as fh:
            raw = fh.read()
    except OSError as exc:
        return [("READ", 0, -1, f"读取失败：{exc}")]
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError as exc:
        return [("NON-UTF8", 0, -1, f"非 UTF-8 文件：{exc}")]
    for i, line in enumerate(_split_lines(text), 1):
        if U_FFFD in line:
            hits.append(("FFFD", i, -1, line.strip()[:200]))
        for j, ch in enumerate(line):
            if _is_c0(ch):
                hits.append(("C0", i, ord(ch), _esc_c0(line[max(0, j - 40):min(len(line), j + 41)])))
    return hits


def scan_tree(root: str, exemptions: dict[str, str]):
    """扫描整棵树 ⇒ 返回 (文件数, 命中清单, 生效豁免, 失效豁免)。

    ★ 豁免**只压 C0 命中**（① FFFD / ② 非 UTF-8 一律不压）；**可过期即判红**。
    """
    files = 0
    out: list[tuple[str, str, int, int, str]] = []
    seen_all: set[str] = set()
    seen_text: set[str] = set()
    suppressed: dict[str, int] = {}
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for fn in sorted(filenames):
            path = os.path.join(dirpath, fn)
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            seen_all.add(rel)
            if not _is_text_file(rel):
                continue
            files += 1
            seen_text.add(rel)
            for kind, lineno, cp, ctx in scan_file(path, rel):
                if kind == "C0" and rel in exemptions:
                    suppressed[rel] = suppressed.get(rel, 0) + 1
                    continue
                out.append((kind, rel, lineno, cp, ctx))
    applied: list[tuple[str, int, str]] = []
    expired: list[tuple[str, str]] = []
    for rel, reason in sorted(exemptions.items()):
        if rel not in seen_text:
            why = ("目标不在文本扫描面内（扩展名/文件名不在白名单，或路径在排除面内）⇒ 登记项无效"
                   if rel in seen_all else "目标不存在于本次扫描根下（文件已删除，或扫描根不是仓库根）")
            expired.append((rel, why))
        elif suppressed.get(rel, 0) == 0:
            expired.append((rel, "豁免已过期：该路径已不再含 C0 控制字符"))
        else:
            applied.append((rel, suppressed[rel], reason))
    return files, out, applied, expired


def _scenario(files: dict[str, bytes], exemptions: dict[str, str]) -> tuple[int, str]:
    """造临时仓（files: 相对路径 → 字节）⇒ 跑门禁 ⇒ 返回 (rc, stdout)。"""
    with tempfile.TemporaryDirectory() as tmp:
        root = os.path.join(tmp, "repo")
        os.makedirs(root)
        for name, body in files.items():
            p = os.path.join(root, name)
            if os.path.dirname(p):
                os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as fh:
                fh.write(body)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            rc = main(["--root", root], exemptions=exemptions)
        return rc, buf.getvalue()


def selftest() -> int:
    """自测：构造样本 ⇒ 必须报出；干净目录 ⇒ 必须不报。

    ★ 覆盖三条判据（FFFD / 非 UTF-8 / **C0**）与豁免机制的**两向对照**。
    """
    fails: list[str] = []

    def check(cond: bool, msg: str) -> None:
        if not cond:
            fails.append(msg)

    # ── A 主体：三条判据 + 行号口径（一次扫描，逐项断言）────────────────────
    with tempfile.TemporaryDirectory() as tmp:
        root = os.path.join(tmp, "repo")
        os.makedirs(root)
        fixtures = {
            # ① U+FFFD（行号应为 2）· ② 非 UTF-8 · ③ 干净（不得误报）
            "a.h": "ok\n".encode("utf-8") + ("bad" + U_FFFD + "tail\n").encode("utf-8"),
            "b.md": b"caf\xe9 latin1\n",
            "c.txt": "干净的 UTF-8 中文内容\n".encode("utf-8"),
            # ④ build/ 与 .git/ 下 ⇒ 必须跳过
            "build/x.h": ("z" + U_FFFD).encode("utf-8"),
            ".git/x.h": ("z" + U_FFFD).encode("utf-8"),
            # ⑤ C0 0x0B（合法 UTF-8 ⇒ 旧判据查不到）· ⑥ C0 0x00（⇒ 覆盖整个 C0 区间）
            "d.cpp": b"ok\nbad\x0bvoid**\n",
            "e.cpp": b"ok\x00bad\n",
            # ⑦ 行号口径：物理行 1 "l1" / 2 "l2<0x0B>l3" / 3 "l4<0x08>l5"
            #    ⇒ LF（grep -n）口径：0x0B@2、0x08@3；splitlines 口径会给出 2、4 ⇒ 不采信
            "f.cpp": b"l1\nl2\x0bl3\nl4\x08l5\n",
        }
        for name, body in fixtures.items():
            p = os.path.join(root, name)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as fh:
                fh.write(body)
        files, hits, _, _ = scan_tree(root, {})
        kinds = {(k, rel) for k, rel, _, _, _ in hits}
        rels = {rel for _, rel, _, _, _ in hits}

        def lineno(rel: str, cp: int) -> int:
            return next((ln for k, r, ln, c, _ in hits if k == "C0" and r == rel and c == cp), 0)

        check(("FFFD", "a.h") in kinds, "含替换字符的 a.h 未被报出")
        check(("NON-UTF8", "b.md") in kinds, "非 UTF-8 的 b.md 未被报出")
        check("c.txt" not in rels, "干净文件 c.txt 被误报")
        check(not any(r.startswith(("build/", ".git/")) for r in rels),
              "build/ 或 .git/ 下的文件未被跳过")
        check(files == 6, f"应扫描 6 个文件（跳过 build/.git），实得 {files}")
        fffd_ln = next((ln for k, r, ln, _, _ in hits if k == "FFFD" and r == "a.h"), 0)
        check(fffd_ln == 2, f"a.h 的命中行号应为 2，实得 {fffd_ln}")
        check(("C0", "d.cpp") in kinds, "含 0x0B 的 d.cpp 未被报出（C0 判据失效）")
        check(("C0", "e.cpp") in kinds, "含 0x00 的 e.cpp 未被报出（C0 判据只认 0x0B？）")
        check(lineno("f.cpp", 0x0B) == 2, "f.cpp 的 0x0B 行号应为 2（grep -n 口径）")
        check(lineno("f.cpp", 0x08) == 3, "f.cpp 的 0x08 行号应为 3（grep -n 口径）")

    # ── B 豁免机制两向对照（表驱动）─────────────────────────────────────────
    #    (说明, 夹具, 登记项, 期望 rc, 输出必须含, 输出不得含)
    #    ⚠ 「豁免目标缺失」一例带了一个干净填充文件 `clean.cpp` ⇒ 扫描面非空 ⇒
    #      该例仍测「目标缺失 ⇒ 报红」；而「扫描面为空 ⇒ rc=2」由 C 组单独钉住。
    EX = "理由（自测用）"
    cases = [
        ("有效豁免 ⇒ 绿且打印", {"snap.cpp": b"k\x0bs\n"}, {"snap.cpp": EX}, 0, ["[豁免]"], ["snap.cpp:1: [C0]"]),
        ("同目录他文件仍报出（不得按目录/扩展名放行）", {"snap.cpp": b"k\x0bs\n", "other.cpp": b"k\x0bo\n"},
         {"snap.cpp": EX}, 1, ["other.cpp:1: [C0]"], ["snap.cpp:1: [C0]"]),
        ("豁免过期（目标已无 C0）⇒ 报红", {"clean.cpp": b"no c0\n"}, {"clean.cpp": EX}, 1, ["豁免失效", "过期"], []),
        ("豁免目标缺失 ⇒ 报红", {"clean.cpp": b"ok\n"}, {"gone.cpp": EX}, 1, ["豁免失效"], []),
        ("豁免只压 C0 ⇒ FFFD 仍报红", {"m.cpp": (U_FFFD + "\x0b").encode("utf-8")}, {"m.cpp": EX}, 1, ["m.cpp:1: [FFFD]"], []),
        ("通配符登记无效（不得粗粒度豁免）", {"w.cpp": b"k\x0bw\n"}, {"*.cpp": EX}, 1, ["w.cpp:1: [C0]"], []),
    ]
    for name, fx, ex, want_rc, must, must_not in cases:
        rc, out = _scenario(fx, ex)
        check(rc == want_rc, f"{name} ⇒ 应 rc={want_rc}，实得 {rc}")
        for s in must:
            check(s in out, f"{name} ⇒ 输出须含「{s}」")
        for s in must_not:
            check(s not in out, f"{name} ⇒ 输出不应含「{s}」")

    # ── C 覆盖面（新纳入类型）+ 四向对照（阳性 / 阴性 / 不可用 / 边界）────────
    cases_c = [
        # —— 阳性：新纳入的扩展名 / 文件名必须**真的**被扫到 ——
        ("新扩展名 .tsv 的 C0 ⇒ 报出", {"t.tsv": b"a\nb\x0bc\n"}, 1, ["t.tsv:2: [C0]"], []),
        ("新扩展名 .tsv 的替换字符 ⇒ 报出",
         {"t.tsv": ("x" + U_FFFD + "\n").encode("utf-8")}, 1, ["t.tsv:1: [FFFD]"], []),
        ("新扩展名 .tsv 的非 UTF-8 ⇒ 报出", {"t.tsv": b"caf\xe9\n"}, 1, ["t.tsv: [NON-UTF8]"], []),
        ("新文件名白名单（LICENSE）的 C0 ⇒ 报出", {"LICENSE": b"a\x0bb\n"}, 1, ["LICENSE:1: [C0]"], []),
        ("新文件名白名单（.gitignore）的 C0 ⇒ 报出", {".gitignore": b"a\x0bb\n"}, 1, [".gitignore:1: [C0]"], []),
        # —— 阴性：新纳入类型里的**干净**文件不得误报 ——
        ("新扩展名 .tsv 干净 ⇒ 不报", {"t.tsv": "表\t格\n".encode("utf-8")}, 0, [],
         ["[C0]", "[FFFD]", "[NON-UTF8]"]),
        ("新文件名白名单（LICENSE）干净 ⇒ 不报", {"LICENSE": b"ok\n"}, 0, [], ["[C0]"]),
        # —— 边界：他门禁的正/负控夹具目录 ⇒ **不扫**（不得与那些门禁耦合）——
        #    ⚠ 夹具用**白名单内的扩展名**（`.cpp`）⇒ 该断言才有判别力：若用 `.in`
        #      （本就不在白名单）⇒ 撤掉排除前缀后本例仍绿 ⇒ 退化成恒真断言。
        ("tests/Gate/cases/ 下的夹具 ⇒ 不扫",
         {"tests/Gate/cases/x.cpp": b"a\x0bb\n", "keep.h": b"ok\n"}, 0, [], ["x.cpp"]),
    ]
    for name, fx, want_rc, must, must_not in cases_c:
        rc, out = _scenario(fx, {})
        check(rc == want_rc, f"{name} ⇒ 应 rc={want_rc}，实得 {rc}")
        for s in must:
            check(s in out, f"{name} ⇒ 输出须含「{s}」")
        for s in must_not:
            check(s not in out, f"{name} ⇒ 输出不应含「{s}」")

    # —— 不可用：扫描面为空 ⇒ rc=2（拒绝输出「无问题」）——
    err = io.StringIO()
    with contextlib.redirect_stderr(err):
        rc, out = _scenario({}, {})
    check(rc == 2, f"扫描面为空 ⇒ 应 rc=2（不可判定），实得 {rc}")
    check("发现 0 处" not in out, "扫描面为空时仍输出了「发现 0 处」（伪装成全绿）")
    check("扫描面为空" in err.getvalue(), "扫描面为空时未给出显式诊断")
    # —— 不可用：根目录不存在 ⇒ rc=2 ——
    err = io.StringIO()
    with contextlib.redirect_stderr(err):
        rc = main(["--root", os.path.join(tempfile.gettempdir(), "xf-enccheck-no-such-root")])
    check(rc == 2, f"根目录不存在 ⇒ 应 rc=2，实得 {rc}")
    check("根目录不存在" in err.getvalue(), "根目录不存在时未给出显式诊断")

    # —— 阴性对照：**真实仓内文件** ⇒ rc=0 ——
    self_path = os.path.abspath(__file__)
    check(os.path.isfile(self_path), f"找不到工具自身文件（真实仓内文件阴性对照无法执行）：{self_path}")
    if os.path.isfile(self_path):
        with open(self_path, "rb") as fh:
            self_bytes = fh.read()
        rc, out = _scenario({os.path.basename(self_path): self_bytes}, {})
        check(rc == 0, f"真实仓内文件 {os.path.basename(self_path)} ⇒ 应 rc=0，实得 {rc}")
        check("发现 0 处" in out, "真实仓内文件的扫描汇总行缺失")

    # —— 量具自检：扫描面（白名单）本身 —— 不得混入二进制类型；须覆盖实测缺口 ——
    for bad in (".png", ".zip", ".exe", ".dll", ".so", ".o", ".pdf", ".docx", ".npy", ".xlsx"):
        check(bad not in TEXT_EXTS, f"白名单混入二进制类型 {bad}（排除面被破坏）")
    for probe in (".clang-format", ".gitignore", "LICENSE", "docs/DEFECTS/evidence/x.tsv",
                  "a/b/c.cpp", "a/b/c.md"):
        check(_is_text_file(probe), f"{probe} 未纳入文本扫描面（覆盖面缺口未闭合）")
    check(not _is_text_file("tests/Gate/cases/x.cpp"),
          "tests/Gate/cases/ 未被排除（与他门禁耦合）")
    check(not _is_text_file("XF/tests/Gate/cases/x.cpp"),
          "排除面被调用方式绕过（--root 指到仓库根之上时仍须排除该夹具目录）")
    check(not _is_text_file("docs/x/tests/Gate/cases/y.cpp"),
          "排除面被嵌套路径绕过（路径段边界匹配失效）")

    if fails:
        for f in fails:
            print(f"enccheck --selftest: ✘ {f}")
        return 1
    print("enccheck --selftest: 通过（含替换字符 ⇒ 报出 · 非 UTF-8 ⇒ 报出 · 干净 ⇒ 不报 · build/.git ⇒ 跳过 · "
          "行号正确 · C0(0x0B/0x00) ⇒ 报出 · 行号与 grep -n 同口径 · "
          "逐路径豁免 ⇒ 抑制且打印 · 豁免过期/缺失 ⇒ 报红 · 通配符 ⇒ 无效 · "
          "新纳入类型（.tsv/LICENSE/.gitignore）⇒ 报出且干净不误报 · "
          "tests/Gate/cases/ ⇒ 不扫 · 排除面不被调用方式绕过 · "
          "扫描面为空 ⇒ rc=2 · 根目录不存在 ⇒ rc=2 · "
          "真实仓内文件 ⇒ rc=0 · 白名单不含二进制类型）")
    return 0


def main(argv: list[str] | None = None, exemptions: dict[str, str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="XF 编码门禁：U+FFFD / 非 UTF-8 / C0 控制字符")
    ap.add_argument("--root", default=".", help="仓库根目录（默认当前目录）")
    ap.add_argument("--selftest", action="store_true", help="跑门禁自测")
    ap.add_argument("--quiet", action="store_true", help="只输出汇总行（★ 豁免登记行仍会打印）")
    args = ap.parse_args(argv)

    if args.selftest:
        return selftest()

    root = os.path.abspath(args.root)
    if not os.path.isdir(root):
        print(f"enccheck: 根目录不存在：{root}", file=sys.stderr)
        return 2

    ex = C0_EXEMPTIONS if exemptions is None else exemptions
    files, hits, applied, expired = scan_tree(root, ex)
    if not args.quiet:
        for kind, rel, lineno, cp, ctx in hits:
            if kind == "FFFD":
                print(f"  {rel}:{lineno}: [FFFD] 行内含 U+FFFD 替换字符（中文曾被截断）")
                print(f"      {ctx}")
            elif kind == "NON-UTF8":
                print(f"  {rel}: [NON-UTF8] {ctx}")
            elif kind == "C0":
                print(f"  {rel}:{lineno}: [C0] 行内含 C0 控制字符 U+{cp:04X}（0x{cp:02X}）"
                      f"—— 它会劈开「行」⇒ 其后「文件:行」引用静默错位")
                print(f"      {ctx}")
            else:
                print(f"  {rel}: [{kind}] {ctx}")
    # ★ 豁免登记行：**总是**打印（被豁免的命中不得静默跳过；--quiet 也不例外）
    for rel, n, reason in applied:
        print(f"  [豁免] {rel} —— 已抑制 {n} 处 C0 控制字符（登记项有效）· 理由：{reason}")
    for rel, why in expired:
        print(f"  [豁免失效] {rel} —— {why} ⇒ 必须**显式删除**该登记项（豁免只能由显式删除消长）")
    # ★ **空面防护**：扫描面为空 ⇒ **不可判定** ⇒ rc=2 ⇒ **拒绝输出「无问题」**
    #   （★ 「全绿」本身没有信息量：扫描了 0 个文件与「全仓干净」不可区分）。
    if files == 0:
        print("enccheck: 扫描面为空（0 个文本文件）⇒ 不可判定 ⇒ rc=2（拒绝输出「无问题」）",
              file=sys.stderr)
        return 2
    n_fffd = sum(1 for k, _, _, _, _ in hits if k == "FFFD")
    n_bad = sum(1 for k, _, _, _, _ in hits if k == "NON-UTF8")
    n_c0 = sum(1 for k, _, _, _, _ in hits if k == "C0")
    print(f"enccheck: 扫描 {files} 个文本文件，发现 {len(hits)} 处"
          f"（替换字符 {n_fffd} · 非 UTF-8 {n_bad} · C0 控制字符 {n_c0}）")
    if hits or expired:
        print("  ⚠ 命中即红：U+FFFD 意味着中文曾被截断（模型输出通道丢字节）；非 UTF-8 意味着该文件"
              "不是 UTF-8 落盘；C0 控制字符（0x0B 等）会劈开「行」⇒ 其后「文件:行」引用静默错位"
              "⇒ 三者都须就地订正。")
        if expired:
            print("  ⚠ 豁免登记项已失效（可过期即判红）⇒ 必须**显式删除**该登记项，否则门禁持续判红。")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
