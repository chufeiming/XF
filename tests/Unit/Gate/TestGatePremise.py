#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestGatePremise.py
#  模块:   tests / Unit / Gate（门禁前提守卫反例测试集）
#  职责:   G3/G4/G10/G12 四道门禁的**「前提缺失 ⇒ 显式判红」**守卫反例自测：
#          证明每个工具在**判据前提消失时**真的会判红，而不是「什么都没扫到
#          ⇒ 一切正常」（XF 最在意的那类**假绿**，`24 篇 §8`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **本单由来**：独立复现发现——把 `include/` 整个搬走（公共头目录路径失效）
#      ⇒ `lint` / `plancheck` / `unimplscan` 三道门禁**扫描量缩水但退出码仍为 0**
#      （228→159 / 199→130 / 448→0），`deadopts` 把 `src/` 搬走 ⇒ 23 条登记项
#      静默消失且退出码仍为 0。⇒ 形态与 `tools/failmatrix.py` 的「到期判据」
#      同族：**判据失能（不判红）+ 显式提示 + 可机读计数**。
#
#      **判别量**：本套件**不用退出码单独作判据**（`--strict` 等模式下退出码会
#      因无关原因恒为 1）⇒ 改用**可机读计数器**：三个工具输出里的
#      「前提缺失 N 处」，`deadopts` 的**退出码 2**（该文件既有约定：2 = 门禁不可用）。
#
#      **量具自检先行**：§2 的 `SelfCheck` 先拿**已知答案**（含**阴性对照**）
#      验证本套件自己的探测函数，确认它「该报的报、不该报的不报」之后，
#      §3 的实测结论才可采信（XF 纪律：**报红先怀疑量具**）。
#
#      **沙箱落系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库。
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（pathlib/re/shutil/subprocess/sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 每道门禁至少一条「前提缺失 ⇒ 判红」的反例 + 一条**不该报**的阴性对照
#          ③ 量具先自检（含阴性对照）再下结论
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（四道门禁的前提守卫反例 + 阴性对照 + 量具自检）
#===============================================================================
from __future__ import annotations

import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

REPO = pathlib.Path(__file__).resolve().parents[3]
TOOLS = REPO / "tools"

# ── 最小夹具：一份「四道门禁的前提都齐」的树 ────────────────────────────────
# ⚠ 夹具必须**零发现**：阴性对照要证明的是「前提齐全 ⇒ 不因前提缺失而判红」，
#   若夹具本身带违规，退出码就分不清是「违规」还是「前提缺失」⇒ 用计数器判据。
#
# ⚠ 各工具的前提不同，故夹具要同时满足四者：
#   lint / plancheck ⇒ `include/` `src/` `tests/` `tools/` 四个扫描根都在；
#   unimplscan       ⇒ 公共头入口 > 0、非桩实现 > 0、测试目标 > 0、ctest 用例 > 0；
#   deadopts         ⇒ 公共头 > 0、公共结构体 > 0、`src/` 非桩实现 > 0。
FIXTURE_HEADER = """/**
 * @brief 演示用的最小公共头（门禁前提守卫反例测试夹具）。
 */
#ifndef XF_DEMO_H
#define XF_DEMO_H

/**
 * @brief 演示选项结构体。
 */
typedef struct XfDemoOpts {
    int32_t alpha;  ///< 选项：被实现层读取 ⇒ 不构成死选项
} XfDemoOpts;

/**
 * @brief 演示入口。
 */
void XfDemo_Run(const XfDemoOpts* opts);

#endif /* XF_DEMO_H */
"""

FIXTURE_SOURCE = """#include "XF/Demo.h"

int32_t XfDemo_Run(const XfDemoOpts* opts)
{
    return opts->alpha;
}
"""

FIXTURE_TESTS_CMAKE = """add_executable(demo Demo.cpp)
add_test(NAME demo COMMAND demo)
"""

# ── 前提缺失计数器：三个工具的可机读判别量 ──────────────────────────────────
# ⚠ 「前提缺失 N 处」这个计数是**判据的量**，不是退出码 ⇒ 退出码恒 1 的场景
#   （如 `--strict`）下它仍然可用。
PREMISE_RE = re.compile(r"前提缺失\s*(\d+)\s*处")

# deadopts 的前提守卫沿用该文件既有约定：**退出码 2 = 门禁不可用 / 假绿守卫**
DEADOPTS_PREMISE_RC = 2
DEADOPTS_PREMISE_MARKERS = (
    "公共头目录不存在", "公共头基数为 0", "公共结构体基数为 0",
    "实现层目录不存在", "非桩实现文件基数为 0",
)

