#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestTypedefProse.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   G6-prose 回调 typedef 散文承诺门禁（`tools/typedef_prose.py`）的
#          **反例自测**：证明每一条「新增即红」的承诺都真能触发（XF 门禁纪律：
#          任何一条规则的"新增即红"承诺，都必须有一条能触发它的反例测试，
#          否则该规则视为未验证）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个文件**：XF 的门禁最怕「假绿」——规则写在纸上、名字挂在
#      门禁表上，却没有任何一条能触发它的反例 ⇒ 门禁坏了也没人知道。本文件是
#      `tools/typedef_prose.py` 的反例集：**每条判据至少一条会红的反例 +
#      一条不该红的阴性对照**，且**每组变异都先证明变红、再撤销证明变绿**。
#
#      **被测的盲区**：`tools/prose_matrix_check.py`（PM 门禁）只把「入口」
#      与**失败矩阵**逐行对账 ⇒ 回调 typedef **不在失败矩阵里** ⇒ 它们
#      `@return` 散文**承诺了哪些状态码**这件事**不被任何门禁冻结**。
#      `CaseSignatureGateIsBlindToProse` 把这条互补关系**锁成断言**：散文层
#      改动 ⇒ `tools/abi.py` 放行（绿）、本门禁判红（红）⇒ 两门禁互补而非
#      重叠。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库；
#      镜像树用**最小公共头**（一个状态码登记表 + 四个回调 typedef）⇒ 判据
#      行为与真实公共头同构，但不受真实公共头演化的影响。
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（contextlib/io/pathlib/shutil/sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 每条判据至少一条会红的反例 + 一条不该红的阴性对照
#          ③ 每组变异**先红后绿**（变红 ⇒ 撤销 ⇒ 变绿）
#          ④ 输出逐次相同（不含时间戳/绝对路径）
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G6-prose 反例集：TP001 未登记的码、TP002 删码/
#                          改码名、新增无 @return 的回调（合法）、同名 typedef
#                          ⇒ exit 2、删 P 行 ⇒ 回到默认档、删 R 行 ⇒ 恢复判红、
#                          默认档两级行为、阴性对照、确定性、真实仓库绿）
#===============================================================================
from __future__ import annotations

import contextlib
import io
import pathlib
import shutil
import sys
import tempfile

REPO = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools"))

import abi            # noqa: E402  （G5 主门禁：本文件要验证两门禁的互补关系）
import typedef_prose  # noqa: E402  （被测门禁）

# ── 最小状态码登记表（公共头 `include/XF/Core/Status.h` 的镜像）────────────
SAMPLE_STATUS = """/*==============================================================================
 *  XF — 最小状态码登记表（门禁反例测试用）
 *============================================================================*/
#ifndef XF_CORE_STATUS_H
#define XF_CORE_STATUS_H

#define XF_SEG_CORE   0x0000
#define XF_MAKE_STATUS(seg, no) ((seg) << 16 | (no))

#define XF_OK                (0)
#define XF_BAD_PARAM         XF_MAKE_STATUS(XF_SEG_CORE, 1)
#define XF_OVERFLOW          XF_MAKE_STATUS(XF_SEG_CORE, 2)

#endif /* XF_CORE_STATUS_H */
"""

# ── 最小公共头：四个回调 typedef（契约级三个 + 默认档一个）────────────────
SAMPLE_HEADER = """/*==============================================================================
 *  XF — 最小公共头（门禁反例测试用）
 *============================================================================*/
#ifndef XF_SAMPLE_H
#define XF_SAMPLE_H

#define XF_VERSION_MAJOR 0
#define XF_VERSION_MINOR 1
#define XF_VERSION_PATCH 0

/**
 * @brief 样例回调（宿主实现）。[STABLE]
 * @param[in] ctx 回调上下文。
 * @return XF_OK；参数非法返回 XF_BAD_PARAM。
 */
typedef int32_t (*XfSampleFn)(void* ctx);

/**
 * @brief 样例回调二（**必填**）。[STABLE]
 * @return XF_OK。
 */
typedef int32_t (*XfSampleFn2)(void* ctx);

/**
 * @brief 不承诺任何码的回调（散文无 `@return`）。
 */
typedef void (*XfSampleSilentFn)(void* ctx);

/**
 * @brief 默认档回调（承诺码集合**未冻结**）。[STABLE]
 * @return XF_OVERFLOW。
 */
typedef int32_t (*XfSampleAdvisoryFn)(void* ctx);

#endif /* XF_SAMPLE_H */
"""

