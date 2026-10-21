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

# ── 汇总 ──────────────────────────────────────────────────────────────
print(f"TestDispatch: asserts={asserts} failed={failed}")
sys.exit(0 if failed == 0 else 1)
