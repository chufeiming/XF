#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/abi.py
#  模块:   tools / gate（G5 ABI 冻结）
#  职责:   公共头**签名 / 枚举 / 结构体字段**快照的生成与漂移比对
#          （`txt/XF/22_接口先行与头文件冻结计划.md`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **接口先行（API-First）的强制点就在这里**：公共头先冻结、后实现，
#      冻结证据是 `docs/ABI/XF_<version>-abi.txt` 快照。任何签名或枚举的
#      漂移都会让 G5 判红，逼变更者走"提升 minor + 重新评审"的显式流程。
#
#      **为什么快照是"派生"而不是手写的**：XK 的 G5 基线路径由 `XK_VERSION_*`
#      宏推导而非手写——手写基线路径曾导致改了版本号而基线仍指向旧文件，
#      于是比对永远通过。本工具的快照路径同样由头文件中的版本宏解析得到。
#
#      **快照按族采集，各族的注释待遇不同**（`FN` 原型 / `EN` 枚举成员 /
#      `FL` 结构体字段）—— 注释**不是**一律不入快照：
#        · `EN`（枚举成员）：**整条成员文本入快照**（`ENUM_RE` 只剥 `/* */`
#          块注释）⇒ 成员**行内**的 `//` / `///<` 尾随注释**进 ABI**
#          ⇒ **改枚举成员的尾随注释 = ABI 变更 = 门禁判红**（不得静默改）；
#        · `FL`（结构体字段）：记 **名字 + 类型 + 数组维数（符号 + 解析值）+
#          尾随行注释** ⇒ **改字段类型 / 维数（文本或**宏的值**）/ 尾随注释
#          = ABI 变更 = 门禁判红**；
#        · `FN`（函数原型）：记**整条原型文本**（返回类型 → 终止 `;`）
#          ⇒ **改签名 = ABI 变更 = 门禁判红**；原型**分号之后**的尾随注释
#          不在原型内 ⇒ 改它不判红。
#      **「改文档零成本」只对文档块成立**（头注 / `/** */` 块 / `///` 块）：
#      文档块不命中任何一条采集判据 ⇒ 不进快照 ⇒ 改它不判红、不必重基线。
#      ⚠ 注释计入漂移会让门禁变成"每次改文档都要跑版本流程"—— 那个担心
#      只对**成员行内注释**成立，而它**本来就该**计入（它就是契约文本）。
#      失效的门禁比没有门禁更危险。
#
#      **【rev2】`FL` 采集口径：名字 + 类型 + 数组维数 + 尾随注释**：
#          **为什么改**：rev1 的 `FL` 行**只记字段名** ⇒ 改**字段类型**、改
#          **数组维数**、改**字段尾随注释**这三类**门禁看不见**（取证实测
#          FL-01 / FL-08 / FL-03 判绿；且 `sizeof` 120→128 是**真布局漂移**）
#          ⇒ rev2 把这三类**纳入冻结** ⇒ **净增 3 类检出、0 项放松**
#          （改名字 / 改顺序 / 增删字段仍判红）。
#          **记什么**：`FL <名字> <类型>[<维数>] ///< <尾随注释>`
#            · **类型**：`FIELD_RE` 白名单原样记（`int32_t` / `double` /
#              `const char*` / `XfRegKind` …）⇒ 类型变 ⇒ 判红；
#            · **数组维数**：**逐维**记（`[64]` / `[3][4]`）⇒ 维数变 ⇒ 判红；
#            · **尾随注释**：记**行注释**（`//` / `///<`）全文（空白归一）
#              ⇒ 注释变 ⇒ 判红（与 `EN` 族对齐）。
#          **不记什么（刻意不记）**：**所属结构体（owner）**、**字节偏移**、
#          **绝对宽度**（`sizeof`）⇒ 不引 owner（方案 B 体积 +28%）、不做
#          结构体级布局指纹（那要把本门禁变成**需编译**的门禁 ⇒ 平台口径
#          锁定 + 32/64 位假红风险）。
#          ⚠ **不记 owner 的残留后果（已知未修的诊断缺陷）**：全仓 **48.3%**
#            的字段名被别的结构体共用（**2026-10-22** 实测 **610 / 1262** ·
#            **141** 个名字被 ≥2 个结构体共用 ⇒ 对应的 **652 / 1262 = 51.7%**
#            是名字唯一、可直接定位的）⇒ 改动这些字段时**判红**但**归属不可
#            定位**。rev2 用**按序对齐**（而非集合差）报出「类型 / 维数 /
#            注释 / 改名 / 增删 / 顺序」，保证**诊断不为空**（不再是「打印
#            0 行」）；但**跨结构体的归属**仍然不可知（owner 化**不在**本项）。
#            ⇒ ⇒ **rev5 已用「owner 索引」补上结构体级定位**（见【rev5】段：
#            归属按**位置**定 ⇒ 头内同名也能指名到结构体）⇒ 本段的「归属不可
#            知」降格为**名字级**结论（仅凭字段名定位不到）。
#          ⚠ **`FIELD_RE` 的类型白名单一字未动** ⇒ 失明的**非 const 指针字段**
#            （`void*` 类 · `FIELD_RE` 的候选表里**没有 `void`**）**仍然失明**
#            ⇒ 与 `tools/abi_ptr.py` 的**互补**关系不变
#            ⇒ `tests/Unit/Gate/TestAbiPtr.py` 的互补性断言仍然成立。
#            ⚠ **本头注不复述「失明条数」**：该计数随公共头演化而变（实测出现
#            **22** 与 **23** 两个口径并存 · 计数基准未公开）⇒ ⇒ **以
#            `tools/abi_ptr.py` 的登记为准** ⇒ 免得本头注再次过期。
#
#      **【rev3】`FL` 维数口径：从「只记符号」升级为「记符号 + 解析出的整数值」**：
#          **为什么改**：rev2 把**数组维数**纳入冻结，但记的是**边界表达式文本**
#          ⇒ 字段写 `char text[XF_DIAG_TEXT_MAX]` 时，快照里记的是**符号**
#          `XF_DIAG_TEXT_MAX` ⇒ **改宏的值（96→128）门禁看不见**，而布局
#          **真变了**（`sizeof` 变）⇒ rev3 让维数记成 `XF_DIAG_TEXT_MAX=96`
#          ⇒ **改宏的值即判红**。
#          **记什么**：`FL <名字> <类型>[<宏名>=<值>] ///< <尾随注释>`
#            · **纯文本、零编译**：只解析 `#define <名字> <整数>` 这类**整数字
#              面量**定义 ⇒ **不做 sizeof、不做表达式求值、不引编译器**；
#            · **枚举成员**：只认**带显式赋值**的成员（`XF_QG_COUNT = 5`）⇒
#              ⚠ **绝不依赖「枚举的最后一项」**（增删成员会改变末项 ⇒ 假红）。
#          **解析边界（逐条 ⇒ 见 `docs/DEFECTS/evidence/abi_fl_dim_value.md`）**：
#            · **只认无条件定义**：位于 `#if` / `#ifdef` / `#ifndef` 条件块内的
#              定义**不解析**（配置相关假红防护）；⚠ **include guard 透明**
#              （XF 公共头一律用 `#ifndef XF_X_H` 包住全文 ⇒ 若不透明则
#              **全仓一条宏都解析不到** ⇒ rev3 退化成空转）⇒ 判据 = **文件
#              首个**条件指令是 `#ifndef G` 且**紧邻下一条**指令是 `#define G`）；
#            · **只认公共头**（`include/XF/**`）里的定义 ⇒ 私有头的宏不解析；
#            · **歧义 ⇒ 不解析**（不许挑一个 ⇒ 保证确定性）：同名宏出现在
#              **多个公共头**、名字**既是宏又是枚举成员**、名字在**条件块**里
#              另有定义 ⇒ 记 token。
#          **退化安全（0 项放松）**：解析不到 ⇒ **照旧只记 token**（现状行为）
#          ⇒ **绝不**因为解析失败而放松任何判红。
#          **诊断复用**：维数文本 `XF_DIAG_TEXT_MAX` → `XF_DIAG_TEXT_MAX=96`
#          本身就是**维数变化** ⇒ **复用既有「[字段·维数变化]」诊断**
#          ⇒ **不新增诊断类别**（少改代码、少加面）。
#          ⚠ **口径变更 ⇒ 基线须重基线**（`docs/ABI/XF_0.2.0-abi.txt`）
#          ⇒ 历史可比性口径变更（rev2 那次同理）。
#
#      **【rev4】字段级诊断加「**归属不可知**」标记（**只加诊断、不加判红**）**：
#          **为什么改**：`FL` 行**不记 owner（所属结构体）** ⇒ 全仓过半的字段名
#          **被多个结构体共用**（**2026-10-22** 实测 **610 / 1262** 条 `FL` 条目
#          的名字被 ≥2 处占用 · 共 **141** 个名字被共用）⇒ ⇒ 改动这些字段时门禁
#          **判红**，但诊断里**看不出改的是哪一个结构体** ⇒ ⇒ 读诊断的人只能
#          **猜**归属。rev4 在诊断里**显式标出**「该名字被 N 处结构体共用
#          ⇒ 归属不可知」⇒ ⇒ **把「不知道」写成「不知道」**，而不是留白。
#          **怎么做到零快照改动**：**`FL` 条目一字未动** ⇒ ⇒ **不引 owner**
#          （裁定 179 裁定 ⑤：owner 化 +28 % 体积 ⇒ 暂不实施）⇒ ⇒ 占用数
#          **从快照文本现算**（名字在 `FL` 条目里的出现次数）⇒ ⇒ **基线逐字节
#          不变、不需重基线**（`--check` 仍 rc=0）。
#          **判据零放松**：本项**只往诊断输出里加行** ⇒ 退出码判定
#          （`0` 一致 / `1` 漂移）与快照采集口径**一字未动** ⇒ 变严 0 项、
#          放松 0 项 ⇒ ⇒ **不进经验 6**（那是全仓**唯一**的放宽索引）。
#          **只加诊断 ⇒ 绝不误伤**：名字**唯一**的字段**不得**出现该标记
#          （`--selftest` 用**正控 + 阴性对照**两条断言锁死）。
#          ⚠ **口径不变**：rev4 只动**诊断层** ⇒ 快照采集口径**仍是 rev3**
#          ⇒ ⇒ `docs/ABI/XF_0.2.0-abi.txt` **不需重基线**。
#
#      **【rev5】结构体级归属（owner 定位）——`FL` 快照**一字未动**：
#          **为什么改**：rev4 把「归属不可知」**显式写出来**（不留白），但它
#          只能写出「该名字被 N 处结构体共用」⇒ **仍然不知道改的是哪一个**。
#          rev5 引入 **owner 索引**：**从公共头反查**每个 `FL` 条目属于哪个
#          结构体 ⇒ ⇒ 判红时能**指名到结构体级**（`XfRegEntry::_pad0`）。
#          **为什么能做到「快照逐字节不变」**：`FL` 行**仍然不记 owner**
#          （裁定 179 裁定 ⑤：owner 化 +28 % 体积 ⇒ 暂不实施）⇒ owner 索引
#          是**旁路的只读索引**（由公共头现算）⇒ ⇒ **快照采集口径一字未动**
#          ⇒ ⇒ 基线**不需重基线**（`--check` 仍 rc=0）。
#          **归属怎么定位（**不是**猜）**：公共头的结构体字段序列与该头的
#          `FL` 条目序列**逐条相等**（实测 69/69 头**精确对齐**）⇒ ⇒ 归属是
#          **按位置**的唯一映射 ⇒ **头内同名也不影响**（`_pad0` 在同一头里
#          被两个结构体持有，仍能指名到 `XfRegEntry`）。
#          **基线侧（已删除/已改名的旧字段）怎么定位**：用「逐条相等」的配对
#          锚定邻居 ⇒ 邻居同属一个结构体 ⇒ 该字段即属该结构体；邻居分属两个
#          结构体 ⇒ **归属不可知**（**不猜**，如实写「归属未能判定」）。
#          **判据零放松**：只往诊断输出里**加块** ⇒ 退出码判定与快照采集口径
#          **一字未动** ⇒ 变严 0 项、放松 0 项 ⇒ ⇒ **不进经验 6**。
#          ⚠ **只解「定位」，不解「布局」**：仍**不记** `sizeof`/偏移 ⇒ 与
#          `docs/DEFECTS/evidence/abi_layout_fingerprint.md` 的登记不冲突。
#          ⚠ **rev4 的「归属不可知」块保留**：它说的是**名字级**不可知
#          （仅凭字段名定位不到）——该事实**依然成立**（`FL` 行不记 owner）
#          ⇒ rev5 只在其后**追加**结构体级结论 ⇒ **信息只增不减**。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/contextlib/difflib/io/pathlib/re/
#          shutil/sys/tempfile）
#  导出:   main()（CLI：--root / --check / --accept / --selftest /
#          --fl-owner-diag）
#  不变量: ① 零第三方依赖
#          ② 幂等：同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径）
#          ③ 退出码语义不变：`0` = 一致（或未执行）/ `1` = 有漂移
#          ④ **判据只许变严**（rev4/rev5）：只往诊断输出里**加行/加块** ⇒
#            退出码判定与快照采集口径**一字未动**（变严 0 项、放松 0 项）
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-21  rev2  `FL` 采集口径扩到「名字 + 类型 + 数组维数 + 尾随
#                      注释」（净增 3 类检出、0 项放松）；新增**按序对齐**的
#                      字段级诊断（判红时不再「打印 0 行」）；新增
#                      `--selftest`（正控 11 条 / 负控 2 条 + 迁移自检）。
#      2026-10-22  rev3  `FL` 维数从「只记符号」升级为「记**符号 + 其解析出的
#                      整数值**」（`FL <名字> <类型>[<宏名>=<值>] ///< <尾随注释>`）
#                      ⇒ 改公共头整型宏的**值**（96→128）现在判红（**复用**既有
#                      「维数变化」诊断，不新增诊断类别）；**纯文本、零编译**
#                      （不引编译器、不做 sizeof、不做表达式求值）；解析不到
#                      ⇒ **退化记 token**（0 项放松）。`--selftest` 扩到
#                      **正控 13 / 负控 7**（新增 2 正控 + 5 负控）。
#      2026-10-22  rev4  字段级诊断加「**归属不可知**」标记（**只加诊断、不加
#                      判红**）：`FL` 行不记 owner ⇒ 名字被多个结构体共用时
#                      判红但看不出改的是哪一个结构体 ⇒ 诊断里**显式标出**
#                      「该名字被 N 处结构体共用 ⇒ 归属不可知」⇒ 占用数**从快照
#                      文本现算**（**不引 owner** ⇒ 快照与基线**逐字节不变**、
#                      **不需重基线**）⇒ 退出码判定一字未动（**变严 0 项、
#                      放松 0 项** ⇒ **不进经验 6**）⇒ 名字**唯一**的字段
#                      **绝不误伤**（阴性对照锁死）。`--selftest` 扩到
#                      **正控 14 / 负控 8**（新增 1 正控 + 1 负控）。
#      2026-10-23  rev5  **结构体级归属（owner 索引）**：新增**只读** owner
#                      索引（由公共头现算：`struct_split()` + `FIELD_RE`
#                      **同一套字段判据** ⇒ 头内**精确对齐**）⇒ 判红时能
#                      **指名到结构体级**（`XfRegEntry::_pad0`）⇒ 修掉
#                      rev4 留下的「归属不可知」缺口；**`FL` 快照一字未动**
#                      （owner **不写进快照** ⇒ 基线**不需重基线**、`--check`
#                      仍 rc=0）；新增**只读盘点** `--fl-owner-diag`（列出
#                      全部歧义字段名 · 持有结构体 · 覆盖行数 · 严重度）。
#                      `--selftest` 扩到**正控 19 / 负控 11**（新增 5 正控
#                      + 3 负控；**既有断言一条未删**）。
#===============================================================================
from __future__ import annotations

