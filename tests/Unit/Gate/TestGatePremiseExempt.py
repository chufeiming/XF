#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestGatePremiseExempt.py
#  模块:   tests / Unit / Gate（门禁前提豁免开关反例测试集）
#  职责:   G3/G4/G10/G12 四道门禁的**显式豁免开关** `--allow-missing-premise`
#          的反例自测：证明该开关**只**放宽「前提缺失 ⇒ 判红」这一条判据，
#          **不**放宽任何真实判据，且**必须显式**才生效（默认一律判红）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **本单由来**：四道门禁补上「判据前提路径缺失 ⇒ 显式判红」守卫后，
#      反例沙箱（故意构造的**单层小树**）会被守卫报「前提缺失 N 处」并令退出码
#      由 0 变 1 ⇒ 任何**拿退出码当判据**的外部调用者会被绊住
#      ⇒ 登记 `GATE-PREMISE-SANDBOX-FLAG` ⇒ 本单加**显式开关**消除该副作用。
#
#      **开关的契约**（本套件逐条锁住）：
#        ① **默认判据一字不变**：不带开关 ⇒ 前提缺失**照旧判红**
#           （lint / plancheck / unimplscan ⇒ 1；deadopts ⇒ 2）；
#        ② **带开关 ⇒ 仍打印**「前提缺失 N 处」（留痕），但退出码回到
#           「未带该判据时」的取值；
#        ③ **豁免只作用于前提缺失** ⇒ 真实违规**仍判红**（§4 阴性对照）；
#        ④ **豁免必须显式** ⇒ 没有「自动识别沙箱」的隐式兜底
#           （§6：未接入该开关的门禁必须**拒绝**该开关）。
#
#      **判别量**：本套件**不用退出码单独作判据**（`--strict` 等模式下退出码会
#      因无关原因恒为 1）⇒ 改用**可机读计数器**：输出里的「前提缺失 N 处」。
#
#      **量具自检先行**：§1 的 `self_check()` 先拿**已知答案**（含**阴性对照**）
#      验证本套件自己的探测函数，确认它「该报的报、不该报的不报」之后，
#      §2 起的实测结论才可采信（XF 纪律：**报红先怀疑量具**）。
#
#      **沙箱落系统临时目录**（`tempfile`）⇒ 绝不写进仓库。
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（pathlib/re/shutil/subprocess/sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 默认路径的判据**一字不变**（前提缺失 ⇒ 照旧判红）
#          ③ 带开关时前提缺失**仍打印**计数器（留痕）
#          ④ 带开关**不**放宽真实判据
#          ⑤ 量具先自检（含阴性对照）再下结论
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（显式豁免开关的默认/豁免/阴性对照/显式性 四组反例）
#===============================================================================
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

REPO = pathlib.Path(__file__).resolve().parents[3]
TOOLS = REPO / "tools"

