#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/prose_matrix_check.py
#  模块:   tools / gate（G14-DOC-LAYER：散文 ↔ 失败矩阵 逐入口对账门禁）
#  职责:   对每个含「入口失败矩阵」块的公共头，逐个公共入口对账两层契约：
#            ① 散文层：该入口的 `@return`（及 `@retval`）散文承诺了哪些状态码；
#            ② 矩阵层：该入口在失败矩阵块那一行列了哪些状态码。
#          报告**四类**差异：PM001 散文有·矩阵无（真实契约缺口）/ PM002 矩阵有·
#          散文无 / PM003 矩阵有行·无散文可对账 / PM004 矩阵**前瞻性列码**·
#          散文未提（**已知约定**，非独立缺陷）。**只有 PM001 判红**（裁定 162 ⑤）。
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这道门禁**：`tools/failmatrix.py`（G14）对账的是
#      「失败矩阵块 ↔ `Core/Status.h` 登记表 ↔ 实现返回码」三层，**看不见**
#      「入口的 `@return` 散文 ↔ 失败矩阵块」这一层。⇒ 本工具补的就是这一层。
#      **这一层已经出过真实缺陷**（不是理论风险）：
#        · `Linalg/Eigen.h` 的 `@note` 承诺「模态正交化与质量归一化在此完成」
#          而实现一律按欧氏 2-范数（D-10 裁定 155 ⑥）；
#        · `Linalg/Oper.h` 的说明称某码「尚未归档进 `Core/Status.h`」，
#          而它早已归档（`Status.h:149`）（D-10 裁定 155 ⑦）；
#        · `Linalg/Sparse.h` 曾有 7 个入口的 `@return` 写「句柄非法返回
#          `XF_BAD_PARAM`」而实现实返 `XF_STALE_HANDLE`（D-10 裁定 153 ①）。
#      ⇒ 这类差异**人工对账必然漏项**（对账成本随入口数线性增长）⇒ 必须机器化。
#
#      **承诺口径（唯一口径，不得自行放宽）**：**只有 `@return` 散文算承诺**；
#      `@note` / `@warning` **不算**（D-10 裁定 155 ⑨ / 裁定 156 ⑤：「只有
#      `@return` 散文算承诺，且实现可达性优先」）。⇒ `@note` 里「不收敛仍
#      返回已收敛的那部分」这类**行为描述**不会被误读成状态码承诺。
#      ⚠ **`@retval` 与 `@return` 同属「返回值散文」**，本工具一并计入
#        （`@retval` 就是逐码的返回值说明）⇒ 计入后不会漏掉「只在 `@retval`
#        里承诺、矩阵没列」的入口。**此口径列为待裁项交负责人裁定。**
#
#      **矩阵块的定位与码名解析一律复用 `tools/failmatrix.py`**（import 复用，
#      **不复制第二份解析器**）：本项目已经踩过「自己另写一个解析器 ⇒ 同样的
#      坑再踩一次」的坑——`failmatrix.py` 刚修过一个**假绿锚点缺陷**（按「全文
#      首个标题记号」锚定矩阵块 ⇒ 变更记录里复述该措辞就整块漏解析 ⇒ W002
#      回弹**且显示为绿**）。⇒ 本工具**只**另写「`@return` 散文抽取器」
#      （散文侧，与矩阵解析无关 ⇒ 不冲突），矩阵侧一律走
#      `failmatrix.parse_matrix` / `failmatrix.resolve_code`。
#
#      **短名与全名都要认**：`BAD_PARAM` 与 `XF_BAD_PARAM` 都可能出现在散文
#      里（矩阵块按裁定 156 ① 一律全名）⇒ 一律经 `resolve_code` 归一到登记表
#      全名后再比较。
#
#      **否定式提及不算承诺**（`failmatrix.py` 头注登记过的坑）：XF 的 `@return`
#      正文里有「**不**返 `XF_NOT_IMPLEMENTED`」这类否定式提及（`Oper.h` 的
#      对称性两入口）⇒ 靠抽码必然把否定句读成「该返这个码」⇒ 假红。
#      ⇒ 本工具识别紧邻码记号的否定式措辞（否定词 + 返回动词），否定式提及
#      **不计入承诺集**；若矩阵却列了该码 ⇒ 报「矩阵有·散文无」并注明
#      「散文明确说不返」⇒ 两层直接矛盾（真缺陷，不是假红）。
#
#      **默认「只报不判红」**（照 `failmatrix.py` 的 `RESERVED`「消音不消迹」
#      体例）：默认逐条打印发现项、**退出码 0**；`--strict` 才判红
#      （⚠ **只有 PM001 判红** ⇒ 散文承诺了而矩阵未列 = 真实契约缺口；
#      PM002/PM003/PM004 只报不判红 —— 裁定 162 ⑤）。
#      ⚠ 理由：散文层与矩阵层的存量差异可能较多，首版先把缺口**暴露出来**
#      而不是让门禁长期红（长期红的门禁会被整体忽略 ⇒ 假绿）。
#      ⇒ 发现项**必须逐条列出**（文件:行 · 入口 · 差异类型），不能只给计数。
#
#      **已知覆盖缺口（宁可承认，不假装覆盖）**：
#        ① **只查「有失败矩阵块」的头**：没有矩阵块的头本门禁不覆盖
#           （没有表就没有「表与散文对不上」这回事）。
#        ② **文档块只认 `/** … */` 与 `///` 行组**：`/*!` 等 Doxygen 形态不覆盖。
#        ③ **两张措辞表都是启发式**（否定式 + 历史引述/对比性，见上）：未列入
#           措辞表的否定/引述写法可能被读成承诺 ⇒ 假 PM001；措辞表在本文件内
#           可查、可改，**非承诺提及的计数每次照常打印**（消音不消迹）。
#        ④ **只对账码的「有无」，不对账措辞**：散文说「A 或 B」与矩阵说
#           「A、B」在码集合上等价 ⇒ 不报。
#        ⑤ **矩阵里解析不出的码（悬空/歧义）不参与对账**：那是 `failmatrix.py`
#           的 F001/F002 判红范围，本门禁不重复报（也不因此产生假 PM002）。
#        ⑥ **散文层与矩阵层的存量差异里有一类是「系统性的」**：裁定 156 ⑥ 规定
#           「本项目的矩阵块一律**每行列 `XF_NOT_IMPLEMENTED`**」⇒ 该码在散文
#           里普遍不出现 ⇒ 逐入口命中 PM002 属**预期的系统性差异**，不是逐条
#           缺陷。⇒ **单列一类 PM004**（裁定 162 ⑤）：PM004 **照常逐条打印**
#           （消音不消迹）、**不判红**；PM002 的**剩余**部分**仍逐条打印**。
#           ⚠ **PM004 的判定必须逐头**（每个头用它自己矩阵块的「共同纪律」
#           声明）⇒ **不得**用一个全局硬编码的码集合（那会把「哪些头声明了
#           什么」抹平 ⇒ 掩盖真实缺口）；「共同纪律」段里**顺带提到**某个码
#           ⇒ **不算**声明 ⇒ 保守地留在 PM002 里被报出来。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/pathlib/re/sys/shutil）+ 本仓
#          `tools/failmatrix.py`（**只读复用**其解析器）
#  导出:   main()（CLI：--root / --strict / --selftest）
#  不变量: ① 同一棵树重复运行输出逐字节相同（不写时间戳/绝对路径/遍历序）
#          ② 零第三方依赖
#          ③ 公共头基数为 0 或找不到状态码登记表 ⇒ 退出码 2（绝不报「通过」）
#          ④ 默认不判红（只报），`--strict` 判红
#          ⑤ 自测夹具只落 `build/`（已 gitignore），跑完即删
#  线程:   immutable（纯读，无共享可变状态）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（散文 ↔ 失败矩阵 逐入口对账门禁：PM001 散文有·
#                          矩阵无 / PM002 矩阵有·散文无 / PM003 无散文可对账；
#                          矩阵解析复用 `failmatrix.py`；`@return` 散文抽取器
#                          本文件自写；`--strict` + `--selftest`）
#      2026-10-20  rev2  **补「非承诺提及」两类排除**（实测踩到 ⇒ 假 PM001）：
#                          ① **历史引述**：XF 公共头大量存在「rev-N 订正：原散文
#                          写「mat 非法返回 XF_BAD_PARAM」——那是**旧事实**」这类
#                          **复述旧措辞**（`Sparse.h:301` 实测命中）⇒ 那不是承诺；
#                          ② **对比性提及**：「与构造期的 `XF_LINALG_PRECOND_APPLIC`
#                          是两件事」（`Precond.h:323` 实测命中）⇒ 那是**区分**，
#                          不是承诺。
#                          ⇒ 两类提及**不计入承诺集**，但**计数每次照常打印**
#                          （消音不消迹）；措辞表在本文件内可查可改。
#                          ⚠ **判据口径未动**：仍只以 `@return`/`@retval` 为承诺源，
#                            矩阵侧仍走 `failmatrix.parse_matrix`/`resolve_code`。
#      2026-10-20  rev3  **新增 PM004「前瞻性列码」类**（裁定 162 ⑤）：
#                          ① PM002 的**系统性来源**是**两条已知约定**，不是 328
#                             个独立缺陷：裁定 156 ⑥（矩阵块**每行**前瞻性列
#                             `XF_NOT_IMPLEMENTED`）＋ 各头矩阵块「共同纪律」段
#                             **显式声明**的码（如「本表**无 `XF_OVERFLOW`**」
#                             「除 `XF_OVERFLOW` 外」「本层**恒返** `X`」）。
#                          ② 新写**「共同纪律」段解析器**（`_common_discipline`
#                             + `_declared_codes`）⇒ **逐头**判定（每个头用它
#                             自己的纪律声明 ⇒ **不用全局硬编码码集合**）；
#                             **保守**（顺带提到 / 纯语义定义的码**不算**声明
#                             ⇒ 留在 PM002 里被报出来）。
#                          ③ PM004 **照常逐条打印**（消音不消迹）、**不判红**；
#                             汇总行分别给出 PM001/PM002/PM003/PM004 的条数
#                             ＋**逐类逐码分布**（证明「没有放宽判据、只是把
#                             已知约定分出来」）。
#                          ④ **判红口径**：**只有 PM001 判红**（裁定 162 ⑤；
#                             与 `docs/BACKLOG/queue.json` 的 G15 条目、
#                             `tests/CMakeLists.txt` 的 `gate_prose_matrix`
#                             说明一致）⇒ PM002/PM003/PM004 只报不判红。
#                          ⑤ `--selftest` 新增**反例③**：同一份头**只差一个
#                             「共同纪律」段** ⇒ 改前判 PM002（0 报 PM004）、
#                             改后判 PM004（**仍打印**、**不判红**）。
#                          ⚠ **判据口径未动**：PM001 的判定逻辑与判红口径、
#                            散文承诺源（`@return`/`@retval`）、矩阵侧解析器
#                            （`failmatrix.parse_matrix`/`resolve_code`）一律原样。
#==============================================================================
from __future__ import annotations

