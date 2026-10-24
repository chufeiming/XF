#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/ruling_ref_check.py
#  模块:   tools / gate（裁定号引用自检门禁）
#  职责:   台账裁定号的**撞号检测**与**悬空引用检测**（裁定 178 裁定 ⑤）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个工具**：台账 `docs/DEFECTS/D-10-dense-rulings.md` 曾让
#      **裁定 39..64 各出现两次**（稠密批在第 11 行起、稀疏批在第 629 行起 ⇒
#      内容不同）⇒ ⇒ **按裁定号引用必然二义**（撞号，裁定 178 批准迁移）。
#      迁移后「号」本身不再是缺陷，但**号段二义会复发** ⇒ ⇒ 必须有**常驻**门禁
#      盯着两件事：① 台账里同一个号**是不是又出现了两次**；② 全仓引用的号
#      **是不是真的存在**（悬空）。二者都是**静态可判**的，且都能**当场造反例**
#      （变异对照自证有牙齿，见 `--selftest` 与
#      `tests/Unit/Gate/TestRulingRefCheck.py`）。
#
#      **三条判据**：
#        R001 **撞号**：`D-10` 台账的**主裁定标题行**（`## 裁定 N` 且其后**不**是
#             「订正」这类**子裁定**位）里，同一个号出现 **> 1 次** ⇒ 判红。
#             ⚠ 子裁定（`## 裁定 N 订正`）是 N 的**派生条目**，**不**另占一号 ⇒
#               不计入撞号（否则迁移后「裁定 177」与「裁定 177 订正」会假红）。
#             ⚠ 区间标题（`## 裁定 20~26`，D-08 实测有此形态）⇒ 20..26 **各占
#               一号**（只取首号会把 21..26 误判成「不存在」⇒ 假红）。
#        R002 **悬空引用**：全仓（排除审计轨两文件 + `docs/BACKLOG/queue.json`
#             + 本门禁自身 + 其反例自测）引用的「裁定 N」，若 N **不在其所属
#             台账**的标题号集合里 ⇒ 判红。
#             ⚠ **所属台账**的判定（四条并列，缺一即误报）：
#               ① **子句边界**：限定词的作用域只到最近的分隔符
#                 （`（` `(` `；` `;` `。` `！` `？` `|` `｜`）为止；
#               ② **立即前项**：限定词与本处之间若已有另一个「裁定 M」⇒ **不继承**
#                 归属（`D-09` 裁定 33 / 裁定 44 ⇒ 后者**不**归 D-09）；
#               ③ **位置引用**：限定词若是**路径 + 行号**（`...md:271`）⇒ 它只是
#                 **位置**而非归属 ⇒ 不构成限定；
#               ④ **无限定词** ⇒ 取**全体台账的并集**（裸引用不误报）。
#             ⇒ 这条**当场**就能抓住「`D-09` 裁定 41 / 42」这种**指向不存在
#             裁定的陈旧引用**（D-09 只到 38）—— 迁移前实测红、迁移后绿。
#             ⚠ **非引用形态**不判：`§裁定 6`（文档**章节**锚点）、
#               `裁定 2026-10-20`（**日期**）。
#        R003 **门禁失明**（基数 0）：台账文件数 0 / D-10 标题数 0 / 引用扫描
#             基数 0 ⇒ **判红**。门禁扫不出东西时**必须红** ⇒ 绝不允许假绿。
#
#      **登记项**（**不是豁免**）：`REGISTERED`（悬空）与 `COLLISION_REGISTERED`
#      （撞号）里逐条登记**已知**的问题及其理由（典型四类：① 台账**自陈**「某号
#      不存在」的刻意引用；② **git log 提交信息原文**的历史引文；③ **并行组员
#      在途**、台账条目待补的引用；④ **已知待负责人订正**的撞号）⇒ 默认**照常
#      打印、单列计数**、`--strict` **判红**、**删掉登记行即恢复判红**。
#      ⚠ 登记项**只对逐处精确匹配**（文件 + 行 + 号）生效 ⇒ 掩盖不了新问题。
#
#      **审计轨排除**：`docs/DEFECTS/evidence/ruling_renumber_map.md` 与
#      `docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv` 是**重编号的
#      审计轨** ⇒ 它们**按设计**含旧号 ⇒ **必须排除**，否则恒判红。
#      `docs/BACKLOG/queue.json` 由**负责人**维护 ⇒ 本门禁不判，只在
#      `--report` 里**计数**供人工复核。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/os/pathlib/re/sys）
#  导出:   main()（CLI：--root / --strict / --report / --selftest）
#  不变量: ① 只读仓库（**不写任何文件**）；审计轨两文件 + queue.json + 本门禁
#             自身与反例自测 **恒排除**
#          ② 子裁定（「裁定 N 订正」）**不**计入撞号
#          ③ 基数 0（台账 0 / 标题 0 / 引用 0）⇒ **判红**（门禁失明即红）
#          ④ 登记项**不是豁免**：照常打印、单列计数、`--strict` 判红
#          ⑤ 输出**不含时间戳/绝对路径** ⇒ 逐次相同（确定性）
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（裁定 178 裁定 ⑤ 的收尾件：撞号 + 悬空引用 +
#                          基数 0 判红 + 登记项 + 变异对照自证）
#      2026-10-22  rev2  在途号登记扩容（179 的新引用点 + 180 派工器 rev2 +
#                          181 批 C-2 取证）⇒ 门禁回到 rc=0（登记 ≠ 豁免）
#===============================================================================
from __future__ import annotations

