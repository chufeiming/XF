#!/usr/bin/env bash
# L2 稀疏实现当前的实测状态（不含 CMake，直接 g++）
#
# 修正批（2026-10-24 · 裁定 255 ④）：
#   ① 编译行改指受管源码 src/Linalg/ + tests/Unit/Linalg/（不再用未跟踪残留 build/wip-linalg/）
#   ⚠ ★ **前提订正（2026-10-24 · 本批实测）**：① 隐含的**旧前提**是「那个未跟踪残留
#     目录已经消失」⇒ ⇒ **该前提不成立**：实测该目录**至今仍在磁盘上**（未跟踪残留 ·
#     2026-10-19 的陈旧快照）⇒ ⇒ 旧脚本的真实缺陷**不是**「路径消失」，而是
#     「**编译了陈旧副本**」＋「**退出码恒 0**」⇒ ⇒ 读数来自**不受版本控制**的副本
#     ⇒ ⇒ **复现性无保障** ⇒ ⇒ 这才是本批要修的东西。
#     （实测：该残留副本的 `Csr.cpp` / `Oper.cpp` / `Ordering.cpp` 之 md5 与
#     `docs/DEFECTS/evidence/{Csr.symfix,Oper.symfix,Ordering.amd-fixed}.cpp` **逐字相同**，
#     与受管 `src/Linalg/**` **不同** ⇒ ⇒ 它是陈旧副本，不是受管源码。）
#   ② 旗串补 -Isrc/Linalg（私有头 src/Linalg/LinalgInternal.h 在 src/Linalg/ 根，三个 .cpp 在其子目录）
#   ③ 链接行补 src/Core/Service/Field.cpp（XfField_View / XfField_ViewMut 的定义处）
#   ④ 守卫改为「本次编译成功才继续」：编译输出先落文件、判 g++ 的 rc，不用管道吞退出码
#   ⑤ 编译前先删目标文件 ⇒ 不得复用上一次的陈旧二进制
#   ⑥ 编译失败时完整打印诊断（不再被 head -6 截断）
#   ⑦ 被测程序的 rc 先捕获再打印；脚本自身 rc = 被测程序 rc（失败 ⇒ 非 0 ⇒ 可作门禁）
# ★ 旗串除新增 -Isrc/Linalg 外逐字不动 ⇒ 测的是「改指」而不是「换旗串」。
#
# 追加修正批（2026-10-24 · 裁定 252 ④ 收官批 · `CLEANUP-DEAD-VERIFY-SCRIPTS`）：
#   ⑧ 仓库根**不再硬编码** `/mnt/e/MiniMax/XF` ⇒ 改为**从脚本自身位置推导**
#      （`SCRIPT_DIR` + `REPO`，与兄弟脚本 hdrcheck.sh / syntaxcheck.sh 同一惯例）
#      ⇒ ⇒ 脚本在**任意检出**（git worktree / CI / 复制件）里都复算**自己所在那棵树**
#      ⇒ ⇒ 消除「在 worktree 里跑它 ⇒ 其实编译的是主树」的口径失真
#      ⇒ ⇒ ★ **编译行与旗串逐字不动** ⇒ 输出 md5 保持
#      `1155c1e67b721a7f9c3375b0d6689b6f`（1338 字节 · `asserts=1103 failed=0`）
#      ⇒ ⇒ 复算口径**未变**（本批实测复现）⇒ 30 余处 `1103` 引用文本**无需改写**
set -u
set -o pipefail
# ⑧ 仓库根 = 脚本所在仓（不再硬编码绝对路径 ⇒ worktree / CI / 复制件皆可复跑）
SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd) || exit 2
REPO=$(cd "$SCRIPT_DIR/../.." && pwd) || exit 2
cd "$REPO" || exit 2
FLAGS="-std=c++20 -Iinclude -Isrc -Isrc/Linalg -Itests/Framework -Wall -Wextra -Werror \
-Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion"
BIN=/tmp/l2run
BUILD_LOG=/tmp/l2run_build.log
RUN_LOG=/tmp/l2run_run.log
# ⑤ 先删目标与日志 ⇒ 编译失败时不可能有陈旧二进制冒充本次结果
rm -f "$BIN" "$BUILD_LOG" "$RUN_LOG"
g++ $FLAGS src/Linalg/Sparse/Csr.cpp src/Linalg/Oper/Oper.cpp \
    src/Linalg/Ordering/Ordering.cpp tests/Unit/Linalg/TestSparse.cpp \
    src/Core/Service/Mem.cpp src/Core/Service/Status.cpp \
    src/Core/Service/Diag.cpp src/Core/Service/Handle.cpp \
    src/Core/Service/Field.cpp -o "$BIN" > "$BUILD_LOG" 2>&1
build_rc=$?
# ④⑥ 守卫：本次编译必须成功才继续；失败 ⇒ 完整诊断可见 ⇒ 脚本 rc ≠ 0
if [ "$build_rc" -ne 0 ]; then
    echo "编译失败（g++ rc=$build_rc）· 完整诊断："
    cat "$BUILD_LOG"
    exit "$build_rc"
fi
if [ ! -x "$BIN" ]; then
    echo "编译失败（g++ 返回 0 但未产出可执行文件 $BIN）· 完整诊断："
    cat "$BUILD_LOG"
    exit 1
fi
echo "=== 运行 ==="
# ⑦ 先捕获被测程序的 rc（不经管道 ⇒ $? 就是它自己的退出码），再打印
"$BIN" > "$RUN_LOG" 2>&1
run_rc=$?
head -26 "$RUN_LOG"
echo "=== exit=$run_rc ==="
exit "$run_rc"
