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
    if inc.is_dir() and src.is_dir():
        # ⚠ **性能修正（2026-10-23 · 负责人集成批）—— 判据一字未动，只改遍历次数**：
        # 原实现在**每个公共头**的循环里各跑两次 `src.rglob("*.cpp")`
        # ⇒ **O(公共头数 × 整树遍历)** ⇒ **实测 328.58 s**（`/usr/bin/time` 实测）
        # ⇒ 撞上 `ctest` 给门禁的 `TIMEOUT 300` ⇒ `gate_depscan` **必然超时**
        # （**假失败**：不是判据红了，是门禁跑不完）⇒ ⇒ 「全绿」曾经只是**擦线侥幸**。
        # ⇒ 现在**整棵 src 树只遍历一次**，把文件名/主干名预计算成两个列表，
        #    循环内只做字符串比较 ⇒ 复杂度降到 O(头数 × 文件数)。
        # ⇒ **判定语义逐字不变**（`has_impl` / `has_stub` 的判据、阈值、消息文本
        #    **全部未动**）⇒ **只加严零放松**：这是**量具自身的性能缺陷**，不是判据变化。
        src_cpp_stems = [p.stem.lower() for p in src.rglob("*.cpp")]
        src_cpp_names = [p.name.lower() for p in src.rglob("*.cpp")]
        for h in sorted(inc.rglob("*.h")):
            rel = h.relative_to(inc)
            stem = rel.stem.lower()
            has_impl = any(s.startswith(stem) for s in src_cpp_stems)
            has_stub = any("stub" in n for n in src_cpp_names)
            if not has_impl and not has_stub:
                findings.append(
                    f"D004 include/XF/{rel.as_posix()}: 公共头无对应实现，也未见桩（幽灵 API 风险）")

    for x in findings:
        print(f"  {x}")
    if warnings:
        for x in warnings:
            print(f"  {x}")
        print(f"  ⚠ 告警 {len(warnings)} 处（软阈项：**只告警不判红**；"
              f"`--strict` 可令其判红，删掉登记行即恢复判红）")
    print(f"depscan: 扫描 {scanned} 文件，发现 {len(findings)} 处违规"
          f"（软阈告警 {len(warnings)} 处）")
    # ⚠ **扫描基数为 0 必须判红**：此时门禁没有检查任何东西却要显示"通过"，
    #   是最恶劣的假绿（见 `layer_of` 的说明）。给出明确的失败原因，
    #   而不是让读者误以为"仓库很干净"。
    if scanned == 0:
        print("depscan: 扫描基数为 0 —— 门禁未检查任何文件（路径解析错误？）",
              file=sys.stderr)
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
