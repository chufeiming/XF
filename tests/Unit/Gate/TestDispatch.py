#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestDispatch.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   G13 常驻开发队列门禁（`tools/dispatch.py`）的**反例自测**：
#          证明「文件所有权冲突」判定**认目录包含关系**，且**不误伤**
#          同前缀不同名的兄弟文件（XF 门禁纪律：任何一条规则的
#          「新增即红」承诺，都必须有一条能触发它的反例测试）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **被测的判据**（裁定 180）：`dispatch.py` 判定两项的 `owns` 是否冲突时，
#      **必须按路径包含关系**判，不能只比逐字符相同 ⇒ 否则
#      「拥有目录 `include/XF/Solver/`」与「拥有其下文件
#      `include/XF/Solver/Fatigue.h`」会被判为**不冲突** ⇒ 两个组员被
#      同时派到同一目录树 ⇒ **并行踩踏**。
#
#      ⚠ **本门禁只加严、零放松**：原先判冲突的仍判冲突；原先判不冲突的
#      只在「确为目录包含关系」时才新增为冲突。
#
#      **变异组（6 组，每组先证明变红、再撤销证明变绿）**：
#        N1 **目录 vs 其下文件** ⇒ 必须判冲突（**旧实现漏检** ⇒ 牙齿自证）
#        N2 **反向包含**（文件 vs 目录）⇒ 必须判冲突（方向对称）
#        N3 **同前缀不同名的兄弟文件** ⇒ 必须**不**判冲突（前缀不得误伤）
#        N4 **in-flight 顺延**：在飞项拥有目录 ⇒ 拥有其下文件的 ready 项
#           必须被 `pick_next` 跳过
#        N5 **同文件** ⇒ 必须判冲突（既有行为不得回归）
#        N6 **真实仓库**：`--check` 必须 rc=0
#
#      **【rev3】连带写面 `indirectOwns`（裁定 189 ④ / 191 ⑥）**：
#          队列项除 `owns`（**主写面**）外，可再声明 **`indirectOwns`（连带写面）**
#          ——「**本项的改动引发**的必然连带修改路径」。冲突判定按
#          **写面 = `owns` ∪ `indirectOwns`** 判（两面**同权占位**）⇒ ⇒
#          实证①（订正登记册 ⇒ 实际要改 11 份被引文档）与
#          实证②（搬迁写入面远超登记）才**判得出来**。
#          ⚠ **只加严、零放松**：`indirectOwns` 全空 ⇒ 新判定是旧判定的**特化**
#          （真实队列上**逐条相同** ⇒ 见 M9）。
#
#      **变异组 M（8 组，每组先证明变红、再撤销证明变绿）**：
#        M1 **正控**：经由引用关系**实际重叠** ⇒ 必须判冲突
#           （**退回「只比 `owns`」必须漏检** ⇒ 牙齿自证）
#        M2 **阴性对照**：写面**不**重叠（即使一方有连带写面声明）⇒ 必须**不**判冲突
#        M3 实证①（登记册 ⇒ 11 份被引文档）· M4 实证②（搬迁写入面远超登记）
#        M5 连带 × 连带 ⇒ 必须判冲突
#        M6 **in-flight 顺延**：连带写面**两个方向**都要顺延
#        M7 **派工单必须列出连带写面**（裁定 189 ④ 的纪律**机制化**）
#        M8 连带写面字段的**类型校验**
#        M9 **只加严**：新判定 ⊇ 旧判定（真实队列上**逐条相同** ⇒ 特化保真）
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（importlib/pathlib/sys/typing）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只在内存里构造（**绝不写仓库**）
#          ② 每条判据至少一条会红的反例 + 一条不该红的阴性对照
#          ③ 变红 ⇒ 撤销 ⇒ 变绿（证明「撤销后确实漏检」⇒ 规则有牙齿）
#          ④ 输出不含时间戳/绝对路径（逐次相同）
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（目录包含冲突检测的反例集：N1~N6）
#      2026-10-22  rev2  追加 M 组（连带写面 `indirectOwns` 的反例集：M1~M9）
#                    —— **既有 N1~N6 的 10 条断言一字未改**，只增不减
#------------------------------------------------------------------------------
from __future__ import annotations