import argparse
import os
import pathlib
import re
import sys

# ── 台账发现 ───────────────────────────────────────────────────────────────
LEDGER_DIR = "docs/DEFECTS"
LEDGER_RE = re.compile(r"^D-(\d{2})-.+\.md$")
D10_LEDGER = "docs/DEFECTS/D-10-dense-rulings.md"

# ── 恒排除（审计轨 + 负责人 owns + 门禁自身与反例自测）──────────────────────
AUDIT_TRACK = (
    "docs/DEFECTS/evidence/ruling_renumber_map.md",
    "docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv",
)
OWNER_QUEUE = "docs/BACKLOG/queue.json"
SELF_FILES = (
    "tools/ruling_ref_check.py",
    "tests/Unit/Gate/TestRulingRefCheck.py",
)
EXCLUDED = AUDIT_TRACK + (OWNER_QUEUE,) + SELF_FILES

# ── 引用抽取 ───────────────────────────────────────────────────────────────
REF_RE = re.compile(r"裁定\s*(\d+)")
# 标题形态：`## 裁定 N` / `## 裁定 N~M`（区间标题 ⇒ N..M 各占一号）/ `## 裁定 N 订正`
HEAD_RE = re.compile(r"^#{1,6}\s*裁定\s*(\d+)\s*(?:[~～]\s*(\d+))?\s*(.*)$")
QUALIFIER_RE = re.compile(r"D-(\d{2})")
# 子裁定位（「订正」等）⇒ 该标题是 N 的派生条目，不另占一号
SUBRULING_RE = re.compile(r"^(订正|补记|更正|再订正)")
# 子句分隔符：限定词的**作用域**只到最近的分隔符为止（否则跨子句误归属）
CLAUSE_SEP = "（(；;。！？!?|｜"
# 日期形态（`裁定 2026-10-20` = 日期，不是裁定号）
DATE_RE = re.compile(r"-\d{2}-\d{2}\b")

# ── 撞号登记项（**不是豁免**：照常打印、单列计数、`--strict` 判红；
#    删掉登记行即恢复判红；**逐处**登记，不做全局豁免）──────────────────────
COLLISION_REGISTERED = (
    # ⚠ **当前为空**：原有一条「D-10:3593 裁定 151」的撞号登记 ⇒ 已由负责人
    # **把撞号治理裁定改号为 178**（裁定 178 的改号注记）⇒ ⇒ 撞号**消解** ⇒
    # ⇒ ⇒ 该登记行**已删除**（**登记 ≠ 豁免** ⇒ 真相成立就不该留登记）。
)