import argparse
import contextlib
import difflib
import io
import pathlib
import re
import shutil
import sys
import tempfile

TOOL_VERSION = "rev5"

VER_RE = re.compile(r"#define\s+XF_VERSION_(MAJOR|MINOR|PATCH)\s+(\d+)")
SIG_RE = re.compile(r"^[A-Za-z_][\w \t\*]*\bXf[A-Za-z0-9_]+\s*\([^;{]*\)\s*;", re.M)
ENUM_RE = re.compile(r"typedef\s+enum\s+(\w+)\s*(?::\s*\w+)?\s*\{(.*?)\}\s*\1\s*;", re.S)
# ⚠ **rev2 只把 rev1 的捕获组改成具名组**（`FIELD_RE` 的**匹配集合与 rev1
#   逐条相同**）⇒ 类型白名单**一字未动** ⇒ 失明集合不变 ⇒ 可比性成立。
FIELD_RE = re.compile(
    r"^\s{4}(?P<type>int32_t|int64_t|uint32_t|uint64_t|double|float|char|"
    r"size_t|Xf\w+|const \w+\*?)\s+(?P<ptr>\**)(?P<name>\w+)\s*(?P<tail>\[|;)",
    re.M)

# ── rev5：owner（所属结构体）索引用的结构体头识别 ────────────────────────
# ⚠ **只认 `typedef struct <Tag> {`**（XF 公共头的**唯一**形态）：匿名
#   `struct {` 与 `struct <Tag> {`（无 typedef）**不解析** ⇒ 退化安全
#   （宁可少认，不可认错）。
STRUCT_HEAD_RE = re.compile(r"typedef\s+struct\s+(?P<tag>\w+)\s*\{")
STRUCT_TAIL_RE = re.compile(r"\s*(?:(?P<alias>\w+)\s*)?;")

# ── rev3：维数**解析值**的纯文本解析（零编译、零表达式求值）────────────
# ⚠ **只认「整数字面量」**：不做 sizeof、不做表达式求值、不引编译器依赖。
DEFINE_RE = re.compile(r"^\s*#\s*define\s+(?P<name>[A-Za-z_]\w*)(?P<fn>\()?")
COND_IF_RE = re.compile(
    r"^\s*#\s*(?P<kind>ifdef|ifndef|if)\b(?P<arg>.*)$")
COND_ENDIF_RE = re.compile(r"^\s*#\s*endif\b")
COND_ELSE_RE = re.compile(r"^\s*#\s*(?P<kind>else|elif)\b")
INT_LIT_RE = re.compile(
    r"^[+-]?(?:0[xX][0-9a-fA-F]+|0[0-7]*|[1-9][0-9]*)[uUlL]*$")
IDENT_RE = re.compile(r"^[A-Za-z_]\w*$")
LINE_COMMENT_RE = re.compile(r"//[^\n]*")
BLOCK_COMMENT_RE = re.compile(r"/\*.*?\*/", re.S)

# ── 快照文本的解析（读回基线，用于字段级诊断）────────────────────────────
FL_LINE_RE = re.compile(r"^FL\s+(\S+)\s*(.*)$")


# =============================================================================
# 采集：字段事实（类型 / 维数 / 尾随注释）
# =============================================================================
def _norm_ws(text: str) -> str:
    """空白归一（连续空白折成单空格 + 去首尾）⇒ 排版改动不算契约漂移。"""
    return " ".join(text.split())


def _entries(snapshot_text: str) -> list:
    """快照文本里的 **ABI 条目**（`FL` / `FN` / `EN` 三族）。

    ⚠ **为什么要单列这个函数**（裁定 179 · 连带订正 ⑤）：
      快照文件里**一行不一定是一条条目** ⇒ 除条目行外还有
      **分组头**（`# include/XF/…`）与 **`EN` 族跨行续行** ⇒ ⇒
      **物理行数 ≠ 条目数**（现 HEAD：2641 **行** / 2179 **条条目**）
      ⇒ ⇒ 打印时**必须分清两个数**，否则读者会把 ABI 规模**高估 21.2 %**
      ⇒ ⇒ 本函数只数**真正的条目**（以 `FL ` / `FN ` / `EN ` 开头的行）。
    """
    return [l for l in snapshot_text.splitlines()
            if l.startswith(("FL ", "FN ", "EN "))]


def field_facts(text: str, m: re.Match) -> tuple:
    """一个 `FL` 匹配 → (类型, 维数列表, 尾随注释)。

    ⚠ **维数**：`FIELD_RE` 在 `[` 处收尾（`tail` 组吃掉**第一个**方括号）
      ⇒ 这里从 `m.end()` 起读**方括号对**（逐维；`[3][4]` ⇒ 两个维数）。
    ⚠ **尾随注释**：只取**行注释**（`//` / `///<`）⇒ 与 `EN` 族同款
      （`/* */` 块注释**不记**）⇒ 改块注释（散文噪音）仍判绿。
    """
    typ = _norm_ws(m.group("type")) + m.group("ptr")
    dims: list = []
    pos = m.end()
    if m.group("tail") == "[":
        while True:
            close = text.find("]", pos)
            if close < 0:
                break
            dims.append(_norm_ws(text[pos:close]))
            pos = close + 1
            if pos < len(text) and text[pos] == "[":
                pos += 1
                continue
            break
    eol = text.find("\n", pos)
    line = text[pos:eol] if eol >= 0 else text[pos:]
    note = ""
    if "//" in line:
        note = _norm_ws(line[line.index("//"):])
    return typ, dims, note