import importlib.util
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
TOOL = ROOT / "tools" / "dispatch.py"


def load_dispatch():
    spec = importlib.util.spec_from_file_location("xf_dispatch", TOOL)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


D = load_dispatch()

asserts = 0
failed = 0


def check(cond: bool, msg: str) -> bool:
    global asserts, failed
    asserts += 1
    if not cond:
        failed += 1
        print(f"FAIL: {msg}")
    return bool(cond)


def item(iid: str, status: str, owns: list, **kw) -> dict:
    base = {
        "id": iid,
        "title": iid,
        "status": status,
        "priority": 5,
        "source": "selftest",
        "owns": owns,
        "readScope": ["x"],
        "acceptance": ["true"],
        "acceptCriteria": "selftest",
        "blockedBy": [],
    }
    base.update(kw)
    return base


def queue(*items) -> dict:
    return {"items": list(items)}


def has_overlap(problems: list) -> bool:
    return any("文件所有权重叠" in p for p in problems)


# ── N1：目录 vs 其下文件 ⇒ 必须判冲突（正控 · 牙齿自证） ────────────────
print("N1 目录 vs 其下文件 ⇒ 判冲突")
q = queue(
    item("A", "ready", ["include/XF/Solver/"]),
    item("B", "ready", ["include/XF/Solver/Fatigue.h"]),
)
probs = D.check_queue(q)
check(has_overlap(probs), f"N1 应报 owns 重叠，实得 {probs}")

# ⚠ 牙齿自证：**把规则退回「逐字符相同」** ⇒ 必须**漏检**（变绿）
#    ⇒ 证明这条规则确实在咬（而不是本来就有别的机制在拦）。
old = D.paths_conflict
try:
    D.paths_conflict = lambda a, b: a.rstrip("/") == b.rstrip("/")
    probs_old = D.check_queue(q)
    check(not has_overlap(probs_old),
          "N1 牙齿自证失败：退回逐字符相同后仍判冲突 ⇒ 规则没有牙齿")
finally:
    D.paths_conflict = old
probs = D.check_queue(q)
check(has_overlap(probs), "N1 撤销后必须恢复判红")

# ── N2：反向包含（文件 vs 目录）⇒ 必须判冲突（方向对称） ────────────────
print("N2 反向包含 ⇒ 判冲突")
q = queue(
    item("A", "ready", ["include/XF/Solver/Fatigue.h"]),
    item("B", "ready", ["include/XF/Solver/"]),
)
probs = D.check_queue(q)
check(has_overlap(probs), f"N2 应报 owns 重叠，实得 {probs}")

# ── N3：同前缀不同名的兄弟文件 ⇒ 必须**不**判冲突（阴性对照） ─────────────
print("N3 同前缀兄弟文件 ⇒ 不判冲突")
q = queue(
    item("A", "ready", ["include/XF/Solver/Fatigue.h"]),
    item("B", "ready", ["include/XF/Solver/FatigueCurve.h"]),
)
probs = D.check_queue(q)
check(not has_overlap(probs), f"N3 不应报重叠，实得 {probs}")

q = queue(
    item("A", "ready", ["docs/ABI/XF_0.2.0-abi.txt"]),
    item("B", "ready", ["docs/ABI/XF_0.2.0-abi-ptr.txt"]),
)
probs = D.check_queue(q)
check(not has_overlap(probs), f"N3b 不应报重叠，实得 {probs}")

