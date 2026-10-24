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
#
#      **【rev2】文件所有权冲突按「目录包含关系」判（裁定 180）**：
#          旧实现只比**逐字符相同** ⇒ 「拥有目录 `include/XF/Solver/`」与
#          「拥有其下文件 `include/XF/Solver/Fatigue.h`」被判为**不冲突**
#          ⇒ ⇒ 两个组员会被**同时**派到同一目录树 ⇒ ⇒ **并行踩踏**。
#          ⇒ 现按 `paths_conflict()` 判：**任一方是另一方的目录前缀即冲突**。
#          ⇒ **只加严、零放松**：原先判冲突的仍判冲突；原先判不冲突的只在
#          「确为目录包含关系」时才新增为冲突；**同前缀不同名的兄弟文件不误伤**。
#          ⇒ 自测见 `tests/Unit/Gate/TestDispatch.py`（含「退回逐字符相同 ⇒
#          必须漏检」的**牙齿自证**）。
#
#      **【rev2】队列的串行化原则（裁定 180）**：
#          · **重基线互斥** —— 任何动**公共头**的批次都要重基线
#            `docs/ABI/XF_0.2.0-abi.txt` ⇒ ⇒ 彼此**互斥** ⇒ 用 `blockedBy` 串行。
#          · **公共面变更一次到位** —— 同一族的多批公共面变更**全部先做完**，
#            再做**目录搬迁** ⇒ 头路径**只搬一次** ⇒ ABI 基线（**按头分组**）
#            **只重基线一次**（搬两次 = 白搬一次）。
#
#      **【rev3】「间接写面」（连带写面 `indirectOwns`）—— 裁定 189 ④ / 191 ⑥**：
#          `owns` 表达不了「改 A 而 A 被 B 引用 ⇒ 实际写面含 B 集合」——两实证：
#            ① **裁定 189 ④**：订正登记册里的失效行号 ⇒ 登记册在 `owns` 里，
#               **真正要改的是 11 份被引文档** ⇒ ⇒ 那 11 份**各自已被另外 11 个
#               队列项 owns** ⇒ ⇒ 补进 `owns` ⇒ 静态冲突检查**判红** ⇒ ⇒
#               组员只能「不订正」（读者仍扑空 ⇒ 活白干）或「越权」（无授权面）；
#            ② **裁定 191 ⑥**：目录搬迁项的**实际**写入面远超 `owns`
#               （`tests/**` · 4 份 ABI 基线 · `family_name_list.md` ·
#               `include/XF/{Runtime,IO,Post}/**`）⇒ ⇒ 派工器**判不出真实撞文件**
#               ⇒ ⇒ 两个组员可能**真的同时写同一个文件**。
#          ⇒ 现给队列项加**第二个写面字段 `indirectOwns`**（连带写面）：
#               **路径字符串数组**，与 `owns` 同形，紧随 `owns` 之后；
#               语义 = 「**本项的改动引发**的必然连带修改路径」。
#          ⇒ **冲突判定：两面同权占位**（写面 = `owns` ∪ `indirectOwns`，
#               判定仍按 `paths_conflict()` 的**目录包含**语义）：
#               · 理由：派工器守的不变式是「同一时刻没有两个组员写同一批字节」
#                 ⇒ ⇒ 连带写面里的路径**就是要被改的字节** ⇒ 若只让 `owns` 占位
#                 ⇒ ⇒ 工具对 ②（真实撞文件）**完全失明** ⇒ ⇒ 缺陷被原样保留；
#               · 与 `owns` 的差别**不在「是否占位」**，而在**授权含义**：
#                 `owns` = 主写面（可自由写）· `indirectOwns` = 连带写面
#                 （**必须显式声明**，不声明就是越权）；
#               · **只加严、零放松**：旧判定（只比 `owns`）是新判定的**特化**
#                 （`indirectOwns` 全空 ⇒ 写面 == `owns` ⇒ 判定**逐字相同**）。
#          ⇒ **派工单必须列出连带写面**（裁定 189 ④ 的纪律**机制化**）：
#               与 `readScope` 同理 —— 不靠写派工单的人记得。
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

# ⚠ **外部阻塞源**（rev5 · 裁定 211 ⑥）：`blockedBy` 里可以指向**队列之外**的
#   阻塞源（如**业主的「暂停推送」指令**）⇒ 它**不是**悬空引用（那是合法的
#   阻塞语义）⇒ 故在「悬空阻塞引用」检查里**豁免**；但它**永远不是 done**
#   ⇒ 故也不会被「陈旧阻塞」检查误判 ⇒ ⇒ **两种语义分开，互不吞掉**
#   （否则「合法地等业主」会被误报成「阻塞引用写错了」）。
EXTERNAL_BLOCKERS = ("USER-INSTRUCTION",)