# ── 登记项（**不是豁免**：照常打印、单列计数、`--strict` 判红）──────────────
REGISTERED = (
    ("docs/DEFECTS/D-10-dense-rulings.md", 3611, 41,
     "裁定 178 段对「D-09 陈旧引用」的**逐字引用**（描述缺陷本身 ⇒ 不是活引用）"),
    ("docs/DEFECTS/D-08-precond-amg-iter-rulings.md", 580, 30,
     "台账**自陈**「brief 里写的『D-10 裁定 30』**不存在**」⇒ 对不存在裁定的刻意引用"),
    ("docs/DEFECTS/evidence/ilu_sym_gate_proposal.md", 27, 30,
     "同上：**自陈**「D-10 裁定 30」不存在"),
    ("docs/DEFECTS/evidence/ilu_sym_gate_proposal.md", 171, 30, "同上"),
    ("docs/DEFECTS/evidence/ilu_sym_gate_proposal.md", 172, 30, "同上"),
    ("docs/DEFECTS/evidence/ilu_sym_gate_proposal.md", 518, 30, "同上"),
    ("docs/DEFECTS/evidence/coupled_partial_field.md", 31, 84,
     "**git log 提交信息原文**的引文（「裁定 84~87」——该批号不在任何台账）"),
    ("docs/DEFECTS/evidence/coupled_partial_field.md", 51, 84, "同上（正文自述）"),
)

# ── 在途文件级登记（文件 + 号 ⇒ 该文件内该号的全部出现）────────────────────
#   适用：**并行组员在途**、负责人已分配号但台账条目**尚未落盘**的引用。
#   ⚠ 仍是**逐文件逐号**的（不是全局豁免）：别的文件 / 别的号照样判红。
REGISTERED_FILES = (
    # ⚠ **当前为空**：原先登记了 179 / 180 / 181 三组「在途号」引用 ⇒ ⇒
    # ⇒ 这三个裁定**已落台账**（裁定 179 / 180 / 181）⇒ ⇒ 门禁**靠真相**变绿
    # ⇒ ⇒ **登记行已删除**（**登记 ≠ 豁免** ⇒ 真相成立就不该留登记）。
)

def _rel(path: pathlib.Path, root: pathlib.Path) -> str:
    return path.relative_to(root).as_posix()


def read_lines(path: pathlib.Path) -> list[str]:
    try:
        return path.read_text(encoding="utf-8").splitlines()
    except (UnicodeDecodeError, OSError):
        return []


def is_subruling(tail: str) -> bool:
    """标题号之后是否是子裁定位（「订正」等）⇒ 派生条目，不另占一号。"""
    t = tail.strip()
    if not t:
        return False
    return bool(SUBRULING_RE.match(t))


def heading_numbers(line: str) -> tuple[list[int], bool]:
    """返回 (该标题占用的裁定号列表, 是否子裁定)。

    ⚠ 区间标题（`## 裁定 20~26`）⇒ 20..26 **各占一号**（D-08 实测有此类形态 ⇒
      只取首号会把 21..26 误判成「不存在」⇒ 假红）。
    ⚠ 子裁定（`## 裁定 N 订正`）⇒ 是 N 的派生条目，**不**另占一号。
    """
    m = HEAD_RE.match(line)
    if not m:
        return [], False
    lo = int(m.group(1))
    hi = m.group(2)
    if is_subruling(m.group(3)):
        return [], True
    if hi:
        hi_i = max(int(hi), lo)
        return list(range(lo, hi_i + 1)), False
    return [lo], False


def collect_ledgers(root: pathlib.Path) -> tuple[dict[str, set[int]], dict[str, int]]:
    """返回 (台账号 -> 标题号集合, 台账号 -> 标题条数)。"""
    ledgers: dict[str, set[int]] = {}
    counts: dict[str, int] = {}
    base = root / LEDGER_DIR
    if not base.is_dir():
        return ledgers, counts
    for path in sorted(base.glob("D-*.md")):
        m = LEDGER_RE.match(path.name)
        if not m:
            continue
        lid = "D-" + m.group(1)
        nums: set[int] = set()
        n = 0
        for line in read_lines(path):
            got, _sub = heading_numbers(line)
            if not got:
                continue
            n += 1
            nums |= set(got)
        ledgers[lid] = nums
        counts[lid] = n
    return ledgers, counts


def iter_repo_files(root: pathlib.Path):
    """遍历仓库文件（跳过 build/ 与 .git/ 与**仓内工作副本**目录）。"""
    for dirpath, dirnames, filenames in os.walk(root):
        rel_dir = os.path.relpath(dirpath, root).replace(os.sep, "/")
        if rel_dir == ".":
            dirnames[:] = [d for d in dirnames if d not in ("build", ".git")]
        # ⚠ **仓内工作副本**（`.probe/` 或 linked worktree）不是受管面 ⇒ 不进扫描面
        dirnames[:] = [d for d in dirnames if not _skip_work_copy(root, dirpath, d)]
        for fn in sorted(filenames):
            full = pathlib.Path(dirpath) / fn
            rel = _rel(full, root)
            if rel in EXCLUDED or rel.startswith("build/") or "/build/" in rel:
                continue
            yield rel, full


