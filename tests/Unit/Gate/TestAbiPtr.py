#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tests/Unit/Gate/TestAbiPtr.py
#  模块:   tests / Unit / Gate（门禁反例测试集）
#  职责:   G5-ptr 指针字段门禁（`tools/abi_ptr.py`）的**反例自测**：
#          证明每一条「新增即红」的承诺都真能触发（XF 门禁纪律：任何一条规则的
#          "新增即红"承诺，都必须有一条能触发它的反例测试，否则该规则视为未验证）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么要有这个文件**：XF 的门禁最怕「假绿」——规则写在纸上、名字挂在
#      门禁表上，却没有任何一条能触发它的反例 ⇒ 门禁坏了也没人知道。本文件是
#      `tools/abi_ptr.py` 的反例集：**每条判据至少一条会红的反例 + 一条不该红的
#      阴性对照**。
#
#      **沙箱落在系统临时目录**（`tempfile.mkdtemp`）⇒ 绝不写进仓库；
#      镜像树用**最小公共头**（一个 `typedef struct` + 一个回调 typedef）⇒ 判据
#      行为与真实公共头同构，但不受真实公共头演化的影响。
#
#      **与 G5 的分工**（本文件同时锁住这条性质）：`tools/abi.py` 的 `FIELD_RE`
#      类型候选表里**没有 `void`** ⇒ 非 const 的 `void*` 字段**不进 G5 快照**
#      ⇒ 它的增 / 删 / 改名 / 重排**G5 一律放行**；本门禁必须**全部判红**。
#      `CaseG5BlindFieldsAreInvisibleToG5` 把这条互补关系**锁成断言**：将来谁
#      动了 `FIELD_RE`，本测试会立刻指出「两门禁的覆盖面变了」。
#
#      **退出码**：`0` = 全部通过；`1` = 有断言失败（`asserts=N failed=M`）。
#===============================================================================
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（contextlib/io/os/pathlib/shutil/sys/tempfile）
#  导出:   main()（CLI：无参数；直接运行即可）
#  不变量: ① 沙箱只落系统临时目录（绝不写进仓库）
#          ② 每条判据至少一条会红的反例 + 一条不该红的阴性对照
#          ③ 输出逐次相同（不含时间戳/绝对路径）
#  线程:   单线程
#------------------------------------------------------------------------------
#  变更:
#      2026-10-20  rev1  初版（G5-ptr 反例集：盲区 void* 增/删/改名/重排、
#                          已覆盖字段改类别、回调槽、挂载点两级、阴性对照、
#                          确定性、门禁不可用（退出码 2））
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

import abi      # noqa: E402  （G5 主门禁：本文件要验证两门禁的互补关系）
import abi_ptr  # noqa: E402  （被测门禁）

# ── 最小公共头：一个含盲区 void* 的结构体 + 一个回调槽 + 一个已覆盖的 const void* ──
SAMPLE_HEADER = """/*==============================================================================
 *  XF — 最小公共头（门禁反例测试用）
 *============================================================================*/
#ifndef XF_SAMPLE_H
#define XF_SAMPLE_H

#define XF_VERSION_MAJOR 0
#define XF_VERSION_MINOR 1
#define XF_VERSION_PATCH 0

typedef void (*XfSampleFn)(void* ctx);

typedef struct XfSample {
    int32_t     structSize;  ///< 首字段：尺寸
    void*       ctx;         ///< **盲区**：非 const 的 void*（G5 的 FIELD_RE 看不见）
    const void* handle;      ///< 已覆盖：const void*（G5 能看见名字）
    XfSampleFn  onEvent;     ///< 回调槽（函数指针 typedef）
} XfSample;

#endif /* XF_SAMPLE_H */
"""

MEM_CTX = "    void*       ctx;         ///< **盲区**：非 const 的 void*（G5 的 FIELD_RE 看不见）\n"
MEM_HANDLE = "    const void* handle;      ///< 已覆盖：const void*（G5 能看见名字）\n"
MEM_CB = "    XfSampleFn  onEvent;     ///< 回调槽（函数指针 typedef）\n"

MOUNT_KEY = "XfSolverCtx.familyState"


class Result:
    """一次工具调用的结果（退出码 + 输出）。"""

    __slots__ = ("code", "out")

    def __init__(self, code: int, out: str) -> None:
        self.code = code
        self.out = out


