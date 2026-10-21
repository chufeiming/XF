#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/failmatrix.py
#  模块:   tools / gate（G14 失败矩阵对账门禁）
#  职责:   把公共头的「入口失败矩阵」与 `Core/Status.h` 的段内状态码表**双向
#          对账**：① 矩阵里的每个码都必须能在公共状态面查到（查不到 ⇒ 判红：
#             调用方按它写 `switch` 会落进 `default`，错误被静默吞掉）；
#          ② 状态码表里的码是否都被矩阵引用（只告警）；③ 实现返回的码是否
#             落在其公共头的矩阵里（只告警）；④ **矩阵列了码、而实现该入口的
#             文件从不返回它**（只告警 ⇒ **反向落差**；裁定 137 登记待办
#             `GATE-W004-REVERSE-GAP`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这道门禁**（ADR-0028 的立法理由）：XF 的状态码与数值失败
#      严格分离，每个公共入口都有一张「失败矩阵」表，声明该入口可能返回哪些
#      失败码。矩阵与状态码表会**各自漂移**：
#        · 头里写了一个码，但 `Core/Status.h` 里**没有** ⇒ 调用方按头写的
#          `switch` 落进 `default`，错误被**静默吞掉**；
#        · 实现改了返回码，但矩阵没同步 ⇒ 调用方捕不到。
#      对账成本随入口数**线性增长** ⇒ 必须机器化，否则人工对账必然漏项。
#      **本项目已因此出过真实事故**：`Oper.h` 的失败矩阵**双层**漏写
#      `XF_STALE_HANDLE` 与 `XF_NOT_IMPLEMENTED`（逐入口 `@return` 与汇总表
#      **都**漏了），而实现实际会返回它们 ⇒ 靠人工复核对账才发现（D-08 裁定 30）。
#
#      **公共状态面的定义（判红的唯一依据）**：一个码算「存在」当且仅当它在
#        ① `Core/Status.h` 的段内码表里，或 ② 某个公共头里以
#           `XF_MAKE_STATUS(...)` 形式**就地**定义过。
#      ① 是登记表（单一真相源），② 是「已定义但未归档」的中间态。两者都收，
#      是为了**不把"没归档"误判成"不存在"**（后者是假红；假红会让门禁被整体
#      忽略 ⇒ `24 篇 §8`）。未归档本身单列为 W001 告警，由负责人裁定归档。
#
#      **短名与全名都要认**：公共头里既写 `XF_BAD_PARAM`（全名）也写
#      `BAD_PARAM` / `LINALG_SHAPE`（短名：去掉 `XF_` 前缀，可再省掉段名）。
#      ⇒ 短名的候选集 = {`XF_`+短名} ∪ {以 `_`+短名 结尾的码}。候选多于一个
#      时用**本头上下文**（该头正文里出现过的全名）消歧；仍多于一个 ⇒ F002
#      判红（读者无从知道是哪一个码，与悬空码同属"读头读不出契约"）。
#
#      **只告警不判红的四条**（做成判红就会变成"永远红的规则"，是本项目明令
#      禁止的假绿/假红形态）：
#        · W002 段内码未被任何矩阵引用 —— 段内**预留码**是正常的（为未来能力
#          预留的序号），不是缺陷；
#        · W003 实现返回的码不在对应头的矩阵里 —— 实现可能返回公共面未暴露的
#          内部码（层内接缝），不是公共契约的破缺；
#        · W001 码未归档进 Status.h —— 是**登记漂移**，不是悬空码；
#        · W005 矩阵列的码在实现里**从不返回** —— 「前瞻性承诺」（头先承诺、
#          落地判据后补）是**合法状态**（裁定 137 登记的 `XF_SOLVER_NO_STEP`
#          即此形态）⇒ 默认判红会把合法态变成缺陷 ⇒ **只告警**；已登记为
#          「前瞻性承诺」的码（`PROMISED` 表）落「登记」栏（照常打印、单列
#          计数、`--strict` 判红、删行即恢复为普通告警）。
#
#      **登记机制（登记 ≠ 豁免）**：短名别名登记表 `ALIASES`（本文件内）把
#      **公共状态面上不存在**的短名显式登记成「按某个全名解释」，并**每次运行
#      照常打印**、汇总里单列计数、`--strict` 可令其判红、**删掉登记行即恢复
#      判红**（判据在表里，不在代码里）。⇒ 登记是**待裁项**，不是已批准的豁免。
#      ⚠ **当前登记表为空（0 项）**：唯一那条登记（短名 `NOT_IMPL` ⇒
#      `XF_NOT_IMPLEMENTED`）已于 2026-10-20 **消零** —— 26 个公共头的失败矩阵
#      已改写为 `NOT_IMPLEMENTED`（全仓孤立短名 `NOT_IMPL` 归零）⇒ 登记行随之
#      删除 ⇒ 门禁以**零登记**的干净状态运行，输出不再被 156 行登记淹没。
#      ⇒ 今后矩阵里若再出现 `NOT_IMPL`，本门禁按**悬空码 F001 判红**（不再有
#      任何登记把它吞掉）—— 这正是「消零」要买到的效果。
#
#      **段内预留码登记（`RESERVED` 表）——让「有意保留」与「待处理」分开**：
#        W002（段内码未被任何矩阵引用）里有一部分是**有意保留的段内预留码**
#        （为未来能力预留的序号），**不是缺陷**；但它们与「真该补矩阵」的告警
#        混在同一堆里 ⇒ 每次刷屏后被整体忽略（裁定 37 ⑥：「告警不落档 =
#        没人管」）。`RESERVED` 表把这类码**显式登记**成「有意保留」⇒ 纪律
#        与本文件 `ALIASES` 同款：
#          · **照常打印**（登记 ≠ 豁免 ⇒ 不许静默放过）；
#          · 汇总里**单列计数**（`登记 N 处（别名 A 项、预留 R 项）`）；
#          · `--strict` **判红**（登记项不得被吞掉）；
#          · **删掉登记行 ⇒ 该码立即退回 W002 告警**（`--strict` 下即判红 ⇒
#            原判红行为一字恢复）—— 判据在表里，不在代码里。
#        ⚠ **只登记、不改判据**：W002 的判定条件**一字未动**（该码仍按 W002
#          出发现），本表只决定它**落在汇总的哪一栏**（告警栏 vs 登记栏）。
#        ⚠ **与 `ALIASES` 的分工**：`ALIASES` 服务「公共面上**不存在**的短名」
#          （F001 悬空码的登记）；本表服务「**真实存在**于登记表、但**有意不被
#          任何矩阵引用**的段内预留码」（W002 的登记）⇒ 两表键形态不重叠，
#          登记一条不会误吞另一条规则的发现。
#        立法依据：D-10 篇 **裁定 37 ④**；C 类各条的清单与消零条件见
#        `docs/DEFECTS/evidence/g14_warning_ledger.md` §3.3。
#
#      **「失效行」判定（rev7 · 由**登记行自声明**，工具**不猜**）**：
#        `RESERVED` 的每一行必须在**值文本的开头**声明它的**消零条件类型**
#        （固定前缀 `消零条件=<类别> | `）⇒ 工具只读**声明**、**不猜**逐行消零
#        条件 ⇒ 旧启发式（「该码已被矩阵引用 ⇒ 消零条件已达成 ⇒ 登记行成死行」）
#        的**假阳性从根上消除**（该启发式**假定**每行的消零条件都是「被矩阵
#        引用」，而本仓实有**合取**型与**「判据落地」**型 ⇒ 假阳性）。
#          · 声明「`消零条件=矩阵引用`」的行 ⇒ 该码被矩阵引用时**点出**
#            （「消零条件已达成 ⇒ 成死行 ⇒ 建议删行」；**只提示，不改判红**）；
#          · 声明其它类别（合取 / 判据落地 / 制度留空 / 其它）的行 ⇒ **不点出**
#            ⇒ 若它已被矩阵引用 ⇒ 单列**中性**提示（只陈述事实：已被矩阵引用
#            ⇒ 本行对本码已无作用；**你的消零条件不是这一条** ⇒ 未消零）
#            ⇒ **消音不消迹**（该行仍在输出里）且**不误点**；
#          · **未声明 / 类别 token 不认识** ⇒ **不参与**判定（工具不猜 ⇒ 保守
#            不报 ⇒ 不会造成假阳性）⇒ 且被**显式点出**（「未声明消零条件类型」）
#            ⇒ 拼错前缀不会静默漏检。
#        ⚠ **只改「告警的可判定性」，不改任何判红条件**：F001~F003/W001~W005
#          的定义与计数、退出码语义**一字未动**；失效提示**从来只是 ⚠ 告警**
#          （从不判红）⇒ 本项**未放松任何判红条件**（非放宽）。
#
#      **已知覆盖缺口（宁可承认，不假装覆盖）**：
#        ① **只查「有失败矩阵块」的头**：没有矩阵块的头（当前 61 个公共头里
#           28 个）本门禁**不覆盖** —— 没有表就没有"表与码表对不上"这回事。
#           头数在汇总行里单列，供人工清点。
#        ② **W003 的粒度是"头"不是"入口"**：矩阵是**逐入口**列码的，而本工具
#           只做「实现文件 × 其 include 的公共头」的并集比较 ⇒ 无法定位到具体
#           哪个入口返回了哪个码（那需要 C++ 前端，不在本工具的能力内）。
#        ③ **短名消歧依赖头内正文**：若某头正文同时提到两个同后缀的码，短名
#           仍判为歧义（F002）—— 宁可报"读不出契约"，不替读者猜。
#        ④ **不查逐入口 `@return` 与汇总表是否一致**：XF 的 `@return` 正文里
#           有「**不**返 `XF_NOT_IMPLEMENTED`」这类**否定式**提及（见 `Oper.h`
#           的对称性两入口）⇒ 靠正文抽码必然把否定句读成"该返这个码" ⇒ 假红。
#           故本工具**只**对账汇总矩阵表，不碰 `@return`（那半边的缺口由人工
#           复核 + D-08 裁定的逐条取证承担）。
#        ⑤ **W003 跳过生成桩**（带 `XF_STUB_GENERATED` 哨兵的文件）：桩恒返
#           `XF_NOT_IMPLEMENTED`，那是「入口尚未落地」的**进度事实**而非契约
#           破缺（与 `deadopts.py` 对生成桩的同款纪律）。
#        ⑥ **W005 也跳过生成桩**：入口**只在桩里定义**（或根本没有实现）时
#           **不报** —— 「入口尚未落地」是进度事实（合法态），不是契约破缺
#           ⇒ **代价**：这类头的矩阵承诺**完全不被覆盖**（本项只覆盖「入口
#           已落地」的承诺）。
#        ⑦ **W005 的产出判定是「文件级」**：实现文件里**任何** `return` 出现
#           该码即视为「能返」⇒ ① 同文件内**辅助函数代返**不会误报（这是
#           取文件级的**目的**）；② 代价是同文件**兄弟入口**返该码会**掩盖**
#           本入口的落差 ⇒ **漏报**（不误报）。
#        ⑧ **W005 看不见跨翻译单元的代返**：入口把判定交给**别的 .cpp** 里的
#           函数（该函数返该码）而本文件不返 ⇒ 本项**会误报**（除非该码也在
#           本文件的 `return` 里出现）⇒ 这是本项**最主要的误报来源**。
#        ⑨ **W005 看不见「不可达分支」**：实现里若写了 `return XF_XXX;` 但该
#           分支**不可达**，本项**照样认为它能返**（无 C++ 前端 ⇒ 不做可达性
#           分析）⇒ 漏报；反之，实现里把该码写在**比较**位置
#           （`if (st == XF_XXX)`）而从不 `return` 它 ⇒ 本项**会报**（这正是
#           判据本体：「实现从不返它」）。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/pathlib/re/sys/tempfile）
#  导出:   main()（CLI：--root / --strict / --selftest）
#  不变量: ① 同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径/遍历序）
#          ② 零第三方依赖
#          ③ 公共头基数为 0 或找不到状态码登记表 ⇒ 退出码 2（绝不报「通过」）
#          ④ 登记项每次运行照常打印（登记 ≠ 豁免 ⇒ 不许静默放过）
#          ⑤ 自测样本只落系统临时目录（绝不写进仓库）
#          ⑥ 预留码登记项照常打印且**单列计数**（与「待处理」告警分开）
#          ⑦ W005（反向落差）**只告警、默认不判红**；已登记的前瞻性承诺
#            （`PROMISED` 表）同样照常打印且**单列计数**（登记 ≠ 豁免）
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G14 落地：F001 悬空码 / F002 短名歧义 /
#                          F003 无归属码行；W001 未归档 / W002 段内预留码 /
#                          W003 头与实现落差 / W004 矩阵内出现成功码；
#                          短名别名登记机制 + `--strict` + `--selftest`）
#      2026-10-20  rev2  短名 `NOT_IMPL` **消零**：26 个公共头的失败矩阵改写为
#                          `NOT_IMPLEMENTED` ⇒ 全仓孤立短名归零 ⇒ **删除别名
#                          登记行**（`ALIASES` 归 0 项）⇒ 门禁以「零登记」的
#                          干净状态运行（输出不再被 156 行登记淹没）。
#                          登记**机制**保留（自测改为运行时现造自测专用短名）
#                          ⇒ `NOT_IMPL` 若再现即按悬空码 F001 判红
#      2026-10-20  rev3  **新增 `RESERVED` 表**（段内预留码登记，C 类 11 条）——
#                          纪律照 `ALIASES`：照常打印 / 单列计数 / `--strict`
#                          判红 / 删行即恢复原判红行为；**判据一字未改**（W002
#                          的判定条件、`resolve_code`、退出码语义全部原样）⇒
#                          11 条 C 类从「告警」栏移入「登记」栏，输出上与真
#                          缺陷分开。立法依据：D-10 篇 裁定 37 ④。
#      2026-10-20  rev4  **修「锚点对措辞不敏感」的假绿缺陷**（D-10 裁定 43 ⑨ /
#                          裁定 44 ⑦ 登记的两个真实踩坑：`Mesh/Sew.h` 批次与
#                          `Field/DofReorder.h` 批次）：`parse_matrix` 原取**全文
#                          第一个**含标题记号的行作锚点 ⇒ 头的**变更记录**里一旦
#                          复述该措辞，锚点就落到文件头 ⇒ 从那里往下找的第一条
#                          分隔线是块首的 `/* ----` 开框行 ⇒ 其后第一行是**块
#                          标题**而非数据行 ⇒ 整段矩阵块被漏解析 ⇒ 该头被判成
#                          「没有矩阵块」⇒ 它引用的码**全部退回 W002 未引用**，
#                          而门禁输出仍然是**绿**（W002 只告警、不判红）⇒ 假绿。
#                          改法：收集**全部**候选行，逐个定位其后的第一条分隔线
#                          并解析，取能解析出**非空表**的候选（行数最多者；再
#                          并列取靠后者）⇒ 记号出现在任何位置都必然找到真正的
#                          矩阵块。
#      2026-10-21  rev5  **删死登记行**（D-10 裁定 137）：`RESERVED` 表的
#                          `XF_SOLVER_COSI_MODEL_FAIL`（SOLVER 7）一行**消零**
#                          —— 其**消零条件**明写「共仿真族落地且
#                          `Solver/Coupled.h` 的失败矩阵块新建并把它列进去」⇒
#                          耦合族失败矩阵块新建并列入该码 ⇒ 消零条件达成 ⇒
#                          该行成死行（表注释自陈「与表行数对不上时，那几行即
#                          死行」）⇒ 删行。**码本身仍在 `Status.h` 登记** ⇒
#                          公共面承诺不丢。⚠ **判据口径一字未改**（W001/W002/
#                          W003/W004 的定义与计数、退出码语义全部原样）。
#                          ⚠ **判据口径一字未改**：只改**块定位**这一步（W001/
#                          W002/W003 的定义与计数、`RESERVED` 登记表的「消音不
#                          消迹」行为、退出码语义全部原样）；⚠ **未引入**"两条
#                          分隔线之间"当表区间的坑（`Dense.h`/`Iter.h` 的表无收尾
#                          分隔行 ⇒ 那种判据会静默少扫 2 个头）。
#      2026-10-21  rev6  **新增 `W005`「反向落差」**（D-10 裁定 137 登记待办
#                          `GATE-W004-REVERSE-GAP`）：**头列了码、而实现该入口
#                          的文件从不返回它** ⇒ 该状态此前**无门禁覆盖**。
#                          判据：① 范围 = 矩阵行的入口有**非桩**实现文件
#                          **真正定义**它（靠「定义式」识别，**不靠 include**
#                          —— include 关系会把「只是引用了别人的头」的文件
#                          算成实现方 ⇒ 假绿）；入口未落地 ⇒ **不报**；
#                          ② 产出 = 实现文件里**从不返回**该码（只看 `return`
#                          位置；局部变量中转 `st = XF_X; … return st;` 也算）；
#                          ③ **只告警、默认不判红**（「前瞻性承诺」是合法态）。
#                          **新增 `PROMISED` 表**（前瞻性承诺登记）：已登记的码
#                          ⇒ 发现落「登记」栏（照常打印 / 单列计数 / `--strict`
#                          判红 / 删行即恢复），首批登记 `XF_SOLVER_NO_STEP`。
#                          ⚠ **判据只许变严 ⇒ 本次只新增发现**：W001/W002/W003/
#                          W004 的定义与计数、`RESERVED`/`ALIASES` 的「消音不消
#                          迹」行为、退出码语义**全部原样**；`RESERVED` 的
#                          「失效」提示语**一字未动**（归
#                          `GATE-FAILMATRIX-STALE-HEURISTIC` 批次）。
#      2026-10-21  rev7  **「失效行」判定改由登记行自声明**（批次
#                          `GATE-FAILMATRIX-STALE-HEURISTIC`）：`RESERVED` 的
#                          每一行在**值文本开头**声明其**消零条件类型**（固定
#                          前缀 `消零条件=<类别> | `）⇒ 工具只读声明、**不猜**
#                          逐行消零条件 ⇒ 旧启发式（「已被矩阵引用 ⇒ 消零条件
#                          已达成 ⇒ 死行」）的**假阳性消除**：`XF_SOLVER_NO_STEP`
#                          （**判据落地**型）与 `XF_SOLVER_COSI_MODEL_FAIL`
#                          （**合取**型）**不再被点成死行**。
#                          ⇒ 只有声明「`消零条件=矩阵引用`」的行才参与判定；
#                            声明其它类别的行若已被矩阵引用 ⇒ 单列**中性**提示
#                            （陈述事实、**不断言**消零）⇒ 消音不消迹；
#                            **未声明**的行 ⇒ 不参与判定且被显式点出。
#                          ⚠ **判据只许变严这条守住**：F001~F003/W001~W005 的
#                          定义与计数、退出码语义、`ALIASES`/`RESERVED`/
#                          `PROMISED` 三表的「消音不消迹」行为**全部原样**；
#                          失效提示**从来只是 ⚠ 告警、从不判红** ⇒ 本项
#                          **未放松任何判红条件**（非放宽）。
#==============================================================================
from __future__ import annotations

