#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/depscan.py
#  模块:   tools / gate（G4 依赖方向）
#  职责:   校验"依赖只向下"、目录扇出阈值与 include/src 镜像
#          （`txt/XF/02_分层架构与数据流.md §3`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **XF 架构的第一纪律就是依赖只向下**，故它是**唯一一条"看起来只是
#      约束、实际防住整类架构腐化"的门禁**。XK 与 XF 的经验是：一旦某层
#      开始向上 include，此后半年里所有层序讨论都变成徒劳——因为现实已经
#      不是讨论中的那个形状了。
#
#      **层号表的唯一事实源是本文件的 `LAYERS`，不是 include 目录名**。
#      目录名可以与层号解耦（如 `Linalg/Sparse` 属 L2），靠目录名推断层号
#      在有子目录时会出错。这也是它与 `src/CMakeLists.txt` 必须同步的原因——
#      三处（层序图 / CMakeLists / 本表）改齐了才算生效。
#
#      **规则号与 `lint.py` 的编号空间独立**：`D001`–`D006` 属本工具，
#      与 lint 的 `L001`–`L014` 无对应关系（见 `01 篇` 的说明）。
#===============================================================================
from __future__ import annotations

import argparse
import collections
import pathlib
import re
import sys

# ── 层号表（唯一事实源；与 src/CMakeLists.txt、txt/XF/02 篇三层同步）──────
LAYERS: dict[str, int] = {
    "Core": 0,
    "Math": 1,
    "Linalg": 2,
    "Mesh": 3,
    "Field": 4,
    "Elem": 5,
    "Material": 6,
    "Form": 7,
    "Solver": 8,
    "Post": 9,
    "Comp": 10,
    "Runtime": 11,
    "IO": 12,
}

# 目录扇出阈值（`02 篇 §6.1`）：软阈告警，硬阈判红
FANOUT_SOFT = 12
FANOUT_HARD = 20

INCLUDE_RE = re.compile(r'#\s*include\s*"XF/([A-Za-z0-9_/]+)\.h"')

# ── D004 的主体判定：该头是否**声明了公共入口**（函数原型）──────────────
# ⚠ **为什么要这一层**（2026-10-24 · 队列项 `GATE-DEPSCAN-D004-FIX`）：
#   D004 的真命题是「**声明了却链接不到**」（幽灵 API）。纯类型头（只有
#   `typedef` / `enum` / `struct`，**没有任何入口**）在链接期不可能缺符号
#   ⇒ 拿它判红是**假红**（假红会让门禁被整体忽略 —— 本仓 `24 篇 §8.3` 的教训）。
#   真树上的两个纯类型头：`include/XF/Core/Entity.h`（不透明句柄登记表）、
#   `include/XF/Solver/CycleSpectrum.h`（纯数据载体）⇒ 两者**都不需要** .cpp。
#   ⚠ **探测器与 `tools/gen_stub.py` 的 C++ 声明解析器交叉校验过**：真树
#     **69/69 个公共头口径一致**（口径 = 「是否至少有一个入口」）
#     ⇒ 两道门禁对「什么算入口」的认定不会分叉。
# ⚠ **只认原型（`...);`）不认定义（`...) {`）**：头内 `static inline` 的定义
#   **自带实现** ⇒ 不需要 src 侧的 .cpp ⇒ 判它「声明了入口」是错的。
_COMMENT_BLOCK = re.compile(r"/\*.*?\*/", re.S)
_COMMENT_LINE = re.compile(r"//[^\n]*")
_PROTO_RE = re.compile(
    r"^[ \t]*(?:[A-Za-z_][A-Za-z0-9_]*[ \t*&]+)+"
    r"[A-Za-z_][A-Za-z0-9_]*[ \t]*\([^;{]*\)[ \t]*;",
    re.MULTILINE)