def run_gate(root: pathlib.Path, extra: list) -> Result:
    """在沙箱树里跑 `tools/abi_ptr.py`（走真实 CLI 路径 ⇒ 退出码可测）。"""
    argv = sys.argv
    sys.argv = ["abi_ptr.py"] + extra + ["--root", str(root)]
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            code = abi_ptr.main()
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


def make_tree(base: pathlib.Path, header: str) -> pathlib.Path:
    """造一棵最小沙箱树（公共头 + 已接受的基线）。"""
    inc = base / "include" / "XF"
    inc.mkdir(parents=True, exist_ok=True)
    (inc / "Sample.h").write_text(header, encoding="utf-8")
    (base / "docs" / "ABI").mkdir(parents=True, exist_ok=True)
    slots, ver, _ = abi_ptr.collect(base)
    (base / "docs" / "ABI" / f"XF_{ver}-abi-ptr.txt").write_text(
        abi_ptr.render(slots, ver), encoding="utf-8")
    # G5 的基线：让 G5 也能跑（否则 G5 报「基线不存在」⇒ 不是可比对照）
    cur = abi.snapshot(base)
    (base / "docs" / "ABI" / f"XF_{ver}-abi.txt").write_text(cur, encoding="utf-8")
    return base


def write_header(base: pathlib.Path, header: str) -> None:
    (base / "include" / "XF" / "Sample.h").write_text(header, encoding="utf-8")


def mount_header() -> str:
    """含挂载点 `XfSolverCtx.familyState` 的公共头文本。

    ⚠ 替换顺序：先换掉回调槽行（它含 `XfSampleFn`），**再**做 `XfSample` →
      `XfSolverCtx` 的整体改名（否则回调行已经带着新名字，锚点就找不到了）。
    """
    return (SAMPLE_HEADER
            .replace("    XfSampleFn  onEvent;     ///< 回调槽（函数指针 typedef）\n",
                     "    void*       familyState; ///< 内核私有族状态表的挂载点\n")
            .replace("XfSample", "XfSolverCtx"))