import argparse
import contextlib
import io
import pathlib
import re
import sys
import tempfile

# ── 规则号（本工具独立编号空间，与 L0xx/D0xx/P0xx/W0xx 互不冲突）──────────
RULE_DANGLING = "F001"      # 悬空码：矩阵引用的码在公共状态面不存在
RULE_AMBIGUOUS = "F002"     # 短名歧义：短名匹配多个码且头内上下文无法消歧
RULE_ORPHAN = "F003"        # 无归属码行：矩阵里有码却没有入口名
ADV_UNARCHIVED = "W001"     # 码定义在公共头但未归档进 Core/Status.h
ADV_UNUSED = "W002"         # 段内码未被任何入口失败矩阵引用（可能是预留码）
ADV_IMPL_GAP = "W003"       # 实现返回的码未出现在其公共头的矩阵里
ADV_OK_IN_MATRIX = "W004"   # 失败矩阵里出现成功码 XF_OK
ADV_PROMISE_UNBACKED = "W005"  # **反向落差**：矩阵列了码，但实现该入口的文件从不返回它
# ⚠ **编号说明**：D-10 裁定 137 的登记待办把本项写作 `GATE-W004-REVERSE-GAP`
#   （「W004」是**批次名**里的字样）⇒ 但本工具的 `W004` 已被「矩阵内出现成功码
#   `XF_OK`」占用 ⇒ 本项取号 **`W005`**，不与既有编号冲突。

# ── 形态常量 ───────────────────────────────────────────────────────────────
STATUS_REL = pathlib.PurePosixPath("include/XF/Core/Status.h")
MATRIX_MARK = "入口失败矩阵"          # 失败矩阵块的标题记号（XF 全仓统一措辞）
XF_PREFIX = "XF_"

# `Core/Status.h` 的段内码形态：**宏**（`XF_MAKE_STATUS(段, 序号)`），不是枚举。
# ⚠ 形态以实际写法为准：段号是 `XF_SEG_*` 宏、序号是十进制字面量。
CODE_DEF_RE = re.compile(
    r"^[ \t]*#[ \t]*define[ \t]+(XF_[A-Z0-9_]+)[ \t]+[^/\n]*?"
    r"XF_MAKE_STATUS[ \t]*\([ \t]*XF_SEG_([A-Z0-9_]+)[ \t]*,[ \t]*(\d+)[ \t]*\)",
    re.M)
OK_DEF_RE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+XF_OK\b", re.M)

ENTRY_RE = re.compile(r"^Xf[A-Za-z0-9_]*$")      # 矩阵里的入口名
CODE_TOKEN_RE = re.compile(r"^[A-Z][A-Z0-9_]*$")  # 矩阵里的码（全名或短名）
XF_NAME_RE = re.compile(r"\bXF_[A-Z0-9_]+\b")     # 正文里出现的全名（消歧用）
INCLUDE_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"]+)"')
RETURN_CODE_RE = re.compile(r"\breturn[ \t]+(XF_[A-Z0-9_]+)[ \t]*;")
STUB_MARK = "XF_STUB_GENERATED"   # 生成桩哨兵（与 tools/gen_stub.py 同源）

# ── 反向落差（W005）用的形态常量 ──────────────────────────────────────────
# 「函数**定义**式」：`Type Name(` —— 名字前至少一个词法型 token（可带 `*`/`&`），
# 且名字本身是**词法 token** ⇒ 纯**调用**（`return XfFoo(x);` / `rc = XfFoo(x);`）
# 不会被误当成定义（调用处名字前没有「类型 token」）。
DEF_TYPE_RE = re.compile(
    r"(?<![\w.>:])((?:[A-Za-z_][A-Za-z0-9_]*[*&]?\s+)+?)([A-Za-z_][A-Za-z0-9_]*)\s*\(")
# 控制/关键字 token：出现在「类型位置」时一律**不是**定义式（`if (x) {`、`return f();`）
DEF_KEYWORDS = frozenset({
    "return", "if", "else", "while", "for", "switch", "case", "default", "do",
    "goto", "sizeof", "throw", "new", "delete", "co_return", "co_await",
    "defined", "typedef", "using", "extern", "static", "inline", "virtual",
})
# `return <表达式>;` —— 表达式里出现码 ⇒ 该码**可能被返回**
RETURN_EXPR_RE = re.compile(r"\breturn\b([^;]*);")
# 局部变量中转：`st = XF_XXX;` ⇒ 码经变量转手后被 `return st;` 送出
LOCAL_ASSIGN_RE = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(XF_[A-Z0-9_]+)\s*;")
ANY_CODE_RE = re.compile(r"\bXF_[A-Z0-9_]+\b")

# =============================================================================
# 短名别名登记（**待项目负责人裁定**，不是已批准的豁免）
# -----------------------------------------------------------------------------
# 纪律（与 `tools/deadopts.py` 的 `REGISTERED` 同款）：
#   · 登记项**每次运行照常打印**（不静默放过），汇总里**单列计数**；
#   · `--strict` 让登记项一并判红（负责人一键看清全量问题）；
#   · **删掉本表中的一行 ⇒ 该短名立即变回悬空码（判红）**。
#   · 登记理由必须写清「为什么现在不是缺陷」与「什么时候必须消零」两件事。
# 键的形态：短名（不含 `XF_` 前缀）→ (登记表里的全名, 登记理由)。
# ⚠ **当前 0 项**（2026-10-20 消零）：唯一那条登记（`NOT_IMPL` ⇒
#   `XF_NOT_IMPLEMENTED`）已随 26 个公共头的失败矩阵改写而删除 ⇒ 全仓孤立短名
#   `NOT_IMPL` 归零 ⇒ 本表无登记项 ⇒ 门禁以**零登记**状态运行。
#   机制本身**保留**：今后若再出现「语义唯一的短名缩写」，在此登记 ⇒ 它会被
#   照常打印、计入汇总、`--strict` 判红，且**删掉本行即恢复判红**。
# =============================================================================
ALIASES: dict = {
}

# 自测专用的短名（**不写进上面的登记表**）：自测在运行时临时登记它，跑完即撤
# ⇒ 登记机制（照常打印 / 默认不判红 / `--strict` 判红）始终有反例覆盖，
#   而真实的登记表保持 0 项（消零后的干净状态）。
SELFTEST_ALIAS = "SELFTEST_ALIAS"

