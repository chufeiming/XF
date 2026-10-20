#!/usr/bin/env bash
# XF — L8 求解编排段端到端 demo：构建 + 运行 + 打印结果（**不进主构建**）
#
#   用法：bash tools/verify/demo/run_demo_solver.sh
#   产物：build/demo/demo_solver（build/ 已被 .gitignore 忽略 ⇒ 仓库根不留可执行文件）
#   旗串：照抄 build/dev 的 compile_commands.json（src/Solver/Analysis/Analysis.cpp 那一条）
#         与 build/dev/build.ninja 的 LINK_LIBRARIES（xf_tests_solver_* 那一组）
#   纪律：缺库 ⇒ 如实报「该段不可用」并跳过（**不用假数据填充**）；两次运行
#         逐字节对比（cmp）⇒ 确定性自检。
set -u

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$SCRIPT_DIR/../../.." && pwd)
cd "$REPO" || exit 2

OUT_DIR="$REPO/build/demo"
mkdir -p "$OUT_DIR" || exit 2

# ── 编译旗串（来源：build/dev/compile_commands.json 的 Solver 条目）────────────
FLAGS="-std=c++20 -fPIC -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion \
-Wcast-qual -Wcast-align -Wold-style-cast -Woverloaded-virtual -Wredundant-decls \
-Wnon-virtual-dtor -Wnull-dereference -Wformat=2 -Wundef -Werror -fno-fast-math \
-fno-finite-math-only -fno-associative-math -fno-reciprocal-math -ffp-contract=off \
-fno-omit-frame-pointer -msse2"
INCS="-I$REPO/include -I$REPO/src -I$REPO/src/Solver"

# ── 链接库（来源：build/dev/build.ninja 的 LINK_LIBRARIES）──────────────────
LIBS="$REPO/build/dev/src/libxf_solver.a \
$REPO/build/dev/src/libxf_core.a \
$REPO/build/dev/src/libxf_linalg.a \
$REPO/build/dev/src/libxf_field.a \
$REPO/build/dev/src/libxf_mesh.a \
$REPO/build/dev/src/libxf_math.a \
$REPO/build/dev/src/libxf_core.a"

MISSING=""
for lib in $LIBS; do
    if [ ! -f "$lib" ]; then
        MISSING="$MISSING $lib"
    fi
done
if [ -n "$MISSING" ]; then
    echo "[SKIP] 以下静态库不存在 ⇒ 该段不可用（**不编造**）："
    for lib in $MISSING; do
        echo "[SKIP]   $lib"
    done
    exit 3
fi

echo "=== 构建（旗串照抄 build/dev；产物落 build/demo/）==="
# shellcheck disable=SC2086
g++ $FLAGS $INCS "$SCRIPT_DIR/demo_solver.cpp" $LIBS -o "$OUT_DIR/demo_solver" || {
    echo "=== 编译失败 ==="
    exit 1
}
echo "=== 构建完成：$OUT_DIR/demo_solver ==="

echo "=== 运行第 1 遍 ==="
"$OUT_DIR/demo_solver" > "$OUT_DIR/run1.txt" 2>&1
RC1=$?
cat "$OUT_DIR/run1.txt"

echo "=== 运行第 2 遍（确定性核对）==="
"$OUT_DIR/demo_solver" > "$OUT_DIR/run2.txt" 2>&1
RC2=$?

echo "=== exit code: run1=$RC1 run2=$RC2 ==="
if cmp -s "$OUT_DIR/run1.txt" "$OUT_DIR/run2.txt"; then
    echo "=== DETERMINISM: 两次运行 stdout **逐字节相同**（cmp 无差异）==="
    echo "=== bytes=$(wc -c < "$OUT_DIR/run1.txt") cksum=$(cksum < "$OUT_DIR/run1.txt") ==="
else
    echo "=== DETERMINISM: 两次运行 stdout **不同**（cmp 报差异）==="
    diff "$OUT_DIR/run1.txt" "$OUT_DIR/run2.txt" | head -40
    exit 4
fi