import argparse
import contextlib
import io
import pathlib
import re
import shutil
import sys

_HERE = pathlib.Path(__file__).resolve().parent
if str(_HERE) not in sys.path:
    sys.path.insert(0, str(_HERE))

import failmatrix as fm            # ← 矩阵解析器的**唯一**来源（只读复用）

# ── 规则号（本工具独立编号空间；用 `PM` 前缀避开 plancheck 的 P0xx）─────────
RULE_PROSE_ONLY = "PM001"     # 散文有、矩阵无：矩阵少承诺 ⇒ 调用方无从知道
RULE_MATRIX_ONLY = "PM002"    # 矩阵有、散文无：散文漏写 ⇒ 只读 @return 会漏码
RULE_NO_PROSE = "PM003"       # 矩阵列了该入口，但头里找不到 @return 散文 ⇒ 无法对账
RULE_PROSPECTIVE = "PM004"    # 矩阵**前瞻性列码**、散文未提（已知约定 ⇒ 非独立缺陷）

# ── 「前瞻性列码」判定（裁定 162 ⑤ / 裁定 156 ⑥）─────────────────────────────
# **裁定 156 ⑥（规则级）**：失败矩阵块**每行**都要前瞻性列 `XF_NOT_IMPLEMENTED`
#   （桩期恒返它；桩换真实现后若不再返回它，也仍会返回「未实现」这一档）⇒ 各头
#   散文**普遍不提**它 ⇒ 逐入口命中「矩阵有·散文无」属**已知约定**，不是逐条缺陷。
# ⚠ **只此一条**是规则级常量：其余「前瞻性列码」**必须逐头**从**该头自己**的
#   「共同纪律」段**解析**出来（见 `_declared_codes`）⇒ **不用全局硬编码码集合**
#   （一个全局集合会把「哪些头声明了什么」抹平 ⇒ 掩盖真实缺口）。
PROSPECTIVE_BY_RULE = {"XF_NOT_IMPLEMENTED": "裁定 156 ⑥"}

# ── 形态常量 ───────────────────────────────────────────────────────────────
DOC_BLOCK_OPEN = "/**"
SLASH_DOC = "///"
TAG_RE = re.compile(r"^@([A-Za-z_][A-Za-z0-9_]*)[ \t]*(.*)$")
# 码记号：全名（`XF_` 前缀）或短名（至少含一个下划线 ⇒ 排除 `OK` 这类单词）
CODE_TOKEN_RE = re.compile(r"\b(?:XF_[A-Z0-9_]+|[A-Z][A-Z0-9]*(?:_[A-Z0-9]+)+)\b")
# 入口声明的识别（用于「文档块之后第一个非空代码行是不是入口声明」）
#
# ⚠ **2026-10-21 修一处误报**（D-10 裁定 127 · 负责人；与 `plancheck` 的 P006
#   误报**同根因**）：原正则会把**函数指针 typedef 的返回类型**当成入口名 ——
#   `typedef XfStatus (*XfCoupledBlockFn)(...)` 里 `XfStatus` 后面紧跟 `(` ⇒
#   被捕获 ⇒ 该 typedef 的文档块被当成「入口 `XfStatus` 的承诺」⇒ 报
#   「PM001：入口 XfStatus 的 @return 承诺 XF_MATH_NO_CONVERGE，但失败矩阵块里
#   没有该入口的行」。但 **`XfStatus` 不是入口**（它是 `Core/Status.h` 的类型，
#   本头并未声明它），**回调 typedef 也不是入口**（它是类型）⇒ 该判红**是假的**。
#   ⇒ **修法 = 排除 `typedef` 行**：本正则的职责是识别**入口声明**，而**入口声明
#   永远不以 `typedef` 开头** ⇒ 排除它**不损失任何真阳性**（`DECL_RE` 在本文件
#   只有 `_entry_after` 一处使用 ⇒ 影响面唯一）。
#   ⇒ ⚠ **这不是放宽判据**（判据只许变严）：改的是**检测器的误报**，不是它要
#   检测的东西 —— 真实的「入口承诺了矩阵里没有的码」**一条仍判红**（正控见
#   `build/prose_pm001_positive_control.sh`）。
DECL_RE = re.compile(
    r"^(?!\s*typedef\b)[ \t]*(?:[A-Za-z_][A-Za-z0-9_]*[ \t]+)+\*?([A-Za-z_][A-Za-z0-9_]*)[ \t]*\(")
