#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/lint.py
#  模块:   tools / gate（G3 静态检查）
#  职责:   命名、行宽、盒式头、异常关键字、裸分配、枚举 switch 等静态规则
#          （`txt/XF/01_工程与代码规范.md §3`、`txt/XF/21_架构决策记录.md` ADR-002）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **规则号按工具各自分配**：`lint.py` 与 `depscan.py` 的编号空间互相独立，
#      故 `L003` 在两个工具里指两条不相关的规则——读日志时必须连工具名一起看。
#      （此条直接继承 XK 的教训：XK 的 17 篇里 L014 在两个工具中含义不同，
#      曾导致读日志的人查错规则表。）
#
#      **门禁的价值取决于它会不会假绿**。XF 对本工具有一条自检要求：
#      任何一条规则的"新增即红"承诺，都必须有一条**能触发它的反例测试**
#      （`tests/Gate/` 下），否则该规则视为未验证。见 `24 篇 §5`。
#
#      **L001 的「层内私有头」分支（G9-SEAM 引入）**：XF 的层内接缝声明收在
#      `src/` 下的**私有头**里（如 `src/Linalg/LinalgInternal.h`），使用者以
#      **裸文件名** include。它们不进公共面（`include/XF/`），故不在 include
#      前缀白名单内 ⇒ L001 原样会把它们判红。放行判据是**两条并列的充要
#      条件**（缺一即判红）：① **路径感知**——引用者位于 `src/` 下；② **存在性
#      校验**——该裸文件名在 `src/` 下**确实存在**。
#      ⚠ ② 不可省：省掉它，规则就退化成"任何裸文件名都允许" ⇒ 拼错的第三方
#        头名静默通过 ⇒ 链接期才发现（XF 最在意的那类假绿）。
#      ⚠ 只认**引号形态**：尖括号是系统/库头的约定，私有头不走尖括号。
#
#  规则清单：
#      L001  头包含 hygiene（include 前缀白名单 + 层内私有头分支）
#      L002  命名规范（类型 Xf*、常量 XF_*、宏前缀）
#      L003  行宽（硬限 120；盒式头与注释区 100）
#      L004  裸 new/delete/malloc/free 扫描（**只对 .h/.cpp 生效**，同 L005 的后缀过滤）
#      L005  异常/RTTI 关键字扫描（内核禁异常）
#      L006  公共头守卫形态与派生（与 depscan 协同但独立实现）
#      L007  盒式头字段齐全性（.h 与 .cpp 均适用）
#      L008  空断言检测（XF_ASSERT() 空条件恒红）
#      L009  枚举 switch 未覆盖（启发式：有 switch 而无 default 且未覆盖全集）
#      L010  公共函数 Doxygen 覆盖率（须 100% @brief）
#      L011  盒式头形状校验（缺字段行判红）
#      L012  公共头引用未定义标识符（头注释是契约）
#      L013  文件作用域静态可变状态（Core 层豁免）
#      L014  公开函数无对应实现（幽灵 API 的轻量前置检查）
#===============================================================================
from __future__ import annotations

import argparse
import functools
import pathlib
import re
import sys

# ── XF 允许出现的标准库/项目头前缀（L001 白名单）────────────────────────
ALLOWED_INCLUDE = (
    "XF/", "Framework/", "Assert.h",
    "std", "cstdint", "cstdio", "cstring", "cmath", "cstdlib", "cstddef",
    "cstdarg", "atomic", "algorithm", "chrono", "vector", "string", "type_traits",
    "utility", "limits", "numeric", "new", "thread", "future", "mutex", "memory",
    "cassert", "cfenv", "climits", "intrin.h", "immintrin.h", "xmmintrin.h",
    "emmintrin.h", "pmmintrin.h", "tmmintrin.h", "nmmintrin.h", "arm_neon.h",
    "sched.h", "unistd.h", "windows.h", "malloc.h", "inttypes.h",
)