# =============================================================================
# 段内预留码登记（**待项目负责人裁定**，不是已批准的豁免）
# -----------------------------------------------------------------------------
# 纪律（与本文件 `ALIASES` / `tools/deadopts.py` 的 `REGISTERED` 同款）：
#   · 登记项**每次运行照常打印**（不静默放过），汇总里**单列计数**；
#   · `--strict` 让登记项一并判红（负责人一键看清全量问题）；
#   · **删掉本表中的一行 ⇒ 该码立即退回 W002 告警**（`--strict` 下即判红 ⇒
#     原判红行为一字恢复）—— 判据在表里，不在代码里；
#   · 登记理由必须写清「为什么现在不是缺陷」与「什么时候必须消零」两件事
#     （裁定 6 纪律 ③：登记项**必须写明消零条件与责任项**）。
# 键的形态：**码全名**（带 `XF_` 前缀）→ 登记理由（含**消零条件**与**责任项**）。
# ⚠ **与 `ALIASES` 的分工**：`ALIASES` 服务「公共面上**不存在**的短名」
#   （F001 悬空码的登记）；本表服务「**真实存在**于登记表、但**有意不被任何
#   矩阵引用**的段内预留码」（W002 的登记）⇒ 两表键形态不重叠，登记一条不会
#   误吞另一条规则的发现。
# ⚠ **只登记、不改判据**：W002 的判定条件一字未动（登记项仍按 W002 出发现）
#   ⇒ 本表只决定它**落在汇总的哪一栏**（告警栏 vs 登记栏）。
# ⚠ 登记理由**不引用行号**（裁定 6 纪律 ①：行号是移动靶 ⇒ 理由会失效 ⇒ 变成
#   「过期的假登记」）⇒ 只引用**稳定路径**与**文档条款**。
# ⚠ **键写错不会藏住任何东西**：W002 只对「登记表里的码」出发现 ⇒ 表外（写错
#   的）键**无处可藏**，只是多一行死登记 ⇒ 汇总里的「预留 N 项」= **本表当前
#   起作用的条目数**（命中数）⇒ 与表行数对不上时，那几行即死行。
# ⚠ **失效行会被点出来 —— 但「是否失效」由**登记行自己声明**（工具**不猜**）**：
#   登记行的**值文本必须以固定声明前缀开头**（`消零条件=<类别> | `）⇒ 工具只读
#   **声明**、**不猜**逐行消零条件 ⇒ 旧启发式（「已被矩阵引用 ⇒ 消零条件已达成
#   ⇒ 死行」）对**合取**型 / **「判据落地」**型行的**假阳性从根上消除**。
#   ⇒ 声明「`消零条件=矩阵引用`」的行：被矩阵引用时**点出**「建议删行」
#     （只提示，不改判红状态 ⇒ 删不删仍由负责人裁定）；
#   ⇒ 声明其它类别的行：**不点出**；若它已被矩阵引用 ⇒ 单列**中性**提示
#     （陈述事实：已被矩阵引用 ⇒ 本行对本码已无作用；你的消零条件**不是**这一
#     条 ⇒ 未消零）⇒ **消音不消迹**且**不误点**；
#   ⇒ **未声明 / 类别 token 不认识**：**不参与**判定（保守不报 ⇒ 不会假阳性），
#     且被**显式点出**（「未声明消零条件类型」）⇒ 拼错前缀不会静默漏检。
# 立法依据：D-10 篇 **裁定 37 ④**；C 类各条的逐条清单、消零条件与责任项见
#   `docs/DEFECTS/evidence/g14_warning_ledger.md` §3.3。
# =============================================================================
# ── 登记行的**自声明**（消零条件类型）—— 机器可识别的固定前缀 ────────────────
# ⚠ **类别是登记行自己写的**（不是工具推断的）⇒ 工具只做「读声明 ⇒ 按声明判定」
#   这一件事 ⇒ 工具**不猜**逐行消零条件 ⇒ 假阳性的根被拔掉。
# ⚠ **合法类别**（写错 ⇒ 该行被判「未声明」⇒ 不参与判定 + 被显式点出）：
#   · `矩阵引用` —— 消零条件**就是**「被矩阵引用」⇒ **唯一参与失效判定的类别**；
#   · `判据落地` —— 消零条件是「判据落地（该入口能真返此码）」；
#   · `合取`     —— 消零条件是**合取**（如「判据落地 **且** 矩阵列码」）；
#   · `制度留空` —— 制度性留空 ⇒ **永不消零**；
#   · `其它`     —— 其它形态（**不是**「被矩阵引用」）。
# ⚠ **声明与理由的分隔符**固定为 ` | `（前缀后**必须**有）⇒ 机器可解析。
DECL_EXPIRES_ON_REFERENCE = "矩阵引用"
DECL_CLASSES = ("矩阵引用", "判据落地", "合取", "制度留空", "其它")
DECL_RE = re.compile(r"^消零条件\s*=\s*([^\s|]+)\s*\|(.*)$", re.S)
# =============================================================================
RESERVED: dict = {
    # ── L7 约束域（FORM 1-2）：无任何公共头承诺 ⇒ 纯预留 ───────────────────
    "XF_CONSTRAINT_RANK_DEFICIENT":
        "消零条件=合取 | **段内预留码（FORM 1，约束秩亏）**：L7 约束域无任何公共头承诺它 —— "
        "`Form/Constraint.h` 有失败矩阵块但码列里没有它，实现侧 "
        "`src/Form/Constraint/Stub.cpp` 恒返 `XF_NOT_IMPLEMENTED` ⇒ 纯预留，"
        "不是缺陷。**消零条件**：约束秩亏判据落地（该入口能真返此码）且 "
        "`Form/Constraint.h` 把它列进失败矩阵。**责任项**：G14-C-RESERVED",
    "XF_CONSTRAINT_CONFLICT":
        "消零条件=合取 | **段内预留码（FORM 2，约束相互矛盾）**：同上（SPC 与 Dirichlet 异值并存"
        "这一语义无任何公共头承诺）⇒ 纯预留，不是缺陷。**消零条件**：同上"
        "（约束矛盾判据落地且 `Form/Constraint.h` 把它列进失败矩阵）。"
        "**责任项**：G14-C-RESERVED",
    # ── L7 接触域（FORM 3-5）：码列与散文都没有 ⇒ 纯预留 ───────────────────
    "XF_CONTACT_PENETRATION":
        "消零条件=合取 | **段内预留码（FORM 3，接触穿透）**：L7 接触域无任何公共头承诺它 —— "
        "`Form/Contact.h` 的码列与散文都没有它，实现侧 "
        "`src/Form/Contact/Stub.cpp` 恒返 `XF_NOT_IMPLEMENTED` ⇒ 纯预留，"
        "不是缺陷。**消零条件**：穿透判据落地（该入口能真返此码）且 "
        "`Form/Contact.h` 把它列进失败矩阵。**责任项**：G14-C-RESERVED",
    "XF_CONTACT_CHATTER":
        "消零条件=合取 | **段内预留码（FORM 4，接触状态抖动）**：同上（`Form/Contact.h` 的码列"
        "与散文都没有它）⇒ 纯预留，不是缺陷。**消零条件**：同上（抖动判据落地"
        "且 `Form/Contact.h` 把它列进失败矩阵）。**责任项**：G14-C-RESERVED",
    "XF_CONTACT_FRICTION_STATE":
        "消零条件=合取 | **段内预留码（FORM 5，摩擦状态振荡）**：同上（`Form/Contact.h` 的码列"
        "与散文都没有它）⇒ 纯预留，不是缺陷。**消零条件**：同上（摩擦状态判据"
        "落地且 `Form/Contact.h` 把它列进失败矩阵）。**责任项**：G14-C-RESERVED",
    # ── 网格段（MESH 10）：连「承诺」都还没有 ⇒ 纯预留 ─────────────────────
    "XF_MESH_SYMMETRY_BROKEN":
        "消零条件=合取 | **段内预留码（MESH 10，对称性五项校验不通过）**：`Core/Status.h` 的"
        "MESH 段自述「详见 `Symmetry.h`」，但 `Mesh/Symmetry.h` 的散文只提 "
        "`XF_MESH_DEGENERATE`，从未提它 ⇒ 纯预留（连「承诺」都还没有）。"
        "**消零条件**：对称性五项校验落地且 `Mesh/Symmetry.h` 把它列进失败"
        "矩阵。**责任项**：G14-C-RESERVED",
    # ── 求解段（SOLVER 1）：制度性留空 ⇒ 登记不是「暂缓」 ───────────────────
    "XF_SOLVER_NO_CONVERGE":
        "消零条件=制度留空 | **段内预留码（SOLVER 1，迭代达上限仍未满足准则）——制度性留空**："
        "`Core/Status.h` 的 SOLVER 段自述「迭代达上限仍未满足准则（数值结果，"
        "非内核失败）…细节走 `XfConvergeFault`，**不入状态码**（`00 篇 §1.1`）」"
        "⇒ XF「数值失败与状态码严格分离」的总纲**要求**它不被使用 ⇒ 本条"
        "不是「暂缓」，是**制度性留空**，不是缺陷。**消零条件**：制度变更"
        "（`00 篇 §1.1` / `09 篇 §7` 改口径）才可能启用 ⇒ **不消零**。"
        "**责任项**：G14-C-RESERVED",
    # ── 求解段（SOLVER 2-5）：判据尚未落地 ⇒ 纯预留 ───────────────────────
    "XF_SOLVER_STEP_CUTBACK_MAX":
        "消零条件=合取 | **段内预留码（SOLVER 2，步长二分达上限）**：步长二分上限判据尚未落地"
        "（L8 非线性/弧长族未实现，实现为 Stub）⇒ 纯预留，不是缺陷。"
        "**消零条件**：非线性步长控制落地且 `Solver/Nonlinear.h` 把它列进失败"
        "矩阵。**责任项**：G14-C-RESERVED",
    "XF_SOLVER_SNAPBACK":
        "消零条件=合取 | **段内预留码（SOLVER 3，弧长法 snap-back）**：同上（弧长法 snap-back "
        "判据尚未落地，L8 非线性/弧长族未实现）⇒ 纯预留，不是缺陷。"
        "**消零条件**：同上（弧长族落地且 `Solver/Nonlinear.h` 把它列进失败"
        "矩阵）。**责任项**：G14-C-RESERVED",
    "XF_SOLVER_ENERGY_DIVERGE":
        "消零条件=合取 | **段内预留码（SOLVER 4，能量平衡发散）**：同上（能量平衡发散判据尚未"
        "落地）⇒ 纯预留，不是缺陷。**消零条件**：同上（非线性族落地且 "
        "`Solver/Nonlinear.h` 把它列进失败矩阵）。**责任项**：G14-C-RESERVED",
    "XF_SOLVER_COUPLE_NOT_CONV":
        "消零条件=合取 | **段内预留码（SOLVER 5，耦合不收敛）**：耦合不收敛判据尚未落地"
        "（`Solver/Coupled.h` 无失败矩阵块，散文只复用 `XF_MATH_NO_CONVERGE`）"
        "⇒ 纯预留，不是缺陷。**消零条件**：耦合判据落地且 "
        "`Solver/Coupled.h` 把它列进失败矩阵。**责任项**：G14-C-RESERVED",
    # ── 求解段（SOLVER 6-7）：裁定 107 登记的**非数值失败**类 ⇒ 纯预留 ─────────
    # ⚠ 本节两行的**消零条件都不是**「被矩阵引用」（一为**判据落地**、一为
    #   **合取**）⇒ 本工具**自 rev7 起**只认登记行**自声明**的类别 ⇒ 这两行
    #   **不参与**「失效」判定 ⇒ 旧启发式对它们的**假阳性已消除** ⇒ 逐行保留。
    "XF_SOLVER_NO_STEP":
        "消零条件=判据落地 | **段内预留码（SOLVER 6，步序非法）——非数值失败类**：裁定 107 登记的"
        "**非数值失败**类（步序非法 = 模型/输入非法 ⇒ 不受「数值失败不入状态码」"
        "的制度性留空约束）；`Solver/Analysis.h` 的 `XfAnalysis_AddStep` 矩阵行已"
        "**前瞻性列**它（承诺该入口可能返它），但**步序校验判据尚未落地**（该入口对"
        "本码的返回路径尚无实现 ⇒ 该承诺是**前瞻性**的）"
        "⇒ 纯预留，不是缺陷。**消零条件**：步序校验判据落地（该入口能真返此码）"
        "⇒ 由 L8 求解编排族消费。**责任项**：G14-C-RESERVED",
        # ✅ **假阳性已从根上消除**（本批 `GATE-FAILMATRIX-STALE-HEURISTIC`）：
        #   本行**自声明** `消零条件=判据落地` ⇒ **不参与**「失效」判定 ⇒
        #   矩阵已引用它**不再**被点成死行 ⇒ 旧机制（工具拿「被矩阵引用」当消零
        #   信号 ⇒ **与逐行消零条件不同源**）的假阳性消失 ⇒ 保留。
        #   ⚠ 本行仍是**已登记的前瞻性承诺**（`PROMISED` 表 · 裁定 140 验收）⇒
        #   「头承诺了而实现不返」由 `W005` 覆盖（反向落差检查已落地）。
    "XF_SOLVER_COSI_MODEL_FAIL":
        "消零条件=合取 | **段内预留码（SOLVER 7，外部模型本次交换失败）——非数值失败类**：裁定 107 "
        "登记的**非数值失败**类（第三方 FMU 失败，XF 只转述 ⇒ 不受「数值失败不入"
        "状态码」的制度性留空约束）；`Solver/Coupled.h` 的失败矩阵块**已新建**"
        "（2026-10-21 · 裁定 137）并**已列入**本码 ⇒ 该码**已被公共面承诺**；但"
        "**共仿真族尚未落地**（`XfCosi_Create` / `XfCosi_Exchange` 仍是桩）⇒ 本码"
        "**当前不会被真返** ⇒ 仍属纯预留，不是缺陷。**消零条件**（**合取**，两条"
        "**都**达成才消零）：① 共仿真族落地且 `XfCosi_Exchange` 能真返本码；"
        "② `Solver/Coupled.h` 的失败矩阵块已把它列进去（**已达成**）。"
        "**责任项**：G14-C-RESERVED",
        # ✅ **假阳性已从根上消除**（本批 `GATE-FAILMATRIX-STALE-HEURISTIC`）：
        #   本行**自声明** `消零条件=合取` ⇒ **不参与**「失效」判定 ⇒ 「已被矩阵
        #   引用」只达成合取的一半（②）⇒ **不被点成死行** ⇒ 保留。
}

# 自测专用的**样本**段内码（**不写进上面的登记表**）：自测在运行时临时登记它，
# 跑完即撤 ⇒ 登记机制（照常打印 / 单列计数 / 默认不判红 / `--strict` 判红 /
# 删行即恢复）始终有**反例**覆盖，哪怕将来上表各条全被消零。
# ⚠ 该码取自**自测样本**的登记表（`SAMPLE_STATUS`），不是真实仓库的码。
SELFTEST_RESERVED = "XF_LINALG_SINGULAR"


