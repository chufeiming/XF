#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/deadopts.py
#  模块:   tools / gate（G10 死选项门禁）
#  职责:   查「写了从不读」的公共结构体字段与函数形参：公共头声明了、调用方
#          也设了，但 src/ 里**从未被读取**的字段；接收后从未参与计算的形参
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **G10 查的正是「写了从不读」**：症状是**结果错且不报错**——调用方
#      以为「我设了它」（对称性声明、填充上限、域数……），实现却静默忽略。
#      这与 D-02 系列「对称存储被静默忽略」同族，故本门禁在**装配期**抓它，
#      成本远低于事后从错误结果里反推。
#
#      **与编译器的分工（不写清楚就会误以为本工具在做编译器的事）**：
#      `-Wunused-parameter` 已经能抓「形参接收后完全没用到」这一类。故本工具
#      在**形参**上的独有价值只有两点：① 仓库级**基线**（不依赖编译旗串，
#      任何 CI 配置下都跑）；② `-Wunused-parameter` 抓不到的**写后不读**。
#      本工具**真正的独有价值在公共结构体字段**：编译器**完全不管**「某个
#      结构体字段声明了但从没被读」——它对字段没有 unused 概念。
#
#      **「读到了但结果被丢弃」只覆盖了可判定的那一小块**：DO03 只报两种
#      **语法上可判定**的形态——① 读取结果被当成独立语句丢弃（`desc->f;`）；
#      ② 读取结果被赋给一个此后**再未被读取**的局部量。**完整的 def-use
#      数据流分析未覆盖**：宏、模板、引用别名、指针逃逸会让「该值是否影响
#      输出」在不引入完整 C++ 前端的前提下无法判定，故不做「看起来覆盖了」
#      的假装（XF 门禁宁可承认未覆盖，也不假装覆盖）。
#
#      **DO04 补的是「读了不用」这个盲区（**真实存在的盲区，不是推测**）**：
#      上面第 ② 条（局部量的 def-use 追踪）在 rev2 **尚未实现** ⇒ 于是
#          int32_t deep = opts->deep;   // ← 字段确实被读了 ⇒ DO01 不成立
#          (void)deep;                  // ← 值被显式丢弃 ⇒ DO02/DO03 都不成立
#      这段**任何既有规则都不报**（字段「被读了」所以「写了从不读」不成立；
#      而「**读了不用**」没人判）。真实案例：`XfPrecondOpts` 的 `deep` 字段
#      曾是这种形态，在 G10 下**完全隐形**；后来被改成真实现，盲区才顺带消失。
#      ⇒ DO04 专治这一类：**字段被读入局部量、而该局部量的值从未生效**。
#      判据与**已知漏报形态**见本文件「DO04」章节（**宁可漏报不可假红**）。
#
#      **DO01 的「整结构体拷贝」盲点（rev4 补上；**事实**，不是推测）**：
#          DO01 只认「逐字段读取」。实现若是**整结构体拷贝**（`dst = *src;` /
#          `memcpy(&dst, src, sizeof(*src));`），拷贝**确实读到了源的每一个
#          字段**，工具却认不出来 ⇒ **假红**（"调用方设了它也没用"是假的）。
#          真实案例：`XfSolver_ReportVerdict`（`src/Solver/Fault/Fault.cpp`）以
#          const 指针接收**冻结的故障结构体**（`include/XF/Solver/Convergence.h`）
#          并整体拷贝进 `XfFaultCtx::fault` 槽，调用方可经 `XfSolver_AskFaultCtx`
#          **原样读回** ⇒ 那 16 个字段**有消费者**（**往返可读**）⇒ 不是死选项。
#          ⚠ **落点判据（关键，缺了它就会把真死选项洗白）**：只有**落点在公共
#            面**的整拷贝才算「读取」——落点是**私有状态**（如
#            `XfEigenState::opts`）时，拷贝只是把调用方设的值搬进内核内部缓冲，
#            **调用方设了它依旧没人用** ⇒ 不算读取（`XfEigenOpts.thickRestart`
#            等 4 条正是这种形态，且它们各自的登记消零条件是「功能落地」，
#            不是「工具修好盲点」）。详见本文件「整结构体拷贝」章节。
#
#      **排除项（避免假红）**：
#      ① `structSize`（XF 的 ABI 首字段约定，须 == sizeof(该结构体)）不是死
#         选项——它是版本门，不是选项；
#      ② 显式填充字段 `_pad`/`_pad0`/`_pad1`（注释写明「显式填充…对齐」）
#         不是死选项；
#      ③ 只在**公共头之间**流转、**实现尚未落地**的字段单列为 W001，**不与
#         真死选项混在一起**：前者是进度事实，后者是缺陷，两者修复路径不同；
#      ④ **桩里的字段名不算读取**：文件带哨兵行 `XF_STUB_GENERATED` 的生成桩
#         整个跳过；**手写桩**（函数从不返回 XF_OK）里的字段名同样不算读取
#         ——桩恒返回 XF_NOT_IMPLEMENTED，若把桩里提过一句的字段算作「已读」，
#         则每个字段都因桩而活，门禁永远绿。
#
#      **输入 / 输出之分是判死的关键**：XF 的契约里，**选项类结构体以
#      `const XfXxx*` 传入**（调用方设值），**报告类结构体以 `XfXxx*` 传出**
#      （本侧写、调用方读）。故：
#      · 被 `const` 入参接收、且该入口**确实读了本结构体的其它字段**，却
#        **从不读**这一字段 ⇒ **真死选项（DO01）**；
#      · 只被可变指针传出（出参）的字段 ⇒ **不是死选项**（W004）：本侧写、
#        调用方读，src/ 内读不到是**契约使然**，不是缺陷；
#      · 被 `const` 入参接收、但该入口**一个字段都不读**（只做 ABI 校验或
#        整表登记）⇒ **不算消费**（W003/W001）：登记表与回调槽的值是留给
#        调用方/后续去用的，不是「写了从不读」；
#      · src/ 内**没有任何入口接收**该结构体 ⇒ **无法判死**（W001/W003）：
#        读取方可能不在 src/ 内（宿主回调、测试、尚未实现的里程碑）。
#
#      **证据强度分两级**（避免把别的结构体的同名字段误当作本字段的读取）：
#      ① **类型级**：能推断接收者类型（局部量/形参的声明类型）时的证据，**可
#         判死**；② **名字级**：只匹配到字段名而类型对不上的证据，**只作活
#         性证据、不作判死证据**（宁可漏报不可假红——假红会让门禁被整体忽略），
#         并单列为 W002 供人工复核。
#
#      **登记 ≠ 豁免（本工具最重要的一条纪律）**：
#      「已知项登记」只登记**项目自己已书面说明**的条目。登记项**每次运行照常
#      打印**（不静默放过）、汇总里**单列计数**、`--strict` 可令其判红、
#      **删掉登记行即恢复判红**（判据在表里，不在代码里）。
#      ⇒ 登记是**待项目负责人裁定的提案**，不是已批准的豁免；登记理由必须写清
#        「为什么现在不是缺陷」与「什么时候必须消零」两件事。
#      ⚠ **登记纪律（裁定 6，2026-10-20）**：
#        ① **登记理由禁止引用在飞文件的行号**（在飞实现正被组员改 ⇒ 行号是移动靶
#           ⇒ 理由会失效 ⇒ 变成「过期的假登记」）。只允许引用**稳定文件**的行号。
#        ② **真实缺口不登记为豁免**：公共头承诺的语义未兑现（例如长度校验是
#           占位 `(void)0`）⇒ 那是**契约缺口**，必须派工补齐；登记仅作为
#           「已裁定派工、补齐后自动失效」的过渡标记，**不得**长期挂着。
#        ③ 登记项**必须写明消零条件**与**责任项**，否则它就变成了静默放过。
#      内嵌登记表见本文件 `REGISTERED`；外部补充名单走 `--register`（路径:行）。
#
#      **与 G9（`tools/ghostapi.py`）的分工（不得重复报同一问题）**：
#        · G9 查的是**符号面**：`src/` 有 `Xf*` 定义而任何头都没声明（实现外
#          泄）、公共头有声明而 `src/` 无实现者、散落接缝声明、内部符号外泄。
#        · G10（本工具）查的是**数据面**：**值**被传进来却没人用——公共结构体
#          的字段「写了从不读」、函数形参「接收后从未参与计算」。
#        · 唯一可能重叠的那一维是 G9 的 G902（公共头有声明、`src/` 无实现），
#          **本工具不报它**：本工具只在「**有**入口接收该结构体、且该入口**真
#          的读了它的别的字段**」时才判死；`src/` 里没有接收方的结构体一律记
#          为 W001/W003（进度事实）⇒ 两门禁**不重复报同一问题**。
#        · 判红纪律也不同：G9 判红的是「公共面与实现不一致」，本工具判红的是
#          「调用方设了值而实现静默忽略」——症状与修复路径都不同，故不合流。
#
#      **退出码语义**：`0` = 通过（无违规）；`1` = 有违规（`--strict` 下登记项
#      也算违规）；`2` = 门禁**自身不可用**（目录缺失 / 扫描基数为 0 / 参数错）
#      ⇒ 「扫了 0 个公共头」是 2，**绝不是 0**（假绿纪律）。
#
#      **已知覆盖缺口（宁可承认，不假装覆盖）**：
#      ① **DO03 只覆盖可判定的那一小块**：读取结果被当成独立语句丢弃
#         （`desc->f;`）可判定；「读取结果被赋给一个此后再未被读取的局部量」
#         （`int32_t v = opts->f;` 之后 `v` 不再被读）**由 DO04 部分补上**：
#         DO04 判「v 的值从未生效」的可判定形态（显式丢弃 / 写后不读 / 空分支
#         条件 / 传给一个不读该形参的函数），但**只判「恰好一处字段读取」的
#         纯表达式**⇒ 多字段表达式、含调用的表达式、指针/引用别名等**仍不报**
#         （逐条见「DO04」章节的「已知漏报形态」）。
#      ② **不区分「在飞实现」与「在构建里的实现」**：本工具扫**整棵 `src/` 树**，
#         不读 `src/CMakeLists.txt` 的 SOURCES（G11 裁定后的口径是「以构建成
#         员为准」）⇒ 未进构建的在飞实现**也会被算作读取方**。这是**保守方向**
#         （只会少判死，不会假红）。
#      ③ **宏、模板、引用别名、指针逃逸**会让「该值是否影响输出」在不引入完整
#         C++ 前端的前提下无法判定 ⇒ 不做「看起来覆盖了」的假装。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/bisect/pathlib/re/sys/dataclasses/
#                            tempfile）
#  导出:   main()（CLI：--root / --check / --report / --register / --strict /
#                  --strict-pending / --selftest）
#  不变量: ① 同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径/遍历序）
#          ② 零第三方依赖
#          ③ 公共头或公共结构体基数为 0 ⇒ 判红（绝不报「通过」）
#          ④ 登记项每次运行照常打印（登记 ≠ 豁免 ⇒ 不许静默放过）
#          ⑤ 自测样本只落系统临时目录（绝不写进仓库）
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-19  rev1  初版（G10 落地：DO01 字段死读 / DO02 形参死用 /
#                          DO03 读取被丢弃；W001 未落地 / W002 弱证据 /
#                          W003 读取方在 src/ 外 / W004 出参语义）
#      2026-10-20  rev2  登记机制落地（内嵌登记表 + `--strict` + 派工注记）；
#                          `--selftest` 反例自测；W003 口径收紧（桩函数不再
#                          计入「src/ 内出现过」）；补头注的 G9 分工 / 退出码
#                          语义 / 覆盖缺口
#      2026-10-20  rev3  **新增 DO04（读入即丢）**——补上「字段被读入局部量、
#                          而该局部量的值从未生效」这个**真实盲区**（`deep =
#                          opts->deep;` 之后 `(void)deep;` 在 rev2 下完全隐形）；
#                          三个子形态：DO04-A 显式丢弃/写后不读、DO04-B 空分支
#                          条件、DO04-C 传给一个不读该形参的函数；`--selftest`
#                          样本同步扩（正例仍 0 告警）；**既有 DO01/DO02/DO03 的
#                          判定与基线（0 违规 / 10 登记）一字未改**
#      2026-10-20  rev4  **补 DO01 的「整结构体拷贝」盲点**——`dst = *src;` 与
#                          `memcpy(&dst, src, sizeof(*src))`（含 `std::` 与
#                          `sizeof *src` 写法）算作**读到源的每个字段**，
#                          **仅当落点在公共面**（公共结构体的字段 / 公共结构体
#                          类型的对象）；落点是私有状态 ⇒ 不算（否则真死选项被
#                          洗白）；冻结故障结构体的 16 条过渡登记随之删除
#                          （发现自然消失 ⇒ 登记行成死代码 ⇒ 按纪律删掉）；
#                          `--selftest` 同步加一条「整结构体拷贝」反例（改前
#                          报出 / 改后不报）；**既有 DO01/DO02/DO03/DO04 的
#                          判定、登记机制、退出码语义一字未改**
#      2026-10-21  rev5  **登记疲劳族本波的 6 条 DO01**（D-10 裁定 139 ·
#                          `FATIGUE-IMPL-AB`）：`XfFatigueConfig` 的
#                          `angleSteps` / `notchR` / `weldThroat` / `kT` /
#                          `safetyFactor` / `useFpm` —— 本波只落地
#                          「名义 S-N + 临界平面 + 不修正平均应力」⇒ 这 6 个
#                          字段**没有消费者** ⇒ 登记为**契约缺口（非豁免）**
#                          （逐条写明消零条件与责任项 `FATIGUE-IMPL-C`）。
#                          **既有判定与基线一字未改**（登记数 25 → 31）
#==============================================================================
from __future__ import annotations

