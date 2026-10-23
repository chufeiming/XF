#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/sanitizer_platform.py
#  模块:   tools / gate（G7 消毒器**平台探测**门禁 · `gate_sanitizer_platform`）
#  职责:   探测「本平台有无消毒器」并**如实上报**：无 ⇒ 打印 `SKIPPED(2)
#          reason=…` 且 rc=0；有 ⇒ **真跑消毒器档** ⇒ 违规 ⇒ rc=1（红）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这条门禁**（裁定 235 ③ · 方案 B）：正本 `24 篇 §8.4` 要求「消
#      毒器在本平台不可用时**如实报 SKIPPED(2)**，绝不静默通过」⇒ ⇒ 仓内必须有一
#      个**恒必跑**的门禁条目**产出**这个 SKIP(2)⇒ ⇒ 否则该口径只能靠 CI 里的**硬
#      编码文字**模拟（裁定 213 ⑥：「**无机制、只有输出**」）⇒ ⇒ **方案 B**：**不
#      碰** ctest 原生 `SKIP_RETURN_CODE`（那要改写 `tests/CMakeLists.txt:1315
#      -1316` 的既有纪律「rc=2 一律红」）⇒ 由**门禁自己**打印 `SKIPPED(2) reason
#      =…` 并 rc=0（该条判据 =「如实上报」⇒ 做对了 ⇒ 绿）。
#      **探测判据（独立 ⇒ 不是循环论证）**：**真命题** = 本平台存在一个能把 C++ 源
#      编译成**消毒器插桩**程序、并把它**跑起来**的工具链；**判据** = 用候选编译
#      器编译+链接一个**自包含**探针 TU（`-fsanitize=address -fsanitize=undefined
#      `）⇒ 跑它 ⇒ 退出码 0 + 探针标记已见 + 输出**无**消毒器诊断 ⇒ 平台**有**消
#      毒器。⇒ ⇒ **不是**「跑一次整档看返回码」（整档结论依赖消毒器是否存在 ⇒ 用
#      它判消毒器是否存在 ⇒ 自证 ⇒ 循环论证）；探针 TU **自包含** ⇒ 判据只取决
#      于工具链。**一条能证伪它的输入**：`--cc <拒绝 -fsanitize 的编译器>` ⇒ 必
#      须判「无消毒器」⇒ 打印 `SKIPPED(2)` 且 rc=0；反向 `--inject-ub`（注入有符
#      号溢出）⇒ 必须抓到那条 runtime error ⇒ rc=1（否则是**恒绿装饰**）。
#      **判据口径**：runtime error 条数 > 0 ⇒ 判红（**口径②**）⇒ **复用**
#      `tools/sanitizer_gate.py` 的正则与 `judge()`（不另写一份判据）⇒ ⚠ UBSan
#      默认 recover ⇒ 「退出码 0」**不能**当判据（口径①会假绿）。**探测自身失败
#      ⇒ 判红**（裁定 235 ③ ②）：找不到编译器 / 运行失败 ⇒ 基础设施错 ⇒ rc=2（仓
#      内约定：rc=2 = 门禁不可用 ⇒ ctest 判红）⇒ **不得**当作「不可用」跳过。
#      **覆盖缺口必须显式**：本平台**有**消毒器但**目标构型未施加** ⇒ 联合整档由
#      asan/ubsan/tsan 构型承载 ⇒ 本门禁**必须打印**这个缺口。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库  导出:   main() / probe_platform() / render_report()
#          / load_selftest()
#  不变量: ① 探测判据**不依赖**整档结论 ② 无消毒器 ⇒ `SKIPPED(2)` + rc=0
#          ③ 有消毒器 ⇒ 真跑插桩档 ⇒ 违规 ⇒ rc=1 ④ 探测自身失败 ⇒ rc=2（红）
#          ⑤ 输出**不含**时间戳、**不含**绝对路径 ⇒ 逐次逐字相同  线程: 单线程
#  变更:   2026-10-24 rev1 初版（GATE-REGISTER-MISSING 批 2 · 裁定 235 ③/⑤）
#          2026-10-24 rev2 补 `--selftest`（量具自检：四对照逐项断言退出码）⇒
#                          自检本体落在 `tools/sanitizer_selftest.py`（单文件
#                          ≤ 300 行 ⇒ 本文件不再增厚；本文件无行号被引用）
#===============================================================================
from __future__ import annotations