def fl_line(name: str, typ: str, dims: list, note: str) -> str:
    """`FL` 条目文本：`FL <名字> <类型>[<维数>] ///< <尾随注释>`。

    ⚠ **名字放在最前** ⇒ 与 rev1 的 `FL <名字>` **逐条可迁移**（同名同序
      ⇒ 一一对应，不删不合并）。
    """
    d = "".join(f"[{x}]" for x in dims)
    line = f"FL {name} {typ}{d}"
    if note:
        line += " " + note
    return line


def parse_fl_line(line: str) -> tuple:
    """`FL` 条目文本 → (名字, 类型, 维数文本, 尾随注释)。

    ⚠ **兼容 rev1 旧格式**（`FL <名字>`）：类型/维数/注释解析为空串 ⇒
      旧基线与新快照比对时**逐条**报出差异（迁移期**看得见**，不静默）。
    """
    m = FL_LINE_RE.match(line)
    if not m:
        return ("", "", "", "")
    name, rest = m.group(1), m.group(2)
    note = ""
    if "//" in rest:
        i = rest.index("//")
        note = rest[i:].strip()
        rest = rest[:i].rstrip()
    dims = ""
    if "[" in rest:
        i = rest.index("[")
        dims = rest[i:].strip()
        rest = rest[:i].rstrip()
    return (name, rest.strip(), dims, note)


# =============================================================================
# 快照
# =============================================================================
def public_headers(root: pathlib.Path) -> list[pathlib.Path]:
    base = root / "include" / "XF"
    return sorted(base.rglob("*.h")) if base.is_dir() else []


def version_of(texts: dict[pathlib.Path, str]) -> str:
    for text in texts.values():
        g = {m.group(1): m.group(2) for m in VER_RE.finditer(text)}
        if {"MAJOR", "MINOR", "PATCH"} <= g.keys():
            return f"{g['MAJOR']}.{g['MINOR']}.{g['PATCH']}"
    return "0.0.0"


# =============================================================================
# 采集：维数的**解析值**（rev3）——纯文本、零编译、零表达式求值
# =============================================================================
def _int_value(text: str):
    """整数字面量 → int；**不是**整数字面量 ⇒ `None`（⇒ 退化安全）。"""
    t = text.strip()
    if not INT_LIT_RE.match(t):
        return None
    try:
        return int(t.rstrip("uUlL"), 0)
    except ValueError:
        return None


def _next_is_define_of(lines: list, idx: int, name: str) -> bool:
    """`#ifndef <name>` 的**紧邻下一条**指令是不是 `#define <name>`（对象式）。

    ⚠ 这是 **include guard 识别**的唯一判据（见 `_conditional_map`）。
    """
    if not name:
        return False
    for j in range(idx + 1, min(idx + 4, len(lines))):
        s = lines[j].strip()
        if not s or s.startswith("//") or s.startswith("/*") or s.startswith("*"):
            continue
        m = DEFINE_RE.match(s)
        return bool(m and not m.group("fn") and m.group("name") == name
                    and not s[m.end():].strip())
    return False


def _conditional_map(lines: list) -> list:
    """逐行给出「该行是否位于**条件块**内」（**include guard 透明**）。

    ⚠ **为什么 include guard 必须透明**：XF 的公共头**一律**用
      `#ifndef XF_X_H` / `#define XF_X_H` / … / `#endif` 把全文包住 ⇒
      若把 guard 也当条件块 ⇒ **全仓一条宏都解析不到** ⇒ rev3 退化成空转。
    ⚠ **判据（唯一）**：**文件首个**条件指令是 `#ifndef <G>` 且**紧邻下一条**
      指令是 `#define <G>`（同名、对象式、后面无其它记号）⇒ 判为 include guard
      ⇒ 该块**透明**（不计入条件深度）。
    ⚠ **其余条件块一律计入**（`#if` / `#ifdef` / `#ifndef`，含 `#else` /
      `#elif` 分支）⇒ **配置相关假红防护**（规则 7）。
    """
    out: list = []
    stack: list = []          # 每项 = 该条件块是否 include guard
    seen_cond = False
    for idx, line in enumerate(lines):
        m = COND_IF_RE.match(line)
        if m:
            guard = (not seen_cond and m.group("kind") == "ifndef"
                     and _next_is_define_of(lines, idx,
                                            m.group("arg").strip()))
            seen_cond = True
            stack.append(guard)
            out.append(True)
            continue
        if COND_ENDIF_RE.match(line):
            out.append(True)
            if stack:
                stack.pop()
            continue
        if COND_ELSE_RE.match(line):
            out.append(True)
            continue
        out.append(any(not g for g in stack))
    return out


def _scan_defines(lines: list, cond: list) -> tuple:
    """头里的 `#define` ⇒ (无条件定义 [(名字, 值)], 条件块内出现过的名字 set)。

    ⚠ **只取无条件定义**（规则 7）⇒ 条件块内的定义**进「遮蔽集」**：
      同名宏在别的公共头**条件块**里另有定义 ⇒ 歧义（配置相关）⇒ 不解析。
    ⚠ **只取对象式宏 + 整数字面量**（规则 1）⇒ 函数式宏、跨行宏、表达式值、
      括号值一律**不解析** ⇒ 记 token（退化安全）。
    """
    uncond: list = []
    shadowed: set = set()
    for idx, line in enumerate(lines):
        m = DEFINE_RE.match(line)
        if not m or m.group("fn"):
            continue
        name = m.group("name")
        if cond[idx]:
            shadowed.add(name)
            continue
        rest = line[m.end():]
        if rest.rstrip().endswith("\\"):
            continue                      # 跨行（续行）宏 ⇒ 不解析
        val = BLOCK_COMMENT_RE.sub("", rest)
        val = LINE_COMMENT_RE.sub("", val).strip()
        v = _int_value(val)
        if v is None:
            continue                      # 非整数字面量 ⇒ 不解析
        uncond.append((name, v))
    return uncond, shadowed


def _enum_values_at(text: str, cond: list) -> list:
    """头里枚举的**带显式整型赋值**的成员 ⇒ [(成员名, 值)]。

    ⚠ **只认显式赋值**（规则 4）：枚举的「最后一项」是**隐式递增**的 ⇒
      增删成员会改变它的值 ⇒ 用它做维数解析会产出**与语义无关的假红**
      ⇒ **禁止**依赖「枚举的最后一项」。
    ⚠ 枚举体内的**行注释必须先剥**（`///<` 尾注里含全角逗号会把成员名切脏）。
    """
    out: list = []
    for m in ENUM_RE.finditer(text):
        start = text.count("\n", 0, m.start())
        if start < len(cond) and cond[start]:
            continue                      # 条件块内的枚举 ⇒ 不解析
        body = BLOCK_COMMENT_RE.sub("", m.group(2))
        body = LINE_COMMENT_RE.sub("", body)
        for item in body.split(","):
            item = item.strip()
            if not item or "=" not in item:
                continue
            name, _, val = item.partition("=")
            name = name.strip()
            v = _int_value(val)
            if not name or v is None:
                continue
            out.append((name, v))
    return out


def value_tables(root: pathlib.Path) -> tuple:
    """公共头的**可解析整数值表** ⇒ (宏表, 枚举成员表)。

    ⚠ **只认公共头**（规则 5）⇒ 私有头（`src/**` 等）里的宏**不解析**。
    ⚠ **歧义 ⇒ 不解析**（规则 6，不许挑一个 ⇒ 保证确定性）：
      · 同一宏名在**多个公共头**出现 ⇒ 记 token；
      · 同一名字**既是宏又是枚举成员** ⇒ 记 token；
      · 同一名字在**条件块**里另有定义（遮蔽）⇒ 记 token。
    ⚠ **行号口径**：`lines` 用 `text.split("\\n")` 切（**不是** `splitlines()`）
      ⇒ 与 `_enum_values_at` 里的 `text.count("\\n", 0, …)` **同一分隔符**
      ⇒ 两处的行号**恒等**（`splitlines()` 还会额外切 `\\v`/`\\f`/`\\u2028` 等
      ⇒ 一旦公共头里出现这类字符，两套行号就会错位）。
    """
    macros: dict = {}
    enums: dict = {}
    shadowed: set = set()
    for h in public_headers(root):
        try:
            text = h.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        lines = text.split("\n")
        cond = _conditional_map(lines)
        uncond, shadow = _scan_defines(lines, cond)
        shadowed |= shadow
        for name, v in uncond:
            macros.setdefault(name, []).append(v)
        for name, v in _enum_values_at(text, cond):
            enums.setdefault(name, []).append(v)
    mac = {n: v[0] for n, v in macros.items()
           if len(v) == 1 and n not in shadowed}
    enu = {n: v[0] for n, v in enums.items()
           if len(v) == 1 and n not in shadowed}
    return mac, enu


def resolve_dim(token: str, macros: dict, enums: dict) -> str:
    """维数 token → 快照里的维数表示（rev3）。

    ⚠ **记「符号 + 其解析出的整数值」**：`XF_DIAG_TEXT_MAX` ⇒
      `XF_DIAG_TEXT_MAX=96` ⇒ **改宏的值（96→128）门禁看得见**。
    ⚠ **退化安全**（规则 2）：解析不到 ⇒ **照旧只记 token**（现状行为）
      ⇒ **绝不**因为解析失败而放松任何判红。
    ⚠ 数字维数（`64`）与表达式维数（`256 * 8`）⇒ **原样**，不追加 `=值`。
    """
    t = token.strip()
    if not IDENT_RE.match(t):
        return token                     # 数字 / 表达式 ⇒ 原样
    in_mac = t in macros
    in_enum = t in enums
    if in_mac and in_enum:
        return token                     # 宏与枚举成员同名 ⇒ 歧义 ⇒ 只记 token
    if in_mac:
        return f"{t}={macros[t]}"
    if in_enum:
        return f"{t}={enums[t]}"
    return token                         # 解析不到 ⇒ 只记 token（退化安全）


def snapshot(root: pathlib.Path) -> str:
    macros, enums = value_tables(root)
    out: list[str] = []
    for h in public_headers(root):
        try:
            text = h.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        rel = h.relative_to(root).as_posix()
        out.append(f"# {rel}")
        for m in SIG_RE.finditer(text):
            out.append("FN " + " ".join(m.group(0).split()))
        for m in ENUM_RE.finditer(text):
            body = re.sub(r"/\*.*?\*/", "", m.group(2), flags=re.S)
            for item in body.split(","):
                item = item.strip()
                if item:
                    out.append(f"EN {m.group(1)}.{item}")
        for m in FIELD_RE.finditer(text):
            typ, dims, note = field_facts(text, m)
            dims = [resolve_dim(d, macros, enums) for d in dims]
            out.append(fl_line(m.group("name"), typ, dims, note))
    return "\n".join(out) + "\n"


# =============================================================================
# 比对诊断：字段级（**按序对齐**，不是集合差）
# =============================================================================
def fl_entries(text: str) -> list:
    """(所属头文件, 条目文本) 逐条（按快照顺序）。"""
    out: list = []
    header = ""
    for line in text.splitlines():
        if line.startswith("# "):
            header = line[2:].strip()
        elif line.startswith("FL "):
            out.append((header, line))
    return out