CLAUSE_SEP = "；;，,。：:！!？?"
# 否定式措辞：**否定词必须与返回动词相邻** ⇒「参数非法返回」里的「非」不算
# （`非法` 的「法」把动词隔开了）⇒ 不会把「参数非法返回 XF_BAD_PARAM」误读成
# 否定句。⚠ 措辞表是启发式（头注「已知覆盖缺口 ③」）。
NEG_RE = re.compile(
    r"(?:不会|不再|不能|不得|不应|无须|无需|不|非)[ \t]*"
    r"(?:会|再|能|应|得)?[ \t]*"
    r"(?:改写|换写|转写|写|返回|返|产生|列|承诺|给出|报|用|取|带|含|涉及|触及|包含)"
    r"(?:成|出|为)?[ \t]*(?:该)?(?:状态)?码?[ \t]*$")
NEG_NOT_RE = re.compile(r"不是[ \t]*$")
# **非承诺提及**的措辞表：码记号出现在**历史引述**（「原散文写「…」——那是旧事实」）
# 或**对比性提及**（「与构造期的 X 是两件事」）里 ⇒ 那是**复述/区分**，不是
# 「本入口会返该码」的承诺 ⇒ 不计入承诺集。
# ⚠ 措辞表是启发式（头注「已知覆盖缺口 ③」）：漏收 ⇒ 假 PM001；误收 ⇒ 假阴性。
NON_PROMISE_MARKERS = (
    # ── 历史引述（XF 公共头里大量存在「rev-N 订正：原散文写「…」——那是旧事实」）──
    "原散文写", "原散文", "原写", "原句", "原措辞", "原口径", "旧散文",
    "旧事实", "旧措辞", "旧口径", "旧写法", "曾写", "曾承诺", "此前写",
    "先前写", "已撤回", "已订正", "已改为", "现已改",
    # ── 对比性提及（「与 X 是两件事」「X 是另一码」）──
    "是两件事", "是两码", "是另一", "是别的", "另一码", "不是同一",
    "并非同一", "不同于", "区别于", "而非本", "不是本入口", "不是本层",
)


# =============================================================================
# 基础工具
# =============================================================================
def _read_lines(path: pathlib.Path) -> list[str]:
    try:
        return path.read_text(encoding="utf-8").splitlines()
    except (UnicodeDecodeError, OSError):
        return []


def _rel(root: pathlib.Path, path: pathlib.Path) -> str:
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return path.as_posix()


def _strip_markup(text: str) -> str:
    """去掉行内标记（`**` 强调 / `` ` `` 反引号）⇒ 否定式识别不被标记打断。"""
    return text.replace("**", "").replace("`", "").replace("*", "")


def _is_negated(window: str) -> bool:
    """紧邻码记号的窗口文本是否是**否定式**提及（⇒ 不算承诺）。"""
    return bool(NEG_NOT_RE.search(window) or NEG_RE.search(window))


def _is_non_promise(window: str) -> bool:
    """窗口文本是否表明该提及是**历史引述 / 对比性提及**（⇒ 不算承诺）。"""
    return any(m in window for m in NON_PROMISE_MARKERS)


def _join_tag(items: list[tuple[int, str]]) -> tuple[str, list]:
    """把一个标签的多行正文拼成一段文本，并给出「字符 → 行号」的映射。"""
    buf: list = []
    line_of: list = []
    for k, (ln, text) in enumerate(items):
        if k:
            buf.append("\n")
            line_of.append(ln)
        buf.append(text)
        line_of.extend([ln] * len(text))
    return "".join(buf), line_of


def _before_window(text: str, start: int, span: int = 40) -> str:
    """码记号**之前**的窗口：自上一个子句分隔符起，最多 `span` 个字符。"""
    bstart = max((text.rfind(c, 0, start) for c in CLAUSE_SEP)) + 1
    return text[max(bstart, start - span):start]


def _after_window(text: str, end: int, span: int = 40) -> str:
    """码记号**之后**的窗口：到下一个子句分隔符止，最多 `span` 个字符。"""
    ends = [p for p in (text.find(c, end) for c in CLAUSE_SEP) if p >= 0]
    aend = min(ends) if ends else len(text)
    return text[end:min(aend, end + span)]


def _codes_in(msg: str) -> list:
    """从发现项消息里取回码名（用于逐码分布统计；只取全名形态）。"""
    return re.findall(r"`(XF_[A-Z0-9_]+)`", msg)


# =============================================================================
# 「共同纪律」段解析（裁定 162 ⑤：**逐头**、**解析**、**保守**）
# -----------------------------------------------------------------------------
# **为什么要有这一段**：矩阵块里的「共同纪律」段是**全表前提**的声明处
#   （「本表**无 `XF_OVERFLOW`**」「除 `XF_OVERFLOW` 外」「本层**恒返**
#   `XF_NOT_IMPLEMENTED`」……）⇒ 矩阵里**前瞻性列出**、而入口散文**不提**的码，
#   **不是** 328 个独立缺陷，而是**两条已知约定**（裁定 162 ⑤）⇒ 单列 PM004。
#
# ⚠ **逐头判定**（裁定 162 ⑤ 的硬要求）：每个头**用它自己**矩阵块的「共同纪律」
#   声明 ⇒ 解析**本头**的「共同纪律」段 ⇒ **不得**用全局硬编码的码集合。
# ⚠ **保守**（同一裁定的硬要求）：「共同纪律」段里**顺带提到**某个码（例如
#   举例说明别的语义）⇒ **不**算「前瞻性列码」⇒ 该码若落到「矩阵有·散文无」
#   上，**仍留在 PM002 里被报出来**（⇒ 不得掩盖真实缺口）。
#   ⇒ 故本段只收「**明确声明该码与本表的关系**」的措辞（`DECL_PATTERNS`），
#     **纯语义定义**（「`X` = 含义」）**不收**。
# ⚠ **短名/全名都认**：段里的码名经 `fm.resolve_code` 归一到登记表全名后再比较
#   （矩阵行按裁定 156 ① 一律全名，散文与纪律段则可能写短名）。
# =============================================================================
COMMON_DISCIPLINE_MARK = "共同纪律"

# 码记号（**全名或短名**都认 ⇒ 经 `fm.resolve_code` 归一）。
# ⚠ **必须带词边界** `\b`：否则「`XfBackend_Catalog` 的 `XF_OVERFLOW` 是唯一豁免」
#   里的大写首字母 `C` 会被当成码记号（实测踩到 ⇒ Backend.h 漏解析）。
DECL_CODE = r"\b([A-Z][A-Z0-9_]*)\b"