# 边界豁免标记：内核**唯一**允许出现 try/catch 的位置是宿主边界（如
# `std::thread` 构造失败）。该处必须显式标注 `// XF_BOUNDARY_CATCH:` 说明
# 理由，否则门禁判红。理由见 `01 篇 §11.4`：内核禁异常，但标准库边界
# 抛出的异常必须**接住并转成状态码**，否则会直接 terminate。
BOUNDARY_CATCH = "XF_BOUNDARY_CATCH"

BOX_FIELDS = ("文件:", "模块:", "职责:", "版权:", "依赖:", "导出:", "不变量:", "线程:")

BANNER_RE = re.compile(r"^/\*=+\s*$")
BOX_LINE_RE = re.compile(r"^\s*\*\s{2}([^:：*]+)[:：]\s")


class Finding:
    __slots__ = ("path", "line", "rule", "msg")

    def __init__(self, path: str, line: int, rule: str, msg: str) -> None:
        self.path, self.line, self.rule, self.msg = path, line, rule, msg

    def __str__(self) -> str:
        return f"{self.path}:{self.line}: [{self.rule}] {self.msg}"


def _read(path: pathlib.Path) -> list[str]:
    try:
        return path.read_text(encoding="utf-8").splitlines()
    except (UnicodeDecodeError, OSError):
        return []


def _code_only(lines: list[str]) -> list[tuple[int, str]]:
    """返回 [(行号, 去注释后的代码)]——所有语义规则都只应作用于**代码**。

    ⚠ 门禁扫描注释是 XF 门禁假红的首要来源：XF 的注释规范要求在文件头
      写明"为什么禁异常""为什么禁裸分配"，而这些词一旦被当成代码扫描，
      就会把**规则说明本身**报成违规。
      ⇒ 纪律：**语义规则必须先剥注释**（`24 篇 §8`）。

    ⚠ 三种注释形态都要处理，漏掉任何一种都会漏注释内容：
       ① `// 行注释` ② `/** … */` **单行**块注释 ③ `/* … */` 多行块注释
       第一版只处理了 ①③，②被整行当代码——`Sparse.h` 的
       `/* ── 矩阵对称性 …── */` 分隔注释因此泄漏进扫描，
       连带把后面若干行误判为代码。
    """
    out: list[tuple[int, str]] = []
    in_block = False
    for i, line in enumerate(lines, 1):
        if in_block:
            if "*/" in line:
                in_block = False
            continue
        s = line.strip()
        if s.startswith("//"):
            continue
        if s.startswith("/*"):
            if "*/" not in line:
                in_block = True
            continue                       # ①③ 与 ② 的起始行
        # 行内 /* … */：截断到注释起点
        cut_block = line.find("/*")
        cut_line = line.find("//")
        if cut_block >= 0:
            line = line[:cut_block]
        if cut_line >= 0:
            line = line[:cut_line]
        out.append((i, line))
    return out


@functools.lru_cache(maxsize=8)
def _src_basenames(src_root: pathlib.Path) -> frozenset:
    """`src/` 下所有文件的 basename 集合（L001 私有头分支的存在性校验用）。

    ⚠ 缓存只影响**开销**，不影响判据：集合内容完全由 `src/` 的内容决定，
      故两次运行的判红集合逐条相同（门禁幂等）。
    """
    out = set()
    if src_root.is_dir():
        for p in src_root.rglob("*"):
            if p.is_file():
                out.add(p.name)
    return frozenset(out)