TOOL_NAMES = ("lint", "plancheck", "unimplscan", "deadopts")


# ── 量具：探测函数（本套件自己的「尺」）─────────────────────────────────────
def detect_premise(tool: str, out: str, rc: int) -> str:
    """返回前提缺失的原因文本；**没检测到 ⇒ 返回空串**。

    ⚠ 这是**量具**。它若误报 ⇒ 后面所有实测结论都是「量具红」。
      ⇒ 必须先经 §2 的已知答案自检（含阴性对照）。
    """
    if tool == "deadopts":
        if rc == DEADOPTS_PREMISE_RC:
            for m in DEADOPTS_PREMISE_MARKERS:
                if m in out:
                    return m
            return "退出码 2（门禁不可用）"
        return ""
    m = PREMISE_RE.search(out)
    if m:
        return f"前提缺失 {m.group(1)} 处"
    return ""


def run_tool(tool: str, root: pathlib.Path) -> tuple[str, int]:
    """跑一道门禁，返回 (stdout+stderr, 退出码)。"""
    proc = subprocess.run(
        [sys.executable, str(TOOLS / f"{tool}.py"), "--root", str(root)],
        capture_output=True, text=True)
    return proc.stdout + proc.stderr, proc.returncode


def build_fixture(root: pathlib.Path) -> None:
    """造一份「前提齐全」的最小树。"""
    (root / "include" / "XF").mkdir(parents=True, exist_ok=True)
    (root / "src").mkdir(parents=True, exist_ok=True)
    (root / "tests").mkdir(parents=True, exist_ok=True)
    (root / "tools").mkdir(parents=True, exist_ok=True)
    (root / "include" / "XF" / "Demo.h").write_text(FIXTURE_HEADER, encoding="utf-8")
    (root / "src" / "Demo.cpp").write_text(FIXTURE_SOURCE, encoding="utf-8")
    (root / "tests" / "CMakeLists.txt").write_text(
        FIXTURE_TESTS_CMAKE, encoding="utf-8")


def fresh_fixture(base: pathlib.Path, name: str) -> pathlib.Path:
    root = base / name
    build_fixture(root)
    return root


# ── §1 已知答案自检（量具先自检：含**阴性对照**）────────────────────────────
def self_check() -> tuple[bool, str]:
    """用 3 组**已知答案**验证量具 `detect_premise`：
       ① 阳性：有前提缺失计数器 ⇒ 必须报出来，且计数要对；
       ② **阴性对照**：没有计数器 ⇒ 必须**不**报；
       ③ 死opts 的退出码口径：rc=2 ⇒ 报；rc=0/1 ⇒ **不**报。
    """
    ok = True
    lines = []

    # ① 阳性：已知答案 =「前提缺失 2 处」
    out = ("lint: 扫描 159 文件，发现 0 处\n"
           "lint: 前提缺失 2 处（缺失扫描根：include、src）—— 判红\n")
    got = detect_premise("lint", out, 1)
    if got != "前提缺失 2 处":
        ok = False
        lines.append(f"  ✘ 阳性自检失败：期望「前提缺失 2 处」，实得「{got}」")
    else:
        lines.append("  ✔ 阳性自检：计数器 2 处 ⇒ 报出「前提缺失 2 处」")

    # ② 阴性对照：明知不该命中的输入 ⇒ 必须判为不命中
    out = ("lint: 扫描 228 文件，发现 0 处\n"
           "plancheck: 扫描 199 文件，发现 0 处\n")
    for tool in ("lint", "plancheck", "unimplscan"):
        got = detect_premise(tool, out, 0)
        if got:
            ok = False
            lines.append(f"  ✘ 阴性对照失败（{tool}）：无计数器却报「{got}」")
    if got == "":
        lines.append("  ✔ 阴性对照：无「前提缺失」计数器 ⇒ 三个工具均判为**不命中**")

    # ③ deadopts 的退出码口径：rc=2 报；rc=0 / rc=1 不报
    if detect_premise("deadopts", "deadopts: 实现层目录不存在：x\n", 2) == "":
        ok = False
        lines.append("  ✘ deadopts 阳性自检失败：rc=2 却未报")
    else:
        lines.append("  ✔ deadopts 阳性自检：rc=2 ⇒ 报出前提缺失")
    for rc in (0, 1):
        got = detect_premise("deadopts", "deadopts: 违规 0 处\n", rc)
        if got:
            ok = False
            lines.append(f"  ✘ deadopts 阴性对照失败：rc={rc} 却报「{got}」")
    if ok:
        lines.append("  ✔ deadopts 阴性对照：rc=0 / rc=1 ⇒ 判为**不命中**")

    return ok, "\n".join(lines)


