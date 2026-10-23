#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/sanitizer_selftest.py
#  模块:   tools / gate（G7 消毒器**平台探测**门禁 · `--selftest` 量具自检）
#  职责:   给 `tools/sanitizer_platform.py` 提供 `--selftest`：四个对照
#          （无消毒器 / 有消毒器 / 探测自身失败 / 注入违规）逐项断言退出码
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这一档**（`tools/lint.py` 头注纪律：每条门禁规则都必须有
#      一条能触发它的反例测试，否则该规则视为「未验证」）：平台探测门禁有
#      **四条互不相同**的出口 —— 无消毒器（绿 + `SKIPPED(2)`）/ 有消毒器且无
#      违规（绿）/ **探测自身失败**（红）/ **注入违规**（红）⇒ ⇒ 这四条出口若
#      没有反例覆盖，门禁就可能退化成「恒绿装饰」（每次都打印 PASS）。
#      **为什么用假编译器**（而不是只用真编译器）：四条出口必须**恒必跑** ⇒
#      若依赖「本平台恰好有消毒器」，则无消毒器的平台上四个对照跑不了 ⇒
#      判据随平台变形 ⇒ 不可持续验证。⇒ ⇒ 假编译器**只替换工具链**，被测的
#      判据（`probe_platform()` 的状态判定 + `tools/sanitizer_gate.py` 的
#      `judge()`）一行未动 ⇒ 判据仍是真判据，不是「自己判定自己」。
#      ⚠ **真工具链对照**另跑一条（用本机真实编译器）⇒ 证明「平台能力探测」
#      这条链也是通的；本平台无可用编译器时该条记「**未验证**」（**不计入
#      断言**）⇒ 四个对照的断言**一条不减**（不因平台能力放宽判据）。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（os/pathlib/shutil/subprocess/sys/tempfile）
#  导出:   run_selftest()
#  不变量: ① 沙箱只落**系统临时目录** ⇒ 主树 `src/` `include/` **只读**
#          ② 四个对照**恒必跑**（不因平台能力而跳过）
#          ③ **主树只读**：自检前后 `src/` + `include/` 的文件集合逐项相同
#          ④ 断言只许变严：任一对照不符 ⇒ 退出码非 0（不放宽任何一条）
#  线程:   单线程
#  变更:   2026-10-24 rev1 初版（GATE-REGISTER-MISSING 批 2 · 裁定 235 ③/⑤）
#===============================================================================
from __future__ import annotations

import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

EXIT_GREEN, EXIT_RED, EXIT_INFRA = 0, 1, 2   # 2 = 门禁不可用 ⇒ ctest 判红

# ── 假编译器 ①：拒绝 `-fsanitize` ⇒「本平台无消毒器」──────────────────
FAKE_NO_SAN = """#!/bin/sh
echo "$0: error: unrecognized command-line option '-fsanitize=address'" >&2
exit 1
"""

# ── 假编译器 ②：产出「可跑的插桩探针」────────────────────────────────
# ⚠ 带 `-DXF_PROBE_INJECT_UB` ⇒ 探针打印一条 **UBSan 形态**的诊断行（形态与
#   `tools/sanitizer_gate.py` 的 `UBSAN_RE` 一致）⇒ 门禁必须抓到它并判红。
FAKE_CAPABLE = """#!/bin/sh
out=""
prev=""
for a in "$@"; do
  if [ "$prev" = "-o" ]; then out="$a"; fi
  prev="$a"
done
[ -n "$out" ] || exit 2
{
  echo '#!/bin/sh'
  echo 'echo "xf-probe-ok"'
} > "$out"
if echo "$@" | grep -q 'XF_PROBE_INJECT_UB'; then
  {
    echo '#!/bin/sh'
    echo 'echo "probe.cpp:8:24: runtime error: signed integer overflow: 2147483647 + 1"'
    echo 'echo "xf-probe-ok"'
  } > "$out"
fi
chmod +x "$out"
exit 0
"""


def _gate(gate: pathlib.Path, root: pathlib.Path, build: pathlib.Path,
          extra: list) -> tuple:
    """走**真实 CLI 路径**跑一遍门禁（子进程跑被测脚本自身 ⇒ 判据不靠蒙混）。"""
    cmd = [sys.executable, str(gate), "--root", str(root),
           "--build-dir", str(build)] + list(extra)
    proc = subprocess.run(cmd, capture_output=True, text=True,
                          errors="replace", timeout=900)
    return proc.returncode, (proc.stdout or "") + (proc.stderr or "")


def _tree_names(root: pathlib.Path) -> set:
    """`src/` + `include/` 下的文件**相对路径集合**（用于「主树只读」自证）。"""
    out = set()
    for sub in ("src", "include"):
        base = root / sub
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if path.is_file():
                out.add(path.relative_to(root).as_posix())
    return out