# =============================================================================
# rev4：**归属不可知**标记（字段名被多个结构体共用 ⇒ 归属不可知）
# =============================================================================
def name_occupancy(text: str) -> dict:
    """快照文本 → {字段名: 该名字占用的 `FL` 条目数}。

    ⚠ **口径**：`FL` 行**不记 owner（所属结构体）** ⇒ 这里数的是**名字**在整
      个快照里的**出现次数** ⇒ ≥2 ⇒ 该名字被**多个结构体共用** ⇒ 诊断里
      **归属不可知**（裁定 179 裁定 ⑤：owner 化 +28 % 体积 ⇒ 暂不实施）。
    ⚠ **纯读**：**不改采集器** ⇒ 快照内容与基线**逐字节不变**。
    ⚠ **同一个结构体内不可能有两个同名字段**（C/C++ 禁止）⇒ 「占用数」就是
      「共用它的结构体数」（同一结构体在两个头里重复定义除外）。
    """
    counts: dict = {}
    for _header, line in fl_entries(text):
        name = parse_fl_line(line)[0]
        if name:
            counts[name] = counts.get(name, 0) + 1
    return counts


def _touch(touched: dict, name: str, header: str) -> None:
    """登记「本次变更涉及的字段名」及其所在头文件（供提示块用）。"""
    if not name:
        return
    touched.setdefault(name, set()).add(header)


def owner_notes(touched: dict, counts_old: dict, counts_new: dict) -> list:
    """**归属不可知**提示块（**只加诊断、不加判红**）。

    ⚠ **只在「本次变更涉及的名字」且该名字被 ≥2 处占用时产出** ⇒ 名字
      **唯一**的字段**绝不误伤**（阴性对照锁死）。
    ⚠ **占用数**取「基线 / 当前」的**较大者** ⇒ 改名 / 增删两种情形都不漏。
    ⚠ **不引 owner** ⇒ 「N 处」= 该名字在 `FL` 条目里的**出现次数**。
    ⚠ **确定性**：名字按**首次出现顺序**列出（`dict` 保序）⇒ 输出逐次相同。
    """
    bullets: list = []
    for name in touched:
        n = max(counts_old.get(name, 0), counts_new.get(name, 0))
        if n < 2:
            continue
        where = "、".join(sorted(touched[name]))
        bullets.append(f"    · 字段名 {name}：被 {n} 处结构体共用 ⇒ 名字级归属"
                       f"不可知（变更位于 {where}）")
    if not bullets:
        return []
    if len(bullets) > 40:
        bullets = bullets[:40] + [f"    …（其余 {len(bullets) - 40} 条略）"]
    return ["  [归属不可知] 本次变更涉及的以下字段名在快照中被多个"
            "结构体共用 ⇒ **名字级**归属不可知（`FL` 行不记 owner ⇒ 快照本身"
            "定位不到具体结构体；**结构体级结论（若能判定）见下方 [字段·归属] "
            "块**）："
            ] + bullets


def _attr_findings(header: str, old_line: str, new_line: str,
                   touched: dict) -> list:
    """同名字段的两条条目 → 属性级差异（类型 / 维数 / 尾随注释）。

    ⚠ `touched` 收集「本次变更涉及的名字」⇒ 供 rev4 的「归属不可知」提示用
      （**只登记名字，不改任何判红条件**）。
    """
    on, ot, od, onc = parse_fl_line(old_line)
    nn, nt, nd, nnc = parse_fl_line(new_line)
    out: list = []
    if ot != nt:
        out.append(f"  [字段·类型变化] {header}：{on}"
                   f"（{ot or '（未记）'} → {nt or '（未记）'}）")
        _touch(touched, on, header)
        _touch(touched, nn, header)
    if od != nd:
        out.append(f"  [字段·维数变化] {header}：{on}"
                   f"（{od or '（无）'} → {nd or '（无）'}）")
        _touch(touched, on, header)
        _touch(touched, nn, header)
    if onc != nnc:
        out.append(f"  [字段·尾随注释变化] {header}：{on}"
                   f"（{onc or '（无）'} → {nnc or '（无）'}）")
        _touch(touched, on, header)
        _touch(touched, nn, header)
    return out


def field_findings(old_text: str, new_text: str) -> list:
    """基线 vs 当前 → **字段级**诊断主条（顺序固定：按快照位置）。

    ⚠ **兼容入口**：只取**主条**（不含 rev4 的「归属不可知」提示块）
      ⇒ ⇒ 诊断主条的**内容与顺序一字未变**（rev4 只**另加**一块提示）。
    """
    return field_report(old_text, new_text)[0]


def field_report(old_text: str, new_text: str) -> tuple:
    """基线 vs 当前 → (字段级诊断主条, 「归属不可知」提示块)。

    ⚠ **为什么不用集合差**：rev1 的集合差在「字段名被别的结构体共用」时
      （全仓 **48.3%**）会把改动**顶替**掉 ⇒ 判红却**打印 0 行**。本函数改用
      **按序对齐**（`difflib`）⇒ 每一处改动都能定位到**头文件 + 字段 + 属性**
      ⇒ **诊断不为空**。
    ⚠ **改名配对是位置启发式**：`FL` 行**不带 owner** ⇒ 改名后的新名字若
      与别处同名，归属仍不可知（**不引 owner** ⇒ rev4 改为**显式标出**
      「归属不可知」，而不是留白）。
    ⚠ **第二返回值是 rev4 的纯诊断**（**只加诊断、不加判红**）：把「本次变更
      涉及的名字里，哪些被 ≥2 处占用」**显式标出来** ⇒ 退出码判定一字未动
      ⇒ 变严 0 项、放松 0 项。
    """
    old_entries = fl_entries(old_text)
    new_entries = fl_entries(new_text)
    old_lines = [l for _, l in old_entries]
    new_lines = [l for _, l in new_entries]
    old_names = [parse_fl_line(l)[0] for _, l in old_entries]
    new_names = [parse_fl_line(l)[0] for _, l in new_entries]
    touched: dict = {}
    findings: list = []
    # ── ① 纯重排（**名字多重集相同、次序不同**）⇒ 单独识别 ──────────────
    #   ⚠ 为什么不交给 `difflib`：它的 LCS 贪心会把「a b ⇒ b a」拆成
    #     「删 a / 增 a」⇒ 读起来像「凭空新增+消失」⇒ 误导。
    if old_names and new_names and sorted(old_names) == sorted(new_names) \
            and old_names != new_names:
        findings.append(f"  [字段·顺序变化] 字段次序变了："
                        f"{' → '.join(old_names[:12])}… ⇒ "
                        f"{' → '.join(new_names[:12])}…")
        # ⚠ **只登记「诊断里显示出来」的名字**（前 12 个）⇒ 提示块与诊断**对齐**
        #   ⇒ 且不会把整棵快照的名字全塞进提示块（噪声）。
        for (h, _l), nm in list(zip(old_entries, old_names))[:12]:
            _touch(touched, nm, h)
        for (h, _l), nm in list(zip(new_entries, new_names))[:12]:
            _touch(touched, nm, h)
        # ⚠ **纯重排时不再逐名配对**：条目文本集合相同 ⇒ 属性没变 ⇒ 配对只会
        #   把**不同结构体的同名字段**错配（`FL` 行无 owner ⇒ 全仓 **48.3%** 的
        #   名字被共用）⇒ 报出**伪**属性变化。⇒ 文本集合不同（重排之外还有
        #   属性改动）时，才交给下面的窗口逻辑逐条比对。
        if sorted(old_lines) != sorted(new_lines):
            findings.extend(_window_findings(old_entries, new_entries,
                                             old_lines, new_lines, touched))
        return findings, owner_notes(touched, name_occupancy(old_text),
                                     name_occupancy(new_text))
    # ── ② 其余情形：按序对齐（属性变化 / 改名 / 增删）──────────────────
    findings.extend(_window_findings(old_entries, new_entries,
                                     old_lines, new_lines, touched))
    return findings, owner_notes(touched, name_occupancy(old_text),
                                 name_occupancy(new_text))


def _window_findings(old_entries: list, new_entries: list,
                     old_lines: list, new_lines: list, touched: dict) -> list:
    """按序对齐（`difflib` 窗口）→ 字段级诊断（属性变化 / 改名 / 增删）。

    ⚠ `touched` 收集「本次变更涉及的名字」⇒ 供 rev4 的「归属不可知」提示用
      （**只登记名字，不改任何判红条件**）。
    """
    findings: list = []
    # ⚠ **同头同名的「补配对」通道**：`FL` 行**不带 owner** ⇒ 全局按名字配对
    #   会把**不同结构体的同名字段**错配 ⇒ 属性变化会报在**别的**字段上。
    #   ⇒ 用「(头文件, 名字)」当归属键（头文件是快照里**已知**的层级），
    #     且**只在该头文件内该名字唯一**时配对（多处同名 ⇒ 归属不可知 ⇒ 不猜）。
    old_by_key: dict = {}
    for h, l in old_entries:
        old_by_key.setdefault((h, parse_fl_line(l)[0]), []).append((h, l))
    new_by_key: dict = {}
    for h, l in new_entries:
        new_by_key.setdefault((h, parse_fl_line(l)[0]), []).append((h, l))
    supplement: dict = {}
    for key, olist in old_by_key.items():
        nlist = new_by_key.get(key)
        if nlist and len(olist) == 1 and len(nlist) == 1:
            supplement[key] = (olist[0], nlist[0])
    used: set = set()
    sm = difflib.SequenceMatcher(None, old_lines, new_lines, autojunk=False)
    # ⚠ **先把相邻的变化合成「窗口」**：重排与增删混在一起时，`difflib` 会把
    #   同一处改动拆成「delete + insert」两个 opcode ⇒ 合成窗口后再按名字配对。
    windows: list = []
    prev_equal = True
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == "equal":
            prev_equal = True
            continue
        if windows and not prev_equal:
            w = windows[-1]
            windows[-1] = (min(w[0], i1), max(w[1], i2),
                           min(w[2], j1), max(w[3], j2))
        else:
            windows.append((i1, i2, j1, j2))
        prev_equal = False
    for i1, i2, j1, j2 in windows:
        ob = old_entries[i1:i2]
        nb = new_entries[j1:j2]
        # 窗口内：先按**名字**配对（同名 ⇒ 属性变化），余下的按位置配对（改名）
        old_by_name: dict = {}
        for h, l in ob:
            old_by_name.setdefault(parse_fl_line(l)[0], []).append((h, l))
        new_by_name: dict = {}
        for h, l in nb:
            new_by_name.setdefault(parse_fl_line(l)[0], []).append((h, l))
        leftover_old: list = []
        leftover_new: list = []
        for name, olist in old_by_name.items():
            nlist = new_by_name.get(name)
            if not nlist:
                leftover_old.extend(olist)
                continue
            for (oh, ol), (nh, nl) in zip(olist, nlist):
                used.add((oh, name))
                findings.extend(_attr_findings(oh, ol, nl, touched))
            leftover_new.extend(nlist[len(olist):])
        for name, nlist in new_by_name.items():
            if name not in old_by_name:
                leftover_new.extend(nlist)
        pairs = min(len(leftover_old), len(leftover_new))
        for k in range(pairs):
            (oh, ol), (nh, nl) = leftover_old[k], leftover_new[k]
            on = parse_fl_line(ol)[0]
            nn = parse_fl_line(nl)[0]
            findings.append(f"  [字段·改名] {oh}：{on} → {nn}")
            _touch(touched, on, oh)
            _touch(touched, nn, nh)
            findings.extend(_attr_findings(oh, ol, nl, touched))
        for h, l in leftover_old[pairs:]:
            if (h, parse_fl_line(l)[0]) in supplement:
                continue          # 由「补配对」通道报属性差异（更准）
            findings.append(f"  [字段·消失] {h}：{l}")
            _touch(touched, parse_fl_line(l)[0], h)
        for h, l in leftover_new[pairs:]:
            if (h, parse_fl_line(l)[0]) in supplement:
                continue
            findings.append(f"  [字段·新增] {h}：{l}")
            _touch(touched, parse_fl_line(l)[0], h)
        on_names = [parse_fl_line(l)[0] for _, l in ob]
        nn_names = [parse_fl_line(l)[0] for _, l in nb]
        if on_names and nn_names and sorted(on_names) == sorted(nn_names) \
                and on_names != nn_names:
            findings.append(f"  [字段·顺序变化] {ob[0][0]}："
                            f"{' → '.join(on_names)} ⇒ {' → '.join(nn_names)}")
            for (h, _l), nm in zip(ob, on_names):
                _touch(touched, nm, h)
    # ── 补配对：窗口里没配上的「同头同名」字段 ⇒ 报属性差异 ──────────────
    for key, ((oh, ol), (nh, nl)) in sorted(supplement.items()):
        if key in used:
            continue
        findings.extend(_attr_findings(oh, ol, nl, touched))
    return findings


