#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestFamilyName.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   G-FAMILY-NAME 族名引用口径门禁（`tools/family_name.py`）的
#          **反例自测**：证明每一条「新增即红」的承诺都真能触发（XF 门禁
#          纪律：任何一条规则的「新增即红」承诺，都必须有一条能触发它的
#          反例测试，否则该规则视为未验证）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **被测的判据**（裁定 87）：族简称**不算错**，但**表外散文**里凡用
#      族简称处，其所属族必须在**同一头**可被反查（**族锚**）⇒ 判红。
#      **分场景**：表内（密集数据区）不判；变更记录区不判；单词 tail 只报
#      不判（与英文散文词不可机械区分）。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库；
#      镜像树用**最小公共头**（一个状态码登记表 + 三个族 + 三个引用头）
#      ⇒ 判据行为与真实公共头同构，但不受真实公共头演化的影响。
#
#      **变异组（6 组，每组先证明变红、再撤销证明变绿）**：
#        M1 某头删掉了清单的**全名锚**（只剩简称）⇒ 判红
#        M2 **散文**（表外）里加一个**无锚的简称** ⇒ 判红
#        M3 **表内**加简称 ⇒ **不判红**（分场景口径）
#        M4 把 `SHAPE` 这类**歧义/英文词**放进散文 ⇒ **不判红**
#        M5 族名简称清单**缺失** ⇒ **退出码 2**（门禁不可用 ⇒ 绝不静默通过）
#        M6 删掉一行**消歧登记** ⇒ **恢复判红**（登记 ≠ 豁免）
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
#      2026-10-20  rev1  初版（G-FAMILY-NAME 反例集：族锚缺失判红、表外
#                          散文加无锚简称判红、表内不判红、单词/歧义词不判红、
#                          清单缺失 exit 2、删登记行恢复判红、阴性对照、
#                          确定性、真实仓库绿）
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

import family_name  # noqa: E402  （被测门禁）

# ── 沙箱：状态码登记表（含版本宏）────────────────────────────────────────
SAMPLE_STATUS = """/*==============================================================================
 *  XF — 最小状态码登记表（门禁反例测试用）
 *============================================================================*/
#ifndef XF_CORE_STATUS_H
#define XF_CORE_STATUS_H

#define XF_VERSION_MAJOR 0
#define XF_VERSION_MINOR 1
#define XF_VERSION_PATCH 0

#define XF_SEG_CORE   0x0000
#define XF_SEG_LINALG 0x0002
#define XF_MAKE_STATUS(seg, no) ((seg) << 16 | (no))

#define XF_OK                (0)
#define XF_BAD_PARAM         XF_MAKE_STATUS(XF_SEG_CORE, 1)
#define XF_LINALG_SHAPE      XF_MAKE_STATUS(XF_SEG_LINALG, 4)
#define XF_LINALG_NO_CONVERGE XF_MAKE_STATUS(XF_SEG_LINALG, 2)

#endif /* XF_CORE_STATUS_H */
"""

# ── 沙箱：族 A（多词 tail + 单词 tail `SHAPE`）────────────────────────────
SAMPLE_SAMPLE = """/*==============================================================================
 *  XF — 最小公共头一（族 XfSampleKind）
 *============================================================================*/
#ifndef XF_SAMPLE_SAMPLE_H
#define XF_SAMPLE_SAMPLE_H

/// 样例族（**多词 tail**：LONG_ALPHA / SHORT_BETA；单词 tail：SHAPE）
typedef enum XfSampleKind {
    XF_SAMPLE_LONG_ALPHA = 0,  ///< 样例族成员一
    XF_SAMPLE_SHORT_BETA = 1, ///< 样例族成员二
    XF_SAMPLE_SHAPE      = 2  ///< 样例族成员三（单词 tail）
} XfSampleKind;

#endif /* XF_SAMPLE_SAMPLE_H */
"""

# ── 沙箱：族 B（XfThirdKind）与族 C（XfFallbackReason · 撞名 tail）────────
SAMPLE_THIRD = """/*==============================================================================
 *  XF — 最小公共头二（族 XfThirdKind / XfFallbackReason）
 *============================================================================*/
#ifndef XF_SAMPLE_THIRD_H
#define XF_SAMPLE_THIRD_H

/// 样例族二（多词 tail：LONG_GAMMA / SHORT_DELTA）
typedef enum XfThirdKind {
    XF_THIRD_LONG_GAMMA  = 0, ///< 样例族二成员
    XF_THIRD_SHORT_DELTA = 1  ///< 样例族二成员
} XfThirdKind;

/// 样例族三（tail `NO_CONVERGE` 与状态码末段**撞名** ⇒ 须逐条登记消歧）
typedef enum XfFallbackReason {
    XF_FALLBACK_NO_CONVERGE = 0, ///< 样例族三成员
    XF_FALLBACK_OTHER       = 1  ///< 样例族三成员
} XfFallbackReason;

#endif /* XF_SAMPLE_THIRD_H */
"""