import argparse
import bisect
import contextlib
import io
import pathlib
import re
import sys
import tempfile
from dataclasses import dataclass, field

# ── 规则号（本工具独立编号空间，与 L0xx/D0xx/P0xx 互不冲突）──────────────
RULE_FIELD = "DO01"        # 公共结构体字段：被 const 入参接收却从不被读
RULE_PARAM = "DO02"        # 函数形参：接收后从未参与计算
RULE_DISCARD = "DO03"      # 字段读到了但结果被丢弃（可判定的子集）
RULE_DEADLOCAL = "DO04"    # 字段读入局部量后该值从未生效（读入即丢）
ADV_PENDING = "W001"       # 实现未落地（进度事实，非违规）
ADV_WEAK = "W002"          # 只有名字级证据：证据弱，需人工复核
ADV_OUTSIDE = "W003"       # 读取方不在 src/ 内（宿主回调/未实现里程碑）
ADV_OUTPARAM = "W004"      # 出参语义：本侧写、调用方读，不是死选项

STUB_MARK = "XF_STUB_GENERATED"     # 生成桩哨兵（与 tools/gen_stub.py 同源）
ABI_SIZE_FIELD = "structSize"       # ABI 首字段约定，非选项
PAD_FIELD_RE = re.compile(r"^_pad\d*$")   # 显式填充字段
NOT_IMPL = "XF_NOT_IMPLEMENTED"
OK_MARK = "XF_OK"

STRUCT_OPEN_RE = re.compile(r"^\s*typedef\s+struct\s+([A-Za-z_]\w*)\s*\{")
IDENT_RE = re.compile(r"[A-Za-z_]\w*")
ACCESS_RE = re.compile(
    r"(?<![A-Za-z0-9_])([A-Za-z_]\w*)\s*((?:->|\.)\s*[A-Za-z_]\w*)+")
DISCARD_RE = re.compile(
    r"(?m)^[ \t]*([A-Za-z_]\w*)\s*((?:->|\.)\s*[A-Za-z_]\w*)+\s*;[ \t]*$")
ASSIGN_AHEAD_RE = re.compile(
    r"\s*(==|!=|<=|>=|\+=|-=|\*=|/=|%=|&=|\|=|\^=|<<=|>>=|\+\+|--|=)")
QUAL_RE = re.compile(r"\s*(?:const|noexcept|override|final|volatile)\b|\s*&\s*")
RETURN_RE = re.compile(r"\breturn\s+([A-Za-z_]\w*)\s*;")

# ── DO04 的语句形态（见下方 DO04 章节的判据）────────────────────────────
# 局部量绑定点 ①：`T v = <expr>;`（声明带初值）
LOCAL_DECL_BIND_RE = re.compile(
    r"(?m)^[ \t]*(?P<type>[A-Za-z_][\w:<>,\s*&]*?)\b(?P<name>[A-Za-z_]\w*)\s*"
    r"=\s*(?P<expr>[^;]*);")
# 局部量绑定点 ②：`v = <expr>;`（先声明后赋值）
LOCAL_ASSIGN_BIND_RE = re.compile(
    r"(?m)^[ \t]*(?P<name>[A-Za-z_]\w*)\s*=\s*(?P<expr>[^;]*);")
# 独立的局部量声明：`T v;`（用来证明「v 确实是局部量」而非成员/全局）
LOCAL_DECL_RE = re.compile(
    r"(?m)^[ \t]*(?P<type>[A-Za-z_][\w:<>,\s*&]*?)\b(?P<name>[A-Za-z_]\w*)\s*"
    r"(?:\[[^\]]*\])?\s*;")
# 函数调用点：`name(`（排除 `->` / `.` / `::` 之后的成员调用）
CALL_SITE_RE = re.compile(r"(?<![A-Za-z0-9_.:>])([A-Za-z_]\w*)\s*\(")

# ── 整结构体拷贝的语句形态（见下方「整结构体拷贝」章节）──────────────────
# ① `dst = *src;`（**整体**赋值；逐字段赋值 `dst.f = src.f` 不算整拷贝）
STRUCT_COPY_ASSIGN_RE = re.compile(
    r"(?m)^[ \t]*(?P<dst>\*?[ \t]*[A-Za-z_]\w*"
    r"(?:[ \t]*(?:->|\.)[ \t]*[A-Za-z_]\w*)?)[ \t]*=[ \t]*"
    r"\*[ \t]*(?P<src>[A-Za-z_]\w*)[ \t]*;")
# ② `memcpy(&dst, src, sizeof(*src));`（含 `std::` 前缀；实参在函数体内切分）
MEMCPY_CALL_RE = re.compile(r"(?m)\b(?:std\s*::\s*)?memcpy[ \t]*\(")
# ② 的尺寸实参：`sizeof(*src)` / `sizeof *src`（尺寸必须取自**源对象**）
SIZEOF_DEREF_RE = re.compile(
    r"^\s*sizeof\s*\(\s*\*\s*([A-Za-z_]\w*)\s*\)\s*$|^\s*sizeof\s*\*\s*([A-Za-z_]\w*)\s*$")

# 类型限定词：出现在形参类型里、且**不是**形参名的部分
TYPE_QUALIFIERS = {"const", "volatile", "unsigned", "signed", "struct", "enum",
                   "class", "long", "short"}

# C++ 关键字：出现在 `(` 前时不是函数名（`if (x) {` 之类必须排除）
KEYWORDS = {
    "if", "for", "while", "switch", "catch", "return", "sizeof", "do",
    "else", "defined", "static_assert", "decltype", "throw", "new",
    "delete", "and", "or", "not", "case", "typename", "template",
}

# 类型文本的**前缀限定词**（出现在类型开头时不算「类型名」）
TYPE_PREFIX_WORDS = {
    "const", "constexpr", "consteval", "static", "volatile", "unsigned",
    "signed", "register", "struct", "class", "enum", "union", "long", "short",
    "extern", "inline", "mutable", "thread_local", "typename", "auto",
    "explicit", "friend",
}

# **不可能**是类型名的首词（防止把 `return v;` / `delete p;` 误当成声明）
NOT_TYPE_WORDS = KEYWORDS | {
    "break", "continue", "goto", "typedef", "namespace", "using", "public",
    "private", "protected", "operator", "co_return", "co_await", "default",
    "this", "nullptr", "true", "false", "virtual",
}