def declares_entry(text: str) -> bool:
    """该公共头是否声明了至少一个**函数原型**（= 公共入口）。

    ⚠ **剥注释时必须保留换行**（`\\n` 计数不变）：否则块注释被替换成单个空格
      会把两行并成一行 ⇒ 行首的原型被挤到行中 ⇒ 探测器漏判 ⇒ **假绿**。
    ⚠ 正则剥注释在本仓是安全的：公共头里**没有**字符串字面量含 `//` 或 `/*`
      （实测 `include/XF/**` 零命中）⇒ 无需字面量状态机（`gen_stub.py` 有，
      因为它还要处理 `.cpp` 里的路径字面量）。
    """
    body = _COMMENT_BLOCK.sub(lambda m: "\n" * m.group(0).count("\n"), text)
    body = _COMMENT_LINE.sub(" ", body)
    return _PROTO_RE.search(body) is not None


def layer_of(rel: str) -> int | None:
    """由相对路径取层号。⚠ **必须剥掉 `include/XF/` 与 `src/` 两级前缀**。

    第五次假绿（2026-10-11）：第一版直接拿 `XF/Core/Diag.h` 去查 LAYERS，
    取 `parts[0] == 'XF'` ⇒ 恒为 None ⇒ **一个文件都没扫过**，却输出
    "扫描 0 文件，发现 0 处"并**返回 0（通过）**。
    形态最恶劣：它既没有报错，也没有红色，只是**什么都没检查**。
    ⇒ 对策（纪律已写入 `24 篇 §8.2`）：
      ① 门禁必须报告**扫描基数**，且基数为 0 时一律判红；
      ② 路径解析必须剥到模块根，解析失败要**可区分**于"该层不存在"。
    """
    parts = [p for p in pathlib.PurePosixPath(rel).parts if p not in ("include", "XF", "src")]
    if not parts:
        return None
    return LAYERS.get(parts[0])