# ── N4：in-flight 顺延（目录 ⇒ 其下文件的 ready 项必须被跳过） ───────────
print("N4 in-flight 目录 ⇒ ready 项顺延")
q = queue(
    item("F", "in-flight", ["include/XF/Solver/"]),
    item("G", "ready", ["include/XF/Solver/Fatigue.h"]),
    item("H", "ready", ["docs/DEFECTS/evidence/x.md"]),
)
picked = D.pick_next(q)
check(picked is not None and picked["id"] == "H",
      f"N4 应跳过 G、选中 H，实得 {picked and picked['id']}")

q2 = queue(
    item("F", "in-flight", ["include/XF/Solver/"]),
    item("G", "ready", ["include/XF/Solver/Fatigue.h"]),
)
check(D.pick_next(q2) is None, "N4b 唯一候选被目录占用时应无可派项")

# ── N5：同文件 ⇒ 必须判冲突（既有行为不得回归） ────────────────────────
print("N5 同文件 ⇒ 判冲突")
q = queue(
    item("A", "ready", ["tools/abi.py"]),
    item("B", "ready", ["tools/abi.py"]),
)
probs = D.check_queue(q)
check(has_overlap(probs), f"N5 应报 owns 重叠，实得 {probs}")

# ── N6：真实仓库 ⇒ --check 必须 rc=0 ───────────────────────────────────
print("N6 真实仓库 ⇒ 校验通过")
import json
real = json.loads((ROOT / "docs" / "BACKLOG" / "queue.json").read_text(encoding="utf-8"))
probs = D.check_queue(real)
check(not probs, f"N6 真实队列不应有 P1 违规，实得 {probs}")

# ═══════════════════════════════════════════════════════════════════════════
#  M 组：连带写面 `indirectOwns`（rev3 · 裁定 189 ④ / 191 ⑥）
#  语义：写面 = 主写面 `owns` ∪ 连带写面 `indirectOwns`（两面**同权占位**）
# ═══════════════════════════════════════════════════════════════════════════
INDIRECT_HEAD = "连带写面（`indirectOwns`）"

# ── M1 正控：经由引用关系**实际重叠** ⇒ 必须判冲突（牙齿自证） ────────────
print("M1 正控：引用关系 ⇒ 写面实际重叠 ⇒ 判冲突")
q = queue(
    item("X", "ready", ["docs/ledger.md"], indirectOwns=["docs/ref-y.md"]),
    item("Y", "ready", ["docs/ref-y.md"]),
)
probs = D.check_queue(q)
check(has_overlap(probs), f"M1 应报写面重叠，实得 {probs}")
check(any("docs/ref-y.md" in p for p in probs),
      f"M1 报出的重叠路径应含 docs/ref-y.md，实得 {probs}")
print(f"     正控 · 实得问题：{probs}")

# ⚠ 牙齿自证：**把写面退回「只比直接写面 `owns`」** ⇒ 必须**漏检**（变绿）
#    ⇒ 证明「连带写面参与判定」这条规则确实在咬（不是本来就有别的机制在拦）。
old_ws = D.write_surface
try:
    D.write_surface = lambda it: list(it.get("owns") or [])
    probs_old = D.check_queue(q)
    check(not has_overlap(probs_old),
          "M1 牙齿自证失败：退回只比 owns 后仍判冲突 ⇒ 连带写面规则没有牙齿")
finally:
    D.write_surface = old_ws
probs = D.check_queue(q)
check(has_overlap(probs), "M1 撤销后必须恢复判红")

# ── M2 阴性对照：写面**不**重叠 ⇒ 必须**不**判冲突（防「一律判冲突」） ─────
print("M2 阴性对照：写面不重叠 ⇒ 不判冲突")
q = queue(
    item("X", "ready", ["docs/ledger.md"], indirectOwns=["docs/ref-y.md"]),
    item("Y", "ready", ["docs/unrelated.md"]),
)
probs = D.check_queue(q)
check(not has_overlap(probs), f"M2 不应报重叠，实得 {probs}")
print(f"     阴性对照 · 实得问题：{probs}")