import argparse
import importlib.util
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

EXIT_GREEN, EXIT_RED, EXIT_INFRA = 0, 1, 2   # 2 = 门禁不可用 ⇒ ctest 判红
CANDIDATES = ("g++", "clang++", "c++", "gcc", "clang")

# ── 探针 TU（**自包含** · 不引用仓内任何代码 ⇒ 判据只取决于工具链）─────
PROBE_SRC = r"""
#include <cstdio>
int main() {
#if defined(XF_PROBE_INJECT_UB)
    /* 有符号整数溢出 ⇒ UBSan runtime error（默认 recover ⇒ 退出码仍 0
       ⇒ 口径①会假绿 ⇒ 必须靠口径②「runtime error 条数」抓到） */
    volatile int a = 2147483647;
    volatile int b = a + 1;
    std::printf("xf-probe-ub=%d\n", b);
#endif
    std::printf("xf-probe-ok\n");
    return 0;
}
"""
PROBE_MARK = "xf-probe-ok"

# ── 「编译失败是消毒器不可用」 vs 「是别的原因」的判别标记 ─────────────
NO_SAN_MARKERS = (
    "unrecognized option", "unrecognized command-line option",
    "unsupported option", "unknown argument", "unknown option",
    "cannot find -lasan", "cannot find -lubsan", "cannot find -ltsan",
    "undefined reference to __asan", "undefined reference to __ubsan",
    "libasan", "libubsan",
)


