#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/xref_anchor.py
#  模块:   tools / gate（跨文档引用锚点 · **分批收口**档）
#  职责:   普查全仓跨文档引用的**书写形态**与**可解引用性**，按既有口径分类
#          （悬空 / 越界 / 内容漂移 / 时点不可复现 / 同名多候选 / 工作区引用 /
#            无文件 / 历史归档）；判红**必须显式登记**且**分批上线**
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个工具**：仓内跨文档引用的**行号**形态实测 6290 处
#      （口径 = 出现次数 · 时点 = commit 910a9a3 · 范围 = 该 commit 的跟踪
#      文件集 · 扫描面 389 个文件），其中 98.3 % 无时点标记 ⇒ 读者无法判断
#      「这个行号是哪个版本的事实」。普查证据与形态清单见
#      `docs/DEFECTS/evidence/xref_anchor_policy.md`（W22 普查件）。
#
#      **本档是「分批收口」档**（**本单最重要约束**）：
#      W22 实测**硬判据 2473 处**（悬空 118 / 越界 34 / 内容漂移 2283 /
#      时点不可复现 38）⇒ 一次上线就会立刻红一片 ⇒ ⇒ **必须先只登记、
#      逐批收口** ⇒ ⇒ **判红集合必须显式可配置且默认为空**，
#      **不许写死「全部判红」**。
#      ⇒ 判红路径**只有三条**，都必须是**显式**动作：
#         ① 把类别登记进 `REGISTERED_RED_CATEGORIES`（**整类**判红 · 源码内
#            · 可审计）；⚠ **本档仍为空** ⇒ 第一批「只登记不判红」承诺保留。
#         ② 把类别登记进 `CATEGORY_DECLARATIONS` 且 `hard=True`
#            （**分批收口** · **按该行声明的范围**判红 · 可审计）；
#         ③ 命令行 `--red-cat <类别>`（**整类** · 一次性 · 可审计）。
#      ⇒ **未登记的类别保持旧行为**（只登记、不判红）⇒ **零放松**。
#      ⇒ 默认档（无 `--strict`、无 `--red-cat`）⇒ **rc=0**（除 X005 失明）。
#
#      **第二批（裁定 211 ⑦ · 本档新增）**：
#      **每个类别自己声明判据**（`CATEGORY_DECLARATIONS`）⇒ 工具**只读声明、
#      不猜** ⇒ 审计时看这张表即可知道「哪一类、按什么范围、凭什么上线」。
#      **已上线批次 `XAR-B01`**（实测基线 = commit `658466c`）：
#        X001 悬空目标 · X002 行号越界 · X006 时点不可复现（**各 1~2 行**）
#        范围 = **正本面** = {目标类别 ∈ 正本（`txt/XF/**`）}
#              ∪ {来源类别 ∈ 正本（正本作为引用方）} · **排除 D 轴保护面**
#      ⇒ **本范围命中 = 0 处**（全档 0 · `--no-drift` 档 0）⇒ **真树仍绿**。
#      ⚠ **为什么是「正本被引用面」**：正本是仓内最高价值的被引用对象，且
#        **正本被改名**是本仓**已发生过的**事故（裁定 190 裁定 ⑥）⇒
#        「引用正本必须可解引用 / 行号必须落在范围内」是**真会被踩**的判据。
#      ⚠ **同范围但本批不收口的类别**（留作后续批次 · 见证据件 §10）：
#        X003 内容漂移（本范围 **88** 处 ⇒ 须先迁移）· X004 不可复现
#        （**770** 处 ⇒ 脆判据 · 只登记）。
#
#      **第三批（续批 · 裁定 211 ⑦ 的下一批 · 本档新增）**：
#      批次 **`XAR-B06` / `XAR-B07` / `XAR-B08`** = X001 / X002 / X006
#      × 范围「**引用方 ∈ 代码面**」= {公共头（`include/XF/**`）· 实现（`src/**`）}
#      ⇒ 实测本范围命中 **0 处**（全档 0 · `--no-drift` 档 0）⇒ **真树仍绿**。
#      ⚠ **为什么落在「引用方」这一侧**：证据件 §10.7 的批次 `XAR-B05`
#        「范围扩到公共头面 / 实现面」若按**目标侧**（目标类别 ∈ {公共头, 实现}）
#        读，实测 **X002 40 处 · X006 4 处** ⇒ 一次上线就红一片 ⇒
#        ⇒ **目标侧本批不上线**（留作迁移批）；按**引用方侧**读，实测
#        **X001 / X002 / X006 各 0 处** ⇒ ⇒ 可上线。
#      ⚠ **「代码面」为什么值钱**：公共头与实现是**读者按引用去查的第一现场**
#        （头注释 = 契约）⇒ 这两面上的坏引用最伤人 ⇒ 优先立判据。
#      ⚠ **判据本体 / 扫描面 / 计数口径一律未改** ⇒ 整类读数与改前**逐字相同**。
#
#      **三条纪律**：
#        ① **只许加严、不许放松**：本工具**只扩大判红范围、不缩小** ⇒
#           默认档 rc=0（已上线批次实测 0 命中）⇒ 门禁上线**不会**让任何
#           既有门禁变红。
#        ② **三要素**（自订正 I）：每处读数都带（**口径 · 时点 · 范围**）。
#        ③ **时点可钉**：读数取自**钉住 commit 的 git 对象**（`cat-file --batch`）
#           ⇒ 并行组员在途改动**不影响**读数 ⇒ 改前/改后读数可比。
#
#      **形态覆盖**（逐字对齐 W22 的形态清单 §1.2；W22 别名列见输出表）：
#        F1  path:line（总）+ 四个容器细分（table-cell / inline-code /
#            fenced-code / plain-text）+ F1e 反引号内 + F1f 表格单元内
#        F2  路径 + `第 N 行` / 路径 + `行 N` / 裸 `第 N 行` / 裸 `行 N`
#            ⚠ **F2 是 W22 普查量具的覆盖缺口（其存疑项 S1）** ⇒ 本工具补齐。
#        F5  `§` 节号 · F6 裁定号 · F7 `D-NN` 台账号 · F8 `B-N` 公告号 ·
#        F9  ADR-NNNN · F10 markdown 锚链接 · F11 纯路径（不带行号）·
#        F12 `NN 篇` 正本篇号 · F10′ 队列项 id · F11′ 公共面符号名
#
#      **判据**（编号与口径**沿用 W22**，不另起一套）：
#        X001 悬空目标 · X002 行号越界 · X003 内容漂移 ·
#        X004 不可复现（**软判据 · 只登记**）· X005 门禁失明 ·
#        X006 时点不可复现
#        补充登记类（**只登记 · 不判红**）：同名多候选（AMBIG）·
#        工作区引用（指向 `build/**`）· 无文件（裸行号，无路径可解引用）·
#        历史归档（P2 文档自述时点）
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/collections/concurrent.futures/json/os/
#           pathlib/re/subprocess/sys/threading）—— **零第三方依赖**
#  导出:   main()（CLI：--root / --commit|--pin / --strict / --red-cat /
#           --selftest / --report / --limit / --out-tsv / --no-drift /
#           --jobs / --git-dir）
#  不变量: ① **只读仓库**（不写任何文件，除 `--out-tsv` 显式指定的落盘）
#           ② **默认档 rc=0**（整类判红集合默认为空 + 已上线批次实测 0 命中
#              ⇒ 不引入任何新的**已发生**判红）
#           ③ **无兜底**：找不到就报「找不到」⇒ **绝不**「找不到就执行别的」
#           ④ 读数取自**钉住 commit 的 git 对象** ⇒ 与工作树状态无关
#           ⑤ 输出**不含时间戳 / 绝对路径** ⇒ 逐次相同（确定性）
#           ⑥ 扫描面**排除**门禁自身与反例自测 ⇒ 门禁不自指
#           ⑦ **判据只许变严**：登记 = 纳入判红集合，**不是**豁免
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（**只登记不判红**档：形态普查 + 判据分类 +
#                          判红集合默认空 + 时点钉 commit + 量具自检）
#      2026-10-22  rev2  负责人订正 N（**只加信息 · 不改判据 · 不改 rc · 不改计数**）：
#                          N-1 `--no-drift` 档自报口径边界（X004/X006 与全档不可比）
#                          N-2 「**内容**判红集合」与「前提守卫 X005」措辞分离
#                          N-3 URL 前缀口径说明（实测真树 0 处）
#      2026-10-23  rev3  **第二批（裁定 211 ⑦）**：**逐类显式声明**判据
#                          （`CATEGORY_DECLARATIONS` · 工具只读声明、不猜）
#                          + **分批上线**（按声明范围判红）；**已上线批次
#                          XAR-B01** = X001 / X002 / X006 × 目标类别 ∈ 正本
#                          ⇒ 实测本范围命中 **0 处**（全档 0 · --no-drift 档 0）
#                          ⇒ **真树仍绿** · **未登记类别保持旧行为**（零放松）
#                          ⇒ 判据本体 / 扫描面 / 计数口径**一律未改**
#      2026-10-24  rev4  **第三批（续批）**：新增 **3 个已上线声明行**
#                          （`XAR-B06` / `XAR-B07` / `XAR-B08`）=
#                          X001 / X002 / X006 × **引用方 ∈ 代码面**
#                          （公共头 + 实现）⇒ 实测本范围命中 **0 处**
#                          （全档 0 · `--no-drift` 档 0）⇒ **真树仍绿**
#                          ⇒ 判据本体 / 扫描面 / 计数口径**一律未改**
#                          ⇒ `--selftest` 新增 **阶段 5**（代码面批次的
#                          正控 / 阴控 · 三类各一正控 + 两类阴控）
#                          ⇒ 断言 **30** 项（第一批 17 · 第二批 23 · 本轮 30）
#===============================================================================
from __future__ import annotations

import argparse
import collections
import json
import os
import pathlib
import re
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor

# ── 扫描面口径（与 W22 普查量具 `_w22_census.py` **逐字一致**）────────────
SCAN_EXT = {".md", ".txt", ".h", ".hpp", ".cpp", ".c", ".py", ".cmake", ".json"}
EXT = "md|hpp|h|hh|cpp|cc|cxx|c|txt|py|cmake|json|sh|tsv|in|yml|yaml|toml"
PATHCH = r"A-Za-z0-9_一-鿿㐀-䶿\.\-/\\"

PATHLINE = re.compile(
    r"(?P<path>[" + PATHCH + r"]+\.(?:" + EXT + r"))\s*[:：]\s*(?P<line>\d+)")
# F2：W22 普查量具**未覆盖**的两种形态（其存疑项 S1）⇒ 本工具补齐
# ⚠ **反引号闭合符必须允许**：仓内主流写法是行内代码形态
#   （`` `include/XF/Core/Status.h` 的第 2 行 ``）⇒ 路径与「第 N 行」之间
#   隔着闭合反引号 ⇒ 不允许它 ⇒ 该形态**整批漏检**（量具自检实测抓到）。
PAT_DI = re.compile(
    r"(?P<path>[" + PATHCH + r"]+\.(?:" + EXT + r"))[`）)]?\s*(?:的\s*)?"
    r"第\s*(?P<line>\d+)\s*行")
PAT_LINE = re.compile(
    r"(?P<path>[" + PATHCH + r"]+\.(?:" + EXT + r"))[`）)]?\s*行\s*(?P<line>\d+)")
