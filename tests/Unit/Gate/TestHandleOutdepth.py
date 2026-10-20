#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestHandleOutdepth.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   GATE-HANDLE-OUTDEPTH 整数句柄族出参深度门禁
#          （`tools/handle_outdepth.py`）的**反例自测**
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个文件**：XF 的门禁最怕「假绿」——规则写在纸上、名字挂在
#      门禁表上，却没有任何一条能触发它的反例 ⇒ 门禁坏了也没人知道。本文件是
#      `tools/handle_outdepth.py` 的反例集：**每条判据至少一条会红的反例 +
#      一条不该红的阴性对照**，且**每组变异都先证明变红、再撤销证明变绿**。
#
#      **本门禁要证明的四件事**（裁定 91 走丙路径 · `docs/DEFECTS/D-10-dense-
#      rulings.md`）：
#        ① **主判据有牙**：整数句柄族出参改回 `T**` ⇒ 判红（HO001）；
#        ② **口径隔离**：真指针族（不透明结构体）出参改成 `T**` ⇒ **不判红**
#           （它的 `T**` 是**既有正确惯例** —— 标准 C）；
#        ③ **门禁不可用不装绿**：识别不到整数句柄族 / 基线缺失 ⇒ **退出码 2**
#           （不是「通过」）；
#        ④ **登记 ≠ 豁免**：删掉一行登记 ⇒ **恢复判红**（HO003）。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库；镜像树
#      用**最小公共头**（一个 `XfHandle` 基类 + 两个族类型 + 两个不透明结构体
#      + 四个入口）⇒ 判据行为与真实公共头同构，但不受真实公共头演化的影响。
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
#      2026-10-20  rev1  初版（GATE-HANDLE-OUTDEPTH 反例集：HO001 整数句柄族
#                          `T**` 判红、真指针族 `T**` 不判红（口径隔离）、
#                          识别不到族 ⇒ exit 2、基线缺失 ⇒ exit 2、删登记行 ⇒
#                          恢复判红、HO002 契约漂移、只增不改、确定性、真实仓库绿）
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

import handle_outdepth  # noqa: E402  （被测门禁）

VER = "0.2.0"

# ── 最小公共头：版本宏 ─────────────────────────────────────────────────────
SAMPLE_XF_H = """/*==============================================================================
 *  XF — 最小版本头（门禁反例测试用）
 *============================================================================*/
#ifndef XF_XF_H
#define XF_XF_H

#define XF_VERSION_MAJOR 0
#define XF_VERSION_MINOR 2
#define XF_VERSION_PATCH 0

#endif /* XF_XF_H */
"""

# ── 最小公共头：整数句柄族的基类 + 族类型 + 真指针族 ──────────────────────
SAMPLE_ENTITY_H = """/*==============================================================================
 *  XF — 最小实体头（门禁反例测试用）
 *============================================================================*/
#ifndef XF_CORE_ENTITY_H
#define XF_CORE_ENTITY_H

#include "XF/Core/Handle.h"

typedef XfHandle XfSample;
typedef XfHandle XfSample2;

typedef struct XfSampleArena XfSampleArena;
typedef struct XfSampleSlot XfSampleSlot;

#endif /* XF_CORE_ENTITY_H */
"""

SAMPLE_HANDLE_H = """/*==============================================================================
 *  XF — 最小句柄基类头（门禁反例测试用）
 *============================================================================*/
#ifndef XF_CORE_HANDLE_H
#define XF_CORE_HANDLE_H

typedef uint64_t XfHandle;

#endif /* XF_CORE_HANDLE_H */
"""