# =============================================================================
# rev5：**owner（所属结构体）索引** —— 结构体级归属（**诊断侧**；不改采集）
# =============================================================================
def struct_split(text: str) -> list:
    """头文本 → [(结构体名, [字段名…])]（按出现序）。

    ⚠ **字段判据必须复用 `FIELD_RE`**：快照的 `FL` 条目正是 `FIELD_RE` 的
      产物 ⇒ owner 索引若用**另一套**字段判据 ⇒ 条数/次序会对不上 ⇒ 归属
      就会**错位** ⇒ ⇒ **同一个正则 + 同一套过滤** ⇒ 头内对齐是**恒等**
      而非近似 ⇒ ⇒ **同名也不影响归属**（归属按**位置**定，不按名字猜）。
    ⚠ **括号配平**（不用 `.*?`）：正则遇嵌套 `{` 会**截断** ⇒ 计数配平取真正
      的结构体体 ⇒ 不猜；未闭合 ⇒ **不解析**（退化安全）。
    ⚠ **结构体名**：`}` 之后的 typedef 别名优先（`} XfFoo;`）⇒ 缺失时退回
      tag（`typedef struct XfFoo { … };`）。
    """
    out: list = []
    for m in STRUCT_HEAD_RE.finditer(text):
        start = m.end() - 1
        depth = 0
        end = -1
        for i in range(start, len(text)):
            if text[i] == "{":
                depth += 1
            elif text[i] == "}":
                depth -= 1
                if depth == 0:
                    end = i
                    break
        if end < 0:
            continue                      # 未闭合 ⇒ 不解析（退化安全）
        body = text[start + 1:end]
        tm = STRUCT_TAIL_RE.match(text, end + 1)
        alias = tm.group("alias") if tm else None
        name = alias or m.group("tag")
        fields = [x.group("name") for x in FIELD_RE.finditer(body)]
        out.append((name, fields))
    return out


def owner_index(root: pathlib.Path, texts: dict) -> dict:
    """公共头 → [(结构体名, [字段名…])]（rev5 owner 索引 · **只读**）。

    ⚠ **纯读**：**不改采集器** ⇒ 快照内容与基线**逐字节不变** ⇒ 不需重基线。
    """
    idx: dict = {}
    for h in public_headers(root):
        rel = h.relative_to(root).as_posix()
        idx[rel] = struct_split(texts.get(h, ""))
    return idx


def header_owner_map(structs: list, fl_names: list) -> tuple:
    """(结构体切分, `FL` 名字序列) → (逐条 owner 名单, 是否精确对齐)。

    ⚠ **精确对齐** = 「各结构体字段按序拼接」**逐条等于**该头的 `FL` 名字
      序列 ⇒ 归属**唯一**（按**位置**）⇒ **头内同名也不影响**。
    ⚠ **对不齐 ⇒ 退化为「按名字」**：名字在该头**唯一**才给归属，否则留空
      ⇒ ⇒ **宁可留空（未能判定）也不猜**。
    """
    flat = [f for _s, fs in structs for f in fs]
    if flat == fl_names:
        owners: list = []
        for sname, fs in structs:
            owners.extend([sname] * len(fs))
        return owners, True
    by_name: dict = {}
    for sname, fs in structs:
        for f in fs:
            by_name.setdefault(f, []).append(sname)
    owners = []
    for n in fl_names:
        cand = by_name.get(n, [])
        owners.append(cand[0] if len(cand) == 1 else "")
    return owners, False


def _base_owners(b_lines: list, c_lines: list, c_owners: list) -> list:
    """基线侧逐条 owner（**可核验**：配对 + 邻接推断）。

    ⚠ **① 逐条相等 ⇒ owner 直接取当前侧**：该条目**没变** ⇒ 它的归属就是
      当前树算出的归属 ⇒ **精确**。
    ⚠ **② 未配对（已删除/已改名）⇒ 邻居推断**：取**最近的前/后**已配对条目
      的 owner ⇒ 两侧**同属一个结构体** ⇒ 即该结构体；两侧**分属两个结构体**
      ⇒ **留空**（归属未能判定，**不猜**）；只有一侧 ⇒ 取该侧。
    """
    owners = [""] * len(b_lines)
    if not b_lines:
        return owners
    sm = difflib.SequenceMatcher(None, b_lines, c_lines, autojunk=False)
    matched: dict = {}
    for i, j, n in sm.get_matching_blocks():
        for k in range(n):
            matched[i + k] = j + k
    for i, j in matched.items():
        if j < len(c_owners) and c_owners[j]:
            owners[i] = c_owners[j]
    for i in range(len(b_lines)):
        if owners[i]:
            continue
        prev = -1
        for k in range(i - 1, -1, -1):
            if k in matched:
                prev = k
                break
        nxt = -1
        for k in range(i + 1, len(b_lines)):
            if k in matched:
                nxt = k
                break
        po = owners[prev] if prev >= 0 else ""
        no = owners[nxt] if nxt >= 0 else ""
        if po and no:
            if po == no:
                owners[i] = po
            # ⚠ 两侧**分属不同结构体** ⇒ 留空（**不猜**）
        elif po:
            owners[i] = po
        elif no:
            owners[i] = no
    return owners


def _owner_line(h: str, b_line: str, c_line: str,
                b_owner: str, c_owner: str) -> str:
    """一条**结构体级**归属诊断行。"""
    bn = parse_fl_line(b_line)[0] if b_line else ""
    cn = parse_fl_line(c_line)[0] if c_line else ""
    if b_line and c_line:
        if b_owner and c_owner:
            if b_owner == c_owner:
                return f"    · {h}：{b_owner}::{bn} → {c_owner}::{cn}"
            return (f"    · {h}：{b_owner}::{bn} → {c_owner}::{cn}"
                    f"（两侧归属不一致 ⇒ 请人工核对）")
        if b_owner:
            return f"    · {h}：{b_owner}::{bn} → {cn}（新侧归属未能判定）"
        if c_owner:
            return f"    · {h}：{bn}（旧侧归属未能判定）→ {c_owner}::{cn}"
        return f"    · {h}：{bn} → {cn}（结构体归属未能判定）"
    if b_line:
        tail = "（当前侧已无该字段 ⇒ 已删除）"
        if b_owner:
            return f"    · {h}：{b_owner}::{bn}{tail}"
        return f"    · {h}：{bn}{tail} · 结构体归属未能判定"
    tail = "（当前侧新增）"
    if c_owner:
        return f"    · {h}：{c_owner}::{cn}{tail}"
    return f"    · {h}：{cn}{tail} · 结构体归属未能判定"


def _header_owner_lines(h: str, b_lines: list, c_lines: list,
                        b_owners: list, c_owners: list) -> list:
    """一个头的基线 vs 当前 ⇒ 结构体级归属诊断行。

    ⚠ **配对规则**（与 `_window_findings` 同款）：窗口内**先按名字配对**
      （同名 ⇒ 属性变化）⇒ 余下的**按位置配对**（改名）⇒ 配不上的分别记
      「已删除」/「新增」。
    """
    out: list = []
    if not b_lines and not c_lines:
        return out
    sm = difflib.SequenceMatcher(None, b_lines, c_lines, autojunk=False)
    windows: list = []
    prev_equal = True
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag == "equal":
            prev_equal = True
            continue
        if windows and not prev_equal:
            w = windows[-1]
            windows[-1] = (min(w[0], i1), max(w[1], i2),
                           min(w[2], j1), max(w[3], j2))
        else:
            windows.append((i1, i2, j1, j2))
        prev_equal = False
    for i1, i2, j1, j2 in windows:
        b_by_name: dict = {}
        c_by_name: dict = {}
        for i in range(i1, i2):
            b_by_name.setdefault(parse_fl_line(b_lines[i])[0], []).append(i)
        for j in range(j1, j2):
            c_by_name.setdefault(parse_fl_line(c_lines[j])[0], []).append(j)
        pairs: list = []
        used_b: set = set()
        used_c: set = set()
        for name, bids in b_by_name.items():
            cids = c_by_name.get(name, [])
            for bi, ci in zip(bids, cids):
                pairs.append((bi, ci))
                used_b.add(bi)
                used_c.add(ci)
        leftover_b = [i for i in range(i1, i2) if i not in used_b]
        leftover_c = [j for j in range(j1, j2) if j not in used_c]
        for bi, ci in zip(leftover_b, leftover_c):
            pairs.append((bi, ci))
        for bi, ci in pairs:
            out.append(_owner_line(h, b_lines[bi], c_lines[ci],
                                   b_owners[bi], c_owners[ci]))
        for bi in leftover_b[len(leftover_c):]:
            out.append(_owner_line(h, b_lines[bi], "", b_owners[bi], ""))
        for ci in leftover_c[len(leftover_b):]:
            out.append(_owner_line(h, "", c_lines[ci], "", c_owners[ci]))
    return out


