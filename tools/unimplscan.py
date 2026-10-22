#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/unimplscan.py
#  模块:   tools / gate（G12 未达标实现检测）
#  职责:   检测「进了构建但只有桩 / 只有声明 / 无对应测试」的实现缺口
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **这条门禁的由来是一次真实事故**：W1-O800 批次里，一份 3000 行的
#      L2 稀疏实现（Csr/Ordering/Oper）零告警编译通过、四道门禁全绿，
#      我据此判断"可交付"。接入自己的单元测试后**段错误**。
#
#      ⇒ 推出一条纪律：**"能编译 + 门禁全绿" 不等于 "能工作"**。
#        一个实现可交付，至少还要满足下面三条中的两条：
#          ① 有**非桩**的对应实现文件，且**有引用它的测试目标**；
#          ② 该测试目标在 ctest 中被注册（不是"存在但没跑"）；
#          ③ 该测试目标最近一次 ctest 结果是 Passed。
#
#      本脚本只做 ①②（静态可判），③ 交给 ctest 本身。
#      **本门禁不判红**——它只**报告**，因为"尚未实现"不是错误，
#      误报成红会让人学会忽略它（`24 篇 §8`：假红比缺失更危险）；**例外
#      （只加严）**：前提缺失 ⇒ 判红（见 `run()` 末尾的守卫）。
#
#  规则号 `U0xx`（独立编号空间，见 `01 篇 §2`）
#===============================================================================
from __future__ import annotations

import argparse
import pathlib
import re
import sys

# 生成器产的桩带这个哨兵
STUB_MARKER = "XF_STUB_GENERATED"

# 从 CMakeLists 里提取 add_executable 的目标名
EXE_RE = re.compile(r"add_executable\s*\(\s*(\w+)")
# 提取 add_test(NAME ...)
TEST_RE = re.compile(r"add_test\s*\(\s*NAME\s+(\w+)")
# 头文件里 `extern "C"` 之外的功能入口（粗判：以 Xf 开头且后跟 _）
ENTRY_RE = re.compile(r"^\s*(?:void|int32_t|int64_t|double|const char\*|XfStatus)\s+(Xf[A-Za-z0-9_]+)\s*\(",
                      re.M)


def collect_executables(root: pathlib.Path) -> tuple[set[str], set[str]]:
    exes: set[str] = set()
    tests: set[str] = set()
    for cf in list((root / "tests").glob("CMakeLists.txt")) + [root / "tests" / "CMakeLists.txt"]:
        if not cf.is_file():
            continue
        text = cf.read_text(encoding="utf-8", errors="replace")
        exes |= set(EXE_RE.findall(text))
        tests |= set(TEST_RE.findall(text))
    return exes, tests


def collect_real_impls(src: pathlib.Path) -> set[str]:
    """非桩的 .cpp 里定义的 Xf 入口名集合。"""
    names: set[str] = set()
    if not src.is_dir():
        return names
    for f in src.rglob("*.cpp"):
        try:
            text = f.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        if STUB_MARKER in text:
            continue
        names |= set(ENTRY_RE.findall(text))
    return names


def collect_entries(inc: pathlib.Path) -> set[str]:
    names: set[str] = set()
    if not inc.is_dir():
        return names
    for f in inc.rglob("*.h"):
        try:
            text = f.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        names |= set(ENTRY_RE.findall(text))
    return names


def run(root: pathlib.Path) -> int:
    exes, tests = collect_executables(root)
    # CMake 的 `foreach` + 变量插值（如 `xf_tests_numeric_${_s}`）静态不可解析。
    # 宁可标"不可判"，也不把截断结果当事实——那正是本工具要防的失效。
    exes_var = {e for e in exes if not e.isidentifier()}
    tests_var = {t for t in tests if not t.isidentifier()}
    exes -= exes_var
    tests -= tests_var
    real = collect_real_impls(root / "src")
    declared = collect_entries(root / "include" / "XF")

    implemented = real & declared
    unimplemented = declared - real

    print(f"unimplscan: 公共头入口 {len(declared)} / 非桩实现覆盖 {len(implemented)} "
          f"/ 仅桩 {len(unimplemented)}")
    print(f"unimplscan: 测试目标 {len(exes)} 个，ctest 用例 {len(tests)} 个")

    # ⚠ **不做"目标名 ↔ 用例名"的启发式匹配**（子串/后缀）。
    #   命名约定会变，改约定就会让匹配悄悄失效——而门禁"失效且不报错"
    #   正是本工具要防的那一类。改为**两侧都列出来，由人核对**。
    print(f"  测试目标 : {sorted(exes)}")
    print(f"  ctest 用例: {sorted(tests)}")
    if exes_var or tests_var:
        print(f"  [U000] 因 CMake 变量插值静态不可判的目标: "
              f"{sorted(exes_var | tests_var)}（需人工核对）")
    if exes and tests:
        print(f"  [U001] 测试目标 {len(exes)} 个 vs ctest 用例 {len(tests)} 个 —— "
              f"**数量必须人工核对**；本工具不做名字启发式匹配"
              f"（命名约定一变，匹配就会悄悄失效）")

    if implemented:
        print(f"  [U002] 已有非桩实现的入口 {len(implemented)} 个"
              f"（**这些必须有对应测试**，否则就是 D-01 那类「能编译、门禁全绿、跑不起来」）")
    print("  [U003] 仅桩的入口 "
          f"{len(unimplemented)} 个 —— 这是**进度事实**，不是缺陷")
    return _verdict(root, declared, real, exes, tests)


def _verdict(root: pathlib.Path, declared: set[str], real: set[str],
             exes: set[str], tests: set[str]) -> int:
    """前提守卫：**三层判据前提缺失 ⇒ 判红**；否则维持「只报告不判红」。

    ⚠ **本工具的契约**：正常情况下**只报告不判红**（"尚未实现"不是错误）。
      但**前提缺失时必须判红**——否则「公共头入口 0 / 非桩实现 0」会被读成
      「一切正常」，而实际上门禁**什么都没检查**（假绿，`24 篇 §8`）。
      ⇒ 与 `tools/depscan.py` 的「扫描基数为 0 ⇒ 判红」同款纪律。

    ⚠ 三层前提（各对应本工具的一个判据源，缺一即判红）：
      ① **公共头层** `include/XF` —— U00x 的「公共头入口」集合来源；
      ② **实现层** `src/` —— U00x 的「非桩实现覆盖」集合来源；
      ③ **测试层** `tests/CMakeLists.txt` —— U00x 的「测试目标 / ctest 用例」来源。
    """
    reasons = []
    if not (root / "include" / "XF").is_dir() or not declared:
        reasons.append("公共头层缺失或为空（include/XF）")
    if not (root / "src").is_dir() or not real:
        reasons.append("实现层缺失或为空（src/）")
    if not (root / "tests").is_dir() or not exes or not tests:
        reasons.append("测试层缺失或为空（tests/CMakeLists.txt）")
    if reasons:
        print(f"unimplscan: 前提缺失 {len(reasons)} 处（" + "；".join(reasons) + "）"
              "—— 门禁未覆盖完整判据面 ⇒ 判红")
        return 1
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="XF G12 未达标实现检测（只报告不判红）")
    ap.add_argument("--root", default=".")
    args = ap.parse_args()
    return run(pathlib.Path(args.root).resolve())


if __name__ == "__main__":
    sys.exit(main())
