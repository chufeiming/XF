#!/usr/bin/env bash
# =============================================================================
#  XF — L2 线性代数段 端到端 demo 的构建 + 运行 + 判定脚本
#------------------------------------------------------------------------------
#  文件:   tools/verify/demo/run_demo_linalg.sh
#  职责:   ① 用 g++ 直接编译 demo_linalg.cpp（不进主构建）② 运行并打印结果
#          ③ 同一命令连跑两遍 ⇒ 逐字节比对 stdout ⇒ 判定确定性
#  说明:
#      **不进主构建**：不调 CMake、不改任何 CMakeLists；编译产物落 build/demo/
#      （已被 .gitignore 的 `build/` 覆盖）⇒ 仓库根不留可执行文件。
#
#      **编译旗串来源**：`build/dev/compile_commands.json` 里 **XF_LAYER=2 档**
#      （L2 线性代数层，13 个源文件共用）的旗串**逐字照抄**：
#        -D...  -Iinclude -Isrc -Isrc/Linalg
#        -std=c++20 -fPIC
#        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion
#        -Wcast-qual -Wcast-align -Wold-style-cast -Woverloaded-virtual
#        -Wredundant-decls -Wnon-virtual-dtor -Wnull-dereference -Wformat=2
#        -Wundef -Werror
#        -fno-fast-math -fno-finite-math-only -fno-associative-math
#        -fno-reciprocal-math -ffp-contract=off -fno-omit-frame-pointer -msse2
#      ⚠ 浮点旗串**照抄不改**：`-ffp-contract=off` 等保证 demo 与被测库同口径。
#
#      **链接旗串来源**：`build/dev/build.ninja` 中 `xf_bench` / `xf_snapshot`
#      目标的 LINK_LIBRARIES（core → mesh → field → linalg → mesh → math → core）
#      —— 同一套静态库、同样的顺序。
# =============================================================================
set -u

REPO=/mnt/e/MiniMax/XF
cd "$REPO" || exit 2

OUT_DIR="$REPO/build/demo"
BIN="$OUT_DIR/demo_linalg"
mkdir -p "$OUT_DIR"

# ── 编译旗串（逐字取自 build/dev/compile_commands.json 的 XF_LAYER=2 档）────
FLAGS=(
  -DXF_BUILD_COMPILER='"GNU 15.2.0"'
  -DXF_BUILD_SANITIZE='""'
  -DXF_BUILD_TYPE='"Dev"'
  -DXF_LAYER=2
  -I"$REPO/include" -I"$REPO/src" -I"$REPO/src/Linalg"
  -std=c++20 -fPIC
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion
  -Wcast-qual -Wcast-align -Wold-style-cast -Woverloaded-virtual
  -Wredundant-decls -Wnon-virtual-dtor -Wnull-dereference -Wformat=2
  -Wundef -Werror
  -fno-fast-math -fno-finite-math-only -fno-associative-math
  -fno-reciprocal-math -ffp-contract=off -fno-omit-frame-pointer -msse2
)

# ── 链接旗串（逐字取自 build/dev/build.ninja 的 LINK_LIBRARIES）──────────
LIBDIR="$REPO/build/dev/src"
LIBS=(
  "$LIBDIR/libxf_core.a"
  "$LIBDIR/libxf_mesh.a"
  "$LIBDIR/libxf_field.a"
  "$LIBDIR/libxf_linalg.a"
  "$LIBDIR/libxf_mesh.a"
  "$LIBDIR/libxf_math.a"
  "$LIBDIR/libxf_core.a"
)

MISSING=0
for l in "${LIBS[@]}"; do
  if [ ! -f "$l" ]; then
    echo "缺少静态库：$l" >&2
    MISSING=1
  fi
done
if [ "$MISSING" -ne 0 ]; then
  echo "构建失败：静态库不全（该段不可用）" >&2
  exit 1
fi

echo "=== 构建 ==="
echo "编译旗串来源: build/dev/compile_commands.json (XF_LAYER=2 档)"
echo "链接旗串来源: build/dev/build.ninja (xf_bench 目标 LINK_LIBRARIES)"
if ! g++ "${FLAGS[@]}" "$REPO/tools/verify/demo/demo_linalg.cpp" \
       -o "$BIN" "${LIBS[@]}"; then
  echo "编译失败" >&2
  exit 1
fi
echo "编译产物: $BIN"

echo
echo "=== 运行（第一遍）==="
"$BIN" > "$OUT_DIR/out_run1.txt" 2>&1
RC1=$?
cat "$OUT_DIR/out_run1.txt"
echo "=== 第一遍 exit=$RC1 ==="

echo
echo "=== 运行（第二遍，仅为确定性比对）==="
"$BIN" > "$OUT_DIR/out_run2.txt" 2>&1
RC2=$?
echo "=== 第二遍 exit=$RC2 ==="

echo
echo "=== 确定性判定 ==="
if [ "$RC1" -ne "$RC2" ]; then
  echo "确定性：不一致（退出码 $RC1 vs $RC2）"
  exit 1
fi
if cmp -s "$OUT_DIR/out_run1.txt" "$OUT_DIR/out_run2.txt"; then
  echo "确定性：逐字节相同 ✓"
else
  echo "确定性：不一致 ✗（stdout 逐字节比对失败，diff 见下）"
  diff "$OUT_DIR/out_run1.txt" "$OUT_DIR/out_run2.txt" | head -40
  exit 1
fi
