#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/dispatch.py
#  模块:   tools / dispatch（常驻开发派工器）
#  职责:   从队列选下一项、校验硬约束、生成带读范围限制的派工 brief
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **常驻开发 = 队列 + 校验器 + 派工器**，不是一个永不结束的 agent。
#
#      理由来自三次实测失败（见 `docs/DEFECTS/README.md`）：
#        ① 子智能体**死在阅读阶段** —— brief 让它读 800~1650 行文件，
#           预算在动手前就烧光了；
#        ② 没有**持久工作记忆** —— 做过的白做，做了一半的看不出来；
#        ③ brief 的纪律靠**人的记性**维持 —— 下一次派工就忘了上次的教训。
#
#      ⇒ 本工具把纪律**机制化**：
#        · 队列是持久的工作记忆（`docs/BACKLOG/queue.json`）；
#        · `--check` 把可静态查的硬约束变成门禁（下方 CHECKS）；
#        · 生成的 brief **强制带上 readScope**，使"不许通读大文件"
#          不再依赖写 brief 的人记得。
#
#      **本工具不判定工作对错**——那由验收命令与评审负责。
#      它只保证「派出去的活是窄的、可验收的、不与别人撞文件的」。
#===============================================================================
from __future__ import annotations

import argparse
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
QUEUE = ROOT / "docs" / "BACKLOG" / "queue.json"

VALID_STATUS = ("ready", "in-flight", "blocked", "done")
PRIORITY_ORDER = {"ready": 0, "in-flight": 1, "blocked": 2, "done": 3}


# ── 硬约束校验（这些是"常驻"能保持有用的前提） ────────────────────────────
def check_queue(data: dict) -> list[str]:
    problems: list[str] = []
    items = data.get("items", [])
    ids = [it.get("id") for it in items]
    if len(ids) != len(set(ids)):
        problems.append("存在重复的 id")

    ready_owners: dict[str, list[str]] = {}
    for it in items:
        iid = it.get("id", "<无 id>")
        st = it.get("status")
        if st not in VALID_STATUS:
            problems.append(f"{iid}: 非法 status {st!r}（允许 {VALID_STATUS}）")
        if not it.get("source"):
            problems.append(f"{iid}: 缺 source（必须链接到来源文档/缺陷单）")
        if not it.get("acceptance"):
            problems.append(f"{iid}: 缺 acceptance（没有可执行验收命令的活不许进队列）")
        if not it.get("owns"):
            problems.append(f"{iid}: 缺 owns（没有文件所有权的活会导致并行踩踏）")
        if st == "ready":
            if not it.get("readScope"):
                problems.append(
                    f"{iid}: ready 项缺 readScope —— 这正是『子智能体死在阅读阶段』"
                    f"的治法；无读范围限制的项不允许被派工")
            if not it.get("acceptCriteria"):
                problems.append(f"{iid}: 缺 acceptCriteria（可读的通过判据）")
            for p in it.get("owns", []):
                ready_owners.setdefault(p, []).append(iid)

    # ready 项之间**文件所有权不得重叠**（可并行 ⇒ 必须不撞文件）
    for path, owners in sorted(ready_owners.items()):
        if len(owners) > 1:
            problems.append(
                f"ready 项在 {path} 上文件所有权重叠：{owners} —— "
                f"并行会互相覆盖；请串行化（把其中一项标 blocked 并加 blockedBy）")

    # blocked 项必须说明被谁阻塞
    for it in items:
        if it.get("status") == "blocked" and not it.get("blockedBy"):
            problems.append(f"{it.get('id')}: blocked 但未说明 blockedBy")

    return problems


def pick_next(data: dict) -> dict | None:
    """选下一项可派工的活：
    ① status == ready
    ② 未被 blockedBy 里的项阻塞（即那些项都 done）
    ③ 与当前 in-flight 项**文件所有权不重叠**
    ④ 按 priority 升序
    """
    items = data.get("items", [])
    done = {it["id"] for it in items if it.get("status") == "done"}
    inflight_paths: set[str] = set()
    for it in items:
        if it.get("status") == "in-flight":
            inflight_paths.update(it.get("owns", []))

    candidates = []
    for it in items:
        if it.get("status") != "ready":
            continue
        blocked_by = set(it.get("blockedBy", []))
        if blocked_by and not blocked_by.issubset(done):
            continue
        if inflight_paths & set(it.get("owns", [])):
            continue        # 与在飞项撞文件 ⇒ 顺延
        candidates.append(it)
    if not candidates:
        return None
    candidates.sort(key=lambda it: (it.get("priority", 99), it.get("id", "")))
    return candidates[0]