PAT_BARE_DI = re.compile(r"第\s*(?P<line>\d+)\s*行")
PAT_BARE_LINE = re.compile(r"(?<![0-9])行\s*(?P<line>\d+)(?![0-9])")

RE_D10 = re.compile(r"\bD-(\d{2})\b")
RE_BN = re.compile(r"\bB-(\d)\b")
RE_ADR = re.compile(r"\bADR-(\d{4})\b")
RE_RULING = re.compile(r"裁定\s*(\d+)")
RE_SEC = re.compile(r"§\s*(\d+(?:\.\d+)*)")
RE_PIAN = re.compile(r"(\d{2})\s*篇")
RE_ANCHOR = re.compile(r"\]\(#([^)\s]+)\)")

SHA40 = re.compile(r"\b[0-9a-f]{40}\b")
SHA_CTX = re.compile(r"(?:commit|基线|基准|时点|at)\D{0,3}([0-9a-f]{7,40})\b", re.I)
# P2「文档自述时点」（与 W22 迁移件 `_w22_migration.py` 同口径）
BASE_RE = re.compile(r"(?:基准|基线)[^\n]{0,120}?commit[^\n]{0,30}?([0-9a-f]{7,40})", re.I)
SELF_DECL_RE = re.compile(r"(?:行号|行)[^\n]{0,30}?以[^\n]{0,20}?commit[^\n]{0,20}?为准")

TOPDIRS = ("include/", "src/", "tests/", "tools/", "cmake/", "docs/", "txt/", "build/")

# ── 恒排除（门禁自身与反例自测 ⇒ 门禁不自指）──────────────────────────────
SELF_FILES = (
    "tools/xref_anchor.py",
    "tests/Unit/Gate/TestXrefAnchor.py",
)
# ── 审计轨 / 负责人路权（W22 §5.4 的排除清单；**只登记 · 不判红**）────────
#   ⚠ 这三个文件**按设计**引用死引用 / 旧行号 ⇒ 不排除则门禁被自己的审计轨判红。
#   ⚠ `docs/BACKLOG/queue.json` 由**负责人**维护（P3）⇒ 本工具不判。
PROTECTED_FILES = (
    "docs/DEFECTS/evidence/hdr_line_ref_audit.md",
    "docs/DEFECTS/evidence/ruling_renumber_map.md",
    "docs/DEFECTS/evidence/ruling_renumber_occurrences.tsv",
    "docs/BACKLOG/queue.json",
)

# ── 判红登记 · 机制一（**整类判红** · 第一批语义，**保留不动**）──────────
# ⚠ **默认为空** ⇒ `--strict` 也**不判红** ⇒ 「只登记不判红」承诺**原样保留**。
# ⚠ 登记 = 把该类别**纳入判红集合**，**不是**把它从读数里抹掉。
# ⚠ 本机制 = **整类**判红（全域）⇒ 真仓 182/40/2880/39 处 ⇒ **不可一次全开**。
REGISTERED_RED_CATEGORIES: tuple[str, ...] = (
    # ⚠ **当前为空**：W22 实测硬判据 2473 处 ⇒ 一次上线就会红一片 ⇒
    #   ⇒ 按 `xref_anchor_policy.md` §4.5 的分批方案**先只登记、逐批收口**。
)

# ── 判红登记 · 机制二（**分批收口**：**逐类显式声明** + 按范围上线）────────
# ⚠ **每个类别自己声明判据**（工具**只读本表**、**不猜**）：
#   cat       类别号（沿用 W22 编号 · 不另起一套）
#   name      类别名（沿用 W22）
#   criterion 判据声明（观察什么 ⇒ 何时成立）
#   hard      是否**已上线为硬判据**（False ⇒ 保持「只登记不判红」旧行为）
#   scope     判红的**范围**（机械可判 · 工具不猜）：
#             target_classes  —— 被引文件的**目标类别** ∈ 集合
#             src_classes     —— 引用方文件的**来源类别** ∈ 集合
#             exclude_protected —— 排除 D 轴保护面（P1/P2/P3 + 审计轨三文件）
#   batch     批次号（可审计 · 落进报告与证据件）
#   evidence  上线依据（实测：commit + 命中处数 + 口径）
# ⚠ **未登记的类别保持旧行为**（只登记、不判红）⇒ **零放松**。
# ⚠ **删掉一行 `hard=True` 即恢复「只登记」** ⇒ 这就是**逐批收口**的机制。
CATEGORY_DECLARATIONS: tuple[dict[str, object], ...] = (
    {"cat": "X001", "name": "悬空目标",
     "criterion": "引用路径在仓内解析不到真实文件（门禁口径解析器）",
     "hard": True,
     "scope": {"target_classes": ("正本",), "exclude_protected": True},
     "batch": "XAR-B01",
     "evidence": "全档 @658466c · 本范围 0 处（整类 182 处）"},
    {"cat": "X001", "name": "悬空目标",
     "criterion": "引用路径在仓内解析不到真实文件（门禁口径解析器）"
                   "（**引用方在代码面**：公共头 / 实现）",
     "hard": True,
     "scope": {"src_classes": ("公共头", "实现"), "exclude_protected": True},
     "batch": "XAR-B06",
     "evidence": "全档 @7b7307f · 本范围 0 处（整类 239 处 · 引用方∈代码面 0 处）"},
    {"cat": "X002", "name": "行号越界",
     "criterion": "引用行号 > 目标文件行数",
     "hard": True,
     "scope": {"target_classes": ("正本",), "exclude_protected": True},
     "batch": "XAR-B01",
     "evidence": "全档 @658466c · 本范围 0 处（整类 40 处）"},
    {"cat": "X002", "name": "行号越界",
     "criterion": "引用行号 > 目标文件行数（**正本作为引用方**）",
     "hard": True,
     "scope": {"src_classes": ("正本",), "exclude_protected": True},
     "batch": "XAR-B01",
     "evidence": "全档 @658466c · 本范围 0 处（整类 40 处）"},
    {"cat": "X002", "name": "行号越界",
     "criterion": "引用行号 > 目标文件行数（**引用方在代码面**：公共头 / 实现）",
     "hard": True,
     "scope": {"src_classes": ("公共头", "实现"), "exclude_protected": True},
     "batch": "XAR-B07",
     "evidence": "全档 @7b7307f · 本范围 0 处（整类 49 处 · 引用方∈代码面 0 处）"},
    {"cat": "X003", "name": "内容漂移",
     "criterion": "被引行内容在「写下时」与「现在」不同",
     "hard": False, "scope": None, "batch": None,
     "evidence": "整类 2880 处 · 本范围 88 处 ⇒ 须先迁移 ⇒ 本批不上线"},
    {"cat": "X004", "name": "不可复现",
     "criterion": "该行无时点标记（裸定位指针）⇒ 脆判据",
     "hard": False, "scope": None, "batch": None,
     "evidence": "整类 4014 处 · 本范围 770 处 ⇒ 脆判据 ⇒ 只登记"},
    {"cat": "X005", "name": "门禁失明",
     "criterion": "扫描基数 = 0（前提守卫 · 恒判红）",
     "hard": False, "scope": None, "batch": None,
     "evidence": "见 SELF_CHECK_CATEGORIES ⇒ 恒判红（不属内容判据）"},
    {"cat": "X006", "name": "时点不可复现",
     "criterion": "声明的时点下取不到目标文件 / 行号越界",
     "hard": True,
     "scope": {"target_classes": ("正本",), "exclude_protected": True},
     "batch": "XAR-B01",
     "evidence": "全档 @658466c · 本范围 0 处（整类 39 处）"},
    {"cat": "X006", "name": "时点不可复现",
     "criterion": "声明的时点下取不到目标文件 / 行号越界（**正本作为引用方**）",
     "hard": True,
     "scope": {"src_classes": ("正本",), "exclude_protected": True},
     "batch": "XAR-B01",
     "evidence": "全档 @658466c · 本范围 0 处（整类 39 处）"},
    {"cat": "X006", "name": "时点不可复现",
     "criterion": "声明的时点下取不到目标文件 / 行号越界"
                   "（**引用方在代码面**：公共头 / 实现）",
     "hard": True,
     "scope": {"src_classes": ("公共头", "实现"), "exclude_protected": True},
     "batch": "XAR-B08",
     "evidence": "全档 @7b7307f · 本范围 0 处（整类 39 处 · 引用方∈代码面 0 处）"},
    {"cat": "AMBIG", "name": "同名多候选",
     "criterion": "同一路径在仓内有多个候选 ⇒ 须人工择一",
     "hard": False, "scope": None, "batch": None,
     "evidence": "整类 61 处 ⇒ 需人工择一 ⇒ 只登记"},
    {"cat": "WORKSPACE", "name": "工作区引用",
     "criterion": "引用指向 build/**（仓内临时区 · gitignored）",
     "hard": False, "scope": None, "batch": None,
     "evidence": "整类 6 处 ⇒ 指向临时区 ⇒ 只登记"},
    {"cat": "NOFILE", "name": "无文件",
     "criterion": "裸行号（无路径可解引用）",
     "hard": False, "scope": None, "batch": None,
     "evidence": "整类 380 处 ⇒ 不可解引用 ⇒ 只登记"},
    {"cat": "HISTORICAL", "name": "历史归档",
     "criterion": "P2 文档自述时点 ⇒ 历史归档（不是缺陷）",
     "hard": False, "scope": None, "batch": None,
     "evidence": "整类 2020 处 ⇒ 历史事实 ⇒ 只登记"},
)

# ── 工具自检判据（**始终判红**；与「内容判据」**分开**）───────────────────
#   X005 门禁失明：扫描基数为 0 ⇒ 门禁扫不出东西时**必须红**（假绿即红）。
#   ⚠ 依据：裁定 202「前提缺失 ⇒ 判红」+ 既有门禁 `ruling_ref_check.py` R003。
#   ⚠ 这**不是**新增的内容判红：真实仓上扫描基数为 6290 ⇒ **恒不触发**。
SELF_CHECK_CATEGORIES: tuple[str, ...] = ("X005",)

# ── 类别表（编号与名称**沿用 W22**，不另起一套命名）────────────────────────
CATEGORY_NAMES = {
    "X001": "悬空目标",
    "X002": "行号越界",
    "X003": "内容漂移",
    "X004": "不可复现",
    "X005": "门禁失明",
    "X006": "时点不可复现",
    "AMBIG": "同名多候选",
    "WORKSPACE": "工作区引用",
    "NOFILE": "无文件",
    "HISTORICAL": "历史归档",
}

# ── 形态表（W22 的形态清单 §1.2；`别名` 列 = W22 §1.2 说明表的编号）──────
FORMS = (
    ("F1", "path:line（总）", ""),
    ("F1b-table", "path:line · table-cell", "F1b"),
    ("F1b-inline", "path:line · inline-code", "F1b"),
    ("F1b-fence", "path:line · fenced-code", "F1c"),
    ("F1b-plain", "path:line · plain-text", "F1d"),
    ("F1e", "path:line · 反引号内（含表格内）", "F1e"),
    ("F1f", "path:line · 表格单元内（含反引号）", "F1f"),
    ("F2a", "路径 + 第 N 行", "F2"),
    ("F2b", "路径 + 行 N", "F2"),
    ("F2c", "裸 第 N 行（无路径）", "F2"),
    ("F2d", "裸 行 N（无路径）", "F2"),
    ("F5", "§节号", "F3"),
    ("F6", "裁定号", "F4"),
    ("F7", "D-NN 台账号", "F5"),
    ("F8", "B-N 公告号", "F6"),
    ("F9", "ADR-NNNN", "F7"),
    ("F10", "markdown 锚链接", "F8"),
    ("F10p", "队列项 id", "F10"),
    ("F11", "纯路径（不带行号）", "F9"),
    ("F11p", "公共面符号名", "F11"),
    ("F12", "NN 篇 正本篇号", "F12"),
)