def check_collisions(root: pathlib.Path):
    """R001：D-10 台账的主裁定标题号撞号。返回 (撞号清单, 主标题数, 子裁定数)。"""
    path = root / D10_LEDGER
    hits: list[tuple[int, list[int]]] = []
    prim = 0
    sub = 0
    if not path.is_file():
        return hits, prim, sub
    seen: dict[int, list[int]] = {}
    for i, line in enumerate(read_lines(path), 1):
        got, is_sub = heading_numbers(line)
        if is_sub:
            sub += 1
            continue
        if not got:
            continue
        prim += 1
        for num in got:
            seen.setdefault(num, []).append(i)
    for num in sorted(seen):
        if len(seen[num]) > 1:
            hits.append((num, seen[num]))
    return hits, prim, sub


def _resolve_target(window: str, ledgers: dict[str, set[int]]):
    """在子句窗口内解析「所属台账」；返回台账号或 None（= 全体并集）。

    四条并列规则见文件头说明（子句边界 / 立即前项 / 位置引用 / 无限定词）。
    """
    quals = [(m.start(), m.group(1)) for m in QUALIFIER_RE.finditer(window)]
    if not quals:
        return None
    last_ref = None
    for m in REF_RE.finditer(window):
        last_ref = m
    pos, lid = quals[-1]
    if last_ref is not None and last_ref.start() > pos:
        return None                       # 规则 ②：立即前项是另一个「裁定 M」
    if ".md:" in window[pos:]:
        return None                       # 规则 ③：路径 + 行号 = 位置引用
    if "D-" + lid not in ledgers:
        return None
    return "D-" + lid


def check_dangling(root: pathlib.Path, ledgers: dict[str, set[int]]):
    """R002：全仓引用的裁定号是否都存在于其所属台账。"""
    union: set[int] = set()
    for nums in ledgers.values():
        union |= nums
    findings: list[tuple[str, int, int, str]] = []
    total = 0
    queue_hits = 0
    for rel, full in iter_repo_files(root):
        text = "\n".join(read_lines(full))
        if not text:
            continue
        for m in REF_RE.finditer(text):
            num = int(m.group(1))
            prefix = text[:m.start()]
            # § 锚点（`§裁定 6` = 文档**章节**引用）⇒ 不是裁定引用
            if prefix.rstrip().endswith("§"):
                continue
            # 日期形态（`裁定 2026-10-20`）⇒ 不是裁定号
            if DATE_RE.match(text, m.end(1)):
                continue
            if rel == OWNER_QUEUE:
                queue_hits += 1
                continue
            total += 1
            cut = -1
            for i in range(len(prefix) - 1, -1, -1):
                if prefix[i] in CLAUSE_SEP:
                    cut = i
                    break
            window = prefix[cut + 1:][-300:]
            target = _resolve_target(window, ledgers)
            if target is not None:
                if num in ledgers[target]:
                    continue
                why = "%s 台账无此号（该台账标题号 %s）" % (
                    target, _range_text(ledgers[target]))
            else:
                if num in union:
                    continue
                why = "全体台账均无此号"
            line = text.count("\n", 0, m.start()) + 1
            findings.append((rel, line, num, why))
    return findings, total, queue_hits


def _range_text(nums: set[int]) -> str:
    if not nums:
        return "（空）"
    return "%d..%d" % (min(nums), max(nums))


def _registered_reason(rel: str, line: int, num: int):
    """登记项理由（逐处精确匹配，逐文件逐号）；未登记则返回 None。"""
    for rrel, rline, rnum, why in REGISTERED:
        if (rrel, rline, rnum) == (rel, line, num):
            return why
    for frel, fnum, why in REGISTERED_FILES:
        if (frel, fnum) == (rel, num):
            return why
    return None


def _collision_registered(rel: str, num: int, lines: list[int]):
    """撞号登记：**逐处**匹配（文件 + 行 + 号）⇒ 返回登记理由或 None。"""
    for rrel, rline, rnum, why in COLLISION_REGISTERED:
        if rrel == rel and rnum == num and rline in lines:
            return why
    return None