# =============================================================================
# 前瞻性承诺登记（**待项目负责人裁定**，不是已批准的豁免）
# -----------------------------------------------------------------------------
# **它登记的是「头承诺了、但实现还没返」这一状态**（W005 的反向落差）——
# 与 `RESERVED`（登记「段内码**不被任何矩阵引用**」）、`ALIASES`（登记「短名别名」）
# 是**三个不同键域**，互不吞并：
#   · `ALIASES`：键 = 短名 ⇒ 服务 F001（悬空码）；
#   · `RESERVED`：键 = 段内码 ⇒ 服务 W002（未被矩阵引用）；
#   · `PROMISED`：键 = **已被矩阵引用**的码 ⇒ 服务 W005（矩阵列了 / 实现不返）。
# 纪律与前两表同款（`tools/deadopts.py` 的 `REGISTERED` 同款）：
#   · **照常打印**（登记 ≠ 豁免 ⇒ 不许静默放过）；
#   · **单列计数**（与「待处理」告警分开 ⇒ 裁定 37 ⑥「告警不落档 = 没人管」）；
#   · `--strict` **判红**（登记项不得被吞掉）；
#   · **删掉登记行 ⇒ 该码退回普通 W005 告警**（判据在表里，不在代码里）。
# ⚠ **只登记、不改判据**：W005 的判定条件一字未动；本表只决定它的**落栏**
#   （「登记」栏 vs 「告警」栏）与**提示语**。
# ⚠ **默认不判红**：「前瞻性承诺」是**合法状态**（头承诺了一个尚未落地的判据）⇒
#   本项**不得**在默认模式下判红 ⇒ 只有 `--strict`（负责人一键看全量）才红。
# ⚠ **登记理由不引用行号**（裁定 6 纪律 ①：行号是移动靶）⇒ 只引用稳定路径与条款。
# 立法依据：D-10 篇 **裁定 137**（登记待办 `GATE-W004-REVERSE-GAP`）。
# =============================================================================
PROMISED: dict = {
    "XF_SOLVER_NO_STEP":
        "**前瞻性承诺（SOLVER 6，步序非法）**：裁定 137 登记的**非数值失败**类；"
        "`include/XF/Solver/Analysis.h` 的 `XfAnalysis_AddStep` 矩阵行已**前瞻性列**"
        "本码（承诺该入口可能返它），但**步序校验判据尚未落地** ⇒ "
        "`src/Solver/Analysis/Analysis.cpp` 里**从不返回**本码 ⇒ "
        "这是**合法状态**（不是缺陷），但**无门禁能区分**它与「头真承诺了却实现漏了」"
        "⇒ 本表把它**显式登记**（W005 对本码的发现落「登记」栏）。"
        "**消零条件**：步序校验判据落地（`XfAnalysis_AddStep` 能真返本码）。"
        "**责任项**：GATE-W004-REVERSE-GAP",
}

# 自测专用的**前瞻性承诺码**（**不写进上面的登记表**）：自测在运行时临时登记它，
# 跑完即撤 ⇒ 登记机制（照常打印 / 单列计数 / `--strict` 判红 / 删行即恢复）
# 始终有**反例**覆盖，哪怕将来上表各条全被消零。
SELFTEST_PROMISED = "XF_MATH_SINGULAR"



# =============================================================================
# 基础工具
# =============================================================================
def _read_lines(path: pathlib.Path) -> list[str]:
    try:
        return path.read_text(encoding="utf-8").splitlines()
    except (UnicodeDecodeError, OSError):
        return []