def _run(args, cwd=None) -> str:
    """跑一条命令，返回 stdout（失败 ⇒ 空串；**不兜底、不替换语义**）。"""
    try:
        return subprocess.run(args, cwd=cwd, capture_output=True, text=True,
                              errors="replace").stdout
    except OSError:
        return ""


class Git:
    """git 访问器（支持**对象库镜像**）。

    ⚠ **为什么要有镜像**：本仓位于 Windows 挂载盘（`/mnt/e`）⇒ 读 git 对象
      极慢 ⇒ 实测 `git blame` 单文件 **16.8 秒**；把 `.git` 复制到本地 ext4
      ⇒ 同一文件 **418 毫秒**（**快 40 倍**，输出 **9227 行逐字相同**）
      ⇒ ⇒ 漂移判定（X003）从「28 分钟」降到「~1 分钟」。
    ⚠ **读数不变**：git 对象**按 sha 寻址** ⇒ 同一批对象 ⇒ blame 与 blob
      内容**逐字相同** ⇒ 镜像只换**取对象的地方**，不换**内容**。
    """

    def __init__(self, repo: pathlib.Path, git_dir: str | None = None) -> None:
        self.repo = repo
        self.git_dir = git_dir

    def cmd(self, *args: str) -> list[str]:
        if self.git_dir:
            return ["git", "--git-dir", self.git_dir] + list(args)
        return ["git", "-C", str(self.repo)] + list(args)

    def run(self, *args: str) -> str:
        return _run(self.cmd(*args))