def run(root: pathlib.Path, strict: bool = False, report: bool = False) -> int:
    ledgers, counts = collect_ledgers(root)
    collisions, prim, sub = check_collisions(root)
    dangling, total_refs, queue_refs = check_dangling(root, ledgers)

    registered = [(d[0], d[1], d[2], _registered_reason(d[0], d[1], d[2]), d[3])
                  for d in dangling if _registered_reason(d[0], d[1], d[2])]
    active = [d for d in dangling if _registered_reason(d[0], d[1], d[2]) is None]
    if strict:
        active = active + [(r, l, n, cause) for r, l, n, _why, cause in registered]

    coll_registered = []
    coll_active = []
    for num, lines in collisions:
        why = _collision_registered(D10_LEDGER, num, lines)
        if why is None:
            coll_active.append((num, lines))
        else:
            coll_registered.append((num, lines, why))
    if strict:
        coll_active = coll_active + [(n, l) for n, l, _w in coll_registered]

    blind: list[str] = []
    if not ledgers:
        blind.append("台账文件基数 0（%s 下无 D-*.md）⇒ 门禁失明" % LEDGER_DIR)
    if "D-10" not in ledgers:
        blind.append("D-10 台账缺失（%s）⇒ 门禁失明" % D10_LEDGER)
    elif prim == 0:
        blind.append("D-10 主裁定标题基数 0 ⇒ 门禁失明")
    if total_refs == 0:
        blind.append("引用扫描基数 0 ⇒ 门禁失明")

    n_files = sum(1 for _ in iter_repo_files(root))
    print("ruling_ref_check: 扫描 %d 文件 · 台账 %d 个 · D-10 主裁定 %d 个"
          "（子裁定 %d 个）· 引用 %d 处"
          % (n_files, len(ledgers), prim, sub, total_refs))
    print("ruling_ref_check: D-10 主裁定号域 %s"
          % _range_text(ledgers.get("D-10", set())))
    if report:
        for lid in sorted(ledgers):
            print("  台账 %s：标题 %d 条 / 号 %s"
                  % (lid, counts[lid], _range_text(ledgers[lid])))
        print("  `queue.json`（负责人 owns，本门禁不判）：引用 %d 处" % queue_refs)

    if coll_active:
        print("ruling_ref_check: **撞号 %d 处**：" % len(coll_active))
        for num, lines in coll_active:
            print("  [撞号] %s 裁定 %d —— 出现 %d 次（行 %s）"
                  % (D10_LEDGER, num, len(lines),
                     " / ".join(str(x) for x in lines)))
    else:
        print("ruling_ref_check: 撞号检测：无（✓）")

    if coll_registered:
        print("ruling_ref_check: 撞号登记项 %d 处（**不是豁免**：照常打印、"
              "单列计数；`--strict` 判红；删掉登记行即恢复判红）"
              % len(coll_registered))
        for num, lines, why in coll_registered:
            print("  [登记·撞号] %s 裁定 %d —— 出现 %d 次（行 %s）：%s"
                  % (D10_LEDGER, num, len(lines),
                     " / ".join(str(x) for x in lines), why))

    if active:
        print("ruling_ref_check: **悬空引用 %d 处**：" % len(active))
        for rel, line, num, why in active:
            print("  [悬空] %s:%d 裁定 %d —— %s" % (rel, line, num, why))
    else:
        print("ruling_ref_check: 悬空引用检测：无（✓）")

    if registered:
        print("ruling_ref_check: 登记项 %d 处（**不是豁免**：照常打印、"
              "单列计数；`--strict` 判红；删掉登记行即恢复判红）" % len(registered))
        for rel, line, num, why, cause in registered:
            print("  [登记] %s:%d 裁定 %d —— %s（成因：%s）"
                  % (rel, line, num, why, cause))

    for b in blind:
        print("  [失明] %s" % b)

    if coll_active or active or blind:
        print("ruling_ref_check: **判红**（撞号 %d / 悬空 %d / 失明 %d）"
              % (len(coll_active), len(active), len(blind)))
        return 1
    print("ruling_ref_check: 一致（裁定号引用闭合：撞号 0 · 悬空 0）")
    return 0