def _code_only(lines: list[str]) -> list[tuple[int, str]]:
    """返回 [(行号, 去注释后的代码)]——**语义规则只作用于代码**。

    ⚠ 门禁扫注释是假红的首要来源：XF 的注释规范要求写明"为什么这样判"，
      而这些词一旦被当成代码扫描，就会把**规则说明本身**报成违规
      （`lint.py` 的 L004 第一版就踩到过）。故本工具一律先剥注释。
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
            continue
        cut_block = line.find("/*")
        cut_line = line.find("//")
        if cut_block >= 0:
            line = line[:cut_block]
        if cut_line >= 0:
            line = line[:cut_line]
        out.append((i, line))
    return out


def _strip_comment_prefix(line: str) -> str:
    """剥掉块注释行的行首 `*`（矩阵表格全在块注释里）。"""
    s = line.strip()
    if s.startswith("/*"):
        s = s[2:].strip()
    if s.startswith("*"):
        s = s[1:].strip()
    if s.startswith("//"):
        s = s[2:].strip()
    return s


def _is_separator(text: str) -> bool:
    """表格分隔行：去掉空白后全是 `-`（或制表框线 `─`）且至少 3 个。"""
    t = text.replace(" ", "").replace("\t", "")
    if len(t) < 3:
        return False
    return all(ch in "-─—" for ch in t)


def _reserved_declaration(value: str) -> tuple:
    """把登记行的**值文本**拆成 (消零条件类型, 理由正文, 原始 token)。

    ⚠ **登记行自己声明**（值文本的固定前缀 `消零条件=<类别> | `）⇒ 工具
      **不猜**逐行消零条件（旧机制拿「被矩阵引用」当消零信号 ⇒ 对**合取**型 /
      **「判据落地」**型行是**假阳性** ⇒ 门禁输出断言了未证实的结论）。
    返回：
      · (类别, 理由, 类别) —— 声明**合法**；
      · (None, 值原文, token) —— **未声明**（无前缀）或**类别 token 不认识**
        ⇒ 该行**不参与**「失效」判定（工具不猜 ⇒ 保守不报 ⇒ 不会假阳性），
        且会被**显式点出** ⇒ 拼错前缀不会静默漏检。
    """
    m = DECL_RE.match(value)
    if not m:
        return None, value, ""
    token = m.group(1)
    if token not in DECL_CLASSES:
        return None, value, token
    return token, m.group(2).strip(), token


# =============================================================================
# 反向落差（W005）的实现侧扫描
# -----------------------------------------------------------------------------
# 三个扫描器，都作用在**去注释后的代码行**上（`_code_only` 的输出）：
#   ① `_impl_defined_entries` —— 该 .cpp **定义**了哪些公共入口（不是调用）；
#   ② `_impl_returned_codes`  —— 该 .cpp 能**返回**哪些码；
#   ③ `_strip_string_literals` —— 先把字符串/字符字面量挖空（字面量里的括号
#      会把定义式识别带偏）。
# ⚠ **口径**：产出是**文件级**（整文件所有 `return` 表达式的并集）⇒ 同文件内
#   **辅助函数代返**不会造成假阳性（代价：同文件**兄弟入口**返该码会**掩盖**
#   本入口的落差 ⇒ 漏报，不误报）。
# =============================================================================
def _strip_string_literals(text: str) -> str:
    """把字符串/字符字面量替换成空串（只影响形态识别，不影响判定）。"""
    out: list[str] = []
    i = 0
    n = len(text)
    while i < n:
        ch = text[i]
        if ch in ('"', "'"):
            quote = ch
            i += 1
            while i < n and text[i] != quote:
                i += 2 if text[i] == "\\" else 1
            i += 1
            out.append('""')
            continue
        out.append(ch)
        i += 1
    return "".join(out)


def _impl_defined_entries(code_lines: list, names: set) -> set:
    """该实现文件**定义**了的公共入口名集合（`names` 之外的忽略）。

    「定义」= 一行里出现 `类型 token + 入口名 + (` ⇒ **纯调用**（`return E(x);`
    / `rc = E(x);` / `if (E(x) != XF_OK)`）**不算**定义（名字前没有类型 token）。
    """
    found: set = set()
    for _lineno, raw in code_lines:
        line = _strip_string_literals(raw)
        m = DEF_TYPE_RE.search(line)
        if not m:
            continue
        if any(tok in DEF_KEYWORDS for tok in m.group(1).split()):
            continue                      # `if (` / `return E(` 等 ⇒ 不是定义
        name = m.group(2)
        if name in names:
            found.add(name)
    return found


def _impl_returned_codes(code_lines: list) -> set:
    """该实现文件能**返回**的码集合。

    ① **直接返**：`return ... CODE ...;` 的表达式里出现该码；
    ② **局部变量中转**：`st = CODE;` 之后 `return st;` ⇒ 该码也算能返。
    ⚠ **只认 `return` 位置**：码出现在 `if (x == CODE)` 这类**比较**里**不算**
      能返 ⇒ 这正是「实现不返它」的判据本体。
    """
    direct: set = set()
    assigned: dict = {}
    for _lineno, raw in code_lines:
        line = _strip_string_literals(raw)
        for m in RETURN_EXPR_RE.finditer(line):
            direct.update(ANY_CODE_RE.findall(m.group(1)))
        m2 = LOCAL_ASSIGN_RE.search(line)
        if m2:
            assigned.setdefault(m2.group(1), set()).add(m2.group(2))
    out = set(direct)
    for _lineno, raw in code_lines:
        line = _strip_string_literals(raw)
        for m in RETURN_EXPR_RE.finditer(line):
            for var in re.findall(r"\b([A-Za-z_][A-Za-z0-9_]*)\b", m.group(1)):
                out.update(assigned.get(var, ()))
    return out



# =============================================================================
# 状态码登记表
# =============================================================================
class Registry:
    """`Core/Status.h` 的段内码表（**单一真相源**）。"""

    def __init__(self) -> None:
        self.codes: dict = {}        # 全名 -> (段名, 段内序号, 行号)
        self.path: pathlib.Path | None = None
        self.ok_line: int = 0

    def add(self, name: str, seg: str, num: int, line: int) -> None:
        self.codes[name] = (seg, num, line)

    def has(self, name: str) -> bool:
        return name in self.codes


def parse_registry(path: pathlib.Path) -> Registry:
    reg = Registry()
    reg.path = path
    lines = _read_lines(path)
    text = "\n".join(lines)
    for name, seg, num in CODE_DEF_RE.findall(text):
        # 行号：CODE_DEF_RE 是多行匹配 ⇒ 逐行重扫定位（登记表规模小，可接受）
        line = 0
        for i, ln in enumerate(lines, 1):
            if re.match(r"^[ \t]*#[ \t]*define[ \t]+" + re.escape(name) + r"\b", ln):
                line = i
                break
        reg.add(name, seg, int(num), line)
    m = OK_DEF_RE.search(text)
    if m:
        reg.ok_line = text[:m.start()].count("\n") + 1
        # ⚠ `XF_OK` **不是** `XF_MAKE_STATUS` 组装的（它是常量 0），故上面的
        #   正则抓不到它；但它**是**一个合法状态码 ⇒ 必须进登记表，否则矩阵里
        #   写 `XF_OK` 会被误判成"悬空码"（假红）。
        reg.add("XF_OK", "CORE", 0, reg.ok_line)
    return reg


# =============================================================================
# 公共头的「就地定义码」（已定义但未归档进 Status.h）
# =============================================================================
def parse_local_codes(path: pathlib.Path, reg: Registry) -> dict:
    """本头里以 `XF_MAKE_STATUS(...)` 就地定义的码（不在 Status.h 里的那些）。"""
    lines = _read_lines(path)
    text = "\n".join(lines)
    out: dict = {}
    for name, seg, num in CODE_DEF_RE.findall(text):
        if reg.has(name):
            continue
        line = 0
        for i, ln in enumerate(lines, 1):
            if re.match(r"^[ \t]*#[ \t]*define[ \t]+" + re.escape(name) + r"\b", ln):
                line = i
                break
        out[name] = (path, line, seg, int(num))
    return out


# =============================================================================
# 失败矩阵块解析
# =============================================================================
class Row:
    """矩阵的一行：入口名 + 该行列出的码（记行号，便于定位）。"""

    __slots__ = ("entry", "line", "codes")

    def __init__(self, entry: str, line: int) -> None:
        self.entry = entry
        self.line = line
        self.codes: list = []       # [(码记号, 行号)]


def _parse_matrix_at(lines: list[str], start: int) -> tuple:
    """以 `start`（0 基行号）为锚点解析其后的矩阵表 ⇒ `(rows, orphans)`。

    **表块边界**：锚点之后找**第一条分隔线**（去掉空白后全是 `-`），其后
    **连续的数据行**直到表结束。表结束的判据有两条（缺一就会把块下的散文吃进
    表里）：
      ① 遇到**空注释行**（只含 `*`）—— XF 全部矩阵块在表后都有一行空注释；
      ② 遇到**第二条分隔线**（收尾分隔行）。
    ⚠ **不能用"两条分隔线之间"当表区间**：`Dense.h` / `Iter.h` 的表**没有收尾
      分隔行**（表末行直接接空注释行）⇒ 那种判据会把这两个头的表整块漏掉
      （第一版就是这么写的 ⇒ 静默少扫 2 个头 ⇒ 假绿）。
    """
    first_sep = -1
    for i in range(start, min(len(lines), start + 400)):
        if _is_separator(_strip_comment_prefix(lines[i])):
            first_sep = i
            break
    if first_sep < 0:
        return [], []
    rows: list[Row] = []
    orphans: list[tuple] = []
    cur: Row | None = None
    i = first_sep + 1
    while i < len(lines):
        text = _strip_comment_prefix(lines[i])
        if not text or _is_separator(text):
            break                     # 空注释行 / 收尾分隔行 ⇒ 表结束
        toks = text.split()
        name_idx = -1
        for j, t in enumerate(toks):
            if ENTRY_RE.match(t):
                name_idx = j
                break
        codes: list = []
        rest = toks[name_idx + 1:] if name_idx >= 0 else toks
        for t in rest:
            if t == "/":
                continue
            if CODE_TOKEN_RE.match(t):
                codes.append((t, i + 1))
            else:
                break                  # 出了码列（出参列是中文/小写）⇒ 停
        if name_idx < 0 and not codes:
            break                     # 既无入口名又无码 ⇒ 不是数据行 ⇒ 表结束
        if name_idx >= 0:
            cur = Row(toks[name_idx], i + 1)
            rows.append(cur)
        for tok, line in codes:
            if cur is None:
                orphans.append((line, tok))
            else:
                cur.codes.append((tok, line))
        i += 1
    return rows, orphans


def parse_matrix(lines: list[str]) -> tuple:
    """抽出失败矩阵块。返回 (rows, orphan_rows, block_line)。

    **锚点必须「对措辞不敏感」**（rev4 修复的假绿缺陷）：标题记号在头文件里
    可能出现**多次**、出现在**任何位置**——典型是头的**变更记录**里复述了
    「入口失败矩阵」这个措辞。旧实现取**全文第一个**含记号的行作锚点 ⇒ 锚点
    落到变更记录上 ⇒ 从那里往下找的**第一条分隔线**不是矩阵表的表头分隔线
    （多半是块首的 `/* ----` 开框行）⇒ 其后第一行是**块标题**而不是数据行 ⇒
    整段矩阵块被漏解析 ⇒ 该头被判成「没有矩阵块」⇒ 它引用的码**全部退回
    W002 未引用**，而门禁输出仍然是**绿**（W002 只告警、不判红）⇒ **假绿**。
    （D-10 裁定 43 ⑨ / 裁定 44 ⑦ 登记的两个真实踩坑：`Mesh/Sew.h` 批次与
    `Field/DofReorder.h` 批次。）

    ⇒ 改法：**收集全部候选行**，对每个候选各自定位其后的第一条分隔线并解析，
    取**能解析出非空表**的候选（行数最多者；再并列则取**靠后**的）⇒ 无论记号
    出现在文件头、变更记录中间还是真正的块标题处，都必然找到**真正的矩阵块**。
    ⚠ **判据口径未变**：本函数只改**块定位**这一步 —— W001/W002/W003 的定义与
      计数、`RESERVED` 登记表的「消音不消迹」行为、退出码语义一律原样。
    ⚠ **单一候选 ⇒ 行为与旧实现逐字节一致**（当前全仓每个矩阵头都只有一处
      记号 ⇒ 本次修复**不改变任何判定结果**，只堵住"记号多写一处"这条路）。
    """
    cands = [i for i, ln in enumerate(lines) if MATRIX_MARK in ln]
    if not cands:
        return [], [], 0
    best_key = None
    best = None
    for c in cands:
        rows, orphans = _parse_matrix_at(lines, c)
        if not rows and not orphans:
            continue                  # 该候选后面没有表（如变更记录里的复述）
        # 择优：**行数最多** ⇒ 并列时按孤儿行数、再按**靠后**取 ⇒ 绝不因
        # 择优而丢掉 F003（无归属码行）这类判红项。
        key = (len(rows), len(orphans), c)
        if best_key is None or key > best_key:
            best_key = key
            best = (rows, orphans, c)
    if best is None:
        # 全部候选都解析不出表 ⇒ 与旧语义一致：以**第一个**候选为块首、报空表
        # （旧实现取全文第一个记号行当锚点，解析不出东西也是这么报的）。
        rows, orphans = _parse_matrix_at(lines, cands[0])
        return rows, orphans, cands[0] + 1
    rows, orphans, c = best
    return rows, orphans, c + 1


def _legacy_anchor_rows(lines: list[str]) -> int:
    """**旧锚点逻辑**（取全文第一个含标题记号的行）解析出的行数。

    ⚠ **只用于自测对照**，不参与任何判定：保留它是为了让"反例真的咬人"这件事
    **可证** —— 若哪天有人把 `parse_matrix` 改回"取第一个记号行"，本对照会立刻
    显示"旧逻辑 0 行 / 新逻辑 N 行"，自测即红。
    """
    start = next((i for i, ln in enumerate(lines) if MATRIX_MARK in ln), -1)
    if start < 0:
        return 0
    rows, _orphans = _parse_matrix_at(lines, start)
    return len(rows)


# =============================================================================
# 短名解析
# =============================================================================
def resolve_code(token: str, ctx: set, known: set, archived: set):
    """把矩阵里的码记号解析成登记表里的全名。

    返回 (全名, 来源, 候选集)：
      · (None, "dangling", ())     —— 公共状态面查无此码
      · ("", "ambiguous", 候选集)  —— 短名匹配多个码且头内上下文无法消歧
      · (全名, "registry"|"local"|"alias", ())
    来源：`registry`（已归档进 Status.h）/ `local`（就地定义未归档）/
    `alias`（登记别名）。
    """
    if token.startswith(XF_PREFIX):
        if token not in known:
            return None, "dangling", ()
        return token, ("registry" if token in archived else "local"), ()
    cands = sorted(c for c in known
                   if c == XF_PREFIX + token or c.endswith("_" + token))
    if len(cands) == 1:
        return cands[0], "registry", ()
    if len(cands) > 1:
        narrowed = [c for c in cands if c in ctx]
        if len(narrowed) == 1:
            return narrowed[0], "registry", ()
        return "", "ambiguous", cands
    alias = ALIASES.get(token)
    if alias:
        return alias[0], "alias", ()
    return None, "dangling", ()


# =============================================================================
# 主体
# =============================================================================
class Finding:
    __slots__ = ("path", "line", "rule", "msg", "kind")

    def __init__(self, path: str, line: int, rule: str, msg: str,
                 kind: str = "warn") -> None:
        self.path, self.line, self.rule, self.msg, self.kind = path, line, rule, msg, kind

    def __str__(self) -> str:
        return f"{self.path}:{self.line}: [{self.rule}] {self.msg}"


def _rel(root: pathlib.Path, path: pathlib.Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()


def _layer_of(root: pathlib.Path, path: pathlib.Path) -> str:
    """取「层」名：`src/Linalg/Solve/Solve.cpp` → `Linalg`；`include/XF/Core/Mem.h`
    → `Core`。用于判断两个文件是否同层。"""
    try:
        parts = path.relative_to(root).parts
    except ValueError:
        return ""
    if not parts:
        return ""
    if parts[0] == "include" and len(parts) > 2:
        return parts[2]
    if parts[0] == "src" and len(parts) > 1:
        return parts[1]
    return parts[0]


def analyze(root: pathlib.Path) -> dict:
    """扫整棵树：解析登记表 → 解析各头矩阵 → 双向对账 → 实现落差。"""
    inc = root / "include" / "XF"
    headers: list[pathlib.Path] = []
    if inc.is_dir():
        headers = sorted(p for p in inc.rglob("*.h") if p.is_file())
    status = root / STATUS_REL
    if not status.is_file():
        raise SystemExit(2)
    if not headers:
        raise SystemExit(2)

    reg = parse_registry(status)
    if not reg.codes:
        raise SystemExit(2)

    # 公共状态面：登记表 ∪ 公共头就地定义的码
    local: dict = {}
    for h in headers:
        local.update(parse_local_codes(h, reg))
    known = set(reg.codes) | set(local)

    violations: list[Finding] = []
    warnings: list[Finding] = []
    registered: list[Finding] = []
    referenced: set = set()
    matrix_heads = 0
    alias_hits: dict = {}
    reserved_hits: dict = {}
    matrix_promises: list = []   # [(头相对路径, 入口名, [(码全名, 行号)])]

    for h in headers:
        rel = _rel(root, h)
        lines = _read_lines(h)
        rows, orphans, block_line = parse_matrix(lines)
        if not rows and not orphans:
            continue
        matrix_heads += 1
        ctx = set(XF_NAME_RE.findall("\n".join(lines)))

        for line, tok in orphans:
            violations.append(Finding(
                rel, line, RULE_ORPHAN,
                f"矩阵行只有码 `{tok}` 却没有入口名 ⇒ 该码无处归属（读者不知它属于谁）",
                "violation"))

        for row in rows:
            row_promises: list = []
            for tok, line in row.codes:
                name, info, cands = resolve_code(tok, ctx, known, set(reg.codes))
                if info == "ambiguous":
                    violations.append(Finding(
                        rel, line, RULE_AMBIGUOUS,
                        f"入口 `{row.entry}` 的矩阵行里短名 `{tok}` 歧义："
                        f"同时匹配 {'、'.join(cands)}，且本头正文无法消歧 "
                        f"⇒ 读者无从知道是哪一个码",
                        "violation"))
                    continue
                if name is None:
                    violations.append(Finding(
                        rel, line, RULE_DANGLING,
                        f"入口 `{row.entry}` 的矩阵行引用了悬空码 `{tok}`："
                        f"公共状态面（Core/Status.h 段内码表 + 公共头就地定义）"
                        f"无此码 ⇒ 调用方按它写 switch 会落进 default",
                        "violation"))
                    continue
                referenced.add(name)
                row_promises.append((name, line))
                if info == "alias":
                    alias_hits[tok] = (name, ALIASES[tok][1])
                    registered.append(Finding(
                        rel, line, "已登记",
                        f"入口 `{row.entry}` 的矩阵行用了短名 `{tok}`，"
                        f"按登记解释为 `{name}`（全仓无此短名对应的码）",
                        "registered"))
                    continue
                if info == "local" or name in local:
                    src, sline, _seg, _num = local[name]
                    warnings.append(Finding(
                        rel, line, ADV_UNARCHIVED,
                        f"入口 `{row.entry}` 的矩阵行引用了 `{name}`，而它定义在 "
                        f"{_rel(root, src)}（第 {sline} 行）但**未归档**进 "
                        f"Core/Status.h ⇒ 不 include 该头的调用方看不到它",
                        "warn"))
                if name == "XF_OK":
                    warnings.append(Finding(
                        rel, line, ADV_OK_IN_MATRIX,
                        f"入口 `{row.entry}` 的失败矩阵里出现成功码 `XF_OK` "
                        f"⇒ 失败矩阵只应列失败码",
                        "warn"))
            matrix_promises.append((rel, row.entry, row_promises))

    # ── 反向对账（W002）：段内码未被任何矩阵引用 ─────────────────────────
    # ⚠ **W002 的判定条件一字未动**：每个未被任何矩阵引用的段内码都**照旧**
    #   出发现。`RESERVED` 表只决定它**落在汇总的哪一栏**（登记栏 = 有意保留）
    #   ⇒ 判据在表里，不在代码里；删掉登记行即恢复原样。
    for name in sorted(reg.codes):
        if name == "XF_OK" or name in referenced:
            continue
        _seg, _num, line = reg.codes[name]
        reason = RESERVED.get(name)
        if reason is not None:
            cls, body, _tok = _reserved_declaration(reason)
            # 登记栏里带上**自声明的消零条件类型** ⇒ 汇总与输出里「谁在什么条件
            # 下被判失效」**一眼可查**（声明缺失 ⇒ 显示「未声明」）。
            reserved_hits[name] = (line, cls if cls else "未声明", body)
            registered.append(Finding(
                _rel(root, status), line, "已登记",
                f"段内码 `{name}` 未被任何入口失败矩阵引用"
                f"（**登记为有意保留的预留码** ⇒ 不是缺陷；消零条件见下方登记行）",
                "registered"))
            continue
        warnings.append(Finding(
            _rel(root, status), line, ADV_UNUSED,
            f"段内码 `{name}` 未被任何入口失败矩阵引用"
            f"（可能是为未来能力预留的段内码，不是缺陷）",
            "warn"))

    # ── 登记行「是否失效」：**由登记行自己声明**（工具**不猜**）────────────
    # ⚠ **旧机制（已废）**：「该码被矩阵引用 ⇒ 消零条件已达成 ⇒ 登记行成死代码」
    #   —— 它**假定**每行的消零条件都是「被矩阵引用」⇒ 对**合取**型 /
    #   **「判据落地」**型行是**假阳性**（`XF_SOLVER_NO_STEP` ·
    #   `XF_SOLVER_COSI_MODEL_FAIL`）⇒ 门禁输出**断言了未证实的结论**。
    # ⇒ 新机制：登记行在**值文本开头**声明其**消零条件类型**
    #   （`消零条件=<类别> | `）⇒ 工具只读**声明** ⇒ 只有声明
    #   「`消零条件=矩阵引用`」的行才参与判定 ⇒ **假阳性从根上消除**。
    # ⚠ **只提示、不改判红状态**（登记行的存废由负责人裁定）。
    # ⚠ **不在本树登记表里的键不提示**：W002 只对「登记表里的码」出发现 ⇒ 表外
    #   的键**无处可藏**（写错键名只是多一行死登记，不会藏住任何东西）⇒ 无须
    #   报警。（自测的样本树登记表里本就没有真实仓库的码 ⇒ 不提示才不噪音。）
    reserved_stale: list = []        # 失效行（自声明「消零条件=矩阵引用」且已被引用）
    reserved_referenced: dict = {}   # 已被矩阵引用、但自声明的消零条件**不是**它
    reserved_undeclared: list = []   # 未声明消零条件类型（⇒ 不参与判定）
    for name in sorted(RESERVED):
        cls, reason, token = _reserved_declaration(RESERVED[name])
        if cls is None:
            # 未声明 / 类别 token 不认识 ⇒ **不参与**判定（工具不猜）⇒ 点出来
            reserved_undeclared.append((name, token))
        if name in reserved_hits:
            continue
        if name == "XF_OK":
            continue         # `XF_OK` 被 W002 循环显式排除（它不是失败码）⇒
                              # 不是「已失效」，而是**根本不是候选** ⇒ 不提示
                              # （否则提示语会误导：「已被矩阵引用」是假话）。
        if name not in reg.codes:
            continue         # 本树登记表里没有这个码 ⇒ 键写错（不是「已失效」）
        if name not in referenced:
            continue         # 兜底：既未命中 W002、又未被矩阵引用 ⇒ 不是候选
        # 走到这里 ⇒ 该码在本树登记表里、**已被矩阵引用**（事实，非推断）。
        if cls == DECL_EXPIRES_ON_REFERENCE:
            reserved_stale.append(name)
        else:
            reserved_referenced[name] = (cls, reason)

    # ── 头与实现的落差（W003，只告警）────────────────────────────────────
    src = root / "src"
    impl_scanned = 0
    if src.is_dir():
        for cpp in sorted(p for p in src.rglob("*.cpp") if p.is_file()):
            cpp_lines = _read_lines(cpp)
            if any(STUB_MARK in ln for ln in cpp_lines):
                continue     # 生成的桩恒返 XF_NOT_IMPLEMENTED（"入口未落地"是
                              # 进度事实而非契约破缺；与 `deadopts.py` 同款纪律）
            inc_names = [m.group(1) for _, m in
                         ((i, INCLUDE_RE.match(ln)) for i, ln in _code_only(cpp_lines))
                         if m]
            heads = []
            for inc_name in inc_names:
                if not inc_name.startswith("XF/"):
                    continue
                hp = root / "include" / inc_name
                if hp.is_file() and hp not in heads:
                    heads.append(hp)
            if not heads:
                continue
            head_codes: set = set()
            used_heads: list = []
            bare_heads: list = []
            for hp in heads:
                hrows, _o, _b = parse_matrix(_read_lines(hp))
                if not hrows:
                    bare_heads.append(hp)
                    continue
                hctx = set(XF_NAME_RE.findall("\n".join(_read_lines(hp))))
                for hrow in hrows:
                    for htok, _hl in hrow.codes:
                        hname, hinfo, _hc = resolve_code(htok, hctx, known,
                                                         set(reg.codes))
                        if hname and hinfo != "ambiguous":
                            head_codes.add(hname)
                used_heads.append(hp)
            if not used_heads:
                continue
            impl_scanned += 1
            head_list = "、".join(_rel(root, h) for h in used_heads)
            # 同层的「无矩阵块」头才是真正该补表的地方（跨层的 Core/* 头没有
            # 失败矩阵是正常的）⇒ 只报同层者，避免把对账信息稀释成噪音。
            layer = _layer_of(root, cpp)
            same_layer_bare = [h for h in bare_heads if _layer_of(root, h) == layer]
            if same_layer_bare:
                head_list += ("；" + "、".join(_rel(root, h)
                                             for h in same_layer_bare)
                              + " 无矩阵块未参与对账")
            for i, ln in _code_only(cpp_lines):
                m = RETURN_CODE_RE.search(ln)
                if not m:
                    continue
                code = m.group(1)
                if code == "XF_OK":
                    continue     # 成功码不是失败码：失败矩阵**不列** XF_OK
                if code not in known or code in head_codes:
                    continue
                warnings.append(Finding(
                    _rel(root, cpp), i, ADV_IMPL_GAP,
                    f"实现返回 `{code}`，但其公共头矩阵未列该码（{head_list}）"
                    f"⇒ 头与实现有落差（公共面未承诺该码）",
                    "warn"))

    # ── 反向落差（W005，只告警）────────────────────────────────────────
    # **与 W003 方向相反**：W003 查「实现返了、头没列」；本项查「**头列了、
    # 实现从不返**」（裁定 137 登记待办 `GATE-W004-REVERSE-GAP`）。
    # ⚠ **判据口径**（只许变严 ⇒ 本项**只新增**发现，不动 W001/W002/W003/W004）：
    #   ① **范围**：矩阵行里的**入口**必须有**非桩**实现文件**真正定义**它
    #      （靠「定义式」识别，不是靠 include —— include 关系会把
    #      「只是引用了别人的头」的文件算成实现方 ⇒ 假绿）。
    #      入口**未落地**（只在桩里定义 / 根本没有实现）⇒ **不报** ——
    #      那是「入口尚未落地」的进度事实（合法状态），不是契约破缺。
    #   ② **产出判定**：实现该入口的**文件**里，从**不返回**该码
    #      （只看 `return` 位置；局部变量中转也算）。
    #   ③ **只告警、默认不判红**：「前瞻性承诺」是合法状态 ⇒ 默认判红会让
    #      门禁变成「永远红的规则」。
    # ⚠ **已登记的前瞻性承诺**（`PROMISED` 表）⇒ 发现落「登记」栏（照常打印、
    #   单列计数、`--strict` 判红、删行即恢复为普通告警）⇒ 登记 ≠ 豁免。
    entry_impls: dict = {}
    file_returns: dict = {}
    entry_names: set = {entry for _rel_p, entry, _c in matrix_promises}
    src_dir = root / "src"
    if src_dir.is_dir():
        for cpp in sorted(p for p in src_dir.rglob("*.cpp") if p.is_file()):
            cpp_lines = _read_lines(cpp)
            if any(STUB_MARK in ln for ln in cpp_lines):
                continue     # 桩：入口尚未落地（进度事实），与 W003 同款纪律
            cl = _code_only(cpp_lines)
            defined = _impl_defined_entries(cl, entry_names)
            if not defined:
                continue     # 该文件不定义任何矩阵入口 ⇒ 与反向落差无关
            rel_cpp = _rel(root, cpp)
            file_returns[rel_cpp] = _impl_returned_codes(cl)
            for name in defined:
                entry_impls.setdefault(name, []).append(rel_cpp)

    promised_hits: dict = {}
    for rel_h, entry, codes in matrix_promises:
        impls = entry_impls.get(entry)
        if not impls:
            continue         # 入口未落地 ⇒ 不在范围内（合法的前瞻性承诺）
        produced: set = set()
        for f in impls:
            produced |= file_returns.get(f, set())
        files = "、".join(impls)
        for code, line in codes:
            if code == "XF_OK":
                continue     # 成功码不是失败码（且已由 W004 单独报）
            if code in produced:
                continue     # 实现确实能返该码 ⇒ 承诺有兑现
            reason = PROMISED.get(code)
            msg = (f"入口 `{entry}` 的失败矩阵列了 `{code}`，但实现该入口的"
                   f"文件（{files}）**从不返回**该码 ⇒ 头承诺了而实现不返"
                   f"（反向落差）")
            if reason is not None:
                msg += ("（**已登记为前瞻性承诺** ⇒ 落地判据尚未落地，"
                        "不是缺陷；消零条件见下方登记行）")
                promised_hits[code] = (line, reason)
            warnings.append(Finding(rel_h, line, ADV_PROMISE_UNBACKED, msg, "warn"))

    return {
        "violations": violations,
        "warnings": warnings,
        "registered": registered,
        "headers": len(headers),
        "matrix_heads": matrix_heads,
        "no_matrix": len(headers) - matrix_heads,
        "impl_scanned": impl_scanned,
        "registry": len(reg.codes),
        "alias_hits": alias_hits,
        "reserved_hits": reserved_hits,
        "reserved_stale": reserved_stale,
        "reserved_referenced": reserved_referenced,
        "reserved_undeclared": reserved_undeclared,
        # ── W005（反向落差）──────────────────────────────────────────────
        "promise_unbacked": sum(1 for fd in warnings
                                if fd.rule == ADV_PROMISE_UNBACKED),
        "promised_hits": promised_hits,
    }


def run(root: pathlib.Path, strict: bool = False) -> tuple:
    """主体：分析 → 分类（违规 / 告警 / 已登记）→ 打印 → 退出码。"""
    res = analyze(root)
    violations = res["violations"]
    warnings = res["warnings"]
    registered = res["registered"]

    for fd in violations:
        print(f"  {fd}")
    for fd in warnings:
        print(f"  {fd}")
    for fd in registered:
        print(f"  {fd}")

    def tally(items) -> str:
        n: dict = {}
        for fd in items:
            n[fd.rule] = n.get(fd.rule, 0) + 1
        return "、".join(f"{r} {n[r]}" for r in sorted(n)) or "0"

    print(f"failmatrix: 扫描 {res['headers']} 个公共头"
          f"（{res['matrix_heads']} 个含失败矩阵块 / {res['no_matrix']} 个无块，"
          f"本门禁不覆盖）/ 状态码登记表 {res['registry']} 码 / "
          f"实现文件 {res['impl_scanned']} 个")
    print(f"failmatrix: 发现 {len(violations)} 处违规（{tally(violations)}）；"
          f"告警 {len(warnings)} 处（{tally(warnings)}）；"
          f"登记 {len(registered)} 处（别名 {len(res['alias_hits'])} 项、"
          f"预留 {len(res['reserved_hits'])} 项）")
    print(f"failmatrix: W005 反向落差（头列了码 / 实现从不返回）："
          f"{res['promise_unbacked']} 处"
          f"（其中登记为「前瞻性承诺」{len(res['promised_hits'])} 项）")
    print(f"failmatrix: 失效判定（**由登记行自声明**消零条件类型 ⇒ 工具不猜）："
          f"失效 {len(res['reserved_stale'])} 行 · "
          f"已引用未消零 {len(res['reserved_referenced'])} 行 · "
          f"未声明 {len(res['reserved_undeclared'])} 行")
    if registered:
        print("  ⚠ 登记项**不是豁免**：每次运行照常打印，`--strict` 可令其判红，"
              "删掉登记行即恢复判红")
        for tok, (name, reason) in sorted(res["alias_hits"].items()):
            print(f"  ⚠ 登记别名 `{tok}` → `{name}`：{reason}")
        for code, (_line, cls, reason) in sorted(res["reserved_hits"].items()):
            print(f"  ⚠ 登记预留 `{code}`（消零条件类型：**{cls}**）：{reason}")
    for code, (_line, reason) in sorted(res["promised_hits"].items()):
        print(f"  ⚠ 登记前瞻承诺 `{code}`：{reason}")
    for code in res["reserved_stale"]:
        print(f"  ⚠ 登记预留 `{code}` **已被矩阵引用** ⇒ 该登记行**自声明**的消零"
              "条件**就是**「被矩阵引用」⇒ **消零条件已达成** ⇒ 该登记行**成死行**"
              " ⇒ **建议删行**（只提示，不改判红状态；删行后该码退回 W002 告警）")
    for code, (cls, reason) in sorted(res["reserved_referenced"].items()):
        print(f"  ⚠ 登记预留 `{code}` **已被矩阵引用** ⇒ 该登记行**对本码已无作用**"
              "（W002 不再需要它消音）⇒ 但本行**自声明**的消零条件类型是"
              f"「**{cls}**」（**不是**「被矩阵引用」）⇒ **未消零** ⇒ "
              "**不是失效行**（保留）")
        print(f"      该行的消零条件全文：消零条件={cls} | {reason}")
    for code, token in res["reserved_undeclared"]:
        print(f"  ⚠ 登记预留 `{code}` **未声明消零条件类型** ⇒ 该行**不参与**「失效」"
              "判定（工具**不猜**消零条件 ⇒ 保守不报）⇒ 请在其值文本开头补上"
              " `消零条件=<类别> | `（合法类别："
              + "、".join(DECL_CLASSES) + "）"
              + (f"（当前声明的类别 token「{token}」不在合法类别里）" if token else ""))
    if strict and (warnings or registered):
        print(f"  ⚠ `--strict`：{len(warnings)} 处告警 + {len(registered)} 处登记项一并判红")
    code = 1 if (violations or (strict and (warnings or registered))) else 0
    return code, res


# =============================================================================
# 自测：反例样本（`--selftest`）
# -----------------------------------------------------------------------------
# 样本只落在**系统临时目录**（`tempfile.TemporaryDirectory`），跑完即删 ⇒
# 绝不污染仓库。⚠ 仓库内的 `tests/Gate/cases/*.h.in` 是**另一套**物料：它们是
# C++ 侧反例测试集的片段，路径必须在 `${CMAKE_BINARY_DIR}` 沙箱里（否则
# `lint.py` 的 L005 对 `/tests/` 路径整条豁免 ⇒ 反例永远抓不到）。
# =============================================================================
SAMPLE_STATUS = """/*==== 自测样本：状态码登记表 ====*/
#ifndef XF_CORE_STATUS_H
#define XF_CORE_STATUS_H
#define XF_SEG_CORE   0x0000
#define XF_SEG_MATH   0x0001
#define XF_SEG_LINALG 0x0002
#define XF_MAKE_STATUS(seg, no) ((seg) << 16 | (no))
#define XF_OK                (0)
#define XF_BAD_PARAM         XF_MAKE_STATUS(XF_SEG_CORE, 1)
#define XF_OVERFLOW          XF_MAKE_STATUS(XF_SEG_CORE, 2)
#define XF_STALE_HANDLE      XF_MAKE_STATUS(XF_SEG_CORE, 3)
#define XF_NOT_IMPLEMENTED   XF_MAKE_STATUS(XF_SEG_CORE, 5)
#define XF_MATH_SINGULAR     XF_MAKE_STATUS(XF_SEG_MATH, 1)
#define XF_LINALG_SINGULAR   XF_MAKE_STATUS(XF_SEG_LINALG, 1)
#endif
"""

# 正例样本的登记表**只含矩阵里真用到的码** ⇒ 反向对账（W002）零告警
SAMPLE_STATUS_GOOD = """/*==== 自测样本：状态码登记表（正例）====*/
#ifndef XF_CORE_STATUS_H
#define XF_CORE_STATUS_H
#define XF_SEG_CORE   0x0000
#define XF_MAKE_STATUS(seg, no) ((seg) << 16 | (no))
#define XF_OK                (0)
#define XF_BAD_PARAM         XF_MAKE_STATUS(XF_SEG_CORE, 1)
#define XF_OVERFLOW          XF_MAKE_STATUS(XF_SEG_CORE, 2)
#endif
"""

SAMPLE_HEADER_GOOD = """/*==== 自测样本：合规的失败矩阵 ====*/
#ifndef XF_LINALG_DEMO_H
#define XF_LINALG_DEMO_H
/* ---------------------------------------------------------------------------
 *  入口失败矩阵
 *
 *   入口              失败状态码            出参
 *   ---------------- ---------------------- --------
 *   XfDemo_Run        BAD_PARAM / OVERFLOW   保持原值
 *   ---------------- ---------------------- --------
 * ------------------------------------------------------------------------- */
