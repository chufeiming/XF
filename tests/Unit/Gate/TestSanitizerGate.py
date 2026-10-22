#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestSanitizerGate.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   消毒器联合构型门禁（`tools/sanitizer_gate.py`）的**反例自测**：
#          证明「runtime error 条数 > 0 ⇒ 判红」这条判据**真的成立**
#          （有牙齿），且「干净 ⇒ 判绿」「输出逐次相同」也**真的成立**
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
# 说明:
#      **为什么要有这个文件**：XF 门禁最怕「假绿」——判据写在纸上、名字挂在
#      门禁表上，却没有任何一条能触发它的反例 ⇒ 门禁坏了也没人知道。
#      本文件是 `tools/sanitizer_gate.py` 的反例集。
#
#      **本门禁的特殊性**：它是**「消毒器读数门禁」** ⇒ 它的「有牙齿」是
#      「**自造 UBSan 触发 ⇒ 立刻判红**」⇒ 两头都要证：
#        ① **阳性对照**：自造一个**真编译真运行**的 UBSan 触发
#           （枚举越界读取）⇒ 门禁**必须**判红并**指名到文件:行**；
#        ② **阴性对照**：干净输入 ⇒ **必须**判绿、runtime error 条数 **0**；
#        ③ **判据通道有牙齿**：runtime error 条数 > 0 ⇒ 红；= 0 ⇒ 绿；
#           另测三条守门（旗串自检失败 / ctest 失败数 > 0 / 超时）各自能判红；
#        ④ **输出确定性**：同一输入两次渲染**逐字相同**（deterministic 档），
#           且**输出不含绝对路径**；
#        ⑤ **逐字内容**：命中必须打印**文件:行 + 逐字消息**（不得截断改写）。
#
#      **探针独立于被测工具**：本文件自带探针源码（**不复用**工具里的
#      常量）⇒ 工具的探针若写错，本文件仍能独立验证判据 ⇒ 不循环论证。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库。
#      **工具一律用主树那份**（不在隔离副本里跑副本自带的旧工具）。
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（contextlib/io/os/pathlib/re/shutil/subprocess/
#           sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 阳性对照必须判红、阴性对照必须判绿
#          ③ 判据通道有牙齿（不是空壳）
#          ④ 输出逐次相同且不含绝对路径
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-22  rev1  初版（JOINT-SANITIZER-GATE 反例自测：阳性/阴性对照
#                          + 判据牙齿 + 输出确定性 + 绝对路径不入输出）
#===============================================================================
from __future__ import annotations

import contextlib
import io
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

REPO = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools"))

import sanitizer_gate as gate  # noqa: E402  （被测门禁）

# ── 自带探针（**不复用**被测工具的常量 ⇒ 不循环论证）────────────────────
# 阳性：枚举**无固定底层类型** + **结构体字段装载** + 运行时来源 ⇒ 真 UB。
# ⚠ 形态取舍是**实测**出来的（见 docs/DEFECTS/evidence/joint_sanitizer_gate.md
#   §4）：局部变量装载会被 GCC 折叠掉（0 条），结构体字段装载才真的触发。
PROBE_ENUM = """\
typedef enum ProbeKind { PROBE_A = 0, PROBE_B = 1 } ProbeKind;
struct ProbeBox { ProbeKind kind; };
int main() {
    volatile int src = 99;
    ProbeBox box;
    box.kind = static_cast<ProbeKind>(src);
    volatile int raw = static_cast<int>(box.kind);
    return raw == 99 ? 0 : 1;
}
"""

# 阴性：同一形态，但**加了固定底层类型** ⇒ 该值合法 ⇒ 不是 UB ⇒ 0 条。
PROBE_ENUM_FIXED = """\
typedef enum ProbeKind : int { PROBE_A = 0, PROBE_B = 1 } ProbeKind;
struct ProbeBox { ProbeKind kind; };
int main() {
    volatile int src = 99;
    ProbeBox box;
    box.kind = static_cast<ProbeKind>(src);
    volatile int raw = static_cast<int>(box.kind);
    return raw == 99 ? 0 : 1;
}
"""