def owner_localization(base_text: str, cur_text: str, idx: dict) -> list:
    """基线 vs 当前 ⇒ **结构体级**归属诊断行（**只加诊断、不加判红**）。

    ⚠ **逐头独立比对**（不做跨头配对）⇒ 归属**永不跨头** ⇒ 头被增删时也只是
      该头的归属**未能判定**（不会把别头的结构体错安到本头上）。
    """
    base_by_h: dict = {}
    for h, l in fl_entries(base_text):
        base_by_h.setdefault(h, []).append(l)
    cur_by_h: dict = {}
    for h, l in fl_entries(cur_text):
        cur_by_h.setdefault(h, []).append(l)
    out: list = []
    for h in sorted(set(base_by_h) | set(cur_by_h)):
        b_lines = base_by_h.get(h, [])
        c_lines = cur_by_h.get(h, [])
        c_names = [parse_fl_line(l)[0] for l in c_lines]
        c_owners, _exact = header_owner_map(idx.get(h, []), c_names)
        b_owners = _base_owners(b_lines, c_lines, c_owners)
        out.extend(_header_owner_lines(h, b_lines, c_lines, b_owners, c_owners))
    return out


# ── rev5：歧义盘点（**只读**；严重度分档阈值）──────────────────────────
SEV_EXTREME = 32
SEV_HIGH = 8
SEV_MEDIUM = 4


def severity_of(count: int) -> str:
    """占用结构体数 → 严重度分档（**盘点口径**，不是判据）。"""
    if count >= SEV_EXTREME:
        return "极高"
    if count >= SEV_HIGH:
        return "高"
    if count >= SEV_MEDIUM:
        return "中"
    return "低"


def ambiguity_inventory(root: pathlib.Path, texts: dict,
                        snap_text: str) -> tuple:
    """盘点：`FL` 字段名的 owner 歧义（**只读**）⇒ (统计, 明细)。

    ⚠ **盘点 ≠ 判红**：这是**快照格式的固有属性**（`FL` 行不记 owner ⇒ 同名
      字段**仅凭名字**定位不到），**不是缺陷**、**不参与退出码判定**。
    ⚠ **口径**：歧义 = 同一字段名被**≥2 个结构体**持有（同一结构体内不可能
      有两个同名字段 ⇒ 占用数 = 持有它的结构体数）。
    """
    idx = owner_index(root, texts)
    fl_by_h: dict = {}
    cur_h = ""
    for line in snap_text.splitlines():
        if line.startswith("# "):
            cur_h = line[2:].strip()
        elif line.startswith("FL "):
            fl_by_h.setdefault(cur_h, []).append(parse_fl_line(line)[0])
    holders: dict = {}
    for h in sorted(idx):
        for sname, fields in idx[h]:
            for f in fields:
                holders.setdefault(f, []).append((h, sname))
    amb_set = {n for n, o in holders.items() if len(o) >= 2}
    amb_rows = 0
    uniq_rows = 0
    aligned = 0
    for h in sorted(fl_by_h):
        names = fl_by_h[h]
        _owners, exact = header_owner_map(idx.get(h, []), names)
        if exact:
            aligned += 1
        for n in names:
            if n in amb_set:
                amb_rows += 1
            else:
                uniq_rows += 1
    fl_rows = sum(len(v) for v in fl_by_h.values())
    stats = {
        "headers": len(idx),
        "headers_with_fl": len(fl_by_h),
        "structs": sum(len(v) for v in idx.values()),
        "fl_rows": fl_rows,
        "aligned": aligned,
        "amb_names": len(amb_set),
        "amb_rows": amb_rows,
        "uniq_rows": uniq_rows,
    }
    details = []
    for n in sorted(amb_set, key=lambda x: (-len(holders[x]), x)):
        owners = sorted(holders[n])
        details.append((n, len(owners), owners))
    return stats, details


def fl_owner_diag(root: pathlib.Path, texts: dict, snap_text: str) -> int:
    """**只读**盘点：`FL` 字段名的 owner 歧义（**恒 rc=0** · 不参与判红）。"""
    stats, details = ambiguity_inventory(root, texts, snap_text)
    print("abi --fl-owner-diag: `FL` 字段 owner（所属结构体）歧义盘点"
          "（**只读** · 不参与判红）")
    print(f"  公共头 {stats['headers']} 个（其中含 `FL` 条目的 "
          f"{stats['headers_with_fl']} 个）· 结构体 {stats['structs']} 个 · "
          f"`FL` 条目 {stats['fl_rows']} 条 · 头内精确对齐 "
          f"{stats['aligned']}/{stats['headers_with_fl']}")
    pct_a = (stats["amb_rows"] * 100.0 / stats["fl_rows"]) if stats["fl_rows"] else 0.0
    pct_u = (stats["uniq_rows"] * 100.0 / stats["fl_rows"]) if stats["fl_rows"] else 0.0
    print(f"  歧义字段名 {stats['amb_names']} 个 · 覆盖 `FL` 条目 "
          f"{stats['amb_rows']} 条（{pct_a:.1f}%）· 名字唯一的 `FL` 条目 "
          f"{stats['uniq_rows']} 条（{pct_u:.1f}%）")
    print(f"  严重度分档（按持有该字段名的结构体数）：极高 ≥{SEV_EXTREME} · "
          f"高 {SEV_HIGH}-{SEV_EXTREME - 1} · 中 {SEV_MEDIUM}-{SEV_HIGH - 1} · "
          f"低 2-{SEV_MEDIUM - 1}")
    for name, count, owners in details:
        print(f"  [{severity_of(count)}] {name} · 被 {count} 个结构体持有 · "
              f"覆盖 {count} 条 `FL`")
        for h, s in owners:
            print(f"    · {s} @ {h}")
    return 0


def baseline_is_legacy(old_text: str) -> bool:
    """基线里存在**只有名字**的 `FL` 行 ⇒ 基线是 rev1 的「名字级契约」。"""
    for line in old_text.splitlines():
        if line.startswith("FL "):
            if not parse_fl_line(line)[1]:
                return True
    return False


# =============================================================================
# CLI
# =============================================================================
def main() -> int:
    ap = argparse.ArgumentParser(description="XF G5 ABI 快照门禁")
    ap.add_argument("--root", default=".")
    ap.add_argument("--check", action="store_true", help="与基线比对（漂移即红）")
    ap.add_argument("--accept", action="store_true", help="以当前快照覆盖基线")
    ap.add_argument("--selftest", action="store_true", help="跑门禁自测")
    ap.add_argument("--fl-owner-diag", action="store_true",
                    help="**只读**盘点：`FL` 字段名的 owner（所属结构体）歧义"
                         "（恒 rc=0 · 不参与判红）")
    args = ap.parse_args()

    # ⚠ **假绿守卫**：盘点入口**恒 rc=0** ⇒ 若与 `--check` / `--accept` 同时给出，
    #   就会**跳过真正的比对**而返回 0 ⇒ ⇒ **显式判为「用法错误」（退出码 2）**，
    #   **绝不**让「盘点」把「没比对」伪装成「通过」。
    if args.fl_owner_diag and (args.check or args.accept):
        print("abi: `--fl-owner-diag` 不能与 `--check` / `--accept` 同时使用"
              "（盘点恒 rc=0 ⇒ 会把「没比对」伪装成「通过」）· "
              "请分开两次调用。", file=sys.stderr)
        return 2

    if args.selftest:
        return selftest()

    root = pathlib.Path(args.root).resolve()
    headers = public_headers(root)
    if not headers:
        print("abi: 未找到公共头，跳过（这不是通过，是未执行）", file=sys.stderr)
        return 0

    texts = {h: h.read_text(encoding="utf-8", errors="replace") for h in headers}
    ver = version_of(texts)
    cur = snapshot(root)

    # ⚠ **rev5：只读盘点入口**（**恒 rc=0** · 不参与判红 · 不改采集）。
    if args.fl_owner_diag:
        return fl_owner_diag(root, texts, cur)

    docs = root / "docs" / "ABI"
    baseline = docs / f"XF_{ver}-abi.txt"

    if args.accept:
        docs.mkdir(parents=True, exist_ok=True)
        baseline.write_text(cur, encoding="utf-8")
        print(f"abi: 已接受基线 {baseline.relative_to(root).as_posix()}"
              f"（{len(cur.splitlines())} 行 / {len(_entries(cur))} 条条目）")
        return 0

    if args.check:
        if not baseline.exists():
            print(f"abi: 基线不存在 {baseline.relative_to(root).as_posix()}",
                  file=sys.stderr)
            print("      请以 `abi.py --accept` 生成首个基线。", file=sys.stderr)
            return 1
        old = baseline.read_text(encoding="utf-8")
        if old == cur:
            print(f"abi: 快照一致（版本 {ver}，{len(cur.splitlines())} 行 / {len(_entries(cur))} 条条目）")
            return 0
        old_set, new_set = set(old.splitlines()), set(cur.splitlines())
        if baseline_is_legacy(old):
            print("  [口径提示] 基线是 **rev1 名字级契约**（`FL` 行无类型/维数/"
                  "注释）⇒ 本工具现按「名字+类型+维数+尾随注释」级契约比对 ⇒ "
                  "**须以 `--accept` 重基线**（历史可比性口径变更）。")
        for line in sorted(old_set - new_set)[:40]:
            print(f"  - 删除：{line}")
        for line in sorted(new_set - old_set)[:40]:
            print(f"  + 新增：{line}")
        findings, notes = field_report(old, cur)
        for line in findings[:80]:
            print(line)
        if len(findings) > 80:
            print(f"  …（字段级诊断其余 {len(findings) - 80} 条略）")
        # ⚠ **rev4：纯诊断块**（**只加诊断、不加判红**）⇒ 退出码判定一字未动。
        for line in notes:
            print(line)
        # ⚠ **rev5：结构体级归属块**（**只加诊断、不加判红**）⇒ 退出码判定一字
        #   未动 ⇒ ⇒ **快照采集口径一字未动**（变严 0 项、放松 0 项）。
        loc = owner_localization(old, cur, owner_index(root, texts))
        if loc:
            print("  [字段·归属] 结构体级定位（rev5 owner 索引实测；`FL` 快照"
                  "本身不记 owner ⇒ 本块由公共头反推）：")
            for line in loc[:40]:
                print(line)
            if len(loc) > 40:
                print(f"    …（其余 {len(loc) - 40} 条略）")
        print("abi: 公共头契约漂移。变更须走「提升 minor + 接口评审」。",
              file=sys.stderr)
        return 1

    print(cur, end="")
    return 0