def load_sanitizer_gate(root: pathlib.Path):
    """加载 `tools/sanitizer_gate.py`（**复用**它的正则与 `judge()`）。"""
    path = root / "tools" / "sanitizer_gate.py"
    spec = importlib.util.spec_from_file_location("xf_sanitizer_gate", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def load_selftest(root: pathlib.Path):
    """加载 `tools/sanitizer_selftest.py`（**动态**载入 ⇒ 无静态依赖边）。

    ⚠ **为什么动态载入**（同 `load_sanitizer_gate()` 的理由）：`tools/` 内
      同层互不依赖（G4）⇒ 静态 `import` 会让依赖扫描看见一条同层边。
    """
    path = root / "tools" / "sanitizer_selftest.py"
    spec = importlib.util.spec_from_file_location("xf_sanitizer_selftest", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def compiler_banner(cc: str) -> str:
    try:
        p = subprocess.run([cc, "--version"], capture_output=True, text=True,
                           errors="replace", timeout=60)
        first = (p.stdout or "").strip().splitlines()
        return first[0].strip() if first else "(版本未知)"
    except Exception:                                   # pragma: no cover
        return "(版本未知)"


def no_san_reason(err: str) -> str:
    """编译失败 ⇒「平台无消毒器」（返回理由）还是「别的错」（返回空串）。"""
    low = err.lower()
    if not (any(m in low for m in NO_SAN_MARKERS) or "-fsanitize" in low):
        return ""
    if "libasan" in low or "-lasan" in low or "__asan" in low:
        return "libasan unavailable on this toolchain"
    if "libubsan" in low or "-lubsan" in low or "__ubsan" in low:
        return "libubsan unavailable on this toolchain"
    return "no -fsanitize= support in this toolchain"


def scan_diagnostics(sg, text: str, tmpdir: str) -> list:
    """扫消毒器诊断（UBSan / ASan / TSan）⇒ 逐条带**逐字内容**。

    ⚠ 临时目录路径必须**相对化**（否则输出含绝对路径且逐次不同 ⇒ 破坏
    「输出逐字可复现」这条承诺）。
    """
    out = []
    for line in text.splitlines():
        for kind, rx in (("UBSAN", sg.UBSAN_RE), ("ASAN", sg.ASAN_RE),
                         ("TSAN", sg.TSAN_RE)):
            if rx.match(line):
                out.append((kind, line.strip().replace(tmpdir, "<probe>")))
                break
    return out


def pick_compiler(cc_explicit: str) -> tuple:
    """候选编译器（`--cc` → `$CXX` → g++/clang++/c++/gcc/clang）⇒ 首个可用的。"""
    cands = []
    if cc_explicit:
        cands.append(cc_explicit)
    else:
        env = os.environ.get("CXX", "").strip()
        if env:
            cands.append(env)
        cands.extend(CANDIDATES)
    seen, uniq = set(), []
    for c in cands:
        if c and c not in seen:
            seen.add(c)
            uniq.append(c)
    for c in uniq:
        p = shutil.which(c)
        if p:
            return p, uniq
    return "", uniq


def probe_platform(root: pathlib.Path, cc_explicit: str,
                   inject_ub: bool) -> dict:
    """**探测**（独立判据）：本平台能否产出并运行一个消毒器插桩程序。

    返回 dict：`status` ∈ {capable, violation, no_sanitizer, infra}。
    """
    res = {"status": "infra", "reason": "", "cc": "", "banner": "",
           "compile_err": "", "run_rc": None, "marker": False, "diag": []}
    found, cands = pick_compiler(cc_explicit)
    if not found:
        res["reason"] = ("探测自身失败：找不到可用的 C++ 编译器（候选："
                         + ", ".join(cands) + "）⇒ 基础设施错 ⇒ 判红"
                         "（**不得**当作『本平台无消毒器』跳过）")
        return res
    res["cc"] = pathlib.Path(found).name
    res["banner"] = compiler_banner(found)
    with tempfile.TemporaryDirectory(prefix="xf-sanplat-") as tmp:
        src = pathlib.Path(tmp) / "probe.cpp"
        src.write_text(PROBE_SRC, encoding="utf-8")
        exe = pathlib.Path(tmp) / "probe.bin"
        cmd = [found, "-fsanitize=address", "-fsanitize=undefined", "-O0", "-g"]
        if inject_ub:
            cmd.append("-DXF_PROBE_INJECT_UB=1")
        cmd += ["-o", str(exe), str(src)]
        try:
            p = subprocess.run(cmd, capture_output=True, text=True,
                               errors="replace", timeout=300)
        except Exception as exc:                        # pragma: no cover
            res["reason"] = f"探测自身失败：插桩探针编译调用异常（{exc}）⇒ 判红"
            return res
        if p.returncode != 0:
            err = ((p.stdout or "") + (p.stderr or "")).strip()
            res["compile_err"] = err[-300:]
            reason = no_san_reason(err)
            if reason:
                res["status"] = "no_sanitizer"
                res["reason"] = reason
            else:
                res["reason"] = ("探测自身失败：插桩探针编译失败（错误与消毒器"
                                 "无关）⇒ 基础设施错 ⇒ 判红")
            return res
        env = dict(os.environ)
        # ⚠ `detect_leaks=0`：LSan 需要 ptrace，部分 CI 容器里不可用 ⇒
        #   **能力探测**不应因它失败（那不是「消毒器不可用」）。
        env["ASAN_OPTIONS"] = "detect_leaks=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1"
        try:
            r = subprocess.run([str(exe)], capture_output=True, text=True,
                               errors="replace", timeout=300, env=env)
        except subprocess.TimeoutExpired:
            res["reason"] = "探测自身失败：插桩探针运行超时 ⇒ 基础设施错 ⇒ 判红"
            return res
        out = (r.stdout or "") + (r.stderr or "")
        res["run_rc"] = r.returncode
        res["marker"] = PROBE_MARK in out
        try:
            res["diag"] = scan_diagnostics(load_sanitizer_gate(root), out, tmp)
        except Exception as exc:                        # pragma: no cover
            res["reason"] = (f"探测自身失败：判据模块加载失败（{exc}）⇒ "
                             "基础设施错 ⇒ 判红")
            return res
        if res["diag"]:
            # ⚠ 插桩程序**报了诊断** ⇒ 消毒器真的在工作（口径②抓到）
            #   ⇒ 判红（这是「消毒器有缺陷」或注入对照的阳性结果）。
            res["status"] = "violation"
            return res
        if r.returncode != 0 or not res["marker"]:
            res["reason"] = (f"探测自身失败：插桩探针运行异常（退出码 "
                             f"{r.returncode} · 探针标记 {res['marker']}）"
                             "⇒ 基础设施错 ⇒ 判红")
            return res
    res["status"] = "capable"
    return res


def config_sanitizers(build: pathlib.Path) -> list:
    """目标构型的 `XF_SANITIZE` 取值（空 ⇒ 该构型**未施加**消毒器）。"""
    cache = build / "CMakeCache.txt"
    if not cache.is_file():
        return []
    try:
        text = cache.read_text(encoding="utf-8", errors="replace")
    except OSError:                                     # pragma: no cover
        return []
    for line in text.splitlines():
        if line.startswith("XF_SANITIZE:"):
            val = line.split("=", 1)[1].strip()
            return [s.strip() for s in val.split(",") if s.strip()]
    return []


def render_report(probe: dict, san: list, flags: dict, verdict: bool,
                  reasons: list, root: pathlib.Path, build: pathlib.Path) -> str:
    """渲染报告（**不含时间戳、不含绝对路径** ⇒ 逐次逐字相同）。"""
    L = ["XF 消毒器平台探测门禁 · gate_sanitizer_platform", "=" * 72]
    st = probe["status"]
    if st in ("no_sanitizer", "infra"):
        head = "**无消毒器**" if st == "no_sanitizer" else "**探测自身失败**"
        L += [f"平台探测      : {head}（{probe['reason']}）",
              f"编译器        : {probe['cc'] or '(未找到)'}"]
        if probe["compile_err"]:
            L.append("编译器输出    : " + probe["compile_err"].replace("\n", " | "))
        if st == "no_sanitizer":
            L += ["判据口径      : 口径②（runtime error 条数 > 0 ⇒ 判红）", "",
                  f"SKIPPED(2) reason={probe['reason']}",
                  f"gate_sanitizer_platform SKIP (reason: {probe['reason']})", "",
                  "判定          : 绿（如实上报 ⇒ 本平台无消毒器 ⇒ 整档不适用）"]
        else:
            L += ["", f"gate_sanitizer_platform FAIL (reason: {probe['reason']})",
                  "", "判定          : 红（基础设施错 ⇒ 不得当作『不可用』跳过）"]
        return "\n".join(L)
    try:
        bdisp = build.resolve().relative_to(root.resolve()).as_posix() or "."
    except ValueError:
        bdisp = build.name
    L += [f"平台探测      : **有消毒器**（{probe['cc']} · {probe['banner']}）",
          "探针旗串      : -fsanitize=address -fsanitize=undefined"
          "（各自独立列表元素 · 不用合并形态）",
          f"探针运行      : 退出码 {probe['run_rc']} · 探针标记 "
          f"{'已见' if probe['marker'] else '未见'}",
          f"runtime error : {len(probe['diag'])} 条"]
    if probe["diag"]:
        L += ["", "runtime error 命中（逐条 · 逐字内容）："]
        L += [f"  [{k}] {t}" for k, t in probe["diag"]]
    L.append(f"目标构型      : {bdisp} · XF_SANITIZE={','.join(san) if san else '(空)'}")
    if san:
        L.append(f"旗串自检      : 来源 {flags.get('source', '?')} · 编译命令 "
                 f"{flags.get('total', 0)} 条 ⇒ {'通过' if flags.get('ok') else '未通过'}")
    else:
        L += ["旗串自检      : 不适用（目标构型**未施加**消毒器）",
              "覆盖缺口      : 联合整档（`tools/sanitizer_gate.py`）由 "
              "asan/ubsan/tsan 构型承载 ⇒ 本门禁**只**跑上面那一档"]
    if reasons:
        L += ["", "判红理由："] + [f"  · {r}" for r in reasons]
    L += ["", f"判定          : {'绿（门禁通过）' if verdict else '红（门禁不通过）'}",
          f"gate_sanitizer_platform {'PASS' if verdict else 'FAIL'} (reason: "
          f"{'sanitizer capability present' if verdict else 'sanitizer violation detected'})"]
    return "\n".join(L)


def main() -> int:
    ap = argparse.ArgumentParser(
        prog="sanitizer_platform.py",
        description="XF 消毒器平台探测门禁（gate_sanitizer_platform）："
                    "无消毒器 ⇒ 如实报 SKIPPED(2) 且 rc=0；有 ⇒ 真跑消毒器档。")
    ap.add_argument("--root", default="",
                    help="仓库根目录（默认：脚本所在仓库的根）")
    ap.add_argument("--build-dir", default="",
                    help="目标构型目录（默认 <root>/build/dev）—— 核对该构型"
                         "是否施加了消毒器（旗串自检）")
    ap.add_argument("--cc", default="",
                    help="探测用编译器（默认 $CXX → g++/clang++/c++/gcc/clang）")
    ap.add_argument("--inject-ub", action="store_true",
                    help="**量具自检钩子**：在探针内注入有符号溢出 ⇒ 门禁必须"
                         "抓到它并判红（阳性对照用）")
    ap.add_argument("--selftest", action="store_true",
                    help="量具自检：四个对照（无消毒器 / 有消毒器 / 探测自身失败 /"
                         " 注入违规）逐项断言退出码（沙箱只落系统临时目录）")
    args = ap.parse_args()
    root = pathlib.Path(args.root).resolve() if args.root else \
        pathlib.Path(__file__).resolve().parents[1]
    build = pathlib.Path(args.build_dir).resolve() if args.build_dir else \
        root / "build" / "dev"
    if args.selftest:
        # ⚠ 自检走**真实 CLI 路径**（子进程跑本脚本自身）⇒ 判据不靠蒙混。
        st = load_selftest(root)
        return st.run_selftest(root, pathlib.Path(__file__).resolve(),
                                pick_compiler("")[0])
    probe = probe_platform(root, args.cc, args.inject_ub)
    if probe["status"] == "no_sanitizer":
        print(render_report(probe, [], {}, True, [], root, build))
        return EXIT_GREEN
    if probe["status"] == "infra":
        print(render_report(probe, [], {}, False, [], root, build), file=sys.stderr)
        return EXIT_INFRA
    # ── 有消毒器 ⇒ **真跑消毒器档**（插桩探针）+ 旗串自检 ⇒ 判定 ─────────
    sg = load_sanitizer_gate(root)
    san = config_sanitizers(build)
    flags = {"source": "?", "total": 0, "ok": True, "reason": "不适用"}
    if san:
        flags = sg.check_sanitizer_flags(build, san)
    res = sg.ScanResult()
    res.ctest_total, res.ctest_failed, res.ctest_started = 1, 0, 1
    for kind, text in probe["diag"]:
        res.findings.append(sg.Finding(kind=kind, path="probe.cpp", line=0,
                                       col=0, text=text, test="sanitizer_platform"))
    verdict, reasons = sg.judge(res, flags["ok"], flags["reason"], False,
                                probe["run_rc"] if probe["run_rc"] is not None else 1)
    print(render_report(probe, san, flags, verdict, reasons, root, build))
    return EXIT_GREEN if verdict else EXIT_RED


if __name__ == "__main__":
    sys.exit(main())