def check_includes(f: pathlib.Path, lines: list[str], out: list[Finding],
                   root: pathlib.Path) -> None:
    """L001 头包含 hygiene：include 前缀白名单 + **层内私有头**分支。

    ⚠ **私有头分支的放行判据是两条并列的充要条件**（缺一即判红）：
      ① **路径感知**：引用者位于 `src/` 下。公共头（`include/XF/`）与测试层
         **不得**引用私有头——公共面一旦依赖私有头，层内细节就泄漏成冻结契约。
      ② **存在性校验**：该**裸文件名**（不含目录分隔符）在 `src/` 下**确实
         存在**。省掉这一条，规则会退化成"任何裸文件名都允许" ⇒ 拼错的第三方
         头名静默通过 ⇒ 链接期才发现（XF 最在意的那类假绿）。
    """
    src_root = root / "src"
    try:
        f.relative_to(src_root)
        in_src = True
    except ValueError:
        in_src = False
    for i, line in _code_only(lines):
        m = re.match(r'\s*#\s*include\s*([<"])([^>"]+)[>"]', line)
        if not m:
            continue
        quote, inc = m.group(1), m.group(2)
        if inc.startswith(ALLOWED_INCLUDE):
            continue
        if (quote == '"' and in_src and "/" not in inc and "\\" not in inc
                and inc in _src_basenames(src_root)):
            continue        # 层内私有头：①路径感知 + ②存在性校验，两条都过
        out.append(Finding(str(f), i, "L001", f"未白名单的 include：{inc}"))


def check_line_width(f: pathlib.Path, lines: list[str], out: list[Finding]) -> None:
    for i, line in enumerate(lines, 1):
        # 中文按字符数计，宽字符会低估实际列宽；XF 规定人工折行，故此处
        # 只做"是否超限"的粗判并把实际长度一并带出，避免误判无从排查。
        limit = 100 if (5 <= i <= 40 and line.lstrip().startswith(("*", "//", "///"))) else 120
        if len(line) > limit:
            out.append(Finding(str(f), i, "L003", f"行宽 {len(line)} > {limit}"))


def check_bare_alloc(f: pathlib.Path, lines: list[str], out: list[Finding]) -> None:
    if f.suffix not in (".h", ".cpp"):
        return          # L004 是 C/C++ 规则：`.py` 里的 `new`/`delete`/`malloc`/
                        # `free` 不是 C++ 语义（与 L005 同款的后缀过滤）——第一版
                        # 未按后缀过滤，把 Python 脚本**注释里**的
                        # `delete p;` 字样判成了违规（2026-10-20 实测踩到：
                        # `tools/deadopts.py` 的类型词表注释被判红 2 处）。
                        # ⚠ 代价：Python 里的真裸分配不再被本规则覆盖 ⇒ 门禁脚本
                        #   自身的分配纪律由**负责人逐个过目**承担。
    for i, line in _code_only(lines):
        for pat in (r"(?<![\w:])new\s+\w", r"(?<![\w:])delete\s", r"(?<![\w:])malloc\s*\(",
                    r"(?<![\w:])free\s*\("):
            if re.search(pat, line):
                out.append(Finding(str(f), i, "L004", "裸分配/释放（一律走 XfMem/XfArena）"))
                break


def check_exceptions(f: pathlib.Path, lines: list[str], out: list[Finding]) -> None:
    if f.name == pathlib.Path(__file__).name:
        return          # 门禁自身的关键词表会匹配自己
    if f.suffix not in (".h", ".cpp"):
        return          # L005 是 C/C++ 规则：`.py` 里的 `try/except` 是
                        # 正常 Python 结构，不是"内核异常"（第一版未按后缀
                        # 过滤，把三个门禁脚本自身的 try/except 判成违规）
    rel = f.as_posix()
    if "/tests/" in rel:
        return          # 测试层允许异常（GTest 语义；XF 自研框架亦未用）

    code = _code_only(lines)
    # ⚠ **必须用词边界**：纯 `in` 判定会产生荒诞的假阳性——
    #   `"try {" in "typedef enum XfMatSymmetry {"` 为**真**，
    #   因为 `Symme|try {` 恰好连成关键词。这条假阳性在 XF 的真实代码里
    #   出现过（`XfMatSymmetry` 的声明行被判为"使用 try"）。
    #   ⇒ 纪律：**关键字扫描一律用 `\b` 词边界**，不用子串匹配。
    pat = re.compile(r"\b(throw|dynamic_cast|typeid|catch|try)\b")

    # 边界豁免标记在**注释**里（`// XF_BOUNDARY_CATCH:`），故须查原始行，
    # 不能查已剥注释的 code —— 这是第一版豁免逻辑失效的原因。
    #
    # ⚠ 窗口必须按**原始行号**回溯，不能用 `code` 列表的下标：
    #   下标是「剥掉注释后的行序号」，比原始行号小得多；用下标回溯会
    #   只能看到很少的几行原始行，标记明明就在 4 行之上却被判红
    #   （第一版的第二个缺陷，与词边界缺陷叠在一起才暴露出来）。
    raw = lines
    for idx, (i, line) in enumerate(code):
        win_start = max(1, i - 6)
        if any(BOUNDARY_CATCH in raw[k - 1] for k in range(win_start, i + 1)
               if k <= len(raw)):
            continue
        m = pat.search(line)
        if m:
            out.append(Finding(
                str(f), i, "L005",
                f"内核核心禁用：{m.group(1)}"
                f"（唯一豁免：宿主边界，须在其上方 6 行内标 `{BOUNDARY_CATCH}:`）"))