# ── 变异对照自证（--selftest）──────────────────────────────────────────────
def _write(path: pathlib.Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def _mini_tree(base: pathlib.Path) -> pathlib.Path:
    """最小同构镜像树：一个台账 + 一个引用文件。"""
    base.mkdir(parents=True, exist_ok=True)
    _write(base / "docs" / "DEFECTS" / D10_LEDGER.split("/")[-1],
           "# 迷你台账\n\n## 裁定 10：甲\n\n## 裁定 20：乙\n\n"
           "## 裁定 20 订正：乙的订正\n")
    _write(base / "docs" / "DEFECTS" / "D-09-dense-contract-rulings.md",
           "# 迷你台账 09\n\n## 裁定 5：丙\n")
    _write(base / "docs" / "note.md",
           "引用 `docs/DEFECTS/D-10-dense-rulings.md` 裁定 10 与裁定 20。\n")
    return base


def selftest() -> int:
    """变异对照：造撞号 ⇒ 红；造悬空引用 ⇒ 红；干净树 ⇒ 绿。"""
    import shutil
    import tempfile

    failures = 0
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="ruling_ref_check_"))
    try:
        base = _mini_tree(tmp / "base")
        rc = run(base)
        print("selftest: 干净树 ⇒ rc=%d（期望 0）" % rc)
        if rc != 0:
            failures += 1

        # ── 变异 1：撞号（把「## 裁定 10」再加一次）──────────────────────
        m1 = tmp / "m_collision"
        shutil.copytree(base, m1)
        p = m1 / "docs" / "DEFECTS" / "D-10-dense-rulings.md"
        p.write_text(p.read_text(encoding="utf-8") + "\n## 裁定 10：重复的甲\n",
                     encoding="utf-8")
        rc = run(m1)
        print("selftest: 变异 1（撞号）⇒ rc=%d（期望 1）" % rc)
        if rc != 1:
            failures += 1

        # ── 变异 2：悬空引用（引一个不存在的号）─────────────────────────
        m2 = tmp / "m_dangling"
        shutil.copytree(base, m2)
        p = m2 / "docs" / "note.md"
        p.write_text(p.read_text(encoding="utf-8") + "再引 `D-10-dense-rulings.md` 裁定 999。\n",
                     encoding="utf-8")
        rc = run(m2)
        print("selftest: 变异 2（悬空引用）⇒ rc=%d（期望 1）" % rc)
        if rc != 1:
            failures += 1

        # ── 变异 3：跨台账悬空（引 D-09 不存在的号）──────────────────────
        m3 = tmp / "m_cross"
        shutil.copytree(base, m3)
        p = m3 / "docs" / "note.md"
        p.write_text("引 `docs/DEFECTS/D-09-dense-contract-rulings.md` 裁定 10。\n",
                     encoding="utf-8")
        rc = run(m3)
        print("selftest: 变异 3（跨台账悬空）⇒ rc=%d（期望 1）" % rc)
        if rc != 1:
            failures += 1

        # ── 变异 4：子裁定不误报（迷你树本就有「裁定 20 订正」）──────────
        m4 = tmp / "m_sub"
        shutil.copytree(base, m4)
        p = m4 / "docs" / "DEFECTS" / "D-10-dense-rulings.md"
        p.write_text(p.read_text(encoding="utf-8") + "\n## 裁定 20 订正二：再订正\n",
                     encoding="utf-8")
        rc = run(m4)
        print("selftest: 变异 4（子裁定不计入撞号）⇒ rc=%d（期望 0）" % rc)
        if rc != 0:
            failures += 1

        # ── 变异 5：基数 0（台账清空 ⇒ 门禁失明 ⇒ 红）──────────────────
        m5 = tmp / "m_blind"
        shutil.copytree(base, m5)
        p = m5 / "docs" / "DEFECTS" / "D-10-dense-rulings.md"
        p.write_text("# 没有裁定的台账\n", encoding="utf-8")
        rc = run(m5)
        print("selftest: 变异 5（标题基数 0 ⇒ 失明判红）⇒ rc=%d（期望 1）" % rc)
        if rc != 1:
            failures += 1

        # ── 变异 6：日期 / 章节锚点不误判 ───────────────────────────────
        m6 = tmp / "m_date"
        shutil.copytree(base, m6)
        p = m6 / "docs" / "note.md"
        p.write_text("负责人裁定 2026-10-20 的口径；另见 `D-10-dense-rulings.md` §裁定 6。\n",
                     encoding="utf-8")
        rc = run(m6)
        print("selftest: 变异 6（日期 / 章节锚点不误判）⇒ rc=%d（期望 0）" % rc)
        if rc != 0:
            failures += 1

        # ── 变异 7：区间标题不误判（D-08 的「裁定 20~26」形态）──────────
        m7 = tmp / "m_range"
        shutil.copytree(base, m7)
        p = m7 / "docs" / "DEFECTS" / "D-10-dense-rulings.md"
        p.write_text("# 台账\n\n## 裁定 20~26：区间标题\n", encoding="utf-8")
        p = m7 / "docs" / "note.md"
        p.write_text("引 `D-10-dense-rulings.md` 裁定 26。\n", encoding="utf-8")
        rc = run(m7)
        print("selftest: 变异 7（区间标题 20~26 ⇒ 26 存在）⇒ rc=%d（期望 0）" % rc)
        if rc != 0:
            failures += 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print("selftest: 断言 7 项，失败 %d 项" % failures)
    return 1 if failures else 0


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF 裁定号引用自检门禁（撞号 + 悬空引用 + 基数 0 判红）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--strict", action="store_true",
                    help="登记项一并判红（登记项默认只提示）")
    ap.add_argument("--report", action="store_true",
                    help="打印各台账号域与 queue.json 引用计数（人工复核用）")
    ap.add_argument("--selftest", action="store_true",
                    help="跑变异对照自证（造撞号 / 造悬空引用 ⇒ 必须红）")
    args = ap.parse_args()

    if args.selftest:
        return selftest()

    root = pathlib.Path(args.root).resolve()
    if not root.is_dir():
        print("ruling_ref_check: 仓库根不存在：%s" % args.root, file=sys.stderr)
        return 2
    if not (root / D10_LEDGER).is_file():
        print("ruling_ref_check: 台账缺失：%s（门禁不可用）" % D10_LEDGER,
              file=sys.stderr)
        return 2
    code = run(root, strict=args.strict, report=args.report)
    _report_work_copies()
    return code


