#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestAbiFieldType.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   G5（`tools/abi.py`）**`FL` 采集口径 rev2** 的反例自测：
#          证明「字段类型 / 数组维数 / 尾随注释」三类**新增检出**真能触发，
#          且「改名 / 顺序 / 增删字段」四类**原有检出一条没放松**
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个文件**：XF 门禁最怕「假绿」——规则写在纸上、名字挂在
#      门禁表上，却没有任何一条能触发它。本文件是 `tools/abi.py` rev2 的
#      反例集：**每条判据至少一条会红的反例 + 一条不该红的阴性对照**。
#
#      **为什么 rev2 要有这一组**：rev1 的 `FL` 行**只记字段名** ⇒ 改字段
#      **类型**、改**数组维数**、改字段**尾随注释**三类**门禁看不见**（其中
#      数组维数变是**真布局漂移**：`sizeof` 120→128）。rev2 把这三类纳入冻结
#      ⇒ **净增 3 类检出、0 项放松** ⇒ 本文件逐条锁死这两半。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库；
#      镜像树用**最小公共头**（一个 `typedef struct` + 一个枚举 + 一个函数）⇒
#      判据行为与真实公共头同构，但不受真实公共头演化的影响。
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（contextlib/io/pathlib/re/shutil/sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 每条判据至少一条会红的反例 + 一条不该红的阴性对照
#          ③ 输出逐次相同（不含时间戳/绝对路径）
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-21  rev1  初版（G5 rev2 反例集：类型/维数/尾随注释三类新增
#                          检出 + 改名/顺序/增删四类不放松 + `EN`/`FN` 不回归
#                          + 散文阴性对照 + 迁移名字序列自检 + 确定性）
#===============================================================================
from __future__ import annotations

import contextlib
import io
import pathlib
import re
import shutil
import sys
import tempfile

REPO = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools"))

import abi      # noqa: E402  （被测门禁）

# ── 最小公共头：一个结构体（标量 + 数组 + 回调槽）+ 一个枚举 + 一个函数 ────
SAMPLE_HEADER = """/*==============================================================================
 *  XF — 最小公共头（G5 rev2 门禁反例测试用）
 *============================================================================*/
#ifndef XF_SAMPLE_H
#define XF_SAMPLE_H

#define XF_VERSION_MAJOR 0
#define XF_VERSION_MINOR 1
#define XF_VERSION_PATCH 0

/**
 * @brief 样例回调。
 * @param[in] ctx 上下文。
 */
typedef void (*XfSampleFn)(void* ctx);

/**
 * @brief 样例枚举。
 */
typedef enum XfSampleKind {
    XfSampleKindNone = 0,
    XfSampleKindFull = 1   ///< 全量
} XfSampleKind;

/**
 * @brief 样例函数。
 * @param[in] ctx 上下文。
 * @return 0 成功。
 */
int32_t XfSample_Run(void* ctx);

typedef struct XfSample {
    int32_t     structSize;  ///< 首字段：尺寸
    double      value;       ///< 数值
    char        text[64];    ///< 文本缓冲
    XfSampleFn  onEvent;     ///< 回调槽
} XfSample;

#endif /* XF_SAMPLE_H */
"""

MEM_VALUE = "    double      value;       ///< 数值\n"
MEM_TEXT = "    char        text[64];    ///< 文本缓冲\n"
ENUM_NOTE = "///< 全量"
PROSE_NOTE = " * @brief 样例枚举。"

# ── rev1 的采集口径（**冻结副本**，仅用于「迁移不丢条目」自检）────────────
LEGACY_FIELD_RE = re.compile(
    r"^\s{4}(?:int32_t|int64_t|uint32_t|uint64_t|double|float|char|"
    r"size_t|Xf\w+|const \w+\*?)\s+\**(\w+)\s*(?:\[|;)", re.M)


class Result:
    """一次工具调用的结果（退出码 + 输出）。"""

    __slots__ = ("code", "out")

    def __init__(self, code: int, out: str) -> None:
        self.code = code
        self.out = out