# =============================================================================
# 已知项登记（**待项目负责人裁定**，不是已批准的豁免）
# -----------------------------------------------------------------------------
# 纪律（与 `tools/ghostapi.py` 同款）：
#   · 登记项**每次运行照常打印**（不静默放过），汇总里**单列计数**；
#   · `--strict` 让登记项一并判红（负责人一键看清全量问题）；
#   · **删掉本表中的一行 ⇒ 该条立即变回判红项**（判据在表里，不在代码里）。
#   · 登记理由必须写清「为什么现在不是缺陷」与「什么时候必须消零」。
# 键的形态（**不依赖行号**：公共头一改行号就漂，行号键会悄悄失效）：
#   · DO01（结构体字段）→ `<结构体名>.<字段名>`
#   · DO02（函数形参）  → `<仓库相对路径>::<函数名>.<形参名>`
#   · DO03（读取被丢弃）→ `<仓库相对路径>::<函数名>.<字段名>`
#   · DO04（读入即丢）  → `<仓库相对路径>::<局部量名>#<字段名>`
#     （`@arg` / `@empty` 后缀区分 DO04-C / DO04-B；`#` 分隔符**不与上面
#      三种键冲突** ⇒ 登记一条不会误吞另一条规则的发现）
# =============================================================================
REGISTERED: dict = {
    # ── 耦合族：宿主侧只读字段（D-10 裁定 130）──────────────────────────────
    #   ⚠ **这 5 条是「门禁覆盖盲区」，不是契约缺口**：超叠插值 / 共仿真交换 /
    #   线代求解选项**属其它子域** ⇒ 本入口**不消费**（冻结头 rev3/rev4 已明写
    #   「本入口不消费」）⇒ 门禁只扫 `src/` ⇒ **看不到散文** ⇒ 与
    #   `XfCoupledFaultReport.status` 同款 ⇒ 登记（不是豁免）。
    #   ⚠ 登记纪律（裁定 6）：理由**不引用在飞文件的行号**（在飞实现正被改 ⇒ 行号
    #   是移动靶 ⇒ 登记会变成过期的假登记）⇒ 只引用**冻结头**与裁定出处。
    #   ✅ **已消零（原 8 条中的 3 条）**：`XfCoupledConfig.subIter` /
    #      `.relaxFactor` / `.convResid` —— 它们**是契约缺口**（本批
    #      `COUPLED-ALGO-ITERATION` 已**真消费** ⇒ 缺口消零）⇒ 按裁定 130 的
    #      「消零条件：该批次落地即删本登记」**删除**（D-10 裁定 130 + 本批）。
    "XfCoupledConfig.overset":
        "⚠ **契约缺口（非豁免）**：超叠插值属**另一子域**（本入口不做插值）⇒ 处置二择一："
        "① 本批次实现它；② 冻结头明写「本入口不消费」⇒ **消零条件**："
        "`COUPLED-ALGO-ITERATION` 批次落地（要么消费、要么契约明写）⇒ 届时删除本登记"
        "（裁定来源：D-10 裁定 130）",
    "XfCoupledConfig.oversetOn":
        "⚠ **契约缺口（非豁免）**：同 `overset` ⇒ **消零条件**："
        "`COUPLED-ALGO-ITERATION` 批次落地 ⇒ 届时删除本登记（裁定来源：D-10 裁定 130）",
    "XfCoupledConfig.cosiOn":
        "⚠ **契约缺口（非豁免）**：共仿真开关属**另一子域**（本入口不做共仿真交换）⇒ "
        "**消零条件**：`COUPLED-ALGO-ITERATION` 批次落地（要么消费、要么契约明写）⇒ "
        "届时删除本登记（裁定来源：D-10 裁定 130）",
    "XfCoupledConfig.cosi":
        "⚠ **契约缺口（非豁免）**：同 `cosiOn` ⇒ **消零条件**："
        "`COUPLED-ALGO-ITERATION` 批次落地 ⇒ 届时删除本登记（裁定来源：D-10 裁定 130）",
    "XfCoupledConfig.linalgOpts":
        "⚠ **契约缺口（非豁免）**：线代求解选项属**另一子域** ⇒ **消零条件**："
        "`COUPLED-ALGO-ITERATION` 批次落地（要么消费、要么契约明写）⇒ 届时删除本登记"
        "（裁定来源：D-10 裁定 130）",
    "XfCoupledFaultReport.status":
        "**不是死字段**：本字段是**给宿主读的**——`XfCoupled_AskFaultReport` 返回**只读视图**"
        "⇒ 宿主经该视图读到**回调返回的确切码**（段信息不丢）⇒ 本门禁只扫 `src/` ⇒ "
        "**看不到宿主侧读取** ⇒ 属**工具覆盖盲区**（非实现缺口）⇒ **消零条件**："
        "门禁能识别「公开只读视图的宿主侧读取」时消零（裁定来源：D-10 裁定 130）",
    "XfCoupledFaultReport.subProblemId":
        "**不是死字段**：同 `status`——宿主经 `XfCoupled_AskFaultReport` 的只读视图"
        "读到「本次报告来自哪个子问题」（裁定 79 的 D10 要求）⇒ 门禁只扫 `src/` ⇒ "
        "**看不到宿主侧读取** ⇒ 属**工具覆盖盲区**（非实现缺口）⇒ **消零条件**："
        "门禁能识别「公开只读视图的宿主侧读取」时消零（裁定来源：D-10 裁定 130）",
    # ── 预条件：族未落地（D-04 篇 §裁定 2.4 的逐条裁定）────────────────────
    "XfPrecondOpts.iluBlockSize":
        "所属族 `ILUB` 未实现（`XfPrecond_Create` 对 ILUB 恒返 "
        "XF_NOT_IMPLEMENTED，Precond.cpp:710-712）⇒ 该选项在族内没有消费者 ⇒ "
        "**ILUB 族落地时必须消零**（裁定来源：docs/DEFECTS/"
        "D-04-linalg-eigen-precond-rulings.md §裁定 2.4）",
    "XfPrecondOpts.amgTrunc":
        "所属族 `SA_AMG` / `HM_AMG` 未实现（同上，Precond.cpp:710-712）⇒ "
        "该选项在族内没有消费者 ⇒ **AMG 族落地时必须消零**"
        "（裁定来源：D-04 篇 §裁定 2.4）",
    "XfPrecondOpts.amgMaxLevels":
        "所属族 `SA_AMG` / `HM_AMG` 未实现（同上，Precond.cpp:710-712）⇒ "
        "该选项在族内没有消费者 ⇒ **AMG 族落地时必须消零**"
        "（裁定来源：D-04 篇 §裁定 2.4）",
    "XfPrecondOpts.amgCoarseNums":
        "所属族 `SA_AMG` / `HM_AMG` 未实现（同上，Precond.cpp:710-712）⇒ "
        "该选项在族内没有消费者 ⇒ **AMG 族落地时必须消零**"
        "（裁定来源：D-04 篇 §裁定 2.4）",
    "XfPrecondOpts.amgSweep":
        "所属族 `SA_AMG` / `HM_AMG` 未实现（同上，Precond.cpp:710-712）⇒ "
        "该选项在族内没有消费者 ⇒ **AMG 族落地时必须消零**"
        "（裁定来源：D-04 篇 §裁定 2.4）",
    "XfPrecondOpts.amgGMRESDepth":
        "所属族 `SA_AMG` / `HM_AMG` 未实现（同上，Precond.cpp:710-712）⇒ "
        "该选项在族内没有消费者 ⇒ **AMG 族落地时必须消零**"
        "（裁定来源：D-04 篇 §裁定 2.4）",
    # ── 并行配置：并行族未落地（`XfPool` 只存 threadNums）──────────────────
    "XfParallelConfig.pinCore":
        "并行族未落地：`XfPool` 只存 `threadNums`，`XfPool_ForEach` 直接在"
        "调用线程执行 `fn(ctx)`（Thread.cpp:215-227）⇒ 没有绑核、没有 fan-out "
        "⇒ 该选项当前没有消费者 ⇒ **并行族落地时必须消零**",
    "XfParallelConfig.balancedChunks":
        "并行族未落地：同上（Thread.cpp:215-227）⇒ 没有静态分块、没有动态调度"
        "⇒ 该选项当前没有消费者 ⇒ **并行族落地时必须消零**",
    "XfParallelConfig.numaAware":
        "并行族未落地：同上（Thread.cpp:215-227）⇒ 没有 NUMA 亲和分配 ⇒ "
        "该选项当前没有消费者 ⇒ **并行族落地时必须消零**",
    # ── 特征选项：**当前实现未读取**（对应能力落地时必须消零）────────────────
    # ⚠ **登记理由禁止引用在飞文件的行号**（裁定 6）：`src/Linalg/Eigen/Eigen.cpp`
    #   曾是**在飞文件**，行号是移动靶 ⇒ 把行号写进登记理由，理由会随组员改动而失效
    #   ⇒ 变成「过期的假登记」。纪律：登记理由只允许引用**稳定文件**的行号。
    # ⚠ `XfEigenOpts.blockSize` 的登记**已删除**（2026-10-20）：块 Lanczos 落地后
    #   该字段**被真实读取** ⇒ 发现自然消失 ⇒ 登记行成为死代码 ⇒ 按纪律删掉。
    "XfEigenOpts.thickRestart":
        "**当前实现未读取**：厚重启 + 伪迹修正未实现（m > 200 的伪迹路径尚无）⇒ "
        "该选项当前无消费者 ⇒ **厚重启落地时必须消零**（裁定来源：D-04 篇 §裁定 6）",
    "XfEigenOpts.normalize":
        "**当前实现未读取**：质量归一化（对 B 正交）未实现 ⇒ 该选项当前无消费者 ⇒ "
        "**质量归一化落地时必须消零**（裁定来源：D-04 篇 §裁定 6）",
    "XfEigenOpts.sigmaRe":
        "**当前实现未读取**：移位 σ 属移位求逆 / Schur 族；`BuildShifted`/`AttachFactor`"
        "已实现，但**求解路径尚未用 σ** ⇒ 该选项当前无消费者 ⇒ "
        "**移位求逆落地时必须消零**（裁定来源：D-04 篇 §裁定 6）",
    "XfEigenOpts.sigmaIm":
        "**当前实现未读取**（同上）⇒ **移位求逆落地时必须消零**"
        "（裁定来源：D-04 篇 §裁定 6）",
    # ── 求解选项：**直解族按契约忽略迭代选项**（族分域选项的必然产物）────────
    # ⚠ 判据纪律（裁定 6）：登记必须写明「为什么现在不是缺陷」与「什么时候必须消零」。
    #   这两条是**工具粒度问题**的产物：`XfSolverOpts` 以**结构体指针**整体传入，
    #   直解路径（`Decompose`）按契约只读直解相关字段 ⇒ 工具判"该字段被接收却
    #   从未读取"。`Sparse.h` 的字段注释已写明「迭代法最大迭代数（**直解法忽略**）」。
    #   ⇒ 消零条件（**2026-10-20 订正**）：**Krylov 路径走新头 `Linalg/Iter.h` 的
    #     `XfIterOpts`（自有同名字段 `iterativeMax` / `iterativeTol`）⇒ Krylov
    #     **不会**读 `XfSolverOpts` 的这两个字段** ⇒ 原先写的「Krylov 落地即消零」
    #     是**过期的假登记**（消零条件不会发生）⇒ 改为：**`XfSolverOpts` 被彻底
    #     下线时**（届时 `XfMat_Solve` 的迭代族入口一并迁走）才消零。
    #     （裁定来源：D-08 篇 §裁定 19；原登记理由见 D-05 篇 §裁定 5）
    "XfSolverOpts.iterativeMax":
        "直解族按契约**忽略**迭代选项（`Sparse.h` 字段注释：「迭代法最大迭代数"
        "（直解法忽略）」）⇒ 直解路径不读它是**正确行为** ⇒ "
        "**Krylov 路径走新头 `Linalg/Iter.h` 的 `XfIterOpts`（自有同名字段）"
        "⇒ 不会读本字段** ⇒ 消零条件改为「`XfSolverOpts` 被彻底下线时」"
        "（原写「Krylov 落地即消零」是**过期的假登记**，2026-10-20 订正）",
    "XfSolverOpts.iterativeTol":
        "同上（迭代收敛容差，直解法忽略）⇒ "
        "**Krylov 路径走新头 `Linalg/Iter.h` 的 `XfIterOpts`（自有同名字段）"
        "⇒ 不会读本字段** ⇒ 消零条件改为「`XfSolverOpts` 被彻底下线时」"
        "（原写「Krylov 落地即消零」是**过期的假登记**，2026-10-20 订正）",
    # ── 排序选项：**长度校验未落地**（不是族未实现，故理由单列）─────────────
    "XfOrderingOpts.externalDegNums":
        "**已裁定派工补校验**（裁定 6，2026-10-20）：`Ordering.cpp:1541-1544` 的 "
        "`if (extDeg != nullptr) { (void)0; }` 是占位——公共头承诺「AMDe 的外部度"
        "长度必须与阶数一致」但未实现 ⇒ 公共头承诺的长度语义与实现不符 ⇒ "
        "**该项是真实缺口**（不是「族未实现」），已立 ORDER-EXTDEG 项派工补校验；"
        "**补上校验后本登记自动失效**（届时该字段被读 ⇒ 本条自然消失）",
    # ── 瞬态族：**Newmark 求解路径与阻尼装配未落地**（本批只落地判定写回）──
    # ⚠ 登记纪律（裁定 6）：登记理由**禁止引用在飞文件的行号**（在飞实现正被
    #   组员改 ⇒ 行号是移动靶 ⇒ 理由会失效 ⇒ 变成「过期的假登记」）⇒ 只引用
    #   **稳定文件**（公共头 + 裁定文档）。
    # ⚠ `XfNewmarkConfig.linalgOpts` **不在本表**：它被族实现**真实读取**
    #   （非空时校验版本化结构体 ⇒ 宿主传错版本会被拒收）⇒ 已是活选项。
    "XfNewmarkConfig.useNewmarkChol":
        "**本批不生效**：本族当前只落地「步进判定写进 ctx 故障槽 + 族私有状态表」"
        "（D-10 裁定 78 的 3′ 子项② 模板族）⇒ **Newmark 求解路径未落地**"
        "（公共入口无场输入 ⇒ 无方程求解 ⇒ 无有效刚度可累积）⇒ 该选项在族内"
        "**没有消费者** ⇒ **Newmark 求解路径落地时必须消零**"
        "（责任项：G10-TRANSIENT-OPTS；裁定来源：docs/DEFECTS/"
        "D-10-dense-rulings.md 裁定 78）",
    "XfNewmarkConfig.modalZetaHi":
        "**本批不生效**：模态阻尼比由 `XfTransient_ApplyDamping` 消费，而该入口"
        "**当前未落地**（公共面未开放矩阵结构取值通道 ⇒ 族无法装配阻尼矩阵 ⇒ "
        "该入口恒返 XF_NOT_IMPLEMENTED）⇒ 该选项在族内**没有消费者** ⇒ "
        "**阻尼装配落地时必须消零**（责任项：G10-TRANSIENT-OPTS；"
        "裁定来源：docs/DEFECTS/D-10-dense-rulings.md 裁定 78）",
    # ── 疲劳族：**本波只落地名义 S-N + 无平均应力修正**（D-10 裁定 139）──────
    # ⚠ **这 6 条是「契约缺口（非豁免）」**：公共头承诺了这些选项的语义，而
    #   裁定 139 的 G-6/G-5 把本波范围裁成「名义 S-N + 临界平面 + 不修正平均
    #   应力」⇒ 这 6 个字段在本波**没有消费者** ⇒ **必须派工补齐**（登记只是
    #   过渡标记，不是批准）。消零条件见每条。
    # ⚠ 登记纪律（裁定 6）：理由**不引用在飞文件的行号** ⇒ 只引用**冻结头**
    #   （`include/XF/Solver/Fatigue.h`）与裁定出处。
    "XfFatigueConfig.angleSteps":
        "⚠ **契约缺口（非豁免）**：本波按裁定 139 的 G-3「**固定 36 步**"
        "（θ_k = k·π/36，k = 0..35 ⇒ 恰好覆盖 [0,π)）」扫描 ⇒ 调用方改了这个"
        "字段也**不生效** ⇒ 该选项在本波**没有消费者** ⇒ **消零条件**：批 C 把"
        "扫描步数改成可配置并消费本字段（或冻结头明写「本入口不消费」）⇒ "
        "**责任项**：FATIGUE-IMPL-C（裁定来源：docs/DEFECTS/evidence/"
        "fatigue_family_ruling.md 裁定 139 §3）",
    "XfFatigueConfig.notchR":
        "⚠ **契约缺口（非豁免）**：缺口半径用于**局部应变 ε-N**（Glinka 修正），"
        "而本波只落地**名义 S-N**（G-6）⇒ 该选项在本波**没有消费者** ⇒ "
        "**消零条件**：ε-N 路径落地（G-10 的 `K_t` 判定裁定之后）⇒ "
        "**责任项**：FATIGUE-IMPL-C（裁定来源：同上）",
    "XfFatigueConfig.weldThroat":
        "⚠ **契约缺口（非豁免）**：焊趾有效厚度属**焊接接头**路径"
        "（`XF_FAT_WELD`），本波只落地名义 S-N（G-6）⇒ 该选项在本波**没有"
        "消费者** ⇒ **消零条件**：焊接路径落地 ⇒ **责任项**：FATIGUE-IMPL-C"
        "（裁定来源：同上）",
    "XfFatigueConfig.kT":
        "⚠ **契约缺口（非豁免）**：应力集中系数用于**名义法的热点修正**；本波"
        "按裁定 139 只做「名义 S-N + 无平均应力修正」，**刻意不消费** kT（用它"
        "会把名义应力悄悄放大 ⇒ 与正本 §12.2 的保守性声明冲突）⇒ 该选项在本波"
        "**没有消费者** ⇒ **消零条件**：名义法热点修正口径落地（G-10 裁定之后）"
        "⇒ **责任项**：FATIGUE-IMPL-C（裁定来源：同上）",
    "XfFatigueConfig.safetyFactor":
        "⚠ **契约缺口（非豁免）**：安全系数要在**寿命**上折减；本波落地的"
        "`XfFatigue_Damage` **没有 cfg 形参**（冻结头原型如此）⇒ 该选项在本波"
        "**无处可消费**（不是实现疏忽，是入口形态如此）⇒ **消零条件**："
        "`XfFatigue_Life` 落地（它带 cfg 形参 ⇒ 届时消费本字段）⇒ "
        "**责任项**：FATIGUE-IMPL-C（裁定来源：同上）",
    "XfFatigueConfig.useFpm":
        "⚠ **契约缺口（非豁免）**：场投影法属**大规模加速**路径（FPM），本波"
        "无场取值通道 ⇒ 该选项在本波**没有消费者** ⇒ **消零条件**：FPM 路径"
        "落地 ⇒ **责任项**：FATIGUE-IMPL-C（裁定来源：同上）",
}

# ⚠ **冻结故障结构体**（`include/XF/Solver/Convergence.h`）的 16 条登记
#   **已删除**（2026-10-20，rev4）：G10 已把「整结构体拷贝」计为读取（见下方
#   「整结构体拷贝」章节）⇒ `XfSolver_ReportVerdict` 的整体拷贝
#   （`slot->fault = *fault;`，落点在公共面 `XfFaultCtx::fault`）⇒ 那 16 个
#   字段**被读到** ⇒ 发现**自然消失** ⇒ 登记行成为死代码 ⇒ 按纪律删掉
#   （先例：`XfEigenOpts.blockSize`）⇒ 登记数由 26 回到 10（这 16 条
#   **不靠登记压住**）。

# =============================================================================
# 派工注记（**只注记，不改变判红状态**）
# -----------------------------------------------------------------------------
# 这几条是**已裁定的真实缺陷**，不是登记项：它们必须继续判红，直到修复落地。
# 注记只回答「这条归谁修」——修完（字段被读 / 校验被加）该条自动消失。
# =============================================================================
DISPATCH: dict = {
    "XfPrecondOpts.reuseSymbolic":
        "已派工：PRECOND-INT 项（责任人 worker-prec2）——`Refactor` 的头注承诺"
        "「位置集合/聚合/延拓复用（opts->reuseSymbolic == 1）」而实现从未读取"
        "⇒ 修复后本条自动消失",
    "XfPrecondVtable.version":
        "已派工：PRECOND-INT 项（责任人 worker-prec2）——注册入口不校验版本号 ⇒ "
        "调用方传未来版本的 vtable 会被静默接受 ⇒ 修复后本条自动消失",
    "XfPrecondVtable.release":
        "已派工：PRECOND-INT 项（责任人 worker-prec2）——注册表没有「替换旧 "
        "vtable」的路径 ⇒ `release` 永不被调用 ⇒ 修复后本条自动消失",
}