# 「**明确声明为该表前提**」的措辞表：每条 = (正则, 理由)；
# 正则的**捕获组 1** = 被声明的码记号（全名或短名皆可）。
# ⚠ 措辞表是**启发式**（头注「已知覆盖缺口 ③」）：**漏收** ⇒ 该码留在 PM002
#   （多报一条，不漏报）；**误收** ⇒ 掩盖真实缺口 ⇒ 故收得紧、只收「声明该码
#   与本表的关系」的措辞。
DECL_PATTERNS = (
    # 「本表**无 `X`**」⇒ 本层**不出**该码（它是「本表前提」的一种）
    (re.compile(r"本表[^。；\n]{0,12}?无[ \t]*" + DECL_CODE),
     "本表无该码"),
    # 「除 `X` 外」⇒ 本层**出**该码（且是「失败保持出参原值」通则的唯一例外）
    (re.compile(r"除[ \t]*" + DECL_CODE + r"[ \t]*外"),
     "「除该码外」的全表通则"),
    # 「**恒返** `X`」⇒ 本层**恒返**该码（裁定 156 ⑥ 的逐头复述）
    (re.compile(r"恒返[^。；\n]{0,16}?" + DECL_CODE),
     "本层恒返该码"),
    # 「`X` 是**失败码**」⇒ 该码是本表的失败码之一
    (re.compile(DECL_CODE + r"[ \t]*是失败码"),
     "声明该码是失败码"),
    # 「`X`（…）是**唯一被豁免的码**」⇒ 该码是本表**出**的码（出参规则的例外）
    (re.compile(DECL_CODE + r"[^。；\n]{0,24}?是唯一(?:被)?豁免"),
     "该码是唯一豁免的码"),
    # 「**并**补…而**散文漏写**的 `X`」⇒ 该码是**故意**只列在矩阵里的
    (re.compile(r"(?:并补|补)[^。；\n]{0,48}?散文漏写的[ \t]*" + DECL_CODE),
     "纪律段声明该码是散文漏写、矩阵故意列的"),
)
# 「⚠ **本层当前不可达**：`A` / `B`」⇒ 这几个码**保留**在表里以备落地
# （明确的前瞻性声明）⇒ 整串枚举都算声明
DECL_UNREACHABLE_RE = re.compile(
    r"本层当前不可达[ \t]*[：:]?[ \t]*"
    r"((?:" + DECL_CODE + r"[ \t]*/[ \t]*)*" + DECL_CODE + r")")
DECL_UNREACHABLE_WHY = "本层当前不可达（保留以备落地）"


def _common_discipline(lines: list[str], after_line: int) -> tuple[str, int] | None:
    """找矩阵块**之后**的「共同纪律」段 ⇒ (段文本, 段首行号)；找不到 ⇒ None。

    ⚠ **逐头定位**：用的是**该头自己**矩阵块之后的「共同纪律」段 ⇒ 不用全局
      硬编码的「哪些码是前瞻性」集合（裁定 162 ⑤）。
    ⚠ 形态：XF 的「共同纪律」段既可能与矩阵表**同块**（`Form/Assembly.h` 等），
      也可能在其后的**另一块**（`Linalg/Eigen.h` 等）⇒ 两种都认。
    ⚠ 段末：以该注释块的闭合为界（`/* … */` ⇒ 下一个 `*/`；`///` ⇒ 该行组末）
      ⇒ **不会**把块外的散文吃进来（那会把无关的码读成「声明」）。
    """
    n = len(lines)
    i = max(0, after_line - 1)          # 从锚点行起找
    while i < n and COMMON_DISCIPLINE_MARK not in lines[i]:
        i += 1
    if i >= n:
        return None
    start = i
    if lines[start].strip().startswith(SLASH_DOC):
        end = start
        while end + 1 < n and \
                lines[end + 1].strip().startswith(SLASH_DOC) and \
                not lines[end + 1].strip().startswith(SLASH_DOC + "<"):
            end += 1
    else:
        end = start
        while end < n and "*/" not in lines[end]:
            if end > start and lines[end].strip().startswith("/*"):
                break                   # 另一个块开始 ⇒ 段止于此
            end += 1
    seg = "\n".join(_strip_markup(lines[k]) for k in range(start, end + 1))
    return seg, start + 1


def _declared_codes(seg: str, ctx: set, known: set, archived: set) -> dict:
    """从「共同纪律」段抽出「**明确声明为该表前提**」的码 ⇒ {全名: 理由}。

    ⚠ **保守**：只收 `DECL_PATTERNS` / `DECL_UNREACHABLE_RE` 命中的措辞 ⇒
      「顺带提到」「纯语义定义」的码**不算**声明 ⇒ 它们若落到「矩阵有·散文无」
      上，**仍留在 PM002**（⇒ 不得掩盖真实缺口）。
    ⚠ 码名一律经 `fm.resolve_code` 归一（短名/全名都认）⇒ 悬空/歧义码丢弃
      （那是 `failmatrix.py` 的 F001/F002 判红范围，本门禁不重复报）。
    """
    out: dict = {}
    for rx, why in DECL_PATTERNS:
        for m in rx.finditer(seg):
            code, info, _c = fm.resolve_code(m.group(1), ctx, known, archived)
            if not code or info == "ambiguous" or code == "XF_OK":
                continue
            out.setdefault(code, why)
    for m in DECL_UNREACHABLE_RE.finditer(seg):
        for tok in re.findall(r"\b[A-Z][A-Z0-9_]*\b", m.group(1)):
            code, info, _c = fm.resolve_code(tok, ctx, known, archived)
            if not code or info == "ambiguous" or code == "XF_OK":
                continue
            out.setdefault(code, DECL_UNREACHABLE_WHY)
    return out


# =============================================================================
# 散文侧抽取（**本文件自写**：只针对 `@return` 散文，与矩阵解析无关）
# -----------------------------------------------------------------------------
# 分工说明：`failmatrix.py` 的解析器负责**矩阵块**（块定位 / 表行 / 码列）与
# **码名归一**（短名/全名、登记表、就地定义码）。它**不**解析 Doxygen 散文
# （其头注 ④ 明写「不查逐入口 `@return` 与汇总表是否一致」）⇒ 故散文抽取器
# 在本文件内自写，两者**不冲突**、不重复。
# =============================================================================
def _doc_blocks(lines: list[str]) -> list[tuple[int, int, list[tuple[int, str]]]]:
    """抽出头里的文档块：[(块首行号, 块末后的行号, [(行号, 文本)])]。

    支持两种形态：① `/** … */` 块；② 连续的 `///` 行组。
    ⚠ `///<` 是**尾注**（结构体字段说明），不是文档块 ⇒ 不算。
    """
    out: list = []
    i = 0
    n = len(lines)
    while i < n:
        s = lines[i].strip()
        if s.startswith(SLASH_DOC) and not s.startswith(SLASH_DOC + "<"):
            body: list = []
            j = i
            while j < n:
                t = lines[j].strip()
                if not (t.startswith(SLASH_DOC) and not t.startswith(SLASH_DOC + "<")):
                    break
                body.append((j + 1, t[len(SLASH_DOC):]))
                j += 1
            out.append((i + 1, j, body))
            i = j
            continue
        if DOC_BLOCK_OPEN in lines[i]:
            body = []
            j = i
            while j < n:
                raw = lines[j]
                inner = raw.split(DOC_BLOCK_OPEN, 1)[1] if j == i else raw
                if "*/" in inner:
                    inner = inner.split("*/", 1)[0]
                    body.append((j + 1, inner))
                    j += 1
                    break
                body.append((j + 1, inner))
                j += 1
            out.append((i + 1, j, body))
            i = j
            continue
        i += 1
    return out