# ── §2 实测：每道门禁的「前提缺失 ⇒ 判红」反例 + 阴性对照 ────────────────────
def check_premise(tool: str, base: pathlib.Path) -> tuple[int, int, list[str]]:
    """返回 (asserts, failed, 报告行)。"""
    asserts = 0
    failed = 0
    report: list[str] = []

    # ── 阴性对照：前提齐全 ⇒ **不得**报前提缺失 ──────────────────────────
    root = fresh_fixture(base, f"{tool}_ok")
    out, rc = run_tool(tool, root)
    got = detect_premise(tool, out, rc)
    asserts += 1
    if got:
        failed += 1
        report.append(f"  ✘ {tool} 阴性对照失败：前提齐全却报「{got}」")
    else:
        report.append(f"  ✔ {tool} 阴性对照：前提齐全 ⇒ 不报前提缺失（rc={rc}）")

    # ── 阳性：逐个前提搬走 ⇒ **必须**报前提缺失 ──────────────────────────
    # ⚠ 每道门禁只搬走**对它自己**是前提的那一层（搬走别的层不构成它的前提缺失）
    for layer, label in _premise_layers(tool):
        root = fresh_fixture(base, f"{tool}_{layer}")
        shutil.rmtree(root / layer)
        out, rc = run_tool(tool, root)
        got = detect_premise(tool, out, rc)
        asserts += 1
        if not got:
            failed += 1
            report.append(f"  ✘ {tool} 阳性失败：搬走 `{layer}/` 后未报前提缺失"
                          f"（rc={rc}）")
            report.append("      " + out.replace("\n", "\n      ").rstrip())
        else:
            report.append(f"  ✔ {tool} 阳性：搬走 `{layer}/` ⇒ 报「{got}」（rc={rc}）")

    return asserts, failed, report


def _premise_layers(tool: str) -> list[tuple[str, str]]:
    """该工具的**前提层**清单（搬走哪一层才算它的前提缺失）。"""
    if tool in ("lint", "plancheck"):
        return [("include", "公共头层"), ("src", "实现层"),
                ("tests", "测试层"), ("tools", "工具层")]
    if tool == "unimplscan":
        return [("include", "公共头层"), ("src", "实现层"),
                ("tests", "测试层")]
    # deadopts：实现层是**本次新增**的前提（公共头层它本来就有守卫）
    return [("src", "实现层"), ("include", "公共头层")]


# ── §3 真实仓：前提齐全 ⇒ 不得报前提缺失 ───────────────────────────────────
def check_real_repo() -> tuple[int, int, list[str]]:
    asserts = 0
    failed = 0
    report: list[str] = []
    for tool in TOOL_NAMES:
        out, rc = run_tool(tool, REPO)
        got = detect_premise(tool, out, rc)
        asserts += 1
        if got:
            failed += 1
            report.append(f"  ✘ {tool} 真实仓：报「{got}」（前提齐全不应报）")
        else:
            report.append(f"  ✔ {tool} 真实仓：前提齐全 ⇒ 不报前提缺失（rc={rc}）")
    return asserts, failed, report


def main() -> int:
    print("=== §1 量具自检（已知答案 · 含阴性对照）===")
    ok_self, self_lines = self_check()
    print(self_lines)
    if not ok_self:
        print("=== 量具自检失败 ⇒ 后续实测结论一律不采信（报红先怀疑量具）===")
        return 1

    asserts = 0
    failed = 0
    report: list[str] = []
    with tempfile.TemporaryDirectory(prefix="gate_premise_") as tmp:
        base = pathlib.Path(tmp)
        for tool in TOOL_NAMES:
            a, f, rep = check_premise(tool, base)
            asserts += a
            failed += f
            report.extend(rep)
        a, f, rep = check_real_repo()
        asserts += a
        failed += f
        report.extend(rep)

    print("=== §2 实测（前提缺失 ⇒ 判红 · 阴性对照）===")
    for line in report:
        print(line)
    print(f"asserts={asserts} failed={failed}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