# ── 同名 typedef（重复声明）────────────────────────────────────────────────
DUP_HEADER = """/*==============================================================================
 *  XF — 最小公共头（同名回调 typedef ⇒ 承诺集归属有歧义）
 *============================================================================*/
#ifndef XF_DUP_H
#define XF_DUP_H

/**
 * @brief 同名回调（**与 Sample.h 里的重名** ⇒ 门禁不可用）。
 * @return XF_OK。
 */
typedef int32_t (*XfSampleFn)(void* ctx);

#endif /* XF_DUP_H */
"""

# ── 无关文件（阴性对照用）──────────────────────────────────────────────────
UNRELATED = "/* 无关文件：改它不应触发本门禁。 */\n"

SAMPLE_FN = "typedef int32_t (*XfSampleFn)(void* ctx);"
SAMPLE_ADVISORY = "typedef int32_t (*XfSampleAdvisoryFn)(void* ctx);"
RET_BAD_PARAM = " * @return XF_OK；参数非法返回 XF_BAD_PARAM。"

ADVISORY_REASON = "承诺码集合**未冻结**（测试用登记）"


class Result:
    """一次工具调用的结果（退出码 + 输出）。"""

    __slots__ = ("code", "out")

    def __init__(self, code: int, out: str) -> None:
        self.code = code
        self.out = out