#endif
"""

SAMPLE_HEADER_BAD = """/*==== 自测样本：违规的失败矩阵 ====*/
#ifndef XF_LINALG_DEMO_H
#define XF_LINALG_DEMO_H
#define XF_DEMO_ONLY XF_MAKE_STATUS(XF_SEG_CORE, 9)
/* ---------------------------------------------------------------------------
 *  入口失败矩阵
 *
 *   入口              失败状态码                          出参
 *   ---------------- ------------------------------------ --------
 *   OVERFLOW                                             保持原值
 *   XfDemo_Run        BAD_PARAM / XF_NO_SUCH_CODE /      保持原值
 *                     SINGULAR / XF_DEMO_ONLY / XF_OK
 *   ---------------- ------------------------------------ --------
 * ------------------------------------------------------------------------- */
#endif
"""

SAMPLE_HEADER_ALIAS = """/*==== 自测样本：登记别名（SELFTEST_ALIAS）====*/
#ifndef XF_LINALG_DEMO_H
#define XF_LINALG_DEMO_H
/* ---------------------------------------------------------------------------
 *  入口失败矩阵
 *
 *   入口              失败状态码                  出参
 *   ---------------- --------------------------- --------
 *   XfDemo_Run        BAD_PARAM / SELFTEST_ALIAS  保持原值
 *   ---------------- --------------------------- --------
 * ------------------------------------------------------------------------- */