# =============================================================================
# 数据结构
# =============================================================================
@dataclass
class FieldDef:
    """公共结构体的一个字段。"""
    name: str
    line: int
    decl: str
    comment: str
    owner: str

    @property
    def excluded(self) -> bool:
        """按 XF 约定排除的字段（ABI 首字段 / 显式填充）。"""
        return self.name == ABI_SIZE_FIELD or bool(PAD_FIELD_RE.match(self.name))


@dataclass
class StructDef:
    """公共头里的一个结构体（`typedef struct XfXxx { … } XfXxx;`）。"""
    name: str
    header: str
    line: int
    fields: list = field(default_factory=list)


@dataclass
class FuncDef:
    """src/ 里的一个函数定义。"""
    name: str
    path: str
    line: int
    params: list = field(default_factory=list)   # [(类型文本, 形参名)]
    body: str = ""
    is_stub: bool = False   # 从不返回 XF_OK ⇒ 桩/未实现入口，其读取不算数
    span_start: int = 0     # 函数名在 code 里的起始偏移（屏蔽桩时用）
    span_end: int = 0       # 函数体结束后的偏移（屏蔽桩时用）


@dataclass
class Finding:
    rule: str
    path: str
    line: int
    msg: str
    key: str = ""            # 登记用的稳定键（路径:行）

    def __str__(self) -> str:
        return f"{self.path}:{self.line}: [{self.rule}] {self.msg}"


# =============================================================================
# 词法：注释与字面量置空（保留换行 ⇒ 行号不变）
# =============================================================================
def blank_noncode(text: str) -> str:
    """把注释与字符串字面量替换成等长空格（换行保留）。

    ⚠ 保留换行是硬要求：本工具的所有报错都带行号，删掉换行会让行号漂移。
    ⚠ 字面量必须一并置空：公共头里有 `"XF/Core/Status.h"` 这类路径字面量，
      其中若含括号/花括号，不置空会让结构解析错位。
    """
    out = list(text)
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c in "\"'":
            quote = c
            out[i] = " "
            i += 1
            while i < n:
                ch = text[i]
                if ch == "\\" and i + 1 < n:
                    out[i] = " "
                    out[i + 1] = " "
                    i += 2
                    continue
                if ch == quote:
                    out[i] = " "
                    i += 1
                    break
                if ch == "\n":
                    break
                out[i] = " "
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                out[i] = " "
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            out[i] = " "
            out[i + 1] = " "
            i += 2
            while i < n:
                if text[i] == "*" and i + 1 < n and text[i + 1] == "/":
                    out[i] = " "
                    out[i + 1] = " "
                    i += 2
                    break
                if text[i] != "\n":
                    out[i] = " "
                i += 1
            continue
        i += 1
    return "".join(out)


def split_top_commas(text: str) -> list:
    """按顶层逗号切分（跳过括号/方括号/花括号内的逗号）。"""
    out, buf, depth = [], [], 0
    for ch in text:
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        if ch == "," and depth == 0:
            out.append("".join(buf))
            buf = []
            continue
        buf.append(ch)
    out.append("".join(buf))
    return out


def split_code_comment(line: str) -> tuple:
    """把一行拆成（代码部分, 尾随注释部分）。"""
    best = -1
    for marker in ("///<", "//", "/*"):
        idx = line.find(marker)
        if idx >= 0 and (best < 0 or idx < best):
            best = idx
    if best < 0:
        return line, ""
    return line[:best], line[best:]


def parse_field_decls(code_part: str) -> list:
    """解析一条字段声明 → [(类型文本, 字段名)]；无名则字段名为空串。"""
    s = code_part.strip()
    if not s.endswith(";"):
        return []
    s = s[:-1].strip()
    out = []
    for chunk in split_top_commas(s):
        chunk = chunk.strip()
        if not chunk:
            continue
        # 函数指针形如 `void (*fn)(int)`：名字在括号里，须先特判
        mfp = re.search(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)", chunk)
        if mfp:
            out.append((chunk, mfp.group(1)))
            continue
        m = re.match(r"^(?P<type>.*?)\b(?P<name>[A-Za-z_]\w*)\s*"
                     r"(?P<arr>\[[^\]]*\])?$", chunk)
        if not m:
            out.append((chunk, ""))
            continue
        out.append((m.group("type").strip(), m.group("name")))
    return out


# =============================================================================
# 公共头：结构体与字段
# =============================================================================
def parse_header_structs(rel: str, text: str) -> list:
    """解析一个公共头里的全部结构体定义。"""
    lines = text.splitlines()
    code = blank_noncode(text).splitlines()
    structs = []
    i = 0
    while i < len(code):
        m = STRUCT_OPEN_RE.match(code[i])
        if not m:
            i += 1
            continue
        name = m.group(1)
        depth = code[i].count("{") - code[i].count("}")
        j = i + 1
        body_lines = []
        while j < len(code) and depth > 0:
            depth += code[j].count("{") - code[j].count("}")
            if depth > 0:
                body_lines.append(j)
            j += 1
        sdef = StructDef(name=name, header=rel, line=i + 1)
        for ln in body_lines:
            ctext, cmt = split_code_comment(lines[ln])
            for ctype, fname in parse_field_decls(ctext):
                if not fname:
                    continue
                sdef.fields.append(FieldDef(name=fname, line=ln + 1,
                                            decl=ctext.strip(), comment=cmt.strip(),
                                            owner=name))
        structs.append(sdef)
        i = j
    return structs