# ── 沙箱：被测头（散文里的族简称 + 族锚 + 撞名短名）────────────────────────
SAMPLE_OTHER = """/*==============================================================================
 *  XF — 最小公共头三（被测头：族简称的使用处）
 *============================================================================*/
#ifndef XF_SAMPLE_OTHER_H
#define XF_SAMPLE_OTHER_H

/**
 * @brief 样例入口。[STABLE]
 * @note 本头支持 `LONG_ALPHA` 族（族类型 `XfSampleKind`）。
 * @note 迭代未达容差报 `XF_LINALG_NO_CONVERGE`（短名 `NO_CONVERGE`）。
 */
int32_t XfOther_Do(void* ctx);

#endif /* XF_SAMPLE_OTHER_H */
"""

# ── 沙箱：族名简称清单（机器可读族表块）─────────────────────────────────
SAMPLE_LIST_DOC = """# 族名简称清单（门禁反例测试用）

<!-- 机器可读族表块（门禁据此对拍公共头族表） -->
```family-table
F XfSampleKind include/XF/Sample.h XF_SAMPLE_LONG_ALPHA LONG_ALPHA
F XfSampleKind include/XF/Sample.h XF_SAMPLE_SHORT_BETA SHORT_BETA
F XfSampleKind include/XF/Sample.h XF_SAMPLE_SHAPE SHAPE
F XfThirdKind include/XF/Third.h XF_THIRD_LONG_GAMMA LONG_GAMMA
F XfThirdKind include/XF/Third.h XF_THIRD_SHORT_DELTA SHORT_DELTA
F XfFallbackReason include/XF/Third.h XF_FALLBACK_NO_CONVERGE NO_CONVERGE
F XfFallbackReason include/XF/Third.h XF_FALLBACK_OTHER OTHER
```
"""

# ── 沙箱：无关文件（阴性对照用）──────────────────────────────────────────
UNRELATED = "/* 无关文件：改它不应触发本门禁。 */\n"

# 散文里的锚（族类型名）—— M1 删掉它 ⇒ 该头的族简称失去锚
ANCHOR = "`XfSampleKind`"
# 散文里的多词族简称（族 XfSampleKind）
SHORT_ALPHA = "`LONG_ALPHA`"
# 无锚族简称（族 XfThirdKind，本头从未点名该族）
SHORT_GAMMA = "`LONG_GAMMA`"
# 歧义/英文词（单词 tail，且与状态码末段撞名）
SHORT_SHAPE = "`SHAPE`"
# 撞名短名（族 XfFallbackReason；本头只有码锚）
SHORT_NOCONV = "`NO_CONVERGE`"


class Result:
    """一次工具调用的结果（退出码 + 输出）。"""

    __slots__ = ("code", "out")

    def __init__(self, code: int, out: str) -> None:
        self.code = code
        self.out = out