# =============================================================================
# 自测（`--selftest`）：正控 14 条 / 负控 8 条 + 迁移自检
# =============================================================================
SELFTEST_HEADER = """/*==============================================================================
 *  XF — 最小公共头（`tools/abi.py --selftest` 用）
 *============================================================================*/
#ifndef XF_SAMPLE_H
#define XF_SAMPLE_H

#define XF_VERSION_MAJOR 0
#define XF_VERSION_MINOR 1
#define XF_VERSION_PATCH 0

/* rev3：公共头里的整型宏 ⇒ 维数解析源（`buf` 字段）。 */
#define XF_SAMPLE_BUF_MAX 32

/**
 * @brief 样例回调。
 * @param[in] ctx 上下文。
 */
typedef void (*XfSampleFn)(void* ctx);

/**
 * @brief 样例枚举。
 */
typedef enum XfSampleKind {
    XfSampleKindNone = 0,
    XfSampleKindFull = 1   ///< 全量
} XfSampleKind;

/**
 * @brief 样例计数枚举（成员**带显式赋值** ⇒ 可作维数解析源）。
 */
typedef enum XfSampleCount {
    XfSampleCountA = 0,   ///< 甲
    XfSampleCountB = 1,   ///< 乙
    XfSampleCountN = 2    ///< 计数上限（数组尺寸）
} XfSampleCount;

/**
 * @brief 样例函数。
 * @param[in] ctx 上下文。
 * @return 0 成功。
 */
int32_t XfSample_Run(void* ctx);

typedef struct XfSample {
    int32_t     structSize;  ///< 首字段：尺寸
    double      value;       ///< 数值
    char        text[64];    ///< 文本缓冲
    char        buf[XF_SAMPLE_BUF_MAX];  ///< 宏维数缓冲
    int32_t     counts[XfSampleCountN];  ///< 枚举显式值维数
    XfSampleFn  onEvent;     ///< 回调槽
} XfSample;

#endif /* XF_SAMPLE_H */
"""

MEM_VALUE = "    double      value;       ///< 数值\n"
MEM_TEXT = "    char        text[64];    ///< 文本缓冲\n"

# ── rev4 的沙箱公共头：**两个结构体共用同一个字段名**（`count`）──────────
#   ⚠ **为什么要单独一棵沙箱树**：`SELFTEST_HEADER` 里每个字段名都**唯一**
#     ⇒ ⇒ 若把重名字段塞进去，会把「既有 13 正控 / 7 负控」的**归属前提**
#     改掉 ⇒ ⇒ 另立一棵树，既有断言**一条不动**、新增两条（正控 + 阴性对照）
#     落在**重名字段**上。
SELFTEST_HEADER_DUP = """/*==============================================================================
 *  XF — 最小公共头（**重名字段**用例 · `tools/abi.py --selftest` 用）
 *============================================================================*/
#ifndef XF_SAMPLE_DUP_H
#define XF_SAMPLE_DUP_H

#define XF_VERSION_MAJOR 0
#define XF_VERSION_MINOR 1
#define XF_VERSION_PATCH 0

typedef struct XfDupA {
    int32_t     count;      ///< 甲的计数
    double      uniqueA;    ///< 甲独有
} XfDupA;

typedef struct XfDupB {
    int32_t     count;      ///< 乙的计数
    double      uniqueB;    ///< 乙独有
} XfDupB;

#endif /* XF_SAMPLE_DUP_H */
"""

MEM_DUP_COUNT_A = "    int32_t     count;      ///< 甲的计数\n"
MEM_DUP_UNIQUE_A = "    double      uniqueA;    ///< 甲独有\n"