# ── 最小夹具：一份「四道门禁的前提都齐、且零发现」的树 ────────────────────────
# ⚠ 夹具必须**零发现**：否则退出码分不清是「违规」还是「前提缺失」
#   ⇒ 计数判据（§2/§3）与阴性对照（§4）都靠这一点成立。
#
# ⚠ 各工具的前提不同，故夹具要同时满足四者：
#   lint / plancheck ⇒ `include/` `src/` `tests/` `tools/` 四个扫描根都在；
#   unimplscan       ⇒ 公共头入口 > 0、非桩实现 > 0、测试目标 > 0、ctest 用例 > 0；
#   deadopts         ⇒ 公共头 > 0、公共结构体 > 0、`src/` 非桩实现 > 0。
FIXTURE_HEADER = """/**
 * @brief 演示用的最小公共头（门禁前提豁免开关测试夹具）。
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

# ⚠ 真实违规夹具：一条**超长行**（L003）⇒ 只被 lint 命中，plancheck 不扫 .py
FIXTURE_VIOLATION = "x = '" + ("a" * 130) + "'\n"

TOOL_NAMES = ("lint", "plancheck", "unimplscan", "deadopts")
# ⚠ 各门禁在「前提缺失」时的**既有**退出码（本套件锁住它们**一字不变**）
PREMISE_RC = {"lint": 1, "plancheck": 1, "unimplscan": 1, "deadopts": 2}

# ── 前提缺失计数器：四个工具统一的可机读判别量 ────────────────────────────────
# ⚠ 「前提缺失 N 处」这个计数是**判据的量**，不是退出码 ⇒ 退出码恒 1 的场景
#   （如 `--strict`）下它仍然可用。
PREMISE_RE = re.compile(r"前提缺失\s*(\d+)\s*处")

# ⚠ **deadopts 的默认路径不带计数器**：它的前提守卫沿用该文件既有约定 ——
#   **退出码 2 = 门禁不可用 / 假绿守卫**（消息见 `DEADOPTS_PREMISE_MARKERS`）
#   ⇒ 默认路径靠「退出码 2 + 标记」判读；**豁免路径**才有「前提缺失 N 处」
#   计数器（那正是「留痕」的新增口径）。
DEADOPTS_PREMISE_RC = 2
DEADOPTS_PREMISE_MARKERS = (
    "公共头目录不存在", "公共头基数为 0", "公共结构体基数为 0",
    "实现层目录不存在", "非桩实现文件基数为 0",
)


# ── 量具：探测函数（本套件自己的「尺」）─────────────────────────────────────
def detect_premise(tool: str, out: str, rc: int) -> str:
    """返回前提缺失的计数文本；**没检测到 ⇒ 返回空串**。

    ⚠ 这是**量具**。它若误报 ⇒ 后面所有实测结论都是「量具红」。
      ⇒ 必须先经 §1 的已知答案自检（含阴性对照）。
    ⚠ 两把尺：`deadopts` 的**默认路径**没有「前提缺失 N 处」计数器
      （它沿用退出码 2 的既有约定）⇒ 另用「退出码 2 + 标记」判读。
    """
    m = PREMISE_RE.search(out)
    if m:
        return f"前提缺失 {m.group(1)} 处"
    if tool == "deadopts" and rc == DEADOPTS_PREMISE_RC:
        for marker in DEADOPTS_PREMISE_MARKERS:
            if marker in out:
                return marker
        return "退出码 2（门禁不可用）"
    return ""


def run_tool(tool: str, root: pathlib.Path, exempt: bool = False) -> tuple:
    """跑一道门禁，返回 (stdout+stderr, 退出码)。

    ⚠ `exempt=True` ⇒ 显式带上 `--allow-missing-premise`（豁免必须显式）。
    """
    cmd = [sys.executable, str(TOOLS / f"{tool}.py"), "--root", str(root)]
    if exempt:
        cmd.append("--allow-missing-premise")
    proc = subprocess.run(cmd, capture_output=True, text=True)
    return proc.stdout + proc.stderr, proc.returncode


def build_fixture(root: pathlib.Path, with_violation: bool = False) -> None:
    """造一份「前提齐全」的最小树。"""
    (root / "include" / "XF").mkdir(parents=True, exist_ok=True)
    (root / "src").mkdir(parents=True, exist_ok=True)
    (root / "tests").mkdir(parents=True, exist_ok=True)
    (root / "tools").mkdir(parents=True, exist_ok=True)
    (root / "include" / "XF" / "Demo.h").write_text(FIXTURE_HEADER, encoding="utf-8")
    (root / "src" / "Demo.cpp").write_text(FIXTURE_SOURCE, encoding="utf-8")
    (root / "tests" / "CMakeLists.txt").write_text(
        FIXTURE_TESTS_CMAKE, encoding="utf-8")
    if with_violation:
        (root / "src" / "Bad.py").write_text(FIXTURE_VIOLATION, encoding="utf-8")


def fresh_fixture(base: pathlib.Path, name: str, with_violation: bool = False):
    root = base / name
    build_fixture(root, with_violation)
    return root


# ── §1 已知答案自检（量具先自检：含**阴性对照**）────────────────────────────
def self_check() -> tuple:
    """用**已知答案 + 阴性对照**验证量具 `detect_premise`。

    返回 (是否通过, 报告行列表)。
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

    # ② 阳性：豁免模式的措辞不同，但**计数器子串不变**（留痕口径）
    out = ("lint: 前提缺失 1 处（缺失扫描根：include）"
           "—— 门禁未覆盖完整扫描面 ⇒ **已显式豁免**（--allow-missing-premise）\n")
    got = detect_premise("lint", out, 0)
    if got != "前提缺失 1 处":
        ok = False
        lines.append(f"  ✘ 豁免措辞自检失败：期望「前提缺失 1 处」，实得「{got}」")
    else:
        lines.append("  ✔ 豁免措辞自检：计数器仍在 ⇒ 留痕口径成立")

    # ③ 阳性：deadopts 的**默认路径**靠「退出码 2 + 标记」判读（无计数器）
    got = detect_premise("deadopts", "deadopts: 公共头目录不存在：x\n", 2)
    if got != "公共头目录不存在":
        ok = False
        lines.append(f"  ✘ deadopts 阳性自检失败：期望标记，实得「{got}」")
    else:
        lines.append("  ✔ deadopts 阳性自检：rc=2 + 标记 ⇒ 报出前提缺失")

    # ④ 阴性对照：明知不该命中的输入 ⇒ 必须判为不命中
    out = ("lint: 扫描 228 文件，发现 0 处\n"
           "plancheck: 扫描 199 文件，发现 0 处\n"
           "deadopts: 违规 0 处\n")
    got = detect_premise("lint", out, 0)
    if got:
        ok = False
        lines.append(f"  ✘ 阴性对照失败：无计数器却报「{got}」")
    else:
        lines.append("  ✔ 阴性对照：无「前提缺失」计数器 ⇒ 判为**不命中**")

    # ⑤ 阴性对照：deadopts 的退出码口径（rc=0 / 1 ⇒ **不**报）
    for rc in (0, 1):
        got = detect_premise("deadopts", "deadopts: 违规 0 处\n", rc)
        if got:
            ok = False
            lines.append(f"  ✘ deadopts 阴性对照失败：rc={rc} 却报「{got}」")
    if all(not detect_premise("deadopts", "deadopts: 违规 0 处\n", rc)
           for rc in (0, 1)):
        lines.append("  ✔ deadopts 阴性对照：rc=0 / rc=1 ⇒ 判为**不命中**")

    return ok, lines