def run_selftest(root: pathlib.Path, gate: pathlib.Path, real_cc: str) -> int:
    """量具自检：四个对照逐项断言退出码（任一不符 ⇒ 非 0）。"""
    checks = []

    def expect(name: str, ok: bool, detail: str = "") -> None:
        checks.append((name, bool(ok), detail))

    print("sanitizer_platform --selftest: 量具自检（四对照 · 走真实 CLI 路径）")
    print(f"sanitizer_platform --selftest: 被测脚本 = {gate.name}"
          "（沙箱只落系统临时目录 ⇒ 主树 src/ 只读）")
    if os.name != "posix":
        print("sanitizer_platform --selftest: ✘ 本自检需 POSIX shell 构造假编译器"
              "（本平台 os.name != 'posix'）⇒ 门禁不可用 ⇒ 判红", file=sys.stderr)
        return EXIT_INFRA

    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_sanplat_selftest_"))
    try:
        nosan = tmp / "fake_nosan_cc"
        nosan.write_text(FAKE_NO_SAN, encoding="utf-8")
        nosan.chmod(0o755)
        capable = tmp / "fake_capable_cc"
        capable.write_text(FAKE_CAPABLE, encoding="utf-8")
        capable.chmod(0o755)
        # ⚠ 目标构型指向**临时区** ⇒ 不读主树的 `build/dev` ⇒ 主树全程只读
        build = tmp / "build"
        build.mkdir(parents=True, exist_ok=True)
        before = _tree_names(root)

        # ── ① 无消毒器（假编译器拒绝 -fsanitize）⇒ 绿 + `SKIPPED(2)` ────
        rc, out = _gate(gate, root, build, ["--cc", str(nosan)])
        expect("① 无消毒器 ⇒ 退出码 0（如实上报 ⇒ 绿）", rc == 0, f"rc={rc}")
        expect("① 无消毒器 ⇒ 正文含 `SKIPPED(2) reason=…`",
               "SKIPPED(2) reason=" in out, "未打印 SKIPPED(2) 标记")

        # ── ② 有消毒器且无违规（假编译器产出干净探针）⇒ 绿 + PASS ────────
        rc, out = _gate(gate, root, build, ["--cc", str(capable)])
        expect("② 有消毒器且无违规 ⇒ 退出码 0", rc == 0, f"rc={rc}")
        expect("② 有消毒器且无违规 ⇒ 结论行为 `gate_sanitizer_platform PASS`",
               "gate_sanitizer_platform PASS" in out, "未打印 PASS 结论行")

        # ── ③ 探测自身失败（--cc 指向不存在的编译器）⇒ **判红**，不得 SKIP ─
        rc, out = _gate(gate, root, build,
                        ["--cc", str(tmp / "no_such_compiler_xyz")])
        expect("③ 探测自身失败 ⇒ 退出码非 0（基础设施错 ⇒ 判红）", rc != 0,
               f"rc={rc}")
        expect("③ 探测自身失败 ⇒ 结论行为 FAIL 且**不得**出现 `SKIPPED(2)`",
               "gate_sanitizer_platform FAIL" in out and "SKIPPED(2)" not in out,
               "未判红，或被当成了『不可用』跳过")

        # ── ④ 注入违规（`--inject-ub` ⇒ 探针产出 runtime error）⇒ 判红 ────
        rc, out = _gate(gate, root, build,
                        ["--cc", str(capable), "--inject-ub"])
        expect("④ 注入违规 ⇒ 退出码 1（抓到 runtime error ⇒ 判红）", rc == 1,
               f"rc={rc}")
        expect("④ 注入违规 ⇒ 结论行为 FAIL（不是恒绿装饰）",
               "gate_sanitizer_platform FAIL" in out and "SKIPPED(2)" not in out,
               "未判红，或被当成了『不可用』跳过")

        # ── ⑤ 真工具链对照（真实编译器）⇒ 绿，且如实自报能力 ──────────────
        if not real_cc:
            print("sanitizer_platform --selftest: ⑤ 真工具链对照 · **未验证**"
                  "（本平台无可用 C++ 编译器 ⇒ 该对照不适用；四个对照的断言不减）")
        else:
            rc, out = _gate(gate, root, build, [])
            expect("⑤ 真工具链 ⇒ 退出码 0（能力探测链通）", rc == 0, f"rc={rc}")
            expect("⑤ 真工具链 ⇒ 如实自报能力（PASS 或 `SKIPPED(2)`）",
                   "gate_sanitizer_platform PASS" in out
                   or "SKIPPED(2) reason=" in out,
                   "既未报 PASS 也未报 SKIPPED(2)")

        # ── ⑥ 主树只读自证 ────────────────────────────────────────────────
        after = _tree_names(root)
        expect("⑥ 主树只读（自检前后 `src/` + `include/` 文件集合相同）",
               after == before,
               f"新增 {len(after - before)} 个 / 丢失 {len(before - after)} 个")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    failed = [c for c in checks if not c[1]]
    print("sanitizer_platform: === 自测结束 ===")
    for name, ok, detail in checks:
        mark = "PASS" if ok else "FAIL"
        line = f"  [{mark}] {name}"
        if detail and not ok:
            line += f" —— {detail}"
        print(line)
    print(f"sanitizer_platform: selftest 断言 {len(checks)} 项，失败 {len(failed)} 项")
    if failed:
        print("sanitizer_platform: ⚠ **门禁自检失败 ⇒ 量具失能**（见上方 FAIL 行）",
              file=sys.stderr)
        return EXIT_RED
    return EXIT_GREEN