#endif
"""

SAMPLE_SRC = """/*==== 自测样本：实现 ====*/
#include "XF/Linalg/Demo.h"
int32_t XfDemo_Run(void)
{
    return XF_STALE_HANDLE;
}
"""

# 预留码登记样本：矩阵**只**列 `BAD_PARAM` ⇒ 其余段内码（含自测专用的
# `XF_LINALG_SINGULAR`）都落在 W002 上 ⇒ 登记机制的反例可被触发。
SAMPLE_HEADER_RESERVED = """/*==== 自测样本：段内预留码（登记）====*/
#ifndef XF_LINALG_DEMO_H
#define XF_LINALG_DEMO_H
/* ---------------------------------------------------------------------------
 *  入口失败矩阵
 *
 *   入口              失败状态码            出参
 *   ---------------- ---------------------- --------
 *   XfDemo_Run        BAD_PARAM             保持原值
 *   ---------------- ---------------------- --------
 * ------------------------------------------------------------------------- */
#endif
"""

# 正例样本的实现：**矩阵里列的码都真返** ⇒ 头与实现无落差（W003 零告警）
# 且**反向落差**也零告警（W005 零告警：矩阵列的码，实现确实能返）。
# ⚠ **两个分支都要返**：矩阵列了 `BAD_PARAM` 与 `OVERFLOW` 两个码 ⇒ 实现必须
#   **两个都能返**（只返一个 ⇒ 另一个落「头承诺了 / 实现不返」⇒ W005 命中）。
SAMPLE_SRC_GOOD = """/*==== 自测样本：实现（正例）====*/
#include "XF/Linalg/Demo.h"
int32_t XfDemo_Run(void)
{
    if (xfDemoMode() == 1) {
        return XF_OVERFLOW;
    }
    return XF_BAD_PARAM;
}
"""

# 反向落差（W005）的**真阳性**样本：矩阵列了 `OVERFLOW`，实现**从不返回**它
# （只返 `BAD_PARAM`）⇒ 必须被 W005 抓到。
SAMPLE_HEADER_PROMISE = """/*==== 自测样本：头承诺了码 / 实现不返（反向落差真阳性）====*/
#ifndef XF_LINALG_DEMO_H
#define XF_LINALG_DEMO_H
/* ---------------------------------------------------------------------------
 *  入口失败矩阵
 *
 *   入口              失败状态码            出参
 *   ---------------- ---------------------- --------
 *   XfDemo_Run        BAD_PARAM / OVERFLOW   保持原值
 *   ---------------- ---------------------- --------
 * ------------------------------------------------------------------------- */
#endif
"""

SAMPLE_SRC_PROMISE = """/*==== 自测样本：实现（反向落差真阳性：从不返 OVERFLOW）====*/
#include "XF/Linalg/Demo.h"
int32_t XfDemo_Run(void)
{
    return XF_BAD_PARAM;
}
"""

# 前瞻性承诺登记（W005 的登记联动）样本：矩阵列了 `XF_MATH_SINGULAR`，实现不返
# ⇒ 登记该码后，发现应落「登记」栏（标注 + 单列计数）。
SAMPLE_HEADER_PROMISED = """/*==== 自测样本：头承诺了码 / 实现不返（登记为前瞻性承诺）====*/
#ifndef XF_LINALG_DEMO_H
#define XF_LINALG_DEMO_H
/* ---------------------------------------------------------------------------
 *  入口失败矩阵
 *
 *   入口              失败状态码                   出参
 *   ---------------- ------------------------------ --------
 *   XfDemo_Run        BAD_PARAM / XF_MATH_SINGULAR  保持原值
 *   ---------------- ------------------------------ --------
 * ------------------------------------------------------------------------- */
#endif
"""

SAMPLE_SRC_PROMISED = """/*==== 自测样本：实现（登记样本：从不返 XF_MATH_SINGULAR）====*/
#include "XF/Linalg/Demo.h"
int32_t XfDemo_Run(void)
{
    return XF_BAD_PARAM;
}
"""

# 锚点撞车样本：标题记号在**变更记录**里也出现一次（真实踩坑形态）⇒ 旧的
# 锚点逻辑（取**全文第一个**含记号的行）会把锚点落到变更记录上 ⇒ 从那里往下
# 找的第一条分隔线是块首的 `/* ----` 开框行 ⇒ 其后第一行是**块标题**而非数据
# 行 ⇒ 整段矩阵块被漏解析 ⇒ 该头被判成「没有矩阵块」⇒ 它引用的码全部退回
# W002（只告警）⇒ 门禁仍然**绿** ⇒ 假绿。
# ⚠ 这里的写法刻意**复刻真实头文件的布局**（变更记录在顶部注释块内、矩阵块
#   在其下方数百行处、块首带 `/* ----` 开框行）⇒ 旧逻辑必然咬不中真正的表。
SAMPLE_HEADER_ANCHOR_CLASH = """/*==== 自测样本：变更记录里复述了标题记号 ====*/
#ifndef XF_LINALG_DEMO_H
#define XF_LINALG_DEMO_H
/* ---------------------------------------------------------------------------
 *  变更:
 *      2026-10-20  rev9  补记：本次一并复核了「入口失败矩阵」块的措辞。
 * ========================================================================== */
#include "XF/Core/Status.h"
/* ---------------------------------------------------------------------------
 *  入口失败矩阵
 *
 *   入口              失败状态码            出参
 *   ---------------- ---------------------- --------
 *   XfDemo_Run        BAD_PARAM / OVERFLOW   保持原值
 *   ---------------- ---------------------- --------
 * ------------------------------------------------------------------------- */