def run_gate(root: pathlib.Path, extra: list) -> Result:
    """在沙箱树里跑 `tools/typedef_prose.py`（走真实 CLI 路径 ⇒ 退出码可测）。"""
    argv = sys.argv
    sys.argv = ["typedef_prose.py"] + extra + ["--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = typedef_prose.main()
    finally:
        sys.argv = argv
    return Result(code, buf.getvalue())


def run_g5(root: pathlib.Path) -> Result:
    """在沙箱树里跑 G5（`tools/abi.py`）⇒ 验证两门禁的互补关系。"""
    argv = sys.argv
    sys.argv = ["abi.py", "--check", "--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = abi.main()
    finally:
        sys.argv = argv
    return Result(code, buf.getvalue())


def make_tree(base: pathlib.Path) -> pathlib.Path:
    """造一棵最小沙箱树（公共头 + 状态码登记表 + 已接受的基线）。"""
    inc = base / "include" / "XF"
    (inc / "Core").mkdir(parents=True, exist_ok=True)
    (inc / "Core" / "Status.h").write_text(SAMPLE_STATUS, encoding="utf-8")
    (inc / "Sample.h").write_text(SAMPLE_HEADER, encoding="utf-8")
    (base / "docs" / "ABI").mkdir(parents=True, exist_ok=True)
    write_baseline(base)
    # G5 的基线：让 G5 也能跑（否则 G5 报「基线不存在」⇒ 不是可比对照）
    (base / "docs" / "ABI" / "XF_0.1.0-abi.txt").write_text(
        abi.snapshot(base), encoding="utf-8")
    return base


def write_baseline(base: pathlib.Path) -> None:
    """按当前沙箱树生成基线（**默认档登记一并写进基线** ⇒ 判据在表里）。"""
    typedefs, _registry, ver, _n = typedef_prose.collect(base)
    rows = {t.name: ADVISORY_REASON for t in typedefs
            if t.name == "XfSampleAdvisoryFn"}
    text = typedef_prose.render(typedefs, ver, rows)
    (base / "docs" / "ABI" / f"XF_{ver}-typedef-prose.txt").write_text(
        text, encoding="utf-8")


def write_header(base: pathlib.Path, text: str) -> None:
    (base / "include" / "XF" / "Sample.h").write_text(text, encoding="utf-8")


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


def main() -> int:
    s = Suite()
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_typedef_prose_"))
    try:
        base = make_tree(tmp / "base")

        # ── 0 对照：零变异 ⇒ 绿 ───────────────────────────────────────────
        s.begin("CaseBaselineGreen")
        r = run_gate(base, ["--check"])
        s.check(r.code == 0, f"零变异应 exit=0，实为 {r.code}")
        s.contains(r.out, "散文承诺一致")
        s.check("XfSampleFn" not in r.out.split("默认档登记")[-1],
                "契约级 typedef 不应出现在默认档登记里")

        # ── 1 TP001：承诺一个**未登记**的码 ⇒ 红 ───────────────────────────
        s.begin("CaseUnregisteredCodeIsRed")
        tree = tmp / "m_tp001"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            RET_BAD_PARAM,
            " * @return XF_OK；参数非法返回 XF_BAD_PARAM；其它返回 XF_NOT_A_CODE。"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"承诺未登记的码应 exit=1，实为 {r.code}")
        s.contains(r.out, "TP001")
        s.contains(r.out, "XF_NOT_A_CODE")
        # 撤销 ⇒ 变绿
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销未登记码后应 exit=0，实为 {r.code}")

        # ── 2 TP002：删掉一个承诺码 ⇒ 红（契约级）────────────────────────
        s.begin("CasePromiseCodeRemovedIsRed")
        tree = tmp / "m_del"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            RET_BAD_PARAM, " * @return XF_OK。"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"删掉承诺码应 exit=1，实为 {r.code}")
        s.contains(r.out, "TP002")
        s.contains(r.out, "公共面契约漂移")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销删码后应 exit=0，实为 {r.code}")

        # ── 3 TP002：改一个承诺码的名字 ⇒ 红（契约级）────────────────────
        s.begin("CasePromiseCodeRenamedIsRed")
        tree = tmp / "m_ren"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            RET_BAD_PARAM, " * @return XF_OK；参数非法返回 XF_OVERFLOW。"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"改承诺码名应 exit=1，实为 {r.code}")
        s.contains(r.out, "XF_OVERFLOW")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销改名后应 exit=0，实为 {r.code}")

        # ── 4 阴性对照：新增一个**无 `@return`** 的回调 ⇒ 合法，不该红 ────
        s.begin("CaseNewSilentTypedefIsLegal")
        tree = tmp / "m_new"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "#endif /* XF_SAMPLE_H */",
            "/**\n * @brief 新增回调（散文**不承诺任何码**）。\n */\n"
            "typedef void (*XfSampleNewSilentFn)(void* ctx);\n\n"
            "#endif /* XF_SAMPLE_H */"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0,
                f"新增无 @return 的回调应 exit=0（合法），实为 {r.code}")
        r = run_gate(tree, ["--check", "--strict"])
        s.check(r.code == 0,
                f"新增无 @return 的回调在 `--strict` 下也不该红，实为 {r.code}")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 5 同名 typedef ⇒ 门禁不可用（退出码 2，不猜）──────────────────
        s.begin("CaseDuplicateTypedefIsExit2")
        tree = tmp / "m_dup"
        shutil.copytree(base, tree)
        (tree / "include" / "XF" / "Dup.h").write_text(DUP_HEADER,
                                                       encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"同名回调 typedef 应 exit=2（门禁不可用），"
                             f"实为 {r.code}")
        s.contains(r.out, "同名回调 typedef")
        (tree / "include" / "XF" / "Dup.h").unlink()
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销同名后应 exit=0，实为 {r.code}")

        # ── 6 删掉基线里的一行 ⇒ 该条回到默认档位 ───────────────────────
        #   6a 删 `P` 行（承诺码集合登记行）⇒ 未登记 ⇒ **默认档**：
        #      变化默认**不判红**（只提示），`--strict` 判红。
        s.begin("CaseRemovePromiseRowFallsBackToDefaultTier")
        tree = tmp / "m_noprow"
        shutil.copytree(base, tree)
        bl = tree / "docs" / "ABI" / "XF_0.1.0-typedef-prose.txt"
        lines = [ln for ln in bl.read_text(encoding="utf-8").split("\n")
                 if not ln.startswith("P XfSampleFn ")]
        bl.write_text("\n".join(lines), encoding="utf-8")
        write_header(tree, SAMPLE_HEADER.replace(
            RET_BAD_PARAM, " * @return XF_OK；参数非法返回 XF_OVERFLOW。"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0,
                f"删掉 `P` 行后该条回到默认档（默认不判红），实为 {r.code}")
        s.contains(r.out, "默认档")
        r = run_gate(tree, ["--check", "--strict"])
        s.check(r.code == 1,
                f"删掉 `P` 行后 `--strict` 应判红，实为 {r.code}")
        # 6b 删 `R` 行（默认档登记行）⇒ 回到契约级 ⇒ **恢复判红**
        s.begin("CaseRemoveRegistryRowRestoresRed")
        tree = tmp / "m_norow"
        shutil.copytree(base, tree)
        bl = tree / "docs" / "ABI" / "XF_0.1.0-typedef-prose.txt"
        lines = [ln for ln in bl.read_text(encoding="utf-8").split("\n")
                 if not ln.startswith("R XfSampleAdvisoryFn ")]
        bl.write_text("\n".join(lines), encoding="utf-8")
        write_header(tree, SAMPLE_HEADER.replace(
            " * @return XF_OVERFLOW。", " * @return XF_BAD_PARAM。"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1,
                f"删掉默认档登记行后该条应回到契约级（恢复判红），实为 {r.code}")
        s.contains(r.out, "公共面契约漂移")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 7 默认档两级：登记项的变化默认不判红、`--strict` 判红 ─────────
        s.begin("CaseDefaultTierAdvisory")
        tree = tmp / "m_adv"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            " * @return XF_OVERFLOW。", " * @return XF_BAD_PARAM。"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0,
                f"默认档的承诺集合变化默认不判红，应 exit=0，实为 {r.code}")
        s.contains(r.out, "提示·默认档")
        s.contains(r.out, "XfSampleAdvisoryFn")
        r = run_gate(tree, ["--check", "--strict"])
        s.check(r.code == 1, f"`--strict` 下默认档变化应 exit=1，实为 {r.code}")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 8 互补关系：散文层改动 ⇒ G5（签名侧）放行、本门禁判红 ─────────
        s.begin("CaseSignatureGateIsBlindToProse")
        tree = tmp / "m_complement"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            RET_BAD_PARAM, " * @return XF_OK；参数非法返回 XF_OVERFLOW。"))
        g5 = run_g5(tree)
        s.check(g5.code == 0,
                f"G5 对散文层改动应放行（exit=0），实为 {g5.code}")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"本门禁对散文层改动应判红，实为 {r.code}")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 9 阴性对照：改无关文件 ⇒ 不红 ────────────────────────────────
        s.begin("CaseUnrelatedFileChange")
        tree = tmp / "m_unrel"
        shutil.copytree(base, tree)
        (tree / "docs" / "README.md").write_text(UNRELATED, encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"无关文件改动不应判红，实为 {r.code}")

        # ── 10 阴性对照：改**普通函数**的 `@return` ⇒ 不红（不属本门禁范围）─
        s.begin("CasePlainFunctionIsOutOfScope")
        tree = tmp / "m_plain"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "#endif /* XF_SAMPLE_H */",
            "/**\n * @brief 普通函数（**不是**回调 typedef ⇒ 不属本门禁范围）。\n"
            " * @return XF_OK。\n */\nint32_t XfSample_Plain(void* ctx);\n\n"
            "#endif /* XF_SAMPLE_H */"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0,
                f"普通函数的 @return 改动不应判红，实为 {r.code}")
        write_header(tree, SAMPLE_HEADER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 11 门禁不可用 ⇒ 退出码 2（不是「通过」）─────────────────────
        s.begin("CaseMissingBaselineIsExit2")
        tree = tmp / "m_nobase"
        shutil.copytree(base, tree)
        (tree / "docs" / "ABI" / "XF_0.1.0-typedef-prose.txt").unlink()
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"基线缺失应 exit=2（门禁不可用），实为 {r.code}")

        s.begin("CaseNoPublicHeadersIsExit2")
        tree = tmp / "m_noheaders"
        tree.mkdir(parents=True)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"无公共头应 exit=2（假绿纪律），实为 {r.code}")

        s.begin("CaseNoTypedefIsExit2")
        tree = tmp / "m_notypedef"
        inc = tree / "include" / "XF"
        inc.mkdir(parents=True)
        (inc / "Core").mkdir(parents=True)
        (inc / "Core" / "Status.h").write_text(SAMPLE_STATUS, encoding="utf-8")
        (inc / "Empty.h").write_text(
            "#ifndef XF_EMPTY_H\n#define XF_EMPTY_H\n"
            "#define XF_VERSION_MAJOR 0\n#define XF_VERSION_MINOR 1\n"
            "#define XF_VERSION_PATCH 0\n"
            "typedef struct XfEmpty { int32_t v; } XfEmpty;\n#endif\n",
            encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"零回调 typedef 应 exit=2（假绿纪律），实为 {r.code}")

        # ── 12 确定性：两次输出逐字节相同 ────────────────────────────────
        s.begin("CaseDeterminism")
        a = run_gate(base, ["--check"])
        b = run_gate(base, ["--check"])
        s.check(a.out == b.out, "两次运行输出应逐字节相同")
        t1, _r1, v1, _n1 = typedef_prose.collect(base)
        t2, _r2, v2, _n2 = typedef_prose.collect(base)
        s.check(typedef_prose.render(t1, v1, {}) ==
                typedef_prose.render(t2, v2, {}),
                "两次渲染应逐字节相同")

        # ── 13 真实仓库：当前树必须零假红 ───────────────────────────────
        s.begin("CaseRealRepoIsGreen")
        r = run_gate(REPO, ["--check"])
        s.check(r.code == 0, f"真实仓库当前树应 exit=0（零假红），实为 {r.code}")
        s.contains(r.out, "散文承诺一致")
        r = run_gate(REPO, ["--check", "--strict"])
        s.check(r.code == 0, f"真实仓库 `--strict` 应 exit=0，实为 {r.code}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestTypedefProse: asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