def _tags(body: list[tuple[int, str]]) -> list[tuple[str, list[tuple[int, str]]]]:
    """把文档块拆成标签：[(标签名, [(行号, 文本)])]（续行归入上一个标签）。"""
    tags: list = []
    cur_name = ""
    cur: list = []
    for ln, text in body:
        s = text.strip()
        if s.startswith("*"):
            s = s[1:].strip()
        m = TAG_RE.match(s)
        if m:
            if cur_name:
                tags.append((cur_name, cur))
            cur_name = m.group(1)
            cur = [(ln, m.group(2).strip())]
        elif cur_name:
            cur.append((ln, s))
    if cur_name:
        tags.append((cur_name, cur))
    return tags


def _entry_after(lines: list[str], after: int) -> tuple[str, int] | None:
    """文档块之后第一个非空代码行若是函数声明 ⇒ 返回 (入口名, 声明行号)。"""
    j = after
    n = len(lines)
    while j < n and j < after + 6:
        s = lines[j].strip()
        j += 1
        if not s or s.startswith("//") or s.startswith("/*") or s.startswith("*"):
            continue
        m = DECL_RE.match(s)
        if m and fm.ENTRY_RE.match(m.group(1)):
            return m.group(1), j
        return None
    return None


def _prose_of(lines: list[str], ctx: set, known: set,
              archived: set) -> tuple:
    """抽散文层的承诺集：({入口名: {"promised": {码: (标签, 行号, 记号)},
                                       "negated": {码: (标签, 行号, 记号)},
                                       "has_return": bool}},
                        {"negated": n, "quoted": n})。

    ⚠ **只有 `@return` / `@retval` 算承诺**（D-10 裁定 155 ⑨ / 裁定 156 ⑤）⇒
      `@note` / `@warning` 一律不抽（否则「不收敛仍返回已收敛的那部分」这类
      行为描述会被读成状态码承诺 ⇒ 假红）。
    ⚠ **两类提及不算承诺**（计入「非承诺提及」计数，**消音不消迹**）：
      ① 否定式（「不返 X」）；② 历史引述 / 对比性提及（「原散文写「X」——
      那是旧事实」「与 X 是两件事」）⇒ 否则**已订正**的旧措辞会被读成承诺。
    """
    out: dict = {}
    stats = {"negated": 0, "quoted": 0}
    for _start, end, body in _doc_blocks(lines):
        ent = _entry_after(lines, end)
        if ent is None:
            continue
        name = ent[0]
        promised: dict = {}
        negated: dict = {}
        has_return = False
        for tag, items in _tags(body):
            if tag not in ("return", "retval"):
                continue
            has_return = True
            text, line_of = _join_tag(items)
            for m in CODE_TOKEN_RE.finditer(text):
                start, stop = m.span()
                tok = m.group(0)
                code, info, _c = fm.resolve_code(tok, ctx, known, archived)
                if not code or info == "ambiguous" or code == "XF_OK":
                    continue        # 成功码不是失败码；悬空/歧义码归 failmatrix
                ln = line_of[start] if start < len(line_of) else 0
                before = _strip_markup(_before_window(text, start))
                after = _strip_markup(_after_window(text, stop))
                if _is_negated(before):
                    negated.setdefault(code, (tag, ln, tok))
                    stats["negated"] += 1
                    continue
                if _is_non_promise(before + " " + after):
                    stats["quoted"] += 1
                    continue
                promised.setdefault(code, (tag, ln, tok))
        cur = out.get(name)
        if cur is None:
            out[name] = {"promised": promised, "negated": negated,
                         "has_return": has_return}
        else:
            cur["has_return"] = cur["has_return"] or has_return
            for k, v in promised.items():
                cur["promised"].setdefault(k, v)
            for k, v in negated.items():
                cur["negated"].setdefault(k, v)
    return out, stats


# =============================================================================
# 主体：逐入口对账
# =============================================================================
def _collect_prose_findings(root: pathlib.Path, headers: list,
                            known: set, archived: set) -> tuple:
    """逐头逐入口对账 ⇒ (发现项, 含矩阵块的头数, 实际对账的入口数)。

    ⚠ **矩阵侧一律走 `failmatrix.parse_matrix` / `failmatrix.resolve_code`**
      （本项目踩过「自己另写一个解析器 ⇒ 同样的坑再踩一次」的坑：块锚点对措辞
      不敏感的 rev4 修复就在那个解析器里）⇒ 本函数**不**另写矩阵定位逻辑。
    """
    findings: list = []
    matrix_heads = 0
    compared = 0
    ignored = {"negated": 0, "quoted": 0}
    decl_heads = 0
    for h in headers:
        rel = _rel(root, h)
        lines = _read_lines(h)
        rows, _orphans, block_line = fm.parse_matrix(lines)
        if not rows:
            continue                     # 无失败矩阵块的头本门禁不覆盖
        matrix_heads += 1
        ctx = set(fm.XF_NAME_RE.findall("\n".join(lines)))
        # ── 「前瞻性列码」集合（**逐头**：裁定 156 ⑥ ∪ **该头自己**的「共同纪律」
        #    段声明）⇒ 不用全局硬编码的码集合（裁定 162 ⑤）。
        prospective: dict = dict(PROSPECTIVE_BY_RULE)
        seg = _common_discipline(lines, block_line)
        if seg:
            declared = _declared_codes(seg[0], ctx, known, archived)
            if declared:
                decl_heads += 1
            prospective.update(declared)
        # ── 矩阵侧：逐入口的码集合（解析不出的码不参与对账 ⇒ 不产生假 PM002）
        matrix_map: dict = {}
        for row in rows:
            codes: dict = {}
            for tok, ln in row.codes:
                code, info, _c = fm.resolve_code(tok, ctx, known, archived)
                if not code or info == "ambiguous":
                    continue              # 悬空/歧义码归 failmatrix 的 F001/F002
                codes[code] = (tok, ln)
            matrix_map[row.entry] = codes
        # ── 散文侧
        prose, stats = _prose_of(lines, ctx, known, archived)
        for key in ("negated", "quoted"):
            ignored[key] += stats[key]
        for entry in sorted(set(matrix_map) | set(prose)):
            mcodes = matrix_map.get(entry)
            p = prose.get(entry)
            promised = p["promised"] if p else {}
            negated = p["negated"] if p else {}
            if mcodes is None:
                # 散文有承诺、但失败矩阵块里**没有该入口的行**
                for code in sorted(promised):
                    tag, ln, _tok = promised[code]
                    findings.append(fm.Finding(
                        rel, ln, RULE_PROSE_ONLY,
                        f"入口 `{entry}` 的 `@{tag}` 承诺 `{code}`，但失败矩阵块"
                        f"里**没有该入口的行** ⇒ 调用方无从知道会收到该码",
                        "warn"))
                continue
            if p is None or not p["has_return"]:
                findings.append(fm.Finding(
                    rel, block_line, RULE_NO_PROSE,
                    f"失败矩阵块列了入口 `{entry}`，但本头**找不到它的 `@return` "
                    f"散文** ⇒ 本门禁无法对账该入口", "warn"))
                continue
            compared += 1
            # ① 散文有、矩阵无
            for code in sorted(promised):
                if code in mcodes:
                    continue
                tag, ln, _tok = promised[code]
                findings.append(fm.Finding(
                    rel, ln, RULE_PROSE_ONLY,
                    f"入口 `{entry}` 的 `@{tag}` 承诺 `{code}`，但失败矩阵该行"
                    f"**未列**该码 ⇒ 调用方无从知道会收到该码", "warn"))
            # ② 矩阵有、散文无
            for code in sorted(mcodes):
                if code in promised:
                    continue
                _tok, ln = mcodes[code]
                if code in negated:
                    # 散文**明确说不返**该码 ⇒ 两层直接矛盾（真缺陷）
                    # ⇒ **优先于** PM004（矛盾不是「已知约定」）
                    msg = (f"失败矩阵该行列了 `{code}`，而散文的 `@return`/"
                           f"`@retval` **明确说不返该码** ⇒ 两层直接矛盾")
                elif code in prospective:
                    # ── PM004：矩阵**前瞻性列码**、散文未提（已知约定 ⇒ 非缺陷）
                    why = prospective[code]
                    msg = (f"失败矩阵该行列了 `{code}`，但该头矩阵块的"
                           f"「共同纪律」段（{why}）**已声明**该码 ⇒ 属"
                           f"**前瞻性列码**的已知约定，散文不提它**不是**独立"
                           f"缺陷（PM004：照常打印、**不判红**）")
                    findings.append(fm.Finding(rel, ln, RULE_PROSPECTIVE,
                                               msg, "warn"))
                    continue
                else:
                    msg = (f"失败矩阵该行列了 `{code}`，但散文的 `@return`/"
                           f"`@retval` **没有提到**该码 ⇒ 只读 `@return` 的"
                           f"调用方会漏掉它")
                findings.append(fm.Finding(rel, ln, RULE_MATRIX_ONLY, msg, "warn"))
    return findings, matrix_heads, compared, ignored, decl_heads