# 阴性：干净程序
PROBE_CLEAN = """\
int main() {
    volatile int x = 1;
    x = x + 1;
    return x == 2 ? 0 : 1;
}
"""

# ── 合成的 ctest 输出样本（扫描器的输入）────────────────────────────────
UBSAN_LINE = ("src/Linalg/Eigen/Eigen.cpp:2044:19: runtime error: load of value 99, "
              "which is not a valid value for type 'XfEigenKind'")
ASAN_BLOCK = ("==4242==ERROR: AddressSanitizer: heap-buffer-overflow on address "
              "0x602000000010 at pc 0x0000555555 at bp 0x7ffd sp 0x7ffd\n"
              "    #0 0x555555 in XfEigen_Build src/Linalg/Eigen/Eigen.cpp:812:7\n")
LEAK_BLOCK = ("==4242==ERROR: LeakSanitizer: detected memory leaks\n"
              "    #0 0x555555 in XfCore_Alloc src/Core/Mem/Mem.cpp:120:3\n")
TSAN_LINE = "WARNING: ThreadSanitizer: data race (pid=4242)"
CLEAN_CTEST = ("Start 1: unit_core\n"
               "1/2 Test: unit_core ............................   Passed  0.10 sec\n"
               "100% tests passed, 0 tests failed out of 2\n")


class Suite:
    """极简断言套件（与 XF 自研 C++ 框架同款输出形态）。"""

    def __init__(self) -> None:
        self.asserts = 0
        self.failed = 0
        self.case = ""

    def begin(self, name: str) -> None:
        self.case = name

    def check(self, cond: bool, msg: str) -> None:
        self.asserts += 1
        if not cond:
            self.failed += 1
            print(f"  [FAIL] {self.case}: {msg}")

    def contains(self, text: str, needle: str) -> bool:
        self.asserts += 1
        if needle not in text:
            self.failed += 1
            print(f"  [FAIL] {self.case}: 输出里没有 {needle!r}\n"
                  f"         ---- 输出 ----\n{text}\n         ---- 结束 ----")
            return False
        return True

    def absent(self, text: str, needle: str) -> bool:
        self.asserts += 1
        if needle in text:
            self.failed += 1
            print(f"  [FAIL] {self.case}: 输出里**不该**有 {needle!r}\n"
                  f"         ---- 输出 ----\n{text}\n         ---- 结束 ----")
            return False
        return True


def run_cli(argv: list[str]) -> tuple[int, str]:
    """走真实 CLI 路径调用门禁 ⇒ 退出码可测。"""
    old = sys.argv
    sys.argv = ["sanitizer_gate.py"] + argv
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = gate.main()
    finally:
        sys.argv = old
    return code, buf.getvalue()


def compile_probe(cc: str, workdir: pathlib.Path, name: str, source: str):
    """编译并运行一个探针 ⇒ `(运行退出码, 合并输出)`；编译失败 ⇒ `(-1, 文本)`。"""
    src = workdir / f"{name}.cpp"
    exe = workdir / name
    src.write_text(source, encoding="utf-8")
    cp = subprocess.run(
        [cc, "-std=c++20", "-fsanitize=undefined", "-fno-omit-frame-pointer",
         "-g", "-O0", str(src), "-o", str(exe)],
        capture_output=True, text=True, timeout=300)
    if cp.returncode != 0:
        return (-1, "COMPILE_FAILED\n" + (cp.stderr or ""))
    env = dict(os.environ)
    env["UBSAN_OPTIONS"] = "print_stacktrace=1:halt_on_error=0"
    rp = subprocess.run([str(exe)], capture_output=True, text=True, timeout=300,
                        env=env)
    return rp.returncode, (rp.stdout or "") + (rp.stderr or "")


def make_ident(config: str = "asan-ubsan") -> dict:
    """一份最小的构型标识（渲染用）。"""
    return {"config": config, "build_type": "Dev",
            "sanitizers": ["address", "undefined"], "sanitize_raw": "address,undefined",
            "compiler_banner": "g++ (自检)", "compiler_id": "GNU",
            "compiler_version": "15.2.0", "git_sha": "(自检)",
            "git_dirty": "(自检)"}