def render_brief(item: dict) -> str:
    """生成派工 brief。**读范围限制是 brief 的一部分，不是附带说明。**"""
    lines = []
    lines.append(f"# 派工单：{item['id']} — {item['title']}")
    lines.append("")
    lines.append(f"**来源**：{item['source']}")
    lines.append(f"**优先级**：{item.get('priority', '?')}")
    lines.append("")
    lines.append("## ⚠ 读范围限制（硬约束，不是建议）")
    lines.append("")
    lines.append("**你只允许读下列范围。其余一律不读。**")
    lines.append("")
    for r in item.get("readScope", []):
        lines.append(f"- `{r}`")
    lines.append("")
    lines.append("**禁止**通读 `txt/XF/` 下任何文档、禁止读 README、"
                 "禁止读未列出的源文件全文。")
    lines.append("若确需扩大范围：**先在交付报告里写明「我需要第 X–Y 行」，不要自行扩大。**")
    lines.append("")
    lines.append("> 理由（实测三次失败）：前几轮同岗位的子智能体**全部死在阅读阶段**——")
    lines.append("> brief 让它读 800~1650 行文件，预算在动手前就烧光了。")
    lines.append("> 读范围限制是机制，不是客套。")
    lines.append("")
    lines.append("## 文件所有权（只碰这些）")
    lines.append("")
    for p in item.get("owns", []):
        lines.append(f"- `{p}`")
    lines.append("")
    lines.append("## 验收（必须实际执行并贴出输出）")
    lines.append("")
    for c in item.get("acceptance", []):
        lines.append(f"- `{c}`")
    lines.append("")
    lines.append("**通过判据**：" + item.get("acceptCriteria", "（见来源文档）"))
    if item.get("notes"):
        lines.append("")
        lines.append("## 已知线索（供参考，不必盲从）")
        lines.append("")
        lines.append(item["notes"])
    lines.append("")
    lines.append("## 通用纪律")
    lines.append("")
    lines.append("- 禁异常、禁 RTTI、禁裸 new/delete（一律 `XfMem`/`XfArena`）、禁静态可变全局状态")
    lines.append("- **禁浮点原子累加**；归约按域号升序串行（`23 篇` 关卡 3）")
    lines.append("- 确定性：同一输入逐位相同；排序单线程、无哈希序依赖")
    lines.append("- 编译零告警（`-Wall -Wextra -Werror -Wconversion -Wold-style-cast "
                 "-Wcast-qual -Wdouble-promotion`）")
    lines.append("")
    lines.append("## 交付报告")
    lines.append("")
    lines.append("1. 根因（精确到行/索引/期望值 vs 实际值）")
    lines.append("2. 修法")
    lines.append("3. 验收命令的**实际输出**")
    lines.append("4. 对测试做的任何改动（逐条说明理由）")
    lines.append("5. **诚实报告**：没做到的说没做到。")
    lines.append("   **放宽判据让它变绿是本任务最严重的失败。**")
    return "\n".join(lines)


def cmd_check(data: dict) -> int:
    problems = check_queue(data)
    items = data.get("items", [])
    by_status: dict[str, int] = {}
    for it in items:
        by_status[it.get("status", "?")] = by_status.get(it.get("status", "?"), 0) + 1
    print(f"dispatch: 队列 {len(items)} 项  " +
          "  ".join(f"{k}={v}" for k, v in sorted(by_status.items())))
    if problems:
        for p in problems:
            print(f"  [P1] {p}")
        print(f"dispatch: 队列校验失败（{len(problems)} 处）")
        return 1
    print("dispatch: 队列校验通过")
    return 0


def cmd_next(data: dict, claim: bool) -> int:
    item = pick_next(data)
    if item is None:
        print("dispatch: 当前无可派工的项"
              "（ready 项全被阻塞，或与 in-flight 项文件所有权冲突）")
        return 0
    if claim:
        data["items"] = [it for it in data["items"] if it.get("id") != item["id"]]
        item = dict(item)
        item["status"] = "in-flight"
        item["owner"] = item.get("owner") or "agent"
        data["items"].append(item)
        QUEUE.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n",
                         encoding="utf-8")
        print(f"dispatch: 已认领 {item['id']}（状态 → in-flight）\n")
    print(render_brief(item))
    return 0


def cmd_status(data: dict) -> int:
    items = data.get("items", [])
    items_sorted = sorted(items, key=lambda it: (it.get("priority", 99), it.get("id", "")))
    print(f"{'ID':<10}{'P':<3}{'状态':<11}标题")
    print("-" * 78)
    for it in items_sorted:
        print(f"{it.get('id',''):<10}{it.get('priority',''):<3}"
              f"{it.get('status',''):<11}{it.get('title','')}")
    done = {it["id"] for it in items if it.get("status") == "done"}
    nxt = pick_next(data)
    print("-" * 78)
    print(f"已完成 {len(done)}/{len(items)}"
          f"   下一项：{nxt['id'] if nxt else '（无）'}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF 常驻开发派工器")
    ap.add_argument("--check", action="store_true", help="校验队列硬约束")
    ap.add_argument("--next", action="store_true", help="取下一项并生成派工 brief")
    ap.add_argument("--claim", action="store_true",
                    help="取下一项并标记为 in-flight（写回队列）")
    ap.add_argument("--status", action="store_true", help="列出队列状态")
    args = ap.parse_args()

    if not QUEUE.is_file():
        print(f"dispatch: 队列文件不存在：{QUEUE}", file=sys.stderr)
        return 2
    data = json.loads(QUEUE.read_text(encoding="utf-8"))

    if args.check:
        return cmd_check(data)
    if args.next:
        return cmd_next(data, claim=False)
    if args.claim:
        return cmd_next(data, claim=True)
    if args.status:
        return cmd_status(data)
    ap.print_help()
    return 0


if __name__ == "__main__":
    sys.exit(main())