# ── 仓内工作副本排除（`.probe/` 等）────────────────────────────────────────
# ⚠ **先例**：`tools/lint.py` 早已排除路径含 `.probe` 的文件 ⇒ 本门禁同款处置
#   （先例**不等于**结论 ⇒ 本文件**单独自证**：见下方「验收证据」）。
# ⚠ **只排除副本，不放宽任何真树判据**：阈值 / 集合 / 规则一条未动；本处置
#   只在**目录层**剪掉「同一 commit 的第二份拷贝」⇒ 真树覆盖**逐字不变**。
WORK_COPY_DIRS = (".probe",)
_SKIPPED_WORK_COPIES: dict[str, str] = {}


def _skip_work_copy(root: pathlib.Path, dirpath: str, name: str) -> bool:
    """`dirpath/name` 是否为**仓内工作副本**目录 ⇒ 是则不进扫描面。

    两条判据（**只认副本**，不猜测、不放宽任何真树判据）：
      ① **目录名**在 `WORK_COPY_DIRS` 内（`.probe` —— 先例：`tools/lint.py`）；
      ② 目录内含 `.git` **文件**（linked worktree 的签名 ⇒ 与目录名无关 ⇒
         覆盖「其它工作副本目录」，如 `.probe/<任务>/wt`）。
    ⚠ **只作用于子目录**：扫描根本身**不判**（扫描根可能就是一个 worktree）。
    """
    cand = pathlib.Path(dirpath) / name
    reason = ""
    if name in WORK_COPY_DIRS:
        reason = "目录名 %s（先例：`tools/lint.py` 的同名排除）" % name
    else:
        marker = cand / ".git"
        if marker.is_file():
            try:
                head = marker.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                head = ""
            if head.startswith("gitdir:"):
                reason = "linked worktree（`.git` 是文件 ⇒ 工作副本根）"
    if not reason:
        return False
    rel = os.path.relpath(cand, root).replace(os.sep, "/")
    _SKIPPED_WORK_COPIES.setdefault(rel, reason)
    return True


def _report_work_copies() -> None:
    """打印被跳过的仓内工作副本目录（**可审计**：一眼看出跳过了哪些目录）。

    ⚠ **无副本时一个字都不打印** ⇒ 真树的输出与既有**逐字一致**。
    """
    if not _SKIPPED_WORK_COPIES:
        return
    print("ruling_ref_check: 跳过仓内工作副本 %d 个目录"
          "（**不属于受管面** ⇒ 不进扫描面）：" % len(_SKIPPED_WORK_COPIES))
    for rel in sorted(_SKIPPED_WORK_COPIES):
        print("  [跳过] %s —— %s" % (rel, _SKIPPED_WORK_COPIES[rel]))


if __name__ == "__main__":
    sys.exit(main())