# =============================================================================
# 源侧：函数定义与字段访问
# =============================================================================
def match_paren(code: str, i: int) -> int:
    """`code[i] == '('` 的配对右括号下标；找不到返回 -1。"""
    depth = 0
    n = len(code)
    while i < n:
        c = code[i]
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def match_brace(code: str, i: int) -> int:
    """`code[i] == '{'` 的配对右花括号下标；找不到返回 -1。"""
    depth = 0
    n = len(code)
    while i < n:
        c = code[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


def ident_span_before(code: str, i: int) -> tuple:
    """`code[i]` 之前紧邻的标识符的 (起, 止) 偏移；没有则 (-1, -1)。"""
    k = i - 1
    while k >= 0 and code[k] in " \t\r\n":
        k -= 1
    end = k + 1
    while k >= 0 and (code[k].isalnum() or code[k] == "_"):
        k -= 1
    start = k + 1
    if start >= end:
        return (-1, -1)
    return (start, end)


def ident_before(code: str, i: int) -> str:
    """取 `code[i]` 之前紧邻的标识符（没有则空串）。"""
    start, end = ident_span_before(code, i)
    if start < 0:
        return ""
    return code[start:end]


def strip_default(chunk: str) -> str:
    """去掉形参的默认值（顶层 `=` 之后的部分）。"""
    depth = 0
    for i, ch in enumerate(chunk):
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        elif ch == "=" and depth == 0:
            if chunk[i:i + 2] == "==":
                continue
            return chunk[:i]
    return chunk


def parse_params(text: str) -> list:
    """解析形参表 → [(类型文本, 形参名)]；**无名形参不入表**。

    ⚠ 无名形参必须排除：`int32_t BuiltinVtableStub(void*, XfMat, …)` 里
      `void*` 与 `XfMat` 的**类型名**会被误当成形参名，于是报出「形参 void
      接收后从未参与计算」这种**看不懂的假红**——它是 XF 真实的代码形态。
    """
    out = []
    for chunk in split_top_commas(text):
        s = chunk.strip()
        if not s or s == "void" or s == "...":
            continue
        mfp = re.search(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)", s)
        if mfp:
            out.append((s, mfp.group(1)))
            continue
        s = strip_default(s)
        s = re.sub(r"\[[^\]]*\]", " ", s)
        ids = IDENT_RE.findall(s)
        # 去掉类型限定词后仍不足两个标识符 ⇒ 只有类型、没有形参名
        core = [t for t in ids if t not in TYPE_QUALIFIERS]
        if len(core) < 2:
            continue
        name = core[-1]
        if name in KEYWORDS:
            continue
        cut = s.rfind(name)
        out.append((s[:cut].strip() if cut > 0 else "", name))
    return out


def find_functions(code: str, rel: str, starts: list) -> list:
    """在源文件里找出全部函数定义（含匿名 namespace 内的静态函数）。"""
    out = []
    i, n = 0, len(code)
    while i < n:
        if code[i] != "(":
            i += 1
            continue
        j = match_paren(code, i)
        if j < 0:
            break
        name_start, name_end = ident_span_before(code, i)
        name = code[name_start:name_end] if name_start >= 0 else ""
        q = j + 1
        while True:
            mq = QUAL_RE.match(code, q)
            if not mq:
                break
            q = mq.end()
        while q < n and code[q] in " \t\r\n":
            q += 1
        # 构造函数初始化列表 `X::X(int) : a_(0) {`
        if q < n and code[q] == ":":
            k = q + 1
            while k < n and code[k] not in "{;":
                k += 1
            q = k
            while q < n and code[q] in " \t\r\n":
                q += 1
        if name and name not in KEYWORDS and q < n and code[q] == "{":
            end = match_brace(code, q)
            if end > 0:
                body = code[q:end + 1]
                out.append(FuncDef(name=name, path=rel,
                                   line=bisect.bisect_right(starts, i),
                                   params=parse_params(code[i + 1:j]),
                                   body=body,
                                   is_stub=is_stub_function(body),
                                   span_start=name_start,
                                   span_end=end + 1))
                i = q + 1
                continue
        i = j + 1
    return out


def is_stub_function(body: str) -> bool:
    """该函数是否是「桩/未实现入口」——**从不返回 XF_OK**。

    ⚠ 这条判据同时解决两件事：① 手写桩（无哨兵行）里的字段名不算读取；
      ② 从不返回 XF_OK 的入口是「未实现」，它不读某字段**不构成死选项**。
    """
    if NOT_IMPL not in body:
        return False
    rets = set(RETURN_RE.findall(body))
    return OK_MARK not in rets


def infer_types(text: str, struct_names: set) -> dict:
    """从声明里推断「标识符 → 公共结构体类型」的映射。

    ⚠ 只认**能确定**的形态（局部量/形参的显式类型声明）；类型未知时返回空，
      证据降级为「名字级」，宁可漏报不可假红。
    """
    out = {}
    pat = re.compile(r"\b([A-Za-z_]\w*)\s*([*&]?)\s*([A-Za-z_]\w*)\s*"
                     r"(?:\[[^\]]*\])?\s*(?=[=;{)\[:,])")
    for m in pat.finditer(text):
        typename, name = m.group(1), m.group(3)
        if typename not in struct_names or name in KEYWORDS:
            continue
        out.setdefault(name, typename)
    return out


def split_chain(chain_text: str) -> list:
    """把 `-> opts . shiftInvert` 拆成 [('->','opts'), ('.','shiftInvert')]。"""
    return re.findall(r"(->|\.)\s*([A-Za-z_]\w*)", chain_text)


def chain_receiver(root: str, parts: list) -> tuple:
    """链式访问的（接收者, 最末字段名）。

    ⚠ 必须取**最末**一段：链 `self->opts.shiftInvert` 的字段是 `shiftInvert`，
      接收者是 `opts`（`self` 的成员，类型不可推断 ⇒ 名字级证据）。只取第一
      段会把字段认成 `opts`，于是真正的字段一次都没被看到——症状是「明明
      读了却报死选项」，即假红。
    """
    if not parts:
        return root, ""
    if len(parts) >= 2:
        return parts[-2][1], parts[-1][1]
    return root, parts[-1][1]


def is_write_access(code: str, pos: int) -> bool:
    """判断一次字段访问是「写」还是「读」（`pos` = 访问结束处）。"""
    m = ASSIGN_AHEAD_RE.match(code, pos)
    if not m:
        return False
    return m.group(1) == "="


def is_void_cast(body: str, pos: int) -> bool:
    """该访问是否位于 `(void)expr;` 强制丢弃转换之内。

    ⚠ XF 的桩用 `(void)param;` 明示「这个形参/字段我故意不读」——那是
      **「不读」的声明**，不是读取。若把它算成读取，则桩里提过一句的字段
      全部变成「已读」，门禁永远绿（这正是排除项 ④要防的事故）。
    """
    head = body[:pos].rstrip()
    return head.endswith("(void)")


def param_is_input(ctype: str, sname: str) -> bool:
    """该形参是「入参」（调用方设值、本侧只读）还是「出参」（本侧写、调用方读）。

    ⚠ 必须看**指针层数**：`const XfEigenMode** modes` 里的 `const` 修饰的是
      **被指向者**，最外层指针可变 ⇒ 本侧写、调用方读 ⇒ **出参**。若只看
      「类型里有没有 const」，就会把出参误判成入参，把「本侧写、调用方读」
      的正常报告结构体判成死选项——这是 XF 里大量存在的形态（`Ask*` 入口）。
    """
    idx = ctype.find(sname)
    if idx < 0:
        return True
    head = ctype[:idx]
    tail = ctype[idx + len(sname):]
    ptr_levels = tail.count("*")
    if ptr_levels == 0:
        return True                       # 按值 / 引用传入
    if ptr_levels == 1 and "const" in head:
        return True                       # const T* ⇒ 只读入参
    return False                          # T* / const T** ⇒ 可写 ⇒ 出参语义


# =============================================================================
# DO04：选项字段「读入局部量后该值从未生效」（读入即丢）
# -----------------------------------------------------------------------------
# 盲区由来（**事实**，不是推测）：既有规则把「读取结果被赋给局部量」这种形态
#   记作**读取**（DO03 只覆盖「读取结果被当成独立语句丢弃」这一小块，局部量的
#   def-use 追踪未实现）。于是下面这段**任何既有规则都不报**：
#       int32_t deep = opts->deep;   // 字段确实被读了 ⇒ DO01「写了从不读」不成立
#       (void)deep;                  // 值被显式丢弃 ⇒ DO02/DO03 都不成立
#   ⇒ 字段「被读了」所以「写了从不读」不成立；而「**读了不用**」没人判 ⇒
#   **G10 的真实盲区**。真实案例：`XfPrecondOpts` 的 `deep` 字段曾是这种形态
#   （在 G10 下完全隐形；后来被改成真实现，盲区才顺带消失）。
#
# 命中判据（**全部满足**才报；静态不可判定 ⇒ 一律不报，**宁可漏报不可假红**）：
#   ① **绑定**：局部量 v 的初值/赋值右侧是「**恰好一处字段读取**」的纯表达式；
#      该读取必须有**类型级证据**（接收者类型可推断为公共结构体、字段属于该
#      结构体、不是写、不是取地址）；表达式里**不得含函数调用**（调用可能有
#      副作用 ⇒ 不可判定 ⇒ 不报）。
#   ② **确实是局部量**：函数体内有声明、不是形参、类型**不含指针/引用**
#      （指针/引用可能与字段别名 ⇒ 不可判定 ⇒ 不报）。
#   ③ **值从未生效**：v 在函数体中的全部出现只可能是
#      「绑定点本身」/「纯写 `v = ...`」/「`(void)v` 显式丢弃」；
#      或（**DO04-B**）「使用出现**仅**位于 then 分支为空且无 else 的 if 条件式」。
#
# DO04-C（实参形态）：字段读取被当作**实参**直接传给某个 src/ 内的函数，而
#   该函数的**对应位置形参在整个函数体里从未出现**（⇒ 传进去也没用）。
#   守卫：函数名全局唯一（排除重载/同名静态函数）、非桩、形参按值传入。
#
# ⚠ **已知漏报形态**（宁可漏报不可假红 ⇒ 明确写在这里，不假装覆盖）：
#   ① 读取结果**传给了本工具看不到的函数**（跨模块/回调/虚函数）⇒ 不报；
#   ② 读取结果进入**数组/结构体/容器**后再被读 ⇒ 不报（需要完整 def-use）；
#   ③ 读取结果是**指针/引用/别名**（`&opts->f`、绑定到引用）⇒ 不报；
#   ④ 读取结果参与**含函数调用的表达式**（求值顺序/副作用不可判定）⇒ 不报；
#   ⑤ 读取结果在**多字段表达式**里（`a->f + b->g`）⇒ 不报（只判「恰好一处」）；
#   ⑥ 读取结果只被 `v += ...` / `v++` 之类**读-写**算子碰到 ⇒ 判作「被使用」⇒ 不报。
# =============================================================================
@dataclass
class CalleeInfo:
    """src/ 内一个**全局唯一命名**的函数（供 DO04-C 查「实参传给了不读它的人」）。"""

    func: FuncDef
    dead_params: list = field(default_factory=list)   # 每个形参：True = 从未被读


def _decl_type_ok(type_text: str) -> bool:
    """类型文本是否像「一个类型声明」而不是一条普通语句。

    ⚠ 必须排除 `return v;` / `delete p;` 这类语句：它们的「类型文本」会被
      解析成关键字 `return` / `delete` ⇒ 若当成声明，就会把形参/全局误认成局部量。
    """
    words = IDENT_RE.findall(type_text)
    core = [w for w in words if w not in TYPE_PREFIX_WORDS]
    if not core:
        return True                      # 形如 `auto`
    return core[0] not in NOT_TYPE_WORDS


def _expr_has_call(expr: str) -> bool:
    """表达式里是否含**函数调用**。

    ⚠ 调用可能带副作用（`f(g(opts->f))` 里 `g` 仍会执行）⇒ 该表达式是否
      「纯」不可静态判定 ⇒ 一律当作非纯 ⇒ 不报（宁可漏报不可假红）。
    """
    for m in CALL_SITE_RE.finditer(expr):
        if m.group(1) in KEYWORDS:
            continue
        return True
    return False


def _field_reads(expr: str, recv_types: dict, struct_fields: dict) -> list:
    """表达式里的「类型级证据的字段**读取**」→ [(结构体, 字段)]。

    ⚠ 只认**读**：不是写（`opts->f = 1`）、**不是取地址**（`&opts->f` 是求地址
      而不是读值，取地址不消费该选项的值）。
    ⚠ 字段必须**属于**推断出的那个结构体（同名不同结构体 ⇒ 不算）。
    """
    out = []
    for m in ACCESS_RE.finditer(expr):
        recv, fname = chain_receiver(m.group(1), split_chain(m.group(2)))
        stype = recv_types.get(recv)
        if not stype:
            continue
        if fname not in struct_fields.get(stype, ()):
            continue
        if is_write_access(expr, m.end()):
            continue
        if expr[:m.start()].rstrip().endswith("&"):
            continue
        out.append((stype, fname))
    return out


def _empty_if_spans(body: str) -> list:
    """「then 分支为空且无 else」的 if 语句的**条件区间** → [(起, 止), ...]。

    ⚠ 只收 `if`：`while (v) { }` 是**死循环**（条件真的有用）⇒ 绝不能算进去。
    ⚠ 有 `else` 分支时不收：条件仍可能影响走向（保守方向：宁可漏报）。
    """
    spans = []
    for m in re.finditer(r"\bif\s*\(", body):
        op = body.index("(", m.start())
        cp = match_paren(body, op)
        if cp < 0:
            continue
        j = cp + 1
        while j < len(body) and body[j] in " \t\r\n":
            j += 1
        if j < len(body) and body[j] == "{":
            cb = match_brace(body, j)
            if cb < 0:
                continue
            inner = body[j + 1:cb]
            end_branch = cb + 1
        elif j < len(body) and body[j] == ";":
            inner = ""
            end_branch = j + 1
        else:
            continue
        if inner.replace(";", "").strip():
            continue                      # 分支体非空 ⇒ 条件真的有用
        k = end_branch
        while k < len(body) and body[k] in " \t\r\n":
            k += 1
        if body[k:k + 4] == "else":
            continue                      # 有 else ⇒ 保守不报
        spans.append((op + 1, cp))
    return spans


def _param_by_value(ctype: str) -> bool:
    """该形参是**按值**传入（⇒ 实参的值被拷贝进去，形参不读就是纯浪费）。

    ⚠ `parse_params` 存下来的类型文本**已把形参名摘掉**（`int32_t v` → `int32_t`），
      故这里只能看类型文本里的 `*` / `&`（指针/引用 ⇒ 非按值）。
    """
    return "*" not in ctype and "&" not in ctype


def build_callee_index(funcs: list) -> dict:
    """函数名 → CalleeInfo（**只收全局唯一名**，避免重载/同名静态函数歧义）。

    ⚠ 桩函数不收：桩恒返回 XF_NOT_IMPLEMENTED，从不消费任何取值 ⇒
      「传给桩」是**未实现**（进度事实），不是缺陷。
    """
    by_name = {}
    for fn in funcs:
        by_name.setdefault(fn.name, []).append(fn)
    out = {}
    for name in sorted(by_name):
        group = by_name[name]
        if len(group) != 1:
            continue                     # 重载 / 同名静态函数 ⇒ 不可判定 ⇒ 不收
        fn = group[0]
        if fn.is_stub:
            continue
        dead = []
        for ctype, pname in fn.params:
            if not pname:
                dead.append(False)
                continue
            pat = re.compile(r"(?<![A-Za-z0-9_])" + re.escape(pname) +
                             r"(?![A-Za-z0-9_])")
            dead.append(not pat.search(fn.body) and _param_by_value(ctype))
        out[name] = CalleeInfo(func=fn, dead_params=dead)
    return out


def scan_dead_locals(fn: FuncDef, recv_types: dict,
                     struct_fields: dict) -> list:
    """DO04-A / DO04-B：字段读入局部量后，该局部量的值从未生效。

    返回 [(路径, 行, 结构体, 字段, 局部量名, 形态)]，形态 ∈ {"discard", "empty"}。
    """
    hits = []
    body = fn.body
    param_names = {p for _, p in fn.params}
    decl_types = {}
    for m in LOCAL_DECL_RE.finditer(body):
        t = m.group("type").strip()
        if not _decl_type_ok(t):
            continue
        decl_types.setdefault(m.group("name"), t)

    binds = []
    for m in LOCAL_DECL_BIND_RE.finditer(body):
        t = m.group("type").strip()
        if not _decl_type_ok(t):
            continue
        binds.append((m.group("name"), t, m.group("expr"), m.start("expr")))
    for m in LOCAL_ASSIGN_BIND_RE.finditer(body):
        t = decl_types.get(m.group("name"))
        if t is None:
            continue                 # 没有局部声明 ⇒ 可能是成员/全局 ⇒ 不报
        binds.append((m.group("name"), t, m.group("expr"), m.start("expr")))

    seen = set()
    for name, ttype, expr, eoff in binds:
        if name in param_names or name in seen:
            continue
        seen.add(name)
        if "*" in ttype or "&" in ttype:
            continue                 # 指针/引用可能与字段别名 ⇒ 不可判定 ⇒ 不报
        if _expr_has_call(expr):
            continue
        reads = _field_reads(expr, recv_types, struct_fields)
        if len(reads) != 1:
            continue                 # 不是「恰好一处字段读取」⇒ 不报
        stype, fname = reads[0]

        # v 的全部出现分类：`(void)v` 是丢弃、`v = ...` 是纯写、其余是「使用」
        # ⚠ 出现位置必须排除**成员/字段/作用域名**（`opts->deep` 里的 `deep`
        #   是**字段名**不是局部量 `deep`）：局部量常与同名字段同名（`deep`），
        #   不排除就会把「字段被读」本身算成「局部量被使用」⇒ 永远不判红。
        uses = []
        for m in re.finditer(r"(?<![A-Za-z0-9_.:>])" + re.escape(name) +
                             r"(?![A-Za-z0-9_])", body):
            if is_void_cast(body, m.start()):
                continue
            if re.match(r"\s*=(?!=)", body[m.end():]):
                continue             # 纯写（`v = ...`）；`v += ...` 不算（它读了 v）
            uses.append(m)
        line = fn.line + body.count("\n", 0, eoff)
        if not uses:
            hits.append((fn.path, line, stype, fname, name, "discard"))
            continue
        spans = _empty_if_spans(body)
        if spans and all(any(s <= m.start() < e for s, e in spans)
                         for m in uses):
            hits.append((fn.path, line, stype, fname, name, "empty"))
    return hits


def scan_dead_call_args(fn: FuncDef, recv_types: dict, struct_fields: dict,
                        callees: dict) -> list:
    """DO04-C：字段读取被当作实参传给一个「该形参从不参与计算」的函数。

    返回 [(路径, 行, 结构体, 字段, 被调函数名, "arg")]。
    """
    hits = []
    body = fn.body
    local_names = {p for _, p in fn.params}
    for m in LOCAL_DECL_RE.finditer(body):
        local_names.add(m.group("name"))
    for m in CALL_SITE_RE.finditer(body):
        name = m.group(1)
        cal = callees.get(name)
        if cal is None or name in local_names:
            continue                 # 非 src/ 函数 / 被同名局部量遮蔽 ⇒ 不报
        op = body.index("(", m.start())
        cp = match_paren(body, op)
        if cp < 0:
            continue
        args = split_top_commas(body[op + 1:cp])
        for idx, arg in enumerate(args):
            a = arg.strip()
            if not a or idx >= len(cal.dead_params):
                continue
            if not cal.dead_params[idx]:
                continue
            if _expr_has_call(a):
                continue
            reads = _field_reads(a, recv_types, struct_fields)
            if len(reads) != 1:
                continue
            stype, fname = reads[0]
            line = fn.line + body.count("\n", 0, op)
            hits.append((fn.path, line, stype, fname, name, "arg"))
    return hits


# =============================================================================
# DO01 的「整结构体拷贝」盲点：**整拷贝**算作「读到了源的每个字段」
# -----------------------------------------------------------------------------
# 盲点由来（**事实**，不是推测）：DO01 只认「逐字段读取」。当实现是**整结构体
# 拷贝**时，拷贝**确实读到了源的每一个字段**，但工具只认「逐字段读取」⇒
# **假红**（"调用方设了它也没用"是假的）。真实案例：
#   `XfSolver_ReportVerdict`（src/Solver/Fault/Fault.cpp）以 const 指针接收
#   **冻结的故障结构体**并**整体拷贝**进 `XfFaultCtx::fault` 槽；调用方可经
#   `XfSolver_AskFaultCtx` **原样读回** ⇒ 那 16 个字段**有消费者**（往返可读）
#   ⇒ **不是死选项** ⇒ 判红是**工具盲点**，不是契约缺口。
#
# 命中判据（**全部满足**才把「读取」记上；不可判定 ⇒ 一律不记）：
#   ① **形态**：整结构体拷贝语句（**只认这两种**）：
#      · `dst = *src;`（**整体**赋值；逐字段赋值 `dst.f = src.f` 不算整拷贝）
#      · `memcpy(&dst, src, sizeof(*src));` / `std::memcpy(...)` /
#        `sizeof *src`（尺寸必须取自**源对象** ⇒ 整对象拷贝）
#   ② **类型级证据**：源的类型可推断为**公共结构体**（形参/局部量的显式类型
#      声明）—— 与既有「类型级证据」口径一致（名字级证据不作判死证据）。
#   ③ **落点在公共面**（**关键判据**）：值必须真的到了调用方手里。
#      · 落点是 `recv.field` ⇒ `recv` 的类型必须是**公共结构体**；
#      · 落点是裸标识符（局部量/形参）⇒ 它的类型必须是**公共结构体**。
#      ⚠ 落点是**私有状态**（如 `XfEigenState::opts`、`UserSlot::vt`）⇒ 拷贝
#        只是把调用方设的值搬进内核内部缓冲，**调用方设了它依旧没人用** ⇒
#        **不算读取**。若把这类也算「读取」，真死选项会被洗白
#        （`XfEigenOpts.thickRestart` / `normalize` / `sigmaRe` / `sigmaIm`
#        正是这种形态：值被搬进 `XfEigenState::opts` 后**再无人读**，而它们
#        各自的登记消零条件是「功能落地」，不是「工具修好盲点」）。
#
# ⚠ **已知漏报形态**（宁可漏报不可假红 ⇒ 明确写在这里，不假装覆盖）：
#   ① 落点**类型不可推断**（接收者不是公共结构体）⇒ 不记（保守方向）。
#   ② `memcpy` 的尺寸实参不是 `sizeof(*src)` / `sizeof *src`
#      （如 `sizeof(Type)`、`sizeof(src[0])`）⇒ 不记。
#   ③ 拷贝链（拷贝进私有缓冲后再整拷出去）⇒ 只有**每一跳**都满足上述判据
#      才算 ⇒ 私有缓冲那一跳不记 ⇒ 保守方向。
#   ④ 拷贝源是**数组/指针算术**（`memcpy(p, q + 1, n)`）⇒ 不记。
# =============================================================================
def _strip_refs(expr: str) -> str:
    """把表达式归一：去掉 `*` / `&` 与空白 ⇒ 变量名或 `recv.field`。"""
    return expr.strip().lstrip("*&").strip()


def _dest_on_public_face(dest: str, recv_types: dict) -> bool:
    """拷贝的**落点**是否在公共面（值真的到了调用方手里）。

    ⚠ 链式落点（`recv.field`）：接收者的类型必须是**公共结构体**——私有状态
      （`XfEigenState::opts`）不是公共面：值搬进去只是换个地方存着，调用方
      设了它依旧没人用。
    ⚠ 裸标识符落点（局部量/形参）：其类型必须是**公共结构体**（与既有
      「类型级证据」口径一致；类型不可推断 ⇒ 不算，宁可漏报不可假红）。
    """
    s = _strip_refs(dest)
    parts = re.findall(r"(->|\.)\s*([A-Za-z_]\w*)", s)
    if parts:
        recv = s.split(parts[0][0], 1)[0].strip()
        return bool(recv_types.get(recv))
    return bool(recv_types.get(s))


def scan_struct_copies(fn: FuncDef, recv_types: dict) -> set:
    """本函数里的「整结构体拷贝」⇒ 被拷贝结构体的**每个字段**都被读到。

    返回「拷贝源的结构体类型」集合（每个类型算一次整拷贝）。
    ⚠ 只有**落点在公共面**的整拷贝才计入（见本节 ③ 与 `_dest_on_public_face`）。
    """
    out = set()
    body = fn.body
    # 形态 ①：`dst = *src;`
    for m in STRUCT_COPY_ASSIGN_RE.finditer(body):
        src = _strip_refs(m.group("src"))
        stype = recv_types.get(src)
        if not stype:
            continue
        if not _dest_on_public_face(m.group("dst"), recv_types):
            continue
        out.add(stype)
    # 形态 ②：`memcpy(&dst, src, sizeof(*src));`
    for m in MEMCPY_CALL_RE.finditer(body):
        op = m.end() - 1                       # 匹配的 `(` 的下标
        cp = match_paren(body, op)
        if cp < 0:
            continue
        args = split_top_commas(body[op + 1:cp])
        if len(args) < 3:
            continue
        dst, src, size_expr = args[0], args[1], args[2]
        src_id = _strip_refs(src)
        sm = SIZEOF_DEREF_RE.match(size_expr)
        if not sm:
            continue
        sized = sm.group(1) or sm.group(2)
        if sized != src_id:
            continue                           # 尺寸取的不是源对象 ⇒ 非整对象拷贝
        stype = recv_types.get(src_id)
        if not stype:
            continue
        if not _dest_on_public_face(dst, recv_types):
            continue
        out.add(stype)
    return out


# =============================================================================
# 主流程
# =============================================================================
def collect_headers(inc: pathlib.Path, root: pathlib.Path) -> tuple:
    """扫公共头 → (结构体列表, 头文件数)。"""
    structs = []
    files = 0
    for f in sorted(inc.rglob("*.h"), key=lambda p: p.as_posix()):
        try:
            text = f.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        if not text.strip():
            continue
        files += 1
        structs.extend(parse_header_structs(rel_to(f, root), text))
    return structs, files


def rel_to(path: pathlib.Path, root: pathlib.Path) -> str:
    """仓库相对路径（POSIX 形态）——**绝不写绝对路径**，否则输出不可复现。"""
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()


def mask_spans(code: str, spans: list) -> str:
    """把给定区间替换成等长空格（**保留换行** ⇒ 行号不变）。"""
    if not spans:
        return code
    out = list(code)
    for s, e in spans:
        for i in range(max(0, s), min(e, len(out))):
            if out[i] != "\n":
                out[i] = " "
    return "".join(out)


def collect_src(src: pathlib.Path, root: pathlib.Path) -> tuple:
    """扫 src/（排除生成桩文件）→ (函数列表, 出现的标识符集合, 非桩文件数)。

    ⚠ `src/` 下的**私有头**（如 `Linalg/Sparse/CsrInternal.h`）也是实现代码，
      里面的字段读取同样是证据，故一并扫。
    ⚠ **桩函数整段屏蔽**（签名 + 函数体）后才取标识符：桩的形参类型
      （`const XfFieldSpec* spec`）**不是**「该结构体在 src/ 的真实实现里出现过」
      ——桩恒返回 XF_NOT_IMPLEMENTED，从不消费任何取值。若不屏蔽，`XfFieldSpec`
      这类「只有桩入口」的结构体会被误判成「读取方在 src/ 外」，而真相是
      **实现尚未落地**（W001）⇒ 口径必须按**真实实现代码**算，不按桩算。
    """
    funcs = []
    idents = set()
    real_files = 0
    if not src.is_dir():
        return funcs, idents, real_files
    files = [p for p in src.rglob("*")
             if p.suffix in (".cpp", ".h") and p.is_file()]
    for f in sorted(files, key=lambda p: p.as_posix()):
        try:
            text = f.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        if STUB_MARK in text:
            continue                      # 生成桩：字段名出现也不算「已读」
        code = blank_noncode(text)
        starts = [0]
        for idx, ch in enumerate(text):
            if ch == "\n":
                starts.append(idx + 1)
        rel = rel_to(f, root)
        file_funcs = find_functions(code, rel, starts)
        funcs.extend(file_funcs)
        if any(not fn.is_stub for fn in file_funcs):
            real_files += 1
        stub_spans = [(fn.span_start, fn.span_end) for fn in file_funcs
                      if fn.is_stub and fn.span_end > fn.span_start]
        idents.update(IDENT_RE.findall(mask_spans(code, stub_spans)))
    return funcs, idents, real_files


def analyze(root: pathlib.Path, whole_copy: bool = True) -> dict:
    """全量分析：返回发现、提示与统计。

    ⚠ `whole_copy=False` 只给**自测**用：关掉「整结构体拷贝算作读取」这条
      规则，用来在同一次运行里做「改前 / 改后」对照（证明该盲点真实存在）。
      门禁主体一律走默认值 `True`。
    """
    inc = root / "include" / "XF"
    if not inc.is_dir():
        print(f"deadopts: 公共头目录不存在：{inc}", file=sys.stderr)
        _premise_guard("公共头目录不存在")
    structs, header_files = collect_headers(inc, root)
    if header_files == 0:
        print("deadopts: 公共头基数为 0 —— 门禁假绿，" + _premise_tail(), file=sys.stderr)
        _premise_guard("公共头基数为 0")
    if not structs:
        print("deadopts: 公共结构体基数为 0 —— 门禁假绿，" + _premise_tail(), file=sys.stderr)
        _premise_guard("公共结构体基数为 0")

    struct_names = {s.name for s in structs}
    # 字段名 → 拥有该字段的结构体集合（名字级证据的歧义判定用）
    field_owner = {}
    # 结构体名 → 该结构体的字段集合（DO04 用：字段必须**属于**推断出的结构体）
    struct_fields = {}
    for s in structs:
        for fd in s.fields:
            field_owner.setdefault(fd.name, set()).add(s.name)
            if not fd.excluded:
                struct_fields.setdefault(s.name, set()).add(fd.name)

    funcs, idents, real_files = _collect_src_checked(root / "src", root)
    callees = build_callee_index(funcs)

    typed_read = {}        # (结构体, 字段) → 次数
    typed_write = {}
    name_read = {}        # 字段名 → 次数
    consumers = {}        # 结构体 → [(函数名, 是否入参, 该函数读到的字段集合)]
    discards = []         # (路径, 行, 结构体或空, 字段名)
    dead_params = []      # (路径, 行, 函数名, 形参名)
    dead_locals = []      # (路径, 行, 结构体, 字段, 局部量/被调函数, 形态)

    for fn in funcs:
        recv_types = {}
        for ctype, pname in fn.params:
            for t in IDENT_RE.findall(ctype):
                if t in struct_names:
                    recv_types[pname] = t
        recv_types.update(infer_types(fn.body, struct_names))

        # 本函数读到的（结构体 → 字段集合），用于判定「是否真的消费」
        own_reads = {}
        for m in ACCESS_RE.finditer(fn.body):
            recv, fname = chain_receiver(m.group(1), split_chain(m.group(2)))
            if fname not in field_owner:
                continue
            if is_void_cast(fn.body, m.start()):
                continue                      # `(void)x;` 是「不读」的声明
            write = is_write_access(fn.body, m.end())
            stype = recv_types.get(recv)
            if stype:
                key = (stype, fname)
                if write:
                    typed_write[key] = typed_write.get(key, 0) + 1
                else:
                    typed_read[key] = typed_read.get(key, 0) + 1
                    own_reads.setdefault(stype, set()).add(fname)
            elif not write:
                name_read[fname] = name_read.get(fname, 0) + 1

        # 整结构体拷贝（DO01 的「读取」判定补盲点）：`dst = *src;` 与
        # `memcpy(&dst, src, sizeof(*src))` ⇒ 源结构的**每个字段**都被读到
        # ⚠ 仅当**落点在公共面**才算（私有状态只是把值搬进内部缓冲 ⇒ 调用方
        #   设了它依旧没人用 ⇒ 不能算「读取」，否则真死选项被洗白）。
        if whole_copy:
            for stype in scan_struct_copies(fn, recv_types):
                for fname in struct_fields.get(stype, ()):
                    key = (stype, fname)
                    typed_read[key] = typed_read.get(key, 0) + 1
                    own_reads.setdefault(stype, set()).add(fname)

        # 登记消费者：本函数的形参里有本结构体 ⇒ 它是本结构体的入口。
        # ⚠ 桩/未实现入口**不算消费者**：桩的「接收」只是契约转写，不是消费
        #   （它恒返回 XF_NOT_IMPLEMENTED，从不消费任何取值）。
        if not fn.is_stub:
            for ctype, pname in fn.params:
                for t in IDENT_RE.findall(ctype):
                    if t in struct_names:
                        consumers.setdefault(t, []).append(
                            (fn.name, param_is_input(ctype, t),
                             own_reads.get(t, set())))

        # 被丢弃的读取（DO03 形态①）：整条语句只有一个字段访问
        for m in DISCARD_RE.finditer(fn.body):
            recv, fname = chain_receiver(m.group(1), split_chain(m.group(2)))
            if fname not in field_owner:
                continue
            stype = recv_types.get(recv)
            line = fn.line + fn.body.count("\n", 0, m.start())
            discards.append((fn.path, line, stype, fname, fn.name))
        # 形参：函数体内完全没出现 ⇒ 接收后从未参与计算
        # ⚠ 桩/未实现入口不查：桩的形参本就不参与计算（`(void)x;` 已明示），
        #   查它是噪声。`-Wunused-parameter` 同样会对桩报警，故这不是缺口。
        if fn.is_stub:
            continue
        # DO04：选项字段**读入局部量后该值从未生效**（读入即丢）
        # ⚠ 桩不查：桩的局部量本就不参与计算（`(void)x;` 已明示）⇒ 查它是噪声。
        dead_locals.extend(scan_dead_locals(fn, recv_types, struct_fields))
        dead_locals.extend(scan_dead_call_args(fn, recv_types, struct_fields,
                                                callees))
        for ctype, pname in fn.params:
            if not pname:
                continue
            pat = re.compile(r"(?<![A-Za-z0-9_])" + re.escape(pname) +
                             r"(?![A-Za-z0-9_])")
            if not pat.search(fn.body):
                dead_params.append((fn.path, fn.line, fn.name, pname))

    # ── 判死与分类 ────────────────────────────────────────────────────────
    findings = []
    advisories = []
    counts = {ADV_PENDING: 0, ADV_WEAK: 0, ADV_OUTSIDE: 0, ADV_OUTPARAM: 0}
    for s in structs:
        cs = consumers.get(s.name, [])
        # 「真消费」= 以入参接收**且确实读了本结构体的其它字段**（structSize
        # 是 ABI 校验，不算消费）。只做 ABI 校验或整表登记的入口不算消费。
        real_in = sorted({n for (n, i, r) in cs
                          if i and (r - {ABI_SIZE_FIELD})})
        out_cs = sorted({n for (n, i, r) in cs if not i})
        for fd in s.fields:
            if fd.excluded:
                continue
            key = (s.name, fd.name)
            if typed_read.get(key):
                continue
            if name_read.get(fd.name):
                advisories.append(Finding(
                    ADV_WEAK, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 只有名字级证据"
                    f"（同名但类型不匹配的字段被读到），证据弱、需人工复核"))
                counts[ADV_WEAK] += 1
                continue
            if real_in:
                findings.append(Finding(
                    RULE_FIELD, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 被 {real_in[0]} "
                    f"以 const 入参接收却**从未被读取**（写了从不读 ⇒ "
                    f"调用方设了它也没用）",
                    key=f"{s.name}.{fd.name}"))
            elif out_cs:
                advisories.append(Finding(
                    ADV_OUTPARAM, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 只经可变指针传出"
                    f"（{out_cs[0]}）：本侧写、调用方读，src/ 内读不到是契约使然"))
                counts[ADV_OUTPARAM] += 1
            elif s.name in idents:
                advisories.append(Finding(
                    ADV_OUTSIDE, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 在 src/ 内**没有入口"
                    f"接收该结构体**（读取方可能在 src/ 之外：宿主回调/未实现）"))
                counts[ADV_OUTSIDE] += 1
            else:
                advisories.append(Finding(
                    ADV_PENDING, s.header, fd.line,
                    f"公共结构体 {s.name} 的字段 {fd.name} 实现尚未落地"
                    f"（该结构体在 src/ 的真实实现中尚未出现）"))
                counts[ADV_PENDING] += 1

    for path, line, stype, fname, func in discards:
        if stype:
            findings.append(Finding(
                RULE_DISCARD, path, line,
                f"字段访问 {stype}.{fname} 的读取结果被直接丢弃"
                f"（读到了但未影响任何输出）",
                key=f"{path}::{func}.{fname}"))
        else:
            advisories.append(Finding(
                ADV_WEAK, path, line,
                f"字段访问 .{fname} 的读取结果被直接丢弃（类型未推断，仅提示）"))
            counts[ADV_WEAK] += 1

    for path, line, fname, pname in dead_params:
        findings.append(Finding(
            RULE_PARAM, path, line,
            f"函数 {fname} 的形参 {pname} 接收后从未参与计算"
            f"（形参接收即丢弃）",
            key=f"{path}::{fname}.{pname}"))

    for path, line, stype, fname, who, form in dead_locals:
        if form == "arg":
            msg = (f"字段访问 {stype}.{fname} 被当作实参传给 {who}，"
                   f"而该函数的对应形参从未参与计算（值传进去也没用）")
            key = f"{path}::{who}#{fname}@arg"
        elif form == "empty":
            msg = (f"字段访问 {stype}.{fname} 读入局部量 {who} 后，"
                   f"该值只用于**分支体为空**的条件判断（判断了但不影响任何输出）")
            key = f"{path}::{who}#{fname}@empty"
        else:
            msg = (f"字段访问 {stype}.{fname} 读入局部量 {who} 后该值从未生效"
                   f"（读入即丢：此后只有赋值/覆盖或 (void) 丢弃，没有任何使用）")
            key = f"{path}::{who}#{fname}"
        findings.append(Finding(RULE_DEADLOCAL, path, line, msg, key=key))

    findings.sort(key=lambda x: (x.path, x.line, x.rule))
    advisories.sort(key=lambda x: (x.path, x.line, x.rule))
    return {
        "findings": findings,
        "advisories": advisories,
        "headers": header_files,
        "structs": len(structs),
        "fields": sum(len(s.fields) for s in structs),
        "src_files": real_files,
        "funcs": len(funcs),
        "counts": counts,
    }


def load_registry(path: pathlib.Path) -> dict:
    """读「已知项登记名单」：每行 `键  理由`（**理由必填**）。

    ⚠ 键有两种形态：① 语义键 `<结构体>.<字段>` / `<路径>::<函数>.<名>`
      （内嵌表用的形态，**不依赖行号**——公共头一改行号就漂，行号键会悄悄
      失效）；② 位置键 `路径:行`（外部补充名单用的形态）。
    ⚠ 登记不等于豁免：登记项仍**逐条打印**，只是不参与退出码；没有理由的
      行一律拒绝（防止名单退化成"无声忽略"）。
    """
    reg = {}
    if not path.is_file():
        return reg
    try:
        text = path.read_text(encoding="utf-8")
    except (UnicodeDecodeError, OSError):
        return reg
    for ln in text.splitlines():
        s = ln.strip()
        if not s or s.startswith("#"):
            continue
        parts = s.split(None, 1)
        key = parts[0].strip()
        reason = parts[1].strip() if len(parts) > 1 else ""
        if not reason:
            print(f"  ⚠ 登记行缺理由，已忽略：{key}", file=sys.stderr)
            continue
        reg[key] = reason
    return reg


def build_registry(root: pathlib.Path, extra: pathlib.Path) -> dict:
    """内嵌登记表（`REGISTERED`）＋ 外部补充名单（`--register`）。

    ⚠ 内嵌表**优先**于外部名单的同名键：内嵌表是负责人裁定的落点，
      外部名单只是临时补充。
    """
    reg = dict(load_registry(extra))
    reg.update(REGISTERED)
    return reg


def run(root: pathlib.Path, registry: dict, strict: bool,
        do_report: bool, strict_pending: bool = False) -> tuple:
    """门禁主体：分析 → 分类（违规 / 已登记 / 提示）→ 打印 → 退出码。

    返回 `(退出码, 分析结果)`——自测要用同一套主体来验证登记与 `--strict`
    的行为，故主体与 CLI 拆开。
    """
    res = analyze(root)
    findings = res["findings"]
    advisories = res["advisories"]

    hard = []
    registered = []
    for fd in findings:
        reason = registry.get(fd.key) or registry.get(f"{fd.path}:{fd.line}")
        if reason:
            registered.append((fd, reason))
        else:
            hard.append(fd)

    for fd in hard:
        note = DISPATCH.get(fd.key)
        if note:
            print(f"  {fd} —— {note}")
        else:
            print(f"  {fd}")
    for fd, reason in registered:
        print(f"  {fd.path}:{fd.line}: [已登记] {fd.msg} —— 登记理由：{reason}")
    if do_report:
        for ad in advisories:
            print(f"  {ad}")

    n_rule = {}
    for fd in hard:
        n_rule[fd.rule] = n_rule.get(fd.rule, 0) + 1
    parts = "、".join(f"{r} {n_rule[r]}" for r in sorted(n_rule)) or "0"
    r_rule = {}
    for fd, _ in registered:
        r_rule[fd.rule] = r_rule.get(fd.rule, 0) + 1
    rparts = "、".join(f"{r} {r_rule[r]}" for r in sorted(r_rule)) or "0"
    counts = res["counts"]
    print(f"deadopts: 公共头 {res['headers']} 个 / 公共结构体 {res['structs']} 个 / "
          f"字段 {res['fields']} 个")
    print(f"deadopts: src/ 真实实现文件 {res['src_files']} 个 / "
          f"函数 {res['funcs']} 个（生成桩不计）")
    print(f"deadopts: 违规 {len(hard)} 处（{parts}）；已登记 {len(registered)} 处"
          f"（{rparts}）；提示 {len(advisories)} 处（未落地 {counts[ADV_PENDING]} / "
          f"弱证据 {counts[ADV_WEAK]} / 读取方在 src/ 外 {counts[ADV_OUTSIDE]} / "
          f"出参语义 {counts[ADV_OUTPARAM]}）")
    if registered:
        print("  ⚠ 登记项**不是豁免**：每次运行照常打印，`--strict` 可令其判红，"
              "删掉登记行即恢复判红")
    if strict and registered:
        print(f"  ⚠ `--strict`：{len(registered)} 处登记项一并判红")
    if counts[ADV_PENDING] and not strict_pending:
        print("  ⚠ 「实现未落地」是进度事实而非缺陷，默认不判红"
              "（--strict-pending 可一键升级）", file=sys.stderr)
    code = 1 if (hard or (registered and strict)) else 0
    return code, res


# =============================================================================
# 自测：反例样本（`--selftest`）
# =============================================================================
SAMPLE_HEADER = """/*==== 盒式头（自测样本）====*/
#ifndef XF_CORE_DEMO_H
#define XF_CORE_DEMO_H
#ifdef __cplusplus
extern "C" {
#endif

/// 自测样本选项（违规样本）
typedef struct XfDemoOpts {
    int32_t structSize;   ///< **首字段，必须 == sizeof(XfDemoOpts)**（属 ABI）
    int32_t deadField;    ///< 写了从不读 ⇒ DO01 的目标形态
    int32_t liveField;    ///< 真被读了 ⇒ 证明「该结构体已被消费」
    int32_t droppedField; ///< 读到了但结果被丢弃 ⇒ DO03 的目标形态
    int32_t voidedField;  ///< 读入局部量后被 (void) 丢弃 ⇒ DO04 的目标形态
    int32_t branchField;  ///< 读入局部量后只用于空分支条件 ⇒ DO04 的目标形态
    int32_t argField;     ///< 作为实参传给一个不读该形参的函数 ⇒ DO04 的目标形态
} XfDemoOpts;

int32_t XfDemo_Run(const XfDemoOpts* opts, int32_t unusedParam);
int32_t XfDemo_Ignore(int32_t value);

#ifdef __cplusplus
}
#endif
#endif
"""

SAMPLE_SRC = """// 自测样本：真实实现（**非桩**：没有 XF_NOT_IMPLEMENTED）
extern "C" {

int32_t XfDemo_Run(const XfDemoOpts* opts, int32_t unusedParam)
{
    if (opts == nullptr) {
        return XF_BAD_PARAM;
    }
    opts->droppedField;                  /* DO03：读取结果被直接丢弃 */
    int32_t voidedField = opts->voidedField;  /* DO04：读入局部量（**局部量与字段同名**） */
    (void)voidedField;                   /* DO04：显式丢弃（读入即丢） */
    int32_t branchField = opts->branchField;  /* DO04：读入局部量（**局部量与字段同名**） */
    if (branchField) { }                 /* DO04：只用于分支体为空的条件 */
    XfDemo_Ignore(opts->argField);       /* DO04：传给一个不读该形参的函数 */
    return (opts->liveField > 0) ? 0 : 1;
}

int32_t XfDemo_Ignore(int32_t value)    /* 形参从不参与计算 ⇒ DO02 */
{
    return 0;
}

}  // extern "C"
"""

SAMPLE_HEADER_CLEAN = """/*==== 盒式头（自测正例样本）====*/
#ifndef XF_CORE_DEMO_H
#define XF_CORE_DEMO_H
#ifdef __cplusplus
extern "C" {
#endif

/// 自测样本选项（正例样本：每个字段都被读，形参都被用）
typedef struct XfDemoOpts {
    int32_t structSize;   ///< **首字段，必须 == sizeof(XfDemoOpts)**（属 ABI）
    int32_t liveField;    ///< 真被读了
    int32_t usedField;    ///< 读入局部量后**真被使用** ⇒ 不该报 DO04
} XfDemoOpts;

int32_t XfDemo_Run(const XfDemoOpts* opts);

#ifdef __cplusplus
}
#endif
#endif
"""

SAMPLE_SRC_CLEAN = """// 自测正例样本：字段全被读、形参全被用 ⇒ 应当 0 告警
extern "C" {

int32_t XfDemo_Run(const XfDemoOpts* opts)
{
    if (opts == nullptr) {
        return XF_BAD_PARAM;
    }
    int32_t usedField = opts->usedField;      /* 真使用：参与返回值 ⇒ 不该报 DO04 */
    return (usedField > 0 && opts->liveField > 0) ? 0 : 1;
}

}  // extern "C"
"""


SAMPLE_HEADER_COPY = """/*==== 盒式头（自测样本：整结构体拷贝）====*/
#ifndef XF_CORE_DEMOCOPY_H
#define XF_CORE_DEMOCOPY_H
#ifdef __cplusplus
extern "C" {
#endif

/// 自测样本：**整结构体拷贝**（`dst = *src` / `memcpy`）⇒ 每个字段都被读到
typedef struct XfDemoCopy {
    int32_t structSize;    ///< **首字段，必须 == sizeof(XfDemoCopy)**（属 ABI）
    int32_t readField;     ///< 逐字段读取 ⇒ 证明「该结构体已被消费」
    int32_t copiedField;   ///< **只经整结构体拷贝被读到** ⇒ 不该报 DO01
} XfDemoCopy;

int32_t XfDemoCopy_Run(const XfDemoCopy* src, XfDemoCopy* dst);
int32_t XfDemoCopy_Memcpy(const XfDemoCopy* src, XfDemoCopy* dst);

#ifdef __cplusplus
}
#endif
#endif
"""

SAMPLE_SRC_COPY = """// 自测样本：**整结构体拷贝**（**每个字段都被读到** ⇒ 不该报 DO01）
#include <cstring>

extern "C" {

int32_t XfDemoCopy_Run(const XfDemoCopy* src, XfDemoCopy* dst)
{
    if (src == nullptr || dst == nullptr) {
        return XF_BAD_PARAM;
    }
    *dst = *src;                           /* 整结构体拷贝（形态①：整体赋值） */
    return (src->readField > 0) ? 0 : 1;   /* 逐字段读取（证明结构体已被消费） */
}

int32_t XfDemoCopy_Memcpy(const XfDemoCopy* src, XfDemoCopy* dst)
{
    if (src == nullptr || dst == nullptr) {
        return XF_BAD_PARAM;
    }
    std::memcpy(dst, src, sizeof(*src));   /* 整结构体拷贝（形态②：memcpy） */
    return (src->readField > 0) ? 0 : 1;
}

}  // extern "C"
"""


def _write_sample(base: pathlib.Path, with_violation: bool) -> pathlib.Path:
    """在临时目录里造一份样本树（**不落进仓库**）。

    ⚠ 用**字节写入**而非 `write_text`：后者在 Windows 上会把 `\\n` 翻译成
      `\\r\\n`，而本工具的行级正则（DO03 的语句形态）要求行尾是纯 `\\n`。
    """
    inc = base / "include" / "XF" / "Core"
    src = base / "src" / "Core"
    inc.mkdir(parents=True, exist_ok=True)
    src.mkdir(parents=True, exist_ok=True)
    (inc / "Demo.h").write_bytes(
        (SAMPLE_HEADER if with_violation else SAMPLE_HEADER_CLEAN).encode("utf-8"))
    (src / "Demo.cpp").write_bytes(
        (SAMPLE_SRC if with_violation else SAMPLE_SRC_CLEAN).encode("utf-8"))
    return base


def _write_copy_sample(base: pathlib.Path) -> pathlib.Path:
    """在临时目录里造一份「整结构体拷贝」样本树（**不落进仓库**）。

    ⚠ 样本的 `copiedField` **只经整结构体拷贝被读到** ⇒ 按 DO01 的字面口径
      （只认逐字段读取）它会被误判成死选项 ⇒ 这就是**自测要证明的盲点**。
    """
    inc = base / "include" / "XF" / "Core"
    src = base / "src" / "Core"
    inc.mkdir(parents=True, exist_ok=True)
    src.mkdir(parents=True, exist_ok=True)
    (inc / "DemoCopy.h").write_bytes(SAMPLE_HEADER_COPY.encode("utf-8"))
    (src / "DemoCopy.cpp").write_bytes(SAMPLE_SRC_COPY.encode("utf-8"))
    return base


def selftest() -> int:
    """跑一遍**反例**：造违规样本 ⇒ 必须被抓到；再造干净样本 ⇒ 必须无告警；
    再造「整结构体拷贝」样本 ⇒ **改前报出 / 改后不报**（DO01 盲点的自证）。

    这是 `lint.py` 头注那条纪律（「任何一条规则的"新增即红"承诺，都必须有一条
    能触发它的反例测试」，否则该规则视为未验证）在本工具上的落实。
    样本只落在系统临时目录，跑完即删。
    """
    ok = True
    with tempfile.TemporaryDirectory(prefix="deadopts_selftest_") as tmp:
        base = pathlib.Path(tmp)
        bad = _write_sample(base / "bad", with_violation=True)
        good = _write_sample(base / "good", with_violation=False)

        print("deadopts --selftest: 违规样本树（系统临时目录，跑完即删）")
        code_bad, res_bad = run(bad, dict(REGISTERED), False, False)
        rules = sorted({f.rule for f in res_bad["findings"]})
        print(f"deadopts --selftest: 违规样本命中规则 {rules}（退出码 {code_bad}）")
        for want in (RULE_FIELD, RULE_PARAM, RULE_DISCARD, RULE_DEADLOCAL):
            if want not in rules:
                print(f"  ✘ 反例未触发 {want} —— 该规则视为**未验证**",
                      file=sys.stderr)
                ok = False
        if code_bad == 0:
            print("  ✘ 违规样本未判红", file=sys.stderr)
            ok = False

        print("deadopts --selftest: 正例样本树")
        code_good, res_good = run(good, dict(REGISTERED), False, False)
        n_good = len(res_good["findings"]) + len(res_good["advisories"])
        print(f"deadopts --selftest: 正例样本告警 {n_good} 处（退出码 {code_good}）")
        if n_good or code_good:
            print("  ✘ 正例本应 0 告警且退出码 0", file=sys.stderr)
            ok = False

        # 新增反例：**整结构体拷贝** ⇒ 该字段**不算**死选项（DO01 的盲点）
        # ⚠ 「改前 / 改后」在**同一次运行**里对照：`whole_copy=False` 即关闭
        #   本条规则（= 改前的判定口径），`True` 即现行口径 ⇒ 两者的差异就是
        #   本条规则的效果，**不靠登记压住**。
        copy = _write_copy_sample(base / "copy")
        res_legacy = analyze(copy, whole_copy=False)
        res_now = analyze(copy, whole_copy=True)
        legacy_keys = [f.key for f in res_legacy["findings"]]
        now_keys = [f.key for f in res_now["findings"]]
        n_now_adv = len(res_now["advisories"])
        print("deadopts --selftest: 整结构体拷贝样本"
              "（DO01 的「整结构体拷贝」盲点）")
        print(f"deadopts --selftest:   改前（不把整结构体拷贝计为读取）报出："
              f"{'、'.join(legacy_keys) or '（无）'}（{len(legacy_keys)} 处）")
        print(f"deadopts --selftest:   改后（把整结构体拷贝计为读取）不报："
              f"{'、'.join(now_keys) or '（无）'}（{len(now_keys)} 处；"
              f"提示 {n_now_adv} 处）")
        if "XfDemoCopy.copiedField" not in legacy_keys:
            print("  ✘ 改前未报出 ⇒ 该盲点不存在 ⇒ 本反例无效", file=sys.stderr)
            ok = False
        if now_keys or n_now_adv:
            print("  ✘ 改后仍报出 ⇒ 「整结构体拷贝」未被计为读取", file=sys.stderr)
            ok = False

        # 登记机制的**自证**：登记项必须照常打印、默认不判红、`--strict` 判红
        # ⚠ 登记**全部**发现再验「不判红」：只登记其中一条时，其余未登记的违规
        #   **仍应判红** ⇒ 退出码非 0 是**正确行为**，不是缺陷。上一版自测就栽在
        #   这里：期望写成 0、实测 1 —— 错的是**自测的期望**，不是工具。
        reg = {fd.key: "自测用的登记理由（登记 ≠ 豁免）"
               for fd in res_bad["findings"]}
        print(f"deadopts --selftest: 把全部 {len(reg)} 条登记后"
              "（登记项须照常打印，且默认不判红）")
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code_reg, _ = run(bad, reg, False, False)
        printed = buf.getvalue()
        print(f"deadopts --selftest: 登记后退出码 {code_reg}（应为 0：登记项不判红）")
        if code_reg != 0:
            print("  ✘ 登记项仍被判红", file=sys.stderr)
            ok = False
        if "[已登记]" not in printed:
            print("  ✘ 登记项没有被打印出来（登记 ≠ 静默放过）", file=sys.stderr)
            ok = False
        code_strict, _ = run(bad, reg, True, False)
        print(f"deadopts --selftest: 登记后加 `--strict` 退出码 {code_strict}"
              f"（应非 0：登记项不得被吞掉）")
        if code_strict == 0:
            print("  ✘ `--strict` 未让登记项判红 ⇒ 登记项被吞掉了", file=sys.stderr)
            ok = False

        # 「基数为 0 ⇒ 判红」的自证（假绿纪律）
        empty = base / "empty"
        (empty / "include" / "XF").mkdir(parents=True, exist_ok=True)
        try:
            analyze(empty)
            print("  ✘ 公共头基数为 0 却未判红", file=sys.stderr)
            ok = False
        except SystemExit as exc:
            code_empty = exc.code
            print(f"deadopts --selftest: 公共头基数为 0 ⇒ 退出码 {code_empty}"
                  f"（应非 0：扫了 0 个公共头不是「通过」）")
            if not code_empty:
                ok = False
    print(f"deadopts --selftest: {'通过' if ok else '失败'}"
          f"（每条规则都有能触发它的反例）")
    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G10：死选项门禁（公共结构体字段/函数形参「写了从不读」）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--check", action="store_true",
                    help="只校验（默认行为，本工具从不写盘）：有违规返回非 0")
    ap.add_argument("--report", action="store_true",
                    help="逐条打印（含非违规的提示类），只读")
    ap.add_argument("--register", default="docs/DEFECTS/deadopts_known.txt",
                    help="已知项登记名单（键 + 理由）；文件不存在即无外部登记项")
    ap.add_argument("--strict", action="store_true",
                    help="把「已登记」项也按判红处理（证明登记项没被吞掉）")
    ap.add_argument("--strict-pending", action="store_true",
                    help="把「实现未落地」（W001）也按判红处理（默认只提示）")
    ap.add_argument("--selftest", action="store_true",
                    help="跑反例自测：造违规样本 ⇒ 必须被抓到（样本只在临时目录）")
    ap.add_argument("--allow-missing-premise", action="store_true",
                    help="**显式**豁免「判据前提缺失 ⇒ 判红」：前提缺失仍照常"
                         "打印（留痕），但不再判红（只给故意构造的沙箱树用）")
    args = ap.parse_args()
    global _ALLOW_MISSING_PREMISE      # ⚠ 落位在 `args` 之后 ⇒ 不移动上方行号
    _ALLOW_MISSING_PREMISE = args.allow_missing_premise
    if args.selftest:
        return selftest()
    root = pathlib.Path(args.root).resolve()
    reg_path = pathlib.Path(args.register)
    if not reg_path.is_absolute():
        reg_path = root / reg_path
    registry = build_registry(root, reg_path)
    code, _ = run(root, registry, args.strict, args.report, args.strict_pending)
    return code