# ── 最小公共头：四个入口（整数句柄族单指针 / 真指针族 T** / 槽位地址 / 按值）
SAMPLE_SAMPLE_H = """/*==============================================================================
 *  XF — 最小公共头（门禁反例测试用）
 *============================================================================*/
#ifndef XF_SAMPLE_H
#define XF_SAMPLE_H

#include "XF/Core/Entity.h"

/**
 * @brief 样例创建（整数句柄族出参，单指针）。[STABLE]
 * @param[out] out 出参句柄。
 * @return XF_OK。
 */
XfStatus XfSample_Create(XfSample* out);

/**
 * @brief 样例真指针创建（标准 C 惯例 `T**`）。[STABLE]
 * @param[out] arena 出参 Arena。
 * @return XF_OK。
 */
XfStatus XfSample_Arena_Create(XfSampleArena** arena);

/**
 * @brief 样例槽位地址创建（真指针族的 `T*` 形态 ⇒ **须登记**）。[STABLE]
 * @param[out] slot 出参槽位。
 * @return XF_OK。
 */
XfStatus XfSample_Slot_Create(XfSampleSlot* slot);

/**
 * @brief 样例按值传句柄（既有「原地覆写」形态）。[STABLE]
 * @param[out] x 出参场句柄（按值传）。
 * @return XF_OK。
 */
XfStatus XfSample_Solve(XfSample2 x);

/**
 * @brief 样例非族出参（`double*` ⇒ 不在本门禁判据内）。[STABLE]
 * @param[out] w 出参权重。
 * @return XF_OK。
 */
XfStatus XfSample_Weight(double* w);

#endif /* XF_SAMPLE_H */
"""

SLOT_KEY = "include/XF/Sample.h XfSample_Slot_Create slot"
SLOT_REASON = "槽位地址惯例（反例集用的最小样例）"
SLOT_CLEAR = "该出参改为真指针族的标准 C 惯例（T**）⇒ 登记消零"


class Result:
    """一次门禁运行的（退出码, 输出）。"""

    __slots__ = ("code", "out")

    def __init__(self, code: int, out: str) -> None:
        self.code = code
        self.out = out


def run_gate(root: pathlib.Path, extra: list) -> Result:
    """在沙箱树里跑被测门禁 ⇒ (退出码, 输出)。"""
    argv = sys.argv
    sys.argv = ["handle_outdepth.py", "--root", str(root)] + extra
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = handle_outdepth.main()
    finally:
        sys.argv = argv
    return Result(code, buf.getvalue())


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


def make_tree(base: pathlib.Path) -> pathlib.Path:
    """造一棵最小沙箱树（公共头 + 已接受的基线 + 一条登记）。"""
    inc = base / "include" / "XF"
    (inc / "Core").mkdir(parents=True, exist_ok=True)
    (inc / "XF.h").write_text(SAMPLE_XF_H, encoding="utf-8")
    (inc / "Core" / "Handle.h").write_text(SAMPLE_HANDLE_H, encoding="utf-8")
    (inc / "Core" / "Entity.h").write_text(SAMPLE_ENTITY_H, encoding="utf-8")
    (inc / "Sample.h").write_text(SAMPLE_SAMPLE_H, encoding="utf-8")
    (base / "docs" / "ABI").mkdir(parents=True, exist_ok=True)
    r = run_gate(base, ["--accept"])
    if r.code != 0:
        raise RuntimeError(f"沙箱基线建立失败：{r.out}")
    r = run_gate(base, ["--register", SLOT_KEY, "--reason", SLOT_REASON,
                        "--clear-condition", SLOT_CLEAR])
    if r.code != 0:
        raise RuntimeError(f"沙箱登记失败：{r.out}")
    return base


def write_sample(base: pathlib.Path, text: str) -> None:
    (base / "include" / "XF" / "Sample.h").write_text(text, encoding="utf-8")


def baseline_file(base: pathlib.Path) -> pathlib.Path:
    return base / "docs" / "ABI" / f"XF_{VER}-handle-outdepth.txt"