#endif
"""


def _write_sample(base: pathlib.Path, status: str, header: str,
                  src: str) -> pathlib.Path:
    """在临时目录里造一份样本树（**不落进仓库**）。"""
    inc = base / "include" / "XF" / "Core"
    lin = base / "include" / "XF" / "Linalg"
    sdir = base / "src" / "Linalg"
    for d in (inc, lin, sdir):
        d.mkdir(parents=True, exist_ok=True)
    (inc / "Status.h").write_bytes(status.encode("utf-8"))
    (lin / "Demo.h").write_bytes(header.encode("utf-8"))
    (sdir / "Demo.cpp").write_bytes(src.encode("utf-8"))
    return base


def selftest() -> int:
    """跑一遍**反例**：造违规样本 ⇒ 每条规则都必须被抓到；再造干净样本 ⇒ 零发现。

    这是 `lint.py` 头注那条纪律（「任何一条规则的"新增即红"承诺，都必须有一条
    能触发它的反例测试」，否则该规则视为未验证）在本工具上的落实。
    """
    ok = True
    with tempfile.TemporaryDirectory(prefix="failmatrix_selftest_") as tmp:
        base = pathlib.Path(tmp)
        good = _write_sample(base / "good", SAMPLE_STATUS_GOOD,
                             SAMPLE_HEADER_GOOD, SAMPLE_SRC_GOOD)
        bad = _write_sample(base / "bad", SAMPLE_STATUS,
                            SAMPLE_HEADER_BAD, SAMPLE_SRC)
        alias = _write_sample(base / "alias", SAMPLE_STATUS,
                              SAMPLE_HEADER_ALIAS, SAMPLE_SRC_GOOD)
        reserved = _write_sample(base / "reserved", SAMPLE_STATUS,
                                 SAMPLE_HEADER_RESERVED, SAMPLE_SRC_GOOD)
        promise = _write_sample(base / "promise", SAMPLE_STATUS,
                                 SAMPLE_HEADER_PROMISE, SAMPLE_SRC_PROMISE)
        promised = _write_sample(base / "promised", SAMPLE_STATUS,
                                 SAMPLE_HEADER_PROMISED, SAMPLE_SRC_PROMISED)

        print("failmatrix --selftest: 违规样本树（系统临时目录，跑完即删）")
        code_bad, res_bad = run(bad)
        rules = {fd.rule for fd in res_bad["violations"]}
        rules |= {fd.rule for fd in res_bad["warnings"]}
        print(f"failmatrix --selftest: 违规样本命中规则 {sorted(rules)}"
              f"（退出码 {code_bad}）")
        for want in (RULE_DANGLING, RULE_AMBIGUOUS, RULE_ORPHAN,
                     ADV_UNARCHIVED, ADV_UNUSED, ADV_IMPL_GAP, ADV_OK_IN_MATRIX,
                     ADV_PROMISE_UNBACKED):
            if want not in rules:
                print(f"  ✘ 反例未触发 {want} —— 该规则视为**未验证**",
                      file=sys.stderr)
                ok = False
        if code_bad == 0:
            print("  ✘ 违规样本未判红", file=sys.stderr)
            ok = False

        print("failmatrix --selftest: 正例样本树")
        code_good, res_good = run(good)
        n_good = len(res_good["violations"]) + len(res_good["warnings"])
        print(f"failmatrix --selftest: 正例样本发现 {n_good} 处（退出码 {code_good}）")
        if n_good or code_good:
            print("  ✘ 正例样本被误报（规则不是「永远红」）", file=sys.stderr)
            ok = False

        # ── 反例：**锚点撞车**（标题记号在变更记录里也出现）────────────────
        # 真实踩坑形态：头的变更记录里复述了标题记号 ⇒ 旧锚点逻辑（取全文第一个
        # 含记号的行）把锚点落到文件头 ⇒ 整段矩阵块被漏解析 ⇒ 该头被判成「没有
        # 矩阵块」⇒ 它引用的码全部退回 W002（只告警）⇒ 门禁仍然**绿** ⇒ 假绿。
        clash = SAMPLE_HEADER_ANCHOR_CLASH.splitlines()
        n_new = len(parse_matrix(clash)[0])
        n_legacy = _legacy_anchor_rows(clash)
        n_ref = len(parse_matrix(SAMPLE_HEADER_GOOD.splitlines())[0])
        print(f"failmatrix --selftest: 锚点撞车样本 旧逻辑 {n_legacy} 行 / "
              f"新逻辑 {n_new} 行（正例 {n_ref} 行）")
        if n_legacy == n_new:
            print("  ✘ 锚点撞车样本区分不了新旧锚点逻辑（反例不咬人 ⇒ 修复无牙齿）",
                  file=sys.stderr)
            ok = False
        if n_new != n_ref:
            print("  ✘ 锚点撞车后矩阵块被漏解析（表行数与正例不一致 ⇒ 假绿仍在）",
                  file=sys.stderr)
            ok = False

        # 幂等：同一棵树跑两次，输出必须逐字节相同
        out1 = _capture(good)
        out2 = _capture(good)
        if out1 != out2:
            print("  ✘ 两次运行输出不一致（幂等性破）", file=sys.stderr)
            ok = False
        else:
            print("failmatrix --selftest: 幂等性（两次运行输出逐字节相同）通过")

        # 登记别名：默认不判红，`--strict` 下判红（登记 ≠ 豁免）
        # ⚠ **登记项在运行时现造**（与 `tools/deadopts.py` 的自证同款）：真实的
        #   `ALIASES` 表当前是**空的**（`NOT_IMPL` 已消零）⇒ 不能依赖表里恰好有
        #   某一条 ⇒ 自测临时登记一个**自测专用**短名，跑完即撤 ⇒ 机制本身
        #   （照常打印 / 默认不判红 / `--strict` 判红）始终有反例覆盖。
        ALIASES[SELFTEST_ALIAS] = ("XF_NOT_IMPLEMENTED",
                                   "自测用的登记项（登记 ≠ 豁免）")
        try:
            code_alias, res_alias = run(alias)
            print(f"failmatrix --selftest: 别名样本登记 {len(res_alias['registered'])} 处"
                  f"（退出码 {code_alias}）")
            if not res_alias["registered"]:
                print("  ✘ 登记别名未被识别", file=sys.stderr)
                ok = False
            if code_alias != 0:
                print("  ✘ 登记别名被判红（登记 ≠ 豁免 ⇒ 默认不该判红）",
                      file=sys.stderr)
                ok = False
            code_strict, _ = run(alias, strict=True)
            print(f"failmatrix --selftest: 别名样本加 `--strict` 退出码 {code_strict}"
                  f"（应非 0：登记项不得被吞掉）")
            if code_strict == 0:
                print("  ✘ `--strict` 未让登记项判红 ⇒ 登记项被吞掉了",
                      file=sys.stderr)
                ok = False
        finally:
            ALIASES.pop(SELFTEST_ALIAS, None)

        # ── 段内预留码登记（`RESERVED`）的**反例** ─────────────────────────
        # 纪律与 `ALIASES` 同款：照常打印 / 单列计数 / 默认不判红 / `--strict`
        # 判红 / **删行即恢复**。
        # ⚠ **登记项在运行时现造**（与 `ALIASES` 的自证同款）：真实的
        #   `RESERVED` 表里当前有若干条 C 类预留码，但自测**不得依赖表里恰好
        #   有某一条**（将来各条全被消零 ⇒ 机制仍必须有反例覆盖）⇒ 运行时
        #   临时登记一个**自测专用**的样本段内码，跑完即撤。
        RESERVED[SELFTEST_RESERVED] = ("消零条件=矩阵引用 | 自测用的登记项（登记 ≠ 豁免）："
                                        "消零条件 = 该码被矩阵引用")
        try:
            code_res, res_res = run(reserved)
            print(f"failmatrix --selftest: 预留样本登记 "
                  f"{len(res_res['reserved_hits'])} 处（退出码 {code_res}）")
            if not res_res["reserved_hits"]:
                print("  ✘ 登记预留未被识别", file=sys.stderr)
                ok = False
            if len(res_res["reserved_hits"]) != 1:
                print("  ✘ 登记预留未单列计数（与告警混在一起）", file=sys.stderr)
                ok = False
            # 反例 ①：登记项**照常打印**（登记 ≠ 豁免 ⇒ 不许静默放过）
            printed_res = _capture(reserved)
            if SELFTEST_RESERVED not in printed_res:
                print("  ✘ 登记预留项没有被打印出来（登记 ≠ 静默放过）",
                      file=sys.stderr)
                ok = False
            # 反例 ②：登记项**不落在告警栏**（与「待处理」告警在输出上分开）
            if any(SELFTEST_RESERVED in fd.msg for fd in res_res["warnings"]):
                print("  ✘ 登记预留项仍落在告警栏（未与真缺陷分开）",
                      file=sys.stderr)
                ok = False
            if code_res != 0:
                print("  ✘ 登记预留被判红（登记 ≠ 豁免 ⇒ 默认不该判红）",
                      file=sys.stderr)
                ok = False
            # 反例 ③：`--strict` 下登记项判红（登记项不得被吞掉）
            code_res_strict, _ = run(reserved, strict=True)
            print(f"failmatrix --selftest: 预留样本加 `--strict` 退出码 "
                  f"{code_res_strict}（应非 0：登记项不得被吞掉）")
            if code_res_strict == 0:
                print("  ✘ `--strict` 未让登记预留项判红 ⇒ 登记项被吞掉了",
                      file=sys.stderr)
                ok = False
        finally:
            RESERVED.pop(SELFTEST_RESERVED, None)

        # 反例 ④：**删行即恢复** —— 删掉登记行 ⇒ 该码退回 W002 告警（判据恢复
        #   原样，`--strict` 下仍判红 ⇒ 原判红行为一字恢复）。
        code_del, res_del = run(reserved, strict=True)
        printed_del = _capture(reserved)
        print(f"failmatrix --selftest: 删掉登记行后 `--strict` 退出码 {code_del}"
              f"（应非 0：原判红行为恢复）")
        if res_del["reserved_hits"]:
            print("  ✘ 删掉登记行后仍被判为登记项（删行即恢复失效）",
                  file=sys.stderr)
            ok = False
        if not any(SELFTEST_RESERVED in fd.msg and fd.rule == ADV_UNUSED
                   for fd in res_del["warnings"]):
            print("  ✘ 删掉登记行后未退回 W002 告警（判据未恢复原样）",
                  file=sys.stderr)
            ok = False
        if "[已登记]" in printed_del:
            print("  ✘ 删掉登记行后仍按登记项打印（判据未恢复原样）",
                  file=sys.stderr)
            ok = False
        if code_del == 0:
            print("  ✘ 删掉登记行后 `--strict` 不再判红（原判红行为未恢复）",
                  file=sys.stderr)
            ok = False

        # 反例 ⑤：**失效行的判定由登记行自声明**（**真阳性**）—— 登记行**自声明**
        #   `消零条件=矩阵引用` ⇒ 该码已被矩阵引用 ⇒ 消零条件达成 ⇒ 登记行成死
        #   代码 ⇒ **必须被点出**（防「登记行悄悄失效」）。
        # ⚠ **登记项在运行时现造**（与 `ALIASES`/`PROMISED` 的自证同款）⇒ 机制
        #   始终有反例覆盖，哪怕将来真实表里各条都被消零。
        RESERVED["XF_BAD_PARAM"] = ("消零条件=矩阵引用 | "
                                    "自测用的失效登记项（该码已被矩阵引用）")
        try:
            _code_stale, res_stale = run(reserved)
            print(f"failmatrix --selftest: 失效登记行（自声明「消零条件=矩阵引用」）"
                  f" {len(res_stale['reserved_stale'])} 项（应被点出 ⇒ 建议删行）")
            if "XF_BAD_PARAM" not in res_stale["reserved_stale"]:
                print("  ✘ 失效登记行未被点出（登记行会悄悄失效）",
                      file=sys.stderr)
                ok = False
            if "XF_BAD_PARAM" in res_stale["reserved_hits"]:
                print("  ✘ 失效登记行被算成命中（登记计数会虚高）",
                      file=sys.stderr)
                ok = False
            if "XF_BAD_PARAM" in res_stale["reserved_referenced"]:
                print("  ✘ 失效登记行被算成「已引用未消零」（两栏互斥被破坏）",
                      file=sys.stderr)
                ok = False
            printed_stale = _capture(reserved)
            if "建议删行" not in printed_stale:
                print("  ✘ 失效提示语未给出「建议删行」（提示失去可执行性）",
                      file=sys.stderr)
                ok = False
        finally:
            RESERVED.pop("XF_BAD_PARAM", None)

        # 反例 ⑥：**假阳性**（本项要修的正是它）—— 登记行**自声明**
        #   `消零条件=合取`（或「判据落地」）⇒ 「已被矩阵引用」**不构成**消零
        #   ⇒ **不得**被点成死行。
        # ⚠ 旧机制在这里是**假阳性**（工具拿「被矩阵引用」当消零信号 ⇒ 与逐行
        #   消零条件**不同源**）⇒ 本反例就是「假阳性已消除」的牙齿。
        RESERVED["XF_BAD_PARAM"] = ("消零条件=合取 | "
                                    "自测用的合取型登记项（消零条件 = 判据落地 且 矩阵列码）")
        try:
            _code_fp, res_fp = run(reserved)
            print(f"failmatrix --selftest: 假阳性样本（自声明「消零条件=合取」）"
                  f" 失效 {len(res_fp['reserved_stale'])} 项（应为 0）")
            if res_fp["reserved_stale"]:
                print("  ✘ 合取型登记行被点成死行（旧启发式的假阳性未消除）",
                      file=sys.stderr)
                ok = False
            printed_fp = _capture(reserved)
            if "建议删行" in printed_fp:
                print("  ✘ 合取型登记行仍被提示「建议删行」（假阳性未消除）",
                      file=sys.stderr)
                ok = False
            if "XF_BAD_PARAM" not in res_fp["reserved_referenced"]:
                print("  ✘ 已引用但未消零的登记行未被单列（消音不消迹被破坏）",
                      file=sys.stderr)
                ok = False
        finally:
            RESERVED.pop("XF_BAD_PARAM", None)

        # 反例 ⑦：**未声明**消零条件类型的登记行 ⇒ **不参与**判定（工具**不猜**
        #   ⇒ 保守不报）⇒ 不得被点成死行，且**必须被显式点出**（拼错前缀不会
        #   静默漏检）。
        RESERVED["XF_BAD_PARAM"] = "自测用的未声明登记项（没有声明前缀）"
        try:
            _code_un, res_un = run(reserved)
            print(f"failmatrix --selftest: 未声明登记行 "
                  f"{len(res_un['reserved_undeclared'])} 项（应被点出 ⇒ 补声明）")
            if res_un["reserved_stale"]:
                print("  ✘ 未声明的登记行被点成死行（工具不该猜消零条件）",
                      file=sys.stderr)
                ok = False
            if not any(name == "XF_BAD_PARAM"
                       for name, _tok in res_un["reserved_undeclared"]):
                print("  ✘ 未声明的登记行未被点出（拼错前缀会静默漏检）",
                      file=sys.stderr)
                ok = False
        finally:
            RESERVED.pop("XF_BAD_PARAM", None)

        # 反例 ⑧：**同一棵树里两行并存** ⇒ 判定必须**逐行**（一行声明
        #   「消零条件=矩阵引用」⇒ 失效；另一行声明「消零条件=判据落地」⇒ 不失效）
        #   ⇒ 证明判定是**按登记行自声明**走的，不是「全表一刀切」。
        RESERVED["XF_BAD_PARAM"] = ("消零条件=矩阵引用 | 自测：声明「消零条件=矩阵引用」")
        RESERVED["XF_OVERFLOW"] = ("消零条件=判据落地 | 自测：声明「消零条件=判据落地」")
        try:
            _code_mix, res_mix = run(promise)
            print(f"failmatrix --selftest: 同树并存样本 失效 "
                  f"{len(res_mix['reserved_stale'])} 项（应恰为 1：只有声明"
                  f"「消零条件=矩阵引用」的那一行）")
            if res_mix["reserved_stale"] != ["XF_BAD_PARAM"]:
                print("  ✘ 判定不是逐行按自声明走（真阳性/假阳性未分开）",
                      file=sys.stderr)
                ok = False
            if "XF_OVERFLOW" in res_mix["reserved_referenced"]:
                pass          # 「判据落地」型行**应当**落在「已引用未消零」栏
            else:
                print("  ✘ 判据落地型登记行未落在「已引用未消零」栏",
                      file=sys.stderr)
                ok = False
        finally:
            RESERVED.pop("XF_BAD_PARAM", None)
            RESERVED.pop("XF_OVERFLOW", None)

        # ── 反向落差（W005）的**反例**：真阳性 / 假阳性 / 登记联动 ─────────
        # 纪律：`lint.py` 头注那条「任何一条规则的"新增即红"承诺，都必须有一条
        #   能触发它的反例测试」⇒ 本项必须有**真阳性**（抓到）与**假阳性**
        #   （抓不到）两条反例，否则该规则视为**未验证**。
        code_promise, res_promise = run(promise)
        w005 = [fd for fd in res_promise["warnings"]
                if fd.rule == ADV_PROMISE_UNBACKED]
        print(f"failmatrix --selftest: 反向落差真阳性样本 W005 {len(w005)} 处"
              f"（应恰为 1：头列了 `XF_OVERFLOW` 而实现从不返它）")
        if len(w005) != 1 or "XF_OVERFLOW" not in w005[0].msg:
            print("  ✘ 反向落差真阳性未被抓到（或条数不对）", file=sys.stderr)
            ok = False
        if code_promise != 0:
            print("  ✘ 反向落差被判红（「前瞻性承诺」是合法状态 ⇒ 默认不判红）",
                  file=sys.stderr)
            ok = False
        code_promise_strict, _ = run(promise, strict=True)
        print(f"failmatrix --selftest: 反向落差样本加 `--strict` 退出码 "
              f"{code_promise_strict}（应非 0：告警不得被吞掉）")
        if code_promise_strict == 0:
            print("  ✘ `--strict` 未让反向落差判红 ⇒ 该告警被吞掉了",
                  file=sys.stderr)
            ok = False
        # **假阳性**：头列了码 + 实现**真返**它 ⇒ 不得被发现
        w005_good = [fd for fd in res_good["warnings"]
                     if fd.rule == ADV_PROMISE_UNBACKED]
        print(f"failmatrix --selftest: 正例样本 W005 {len(w005_good)} 处"
              f"（应为 0：头列的码实现都真返）")
        if w005_good:
            print("  ✘ 反向落差被误报（头列了码且实现真返）", file=sys.stderr)
            ok = False

        # **登记联动**（`PROMISED` 表）：已登记的前瞻性承诺 ⇒ 发现标注「已登记」
        #   + 单列计数；**删行即恢复**为普通告警（纪律与 `ALIASES`/`RESERVED` 同款）。
        PROMISED[SELFTEST_PROMISED] = ("自测用的前瞻性承诺登记项（登记 ≠ 豁免）："
                                       "消零条件 = 该码被实现返出")
        try:
            _code_pm, res_pm = run(promised)
            print(f"failmatrix --selftest: 前瞻性承诺登记命中 "
                  f"{len(res_pm['promised_hits'])} 项（应非 0）")
            if SELFTEST_PROMISED not in res_pm["promised_hits"]:
                print("  ✘ 前瞻性承诺登记未被识别", file=sys.stderr)
                ok = False
            if not any("已登记为前瞻性承诺" in fd.msg
                       for fd in res_pm["warnings"]
                       if fd.rule == ADV_PROMISE_UNBACKED):
                print("  ✘ 已登记的前瞻性承诺未被标注", file=sys.stderr)
                ok = False
        finally:
            PROMISED.pop(SELFTEST_PROMISED, None)
        _code_pm2, res_pm2 = run(promised)
        if SELFTEST_PROMISED in res_pm2["promised_hits"]:
            print("  ✘ 删掉登记行后仍被判为登记项（删行即恢复失效）",
                  file=sys.stderr)
            ok = False
        if any("已登记为前瞻性承诺" in fd.msg for fd in res_pm2["warnings"]):
            print("  ✘ 删掉登记行后仍按登记项标注（删行即恢复失效）",
                  file=sys.stderr)
            ok = False

        # 「基数为 0 ⇒ 判红」的自证（假绿纪律）
        empty = base / "empty"
        (empty / "include" / "XF").mkdir(parents=True, exist_ok=True)
        try:
            run(empty)
            print("  ✘ 公共头基数为 0 却未判红", file=sys.stderr)
            ok = False
        except SystemExit as exc:
            code_empty = exc.code
            print(f"failmatrix --selftest: 公共头基数为 0 ⇒ 退出码 {code_empty}"
                  f"（应非 0：扫了 0 个公共头不是「通过」）")
            if not code_empty:
                ok = False

    print(f"failmatrix --selftest: {'通过' if ok else '失败'}"
          f"（每条规则都有能触发它的反例）")
    return 0 if ok else 1


def _capture(root: pathlib.Path) -> str:
    """跑一次并抓取 stdout（用于幂等性比对）。"""
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        run(root)
    return buf.getvalue()


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G14：失败矩阵 ↔ 状态码表双向对账门禁")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--strict", action="store_true",
                    help="把告警与登记项一并按判红处理（证明它们没被吞掉）")
    ap.add_argument("--selftest", action="store_true",
                    help="跑反例自测：造违规样本 ⇒ 必须被抓到（样本只在临时目录）")
    args = ap.parse_args()
    if args.selftest:
        return selftest()
    root = pathlib.Path(args.root).resolve()
    code, _ = run(root, args.strict)
    return code


if __name__ == "__main__":
    sys.exit(main())