def make_mount_tree(base: pathlib.Path, dst: pathlib.Path) -> pathlib.Path:
    """造一棵含挂载点的沙箱树（**基线按该树重新接受**）。"""
    shutil.copytree(base, dst)
    write_header(dst, mount_header())
    slots, ver, _ = abi_ptr.collect(dst)
    (dst / "docs" / "ABI" / f"XF_{ver}-abi-ptr.txt").write_text(
        abi_ptr.render(slots, ver), encoding="utf-8")
    return dst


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
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="xf_abi_ptr_"))
    try:
        base = make_tree(tmp / "base", SAMPLE_HEADER)

        # ── 0 对照：零变异 ⇒ 绿 ───────────────────────────────────────────
        s.begin("CaseBaselineGreen")
        r = run_gate(base, ["--check"])
        s.check(r.code == 0, f"零变异应 exit=0，实为 {r.code}")
        s.contains(r.out, "指针字段契约一致")

        # ── 1 盲区 void* 新增 ⇒ 红（G5 放行）─────────────────────────────
        s.begin("CaseBlindVoidPtrAdd")
        tree = tmp / "m_add"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "} XfSample;", "    void*       extra;     ///< 新增盲区字段\n} XfSample;"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"盲区 void* 新增应 exit=1，实为 {r.code}")
        s.contains(r.out, "XfSample.extra")
        g5 = run_g5(tree)
        s.check(g5.code == 0, f"G5 对盲区 void* 新增应放行（exit=0），实为 {g5.code}")

        # ── 2 盲区 void* 删除 ⇒ 红（G5 放行）─────────────────────────────
        s.begin("CaseBlindVoidPtrDelete")
        tree = tmp / "m_del"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(MEM_CTX, ""))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"盲区 void* 删除应 exit=1，实为 {r.code}")
        s.contains(r.out, "XfSample.ctx")
        g5 = run_g5(tree)
        s.check(g5.code == 0, f"G5 对盲区 void* 删除应放行，实为 {g5.code}")

        # ── 3 盲区 void* 改名 ⇒ 红（G5 放行）─────────────────────────────
        s.begin("CaseBlindVoidPtrRename")
        tree = tmp / "m_ren"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "void*       ctx;", "void*       hostCtx;"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"盲区 void* 改名应 exit=1，实为 {r.code}")
        s.contains(r.out, "XfSample.ctx")
        s.contains(r.out, "XfSample.hostCtx")
        g5 = run_g5(tree)
        s.check(g5.code == 0, f"G5 对盲区 void* 改名应放行，实为 {g5.code}")

        # ── 4 盲区 void* 重排（序号变化）⇒ 红（G5 放行）───────────────────
        s.begin("CaseBlindVoidPtrReorder")
        tree = tmp / "m_mov"
        shutil.copytree(base, tree)
        # ⚠ **真正的移动**（删掉原位 + 插到 structSize 之前 ⇒ 槽位 3 → 1）：
        #   若只插入不删，就会变成「同名成员」⇒ 门禁按「判不了」退出 2（见
        #   `CaseDuplicateMemberIsExit2`），那不是重排。
        moved = (SAMPLE_HEADER.replace(MEM_CTX, "")
                 .replace("    int32_t     structSize;",
                          MEM_CTX + "    int32_t     structSize;"))
        write_header(tree, moved)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"盲区 void* 重排应 exit=1，实为 {r.code}")
        s.contains(r.out, "序号变化")
        g5 = run_g5(tree)
        s.check(g5.code == 0, f"G5 对盲区 void* 重排应放行，实为 {g5.code}")

        # ── 4b 同名成员 ⇒ 门禁不可用（退出码 2，不猜）────────────────────
        s.begin("CaseDuplicateMemberIsExit2")
        tree = tmp / "m_dup"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "} XfSample;", MEM_CTX + "} XfSample;"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"同名成员应 exit=2（门禁不可用），实为 {r.code}")

        # ── 5 已覆盖字段改类别（const void* → const char*）⇒ 红 ────────────
        #   ⚠ **G5 rev2 之后 G5 也判红**（`FL` 记**类型** ⇒ 指针类别变化就是
        #   **类型变化**）⇒ ⇒ 原断言「G5 放行（只记名字）」的**前提已被推翻**
        #   ⇒ ⇒ 期望**改为更严**（G5 与本门禁**双轨同报**）⇒ 裁定 149。
        s.begin("CaseCoveredFieldKindChange")
        tree = tmp / "m_kind"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "const void* handle;", "const char* handle;"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"已覆盖指针字段改类别应 exit=1，实为 {r.code}")
        s.contains(r.out, "类别变化")
        g5 = run_g5(tree)
        s.check(g5.code == 1, f"G5 rev2 记类型 ⇒ 指针类别变化应判红，实为 {g5.code}")
        s.contains(g5.out, "类型变化")

        # ── 6 回调槽（函数指针 typedef）增删改 ⇒ 红 ──────────────────────
        s.begin("CaseCallbackSlot")
        tree = tmp / "m_cb"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(MEM_CB, ""))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"回调槽删除应 exit=1，实为 {r.code}")
        s.contains(r.out, "XfSample.onEvent")

        # ── 7 阴性对照：改一个无关文件 ⇒ 不红 ────────────────────────────
        s.begin("CaseUnrelatedFileChange")
        tree = tmp / "m_unrel"
        shutil.copytree(base, tree)
        (tree / "docs" / "README.md").write_text("无关内容\n", encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"无关文件改动不应判红，实为 {r.code}")

        # ── 8 阴性对照：标量字段（int32_t）增删 ⇒ **不**属本门禁范围 ─────
        s.begin("CaseScalarFieldOutOfScope")
        tree = tmp / "m_scalar"
        shutil.copytree(base, tree)
        write_header(tree, SAMPLE_HEADER.replace(
            "} XfSample;", "    int32_t     extraSize;  ///< 标量字段\n} XfSample;"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"标量字段不属于指针门禁范围，应 exit=0，实为 {r.code}")

        # ── 9 挂载点级：类别变化 ⇒ 提示（不判红）；`--strict` ⇒ 红 ────────
        s.begin("CaseMountSlotAdvisory")
        tree = make_mount_tree(base, tmp / "m_mount")
        write_header(tree, mount_header().replace(
            "void*       familyState;", "XfFamilyTable* familyState;"))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 0, f"挂载点类别变化默认不判红，应 exit=0，实为 {r.code}")
        s.contains(r.out, "挂载点")
        r = run_gate(tree, ["--check", "--strict"])
        s.check(r.code == 1, f"`--strict` 下挂载点类别变化应 exit=1，实为 {r.code}")

        # ── 10 挂载点级：槽位删除 ⇒ 红（但**不是**公共面契约漂移）──────────
        s.begin("CaseMountSlotDelete")
        tree = make_mount_tree(base, tmp / "m_mount_del")
        write_header(tree, mount_header().replace(
            "    void*       familyState; ///< 内核私有族状态表的挂载点\n", ""))
        r = run_gate(tree, ["--check"])
        s.check(r.code == 1, f"挂载点槽位删除应 exit=1（布局变化），实为 {r.code}")
        s.contains(r.out, "[mount]")
        s.check("[contract]" not in r.out,
                "挂载点级变化不得被算成公共面契约漂移")

        # ── 11 「删登记行即恢复判红」⇒ 类别变化重新判红（且计为契约级）────
        s.begin("CaseRegisterLineRemovalRestoresRed")
        tree = make_mount_tree(base, tmp / "m_mount_reg")
        write_header(tree, mount_header().replace(
            "void*       familyState;", "XfFamilyTable* familyState;"))
        saved = dict(abi_ptr.MOUNT_SLOTS)
        try:
            abi_ptr.MOUNT_SLOTS.pop(MOUNT_KEY, None)
            r = run_gate(tree, ["--check"])
            s.check(r.code == 1,
                    f"删掉挂载点登记行后该槽位应回到契约级（类别变化判红），实为 {r.code}")
        finally:
            abi_ptr.MOUNT_SLOTS.clear()
            abi_ptr.MOUNT_SLOTS.update(saved)

        # ── 12 互补关系：盲区 void* 字段**不在** G5 快照里，但**在**本门禁基线里 ──
        s.begin("CaseG5BlindFieldsAreInvisibleToG5")
        g5_text = (base / "docs" / "ABI" / "XF_0.1.0-abi.txt").read_text(
            encoding="utf-8")
        s.check("FL ctx" not in g5_text, "G5 快照里不应出现盲区字段 `ctx`")
        s.check("FL handle" in g5_text, "G5 快照里应出现已覆盖字段 `handle`")
        ptr_text = (base / "docs" / "ABI" / "XF_0.1.0-abi-ptr.txt").read_text(
            encoding="utf-8")
        s.check("P XfSample.ctx " in ptr_text, "本门禁基线里应有盲区槽位 `ctx`")
        s.check("P XfSample.handle " in ptr_text, "本门禁基线里应有 `handle` 槽位")

        # ── 13 确定性：两次输出逐字节相同 ────────────────────────────────
        s.begin("CaseDeterminism")
        a = run_gate(base, ["--check"])
        b = run_gate(base, ["--check"])
        s.check(a.out == b.out, "两次运行输出应逐字节相同")
        slots1, ver1, _ = abi_ptr.collect(base)
        slots2, ver2, _ = abi_ptr.collect(base)
        s.check(abi_ptr.render(slots1, ver1) == abi_ptr.render(slots2, ver2),
                "两次渲染应逐字节相同")

        # ── 14 门禁不可用 ⇒ 退出码 2（不是「通过」）─────────────────────
        s.begin("CaseMissingBaselineIsExit2")
        tree = tmp / "m_nobase"
        shutil.copytree(base, tree)
        (tree / "docs" / "ABI" / "XF_0.1.0-abi-ptr.txt").unlink()
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"基线缺失应 exit=2（门禁不可用），实为 {r.code}")

        s.begin("CaseNoPublicHeadersIsExit2")
        tree = tmp / "m_noheaders"
        tree.mkdir(parents=True)
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"无公共头应 exit=2（假绿纪律），实为 {r.code}")

        s.begin("CaseNoPointerSlotsIsExit2")
        tree = tmp / "m_noptr"
        inc = tree / "include" / "XF"
        inc.mkdir(parents=True)
        (inc / "Empty.h").write_text(
            "#ifndef XF_EMPTY_H\n#define XF_EMPTY_H\n"
            "#define XF_VERSION_MAJOR 0\n#define XF_VERSION_MINOR 1\n"
            "#define XF_VERSION_PATCH 0\n"
            "typedef struct XfEmpty { int32_t v; } XfEmpty;\n#endif\n",
            encoding="utf-8")
        r = run_gate(tree, ["--check"])
        s.check(r.code == 2, f"零指针槽位应 exit=2（假绿纪律），实为 {r.code}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"TestAbiPtr: asserts={s.asserts} failed={s.failed}")
    return 1 if s.failed else 0


if __name__ == "__main__":
    sys.exit(main())