# ⚠ **显式豁免开关**（`GATE-PREMISE-SANDBOX-FLAG`）：「前提缺失 ⇒ 判红」的
#   **显式**豁免通道。
#   · 默认 False ⇒ 前提缺失**照旧判红**（退出码 2 不变；判据只加严、不放松）。
#   · 只有命令行**显式**带 `--allow-missing-premise` 时才为 True ⇒ 前提缺失
#     **仍照常打印**（留痕）但**不判红**，门禁继续跑完并给出**真实**结论。
#   · **没有自动识别**：不存在「看起来像沙箱就放过」的隐式兜底 ⇒ 豁免必须
#     由调用方逐点声明（XF 铁律：豁免必须显式）。
#   · ⚠ **落位理由**：本文件的行号被 `docs/DEFECTS/evidence/**` 引用（最晚
#     一处在本文件 `main()` 内的 `--register` 选项上）⇒ 新增代码必须落在
#     **最后一行引用之后**（XF 纪律：行号是移动靶）。
_ALLOW_MISSING_PREMISE = False

# ⚠ 前提缺失的原因清单（**只在显式豁免模式下才非空**）⇒ 豁免时留痕用。
_PREMISE_REASONS: list[str] = []


def _premise_tail() -> str:
    """前提守卫的结论尾巴。

    ⚠ **默认 ⇒ 「判红」**（与既有输出**逐字一致** ⇒ 默认判据未放松）；
      显式豁免 ⇒ 「已按 --allow-missing-premise 显式豁免（不判红）」。
    """
    if _ALLOW_MISSING_PREMISE:
        return "已按 --allow-missing-premise 显式豁免（不判红）"
    return "判红"