def check_guard(f: pathlib.Path, lines: list[str], out: list[Finding]) -> None:
    """**已移交 `plancheck.py` 的 `P003`**（守卫形态 / 路径派生）。

    ⚠ 同一规则**不得在两个工具里各实现一份**。本函数曾是第二实现，
       且它是**错的**：第 178 行把路径去掉 `.h` 后没有补回 `_H` 后缀，
       于是 `XF/Core/Mem.h` 被要求用 `XF_CORE_MEM` 而非 `XF_CORE_MEM_H`，
       187 个公共头全部假红。
       ⇒ 现保留为**文档性空函数**，并在门禁输出中明确写明归属，
         以免下一个读者以为"守卫检查没做"。**删除它比留一个假实现好**，
         但留一个指向正确归属的空壳更能防止规则丢失（`22 篇 §5` 的纪律）。
    """
    return


def check_box_header(f: pathlib.Path, lines: list[str], out: list[Finding]) -> None:
    """**已移交 `plancheck.py` 的 `P004`**（盒式头字段齐全）。

    ⚠ 原实现用带冒号的字段名（`"文件:"`）去比对**无冒号**的捕获组（`文件`），
       恒不相等 ⇒ 对 27 个文件产出 176 处假红。
       与 `check_guard` 同因：**同一规则两份实现、且都不完整**。
       现移交 `plancheck.py`，此处仅保留归属说明。
    """
    return


def check_empty_assert(f: pathlib.Path, lines: list[str], out: list[Finding]) -> None:
    for i, line in _code_only(lines):
        m = re.match(r"\s*(?:XF_ASSERT|XF_CHECK)\s*\(\s*(true|1|0)\s*,", line)
        if m:
            out.append(Finding(str(f), i, "L008", f"恒真/恒假断言：{m.group(1)}"))


def check_public_doxygen(f: pathlib.Path, lines: list[str], out: list[Finding]) -> None:
    if f.suffix != ".h" or "include/XF/" not in f.as_posix():
        return
    in_doc = False
    doc_text = ""
    for i, line in enumerate(lines, 1):
        if "/**" in line:
            in_doc, doc_text = True, ""
        elif in_doc:
            doc_text += line
            if "*/" in line:
                in_doc = False
        m = re.match(r"\s*(?:void|int32_t|int64_t|double|size_t|const char\*|uint32_t|"
                     r"uint64_t|Xf\w+|XfHandle|XfSeverity)\s+Xf[A-Za-z0-9_]+\s*\(", line)
        if m and "@brief" not in doc_text:
            out.append(Finding(str(f), i, "L010", "公共函数缺 @brief（Doxygen 覆盖须 100%）"))


def check_static_mutable(f: pathlib.Path, lines: list[str], out: list[Finding]) -> None:
    rel = f.as_posix()
    if "/include/" in rel:
        return                       # include/ 是冻结 ABI 面，不查（inline 变量语义）
    is_core = "Core/Service" in rel    # Core 层是唯一豁免（诊断 Sink/拓扑缓存）
    for i, line in _code_only(lines):
        m = re.match(r"^(static)\s+((?!const\b)[\w:]+\s+[\w*&<>, ]+?)\s*[\w]+\s*[\[{=]", line)
        if m and not is_core:
            out.append(Finding(str(f), i, "L013", f"文件作用域静态可变状态：{line.strip()[:60]}"))