# ── §2 默认路径：**不带**开关 ⇒ 前提缺失照旧判红 ────────────────────────────
def check_default_path(tool: str, base: pathlib.Path) -> tuple:
    """返回 (asserts, failed, 报告行)。"""
    asserts = 0
    failed = 0
    report = []

    # 前提齐全 ⇒ 不得报前提缺失（阴性对照）
    root = fresh_fixture(base, f"{tool}_ok")
    out, rc = run_tool(tool, root)
    got = detect_premise(tool, out, rc)
    asserts += 1
    if got:
        failed += 1
        report.append(f"  ✘ {tool} 阴性对照失败：前提齐全却报「{got}」")
    else:
        report.append(f"  ✔ {tool} 阴性对照：前提齐全 ⇒ 不报前提缺失（rc={rc}）")

    # 前提缺失（搬走 include/）⇒ **必须照旧判红**（退出码与既有口径一字不变）
    root = fresh_fixture(base, f"{tool}_broken")
    shutil.rmtree(root / "include")
    out, rc = run_tool(tool, root)
    got = detect_premise(tool, out, rc)
    asserts += 2
    if not got:
        failed += 1
        report.append(f"  ✘ {tool} 默认路径失败：搬走 include/ 未报前提缺失（rc={rc}）")
    else:
        report.append(f"  ✔ {tool} 默认路径：搬走 include/ ⇒ 报「{got}」（rc={rc}）")
    if rc != PREMISE_RC[tool]:
        failed += 1
        report.append(f"  ✘ {tool} 默认路径失败：期望 rc={PREMISE_RC[tool]}，"
                      f"实得 rc={rc} ⇒ 判据被放松了")
    else:
        report.append(f"  ✔ {tool} 默认路径：rc={rc} 与既有口径**逐字一致**")
    if "已显式豁免" in out:
        failed += 1
        report.append(f"  ✘ {tool} 默认路径失败：未带开关却出现「已显式豁免」")
    else:
        report.append(f"  ✔ {tool} 默认路径：无「已显式豁免」措辞 ⇒ 未走豁免分支")

    return asserts, failed, report


# ── §3 带开关：前提缺失 ⇒ 不判红，但**仍打印**计数器（留痕）──────────────────
def check_exempt_path(tool: str, base: pathlib.Path) -> tuple:
    """返回 (asserts, failed, 报告行)。"""
    asserts = 0
    failed = 0
    report = []

    root = fresh_fixture(base, f"{tool}_exempt")
    shutil.rmtree(root / "include")
    out, rc = run_tool(tool, root, exempt=True)
    got = detect_premise(tool, out, rc)
    asserts += 2
    if not got:
        failed += 1
        report.append(f"  ✘ {tool} 豁免路径失败：带开关却**没有**打印「前提缺失 N 处」"
                      f"（留痕丢失）")
        report.append("      " + out.replace("\n", "\n      ").rstrip())
    else:
        report.append(f"  ✔ {tool} 豁免路径：带开关仍打印「{got}」（留痕成立）")
    if rc != 0:
        failed += 1
        report.append(f"  ✘ {tool} 豁免路径失败：期望 rc=0，实得 rc={rc}")
    else:
        report.append(f"  ✔ {tool} 豁免路径：rc=0 ⇒ 前提缺失不再判红")

    return asserts, failed, report