def paths_conflict(a: str, b: str) -> bool:
    """两个**所有权路径**是否冲突。

    ⚠ **为什么不能只比字符串相等**（裁定 180 的实测缺口）：
      旧实现用 `set` 求交 ⇒ 只有**逐字符相同**才算冲突 ⇒ 于是
      「拥有目录 `include/XF/Solver/`」与「拥有其下文件
      `include/XF/Solver/Fatigue.h`」**被判为不冲突** ⇒ ⇒ 两个组员
      可被同时派到**同一个目录树**上 ⇒ ⇒ **并行踩踏**。

      ⇒ 现在按**路径包含**判：任一方是另一方的**目录前缀**即冲突。

    ⚠ **不能误伤**：同名不同后缀的文件（`a-abi.txt` vs `a-abi-ptr.txt`）
      **不是**前缀关系 ⇒ 不冲突（`'x/y'.startswith('x/y' + '/')` 为假）。

    ⚠ 本函数**只加严、零放松**：原先判冲突的仍判冲突；原先判不冲突的
      只在「确为目录包含关系」时才新增为冲突。
    """
    a = a.rstrip("/")
    b = b.rstrip("/")
    if not a or not b:
        return False
    if a == b:
        return True
    return a.startswith(b + "/") or b.startswith(a + "/")


# ── 写面：直接写面 + 连带写面（rev3 · 裁定 189 ④ / 191 ⑥） ─────────────────
DIRECT_OWN_KEY = "owns"
INDIRECT_OWN_KEY = "indirectOwns"


def _paths(value) -> list[str]:
    """取出一个路径数组（容错：非数组 / 非字符串 / 空串元素一律忽略）。"""
    if not isinstance(value, list):
        return []
    return [p for p in value if isinstance(p, str) and p.strip()]


def write_surface(item: dict) -> list[str]:
    """队列项的**完整写面** = 直接写面（`owns`）∪ 连带写面（`indirectOwns`）。

    ⚠ **两面同权占位**（rev3 的核心取舍）：
      派工器守的不变式是「**同一时刻没有两个组员写同一批字节**」
      ⇒ ⇒ 连带写面里的路径**就是要被改的字节** ⇒ ⇒ 必须与直接写面一起参与
      冲突判定 ⇒ ⇒ 否则对「两个组员真的同时写同一个文件」（裁定 191 ⑥）
      **完全失明** ⇒ ⇒ 那个缺陷被原样保留。

    ⚠ **与 `owns` 的差别不在「是否占位」，而在「授权含义」**：
      `owns` = **主写面**（可自由写）· `indirectOwns` = **连带写面**
      （本项改动**引发**的必然连带修改 ⇒ ⇒ **必须显式声明**，不声明就是越权）。

    ⚠ **只加严、零放松**：`indirectOwns` 全空 ⇒ 本函数 == `owns`（逐项同序）
      ⇒ ⇒ 旧判定（只比 `owns`）是本判定的**特化**。
    """
    out: list[str] = []
    for p in (_paths(item.get(DIRECT_OWN_KEY)) + _paths(item.get(INDIRECT_OWN_KEY))):
        if p not in out:
            out.append(p)
    return out


def _side_of(item: dict, path: str) -> str:
    """路径在该项里属于哪一面（**直接面优先**：同一路径两边都写时按直接面记）。"""
    if path in _paths(item.get(DIRECT_OWN_KEY)):
        return DIRECT_OWN_KEY
    return INDIRECT_OWN_KEY


def write_conflicts(a: dict, b: dict) -> list[dict]:
    """两项之间的**写面重叠** —— 直接面 × 直接面 / 直接 × 连带 /
    连带 × 直接 / 连带 × 连带 **四种组合一律参与**。

    返回 `[{"path": …, "sides": "owns×indirectOwns"}, …]`（按 a 侧路径顺序）。

    ⚠ **报告哪一条路径**：沿用旧实现口径 —— 报 **a 侧**的路径
      （旧实现报 `a.owns` 里命中重叠的那条）⇒ ⇒ 旧消息文本逐字不变。

    ⚠ **判定只依赖 `write_surface()`**（标注只影响消息文本）⇒ ⇒
      「把写面退回只比 `owns`」这一变异**必定**让连带写面类冲突消失
      ⇒ ⇒ 门禁自测可用它做**牙齿自证**。
    """
    a_surface = write_surface(a)
    b_surface = write_surface(b)
    out: list[dict] = []
    for pa in a_surface:
        sides: list[str] = []
        for pb in b_surface:
            if paths_conflict(pa, pb):
                lab = f"{_side_of(a, pa)}×{_side_of(b, pb)}"
                if lab not in sides:
                    sides.append(lab)
        if sides:
            out.append({"path": pa, "sides": "+".join(sides)})
    return out