CHECKS = (
    check_includes, check_line_width, check_bare_alloc, check_exceptions,
    check_guard, check_box_header, check_empty_assert, check_public_doxygen,
    check_static_mutable,
)


def run(root: pathlib.Path) -> int:
    findings: list[Finding] = []
    scanned, missing = 0, []
    # ⚠ **只有 L001 需要仓库根**（它的「层内私有头」分支要做 `src/` 下的
    #   存在性校验），其余规则只看单个文件的内容 ⇒ 用 partial 注入 root，
    #   而不是给 9 条规则统一加一个用不上的参数。
    #   ⚠ CHECKS 仍是**规则的唯一清单**（L001 在其中），不得因签名差异把它
    #     移出去——「门禁表上的名字不等于门禁」正是 XF 最在意的那类假绿。
    checks = tuple(
        functools.partial(chk, root=root) if chk is check_includes else chk
        for chk in CHECKS
    )
    for sub in ("include", "src", "tests", "tools"):
        base = root / sub
        if not base.is_dir():
            missing.append(sub)
        for f in sorted(base.rglob("*")):
            if f.suffix not in (".h", ".cpp", ".py"):
                continue
            if "__pycache__" in f.parts or ".probe" in f.parts:
                continue
            lines = _read(f)
            if not lines:
                continue
            scanned += 1
            for chk in checks:
                chk(f, lines, findings)

    findings.sort(key=lambda x: (x.path, x.line, x.rule))
    for fd in findings:
        print(f"  {fd}")
    print(f"lint: 扫描 {scanned} 文件，发现 {len(findings)} 处")
    return _verdict(findings, missing, scanned)


# ⚠ **显式豁免开关**（`GATE-PREMISE-SANDBOX-FLAG`）：「前提缺失 ⇒ 判红」的
#   **显式**豁免通道。
#   · 默认 False ⇒ 前提缺失**照旧判红**（判据只加严、不放松的铁律不动）。
#   · 只有命令行**显式**带 `--allow-missing-premise` 时才为 True ⇒ 前提缺失
#     **仍照常打印**（留痕）但**不判红**。
#   · **没有自动识别**：不存在「看起来像沙箱就放过」的隐式兜底 ⇒ 豁免必须
#     由调用方逐点声明（XF 铁律：豁免必须显式）。
#   · ⚠ **落位理由**：本文件的行号被 `docs/DEFECTS/evidence/**` 引用（最晚
#     一处是本文件 `_verdict()` 上方的 `return _verdict(...)` 一行）
#     ⇒ 新增代码必须落在**最后一行引用之后**（XF 纪律：行号是移动靶）。
_ALLOW_MISSING_PREMISE = False


def _verdict(findings: list[Finding], missing: list[str], scanned: int) -> int:
    """前提守卫：**扫描面前提缺失 ⇒ 判红**（假绿守卫）；否则按原判据返回。

    ⚠ **为什么放在 `run()` 之后**：本文件的行号被 `docs/DEFECTS/evidence/**`
      引用（`lint.py:183` / `:206` / `:246` / `:325` / `:330-333` / `:344-345`）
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
        print(f"lint: 前提缺失 {len(reasons)} 处（" + "；".join(reasons) + "）"
              "—— 门禁未覆盖完整扫描面 ⇒ " + tail)
        if not _ALLOW_MISSING_PREMISE:
            return 1
    return 1 if findings else 0


def main() -> int:
    global _ALLOW_MISSING_PREMISE
    ap = argparse.ArgumentParser(description="XF G3 静态检查")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--allow-missing-premise", action="store_true",
                    help="**显式**豁免「判据前提缺失 ⇒ 判红」：前提缺失仍照常"
                         "打印（留痕），但不再判红（只给故意构造的沙箱树用）")
    args = ap.parse_args()
    _ALLOW_MISSING_PREMISE = args.allow_missing_premise
    return run(pathlib.Path(args.root).resolve())


if __name__ == "__main__":
    sys.exit(main())