# 同前缀不同名的兄弟文件（**在连带写面这一侧**）⇒ 仍不得误伤
q = queue(
    item("X", "ready", ["docs/ledger.md"], indirectOwns=["docs/ref-y.md"]),
    item("Y", "ready", ["docs/ref-y-other.md"]),
)
probs = D.check_queue(q)
check(not has_overlap(probs), f"M2b 不应报重叠，实得 {probs}")

# ── M3 实证①（裁定 189 ④）：登记册项的连带写面 × 另一项的 owns ───────────
print("M3 实证①：订正登记册 ⇒ 连带改被引文档 ⇒ 与该文档的 owner 判冲突")
q = queue(
    item("DOC-LINE-REF-OOB", "ready",
         ["docs/DEFECTS/evidence/hdr_line_ref_audit.md"],
         indirectOwns=["docs/DEFECTS/evidence/callback_fault_outlet.md"]),
    item("SOLVER-FAULT-OUTLET", "ready",
         ["docs/DEFECTS/evidence/callback_fault_outlet.md"]),
)
probs = D.check_queue(q)
check(has_overlap(probs), f"M3 应报写面重叠，实得 {probs}")
print(f"     实证① · 实得问题：{probs}")

# ── M4 实证②（裁定 191 ⑥）：搬迁项的连带写面远超登记 ⇒ 撞上就得判红 ───────
print("M4 实证②：搬迁写入面远超登记 ⇒ 与连带写面的目录 owner 判冲突")
q = queue(
    item("SOLVER-HEADER-FANOUT", "ready", ["include/XF/Solver/", "src/Solver/"],
         indirectOwns=["tests/Unit/Solver/TestFatigue.cpp",
                       "docs/ABI/XF_0.2.0-abi.txt",
                       "include/XF/Runtime/"]),
    item("OTHER-RUNTIME", "ready", ["include/XF/Runtime/"]),
)
probs = D.check_queue(q)
check(has_overlap(probs), f"M4 应报写面重叠，实得 {probs}")
print(f"     实证② · 实得问题：{probs}")

# 阴性：别人的写面与连带写面只是**同前缀不同名** ⇒ 不得误伤
q = queue(
    item("SOLVER-HEADER-FANOUT", "ready", ["include/XF/Solver/"],
         indirectOwns=["tests/Unit/Solver/TestFatigue.cpp"]),
    item("OTHER-TEST", "ready", ["tests/Unit/Solver/TestFatigueOther.cpp"]),
)
probs = D.check_queue(q)
check(not has_overlap(probs), f"M4b 不应报重叠，实得 {probs}")

# ── M5 连带 × 连带 ⇒ 必须判冲突（两面同权占位的直接后果） ─────────────────
print("M5 连带 × 连带 ⇒ 判冲突")
q = queue(
    item("X", "ready", ["docs/a.md"], indirectOwns=["docs/shared.md"]),
    item("Y", "ready", ["docs/b.md"], indirectOwns=["docs/shared.md"]),
)
probs = D.check_queue(q)
check(has_overlap(probs), f"M5 应报写面重叠，实得 {probs}")

# ── M6 in-flight 顺延：连带写面**两个方向**都要顺延 ───────────────────────
print("M6 in-flight × 连带写面 ⇒ 顺延")
q = queue(
    item("F", "in-flight", ["docs/ledger.md"]),
    item("G", "ready", ["docs/other.md"], indirectOwns=["docs/ledger.md"]),
    item("H", "ready", ["docs/free.md"]),
)
picked = D.pick_next(q)
check(picked is not None and picked["id"] == "H",
      f"M6 应跳过 G、选中 H，实得 {picked and picked['id']}")

q = queue(
    item("F", "in-flight", ["docs/a.md"], indirectOwns=["docs/b.md"]),
    item("G", "ready", ["docs/b.md"]),
    item("H", "ready", ["docs/free.md"]),
)
picked = D.pick_next(q)
check(picked is not None and picked["id"] == "H",
      f"M6b 应跳过 G、选中 H，实得 {picked and picked['id']}")