def run(root: pathlib.Path, strict: bool = False) -> int:
    findings: list[str] = []
    warnings: list[str] = []
    scanned = 0

    for base in (root / "include" / "XF", root / "src"):
        if not base.is_dir():
            continue
        for f in sorted(base.rglob("*")):
            if f.suffix not in (".h", ".cpp"):
                continue
            rel = f.relative_to(root).as_posix()
            parts = pathlib.PurePosixPath(rel).parts
            own = layer_of("/".join(parts[1:])) if parts[0] == "include" else layer_of("/".join(parts))
            if own is None:
                continue
            scanned += 1
            try:
                text = f.read_text(encoding="utf-8")
            except (UnicodeDecodeError, OSError):
                continue
            for m in INCLUDE_RE.finditer(text):
                dep = m.group(1)
                dparts = pathlib.PurePosixPath(dep).parts
                dlayer = LAYERS.get(dparts[0])
                if dlayer is None:
                    continue
                if dlayer > own:
                    ln = text[: m.start()].count("\n") + 1
                    findings.append(
                        f"D001 {rel}:{ln}: 依赖向上（{dep} 属 L{dlayer} > 本文件 L{own}）")

    # ── 目录扇出 ─────────────────────────────────────────────────────────
    for base in (root / "src", root / "include" / "XF"):
        if not base.is_dir():
            continue
        for d in sorted(p for p in base.rglob("*") if p.is_dir()):
            n = sum(1 for p in d.iterdir() if p.suffix in (".h", ".cpp"))
            if n > FANOUT_HARD:
                findings.append(f"D002 {d.relative_to(root).as_posix()}: 文件数 {n} > 硬阈 {FANOUT_HARD}")
            elif n > FANOUT_SOFT:
                # ⚠ **软阈 = 告警，不是判红**（`02 篇 §6.1` 阈值纪律表：「超越动作」列
                #   只点名 **D002 判红**；本工具头注亦写明「软阈告警，硬阈判红」）。
                #   ⇒ D003 只**照常打印 + 单列计数**，`--strict` 可令其判红，
                #   **删掉登记行即恢复判红**（与 ghostapi / deadopts 同一范式）。
                #   ⚠ **阈值数值零改动**（FANOUT_SOFT / FANOUT_HARD 一律不动）。
                warnings.append(
                    f"D003 {d.relative_to(root).as_posix()}: 文件数 {n} > 软阈 {FANOUT_SOFT}")

    # ── include/src 镜像（公共头必须有一处实现或桩）─────────────────────
    inc = root / "include" / "XF"
    src = root / "src"
    d004_subjects = 0
    d004_skipped = 0
    d004_hits = 0
    d004_probe_failed = False
    if inc.is_dir() and src.is_dir():
        # ⚠ **性能修正（2026-10-23 · 负责人集成批）—— 判据一字未动，只改遍历次数**：
        # 原实现在**每个公共头**的循环里各跑两次 `src.rglob("*.cpp")`
        # ⇒ **O(公共头数 × 整树遍历)** ⇒ **实测 328.58 s**（`/usr/bin/time` 实测）
        # ⇒ 撞上 `ctest` 给门禁的 `TIMEOUT 300` ⇒ `gate_depscan` **必然超时**
        # （**假失败**：不是判据红了，是门禁跑不完）⇒ ⇒ 「全绿」曾经只是**擦线侥幸**。
        # ⇒ 现在**整棵 src 树只遍历一次**，把文件名/主干名预计算成两个列表，
        #    循环内只做字符串比较 ⇒ 复杂度降到 O(头数 × 文件数)。
        #
        # ⚠ **D004 判据修正（2026-10-24 · 队列项 `GATE-DEPSCAN-D004-FIX`）**：
        #   旧判据 `has_stub = any("stub" in 文件名 for 全仓 .cpp)` 是**全仓口径**
        #   ⇒ 真树 **36 个 `Stub.cpp`** ⇒ 断言**恒为真** ⇒ D004 **在真树上永不
        #   触发**（断言恒真 ⇒ 规则无牙 ⇒ 台账却把它标成「已验证」）。
        #   旧 `has_impl` 亦是**全树前缀匹配** ⇒ 跨层的同名文件也能顶替。
        #   ⇒ 新判据**对着 D004 的原始意图**修（公共头 ↔ src 模块镜像；幽灵 API
        #     = 声明了却链接不到），不是对着症状打补丁：
        #     ① **主体**：只管**声明了公共入口**的头（纯类型/聚合头无链接期风险
        #        ⇒ 不误报）；
        #     ② `has_impl`：**本层内**存在镜像模块 `src/<Layer>/<Stem>/` 的非桩
        #        `.cpp`，**或**同层存在**逐字同名**的 `<Stem>.cpp`
        #        （`src/Core/Service/Diag.cpp` 这类「层内共享实现目录」是既有形态，
        #          见 `02 篇 §6`；`src/Linalg/Sparse/Csr.cpp` 这类「实现文件名不随
        #          头名」的形态由镜像目录分支覆盖 ⇒ **文件名不必等于头名**）；
        #     ③ `has_stub`：**只有**本头自己的镜像桩 `src/<Layer>/<Stem>/Stub.cpp`
        #        算数（与 `tools/gen_stub.py` 的桩落点 `module_dir(h) = h.rel.stem`
        #        **同源** ⇒ 两道门禁对「镜像」的认定不会分叉）。
        #   ⇒ **真命题**：*「声明了公共入口的公共头，其镜像模块在 src 侧必须存在
        #     实现或桩。」*
        #   ⇒ **一条能证伪它的输入**：*「公共头声明了入口，镜像模块
        #     `src/<Layer>/<Stem>/` 下既无 `.cpp` 也无 `Stub.cpp` ⇒ 必须判红。」*
        #   ⇒ **伞头**（`include/XF/XF.h`）**显式跳过**：它无层号 ⇒ 无镜像目录 ⇒
        #     `gen_stub.py`（`UMBRELLA_REL`）同款处置（**不产桩**）；其入口级覆盖
        #     是 G11 的职守 ⇒ D004 不重复红（队列项 acceptCriteria ⑥）。
        layer_stems: dict[str, set[str]] = {}      # 层 → 该层内所有 .cpp 主干名
        mirror_impl: dict[str, set[str]] = {}      # "层/模块" → 镜像目录内的非桩主干名
        mirror_stub: set[str] = set()              # "层/模块" → 该镜像目录有 Stub.cpp
        for p in src.rglob("*.cpp"):
            parts = p.relative_to(src).parts
            if len(parts) < 2:
                continue                            # src/ 根下的 .cpp：无层 ⇒ 不参与镜像
            layer = parts[0]
            if layer not in LAYERS:
                continue
            layer_stems.setdefault(layer, set()).add(p.stem.lower())
            if len(parts) >= 3:
                mod = f"{layer}/{parts[1]}"        # 镜像目录 = 层下的第一个子目录
                if p.name == "Stub.cpp":
                    mirror_stub.add(mod)
                else:
                    mirror_impl.setdefault(mod, set()).add(p.stem.lower())

        d004_subjects = 0
        d004_skipped = 0
        d004_hits = 0
        for h in sorted(inc.rglob("*.h")):
            rel = h.relative_to(inc)
            parts = rel.parts
            if len(parts) < 2 or parts[0] not in LAYERS:
                d004_skipped += 1                  # 伞头 / 层号表外 ⇒ 无镜像目录
                continue
            layer = parts[0]
            stem = h.stem
            try:
                text = h.read_text(encoding="utf-8")
            except (UnicodeDecodeError, OSError):
                continue
            if not declares_entry(text):
                continue                            # 纯类型/聚合头 ⇒ 无链接期风险
            d004_subjects += 1
            mirror = f"{layer}/{stem}"
            has_impl = (bool(mirror_impl.get(mirror)) or
                        stem.lower() in layer_stems.get(layer, ()))
            has_stub = mirror in mirror_stub
            if not has_impl and not has_stub:
                d004_hits += 1
                findings.append(
                    f"D004 include/XF/{rel.as_posix()}: 公共头声明了公共入口，"
                    f"但镜像模块 src/{mirror}/ 既无实现也无桩（幽灵 API 风险）")
        # ⚠ **防假绿守卫**：若一个「声明了入口」的头都没探测到 ⇒ 探测器失效
        #   （或 include/ 下被清空）⇒ 此时门禁**什么都没检查**却要显示「通过」
        #   ⇒ 最恶劣的假绿（同 `scanned == 0` 的既有范式）⇒ 一律判红。
        #   ⚠ 守卫在**打印之后**才判红（与既有 `scanned == 0` 守卫同位置）⇒
        #   ⇒ 读者仍能看到本轮**其它**规则的发现，不被这条守卫截断输出。
        d004_probe_failed = (d004_subjects == 0)
        if d004_probe_failed:
            print("depscan: D004 探测到 0 个「声明了公共入口」的公共头 —— "
                  "探测器失效（门禁未检查任何东西）", file=sys.stderr)

    for x in findings:
        print(f"  {x}")
    if warnings:
        for x in warnings:
            print(f"  {x}")
        print(f"  ⚠ 告警 {len(warnings)} 处（软阈项：**只告警不判红**；"
              f"`--strict` 可令其判红，删掉登记行即恢复判红）")
    if d004_subjects > 0:
        print(f"depscan: D004: 检查 {d004_subjects} 个声明了入口的公共头"
              f"（跳过 {d004_skipped} 个无镜像目录的头），命中 {d004_hits} 处")
    print(f"depscan: 扫描 {scanned} 文件，发现 {len(findings)} 处违规"
          f"（软阈告警 {len(warnings)} 处）")
    # ⚠ **扫描基数为 0 必须判红**：此时门禁没有检查任何东西却要显示"通过"，
    #   是最恶劣的假绿（见 `layer_of` 的说明）。给出明确的失败原因，
    #   而不是让读者误以为"仓库很干净"。
    if scanned == 0:
        print("depscan: 扫描基数为 0 —— 门禁未检查任何文件（路径解析错误？）",
              file=sys.stderr)
        return 1
    if d004_probe_failed:
        return 1
    return 1 if (findings or (strict and warnings)) else 0


def main() -> int:
    ap = argparse.ArgumentParser(description="XF G4 依赖方向检查")
    ap.add_argument("--root", default=".")
    ap.add_argument("--strict", action="store_true",
                    help="把软阈告警一并按判红处理（证明它们没被吞掉）")
    args = ap.parse_args()
    return run(pathlib.Path(args.root).resolve(), strict=args.strict)


if __name__ == "__main__":
    sys.exit(main())