# ── 硬约束校验（这些是"常驻"能保持有用的前提） ────────────────────────────
def check_queue(data: dict) -> list[str]:
    problems: list[str] = []
    items = data.get("items", [])
    ids = [it.get("id") for it in items]
    if len(ids) != len(set(ids)):
        problems.append("存在重复的 id")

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
        # 连带写面字段的**类型校验**（rev3）：必须是**非空路径字符串的数组**
        # ⚠ 不校验 ⇒ 字符串会被当成**字符列表** ⇒ 生成一堆垃圾路径 ⇒ 误判冲突。
        ind = it.get(INDIRECT_OWN_KEY)
        if ind is not None:
            if not isinstance(ind, list):
                problems.append(
                    f"{iid}: {INDIRECT_OWN_KEY} 非法（必须是路径字符串数组；"
                    f"实测得到 {type(ind).__name__}）")
            else:
                bad = [p for p in ind if not (isinstance(p, str) and p.strip())]
                if bad:
                    problems.append(
                        f"{iid}: {INDIRECT_OWN_KEY} 含非法元素 {bad!r}"
                        f"（必须是非空路径字符串）")
        if st == "ready":
            if not it.get("readScope"):
                problems.append(
                    f"{iid}: ready 项缺 readScope —— 这正是『子智能体死在阅读阶段』"
                    f"的治法；无读范围限制的项不允许被派工")
            if not it.get("acceptCriteria"):
                problems.append(f"{iid}: 缺 acceptCriteria（可读的通过判据）")

    # ready 项之间**写面不得重叠**（可并行 ⇒ 必须不撞文件）
    # ⚠ **按目录包含关系判**（不只逐字符相同）—— 见 `paths_conflict` 的说明。
    # ⚠ **写面 = 直接写面 `owns` ∪ 连带写面 `indirectOwns`**（rev3）：
    #    连带写面**同样占位**（那里的路径也是要被改的字节 ⇒ 不占位 = 对
    #    「两个组员真的同时写同一个文件」失明）；**只加严、零放松**
    #    （`indirectOwns` 全空 ⇒ 判定与旧实现逐字相同）。
    ready_items = [it for it in items if it.get("status") == "ready"]
    for i in range(len(ready_items)):
        for j in range(i + 1, len(ready_items)):
            a, b = ready_items[i], ready_items[j]
            # ⚠ **串行对不构成冲突**（rev5 · 裁定 211 ⑥）：若一项的 `blockedBy`
            #   指着另一项 ⇒ 二者**不可能同时在飞**（`pick_next` 只取 `blockedBy`
            #   已全 done 的 ready 项）⇒ 写面重叠**不是**并发踩踏 ⇒ 不报。
            #   ⚠ **为什么必须放行这一对**：否则「排队」机制在门禁上根本用不了
            #   ⇒ 逼着人把排队项改成 `blocked` ⇒ 而 `blocked` 又**结构性不可达**
            #   （`pick_next` 只取 ready）⇒ **死锁**。⇒ 两种「不并发」的表达
            #   （`ready`+`blockedBy` = 排队 · `blocked` = 等裁定）**各有其位**。
            if (b.get("id") in (a.get("blockedBy") or [])
                    or a.get("id") in (b.get("blockedBy") or [])):
                continue
            conflicts = write_conflicts(a, b)
            if conflicts:
                hits = [c["path"] for c in conflicts]
                detail = " · ".join(f"{c['path']}（{c['sides']}）" for c in conflicts)
                problems.append(
                    f"ready 项在 {hits} 上文件所有权重叠：{a.get('id')} × {b.get('id')} —— "
                    f"{detail}；并行会互相覆盖；请串行化（把其中一项标 blocked 并加 blockedBy）")

    # blocked 项必须说明被谁阻塞
    for it in items:
        if it.get("status") == "blocked" and not it.get("blockedBy"):
            problems.append(f"{it.get('id')}: blocked 但未说明 blockedBy")

    # ⚠ **陈旧阻塞判红**（rev5 · 裁定 211 ⑥）：`pick_next()` **只取 status == "ready"**
    #   ⇒ 一项一旦标 `blocked`，就**永远**进不了候选 ⇒ 若它的 `blockedBy` 已全部
    #   `done`，它就是**结构性不可达**的活 ⇒ 队列会**静默**把它搁死（派工器既
    #   不报、也不派）⇒ ⇒ 本检查让这类搁死**当场可见**。
    #   ⚠ **这不是把判据放松**：新增的是**只增不减**的检查（原本陈旧阻塞
    #   **无人报**，现在**必报**）⇒ 判据只变严。
    #   ⚠ **外部阻塞源**（`EXTERNAL_BLOCKERS`）：`blockedBy` 里可以指**队列外**的
    #   阻塞源（如业主的「暂停推送」指令）⇒ 它**不是**悬空引用（那是合法的），
    #   但它**永远不是 done** ⇒ 故不会被下面的陈旧检查误判 ⇒ 两种语义分开。
    done_ids = {it.get("id") for it in items if it.get("status") == "done"}
    id_set = set(ids)
    for it in items:
        if it.get("status") != "blocked":
            continue
        blockers = it.get("blockedBy") or []
        unknown = [b for b in blockers if b not in id_set and b not in EXTERNAL_BLOCKERS]
        if unknown:
            problems.append(
                f"{it.get('id')}: blockedBy 指向**不存在**的项 {unknown}"
                "（悬空阻塞引用 ⇒ 该阻塞永远解不开 ⇒ 本项静默搁死）")
        if blockers and all(b in done_ids for b in blockers):
            problems.append(
                f"{it.get('id')}: **陈旧阻塞** —— blockedBy {blockers} 已全部 done，"
                "但本项仍是 blocked ⇒ `pick_next()` 只取 ready ⇒ 本项**结构性不可达**"
                "（活会被静默搁死）⇒ 请改判为 ready / in-flight / done，或改其 blockedBy")

    return problems