def _premise_guard(reason: str) -> None:
    """前提守卫的**统一出口**（`GATE-PREMISE-SANDBOX-FLAG`）。

    ⚠ 默认 ⇒ **判红**（`SystemExit(2)`，与既有语义逐字一致）；
      显式豁免 ⇒ **只记下原因并放行**（门禁继续跑完，给出真实结论）。
    ⚠ 豁免**必须显式**：只有命令行带 `--allow-missing-premise` 才放行
      ⇒ 不存在「看起来像沙箱就放过」的隐式兜底。
    """
    if _ALLOW_MISSING_PREMISE:
        _PREMISE_REASONS.append(reason)
        return
    raise SystemExit(2)


def _collect_src_checked(src_dir: pathlib.Path, root: pathlib.Path) -> tuple:
    """实现层前提守卫：`src/` 不存在或无非桩实现 ⇒ 门禁失能 ⇒ 判红。

    ⚠ **为什么放在文件末尾**：本文件的行号被 `docs/DEFECTS/evidence/**` 引用
      （最晚一处是 `deadopts.py:1995`，在 `main()` 内）
      ⇒ 新增代码必须落在**最后一行引用之后**，否则引用面漂移
      （XF 纪律：行号是移动靶，见 `tools/deadopts.py:437`）。

    ⚠ **为什么需要它**：本门禁判的是「公共结构体字段**写了从不读**」，而
      「读」的一侧**全部来自 `src/`** ⇒ `src/` 不存在 ⇒ 没有任何字段会被判成
      「写了从不读」⇒ 门禁**判绿**，而它其实**什么都没检查**
      （实测：搬走 `src/` ⇒ 违规 0 / 已登记 **0**（23 条登记项静默消失）/
      提示 1076 ⇒ rc=0）⇒ 这正是「前提缺失 ⇒ 假绿」的形态，故必须显式判红。

    ⚠ **与既有守卫同款**：公共头侧已有 `include/XF` 不存在 / 头基数 0 /
      结构体基数 0 三道守卫（`analyze()` 开头）⇒ 本守卫补上**实现侧**的对称项。

    ⚠ **显式豁免**（`GATE-PREMISE-SANDBOX-FLAG`）：带
      `--allow-missing-premise` 时，本守卫**只打印不退出**（留痕）⇒ 门禁
      继续跑完并给出真实结论；默认（不带开关）行为**逐字不变**。
    """
    if not src_dir.is_dir():
        print(f"deadopts: 实现层目录不存在：{src_dir} —— 门禁假绿，"
              + _premise_tail(), file=sys.stderr)
        _premise_guard("实现层目录不存在")
    funcs, idents, real_files = collect_src(src_dir, root)
    if real_files == 0:
        print("deadopts: src/ 非桩实现文件基数为 0 —— 门禁假绿，"
              + _premise_tail(), file=sys.stderr)
        _premise_guard("非桩实现文件基数为 0")
    if _PREMISE_REASONS:
        # ⚠ 走到这里**只可能**是显式豁免模式（默认路径必已 SystemExit(2)）
        #   ⇒ 默认路径的输出**逐字不变**；豁免时留痕一行「前提缺失 N 处」。
        print(f"deadopts: 前提缺失 {len(_PREMISE_REASONS)} 处（"
              + "；".join(_PREMISE_REASONS)
              + "）—— 门禁未覆盖完整判据面 ⇒ " + _premise_tail())
        _PREMISE_REASONS.clear()
    return funcs, idents, real_files


if __name__ == "__main__":
    sys.exit(main())