def analyze(root: pathlib.Path) -> dict:
    """扫整棵树：解析登记表 → 逐头解析矩阵 → 抽散文 → 双向对账。"""
    inc = root / "include" / "XF"
    headers: list = []
    if inc.is_dir():
        headers = sorted(p for p in inc.rglob("*.h") if p.is_file())
    status = root / fm.STATUS_REL
    if not status.is_file() or not headers:
        raise SystemExit(2)
    reg = fm.parse_registry(status)
    if not reg.codes:
        raise SystemExit(2)
    local: dict = {}
    for h in headers:
        local.update(fm.parse_local_codes(h, reg))
    known = set(reg.codes) | set(local)
    findings, matrix_heads, compared, ignored, decl_heads = _collect_prose_findings(
        root, headers, known, set(reg.codes))
    return {"findings": findings, "headers": len(headers),
            "matrix_heads": matrix_heads, "compared": compared,
            "registry": len(reg.codes), "ignored": ignored,
            "decl_heads": decl_heads}


def run(root: pathlib.Path, strict: bool = False) -> tuple:
    """主体：分析 → 打印（逐条）→ 汇总 → 退出码。"""
    res = analyze(root)
    findings = res["findings"]
    for fd in findings:
        print(f"  {fd}")
    n: dict = {}
    for fd in findings:
        n[fd.rule] = n.get(fd.rule, 0) + 1
    # 汇总：**四类分别给条数**（PM001 / PM002 / PM003 / PM004）⇒ 分类口径
    # 一眼可见（裁定 162 ⑤）。⚠ **消音不消迹**：PM004 照常逐条打印。
    tally = "、".join(f"{r} {n.get(r, 0)}" for r in
                      (RULE_PROSE_ONLY, RULE_MATRIX_ONLY, RULE_NO_PROSE,
                       RULE_PROSPECTIVE))
    # 逐码分布（**不消音、不折叠** ⇒ 逐条发现项仍全部打印）：存量差异里有
    # **系统性**的一类（裁定 156 ⑥「矩阵块一律每行列 `XF_NOT_IMPLEMENTED`」
    # ⇒ 散文不提它 ⇒ 逐入口命中）⇒ 分布行让负责人一眼分得清「系统性」
    # 与「零散的」差异，而不必逐行数。
    by_code: dict = {}
    for fd in findings:
        for code in _codes_in(fd.msg):
            by_code[code] = by_code.get(code, 0) + 1
    dist = "、".join(f"`{c}` {by_code[c]}" for c in
                     sorted(by_code, key=lambda c: (-by_code[c], c))) or "0"
    print(f"prose_matrix_check: 扫描 {res['headers']} 个公共头"
          f"（{res['matrix_heads']} 个含失败矩阵块 / "
          f"{res['headers'] - res['matrix_heads']} 个无块，本门禁不覆盖）"
          f" / 对账 {res['compared']} 个入口 / 状态码登记表 {res['registry']} 码")
    print(f"prose_matrix_check: 发现 {len(findings)} 处差异（{tally}）")
    print(f"prose_matrix_check: 逐码分布 {dist}")
    # 逐类逐码分布（PM002 / PM004 的分界是本次分类口径的**核心证据**：
    # 「哪些码从 PM002 移到了 PM004」一眼可见 ⇒ 证明**没有放宽判据**、
    # 只是把**已知约定**单列出来）。
    for rule in (RULE_PROSE_ONLY, RULE_MATRIX_ONLY, RULE_NO_PROSE,
                 RULE_PROSPECTIVE):
        sub: dict = {}
        for fd in findings:
            if fd.rule != rule:
                continue
            for code in _codes_in(fd.msg):
                sub[code] = sub.get(code, 0) + 1
        if not sub:
            continue
        print(f"prose_matrix_check: {rule} 逐码分布 "
              + "、".join(f"`{c}` {sub[c]}" for c in
                          sorted(sub, key=lambda c: (-sub[c], c))))
    print(f"prose_matrix_check: 「共同纪律」段解析到声明的头 {res['decl_heads']} 个"
          f"（**逐头**判定 ⇒ 不用全局硬编码码集合；裁定 156 ⑥ 的 "
          f"`XF_NOT_IMPLEMENTED` 另计）")
    ignored = res["ignored"]
    print(f"prose_matrix_check: 散文里的**非承诺提及** {ignored['negated'] + ignored['quoted']}"
          f" 处（否定式 {ignored['negated']} / 历史引述·对比性 {ignored['quoted']}）"
          f" ⇒ 未计入承诺集（消音不消迹：计数在此，措辞表在文件内可查可改）")
    # ⚠ **判红口径（裁定 162 ⑤）**：**只有 PM001 判红**（散文承诺了而矩阵未列
    #   ⇒ 真实契约缺口）；PM002 / PM003 / PM004 **只报不判红**。
    red = [fd for fd in findings if fd.rule == RULE_PROSE_ONLY]
    if strict and red:
        print(f"  ⚠ `--strict`：**{len(red)} 处 {RULE_PROSE_ONLY}**"
              f"（散文承诺了而矩阵未列 ⇒ 真实契约缺口）判红")
    code = 1 if (strict and red) else 0
    return code, res