def pick_next(data: dict) -> dict | None:
    """选下一项可派工的活：
    ① status == ready
    ② 未被 blockedBy 里的项阻塞（即那些项都 done）
    ③ 与当前 in-flight 项**写面不重叠**（直接写面 + **连带写面** · rev3）
    ④ 按 priority 升序
    """
    items = data.get("items", [])
    done = {it["id"] for it in items if it.get("status") == "done"}
    inflight_surface: list = []
    for it in items:
        if it.get("status") == "in-flight":
            inflight_surface.extend(write_surface(it))

    candidates = []
    for it in items:
        if it.get("status") != "ready":
            continue
        # ⚠ **null 防护**（rev6 · 负责人修）：队列里存在 `"blockedBy": null` 的项
        #   ⇒ `.get(k, default)` 的 default **只对「键缺失」生效**，键存在但值为
        #   `null` 时返回 `None` ⇒ ⇒ `set(None)` ⇒ TypeError ⇒ ⇒ **`--status` 与
        #   `--next` 双双崩溃** ⇒ ⇒ **常驻开发机制的核心派工器直接不可用**。
        #   ⇒ 与本文件其余 5 处（`:246` `:247` `:259` `:276` `:277`）的
        #   `or []` 写法对齐 —— 本行是**唯一**漏防护的一处。
        blocked_by = set(it.get("blockedBy") or [])
        if blocked_by and not blocked_by.issubset(done):
            continue
        # ⚠ 与在飞项撞文件（含**目录包含**与**连带写面**）⇒ 顺延
        if any(paths_conflict(p, q)
               for p in write_surface(it) for q in inflight_surface):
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
    # ⚠ **连带写面必须进派工单**（裁定 189 ④ 的纪律**机制化**）：
    #   组员若不知道哪些路径是「被本项改动引发的连带修改」⇒ ⇒ 要么不订正
    #   （读者仍扑空 ⇒ 活白干）⇒ 要么越权（无授权面 ⇒ 验收无据）。
    _ind = item.get("indirectOwns")
    indirect = _ind if isinstance(_ind, list) else []
    if indirect:
        lines.append("**主写面（`owns`）**：")
        lines.append("")
        for p in item.get("owns", []):
            lines.append(f"- `{p}`")
        lines.append("")
        lines.append("**连带写面（`indirectOwns`）—— 本项改动**引发**的必然连带修改**：")
        lines.append("")
        for p in indirect:
            lines.append(f"- `{p}`")
        lines.append("")
        lines.append("⚠ **连带写面同样参与冲突判定** ⇒ ⇒ 别与别的项同时改这些文件。")
        lines.append("⚠ **连带写面必须列全**（裁定 189 ④）：没列 = 越权 ⇒ ⇒ "
                     "组员要么不订正（读者仍扑空 ⇒ 活白干），"
                     "要么越权（无授权面 ⇒ 验收无据）。")
        lines.append("")
    else:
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
    lines.append("- **只碰派工单「文件所有权」节列出的路径**（主写面 + 连带写面）；"
                 "实际要改的不在其中 ⇒ **先写进交付报告**，不要自行扩大（越权）")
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
    ind_n = sum(1 for it in items if it.get(INDIRECT_OWN_KEY))
    if ind_n:
        print(f"dispatch: 其中 {ind_n} 项声明了连带写面（{INDIRECT_OWN_KEY}）")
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