class BlobBatch:
    """`git cat-file --batch` 持久进程 ⇒ 批量取对象（避免上千次 git show）。

    ⚠ **性能**：全仓行号引用数千处 ⇒ 逐个 `git show` 是分钟级瓶颈。
    """

    def __init__(self, git: "Git") -> None:
        self.proc = subprocess.Popen(
            git.cmd("cat-file", "--batch"),
            stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.cache: dict[tuple[str, str], list[str] | None] = {}

    def get(self, rev: str, path: str) -> list[str] | None:
        key = (rev, path)
        if key in self.cache:
            return self.cache[key]
        try:
            self.proc.stdin.write(("%s:%s\n" % (rev, path)).encode("utf-8"))
            self.proc.stdin.flush()
            head = self.proc.stdout.readline().decode("utf-8", "replace").split()
            if len(head) < 3:
                self.cache[key] = None
                return None
            size = int(head[2])
            data = self.proc.stdout.read(size)
            self.proc.stdout.read(1)
            self.cache[key] = data.decode("utf-8", "replace").splitlines()
        except (OSError, ValueError):
            self.cache[key] = None
        return self.cache[key]


class Resolver:
    """目标路径解析器（**两个口径并存**，见下）。

    口径 A「普查口径」= W22 普查量具 `_w22_census.py` 的解析顺序：
        exact → TOPDIRS 前缀 → suffix 唯一 → basename 唯一 / 同名取自身
        → 相对自身目录
    口径 B「门禁口径」= W22 门禁原型 `_w22_gate_proto.py` 的解析顺序：
        exact → TOPDIRS 前缀 → basename 唯一 / 同名取自身 → 相对自身目录
        → suffix 唯一 → basename 唯一
    ⚠ **两个口径故意并存**：W22 的普查表（未解析 117）与门禁读数（X001 118）
      **各出自其中之一** ⇒ 按量具纪律「两路数字不一致 ⇒ 第一步是原样复现
      对方的口径，而不是另立口径」⇒ ⇒ 本工具**照抄两套**，并在输出里
      **分别标注口径**，不合并、不另立。
    """

    def __init__(self, files: list[str]) -> None:
        self.known = set(files)
        self.by_base: dict[str, list[str]] = collections.defaultdict(list)
        self.by_suffix: dict[str, list[str]] = collections.defaultdict(list)
        for f in files:
            self.by_base[f.rsplit("/", 1)[-1]].append(f)
            parts = f.split("/")
            for i in range(1, len(parts)):
                self.by_suffix["/".join(parts[i:])].append(f)

    @staticmethod
    def _norm_rel(rel: str, raw: str) -> str:
        return os.path.normpath(os.path.join(os.path.dirname(rel), raw)).replace("\\", "/")

    def resolve(self, raw: str, rel: str, mode: str) -> tuple[str | None, str]:
        rp = raw.replace("\\", "/")
        if rp.startswith("./"):
            rp = rp[2:]
        if rp in self.known:
            return rp, "exact"
        for top in TOPDIRS:
            if rp.startswith(top) and rp in self.known:
                return rp, "exact"
        if mode == "census":
            cands = self.by_suffix.get(rp, [])
            if len(cands) == 1:
                return cands[0], "suffix"
            b = self.by_base.get(rp.rsplit("/", 1)[-1], [])
            if len(b) == 1:
                return b[0], "basename"
            if rel in b:
                return rel, "basename"
            r2 = self._norm_rel(rel, rp)
            if r2 in self.known:
                return r2, "relative"
            return None, "missing"
        # 门禁口径
        c = self.by_base.get(rp, [])
        if len(c) == 1:
            return c[0], "basename"
        if rel in c:
            return rel, "basename"
        r2 = self._norm_rel(rel, rp)
        if r2 in self.known:
            return r2, "relative"
        cands = self.by_suffix.get(rp, [])
        if len(cands) == 1:
            return cands[0], "suffix"
        b = self.by_base.get(rp.rsplit("/", 1)[-1], [])
        if len(b) == 1:
            return b[0], "basename"
        if rel in b:
            return rel, "basename"
        return None, "missing"

    def ambiguous(self, raw: str, rel: str) -> list[str]:
        """候选集（>1 ⇒ 同名多候选）。用于**补充登记类 AMBIG**。"""
        rp = raw.replace("\\", "/")
        if rp.startswith("./"):
            rp = rp[2:]
        out: set[str] = set()
        out.update(self.by_suffix.get(rp, []))
        out.update(self.by_base.get(rp.rsplit("/", 1)[-1], []))
        r2 = self._norm_rel(rel, rp)
        if r2 in self.known:
            out.add(r2)
        return sorted(out)


def classify_target(t: str) -> str:
    """目标类别（与 W22 普查量具同口径）。"""
    if t.startswith("docs/DEFECTS/D-"):
        return "台账"
    if t.startswith("docs/DEFECTS/evidence/"):
        return "证据件"
    if t.startswith("txt/XF/"):
        return "正本"
    if t.startswith("include/"):
        return "公共头"
    if t.startswith("src/"):
        return "实现"
    if t.startswith("tests/"):
        return "测试"
    if t.startswith("tools/"):
        return "工具"
    if t.startswith("cmake/"):
        return "构建"
    if t == "docs/BREAKING-CHANGES.md":
        return "公告"
    if t.startswith("docs/"):
        return "文档"
    if t in ("README.md", "CMakeLists.txt"):
        return "根件"
    return "其他"


def classify_source(rel: str) -> str:
    """来源类别（引用方文件落在哪一面）⇒ 判红范围的第二个维度。

    ⚠ **与 `classify_target` 故意分开的两个口径**：一个是「被引文件在哪一面」，
      一个是「引用方在哪一面」⇒ 范围声明里 `target_classes` / `src_classes`
      各管一面 ⇒ **工具只读声明、不猜**。
    """
    if rel.startswith("docs/DEFECTS/evidence/"):
        return "证据件"
    if rel.startswith("docs/DEFECTS/D-"):
        return "台账"
    if rel.startswith("txt/XF/"):
        return "正本"
    if rel.startswith("include/"):
        return "公共头"
    if rel.startswith("src/"):
        return "实现"
    if rel.startswith("tests/"):
        return "测试"
    if rel.startswith("tools/"):
        return "工具"
    if rel.startswith("cmake/"):
        return "构建"
    if rel.startswith("docs/"):
        return "文档"
    return "根件"


def scope_text(scope) -> str:
    """范围声明的人读形式（打印进报告 ⇒ 登记可审计）。"""
    if not scope:
        return "（全域）"
    parts = []
    tc = scope.get("target_classes")
    if tc:
        parts.append("目标类别∈{%s}" % "、".join(tc))
    sc = scope.get("src_classes")
    if sc:
        parts.append("来源类别∈{%s}" % "、".join(sc))
    if scope.get("exclude_protected"):
        parts.append("排除D轴保护面")
    return " · ".join(parts) if parts else "（全域）"


def scope_hit(f: "Finding", scope) -> bool:
    """一处发现是否落在**该行声明的范围**内（机械判定 · 不猜）。"""
    if not scope:
        return True
    if scope.get("exclude_protected") and (f.protect or f.src in PROTECTED_FILES):
        return False
    tc = scope.get("target_classes")
    if tc and f.tclass not in tc:
        return False
    sc = scope.get("src_classes")
    if sc and classify_source(f.src) not in sc:
        return False
    return True


def cat_action(cat: str, red_set) -> str:
    """一类的默认动作（报告列）：整类判红 > 批次（范围内）判红 > 只登记。"""
    if cat in red_set:
        return "**判红**"
    for decl in CATEGORY_DECLARATIONS:
        if decl.get("hard") and decl["cat"] == cat:
            return "判红(范围内)"
    return "登记"


def container_tags(lines: list[str]):
    """每行的容器信息：in_fence / in_table / code_spans（反引号区间）。

    ⚠ 三个维度**互相独立**（表格单元里的反引号既是表格又是反引号）。
    """
    tags, in_fence, spans = [], False, []
    for ln in lines:
        s = ln.strip()
        if s.startswith("```") or s.startswith("~~~"):
            in_fence = not in_fence
            tags.append(dict(fence=True, table=False, spans=[]))
            continue
        sp = [(m.start(), m.end()) for m in re.finditer(r"`[^`]*`", ln)]
        if in_fence:
            tags.append(dict(fence=True, table=False, spans=sp))
            continue
        tags.append(dict(fence=False, table=s.startswith("|"), spans=sp))
    return tags


class FormStat:
    """形态计数（三口径：出现次数 / 命中行数 / 唯一目标对数）。"""

    __slots__ = ("occ", "linekeys", "pairs", "files")

    def __init__(self) -> None:
        self.occ = 0
        self.linekeys: set[tuple[str, int]] = set()
        self.pairs: set = set()
        self.files: set[str] = set()

    def note(self, src: str, line: int, pair) -> None:
        self.occ += 1
        self.linekeys.add((src, line))
        self.pairs.add(pair)
        self.files.add(src)


class Finding:
    """一处引用发现。

    ⚠ `base` 必填：**判据按「扫描基数」分基统计**（F1 = path:line ·
       F2 = 路径 + 第N行/行N · F2bare = 裸行号）⇒ **W22 的门禁读数是
       F1 基** ⇒ 不分基就会把 F2 的引用混进 F1 基 ⇒ **与 W22 不可比**
       （实测：混基时 F1 基的 X003 会多 1 处 ⇒ X003 2284 vs W22 2283）。
    """

    __slots__ = ("src", "line", "form", "raw", "num", "target", "how",
                 "cross", "container", "tclass", "cat", "protect", "detail",
                 "base")

    def __init__(self, **kw) -> None:
        for k in self.__slots__:
            setattr(self, k, kw.get(k))

    def key(self) -> str:
        return "%s:%d" % (self.src, self.line)


# ── 扫描基数（判据分基统计；W22 的门禁读数 = **F1 基**）──────────────────
BASE_F1 = "F1"            # path:line（与 W22 门禁同基 ⇒ 逐项可比）
BASE_F2 = "F2"            # 路径 + 第 N 行 / 行 N（W22 普查量具的覆盖缺口 S1）
BASE_F2BARE = "F2bare"    # 裸行号（无路径 ⇒ 不可解引用）
BASE_NAMES = {
    BASE_F1: "F1 · path:line（W22 门禁同基）",
    BASE_F2: "F2 · 路径 + 第N行 / 行N（W22 缺口 S1）",
    BASE_F2BARE: "F2 裸 · 无路径行号",
}


def _ledger_ruling_lines(lines: list[str]) -> set[int]:
    """P1：台账内属于某个 `## 裁定 N` 条目的行号集合。"""
    inside = False
    marks: set[int] = set()
    for i, ln in enumerate(lines, 1):
        if re.match(r"^##\s*裁定\s*\d+", ln):
            inside = True
        elif re.match(r"^##\s", ln):
            inside = False
        if inside:
            marks.add(i)
    return marks


def collect_symbols(lines_by_file: dict[str, list[str]]) -> set[str]:
    """公共面符号名集合（从 `include/XF/**` 抽取 XF_* / Xf* 记号）。"""
    out: set[str] = set()
    for rel, ls in lines_by_file.items():
        if not rel.startswith("include/XF/"):
            continue
        for ln in ls:
            for m in re.finditer(r"\b(XF_[A-Z0-9_]{2,}|Xf[A-Z][A-Za-z0-9_]{2,})\b", ln):
                out.add(m.group(1))
    return out


def collect_queue_ids(repo: pathlib.Path, pinned: str, batch: BlobBatch) -> list[str]:
    """队列项 id（`docs/BACKLOG/queue.json`）。"""
    ls = batch.get(pinned, "docs/BACKLOG/queue.json")
    if not ls:
        return []
    try:
        data = json.loads("\n".join(ls))
    except (ValueError, TypeError):
        return []
    ids: list[str] = []

    def walk(node) -> None:
        if isinstance(node, dict):
            for k, v in node.items():
                if k == "id" and isinstance(v, str):
                    ids.append(v)
                else:
                    walk(v)
        elif isinstance(node, list):
            for v in node:
                walk(v)

    walk(data)
    return ids


# ── 主扫描 ────────────────────────────────────────────────────────────────
def scan(repo: pathlib.Path, pinned: str, drift: bool = True, limit: int = 0,
         jobs: int = 4, git_dir: str | None = None):
    """扫一遍钉住 commit 的树 ⇒ 返回 (读数字典, 明细列表)。"""
    git = Git(repo, git_dir)
    lst = git.run("-c", "core.quotePath=false", "ls-tree", "-r", "--name-only",
                  pinned)
    tracked = [f for f in lst.splitlines() if f.strip()]
    batch = BlobBatch(git)
    resolver = Resolver(tracked)

    # 扫描面（排除门禁自身与反例自测 ⇒ 不自指）
    surface = []
    for rel in tracked:
        if os.path.splitext(rel)[1] not in SCAN_EXT:
            continue
        if rel in SELF_FILES:
            continue
        surface.append(rel)

    lines_of: dict[str, list[str]] = {}
    for rel in surface:
        ls = batch.get(pinned, rel)
        if ls is None:
            continue
        lines_of[rel] = ls

    forms: dict[str, FormStat] = {fid: FormStat() for fid, _n, _a in FORMS}
    findings: list[Finding] = []
    rows: list[dict] = []

    # P1 / P2 保护面
    ledger_marks: dict[str, set[int]] = {}
    self_decl: set[str] = set()
    for rel, ls in lines_of.items():
        if rel.startswith("docs/DEFECTS/D-"):
            ledger_marks[rel] = _ledger_ruling_lines(ls)
        text = "\n".join(ls)
        if BASE_RE.search(text) or SELF_DECL_RE.search(text):
            self_decl.add(rel)

    def protection(src: str, line: int) -> str:
        if src == "docs/BACKLOG/queue.json":
            return "P3"
        marks = ledger_marks.get(src)
        if marks and line in marks:
            return "P1"
        if src in self_decl:
            return "P2"
        return ""

    def note(form: str, src: str, line: int, pair) -> None:
        forms[form].note(src, line, pair)

    # ── blame（写下这行引用的 commit）──────────────────────────────────
    # ⚠ **性能**：本仓 `git blame` 单文件实测 **~15~17 秒**（drvfs 读对象慢）
    #   ⇒ 逐文件串行 ⇒ 109 个文件 ≈ **28 分钟** ⇒ **不可接受**。
    # ⇒ 因此**并行**跑（每个文件一条独立 blame ⇒ **结果与串行逐字相同**）。
    # ⇒ `--jobs` 控制并发度（默认 4 ⇒ 规避与其他并行门禁管线抢 CPU）。
    blame_map: dict[str, dict[int, str]] = {}
    blame_lock = threading.Lock()

    def _blame_one(rel: str) -> tuple[str, dict[int, str]]:
        m: dict[int, str] = {}
        out = git.run("blame", "--porcelain", pinned, "--", rel)
        cur_sha = None
        cur_line = 0
        for ln in out.splitlines():
            hm = re.match(r"^([0-9a-f]{40}) (\d+) (\d+)(?: (\d+))?$", ln)
            if hm:
                cur_sha = hm.group(1)
                cur_line = int(hm.group(3))
                continue
            if ln.startswith("\t") and cur_sha is not None:
                m[cur_line] = cur_sha
                cur_line += 1
        return rel, m

    def blame_of(rel: str) -> dict[int, str]:
        with blame_lock:
            return blame_map.get(rel, {})

    def precompute_blame(files: list[str]) -> None:
        """并行预取 blame（每个文件一条独立 blame ⇒ **结果与串行逐字相同**）。"""
        if not files:
            return
        workers = max(1, min(int(jobs), len(files)))
        if workers == 1:
            results = [_blame_one(f) for f in files]
        else:
            with ThreadPoolExecutor(max_workers=workers) as pool:
                results = list(pool.map(_blame_one, files))
        with blame_lock:
            for rel, m in results:
                blame_map[rel] = m

    def window(ls: list[str], line: int) -> list[str]:
        """时点/锚点的判定窗口（与 W22 同口径：同行 ±3 行）。"""
        return ls[max(0, line - 4): min(len(ls), line + 3)]

    def has_anchor(ls: list[str], line: int) -> bool:
        win = window(ls, line)
        return any(RE_RULING.search(s) or RE_ADR.search(s) or RE_BN.search(s)
                   or RE_D10.search(s) or RE_SEC.search(s) for s in win)

    def find_timepoint(ls: list[str], line: int) -> str | None:
        win = window(ls, line)
        for s in win:
            mm = SHA40.search(s) or SHA_CTX.search(s)
            if mm:
                raw = mm.group(0) if mm.re is SHA40 else mm.group(1)
                raw = re.sub(r"^(?:commit|基线|基准|时点)", "", raw, flags=re.I) or None
                if raw:
                    got = re.search(r"[0-9a-f]{7,40}", raw)
                    if got:
                        return got.group(0)
        return None

    # ── 逐文件逐行扫描 ────────────────────────────────────────────────
    for rel in surface:
        ls = lines_of.get(rel)
        if ls is None:
            continue
        tags = container_tags(ls)
        for i, ln in enumerate(ls, 1):
            tg = tags[i - 1]
            # ── F1：path:line ──────────────────────────────────────────
            for m in PATHLINE.finditer(ln):
                raw = m.group("path")
                num = int(m.group("line"))
                sp = m.span("path")
                in_code = any(a <= sp[0] and sp[1] <= b for a, b in tg["spans"])
                if tg["fence"]:
                    cont = "fenced-code"
                elif tg["table"]:
                    cont = "table-cell"
                elif in_code:
                    cont = "inline-code"
                else:
                    cont = "plain-text"
                tgt, how = resolver.resolve(raw, rel, "gate")
                cross = "cross" if (tgt and tgt != rel) else ("self" if tgt else "unresolved")
                note("F1", rel, i, (tgt or raw, num))
                note("F1b-" + {"table-cell": "table", "inline-code": "inline",
                               "fenced-code": "fence", "plain-text": "plain"}[cont],
                     rel, i, (tgt or raw, num))
                if in_code:
                    note("F1e", rel, i, (tgt or raw, num))
                if tg["table"]:
                    note("F1f", rel, i, (tgt or raw, num))
                rows.append(dict(src=rel, line=i, form="F1", raw=raw, num=num,
                                 target=tgt or "", how=how, cross=cross,
                                 container=cont,
                                 tclass=classify_target(tgt) if tgt else "未解析"))
            # ── F2：路径 + 第 N 行 / 行 N（裸形态另计）──────────────────
            consumed: list[tuple[int, int]] = []
            for pat, fid in ((PAT_DI, "F2a"), (PAT_LINE, "F2b")):
                for m in pat.finditer(ln):
                    raw = m.group("path")
                    num = int(m.group("line"))
                    tgt, how = resolver.resolve(raw, rel, "gate")
                    cross = "cross" if (tgt and tgt != rel) else ("self" if tgt else "unresolved")
                    note(fid, rel, i, (tgt or raw, num))
                    consumed.append(m.span())
                    rows.append(dict(src=rel, line=i, form=fid, raw=raw, num=num,
                                     target=tgt or "", how=how, cross=cross,
                                     container="plain-text",
                                     tclass=classify_target(tgt) if tgt else "未解析"))
            for pat, fid in ((PAT_BARE_DI, "F2c"), (PAT_BARE_LINE, "F2d")):
                for m in pat.finditer(ln):
                    if any(a <= m.start() and m.end() <= b for a, b in consumed):
                        continue
                    num = int(m.group("line"))
                    note(fid, rel, i, (rel, num))
                    rows.append(dict(src=rel, line=i, form=fid, raw=m.group(0),
                                     num=num, target="", how="nopath", cross="unresolved",
                                     container="plain-text", tclass="未解析"))
            # ── 其余形态（计数用 · 不产生判据）──────────────────────────
            for m in RE_SEC.finditer(ln):
                note("F5", rel, i, (rel, m.group(0)))
            for m in RE_RULING.finditer(ln):
                note("F6", rel, i, ("docs/DEFECTS/D-10-dense-rulings.md", m.group(1)))
            for m in RE_D10.finditer(ln):
                note("F7", rel, i, (rel, m.group(0)))
            for m in RE_BN.finditer(ln):
                note("F8", rel, i, ("docs/BREAKING-CHANGES.md", m.group(1)))
            for m in RE_ADR.finditer(ln):
                note("F9", rel, i, ("txt/XF/21_架构决策记录.md", m.group(1)))
            for m in RE_ANCHOR.finditer(ln):
                note("F10", rel, i, (rel, m.group(1)))
            for m in RE_PIAN.finditer(ln):
                note("F12", rel, i, (rel, m.group(0)))

    # ── F11 纯路径（不带行号）───────────────────────────────────────
    pure_occ = 0
    pure_files: set[str] = set()
    for rel, ls in lines_of.items():
        text = "\n".join(ls)
        for m in re.finditer(r"(?<![\w/])([" + PATHCH + r"]+\.(?:" + EXT + r"))(?![\w])", text):
            if re.match(r"\s*[:：]\s*\d", text[m.end():m.end() + 12]):
                continue
            pure_occ += 1
            pure_files.add(rel)
            forms["F11"].occ += 1
            forms["F11"].files.add(rel)
    forms["F11"].occ = pure_occ

    # ── F10′ 队列项 id / F11′ 公共面符号名 ───────────────────────────
    qids = collect_queue_ids(repo, pinned, batch)
    qset = set(qids)
    syms = collect_symbols(lines_of)
    q_count = collections.Counter()
    s_count = collections.Counter()
    sym_re = re.compile(r"\b(XF_[A-Z0-9_]{2,}|Xf[A-Z][A-Za-z0-9_]{2,})\b")
    for rel, ls in lines_of.items():
        for ln in ls:
            for tok in ln.split():
                t = tok.strip("`\"'()（）【】[]·、,，;；:：。!！?？*|-")
                if t in qset:
                    q_count[t] += 1
            for m in sym_re.finditer(ln):
                s_count[m.group(1)] += 1
    for qid, c in q_count.items():
        forms["F10p"].note("queue.json", 0, (qid, c))
    for sym, c in s_count.items():
        if sym in syms:
            forms["F11p"].note("include/XF/**", 0, (sym, c))

    # ── 判据判定（F1 基）──────────────────────────────────────────────
    # ⚠ **先并行预取 blame**，再判定（否则串行 ⇒ 28 分钟）。
    if drift:
        need = sorted(set(r["src"] for r in rows
                          if r["form"] in ("F1", "F2a", "F2b")))
        precompute_blame(need)

    def judge(r: dict, ls: list[str], base: str) -> None:
        src, line, raw, num = r["src"], r["line"], r["raw"], r["num"]
        tgt, how = r["target"], r["how"]
        prot = protection(src, line)
        if tgt and tgt == src:
            cross = "self"
        elif tgt:
            cross = "cross"
        else:
            cross = "unresolved"
        common = dict(src=src, line=line, form=r["form"], raw=raw, num=num,
                      target=tgt or "", how=how, cross=cross,
                      container=r["container"], tclass=r["tclass"], protect=prot,
                      base=BASE_F1 if r["form"] == "F1" else BASE_F2)
        if not tgt:
            cat = "X001"
            detail = "目标在仓内解析不出"
            if raw.replace("\\", "/").startswith("build/"):
                cat = "WORKSPACE"
                detail = "指向 build/**（仓内临时区 · gitignored）"
            else:
                amb = resolver.ambiguous(raw, src)
                if len(amb) > 1:
                    detail = "仓内解析不出（同名多候选 %d：%s）" % (len(amb), " | ".join(amb[:3]))
            findings.append(Finding(cat=cat, detail=detail, **common))
            return
        cur = lines_of.get(tgt)
        if cur is None:
            findings.append(Finding(cat="X001", detail="目标存在但不在扫描面",
                                    **common))
            return
        if num > len(cur):
            findings.append(Finding(cat="X002", detail="目标共 %d 行" % len(cur),
                                    **common))
            return
        if drift:
            b = blame_of(src).get(line)
            if not b:
                findings.append(Finding(cat="NOBLAME",
                                        detail="引入 commit 不可得", **common))
                return
            oldls = batch.get(b, tgt)
            old = oldls[num - 1] if (oldls is not None and 1 <= num <= len(oldls)) else None
            if old is None:
                findings.append(Finding(cat="X003", detail="写下时该行不存在",
                                        **common))
                return
            if old.strip() != cur[num - 1].strip():
                findings.append(Finding(cat="X003", detail="行号仍在范围内，内容已变",
                                        **common))
                return
        # 软判据 + 时点
        tp = find_timepoint(ls, line)
        if not tp:
            findings.append(Finding(cat="X004", detail="无时点标记（裸定位指针）",
                                    **common))
            return
        at = batch.get(tp, tgt)
        if at is None:
            findings.append(Finding(cat="X006", detail="时点 %s 下目标文件不存在" % tp[:12],
                                    **common))
        elif num > len(at):
            findings.append(Finding(cat="X006", detail="时点 %s 下行号越界" % tp[:12],
                                    **common))

    for r in rows:
        if r["form"] not in ("F1", "F2a", "F2b"):
            continue
        ls = lines_of.get(r["src"]) or []
        judge(r, ls, r["form"])

    # 裸行号（无路径）⇒ 无文件（只登记）
    for r in rows:
        if r["form"] not in ("F2c", "F2d"):
            continue
        findings.append(Finding(src=r["src"], line=r["line"], form=r["form"],
                                raw=r["raw"], num=r["num"], target="", how="nopath",
                                cross="unresolved", container="plain-text",
                                tclass="未解析", cat="NOFILE",
                                detail="裸行号（无路径可解引用）", base=BASE_F2BARE,
                                protect=protection(r["src"], r["line"])))

    # 同名多候选（补充登记类）：对未解析目标再做一次候选集探测
    ambig_rows = []
    for r in rows:
        if r["form"] not in ("F1", "F2a", "F2b"):
            continue
        if r["target"]:
            continue
        amb = resolver.ambiguous(r["raw"], r["src"])
        if len(amb) > 1:
            ambig_rows.append((r, amb, BASE_F1 if r["form"] == "F1" else BASE_F2))

    return dict(tracked=tracked, surface=surface, lines_of=lines_of, forms=forms,
                findings=findings, rows=rows, resolver=resolver, batch=batch,
                ambig_rows=ambig_rows, queue_ids=qids, symbols=syms,
                sym_counts=s_count, queue_counts=q_count)


# ── 判据收集（**逐类**）─────────────────────────────────────────────────
def ambig_findings(data: dict) -> list:
    """AMBIG（同名多候选）的伪发现（补充登记类 · 与报告口径一致）。"""
    return [Finding(src=r["src"], line=r["line"], form=r["form"], raw=r["raw"],
                    num=r["num"], target="", how="ambiguous", cross="unresolved",
                    container="", tclass="未解析", cat="AMBIG", base=b,
                    detail="同名多候选 %d：%s" % (len(amb), " | ".join(amb[:3])),
                    protect="")
            for r, amb, b in data["ambig_rows"]]


def collect_by_cat(data: dict) -> dict:
    """按类别归集全部发现（判红路径与报告路径**同源** ⇒ 不可能两套口径）。"""
    cats: dict[str, list] = collections.defaultdict(list)
    for f in data["findings"]:
        cats[f.cat].append(f)
    for f in ambig_findings(data):
        cats["AMBIG"].append(f)
    cats["HISTORICAL"] = [f for f in data["findings"] if f.protect == "P2"]
    return cats


def scoped_hits(data: dict) -> list:
    """已上线批次（`hard=True` 的声明行）的判红命中。

    ⚠ **只按声明的范围判**（`scope_hit`）⇒ 未登记 / 未上线的类别**不产生
      任何命中** ⇒ 未登记类别**保持旧行为**（只登记、不判红）⇒ 零放松。
    ⚠ **同一类别可有多行声明**（不同批次 / 不同范围）⇒ 同一处发现**只计一次**
      （按声明行顺序取首次命中行）。
    ⚠ 返回元素 = `(声明行序号, 批次号, 类别号, 发现)`。
    """
    cats = collect_by_cat(data)
    seen = set()
    out = []
    for idx, decl in enumerate(CATEGORY_DECLARATIONS):
        if not decl.get("hard"):
            continue
        for f in cats.get(decl["cat"], []):
            if not scope_hit(f, decl.get("scope")):
                continue
            key = (decl["cat"], f.src, f.line, f.form, f.raw, f.num)
            if key in seen:
                continue
            seen.add(key)
            out.append((idx, str(decl.get("batch")), str(decl["cat"]), f))
    return out


# ── 报告 ──────────────────────────────────────────────────────────────────
def print_report(repo: pathlib.Path, pinned: str, short: str, data: dict,
                  red_set: set[str], strict: bool, report: bool,
                  limit: int, drift: bool) -> None:
    forms = data["forms"]
    findings = data["findings"]
    surface = data["surface"]
    tracked = data["tracked"]

    print("=== XF 跨文档引用锚点 · **分批收口**档（整类只登记 · 已上线批次按范围判红）===")
    print("口径：出现次数（每一处引用算一次）· 命中行数 · 唯一目标对数")
    print("时点：commit %s（%s）· 内容取自**该 commit 的 git 对象**（不是工作树）"
          % (pinned, short))
    print("范围：该 commit 的跟踪文件集 %d 个 · 扫描面（%s）%d 个"
          % (len(tracked), "/".join(sorted(SCAN_EXT)), len(surface)))
    print("      （扫描面已排除门禁自身与反例自测 %d 个文件 ⇒ 门禁不自指）"
          % len(SELF_FILES))
    print("")

    print("── 一、书写形态枚举（逐形态三口径）──")
    print("-" * 96)
    print("%-12s %-34s %-8s %10s %10s %12s %8s"
          % ("形态ID", "形态", "W22别名", "出现次数", "命中行数", "唯一目标对数", "涉及文件"))
    for fid, name, alias in FORMS:
        st = forms.get(fid)
        if st is None:
            continue
        if fid == "F11":
            print("%-12s %-34s %-8s %10d %10s %12s %8d"
                  % (fid, name, alias, st.occ, "—", "—", len(st.files)))
            continue
        if fid in ("F10p", "F11p"):
            print("%-12s %-34s %-8s %10d %10s %12d %8d"
                  % (fid, name, alias, st.occ, "—", len(st.pairs), len(st.files)))
            continue
        print("%-12s %-34s %-8s %10d %10d %12d %8d"
              % (fid, name, alias, st.occ, len(st.linekeys), len(st.pairs), len(st.files)))
    print("")

    # ── 目标类别 / 跨文档分布（F1 基）────────────────────────────────
    f1rows = [r for r in data["rows"] if r["form"] == "F1"]
    if report:
        print("── 二、path:line 的目标类别分布（出现次数 / 唯一目标对 / 涉及文件）──")
        byclass = collections.defaultdict(list)
        for r in f1rows:
            byclass[r["tclass"]].append(r)
        for k in sorted(byclass, key=lambda k: -len(byclass[k])):
            rs = byclass[k]
            print("%-12s %12d %12d %10d"
                  % (k, len(rs),
                     len(set((r["target"], r["num"]) for r in rs if r["target"])),
                     len(set(r["src"] for r in rs))))
        print("")
        cc = collections.Counter(r["cross"] for r in f1rows)
        print("跨文档 cross = %d · 同文档 self = %d · 解析不出 unresolved = %d"
              % (cc["cross"], cc["self"], cc["unresolved"]))
        print("")

    print("── 三、判据判定（**默认只登记不判红**）──")
    print("-" * 96)
    print("⚠ **判据按扫描基数分基统计**：W22 的门禁读数是 **F1 基**（path:line）")
    print("  ⇒ **F1 基逐项可比**；F2 基是 W22 普查量具的覆盖缺口（S1）⇒ 本工具补齐。")
    print("  ⚠ **URL 前缀按 W22 同口径计入 path:line**（`PATHLINE` 的路径字符类含 `/`）"
          "⇒ 真树实测命中 **0 处**；将来若出现会落在 X001 ⇒ **只登记说明，不改**分类口径"
          "（改口径会断掉与 W22 的逐处可比性）。")
    cats = collections.defaultdict(list)
    for f in findings:
        cats[f.cat].append(f)
    by_base = collections.defaultdict(lambda: collections.defaultdict(list))
    for f in findings:
        by_base[f.base][f.cat].append(f)
    ambig_by_base = collections.Counter(b for _r, _a, b in data["ambig_rows"])

    for base in (BASE_F1, BASE_F2):
        bcats = by_base.get(base, {})
        if not bcats and not ambig_by_base.get(base):
            continue
        print("")
        print("  【%s】" % BASE_NAMES[base])
        print("%-10s %-14s %10s %10s %12s"
              % ("判据", "名称", "处数", "审计轨面", "默认动作"))
        for cat in ("X001", "X002", "X003", "X006", "X004", "NOBLAME",
                    "WORKSPACE", "NOFILE"):
            fs = bcats.get(cat, [])
            if not fs:
                continue
            prot_n = sum(1 for f in fs if f.src in PROTECTED_FILES)
            act = cat_action(cat, red_set)
            print("%-10s %-14s %10d %10d %12s"
                  % (cat, CATEGORY_NAMES.get(cat, cat), len(fs), prot_n, act))
        n_amb = ambig_by_base.get(base, 0)
        if n_amb:
            print("%-10s %-14s %10d %10s %12s"
                  % ("AMBIG", CATEGORY_NAMES["AMBIG"], n_amb, "—",
                     cat_action("AMBIG", red_set)))
        hist = sum(1 for f in findings if f.protect == "P2" and f.base == base)
        p1 = sum(1 for f in findings if f.protect == "P1" and f.base == base)
        p3 = sum(1 for f in findings if f.protect == "P3" and f.base == base)
        print("%-10s %-14s %10d %10s %12s"
              % ("HISTORICAL", CATEGORY_NAMES["HISTORICAL"], hist, "—",
                 cat_action("HISTORICAL", red_set)))
        print("  · D 轴保护面：P1 = %d · P2 = %d · P3 = %d" % (p1, hist, p3))
    # ── 三之二：判据登记（**逐类显式声明** · 工具只读声明、不猜）──────────
    scoped = scoped_hits(data)
    scoped_by_cat = collections.Counter(c for _i, _b, c, _f in scoped)
    scoped_by_batch = collections.Counter(b for _i, b, _c, _f in scoped)
    scoped_by_row = collections.Counter(i for i, _b, _c, _f in scoped)
    print("")
    print("── 三之二、判据登记（**逐类显式声明** · 工具只读声明、不猜）──")
    print("-" * 96)
    print("%-10s %-14s %-6s %-9s %-34s %10s"
          % ("判据", "名称", "上线", "批次", "判红范围", "本范围命中"))
    for idx, decl in enumerate(CATEGORY_DECLARATIONS):
        cat = str(decl["cat"])
        hard = bool(decl.get("hard"))
        always = cat in SELF_CHECK_CATEGORIES
        sc_txt = scope_text(decl.get("scope")) if hard else "（未上线 ⇒ 只登记）"
        n = scoped_by_row.get(idx, 0) if hard else 0
        print("%-10s %-14s %-6s %-9s %-34s %10s"
              % (cat, decl.get("name", cat), "是" if hard else "恒" if always else "否",
                 decl.get("batch") or "—",
                 "（前提守卫 · 恒判红）" if always else sc_txt,
                 "%d 处" % n if hard else "—"))
    print("  · 判据声明（每个类别自己声明 · 工具不猜）：")
    for decl in CATEGORY_DECLARATIONS:
        print("    %-10s %s" % (decl["cat"], decl.get("criterion", "")))
    print("  · 上线依据（实测 · 登记时）：")
    for decl in CATEGORY_DECLARATIONS:
        if not decl.get("hard"):
            continue
        print("    %-10s 批次 %s · %s"
              % (decl["cat"], decl.get("batch"), decl.get("evidence", "")))
    print("  ⚠ **同一类别可有多行声明**（不同范围）⇒ 同一处发现**只计一次**。")
    if scoped_by_batch:
        for b in sorted(scoped_by_batch):
            print("  ⚠ **已上线批次 %s 命中 %d 处** ⇒ 判红"
                  % (b, scoped_by_batch[b]))
    else:
        print("  · 已上线批次命中 = **0 处** ⇒ 本批不判红 ⇒ 真树仍绿")
    print("  ⚠ **未登记 / 未上线的类别保持旧行为**（只登记、不判红）⇒ 零放松。")
    hist = sum(1 for f in findings if f.protect == "P2")
    p1 = sum(1 for f in findings if f.protect == "P1")
    p3 = sum(1 for f in findings if f.protect == "P3")
    print("")
    print("── 四、D 轴保护面（**只登记 · 一个字不改**；跨基合计）──")
    print("-" * 96)
    print("  P1 台账裁定原文   = %d 处" % p1)
    print("  P2 文档自述时点   = %d 处（历史归档）" % hist)
    print("  P3 负责人路权     = %d 处（queue.json）" % p3)
    print("  审计轨三文件      = %d 处（按设计引用死引用 ⇒ 不判红）"
          % sum(1 for f in findings if f.src in PROTECTED_FILES))
    print("")

    # ── 明细 ─────────────────────────────────────────────────────────
    print("── 五、明细（**全部发现照常打印**；`--limit N` 可截断）──")
    order = ["X001", "X002", "X003", "X006", "X004", "NOBLAME", "WORKSPACE",
             "NOFILE"]
    ambig_fs = [Finding(src=r["src"], line=r["line"], form=r["form"], raw=r["raw"],
                         num=r["num"], target="", how="ambiguous", cross="unresolved",
                         container="", tclass="未解析", cat="AMBIG", base=b,
                         detail="同名多候选 %d：%s"
                                 % (len(amb), " | ".join(amb[:3])), protect="")
               for r, amb, b in data["ambig_rows"]]
    for base in (BASE_F1, BASE_F2, BASE_F2BARE):
        print("  【%s】" % BASE_NAMES[base])
        for cat in order:
            fs = [f for f in cats.get(cat, []) if f.base == base]
            if not fs:
                continue
            print("  [%s] %s · %d 处"
                  % (cat, CATEGORY_NAMES.get(cat, cat), len(fs)))
            shown = fs if limit <= 0 else fs[:limit]
            for f in shown:
                print("      %s:%d  ->  %s:%d  （%s）"
                      % (f.src, f.line, f.target or f.raw, f.num, f.detail))
            if len(shown) < len(fs):
                print("      …（其余 %d 处略；`--limit 0` 打印全部 / `--out-tsv` 落盘全部）"
                      % (len(fs) - len(shown)))
        afs = [f for f in ambig_fs if f.base == base]
        if afs:
            print("  [AMBIG] %s · %d 处"
                  % (CATEGORY_NAMES["AMBIG"], len(afs)))
            shown = afs if limit <= 0 else afs[:limit]
            for f in shown:
                print("      %s:%d  ->  %s:%d  （%s）"
                      % (f.src, f.line, f.target or f.raw, f.num, f.detail))
            if len(shown) < len(afs):
                print("      …（其余 %d 处略）" % (len(afs) - len(shown)))
    print("")

    # ── 汇总 ─────────────────────────────────────────────────────────
    print("── 六、汇总 ──")
    print("  扫描基数 F1（path:line 出现次数） = %d" % len(f1rows))
    print("  扫描基数 F2（路径 + 第N行 / 行N） = %d"
          % sum(1 for r in data["rows"] if r["form"] in ("F2a", "F2b")))
    print("  扫描基数 F2 裸（无路径行号）      = %d"
          % sum(1 for r in data["rows"] if r["form"] in ("F2c", "F2d")))
    for base in (BASE_F1, BASE_F2):
        bc = by_base.get(base, {})
        hard_b = sum(len(bc.get(c, [])) for c in ("X001", "X002", "X003", "X006"))
        soft_b = len(bc.get("X004", []))
        ws_b = len(bc.get("WORKSPACE", []))
        print("  【%s】硬判据合计 = %d%s · 软判据 X004 = %d"
              % (BASE_NAMES[base], hard_b,
                 ("（含工作区引用 %d ⇒ 同口径合计 %d）" % (ws_b, hard_b + ws_b))
                 if ws_b else "",
                 soft_b))
    hard = sum(len(cats.get(c, [])) for c in ("X001", "X002", "X003", "X006"))
    soft = len(cats.get("X004", []))
    print("  （跨基合计）硬判据 = %d · 软判据 X004 = %d" % (hard, soft))
    print("  补充登记类（AMBIG/WORKSPACE/NOFILE/HISTORICAL）= %d"
          % (len(ambig_fs) + len(cats.get("WORKSPACE", []))
             + len(cats.get("NOFILE", [])) + hist))
    print("")
    if not drift:
        print("  ⚠ **本档口径**：`--no-drift` 跳过了 X003（内容漂移）判定 ⇒")
        print("     ⇒ **X004（不可复现）与 X006（时点不可复现）的计数与全档不可比**")
        print("     ⇒（X003 的早退会截胡 X004/X006 ⇒ 跳过它 ⇒ 这两项被**放大**）")
        print("     ⇒ **不得用本档的 X004 / X006 计数估算待修量**（会高估）。")
    if scoped_by_batch:
        print("  **已上线批次**（分批收口 · 按声明范围判红）= %s"
              % " · ".join("%s %d 处" % (b, scoped_by_batch[b])
                           for b in sorted(scoped_by_batch)))
    else:
        live = sorted({str(d.get("batch")) for d in CATEGORY_DECLARATIONS
                       if d.get("hard")})
        print("  **已上线批次**（分批收口 · 按声明范围判红）= %s · 本批命中 = 0 处"
              % (" · ".join(live) if live else "（无）"))
    if red_set:
        print("  **内容**判红集合 = {%s}（`--strict` + **显式**登记）" % ", ".join(sorted(red_set)))
    else:
        print("  **内容**判红集合 = ∅（**整类**判红为空 ⇒ 第一批「只登记不判红」承诺保留；"
              "**范围判红**见上方「已上线批次」）")
        print("  （前提守卫 **X005**「门禁失明」**单列**：扫描基数 0 ⇒ 恒判红；"
              "**不是**内容判据 ⇒ 真树实测基数 6290 ⇒ 不触发）")
    print("  时点可钉 ⇒ 改前/改后可比读数：同一 `--commit` 下读数**逐字相同**；")
    print("  改后复核 = `--commit <新 commit>` 再跑一次（两轮 TSV 逐行 diff）。")


def run(repo: pathlib.Path, commit: str, strict: bool, red_cats, report: bool,
        limit: int, drift: bool, out_tsv: str | None, quiet: bool = False,
        jobs: int = 4, git_dir: str | None = None) -> int:
    git = Git(repo, git_dir)
    pinned = git.run("rev-parse", commit).strip()
    if not pinned:
        print("xref_anchor: **前提缺失** ⇒ commit %r 解析不出 ⇒ 门禁失明 ⇒ 判红"
              % commit)
        return 1
    short = pinned[:12]

    red_set: set[str] = set(REGISTERED_RED_CATEGORIES)
    if red_cats:
        red_set.update(red_cats)
    if not strict and red_set:
        # 命令行显式指定的类别**本身就是**显式判红声明 ⇒ 无需再给 --strict
        pass

    data = scan(repo, pinned, drift=drift, limit=limit, jobs=jobs, git_dir=git_dir)
    if not quiet:
        print_report(repo, pinned, short, data, red_set, strict, report, limit, drift)

    # ── 判红判定 ────────────────────────────────────────────────────
    cats = collections.defaultdict(list)
    for f in data["findings"]:
        cats[f.cat].append(f)
    red_hits = {}
    for c in sorted(red_set):
        for f in cats.get(c, []):
            red_hits.setdefault(c, collections.Counter())[f.base] += 1
    # 机制二：**已上线批次**（按声明范围判红）
    scoped = scoped_hits(data)
    scoped_hits_by_cat = collections.defaultdict(collections.Counter)
    scoped_hits_by_batch = collections.defaultdict(collections.Counter)
    for _i, b, c, f in scoped:
        scoped_hits_by_cat[c][f.base] += 1
        scoped_hits_by_batch[b][f.base] += 1
    blind = []
    if not data["tracked"]:
        blind.append("跟踪文件集基数 0")
    if not data["surface"]:
        blind.append("扫描面基数 0")
    f1n = sum(1 for r in data["rows"] if r["form"] == "F1")
    if f1n == 0:
        blind.append("path:line 扫描基数 0")
    for b in blind:
        print("  [X005] 门禁失明：%s ⇒ 判红" % b)

    if out_tsv:
        cols = ["src", "line", "form", "raw", "num", "target", "how", "cross",
                "container", "tclass"]
        p = pathlib.Path(out_tsv)
        p.parent.mkdir(parents=True, exist_ok=True)
        with open(p, "w", encoding="utf-8", newline="\n") as fh:
            fh.write("\t".join(cols) + "\n")
            for r in sorted(data["rows"], key=lambda r: (r["src"], r["line"], r["form"])):
                fh.write("\t".join(str(r.get(c, "")) for c in cols) + "\n")
        print("  [落盘] %s（%d 行明细）" % (out_tsv, len(data["rows"])))

    if blind:
        print("xref_anchor: **判红**（X005 门禁失明）")
        return 1
    if red_hits:
        parts = []
        for c, per_base in red_hits.items():
            detail = " · ".join("%s %d 处" % (BASE_NAMES[b].split(" · ")[0], n)
                                for b, n in sorted(per_base.items()))
            parts.append("%s %d 处（%s）" % (c, sum(per_base.values()), detail))
        print("xref_anchor: **判红**（登记类别命中：%s）" % "；".join(parts))
        return 1
    if scoped_hits_by_cat:
        parts = []
        for c in sorted(scoped_hits_by_cat):
            per_base = scoped_hits_by_cat[c]
            detail = " · ".join("%s %d 处" % (BASE_NAMES[b].split(" · ")[0], n)
                                for b, n in sorted(per_base.items()))
            parts.append("%s %d 处（%s）" % (c, sum(per_base.values()), detail))
        batch_txt = " · ".join(
            "%s 命中 %d 处" % (b, sum(scoped_hits_by_batch[b].values()))
            for b in sorted(scoped_hits_by_batch))
        print("xref_anchor: **判红**（已上线批次：%s ⇒ %s）"
              % (batch_txt, "；".join(parts)))
        return 1
    live = sorted({str(d.get("batch")) for d in CATEGORY_DECLARATIONS
                   if d.get("hard")})
    print("xref_anchor: 一致（**只登记不判红**档 · 判红集合 = %s）"
          % ("∅" if not red_set else "{" + ", ".join(sorted(red_set)) + "}"))
    if live:
        print("  （已上线批次 %s · 本批范围命中 = 0 处 ⇒ 不判红；"
              "**整类**判红集合仍为 ∅）" % " · ".join(live))
    return 0


# ── 量具自检（阳性对照 + 阴性对照）────────────────────────────────────────
def _write(path: pathlib.Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def _git(repo: pathlib.Path, *args: str) -> None:
    subprocess.run(["git", "-C", str(repo)] + list(args), check=True,
                   capture_output=True)


def selftest() -> int:
    """量具自检：**阳性对照**（已知答案必须复现）+ **阴性对照**（不该命中必须不命中）。

    ⚠ 沙箱只落**系统临时目录**；工具一律用**主树那份**（不在副本里跑副本旧版）。
    """
    import shutil
    import tempfile

    failures = 0
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_xref_anchor_"))
    try:
        base = tmp / "repo"
        base.mkdir(parents=True, exist_ok=True)
        _git(base, "init", "-q")
        _git(base, "config", "user.email", "selftest@xf.local")
        _git(base, "config", "user.name", "xf selftest")
        status = base / "include" / "XF" / "Core" / "Status.h"
        _write(status, "".join("line %d\n" % k for k in range(1, 10)))
        _write(base / "docs" / "ok.md",
               "正控：`include/XF/Core/Status.h:6` 指向真实行。\n")
        _write(base / "docs" / "missing.md",
               "负控：`include/XF/Core/__NoSuch__.h:3` 目标不存在。\n")
        _write(base / "docs" / "oob.md",
               "负控：`include/XF/Core/Status.h:999` 行号越界。\n")
        _write(base / "docs" / "bare.md",
               "裸行号：见第 7 行；另见行 4。\n")
        _write(base / "docs" / "di.md",
               "第 N 行形态：`include/XF/Core/Status.h` 的第 2 行。\n")
        _write(base / "docs" / "workspace.md",
               "工作区：`build/tmp/gen.h:3`。\n")
        _write(base / "docs" / "negative.md",
               "本段不含任何跨文档引用。版本 1.2.3 · 日期 2026-10-22 · "
               "错误码 XF_BAD_PARAM。\n")
        _write(base / "docs" / "dup_a" / "Same.h", "x\n")
        _write(base / "docs" / "dup_b" / "Same.h", "y\n")
        _write(base / "docs" / "ambig.md", "同名多候选：`Same.h:1`。\n")
        _git(base, "add", "-A")
        _git(base, "commit", "-q", "-m", "selftest fixture")

        def sweep(tree: pathlib.Path, label: str):
            argv = sys.argv
            sys.argv = ["xref_anchor.py", "--root", str(tree), "--commit", "HEAD",
                        "--limit", "0"]
            try:
                import io
                import contextlib
                with contextlib.redirect_stdout(io.StringIO()):
                    code = run(tree, "HEAD", False, [], False, 0, True, None,
                               quiet=True)
            finally:
                sys.argv = argv
            return code

        # ── 阶段 1：未变异 ────────────────────────────────────────────
        data = scan(base, _run(["git", "rev-parse", "HEAD"], str(base)).strip(),
                    drift=True)
        cats = collections.defaultdict(list)
        for f in data["findings"]:
            cats[f.cat].append(f)

        def cnt(cat: str) -> int:
            return len(cats.get(cat, []))

        def srcs(cat: str) -> set[str]:
            return set(f.src for f in cats.get(cat, []))

        print("=== 量具自检（阳性对照 + 阴性对照）===")
        print("阶段 1（未变异）：扫描基数 = %d"
              % sum(1 for r in data["rows"] if r["form"] == "F1"))
        exp = [
            ("X001 悬空目标命中", cnt("X001") >= 1, cnt("X001")),
            ("X001 命中的是 missing.md", "docs/missing.md" in srcs("X001"),
             sorted(srcs("X001"))),
            ("X002 行号越界命中", cnt("X002") == 1, cnt("X002")),
            ("X002 命中的是 oob.md", srcs("X002") == {"docs/oob.md"}, sorted(srcs("X002"))),
            ("X003 未变异时不得命中", cnt("X003") == 0, cnt("X003")),
            ("WORKSPACE 工作区引用命中", cnt("WORKSPACE") >= 1, cnt("WORKSPACE")),
            ("NOFILE 无文件（裸行号）命中", cnt("NOFILE") >= 1, cnt("NOFILE")),
            ("X004 无时点登记命中", cnt("X004") >= 1, cnt("X004")),
            ("F2c 裸「第 N 行」命中", sum(1 for r in data["rows"] if r["form"] == "F2c") >= 1,
             sum(1 for r in data["rows"] if r["form"] == "F2c")),
            ("F2d 裸「行 N」命中", sum(1 for r in data["rows"] if r["form"] == "F2d") >= 1,
             sum(1 for r in data["rows"] if r["form"] == "F2d")),
            ("F2a 路径 + 第 N 行命中",
             sum(1 for r in data["rows"] if r["form"] == "F2a") >= 1,
             sum(1 for r in data["rows"] if r["form"] == "F2a")),
            ("AMBIG 同名多候选命中", len(data["ambig_rows"]) >= 1,
             len(data["ambig_rows"])),
        ]
        for name, ok, got in exp:
            print("  %s %-32s 实测 = %s" % ("✔" if ok else "✘", name, got))
            if not ok:
                failures += 1

        # ── 阴性对照：不该命中的输入必须不命中 ────────────────────────
        neg_src = "docs/negative.md"
        neg_hits = [f for f in data["findings"] if f.src == neg_src]
        neg_f1 = [r for r in data["rows"] if r["src"] == neg_src and r["form"] == "F1"]
        neg_f2 = [r for r in data["rows"] if r["src"] == neg_src
                  and r["form"] in ("F2a", "F2b", "F2c", "F2d")]
        print("阶段 1 阴性对照（%s）：" % neg_src)
        print("  路径:行号 命中 = %d（期望 0）" % len(neg_f1))
        print("  行号类形态命中 = %d（期望 0）" % len(neg_f2))
        print("  判据命中 = %d（期望 0）" % len(neg_hits))
        if neg_f1 or neg_f2 or neg_hits:
            failures += 1
            print("  ✘ 阴性对照失败")

        # ── 阶段 2：变异（目标头顶部插入 3 行）⇒ X003 应当场命中 ──────
        text = status.read_text(encoding="utf-8")
        _write(status, "ins 1\nins 2\nins 3\n" + text)
        _git(base, "add", "-A")
        _git(base, "commit", "-q", "-m", "mutate target head")
        data2 = scan(base, _run(["git", "rev-parse", "HEAD"], str(base)).strip(),
                     drift=True)
        cats2 = collections.defaultdict(list)
        for f in data2["findings"]:
            cats2[f.cat].append(f)
        drift_n = len(cats2.get("X003", []))
        print("阶段 2（目标头顶部插入 3 行）：X003 命中 = %d（期望 >= 1）" % drift_n)
        if drift_n < 1:
            failures += 1
            print("  ✘ 变异对照失败（门禁没响 ⇒ 假绿）")

        # ── 阶段 3：判红档只让**登记在案的类别**判红 ──────────────────
        code = run(base, "HEAD", True, ["X002"], False, 0, True, None, quiet=True)
        print("阶段 3（--strict --red-cat X002）：rc = %d（期望 1）" % code)
        if code != 1:
            failures += 1
        code = run(base, "HEAD", True, [], False, 0, True, None, quiet=True)
        print("阶段 3b（--strict · 判红集合为空）：rc = %d（期望 0）" % code)
        if code != 0:
            failures += 1
        code = run(base, "HEAD", False, [], False, 0, True, None, quiet=True)
        print("阶段 3c（默认档 · 无 --strict）：rc = %d（期望 0）" % code)
        if code != 0:
            failures += 1

        # ── 阶段 4：**已上线批次**的范围正控 / 阴控（证明有牙齿且不误报）──
        # ⚠ **注入样本与参照物必须避开「被跳过 / 已裁决」的状态**：沙箱里
        #   不含台账（P1）、不自述基线（P2）、不含 queue.json（P3）、不含
        #   审计轨三文件 ⇒ 否则正控会被保护面静默跳过（阳性对照失效）。
        ctrl = tmp / "ctrl"
        ctrl.mkdir(parents=True, exist_ok=True)
        _git(ctrl, "init", "-q")
        _git(ctrl, "config", "user.email", "selftest@xf.local")
        _git(ctrl, "config", "user.name", "xf selftest")
        _write(ctrl / "txt" / "XF" / "01_sample_canon.md",
               "".join("canon line %d\n" % k for k in range(1, 6)))
        _write(ctrl / "include" / "XF" / "Core" / "Status.h",
               "".join("line %d\n" % k for k in range(1, 10)))
        _write(ctrl / "docs" / "ctrl_pos.md",
               "正控：`txt/XF/01_sample_canon.md:9999` 越界（目标在正本 ⇒ 在批次范围内）。\n")
        _write(ctrl / "docs" / "ctrl_neg.md",
               "阴控：`include/XF/Core/Status.h:999` 越界（目标非正本 ⇒ 不在批次范围内）。\n")
        _write(ctrl / "docs" / "ctrl_ok.md",
               "正控：`txt/XF/01_sample_canon.md:2` 指向正本真实行。\n")
        _git(ctrl, "add", "-A")
        _git(ctrl, "commit", "-q", "-m", "batch scope fixture")
        cdata = scan(ctrl, _run(["git", "rev-parse", "HEAD"], str(ctrl)).strip(),
                     drift=True)
        cscoped = scoped_hits(cdata)
        cbycat = collect_by_cat(cdata)
        pos = [x for x in cscoped if x[3].src == "docs/ctrl_pos.md"]
        neg = [x for x in cscoped if x[3].src == "docs/ctrl_neg.md"]
        okh = [x for x in cscoped if x[3].src == "docs/ctrl_ok.md"]
        neg_reg = [f for f in cbycat.get("X002", []) if f.src == "docs/ctrl_neg.md"]
        print("阶段 4（已上线批次的范围正控 / 阴控）：")
        print("  正控（目标在正本 · 越界）：批次命中 = %d 处（期望 >= 1）" % len(pos))
        if not pos:
            failures += 1
            print("  ✘ 正控失败（已上线批次没响 ⇒ 假绿）")
        print("  阴控（目标非正本 · 越界）：批次命中 = %d 处（期望 0）" % len(neg))
        if neg:
            failures += 1
            print("  ✘ 阴控失败（本批误报 ⇒ 范围过宽）")
        print("  阴控仍被**整类**判据登记：X002 = %d 处（期望 1 ⇒ 只登记、不判红）"
              % len(neg_reg))
        if len(neg_reg) != 1:
            failures += 1
        print("  正控有效引用（正本真实行）：批次命中 = %d 处（期望 0）" % len(okh))
        if okh:
            failures += 1
        code_pos = sweep(ctrl, "pos")
        print("  默认档（含正控）：rc = %d（期望 1）" % code_pos)
        if code_pos != 1:
            failures += 1
        ctrl2 = tmp / "ctrl_neg_only"
        shutil.copytree(ctrl, ctrl2)
        os.remove(ctrl2 / "docs" / "ctrl_pos.md")
        _git(ctrl2, "add", "-A")
        _git(ctrl2, "commit", "-q", "-m", "drop positive control")
        code_neg = sweep(ctrl2, "neg")
        print("  默认档（仅阴控 + 有效引用）：rc = %d（期望 0）" % code_neg)
        if code_neg != 0:
            failures += 1

        # ── 阶段 5：**代码面批次**（XAR-B06/B07/B08）的正控 / 阴控 ────────
        #   范围 = **引用方** ∈ 代码面（公共头 `include/XF/**` + 实现 `src/**`）
        #   正控：代码面里放**坏的**引用（悬空 / 越界 / 时点不可复现）⇒ 必须判红
        #   阴控：① 代码面里放**合规**引用（含合法时点）⇒ **零发现**
        #         ② **非代码面**（`docs/`）里放**坏的**引用 ⇒ 只登记、不判红
        # ⚠ **注入样本避开全部被跳过 / 已裁决的状态**：沙箱不含台账（P1）、
        #   不自述基线（P2）、不含 `queue.json`（P3）、不含审计轨三文件
        #   ⇒ 正控不会被保护面静默跳过（阳性对照失效的已知坑）。
        code = tmp / "ctrl_codeface"
        code.mkdir(parents=True, exist_ok=True)
        _git(code, "init", "-q")
        _git(code, "config", "user.email", "selftest@xf.local")
        _git(code, "config", "user.name", "xf selftest")
        _write(code / "include" / "XF" / "Core" / "Status.h",
               "".join("line %d\n" % k for k in range(1, 10)))
        _write(code / "include" / "XF" / "Core" / "BrokenRef.h",
               "坏引用（正控 · 三类各一）：\n"
               "  悬空：`include/XF/Core/__NoSuch__.h:3`\n"
               "  越界：`include/XF/Core/Status.h:999`\n"
               "  时点：`include/XF/Core/Status.h:3` @ commit "
               "deadbeefdeadbeefdeadbeefdeadbeefdeadbeef\n")
        _write(code / "docs" / "ctrl_evidence_oob.md",
               "非代码面的坏引用（阴控 · 只登记）："
               "`include/XF/Core/Status.h:999`\n")
        _write(code / "src" / "Foo" / "Foo.cpp",
               "合规引用（阴控）：见 `include/XF/Core/Status.h:3`\n")
        _git(code, "add", "-A")
        _git(code, "commit", "-q", "-m", "codeface fixture")
        sha_a = _run(["git", "rev-parse", "HEAD"], str(code)).strip()
        # 第二步：给合规引用补上**合法时点**（= 上一 commit 的 sha）
        #   ⇒ 不越界、目标可解引用、时点可复现 ⇒ 连 X004 都没有 ⇒ 真正的零发现
        _write(code / "src" / "Foo" / "Foo.cpp",
               "合规引用（阴控）：见 `include/XF/Core/Status.h:3` @ commit %s\n"
               % sha_a)
        _git(code, "add", "-A")
        _git(code, "commit", "-q", "-m", "codeface fixture with timepoint")
        cdata2 = scan(code, _run(["git", "rev-parse", "HEAD"], str(code)).strip(),
                      drift=True)
        cscoped2 = scoped_hits(cdata2)
        cbycat2 = collect_by_cat(cdata2)
        by_batch = collections.Counter(b for _i, b, _c, _f in cscoped2)
        print("阶段 5（代码面批次 XAR-B06/B07/B08 的正控 / 阴控）：")
        for batch_id, cat in (("XAR-B06", "X001"), ("XAR-B07", "X002"),
                              ("XAR-B08", "X006")):
            n = by_batch.get(batch_id, 0)
            print("  正控（代码面坏引用 · %s / %s）：批次命中 = %d 处（期望 >= 1）"
                  % (cat, batch_id, n))
            if n < 1:
                failures += 1
                print("  ✘ 正控失败（%s 没响 ⇒ 假绿）" % batch_id)
        okfs = [f for f in cdata2["findings"] if f.src == "src/Foo/Foo.cpp"]
        print("  阴控（代码面合规引用）：发现 = %d 处（期望 0）" % len(okfs))
        if okfs:
            failures += 1
            print("  ✘ 阴控失败（合规引用被误报 ⇒ 范围过宽）")
        negreg = [f for f in cbycat2.get("X002", [])
                  if f.src == "docs/ctrl_evidence_oob.md"]
        negscoped = [x for x in cscoped2
                     if x[3].src == "docs/ctrl_evidence_oob.md"]
        print("  阴控（非代码面越界）：整类登记 = %d 处（期望 1）· "
              "批次命中 = %d 处（期望 0）" % (len(negreg), len(negscoped)))
        if len(negreg) != 1 or negscoped:
            failures += 1
            print("  ✘ 阴控失败（非代码面的坏引用不该进代码面批次）")
        code_pos2 = sweep(code, "codeface pos")
        print("  默认档（含代码面正控）：rc = %d（期望 1）" % code_pos2)
        if code_pos2 != 1:
            failures += 1
        code_neg2 = tmp / "ctrl_codeface_neg"
        shutil.copytree(code, code_neg2)
        os.remove(code_neg2 / "include" / "XF" / "Core" / "BrokenRef.h")
        _git(code_neg2, "add", "-A")
        _git(code_neg2, "commit", "-q", "-m", "drop codeface positive controls")
        code_neg2_rc = sweep(code_neg2, "codeface neg")
        print("  默认档（仅合规引用 + 非代码面坏引用）：rc = %d（期望 0）"
              % code_neg2_rc)
        if code_neg2_rc != 0:
            failures += 1
        asserts = len(exp) + 5 + 6 + 7
    finally:
        import shutil
        shutil.rmtree(tmp, ignore_errors=True)

    print("selftest: 断言 %d 项，失败 %d 项" % (asserts, failures))
    return 1 if failures else 0


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF 跨文档引用锚点普查门禁（**分批收口**档）",
        epilog=("判红须显式（**三条路径**，都可在源码/命令行审计）：\n"
                "  ① 源码内 REGISTERED_RED_CATEGORIES 登记类别（**整类**判红 · 本档为空）；\n"
                "  ② 源码内 CATEGORY_DECLARATIONS 登记行 hard=True（**按该行声明的\n"
                "     范围**判红 · 已上线批次见报告「三之二」）；\n"
                "  ③ 命令行 --red-cat <类别>（**整类** · 一次性 · 可重复）。\n"
                "未登记的类别只登记、不判红 ⇒ 默认档 rc=0（除 X005 失明）。\n"
                "可复现：读数取自 --commit 钉住 commit 的 git 对象 ⇒ 与工作树无关。"))
    ap.add_argument("--root", default=".", help="仓库根（默认当前目录）")
    ap.add_argument("--commit", default="HEAD", help="钉住的 commit（时点）")
    ap.add_argument("--pin", dest="commit", help="--commit 的别名")
    ap.add_argument("--strict", action="store_true",
                    help="对**登记在案的类别**判红（登记集合默认为空 ⇒ 仍 rc=0）")
    ap.add_argument("--red-cat", dest="red_cats", action="append", default=[],
                    help="**显式**把某类别纳入判红集合（可重复）")
    ap.add_argument("--selftest", action="store_true", help="量具自检（阳性 + 阴性对照）")
    ap.add_argument("--report", action="store_true", help="附加明细（目标类别分布等）")
    ap.add_argument("--limit", type=int, default=0,
                    help="每个类别打印的明细条数上限（0 = 全部，默认）")
    ap.add_argument("--out-tsv", default=None, help="把逐条明细落盘为 TSV")
    ap.add_argument("--no-drift", action="store_true", help="跳过内容漂移判定（X003）")
    ap.add_argument("--jobs", type=int, default=4,
                    help="blame 并发度（默认 4；单文件 blame 实测 ~15 秒 ⇒ 必须并行）")
    ap.add_argument("--git-dir", default=None,
                    help="用**另一个 git 目录**取对象（如本地 ext4 上的 .git 镜像）"
                         "⇒ 读数逐字相同、但快 40 倍")
    args = ap.parse_args()

    if args.selftest:
        return selftest()

    repo = pathlib.Path(args.root).resolve()
    return run(repo, args.commit, args.strict, args.red_cats, args.report,
               args.limit, not args.no_drift, args.out_tsv,
               jobs=args.jobs, git_dir=args.git_dir)


if __name__ == "__main__":
    sys.exit(main())