def _run(root: pathlib.Path, extra: list) -> tuple:
    """在沙箱树里跑本工具的**真实 CLI 路径** ⇒ 退出码可测。"""
    argv = sys.argv
    sys.argv = ["abi.py"] + extra + ["--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = main()
    finally:
        sys.argv = argv
    return code, buf.getvalue()


def _make_tree(base: pathlib.Path, header: str) -> pathlib.Path:
    """造一棵最小沙箱树（公共头 + 已接受的基线）。"""
    inc = base / "include" / "XF"
    inc.mkdir(parents=True, exist_ok=True)
    (inc / "Sample.h").write_text(header, encoding="utf-8")
    (base / "docs" / "ABI").mkdir(parents=True, exist_ok=True)
    code, out = _run(base, ["--accept"])
    if code != 0:
        raise RuntimeError(f"沙箱树基线接受失败：{out}")
    return base


def selftest() -> int:
    """门禁自测：正控（新增检出 4 + 不放松 4 + 不回归 3 + **rev3 新增检出 2**
    + **rev4 归属标记 1** + **rev5 结构体归属 5**）/ 负控（2 + **rev3 退化安全 5**
    + **rev4 不误伤 1** + **rev5 不误报/假绿守卫 3**）/ 迁移自检。

    ⚠ 沙箱落**系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库。
    ⚠ **既有断言一条未删**（rev4 ⇒ rev5：asserts 47 ⇒ 67，**只增不减**）。
    """
    asserts = 0
    failed = 0
    positives = 0
    negatives = 0

    def check(cond: bool, msg: str) -> None:
        nonlocal asserts, failed
        asserts += 1
        if not cond:
            failed += 1
            print(f"  [FAIL] {msg}")

    def contains(text: str, needle: str, msg: str) -> None:
        nonlocal asserts, failed
        asserts += 1
        if needle not in text:
            failed += 1
            print(f"  [FAIL] {msg}（输出里没有 {needle!r}）\n"
                  f"         ---- 输出 ----\n{text}\n         ---- 结束 ----")

    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_abi_selftest_"))
    try:
        base = _make_tree(tmp / "base", SELFTEST_HEADER)

        # ── 0 对照：零变异 ⇒ 绿 ───────────────────────────────────────────
        code, out = _run(base, ["--check"])
        check(code == 0, f"零变异应 exit=0，实为 {code}")
        contains(out, "快照一致", "零变异应报「快照一致」")

        # ── 1 正控：字段类型变（int32_t → double）⇒ 红 ──────────────────
        positives += 1
        tree = tmp / "m_type"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("    int32_t     structSize;",
                                     "    double      structSize;"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段类型变应 exit=1，实为 {code}")
        contains(out, "类型变化", "字段类型变的诊断应含「类型变化」")

        # ── 2 正控：字段类型变（int32_t → int64_t，历史真实形态）⇒ 红 ──
        positives += 1
        tree = tmp / "m_type64"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("    int32_t     structSize;",
                                     "    int64_t     structSize;"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段类型变（int64_t）应 exit=1，实为 {code}")
        contains(out, "类型变化", "字段类型变（int64_t）的诊断应含「类型变化」")

        # ── 3 正控：数组维数变（[64] → [65]）⇒ 红 ───────────────────────
        positives += 1
        tree = tmp / "m_dims"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("[64]", "[65]"), encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"数组维数变应 exit=1，实为 {code}")
        contains(out, "维数变化", "数组维数变的诊断应含「维数变化」")

        # ── 4 正控：字段尾随注释改 ⇒ 红（与 `EN` 族对齐）────────────────
        positives += 1
        tree = tmp / "m_note"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("///< 数值", "///< 数值（改过）"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段尾随注释改应 exit=1，实为 {code}")
        contains(out, "尾随注释变化", "尾随注释改的诊断应含「尾随注释变化」")

        # ── 5 正控：字段改名 ⇒ 红（**不放松**：名字没丢）────────────────
        positives += 1
        tree = tmp / "m_rename"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("    double      value;",
                                     "    double      amount;"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段改名应 exit=1，实为 {code}")
        contains(out, "改名", "字段改名的诊断应含「改名」")

        # ── 6 正控：字段顺序交换 ⇒ 红（**不放松**）──────────────────────
        positives += 1
        tree = tmp / "m_reorder"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(MEM_VALUE + MEM_TEXT, MEM_TEXT + MEM_VALUE),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段顺序交换应 exit=1，实为 {code}")
        contains(out, "顺序变化", "字段顺序交换的诊断应含「顺序变化」")

        # ── 7 正控：字段新增 ⇒ 红（**不放松**）──────────────────────────
        positives += 1
        tree = tmp / "m_add"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(
                "} XfSample;",
                "    int32_t     extra;      ///< 新增字段\n} XfSample;"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段新增应 exit=1，实为 {code}")
        contains(out, "字段·新增", "字段新增的诊断应含「字段·新增」")

        # ── 8 正控：字段删除 ⇒ 红（**不放松**）──────────────────────────
        positives += 1
        tree = tmp / "m_del"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(MEM_VALUE, ""), encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"字段删除应 exit=1，实为 {code}")
        contains(out, "字段·消失", "字段删除的诊断应含「字段·消失」")

        # ── 9 正控：`EN` 族尾随注释改 ⇒ 仍红（**不回归**）──────────────
        positives += 1
        tree = tmp / "m_enum"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("///< 全量", "///< 全量（改过）"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"`EN` 族尾随注释改应仍 exit=1，实为 {code}")

        # ── 10 正控：`FN` 原型文本改 ⇒ 仍红（**不回归**）────────────────
        positives += 1
        tree = tmp / "m_fn"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("int32_t XfSample_Run(void* ctx);",
                                     "int32_t XfSample_Run(const void* ctx);"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"`FN` 原型改应仍 exit=1，实为 {code}")

        # ── 11 正控：`FL` 行的**名字集合**在类型/维数/注释变化时不变 ────
        positives += 1
        tree = tmp / "m_names"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("    double      value;",
                                     "    float       value;"),
            encoding="utf-8")
        old_names = [parse_fl_line(l)[0]
                     for l in (base / "docs" / "ABI" / "XF_0.1.0-abi.txt")
                     .read_text(encoding="utf-8").splitlines()
                     if l.startswith("FL ")]
        code, out = _run(tree, [])
        new_names = [parse_fl_line(l)[0] for l in out.splitlines()
                     if l.startswith("FL ")]
        check(old_names == new_names,
              "改字段类型时 `FL` 名字序列应逐条不变（不丢条目）")

        # ── 12 负控：改散文（块注释 / `@note`）⇒ 仍绿 ──────────────────
        negatives += 1
        tree = tmp / "m_prose"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(
                " * @brief 样例枚举。",
                " * @brief 样例枚举。\n * @note 这是一段散文（改动不应判红）。"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 0, f"改散文（块注释）应 exit=0，实为 {code}")

        # ── 13 负控：改无关文件 ⇒ 仍绿 ─────────────────────────────────
        negatives += 1
        tree = tmp / "m_unrelated"
        shutil.copytree(base, tree)
        (tree / "docs" / "README.md").write_text("无关内容\n", encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 0, f"改无关文件应 exit=0，实为 {code}")

        # ── 14 迁移自检：rev1 口径的字段名序列 == rev2 口径的字段名序列 ──
        legacy = re.compile(r"^\s{4}(?:int32_t|int64_t|uint32_t|uint64_t|double|"
                            r"float|char|size_t|Xf\w+|const \w+\*?)\s+"
                            r"\**(\w+)\s*(?:\[|;)", re.M)
        legacy_names: list = []
        for h in sorted((base / "include" / "XF").rglob("*.h")):
            legacy_names.extend(m.group(1)
                                for m in legacy.finditer(
                                    h.read_text(encoding="utf-8")))
        code, out = _run(base, [])
        new_names = [parse_fl_line(l)[0] for l in out.splitlines()
                     if l.startswith("FL ")]
        check(legacy_names == new_names,
              f"迁移自检：rev1 名字序列应与 rev2 逐条相同"
              f"（{len(legacy_names)} vs {len(new_names)}）")

        # ── 15 确定性：两次运行输出逐字节相同 ───────────────────────────
        code1, out1 = _run(base, [])
        code2, out2 = _run(base, [])
        check(out1 == out2, "两次快照输出应逐字节相同")

        # ── 16 正控（rev3）：公共头**宏的值**变 ⇒ 红（新增检出）─────────
        positives += 1
        tree = tmp / "m_macro_value"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("#define XF_SAMPLE_BUF_MAX 32",
                                    "#define XF_SAMPLE_BUF_MAX 33"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"公共头宏的值变应 exit=1，实为 {code}")
        contains(out, "维数变化", "宏值变的诊断应含「维数变化」")
        contains(out, "XF_SAMPLE_BUF_MAX=33", "宏值变的诊断应显示新维数值")

        # ── 17 正控（rev3）：枚举成员**显式值**变 ⇒ 红 ──────────────────
        positives += 1
        tree = tmp / "m_enum_value"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(
                "XfSampleCountN = 2    ///< 计数上限（数组尺寸）",
                "XfSampleCountN = 3    ///< 计数上限（数组尺寸）"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"枚举成员显式值变应 exit=1，实为 {code}")
        contains(out, "维数变化", "枚举显式值变的诊断应含「维数变化」")

        # ── 18 负控（rev3）：维数是**表达式** ⇒ 只记 token（不崩）──────
        negatives += 1
        tree = tmp / "m_expr_dim"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("buf[XF_SAMPLE_BUF_MAX]",
                                    "buf[8 * 4]"), encoding="utf-8")
        code, out = _run(tree, [])
        check(code == 0, f"表达式维数应可采集（不崩），实为 {code}")
        contains(out, "[8 * 4]", "表达式维数应原样记 token")
        check("XF_SAMPLE_BUF_MAX=32" not in out,
              "表达式维数不应被解析出值")

        # ── 19 负控（rev3）：宏定义在**私有头** ⇒ 不解析 ⇒ 只记 token ──
        negatives += 1
        tree = tmp / "m_private_macro"
        shutil.copytree(base, tree)
        (tree / "src").mkdir(parents=True, exist_ok=True)
        (tree / "src" / "Private.h").write_text(
            "#define XF_SAMPLE_BUF_MAX 32\n", encoding="utf-8")
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace("#define XF_SAMPLE_BUF_MAX 32\n", ""),
            encoding="utf-8")
        code, out = _run(tree, [])
        check(code == 0, f"私有头宏应可采集（不崩），实为 {code}")
        contains(out, "[XF_SAMPLE_BUF_MAX]", "私有头宏应只记 token")

        # ── 20 负控（rev3）：宏定义在**条件块**内 ⇒ 不解析 ⇒ 只记 token ─
        negatives += 1
        tree = tmp / "m_cond_macro"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(
                "#define XF_SAMPLE_BUF_MAX 32",
                "#ifdef XF_SAMPLE_OPT\n#define XF_SAMPLE_BUF_MAX 32\n#endif"),
            encoding="utf-8")
        code, out = _run(tree, [])
        check(code == 0, f"条件块内的宏应可采集（不崩），实为 {code}")
        contains(out, "[XF_SAMPLE_BUF_MAX]", "条件块内的宏应只记 token")

        # ── 21 负控（rev3）：同名宏出现在**两个公共头** ⇒ 歧义 ⇒ 记 token
        negatives += 1
        tree = tmp / "m_dup_macro"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Other.h").write_text(
            "#ifndef XF_OTHER_H\n#define XF_OTHER_H\n"
            "#define XF_SAMPLE_BUF_MAX 32\n#endif\n", encoding="utf-8")
        code, out = _run(tree, [])
        check(code == 0, f"同名宏歧义时应可采集（不崩），实为 {code}")
        contains(out, "[XF_SAMPLE_BUF_MAX]", "同名宏歧义时应只记 token")

        # ── 22 负控（rev3）：枚举成员**无显式赋值** ⇒ 不依赖「末项」─────
        negatives += 1
        tree = tmp / "m_enum_implicit"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER.replace(
                "XfSampleCountN = 2    ///< 计数上限（数组尺寸）",
                "XfSampleCountN        ///< 计数上限（数组尺寸）"),
            encoding="utf-8")
        code, out = _run(tree, [])
        check(code == 0, f"无显式赋值的枚举成员应可采集（不崩），实为 {code}")
        contains(out, "[XfSampleCountN]", "无显式赋值的枚举成员应只记 token")

        # ── 23 正控（rev4）：**重名字段**的类型变 ⇒ 诊断**必须**标出归属不可知
        positives += 1
        dup_base = _make_tree(tmp / "dup_base", SELFTEST_HEADER_DUP)
        tree = tmp / "m_dup_shared"
        shutil.copytree(dup_base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER_DUP.replace(
                MEM_DUP_COUNT_A,
                "    double      count;      ///< 甲的计数\n"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"重名字段的类型变应 exit=1，实为 {code}")
        contains(out, "[归属不可知]",
                 "重名字段的诊断应标出「归属不可知」")
        contains(out, "共用", "重名字段的诊断应说明该名字被多个结构体共用")

        # ── 24 负控（rev4）：**名字唯一**的字段变 ⇒ 诊断**不得**出现该标记
        negatives += 1
        tree = tmp / "m_dup_unique"
        shutil.copytree(dup_base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER_DUP.replace(
                MEM_DUP_UNIQUE_A,
                "    float       uniqueA;    ///< 甲独有\n"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"名字唯一的字段类型变应 exit=1，实为 {code}")
        check("[归属不可知]" not in out,
              "名字唯一的字段变更不应出现「归属不可知」标记（不许误伤）")
        check("共用" not in out,
              "名字唯一的字段变更不应出现「共用」字样（不许误伤）")

        # ── 25 正控（rev5）：**重名字段**改名 ⇒ 诊断**指名到结构体** ──────
        #   ⚠ **两个候选结构体在同一个头里** ⇒ 头文件级**不足以**定位
        #     ⇒ 只有「指名到结构体」才算真的定位到了。
        positives += 1
        tree = tmp / "m_owner_rename"
        shutil.copytree(dup_base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER_DUP.replace(
                MEM_DUP_COUNT_A,
                "    int32_t     countA;     ///< 甲的计数\n"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"重名字段改名应 exit=1，实为 {code}")
        contains(out, "XfDupA", "重名字段改名的诊断应指名到所属结构体")
        contains(out, "countA", "重名字段改名的诊断应给出新字段名")
        check("XfDupB::" not in out,
              "改的是甲的结构体 ⇒ 诊断不应把乙的结构体安上")

        # ── 26 正控（rev5）：**重名字段**删除 ⇒ 诊断**指名到结构体** ──────
        positives += 1
        tree = tmp / "m_owner_del"
        shutil.copytree(dup_base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER_DUP.replace(MEM_DUP_COUNT_A, ""),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"重名字段删除应 exit=1，实为 {code}")
        contains(out, "XfDupA", "重名字段删除的诊断应指名到所属结构体")
        contains(out, "字段·归属", "重名字段删除应给出结构体级归属块")

        # ── 27 正控（rev5）：**重名字段**改类型 ⇒ 诊断**指名到结构体** ────
        positives += 1
        tree = tmp / "m_owner_type"
        shutil.copytree(dup_base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER_DUP.replace(
                MEM_DUP_COUNT_A,
                "    double      count;      ///< 甲的计数\n"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"重名字段改类型应 exit=1，实为 {code}")
        contains(out, "XfDupA", "重名字段改类型的诊断应指名到所属结构体")

        # ── 28 正控（rev5）：**名字唯一**的字段变 ⇒ 同样指名到结构体 ──────
        positives += 1
        tree = tmp / "m_owner_unique"
        shutil.copytree(dup_base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER_DUP.replace(
                MEM_DUP_UNIQUE_A,
                "    float       uniqueA;    ///< 甲独有\n"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 1, f"名字唯一的字段类型变应 exit=1，实为 {code}")
        contains(out, "XfDupA::uniqueA", "唯一名字段的诊断也应指名到结构体")

        # ── 29 负控（rev5）：**合法**改动（散文）⇒ 绿且**无归属诊断** ────
        negatives += 1
        tree = tmp / "m_owner_prose"
        shutil.copytree(dup_base, tree)
        (tree / "include" / "XF" / "Sample.h").write_text(
            SELFTEST_HEADER_DUP.replace(
                " * @brief", " * @brief（rev5 复核：合法散文改动）\n * @brief"),
            encoding="utf-8")
        code, out = _run(tree, ["--check"])
        check(code == 0, f"合法散文改动应 exit=0，实为 {code}")
        check("[字段·归属]" not in out,
              "合法改动不得产生结构体归属诊断（不许误报为缺陷）")

        # ── 30 负控（rev5）：盘点入口**只读** ⇒ 恒 rc=0 且给出实测数字 ───
        negatives += 1
        code, out = _run(dup_base, ["--fl-owner-diag"])
        check(code == 0, f"只读盘点入口应恒 exit=0，实为 {code}")
        contains(out, "歧义字段名 1 个", "盘点应给出实测的歧义字段名个数")
        contains(out, "count", "盘点应列出歧义字段名")
        contains(out, "头内精确对齐 1/1", "盘点应给出头内对齐的实测口径")

        # ── 31 正控（rev5·采集侧零漂移）：快照**逐字节**等于已接受基线 ──
        positives += 1
        code, out = _run(dup_base, [])
        base_bytes = (dup_base / "docs" / "ABI" / "XF_0.1.0-abi.txt").read_text(
            encoding="utf-8")
        check(out == base_bytes,
              "owner 索引不得改变快照内容（逐字节等于已接受基线）")

        # ── 32 负控（rev5·假绿守卫）：盘点 + `--check` 同用 ⇒ 用法错误 ────
        negatives += 1
        code, out = _run(dup_base, ["--fl-owner-diag", "--check"])
        check(code == 2,
              f"盘点与 `--check` 同用应 exit=2（用法错误），实为 {code}")
        check("快照一致" not in out,
              "盘点与 `--check` 同用时不得报「快照一致」（不许把没比对伪装成通过）")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"abi --selftest: 正控 {positives} 条 / 负控 {negatives} 条 · "
          f"asserts={asserts} failed={failed}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