# ── M7 派工单必须列出连带写面（裁定 189 ④ 的纪律**机制化**） ─────────────
print("M7 派工单必须列出连带写面")
brief = D.render_brief(item("X", "ready", ["docs/ledger.md"],
                             indirectOwns=["docs/ref-y.md"]))
check("docs/ref-y.md" in brief, "M7 派工单必须列出连带写面的路径")
check(INDIRECT_HEAD in brief, "M7 派工单必须有连带写面小节")
brief_plain = D.render_brief(item("Z", "ready", ["docs/only.md"]))
check(INDIRECT_HEAD not in brief_plain,
      "M7b 无连带写面的项不得出现连带写面小节（阴性对照）")

# ── M8 连带写面字段的**类型校验**（字符串会被当成字符列表 ⇒ 垃圾路径） ─────
print("M8 连带写面字段的类型校验")
q = queue(item("X", "ready", ["docs/ledger.md"], indirectOwns="docs/ref-y.md"))
probs = D.check_queue(q)
check(any("indirectOwns" in p for p in probs),
      f"M8 字符串形态必须判红，实得 {probs}")
q = queue(item("X", "ready", ["docs/ledger.md"], indirectOwns=[]))
probs = D.check_queue(q)
check(not any("indirectOwns" in p for p in probs),
      f"M8b 空数组合法（阴性对照），实得 {probs}")

# ── M9 只加严：新判定 ⊇ 旧判定（真实队列上**逐条相同** ⇒ 特化保真） ───────
print("M9 只加严：新判定 ⊇ 旧判定")


def old_write_hits(a: dict, b: dict) -> list[str]:
    """旧判定（rev2）：**只比 `owns`**，目录包含语义（rev3 之前的实现）。"""
    return [pa for pa in (a.get("owns") or [])
            if any(D.paths_conflict(pa, pb) for pb in (b.get("owns") or []))]


# ⚠ 用**全量 232 项两两**（不限 ready）比「旧命中集合 ⊆ 新命中集合」：
#   这是**永远成立**的不变式（新判定只加严）⇒ ⇒ 负责人日后给任何项加
#   `indirectOwns` 都不会把本断言打红 ⇒ ⇒ 本条不制造假红。
all_old, all_new = set(), set()
for _i in range(len(real["items"])):
    for _j in range(_i + 1, len(real["items"])):
        _a, _b = real["items"][_i], real["items"][_j]
        for _p in old_write_hits(_a, _b):
            all_old.add((_a["id"], _b["id"], _p))
        for _c in D.write_conflicts(_a, _b):
            all_new.add((_a["id"], _b["id"], _c["path"]))
check(all_old <= all_new,
      f"M9 真实队列全量两两：新判定必须覆盖旧判定的全部命中（只加严），"
      f"实得 旧={len(all_old)} 新={len(all_new)} 差集={sorted(all_old - all_new)[:5]}")

# 特化保真：**无 `indirectOwns` 声明时**，新判定与旧判定**逐条相同**
_qa = item("A", "ready", ["include/XF/Solver/"])
_qb = item("B", "ready", ["include/XF/Solver/Fatigue.h"])
check(old_write_hits(_qa, _qb) == [c["path"] for c in D.write_conflicts(_qa, _qb)],
      "M9b 无声明 ⇒ 新旧判定必须逐条相同（特化保真）")

# 合成用例：旧判定漏检的 ⇒ 新判定必须补上（这正是本单要补的能力）
_qa = item("X", "ready", ["docs/ledger.md"], indirectOwns=["docs/ref-y.md"])
_qb = item("Y", "ready", ["docs/ref-y.md"])
check(old_write_hits(_qa, _qb) == [] and D.write_conflicts(_qa, _qb) != [],
      "M9c 旧判定漏检 ⇒ 新判定必须补上")

# ── 汇总 ──────────────────────────────────────────────────────────────
print(f"TestDispatch: asserts={asserts} failed={failed}")
sys.exit(0 if failed == 0 else 1)