def make_flags(ok: bool = True) -> dict:
    """一份最小的旗串自检结果。"""
    return {"source": "compile_commands.json", "total": 121,
            "per": {"address": 121, "undefined": 121},
            "missing": 0 if ok else 7, "ok": ok,
            "reason": "" if ok else "有 7 条编译命令缺消毒器旗串 ⇒ 插桩不完整"}


def main() -> int:
    s = Suite()
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_sanitizer_gate_"))
    try:
        # ── 1 `--help` 必须把所有参数列清楚 ───────────────────────────────
        s.begin("CaseHelpListsAllArgs")
        h = subprocess.run([sys.executable, str(REPO / "tools" / "sanitizer_gate.py"),
                            "--help"], capture_output=True, text=True, timeout=120)
        s.check(h.returncode == 0, f"--help 应 rc=0，实为 {h.returncode}")
        for arg in ("--run", "--build-dir", "--config", "--timeout", "--ctest-timeout",
                    "--selftest", "--deterministic", "--filter", "--jobs",
                    "--configure", "--build", "--preset", "--asan-options",
                    "--ubsan-halt-on-error", "--root"):
            s.contains(h.stdout, arg)
        s.contains(h.stdout, "runtime error")
        s.contains(h.stdout, "口径")

        # ── 2 默认档：**不构型、不跑**（且不得把"未执行"报成"通过"）──────
        s.begin("CaseDefaultDoesNotRun")
        nb = REPO / "build" / "_gate_test_nonexistent_build_dir"
        code, out = run_cli(["--root", str(REPO), "--build-dir", str(nb)])
        s.check(code == 2, f"默认档应 rc=2（未执行），实为 {code}")
        s.contains(out, "未执行")
        s.absent(out, "runtime error :")
        s.check(not nb.exists(),
                "默认档**不得**创建构建目录（不得构型）")
        # ⚠ 命令回显**不得**带绝对路径（实测踩到：回显里的绝对构建目录
        #   会让"输出不含绝对路径"这条承诺破掉）。
        s.absent(out, str(REPO))
        s.absent(out, "/mnt/")
        s.contains(out, "build/_gate_test_nonexistent_build_dir")

        # ── 3 扫描器 · 阳性：UBSan 行必须被抽出（含文件:行 + 逐字内容）───
        s.begin("CaseScannerPositiveUbsan")
        res = gate.scan_text(UBSAN_LINE + "\n", REPO, REPO / "build")
        s.check(res.n_ubsan == 1, f"应抽出 1 条 UBSan 命中，实为 {res.n_ubsan}")
        s.check(res.n_runtime_errors == 1,
                f"runtime error 条数应为 1，实为 {res.n_runtime_errors}")
        f0 = res.findings[0]
        s.check(f0.path == "src/Linalg/Eigen/Eigen.cpp",
                f"命中的文件路径应相对化，实为 {f0.path}")
        s.check(f0.line == 2044, f"命中的行号应为 2044，实为 {f0.line}")
        s.check(f0.col == 19, f"命中的列号应为 19，实为 {f0.col}")
        s.check("not a valid value for type 'XfEigenKind'" in f0.text,
                f"命中的**逐字内容**应保留，实为 {f0.text}")

        # ── 4 扫描器 · 阴性：干净输入 ⇒ 0 条 ─────────────────────────────
        s.begin("CaseScannerNegativeClean")
        res_clean = gate.scan_text(CLEAN_CTEST, REPO, REPO / "build")
        s.check(res_clean.n_runtime_errors == 0,
                f"干净输入应 0 条 runtime error，实为 {res_clean.n_runtime_errors}")
        s.check(res_clean.ctest_total == 2, "应取到 ctest 总数 2")
        s.check(res_clean.ctest_failed == 0, "应取到 ctest 失败数 0")

        # ── 5 扫描器 · ASan 报告：定位在**栈帧**里 ⇒ 必须抽到文件:行 ────
        s.begin("CaseScannerAsanUsesStackFrame")
        res_asan = gate.scan_text(ASAN_BLOCK, REPO, REPO / "build")
        s.check(res_asan.n_asan == 1, f"应抽出 1 条 ASan 命中，实为 {res_asan.n_asan}")
        s.check(res_asan.findings[0].path == "src/Linalg/Eigen/Eigen.cpp",
                f"ASan 命中应定位到栈帧文件，实为 {res_asan.findings[0].path}")
        s.check(res_asan.findings[0].line == 812,
                f"ASan 命中应定位到栈帧行 812，实为 {res_asan.findings[0].line}")

        # ── 6 扫描器 · LSan：单独一类（泄漏）─────────────────────────────
        s.begin("CaseScannerLeakIsItsOwnKind")
        res_leak = gate.scan_text(LEAK_BLOCK, REPO, REPO / "build")
        s.check(res_leak.n_leak == 1, f"应抽出 1 条 LSan 命中，实为 {res_leak.n_leak}")
        s.check(res_leak.n_asan == 0, "LSan 命中不得计入 ASan 计数")

        # ── 7 扫描器 · TSan：单独计数，**不**混入判据计数 ────────────────
        s.begin("CaseScannerTsanCountedSeparately")
        res_tsan = gate.scan_text(TSAN_LINE + "\n", REPO, REPO / "build")
        s.check(res_tsan.tsan_warnings == 1,
                f"应记 1 处 TSan 告警，实为 {res_tsan.tsan_warnings}")
        s.check(res_tsan.n_runtime_errors == 0,
                "TSan 告警不得计入 runtime error 条数（口径 ② 只管 UB/ASan）")

        # ── 7b 扫描器 · **ctest `-V` 的「用例序号: 」前缀必须剥掉** ──────
        # ⚠ 这是**实测踩到的坑**：ctest `-V` 给每个测试的输出行加前缀
        #   （`1: src/...:2044:19: runtime error: …`）⇒ 不剥前缀 ⇒
        #   路径会被解析成 `1: src/...` ⇒ 相对化做不对 ⇒ 定位失真。
        s.begin("CaseScannerStripsCtestLinePrefix")
        res_pfx = gate.scan_text(
            "    Start 7: unit_linalg_eigen\n"
            "7: src/Linalg/Eigen/Eigen.cpp:2044:19: runtime error: load of value 99,"
            " which is not a valid value for type 'XfEigenKind'\n", REPO, REPO / "build")
        s.check(res_pfx.n_ubsan == 1, f"应抽出 1 条命中，实为 {res_pfx.n_ubsan}")
        s.check(res_pfx.findings[0].path == "src/Linalg/Eigen/Eigen.cpp",
                f"前缀必须被剥掉（路径应是 src/…），实为 {res_pfx.findings[0].path}")
        s.check(res_pfx.findings[0].line == 2044,
                f"剥前缀后行号应仍为 2044，实为 {res_pfx.findings[0].line}")
        s.check(res_pfx.findings[0].test == "unit_linalg_eigen",
                f"命中应指名来源用例，实为 {res_pfx.findings[0].test!r}")

        # ── 7c 归因必须**按前缀序号**（并行跑时输出是交错的）──────────────
        # ⚠ 实测踩到的坑：`-j N` 时多个用例的输出交错 ⇒ "最近一个 Start 标记"
        #   **不可靠**（两次复跑分别归到不同用例）⇒ ⇒ 必须按前缀序号查表。
        s.begin("CaseAttributionFollowsCtestPrefixNumber")
        res_par = gate.scan_text(
            "    Start 3: unit_beta\n"
            "    Start 5: unit_alpha\n"
            "5: src/X.cpp:10:5: runtime error: boom\n"
            "3: src/Y.cpp:20:1: runtime error: bang\n", REPO, REPO / "build")
        s.check(len(res_par.findings) == 2,
                f"应抽出 2 条命中，实为 {len(res_par.findings)}")
        if len(res_par.findings) == 2:
            s.check(res_par.findings[0].test == "unit_alpha",
                    f"第 1 条应归到 unit_alpha（按前缀 5），实为 "
                    f"{res_par.findings[0].test!r}")
            s.check(res_par.findings[1].test == "unit_beta",
                    f"第 2 条应归到 unit_beta（按前缀 3），实为 "
                    f"{res_par.findings[1].test!r}")

        # ── 8 **判据通道有牙齿**（正控红 / 负控绿 / 三条守门各自能红）────
        s.begin("CaseCriterionHasTeeth")
        ok, reasons = gate.judge(res, True, "", False, 0)
        s.check(not ok, "runtime error 条数 > 0 ⇒ 必须判红")
        s.check(any("runtime error" in r for r in reasons),
                "判红理由必须指名 runtime error 条数")
        res_green = gate.scan_text(CLEAN_CTEST, REPO, REPO / "build")
        ok, reasons = gate.judge(res_green, True, "", False, 0)
        s.check(ok, f"干净输入 + ctest 全过 ⇒ 必须判绿，实为 {reasons}")
        ok, _ = gate.judge(res_green, False, "旗串缺失", False, 0)
        s.check(not ok, "旗串自检失败 ⇒ 必须判红（守门）")
        res_fail = gate.scan_text("50% tests passed, 1 tests failed out of 2\n",
                                  REPO, REPO / "build")
        ok, _ = gate.judge(res_fail, True, "", False, 0)
        s.check(not ok, "ctest 有失败用例 ⇒ 必须判红（守门）")
        ok, _ = gate.judge(res_green, True, "", True, 0)
        s.check(not ok, "门禁超时 ⇒ 必须判红（守门）")
        res_nosum = gate.scan_text("Start 1: unit_core\n", REPO, REPO / "build")
        ok, _ = gate.judge(res_nosum, True, "", False, 0)
        s.check(not ok, "ctest 摘要缺失 ⇒ 必须判红（不可推定为绿）")

        # ── 9 输出确定性：同一输入两次渲染**逐字相同** ───────────────────
        s.begin("CaseOutputDeterministic")
        ident, flags = make_ident(), make_flags()
        r1 = gate.render_report(ident, res, flags, False, ["x"], 1.0, deterministic=True)
        r2 = gate.render_report(ident, res, flags, False, ["x"], 9.0, deterministic=True)
        s.check(r1 == r2, "deterministic 档两次渲染应逐字相同")
        t1 = gate.render_report(ident, res, flags, False, ["x"], 1.0, deterministic=False)
        t2 = gate.render_report(ident, res, flags, False, ["x"], 9.0, deterministic=False)
        s.check(t1 != t2, "非 deterministic 档两次渲染应因耗时行而不同")
        s.check("\n".join(l for l in t1.splitlines() if "耗时" not in l) ==
                "\n".join(l for l in t2.splitlines() if "耗时" not in l),
                "除耗时行外，报告应逐字相同")
        s.absent(r1, "耗时")

        # ── 10 输出**不含绝对路径** ──────────────────────────────────────
        s.begin("CaseNoAbsolutePathInOutput")
        s.absent(r1, str(REPO))
        s.absent(r1, "/mnt/")
        s.absent(r1, "/home/")
        s.absent(r1, "/usr/")

        # ── 11 命中必须打印**文件:行 + 逐字内容** ───────────────────────
        s.begin("CaseHitPrintsFileLineAndVerbatim")
        s.contains(r1, "src/Linalg/Eigen/Eigen.cpp:2044:19")
        s.contains(r1, "runtime error: load of value 99, which is not a valid "
                       "value for type 'XfEigenKind'")

        # ── 12 旗串自检有牙齿：缺旗串 ⇒ 判红 ────────────────────────────
        s.begin("CaseFlagSelfCheckHasTeeth")
        fake = tmp / "fake_build"
        fake.mkdir(parents=True, exist_ok=True)
        (fake / "CMakeCache.txt").write_text(
            "CMAKE_BUILD_TYPE:STRING=Dev\nXF_SANITIZE:STRING=address,undefined\n",
            encoding="utf-8")
        (fake / "compile_commands.json").write_text(
            '[{"command": "c++ -O1 -c src/a.cpp"},'
            ' {"command": "c++ -O1 -fsanitize=address -c src/b.cpp"}]',
            encoding="utf-8")
        chk = gate.check_sanitizer_flags(fake, ["address", "undefined"])
        s.check(not chk["ok"], "有编译命令缺旗串 ⇒ 旗串自检必须判红")
        s.check(chk["missing"] > 0, f"应报出缺旗串的命令数，实为 {chk['missing']}")
        empty = tmp / "empty_build"
        empty.mkdir(parents=True, exist_ok=True)
        chk2 = gate.check_sanitizer_flags(empty, ["address"])
        s.check(not chk2["ok"], "无编译命令可核验 ⇒ 旗串自检必须判红（不产出读数）")

        # ── 13 门禁**自管超时**：墙钟预算耗尽 ⇒ 自己判红 ─────────────────
        s.begin("CaseSelfManagedTimeout")
        rc, to = gate.run_streaming(
            [sys.executable, "-c", "import time; time.sleep(30)"],
            dict(os.environ), gate.Deadline(0.5), None)
        s.check(to, "墙钟预算耗尽时应报超时")
        s.check(rc != 0, f"超时被杀 ⇒ 退出码应非 0，实为 {rc}")
        rc2, to2 = gate.run_streaming(
            [sys.executable, "-c", "print('ok')"],
            dict(os.environ), gate.Deadline(30.0), None)
        s.check(not to2, "预算充足时不应报超时")
        s.check(rc2 == 0, f"正常退出码应为 0，实为 {rc2}")

        # ── 14 **真触发**（真编译真运行）⇒ 门禁必须判红 / 判绿 ───────────
        s.begin("CaseRealTriggerHasTeeth")
        cc = gate.find_compiler()
        s.check(bool(cc), "找不到 C++ 编译器 ⇒ 正控无法执行 ⇒ 不放行")
        if cc:
            _, out_pos = compile_probe(cc, tmp, "pos", PROBE_ENUM)
            res_pos = gate.scan_text(out_pos, REPO, REPO / "build")
            s.check(res_pos.n_runtime_errors >= 1,
                    f"真探针（枚举越界）应报 runtime error，实为 {res_pos.n_runtime_errors}")
            s.contains(out_pos, "not a valid value for type")
            ok, _ = gate.judge(res_pos, True, "", False, 0)
            s.check(not ok, "真探针样本必须判红")
            _, out_fix = compile_probe(cc, tmp, "fixed", PROBE_ENUM_FIXED)
            res_fix = gate.scan_text(out_fix, REPO, REPO / "build")
            s.check(res_fix.n_runtime_errors == 0,
                    f"真探针（固定底层类型）应为 0 条，实为 {res_fix.n_runtime_errors}")
            ok, _ = gate.judge(gate.ctest_ok_fixture(res_fix), True, "", False, 0)
            s.check(ok, "真探针负控样本必须判绿")
            _, out_cln = compile_probe(cc, tmp, "clean", PROBE_CLEAN)
            res_cln = gate.scan_text(out_cln, REPO, REPO / "build")
            s.check(res_cln.n_runtime_errors == 0,
                    f"真探针（干净程序）应为 0 条，实为 {res_cln.n_runtime_errors}")

        # ── 15 工具自带的量具自检必须全绿且断言数达标 ────────────────────
        s.begin("CaseToolSelftestGreen")
        rc, out = run_cli(["--selftest"])
        s.check(rc == 0, f"工具 --selftest 应 rc=0，实为 {rc}")
        s.contains(out, "failed=0")
        s.contains(out, "asserts=")
        m = [ln for ln in out.splitlines() if "asserts=" in ln]
        s.check(bool(m), "自检输出应含断言计数行")
        if m:
            try:
                n = int(m[-1].split("asserts=")[1].split()[0])
            except (IndexError, ValueError):
                n = -1
            s.check(n >= 12, f"自检断言数应 ≥ 12，实为 {n}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestSanitizerGate: asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