# =============================================================================
# 自测：反例样本（`--selftest`）
# -----------------------------------------------------------------------------
# 夹具**只落 `build/`**（已 gitignore），**绝不写进 `include/`**；跑完即删。
# 反例覆盖**双向**：① 散文有·矩阵无；② 矩阵有·散文无；③ **前瞻性列码**
# （矩阵块「共同纪律」段声明了某码、该码在矩阵行里、散文不提 ⇒ PM004：
# 照常打印、**不判红**）；外加一个**一致**的对照头（必须**不被**报出来，
# 且散文用**短名**、矩阵用**全名**⇒ 顺带验证「短名/全名归一」这条要求）。
# =============================================================================
SELFTEST_STATUS = """/*==== 自测样本：状态码登记表 ====*/
#ifndef XF_CORE_STATUS_H
#define XF_CORE_STATUS_H
#define XF_SEG_CORE   0x0000
#define XF_MAKE_STATUS(seg, no) ((seg) << 16 | (no))
#define XF_OK                (0)
#define XF_BAD_PARAM         XF_MAKE_STATUS(XF_SEG_CORE, 1)
#define XF_OVERFLOW          XF_MAKE_STATUS(XF_SEG_CORE, 2)
#endif
"""

# 一致的散文（短名与全名都算承诺 ⇒ 归一到同一全名）
PROSE_CONSISTENT = "XF_OK；参数非法返回 XF_BAD_PARAM。"
# 反例①的散文：多承诺一个 `XF_OVERFLOW`（矩阵里没有 ⇒ 散文有·矩阵无）
PROSE_EXTRA = "XF_OK；参数非法返回 XF_BAD_PARAM；分配失败返回 XF_OVERFLOW。"

# 反例③（**前瞻性列码**）用的散文：**不提** `XF_OVERFLOW`（矩阵行里列了它）
PROSE_OMITS_OVERFLOW = "XF_OK；参数非法返回 XF_BAD_PARAM。"
# 反例③用的「共同纪律」段：**明确声明** `XF_OVERFLOW` 是本表的码
# （「除该码外，一切失败保持出参原值」⇒ 该码是本表**出**的码）
# ⇒ 该码在矩阵里、散文不提时属**已知约定** ⇒ 应判 PM004（**不判红**）。
DISCIPLINE_DECLARES_OVERFLOW = """
 *
 *  共同纪律（对全表成立）：
 *  · 除 `XF_OVERFLOW` 外，一切失败**保持出参原值**（`00 篇 §1.3`）。"""


def _fixture_header(entry: str, matrix_codes: str, prose: str,
                    discipline: str = "") -> str:
    """造一份含失败矩阵块的夹具头（矩阵块形态照 XF 公共头的写法）。

    ⚠ `discipline`：可选的「共同纪律」段（**表后、同块内**）⇒ 用来造
      「前瞻性列码」的反例（该段声明的码 ⇒ PM004）。
    """
    return f"""/*==== 自测样本：散文 ↔ 失败矩阵 ====*/
#ifndef XF_LINALG_SELFTEST_H
#define XF_LINALG_SELFTEST_H
#include "XF/Core/Status.h"
/* ---------------------------------------------------------------------------
 *  入口失败矩阵
 *
 *   入口              失败状态码            出参
 *   ---------------- ---------------------- --------
 *   {entry:<17} {matrix_codes:<23} 保持原值
 *   ---------------- ---------------------- --------{discipline}
 * ------------------------------------------------------------------------- */
/**
 * @brief 自测入口。
 * @param[in] arena 作用域 Arena。
 * @return {prose}
 */
XfStatus {entry}(XfArena* arena);
#endif
"""


def _write_tree(base: pathlib.Path, status: str, headers: dict) -> pathlib.Path:
    """在 `build/` 下造一份夹具树（**不落进 `include/`**）。"""
    inc = base / "include" / "XF" / "Core"
    lin = base / "include" / "XF" / "Linalg"
    inc.mkdir(parents=True, exist_ok=True)
    lin.mkdir(parents=True, exist_ok=True)
    (inc / "Status.h").write_text(status, encoding="utf-8")
    for name, text in headers.items():
        (lin / name).write_text(text, encoding="utf-8")
    return base


def _count(res: dict, name: str) -> int:
    return sum(1 for fd in res["findings"] if name in fd.path)


def _capture(root: pathlib.Path) -> str:
    """跑一次并抓取 stdout（用于幂等性比对）。"""
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        run(root)
    return buf.getvalue()