def main() -> int:
    s = Suite()
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_handle_outdepth_"))
    try:
        base = make_tree(tmp / "base")

        # ── 0 对照：零变异 ⇒ 绿 ───────────────────────────────────────────
        s.begin("CaseBaselineGreen")
        r = run_gate(base, ["--check"])
        s.check(r.code == 0, f"零变异应 exit=0，实为 {r.code}")
        s.contains(r.out, "出参深度口径一致")
        s.contains(r.out, "登记项（1 项")
        r = run_gate(base, ["--check", "--strict"])
        s.check(r.code == 0, f"零变异 `--strict` 应 exit=0，实为 {r.code}")

        # ── 1 HO001（主判据）：整数句柄族出参改回 `T**` ⇒ 判红 ───────────
        s.begin("CaseHandleDoublePointerIsRed")
        tree = tmp / "m_dbl"
        shutil.copytree(base, tree)
        write_sample(tree, SAMPLE_SAMPLE_H.replace(
            "XfStatus XfSample_Create(XfSample* out);",
            "XfStatus XfSample_Create(XfSample** out);"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"整数句柄族出参改 T** 应 exit=1，实为 {r.code}")
        s.contains(r.out, "HO001")
        s.contains(r.out, "XfSample_Create")
        write_sample(tree, SAMPLE_SAMPLE_H)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销 T** 后应 exit=0，实为 {r.code}")

        # ── 2 口径隔离（阴性对照）：真指针族出参改成 `T**` ⇒ **不判红** ──
        #   ⚠ 该出参**有登记** ⇒ 形态变化落「登记档」（单列、`--strict` 判红），
        #   但**真指针族的 `T**` 本身不是违规**（标准 C 惯例 ⇒ 裁定 91「不动」）。
        s.begin("CaseTruePointerDoublePointerIsNotRed")
        tree = tmp / "m_true"
        shutil.copytree(base, tree)
        write_sample(tree, SAMPLE_SAMPLE_H.replace(
            "XfStatus XfSample_Slot_Create(XfSampleSlot* slot);",
            "XfStatus XfSample_Slot_Create(XfSampleSlot** slot);"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0,
                f"真指针族出参改 T** 不该判红（口径隔离），实为 {r.code}")
        s.contains(r.out, "登记档")
        r = run_gate(tree, ["--check", "--strict"])
        s.check(r.code == 1,
                f"真指针族出参改 T** 在 `--strict` 下应判红（登记 ≠ 豁免），"
                f"实为 {r.code}")
        write_sample(tree, SAMPLE_SAMPLE_H)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 3 识别不到整数句柄族 ⇒ 门禁不可用（退出码 2）──────────────────
        s.begin("CaseNoHandleFamilyIsExit2")
        tree = tmp / "m_nofamily"
        shutil.copytree(base, tree)
        ent = tree / "include" / "XF" / "Core" / "Entity.h"
        text = ent.read_text(encoding="utf-8")
        text = text.replace("typedef XfHandle XfSample;\n", "")
        text = text.replace("typedef XfHandle XfSample2;\n", "")
        ent.write_text(text, encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"识别不到整数句柄族应 exit=2（门禁不可用），"
                             f"实为 {r.code}")
        s.contains(r.out, "识别不到整数句柄族")
        ent.write_text(SAMPLE_ENTITY_H, encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 4 基线缺失 ⇒ 门禁不可用（退出码 2）────────────────────────────
        s.begin("CaseMissingBaselineIsExit2")
        tree = tmp / "m_nobase"
        shutil.copytree(base, tree)
        baseline_file(tree).unlink()
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"基线缺失应 exit=2（门禁不可用），实为 {r.code}")
        s.contains(r.out, "基线不存在")
        shutil.copyfile(baseline_file(base), baseline_file(tree))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"恢复基线后应 exit=0，实为 {r.code}")

        # ── 5 删掉一行登记 ⇒ 恢复判红（登记 ≠ 豁免）───────────────────────
        s.begin("CaseRemoveRegistryRowRestoresRed")
        tree = tmp / "m_noreg"
        shutil.copytree(base, tree)
        bl = baseline_file(tree)
        lines = bl.read_text(encoding="utf-8").split("\n")
        kept = [ln for ln in lines if not ln.startswith("R ")]
        bl.write_text("\n".join(kept), encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"删掉登记行应恢复判红（exit=1），实为 {r.code}")
        s.contains(r.out, "HO003")
        bl.write_text(baseline_file(base).read_text(encoding="utf-8"),
                      encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"恢复登记行后应 exit=0，实为 {r.code}")

        # ── 6 HO002 契约漂移：整数句柄族出参的**基类型**变了 ⇒ 判红 ──────
        s.begin("CaseHandleOutParamTypeDriftIsRed")
        tree = tmp / "m_drift"
        shutil.copytree(base, tree)
        write_sample(tree, SAMPLE_SAMPLE_H.replace(
            "XfStatus XfSample_Create(XfSample* out);",
            "XfStatus XfSample_Create(XfSample2* out);"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"整数句柄族出参基类型漂移应 exit=1，实为 {r.code}")
        s.contains(r.out, "HO002")
        write_sample(tree, SAMPLE_SAMPLE_H)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 7 HO002 契约漂移：出参由 `T*` 改成**按值传** ⇒ 判红 ──────────
        s.begin("CaseHandleOutParamByValueIsRed")
        tree = tmp / "m_byval"
        shutil.copytree(base, tree)
        write_sample(tree, SAMPLE_SAMPLE_H.replace(
            "XfStatus XfSample_Create(XfSample* out);",
            "XfStatus XfSample_Create(XfSample out);"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"整数句柄族出参改按值传应 exit=1，实为 {r.code}")
        s.contains(r.out, "HO002")
        write_sample(tree, SAMPLE_SAMPLE_H)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 8 阴性对照：非族类型（`double*`）的出参 ⇒ 不判红 ─────────────
        s.begin("CaseNonFamilyOutParamIsOutOfScope")
        tree = tmp / "m_other"
        shutil.copytree(base, tree)
        write_sample(tree, SAMPLE_SAMPLE_H.replace(
            "XfStatus XfSample_Weight(double* w);",
            "XfStatus XfSample_Weight(double** w);"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0,
                f"非族类型的出参改 T** 不该判红，实为 {r.code}")
        write_sample(tree, SAMPLE_SAMPLE_H)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 9 只增不改：**新增**一个整数句柄族出参 ⇒ 不判红 ───────────────
        s.begin("CaseNewHandleOutParamIsLegal")
        tree = tmp / "m_new"
        shutil.copytree(base, tree)
        write_sample(tree, SAMPLE_SAMPLE_H.replace(
            "#endif /* XF_SAMPLE_H */",
            "/**\n * @brief 新增入口（新增出参 ⇒「只增不改」⇒ 不判红）。\n"
            " * @param[out] out2 出参句柄。\n * @return XF_OK。\n */\n"
            "XfStatus XfSample_Create2(XfSample* out2);\n\n"
            "#endif /* XF_SAMPLE_H */"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"新增出参不该判红（只增不改），实为 {r.code}")
        write_sample(tree, SAMPLE_SAMPLE_H)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"撤销后应 exit=0，实为 {r.code}")

        # ── 10 公共头 0 个 ⇒ 门禁不可用（退出码 2）───────────────────────
        s.begin("CaseNoPublicHeadersIsExit2")
        tree = tmp / "m_noheaders"
        tree.mkdir(parents=True)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"无公共头应 exit=2（假绿纪律），实为 {r.code}")

        # ── 11 确定性：两次输出逐字节相同 ────────────────────────────────
        s.begin("CaseDeterminism")
        a = run_gate(base, ["--check"])
        b = run_gate(base, ["--check"])
        s.check(a.out == b.out, "两次运行输出应逐字节相同")

        # ── 12 真实仓库：当前树必须零假红 ───────────────────────────────
        s.begin("CaseRealRepoIsGreen")
        r = run_gate(REPO, ["--check"])
        s.check(r.code == 0, f"真实仓库当前树应 exit=0（零假红），实为 {r.code}")
        s.contains(r.out, "出参深度口径一致")
        r = run_gate(REPO, ["--check", "--strict"])
        s.check(r.code == 0, f"真实仓库 `--strict` 应 exit=0，实为 {r.code}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestHandleOutdepth: asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