# ── §4 阴性对照：豁免**只**作用于前提缺失，**不**放宽真实判据 ───────────────
def check_real_finding_still_red(tool: str, base: pathlib.Path) -> tuple:
    """返回 (asserts, failed, 报告行)。"""
    asserts = 0
    failed = 0
    report = []

    # 夹具带一条**真实违规**（lint 的 L003 行宽）⇒ 带开关也必须判红
    root = fresh_fixture(base, f"{tool}_violation", with_violation=True)
    out, rc = run_tool(tool, root, exempt=True)
    asserts += 1
    if tool == "lint":
        if rc == 0:
            failed += 1
            report.append("  ✘ lint 豁免路径把**真实违规**也放过了 ⇒ 豁免过宽")
        else:
            report.append(f"  ✔ lint 豁免路径：真实违规仍判红（rc={rc}）")
    else:
        # 其余三道门禁不扫 .py ⇒ 本夹具对它们是零违规 ⇒ 期望 rc=0
        if rc != 0:
            failed += 1
            report.append(f"  ✘ {tool} 豁免路径出现意外判红（rc={rc}）")
        else:
            report.append(f"  ✔ {tool} 豁免路径：零违规 ⇒ rc=0（该门禁不扫 .py）")

    return asserts, failed, report


# ── §5 阴性对照：前提齐全时带开关 ⇒ 不得凭空冒出前提缺失 ────────────────────
def check_exempt_no_spurious(tool: str, base: pathlib.Path) -> tuple:
    """返回 (asserts, failed, 报告行)。"""
    asserts = 0
    failed = 0
    report = []

    root = fresh_fixture(base, f"{tool}_exempt_ok")
    out, rc = run_tool(tool, root, exempt=True)
    got = detect_premise(tool, out, rc)
    asserts += 1
    if got:
        failed += 1
        report.append(f"  ✘ {tool} 失败：前提齐全却报「{got}」")
    else:
        report.append(f"  ✔ {tool} 前提齐全 + 带开关 ⇒ 不报前提缺失（rc={rc}）")

    return asserts, failed, report


# ── §6 显式性：豁免必须**显式**（不存在隐式兜底）────────────────────────────
def check_explicitness(base: pathlib.Path) -> tuple:
    """返回 (asserts, failed, 报告行)。"""
    asserts = 0
    failed = 0
    report = []

    # ① 未知开关必须被 argparse **拒绝**（⇒ 开关是真实的命令行选项，
    #    不是「什么参数都收」的假开关）
    root = fresh_fixture(base, "explicit_unknown")
    proc = subprocess.run(
        [sys.executable, str(TOOLS / "lint.py"), "--root", str(root),
         "--no-such-flag-at-all"],
        capture_output=True, text=True)
    asserts += 1
    if proc.returncode == 0:
        failed += 1
        report.append("  ✘ 未知开关被静默接受 ⇒ 豁免通道不是显式 argparse 选项")
    else:
        report.append(f"  ✔ 未知开关被拒绝（rc={proc.returncode}）⇒ 开关真实存在")

    # ② **未接入**该开关的门禁必须**拒绝**该开关
    #    ⇒ 豁免是**逐门禁**显式的，不是「全局忽略未知参数」
    proc = subprocess.run(
        [sys.executable, str(TOOLS / "depscan.py"), "--root", str(root),
         "--allow-missing-premise"],
        capture_output=True, text=True)
    asserts += 1
    if proc.returncode == 0:
        failed += 1
        report.append("  ✘ depscan 接受了 --allow-missing-premise ⇒ 豁免不是逐门禁的")
    else:
        report.append(f"  ✔ depscan 拒绝 --allow-missing-premise"
                      f"（rc={proc.returncode}）⇒ 豁免逐门禁显式")

    return asserts, failed, report


def main() -> int:
    print("=== §1 量具自检（已知答案 · 含阴性对照）===")
    ok_self, self_lines = self_check()
    for line in self_lines:
        print(line)
    if not ok_self:
        print("=== 量具自检失败 ⇒ 后续实测结论一律不采信（报红先怀疑量具）===")
        return 1

    asserts = 0
    failed = 0
    report = []
    with tempfile.TemporaryDirectory(prefix="gate_premise_exempt_") as tmp:
        base = pathlib.Path(tmp)
        for tool in TOOL_NAMES:
            for fn in (check_default_path, check_exempt_path,
                       check_real_finding_still_red, check_exempt_no_spurious):
                a, f, rep = fn(tool, base)
                asserts += a
                failed += f
                report.extend(rep)
        a, f, rep = check_explicitness(base)
        asserts += a
        failed += f
        report.extend(rep)

    print("=== §2 实测（默认判据未放松 · 豁免只放宽前提缺失）===")
    for line in report:
        print(line)
    print(f"asserts={asserts} failed={failed}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