def selftest(root: pathlib.Path) -> int:
    """跑一遍**反例**：两个方向的缺口必须被抓到；一致的头必须**不被**抓到。"""
    ok = True
    base = root / "build" / "prose_matrix_check_selftest"
    try:
        bad = _write_tree(base / "bad", SELFTEST_STATUS, {
            "ProseOnly.h": _fixture_header("XfProseOnly_Run", "XF_BAD_PARAM",
                                          PROSE_EXTRA),
            "MatrixOnly.h": _fixture_header("XfMatrixOnly_Run",
                                            "XF_BAD_PARAM / XF_OVERFLOW",
                                            PROSE_CONSISTENT),
            "Control.h": _fixture_header("XfControl_Run", "XF_BAD_PARAM",
                                         "XF_OK；参数非法返回 BAD_PARAM。"),
        })
        good = _write_tree(base / "good", SELFTEST_STATUS, {
            "ProseOnly.h": _fixture_header("XfProseOnly_Run", "XF_BAD_PARAM",
                                          PROSE_CONSISTENT),
            "MatrixOnly.h": _fixture_header("XfMatrixOnly_Run", "XF_BAD_PARAM",
                                            PROSE_CONSISTENT),
            "Control.h": _fixture_header("XfControl_Run", "XF_BAD_PARAM",
                                         "XF_OK；参数非法返回 BAD_PARAM。"),
        })
        # ── 反例③（**前瞻性列码**）：同一份头，**只差一个「共同纪律」段**
        #   ⇒ 改前（无声明）判 PM002（0 报 PM004）/ 改后（有声明）判 PM004
        #   （**仍打印**、**不判红**）⇒ 直接证明「分类口径」而不是「放宽判据」。
        pm002 = _write_tree(base / "pm002", SELFTEST_STATUS, {
            "Prospective.h": _fixture_header(
                "XfProspective_Run", "XF_BAD_PARAM / XF_OVERFLOW",
                PROSE_OMITS_OVERFLOW),
        })
        pm004 = _write_tree(base / "pm004", SELFTEST_STATUS, {
            "Prospective.h": _fixture_header(
                "XfProspective_Run", "XF_BAD_PARAM / XF_OVERFLOW",
                PROSE_OMITS_OVERFLOW, DISCIPLINE_DECLARES_OVERFLOW),
        })

        print("prose_matrix_check --selftest: 夹具树（build/ 下，跑完即删）")
        code_bad, res_bad = run(bad)
        code_good, res_good = run(good)
        code_pm002, res_pm002 = run(pm002)
        code_pm004, res_pm004 = run(pm004)

        n1_before = _count(res_good, "ProseOnly.h")
        n1_after = _count(res_bad, "ProseOnly.h")
        n2_before = _count(res_good, "MatrixOnly.h")
        n2_after = _count(res_bad, "MatrixOnly.h")
        n3_before = _count(res_good, "Control.h")
        n3_after = _count(res_bad, "Control.h")
        print(f"prose_matrix_check --selftest: 反例①（散文有·矩阵无）"
              f"改前 {n1_before} 报 / 改后 {n1_after} 报")
        print(f"prose_matrix_check --selftest: 反例②（矩阵有·散文无）"
              f"改前 {n2_before} 报 / 改后 {n2_after} 报")
        print(f"prose_matrix_check --selftest: 对照头（散文↔矩阵一致）"
              f"改前 {n3_before} 报 / 改后 {n3_after} 报")
        # 反例③的逐类计数
        r3_before = [fd for fd in res_pm002["findings"] if "Prospective.h" in fd.path]
        r3_after = [fd for fd in res_pm004["findings"] if "Prospective.h" in fd.path]
        b3_002 = sum(1 for fd in r3_before if fd.rule == RULE_MATRIX_ONLY)
        b3_004 = sum(1 for fd in r3_before if fd.rule == RULE_PROSPECTIVE)
        a3_002 = sum(1 for fd in r3_after if fd.rule == RULE_MATRIX_ONLY)
        a3_004 = sum(1 for fd in r3_after if fd.rule == RULE_PROSPECTIVE)
        print(f"prose_matrix_check --selftest: 反例③（前瞻性列码：共同纪律段"
              f"声明了 `XF_OVERFLOW`、该码在矩阵行里、散文不提）"
              f"改前（无声明）{RULE_MATRIX_ONLY} {b3_002} 报 / "
              f"{RULE_PROSPECTIVE} {b3_004} 报 ⇒ 改后（有声明）"
              f"{RULE_MATRIX_ONLY} {a3_002} 报 / {RULE_PROSPECTIVE} {a3_004} 报")

        rules1 = {fd.rule for fd in res_bad["findings"] if "ProseOnly.h" in fd.path}
        rules2 = {fd.rule for fd in res_bad["findings"] if "MatrixOnly.h" in fd.path}
        if not rules1 or RULE_PROSE_ONLY not in rules1:
            print(f"  ✘ 反例①未触发 {RULE_PROSE_ONLY}（散文有·矩阵无）"
                  f" —— 该规则视为**未验证**", file=sys.stderr)
            ok = False
        if not rules2 or RULE_MATRIX_ONLY not in rules2:
            print(f"  ✘ 反例②未触发 {RULE_MATRIX_ONLY}（矩阵有·散文无）"
                  f" —— 该规则视为**未验证**", file=sys.stderr)
            ok = False
        if n3_after or n3_before:
            print("  ✘ 对照头被误报（规则不是「永远红」）", file=sys.stderr)
            ok = False
        if len(res_good["findings"]):
            print("  ✘ 改前（一致）树被误报（反例不咬人）", file=sys.stderr)
            ok = False
        if code_bad != 0:
            print("  ✘ 反例树默认判红（应当「只报不判红」）", file=sys.stderr)
            ok = False
        code_strict, _ = run(bad, strict=True)
        print(f"prose_matrix_check --selftest: 反例树加 `--strict` 退出码 "
              f"{code_strict}（应非 0：发现项不得被吞掉）")
        if code_strict == 0:
            print("  ✘ `--strict` 未让发现项判红 ⇒ 发现项被吞掉了", file=sys.stderr)
            ok = False
        # ── 反例③的判据（裁定 162 ⑤）：
        #   ① **无声明** ⇒ 判 PM002（**不得**被算成前瞻性 ⇒ 保守口径）
        #   ② **有声明** ⇒ 判 PM004（**不得**留在 PM002）
        #   ③ PM004 **仍被打印**（消音不消迹）
        #   ④ PM004 **不判红**（`--strict` 退出码仍为 0）
        if b3_002 != 1 or b3_004 != 0:
            print(f"  ✘ 反例③改前口径错：期望 {RULE_MATRIX_ONLY} 1 报 / "
                  f"{RULE_PROSPECTIVE} 0 报，实得 {RULE_MATRIX_ONLY} {b3_002} 报 / "
                  f"{RULE_PROSPECTIVE} {b3_004} 报", file=sys.stderr)
            ok = False
        if a3_004 != 1 or a3_002 != 0:
            print(f"  ✘ 反例③改后口径错：期望 {RULE_PROSPECTIVE} 1 报 / "
                  f"{RULE_MATRIX_ONLY} 0 报，实得 {RULE_PROSPECTIVE} {a3_004} 报 / "
                  f"{RULE_MATRIX_ONLY} {a3_002} 报", file=sys.stderr)
            ok = False
        if RULE_PROSPECTIVE not in _capture(pm004):
            print(f"  ✘ {RULE_PROSPECTIVE} 未被打印（消音不消迹破了）",
                  file=sys.stderr)
            ok = False
        code_pm004_strict, _ = run(pm004, strict=True)
        print(f"prose_matrix_check --selftest: 反例③（有声明）加 `--strict` "
              f"退出码 {code_pm004_strict}（应 0：{RULE_PROSPECTIVE} 不判红）")
        if code_pm004_strict != 0:
            print(f"  ✘ {RULE_PROSPECTIVE} 判红了（裁定 162 ⑤：只有 "
                  f"{RULE_PROSE_ONLY} 判红）", file=sys.stderr)
            ok = False
        code_pm002_strict, _ = run(pm002, strict=True)
        print(f"prose_matrix_check --selftest: 反例③（无声明·仅 "
              f"{RULE_MATRIX_ONLY}）加 `--strict` 退出码 {code_pm002_strict}"
              f"（应 0：只有 {RULE_PROSE_ONLY} 判红）")
        if code_pm002_strict != 0:
            print(f"  ✘ {RULE_MATRIX_ONLY} 判红了（裁定 162 ⑤：只有 "
                  f"{RULE_PROSE_ONLY} 判红）", file=sys.stderr)
            ok = False
        if code_pm002 != 0 or code_pm004 != 0:
            print("  ✘ 反例③树默认判红（应当「只报不判红」）", file=sys.stderr)
            ok = False

        # 幂等：同一棵树跑两次，输出必须逐字节相同
        if _capture(bad) != _capture(bad):
            print("  ✘ 两次运行输出不一致（幂等性破）", file=sys.stderr)
            ok = False
        else:
            print("prose_matrix_check --selftest: 幂等性（两次运行输出逐字节相同）通过")

        # 「基数为 0 ⇒ 判红」的自证（假绿纪律）
        empty = base / "empty"
        (empty / "include" / "XF").mkdir(parents=True, exist_ok=True)
        try:
            run(empty)
            print("  ✘ 公共头基数为 0 却未判红", file=sys.stderr)
            ok = False
        except SystemExit as exc:
            print(f"prose_matrix_check --selftest: 公共头基数为 0 ⇒ 退出码 "
                  f"{exc.code}（应非 0：扫了 0 个公共头不是「通过」）")
            if not exc.code:
                ok = False
    finally:
        shutil.rmtree(base, ignore_errors=True)

    print(f"prose_matrix_check --selftest: {'通过' if ok else '失败'}"
          f"（每条规则都有能触发它的反例）")
    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser(
        description="XF G14-DOC-LAYER：散文 ↔ 失败矩阵 逐入口对账门禁")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--strict", action="store_true",
                    help="把 PM001（散文承诺了而矩阵未列）按判红处理"
                         "（默认只报不判红；PM002/PM003/PM004 不判红）")
    ap.add_argument("--selftest", action="store_true",
                    help="跑反例自测：两个方向的缺口必须被抓到（夹具只落 build/）")
    args = ap.parse_args()
    root = pathlib.Path(args.root).resolve()
    if args.selftest:
        return selftest(root)
    code, _ = run(root, args.strict)
    return code


if __name__ == "__main__":
    sys.exit(main())