def run_gate(root: pathlib.Path, extra: list) -> Result:
    """在沙箱树里跑 `tools/abi.py`（走真实 CLI 路径 ⇒ 退出码可测）。"""
    argv = sys.argv
    sys.argv = ["abi.py"] + extra + ["--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = abi.main()
    finally:
        sys.argv = argv
    return Result(code, buf.getvalue())


def make_tree(base: pathlib.Path, header: str) -> pathlib.Path:
    """造一棵最小沙箱树（公共头 + 已接受的基线）。"""
    inc = base / "include" / "XF"
    inc.mkdir(parents=True, exist_ok=True)
    (inc / "Sample.h").write_text(header, encoding="utf-8")
    (base / "docs" / "ABI").mkdir(parents=True, exist_ok=True)
    r = run_gate(base, ["--accept"])
    if r.code != 0:
        raise RuntimeError(f"沙箱树基线接受失败：{r.out}")
    return base


def write_header(base: pathlib.Path, header: str) -> None:
    (base / "include" / "XF" / "Sample.h").write_text(header, encoding="utf-8")


class Suite:
    """极简断言套件（与 XF 自研 C++ 框架同款输出形态）。"""

    def __init__(self) -> None:
        self.asserts = 0
        self.failed = 0
        self.case = ""
        self.positives = 0
        self.negatives = 0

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


def fl_names(text: str) -> list:
    """快照文本 → `FL` 条目的名字序列（逐条）。"""
    return [abi.parse_fl_line(l)[0] for l in text.splitlines()
            if l.startswith("FL ")]


def main() -> int:
    s = Suite()
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_abi_fieldtype_"))
    try:
        base = make_tree(tmp / "base", SAMPLE_HEADER)

        # ── 0 对照：零变异 ⇒ 绿 ───────────────────────────────────────────
        s.begin("CaseBaselineGreen")
        r = run_gate(base, ["--check"])
        s.check(r.code == 0, f"零变异应 exit=0，实为 {r.code}")
        s.contains(r.out, "快照一致")

        # ── 1 新增检出：字段类型变（int32_t → double）⇒ 红 ───────────────
        s.begin("CaseFieldTypeChangeIsRed")
        s.positives += 1
        tree = tmp / "m_type"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "    int32_t     structSize;  ///< 首字段：尺寸",
            "    double      structSize;  ///< 首字段：尺寸"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"字段类型变应 exit=1，实为 {r.code}")
        s.contains(r.out, "类型变化")
        s.contains(r.out, "structSize")

        # ── 2 新增检出：字段类型变（int32_t → int64_t，历史真实形态）⇒ 红 ─
        s.begin("CaseFieldTypeWidenIsRed")
        s.positives += 1
        tree = tmp / "m_type64"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "    int32_t     structSize;  ///< 首字段：尺寸",
            "    int64_t     structSize;  ///< 首字段：尺寸"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"字段类型变（int64_t）应 exit=1，实为 {r.code}")
        s.contains(r.out, "类型变化")

        # ── 3 新增检出：数组维数变（[64] → [65]）⇒ 红 ───────────────────
        s.begin("CaseArrayExtentChangeIsRed")
        s.positives += 1
        tree = tmp / "m_dims"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace("[64]", "[65]"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"数组维数变应 exit=1，实为 {r.code}")
        s.contains(r.out, "维数变化")
        s.contains(r.out, "[64]")
        s.contains(r.out, "[65]")

        # ── 4 新增检出：字段尾随注释改 ⇒ 红（与 `EN` 族对齐）─────────────
        s.begin("CaseFieldTrailingNoteChangeIsRed")
        s.positives += 1
        tree = tmp / "m_note"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace("///< 数值", "///< 数值（改过）"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"字段尾随注释改应 exit=1，实为 {r.code}")
        s.contains(r.out, "尾随注释变化")

        # ── 5 不放松：字段改名 ⇒ 红（**名字没丢**）──────────────────────
        s.begin("CaseFieldRenameIsRed")
        s.positives += 1
        tree = tmp / "m_rename"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "    double      value;       ///< 数值",
            "    double      amount;      ///< 数值"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"字段改名应 exit=1，实为 {r.code}")
        s.contains(r.out, "改名")
        s.contains(r.out, "value")
        s.contains(r.out, "amount")

        # ── 6 不放松：字段顺序交换 ⇒ 红 ─────────────────────────────────
        s.begin("CaseFieldReorderIsRed")
        s.positives += 1
        tree = tmp / "m_reorder"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(MEM_VALUE + MEM_TEXT,
                                                 MEM_TEXT + MEM_VALUE))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"字段顺序交换应 exit=1，实为 {r.code}")
        s.contains(r.out, "顺序变化")

        # ── 7 不放松：字段新增 ⇒ 红 ─────────────────────────────────────
        s.begin("CaseFieldAddIsRed")
        s.positives += 1
        tree = tmp / "m_add"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "} XfSample;",
            "    int32_t     extra;      ///< 新增字段\n} XfSample;"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"字段新增应 exit=1，实为 {r.code}")
        s.contains(r.out, "字段·新增")

        # ── 8 不放松：字段删除 ⇒ 红 ─────────────────────────────────────
        s.begin("CaseFieldDeleteIsRed")
        s.positives += 1
        tree = tmp / "m_del"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(MEM_VALUE, ""))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"字段删除应 exit=1，实为 {r.code}")
        s.contains(r.out, "字段·消失")

        # ── 9 不回归：`EN` 族尾随注释改 ⇒ 仍红 ──────────────────────────
        s.begin("CaseEnumNoteChangeIsRed")
        s.positives += 1
        tree = tmp / "m_enum"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(ENUM_NOTE, "///< 全量（改过）"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"`EN` 族尾随注释改应仍 exit=1，实为 {r.code}")

        # ── 10 不回归：`FN` 原型文本改 ⇒ 仍红 ───────────────────────────
        s.begin("CaseFnPrototypeChangeIsRed")
        s.positives += 1
        tree = tmp / "m_fn"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "int32_t XfSample_Run(void* ctx);",
            "int32_t XfSample_Run(const void* ctx);"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"`FN` 原型改应仍 exit=1，实为 {r.code}")

        # ── 11 阴性对照：改散文（块注释 `@note`）⇒ 不红 ──────────────────
        s.begin("CaseProseChangeIsGreen")
        s.negatives += 1
        tree = tmp / "m_prose"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            PROSE_NOTE,
            PROSE_NOTE + "\n * @note 这是一段散文（改动不应判红）。"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"改散文（块注释）应 exit=0，实为 {r.code}")

        # ── 12 阴性对照：改无关文件 ⇒ 不红 ───────────────────────────────
        s.begin("CaseUnrelatedFileChange")
        s.negatives += 1
        tree = tmp / "m_unrelated"
        shutil.copytree(base, tree)
        (tree / "docs" / "README.md").write_text("无关内容\n", encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"无关文件改动不应判红，实为 {r.code}")

        # ── 13 迁移自检：改类型时 `FL` 名字序列逐条不变（不丢条目）─────
        s.begin("CaseFieldNamesSurviveTypeChange")
        tree = tmp / "m_names"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "    double      value;       ///< 数值",
            "    float       value;       ///< 数值"))
        r = run_gate(tree, [])
        s.check(r.code == 0, f"取快照应 exit=0，实为 {r.code}")
        old_names = fl_names((base / "docs" / "ABI" / "XF_0.1.0-abi.txt")
                             .read_text(encoding="utf-8"))
        new_names = fl_names(r.out)
        s.check(old_names == new_names,
                f"改字段类型时 `FL` 名字序列应逐条不变（{old_names} vs {new_names}）")

        # ── 14 迁移自检：rev1 口径的名字序列 == rev2 口径的名字序列 ───────
        s.begin("CaseLegacyNamesEqualNewNames")
        legacy: list = []
        for h in sorted((base / "include" / "XF").rglob("*.h")):
            legacy.extend(m.group(1) for m in
                          LEGACY_FIELD_RE.finditer(h.read_text(encoding="utf-8")))
        r = run_gate(base, [])
        s.check(legacy == fl_names(r.out),
                f"rev1 名字序列应与 rev2 逐条相同（{len(legacy)} vs "
                f"{len(fl_names(r.out))}）")

        # ── 15 确定性：两次运行输出逐字节相同 ────────────────────────────
        s.begin("CaseDeterminism")
        a = run_gate(base, [])
        b = run_gate(base, [])
        s.check(a.out == b.out, "两次快照输出应逐字节相同")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestAbiFieldType: 正控 {s.positives} 条 / 负控 {s.negatives} 条 · "
          f"asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