def run_gate(root: pathlib.Path, extra: list) -> Result:
    """在沙箱树里跑 `tools/family_name.py`（走真实 CLI 路径 ⇒ 退出码可测）。"""
    argv = sys.argv
    sys.argv = ["family_name.py"] + extra + ["--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = family_name.main()
    finally:
        sys.argv = argv
    return Result(code, buf.getvalue())


def make_tree(base: pathlib.Path) -> pathlib.Path:
    """造一棵最小沙箱树（公共头 + 族名简称清单 + 已接受的基线）。"""
    inc = base / "include" / "XF"
    (inc / "Core").mkdir(parents=True, exist_ok=True)
    (inc / "Core" / "Status.h").write_text(SAMPLE_STATUS, encoding="utf-8")
    (inc / "Sample.h").write_text(SAMPLE_SAMPLE, encoding="utf-8")
    (inc / "Third.h").write_text(SAMPLE_THIRD, encoding="utf-8")
    (inc / "Other.h").write_text(SAMPLE_OTHER, encoding="utf-8")
    doc = base / "docs" / "DEFECTS" / "evidence"
    doc.mkdir(parents=True, exist_ok=True)
    (doc / "family_name_list.md").write_text(SAMPLE_LIST_DOC, encoding="utf-8")
    r = run_gate(base, ["--accept"])
    if r.code != 0:
        raise SystemExit(f"沙箱基线建立失败：{r.out}")
    return base


def write_other(base: pathlib.Path, text: str) -> None:
    (base / "include" / "XF" / "Other.h").write_text(text, encoding="utf-8")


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
    muts: list = []          # [(组号, 变红退出码, 变绿退出码)]
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_family_name_"))
    try:
        base = make_tree(tmp / "base")

        # ── 0 对照：零变异 ⇒ 绿 ───────────────────────────────────────────
        s.begin("CaseBaselineGreen")
        r = run_gate(base, ["--check"])
        s.check(r.code == 0, f"零变异应 exit=0，实为 {r.code}")
        s.contains(r.out, "一致（族名引用口径通过）")
        s.contains(r.out, "消歧登记")
        r = run_gate(base, ["--check", "--strict"])
        s.check(r.code == 0, f"零变异在 `--strict` 下应 exit=0，实为 {r.code}")

        # ── M1 某头删掉清单的全名锚（只剩简称）⇒ 判红 ─────────────────────
        s.begin("CaseRemoveFullNameAnchorIsRed")
        tree = tmp / "m_anchor"
        shutil.copytree(base, tree)
        write_other(tree, SAMPLE_OTHER.replace(ANCHOR, "该族"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"删掉全名锚后应 exit=1，实为 {r.code}")
        s.contains(r.out, "FN001")
        s.contains(r.out, "LONG_ALPHA")
        # 撤销 ⇒ 变绿
        write_other(tree, SAMPLE_OTHER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")
        muts.append(("M1 删掉清单的全名锚", 1, r.code))

        # ── M2 散文（表外）里加一个无锚的简称 ⇒ 判红 ─────────────────────
        s.begin("CaseUnanchoredShortNameInProseIsRed")
        tree = tmp / "m_prose"
        shutil.copytree(base, tree)
        write_other(tree, SAMPLE_OTHER.replace(
            " * @note 本头支持",
            f" * @note 另见 {SHORT_GAMMA}。\n * @note 本头支持"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"表外散文加无锚简称应 exit=1，实为 {r.code}")
        s.contains(r.out, "FN001")
        s.contains(r.out, "LONG_GAMMA")
        write_other(tree, SAMPLE_OTHER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")
        muts.append(("M2 表外散文加无锚简称", 1, r.code))

        # ── M3 表内加简称 ⇒ 不判红（分场景口径）──────────────────────────
        s.begin("CaseShortNameInTableIsNotRed")
        tree = tmp / "m_table"
        shutil.copytree(base, tree)
        table = ("/* ---------------------------------------------------------------------------\n"
                 " *  入口失败矩阵\n"
                 " *\n"
                 " *   入口             失败状态码                     出参\n"
                 " *   -------------- ------------------------------- ----------\n"
                 f" *   XfOther_Do      XF_BAD_PARAM / {SHORT_GAMMA}      保持原值\n"
                 " *   -------------- ------------------------------- ----------\n"
                 " * ------------------------------------------------------------------------- */\n")
        write_other(tree, SAMPLE_OTHER.replace(
            "#endif /* XF_SAMPLE_OTHER_H */", table + "\n"
            "#endif /* XF_SAMPLE_OTHER_H */"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"表内加简称应 exit=0（分场景），实为 {r.code}")
        # 该记号**确实被扫到**（只是区域为表内 ⇒ 不判）
        rep = run_gate(tree, ["--report"])
        s.check("[TABLE]" in rep.out and "LONG_GAMMA" in rep.out,
                "表内记号应被扫到且区域标为 TABLE")
        write_other(tree, SAMPLE_OTHER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")
        muts.append(("M3 表内加简称（不判红）", 0, r.code))

        # ── M4 把 `SHAPE` 这类歧义/英文词放进散文 ⇒ 不判红 ────────────────
        s.begin("CaseAmbiguousWordIsNotRed")
        tree = tmp / "m_shape"
        shutil.copytree(base, tree)
        write_other(tree, SAMPLE_OTHER.replace(
            " * @note 本头支持",
            f" * @note 形状取 {SHORT_SHAPE}。\n * @note 本头支持"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"单词/歧义记号不应判红，实为 {r.code}")
        r = run_gate(tree, ["--check", "--strict"])
        s.check(r.code == 0, f"单词/歧义记号在 `--strict` 下也不该红，实为 {r.code}")
        write_other(tree, SAMPLE_OTHER)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")
        muts.append(("M4 歧义/英文词进散文（不判红）", 0, r.code))

        # ── M5 族名简称清单缺失 ⇒ 退出码 2（门禁不可用）──────────────────
        s.begin("CaseMissingListDocIsExit2")
        tree = tmp / "m_nolist"
        shutil.copytree(base, tree)
        (tree / "docs" / "DEFECTS" / "evidence" / "family_name_list.md").unlink()
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"清单缺失应 exit=2（门禁不可用），实为 {r.code}")
        s.contains(r.out, "族名简称清单缺失")
        r = run_gate(tree, ["--check", "--strict"])
        s.check(r.code == 2, f"清单缺失在 `--strict` 下仍是 exit=2，实为 {r.code}")
        muts.append(("M5 清单文件缺失（门禁不可用）", 2, 2))

        # ── M5b 门禁基线缺失 ⇒ 退出码 2（同样不可静默变绿）──────────────
        s.begin("CaseMissingBaselineIsExit2")
        tree = tmp / "m_nobase"
        shutil.copytree(base, tree)
        (tree / "docs" / "ABI" / "XF_0.1.0-family-name.txt").unlink()
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"基线缺失应 exit=2（门禁不可用），实为 {r.code}")
        s.contains(r.out, "基线不存在")
        muts.append(("M5b 门禁基线缺失（门禁不可用）", 2, 2))

        # ── M6 删掉一行消歧登记 ⇒ 恢复判红（登记 ≠ 豁免）──────────────────
        s.begin("CaseRemoveRegistryRowRestoresRed")
        tree = tmp / "m_noreg"
        shutil.copytree(base, tree)
        bl = tree / "docs" / "ABI" / "XF_0.1.0-family-name.txt"
        lines = [ln for ln in bl.read_text(encoding="utf-8").split("\n")
                 if not ln.startswith("R NO_CONVERGE ")]
        s.check(len(lines) < len(bl.read_text(encoding="utf-8").split("\n")),
                "基线里应当存在 `NO_CONVERGE` 的登记行（测试前提）")
        bl.write_text("\n".join(lines), encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"删掉登记行后应恢复判红（exit=1），实为 {r.code}")
        s.contains(r.out, "FN001")
        s.contains(r.out, "NO_CONVERGE")
        # 恢复登记行 ⇒ 变绿
        shutil.copytree(base / "docs" / "ABI", tree / "docs" / "ABI",
                        dirs_exist_ok=True)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"恢复登记行后应 exit=0，实为 {r.code}")
        muts.append(("M6 删掉一行登记（恢复判红）", 1, r.code))

        # ── 阴性对照：改无关文件 ⇒ 不红 ───────────────────────────────────
        s.begin("CaseUnrelatedFileChange")
        tree = tmp / "m_unrel"
        shutil.copytree(base, tree)
        (tree / "docs" / "README.md").write_text(UNRELATED, encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"无关文件改动不应判红，实为 {r.code}")

        # ── 阴性对照：清单里多一个不存在的成员 ⇒ FN002 判红 ──────────────
        s.begin("CaseListDriftIsRed")
        tree = tmp / "m_drift"
        shutil.copytree(base, tree)
        doc = tree / "docs" / "DEFECTS" / "evidence" / "family_name_list.md"
        doc.write_text(SAMPLE_LIST_DOC.replace(
            "F XfThirdKind include/XF/Third.h XF_THIRD_LONG_GAMMA LONG_GAMMA",
            "F XfThirdKind include/XF/Third.h XF_THIRD_LONG_GAMMA LONG_GAMMA\n"
            "F XfGhost include/XF/Third.h XF_GHOST_LONG_ZETA LONG_ZETA"),
            encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"清单与公共头族表漂移应 exit=1，实为 {r.code}")
        s.contains(r.out, "FN002")
        doc.write_text(SAMPLE_LIST_DOC, encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 阴性对照：撞名 tail 未登记 ⇒ FN004 提示（`--strict` 判红）─────
        s.begin("CaseUnregisteredCollisionIsAdvisory")
        tree = tmp / "m_unreg"
        shutil.copytree(base, tree)
        bl = tree / "docs" / "ABI" / "XF_0.1.0-family-name.txt"
        lines = [ln for ln in bl.read_text(encoding="utf-8").split("\n")
                 if not ln.startswith("R SHAPE ")]
        bl.write_text("\n".join(lines), encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"未登记撞名默认只提示，应 exit=0，实为 {r.code}")
        s.contains(r.out, "FN004")
        r = run_gate(tree, ["--check", "--strict"])
        s.check(r.code == 1, f"未登记撞名在 `--strict` 下应判红，实为 {r.code}")

        # ── 确定性：两次输出逐字节相同 ───────────────────────────────────
        s.begin("CaseDeterminism")
        a = run_gate(base, ["--check"])
        b = run_gate(base, ["--check"])
        s.check(a.out == b.out, "两次运行输出应逐字节相同")

        # ── 真实仓库：当前树必须零假红 ───────────────────────────────────
        s.begin("CaseRealRepoIsGreen")
        r = run_gate(REPO, ["--check"])
        s.check(r.code == 0, f"真实仓库当前树应 exit=0（零假红），实为 {r.code}")
        s.contains(r.out, "一致（族名引用口径通过）")
        r = run_gate(REPO, ["--check", "--strict"])
        s.check(r.code == 0, f"真实仓库 `--strict` 应 exit=0，实为 {r.code}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    for name, red, green in muts:
        print(f"  [变异] {name}：变红 exit={red} → 撤销/恢复后 exit={green}")
    print(f"TestFamilyName: asserts={s.asserts} failed={s.failed} "
          f"变异组={len(muts)}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
