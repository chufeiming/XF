#!/usr/bin/env bash
# =============================================================================
#  XF — 逐 TU 语法验证门禁（syntaxcheck）
#------------------------------------------------------------------------------
#  文件:   tools/verify/syntaxcheck.sh
#  模块:   tools/verify（门禁 · **待负责人接入 ctest**）
#  职责:   给定的每个翻译单元（TU）都必须**独立**通过语法检查（零告警）
#  继承:   原脚本的旗串（`-std=c++20 -Iinclude -Isrc -Itests/Framework`
#          `-Wall -Wextra -Werror -Wconversion -Wold-style-cast -Wcast-qual
#          -Wdouble-promotion`）—— **旗串只许加严，不许放宽**
#------------------------------------------------------------------------------
#  用法:
#      bash tools/verify/syntaxcheck.sh [--strict] [--root DIR] [--scan DIR]...
#                                      [--known FILE] [--cxx CC] [FILE...]
#      · 给 FILE… ⇒ **只**验证这些文件（原脚本契约，保持兼容）
#      · 不给 FILE ⇒ 扫描 `--scan` 目录（可重复；默认 `tools/verify/demo`）
#  退出码: 0 = 绿 · 1 = 判红（真违规）· 2 = 门禁不可用 · 64 = 用法错
#  档位（对齐 `AGENTS.md §2.1`「--strict 是诊断档」）：
#      常规档（默认）    = 真违规判红 ⇒ rc=1；**已登记项仍 rc=0**
#      诊断档(--strict)  = 已登记项 + 扩展告警集 + 疑似扩展名缺口 一并判红
#  扫描范围（口径）:
#      · 扩展名白名单 = **.cpp**（仓内 TU 普查：`find . -name '*.cpp' -not -path './build/*'`
#        ⇒ 全部 TU 均为 .cpp，无 .c/.cc/.cxx）
#      · **默认扫描面 = `tools/verify/demo/`**（**不进主构建**的 TU ⇒ 本门禁的
#        **增量价值面**；`src/` 的 TU 由主构建编译，`orphan_src` 保证 0 孤儿 ⇒
#        重复扫描它无增量价值、却会把「旗串与构建漂移」变成假红）
#      · `--scan src` 可显式扩到 `src/`（旗串口径见脚本内注释）
#      · 白名单**外**的**疑似 TU 扩展名**（.c/.cc/.cxx/.C/.m/.mm/.S/.asm）必须报出
#        （否则将来新增扩展名会被静默漏扫 ⇒ 假绿）；**文档/脚本/头文件不算缺口**
#        （否则文档一多就假红 ⇒ 判据失真）
#  私有头 include 目录: 每个 TU 的**各级祖先目录**都加 `-I`（对齐构建里
#          `target_include_directories(<层> PRIVATE src/<层>[/<模块>])` 的口径
#          ⇒ 层级私有头与模块级私有头两种落位都能解析）
#  已登记项: <脚本目录>/known_exceptions.txt（默认 **0 条** ⇒ 两档判定等价）
#  依赖:   POSIX 基础工具（find/sed/awk/sort/wc/grep/mktemp）+ g++（可用 --cxx 覆盖）
#  不变量: ① 退出码**只由实际统计结果**决定（原脚本无显式 exit ⇒ 末条 echo
#            决定 rc ⇒ 恒绿；**已修**）
#          ② 扫到 **0** 个 TU ⇒ rc=2（**扫了 0 个不是通过**）
#          ③ 常规档**不因**已登记项判红（登记 ≠ 豁免，只是可见）
# =============================================================================
set -u

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd) || exit 2
REPO=$(cd "$SCRIPT_DIR/../.." && pwd) || exit 2

STRICT=0
ROOT="$REPO"
KNOWN_FILE=""
CXX="${CXX:-g++}"
SCAN_DIRS=""
FILES=""

die_usage() {
  echo "用法错误：$1" >&2
  echo "SYNTAXCHECK_RC=64"
  exit 64
}

while [ $# -gt 0 ]; do
  case "$1" in
    --strict) STRICT=1; shift ;;
    --root)   [ $# -ge 2 ] || die_usage "--root 缺参数"; ROOT="$2"; shift 2 ;;
    --scan)   [ $# -ge 2 ] || die_usage "--scan 缺参数"; SCAN_DIRS="$SCAN_DIRS $2"; shift 2 ;;
    --known)  [ $# -ge 2 ] || die_usage "--known 缺参数"; KNOWN_FILE="$2"; shift 2 ;;
    --cxx)    [ $# -ge 2 ] || die_usage "--cxx 缺参数"; CXX="$2"; shift 2 ;;
    -h|--help) sed -n '2,40p' "$0"; exit 0 ;;
    -*)       die_usage "未知参数：$1" ;;
    *)        FILES="$FILES $1"; shift ;;
  esac
done

# ── 前置：仓库根 / 登记面 / 编译器（任一缺失 ⇒ 门禁不可用 rc=2）────────────
if [ ! -d "$ROOT" ]; then
  echo "门禁不可用：仓库根不存在：$ROOT" >&2
  echo "SYNTAXCHECK_RC=2"; exit 2
fi
ROOT=$(cd "$ROOT" && pwd) || exit 2

if [ -z "$KNOWN_FILE" ]; then KNOWN_FILE="$SCRIPT_DIR/known_exceptions.txt"; fi
case "$KNOWN_FILE" in /*) ;; *) KNOWN_FILE="$(pwd)/$KNOWN_FILE" ;; esac
if [ ! -f "$KNOWN_FILE" ]; then
  echo "门禁不可用：已登记项清单不存在：$KNOWN_FILE" >&2
  echo "SYNTAXCHECK_RC=2"; exit 2
fi

if ! command -v "$CXX" >/dev/null 2>&1; then
  echo "门禁不可用：编译器不存在：$CXX" >&2
  echo "SYNTAXCHECK_RC=2"; exit 2
fi

# ── 档位旗串（常规档 = 原旗串；诊断档 = 仓内构建旗串档 + 登记项 + 范围缺口）──
REG_FLAGS="-std=c++20 -fsyntax-only -Wall -Wextra -Werror -Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion"
EXT_FLAGS="-std=c++20 -fsyntax-only -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdouble-promotion -Wcast-qual -Wcast-align -Wold-style-cast -Woverloaded-virtual -Wredundant-decls -Wnon-virtual-dtor -Wnull-dereference -Wformat=2 -Wundef -Werror"
if [ "$STRICT" -eq 1 ]; then
  FLAGS="$EXT_FLAGS"; TIER="诊断档（--strict：已登记项 / 扩展告警集 / 范围缺口 一并判红）"
else
  FLAGS="$REG_FLAGS"; TIER="常规档（已登记项照常打印 + 计数，但不判红）"
fi
INCS="-I$ROOT/include -I$ROOT/src -I$ROOT/tests/Framework"

TMPD=$(mktemp -d) || { echo "门禁不可用：mktemp 失败" >&2; echo "SYNTAXCHECK_RC=2"; exit 2; }
trap 'rm -rf "$TMPD"' EXIT

# ── 登记面解析（格式非法的登记行 ⇒ 门禁不可用，杜绝「悄悄藏起失败」）──────
MALFORMED=$(awk '$1=="source" && NF<3 {print}' "$KNOWN_FILE")
if [ -n "$MALFORMED" ]; then
  echo "门禁不可用：登记项格式非法（须 <域> <路径> <理由> 三段）：" >&2
  printf '%s\n' "$MALFORMED" >&2
  echo "SYNTAXCHECK_RC=2"; exit 2
fi
awk '$1=="source" && NF>=3 {print $2}' "$KNOWN_FILE" | sort -u > "$TMPD/reg.txt"

# ── 扫描清单 ───────────────────────────────────────────────────────────────
: > "$TMPD/list.txt"
: > "$TMPD/gap.txt"
if [ -n "$FILES" ]; then
  for f in $FILES; do
    case "$f" in /*) abs="$f" ;; *) abs="$ROOT/$f" ;; esac
    if [ ! -f "$abs" ]; then
      echo "门禁不可用：待验证文件不存在：$f" >&2
      echo "SYNTAXCHECK_RC=2"; exit 2
    fi
    echo "$abs" >> "$TMPD/list.txt"
  done
  SCOPE_DESC="显式文件（$(wc -l < "$TMPD/list.txt" | tr -d ' ') 个）"
else
  [ -z "$SCAN_DIRS" ] && SCAN_DIRS="tools/verify/demo"
  for d in $SCAN_DIRS; do
    case "$d" in /*) abs="$d" ;; *) abs="$ROOT/$d" ;; esac
    if [ ! -d "$abs" ]; then
      echo "门禁不可用：扫描目录不存在：$d" >&2
      echo "SYNTAXCHECK_RC=2"; exit 2
    fi
    find "$abs" -type f -name '*.cpp' | sort >> "$TMPD/list.txt"
    # 范围缺口 = **疑似 TU 扩展名但不在白名单内**（.c/.cc/.cxx/.C/.m/.mm/.S/.asm）
    # ⚠ **不把 .md/.sh/.json 等非源文件算成缺口**（否则文档一多就假红 ⇒ 判据失真）
    find "$abs" -type f \( -iname '*.c' -o -iname '*.cc' -o -iname '*.cxx' \
      -o -iname '*.c++' -o -iname '*.m' -o -iname '*.mm' \
      -o -iname '*.s' -o -iname '*.asm' \) | sort >> "$TMPD/gap.txt"
  done
  sort -u -o "$TMPD/list.txt" "$TMPD/list.txt"
  sort -u -o "$TMPD/gap.txt" "$TMPD/gap.txt"
  SCOPE_DESC="扫描目录 [$SCAN_DIRS]"
fi

TOTAL=$(wc -l < "$TMPD/list.txt" | tr -d ' ')
if [ "$TOTAL" -eq 0 ]; then
  echo "门禁不可用：扫描到 0 个 TU（$SCOPE_DESC）⇒ **扫了 0 个不是通过**" >&2
  echo "SYNTAXCHECK_RC=2"; exit 2
fi
GAP=$(wc -l < "$TMPD/gap.txt" | tr -d ' ')

# ── 逐 TU 编译（私有头 include 目录 = 各级祖先目录）────────────────────────
OK=0; FAIL=0; REG_FAIL=0; HARD_FAIL=0
: > "$TMPD/fail_reg.txt"
: > "$TMPD/fail_hard.txt"
while IFS= read -r f; do
  [ -n "$f" ] || continue
  rel="${f#"$ROOT"/}"
  PRIV="-I$(dirname "$f")"
  # 层内私有头有两种落位（**层目录** `src/<层>/<层>Internal.h` · **模块目录**
  # `src/<层>/<模块>/<模块>Internal.h`）⇒ 取**并集**（层目录 + 层内各模块目录），
  # 对齐构建里 `target_include_directories(<层> PRIVATE src/<层>[/<模块>])` 的口径。
  rel_f="${f#"$ROOT"/}"
  case "$rel_f" in
    src/*/*)
      ldir="$ROOT/src/$(printf '%s' "$rel_f" | cut -d/ -f2)"
      if [ -d "$ldir" ]; then
        PRIV="$PRIV -I$ldir"
        for md in "$ldir"/*/; do
          [ -d "$md" ] && PRIV="$PRIV -I${md%/}"
        done
      fi
      ;;
  esac
  # shellcheck disable=SC2086
  if $CXX $FLAGS $INCS $PRIV -x c++ "$f" > "$TMPD/err.txt" 2>&1; then
    OK=$((OK+1))
    echo "  [OK]   $rel"
  else
    FAIL=$((FAIL+1))
    if grep -qxF -- "$rel" "$TMPD/reg.txt"; then
      REG_FAIL=$((REG_FAIL+1))
      echo "  [FAIL][已登记] $rel"
      echo "$rel" >> "$TMPD/fail_reg.txt"
    else
      HARD_FAIL=$((HARD_FAIL+1))
      echo "  [FAIL][违规]   $rel"
      echo "$rel" >> "$TMPD/fail_hard.txt"
    fi
    head -4 "$TMPD/err.txt" | sed "s|^|         [$rel] |"
  fi
done < "$TMPD/list.txt"

# ── 判定：退出码**只由实际统计结果**决定 ────────────────────────────────────
RC=0
[ "$HARD_FAIL" -gt 0 ] && RC=1
if [ "$STRICT" -eq 1 ]; then
  [ "$REG_FAIL" -gt 0 ] && RC=1
  [ "$GAP" -gt 0 ] && RC=1
fi

echo "语法验证: 范围=$SCOPE_DESC 扫描=$TOTAL 通过=$OK 违规=$FAIL（真违规=$HARD_FAIL 已登记=$REG_FAIL）疑似扩展名缺口=$GAP"
echo "档位: $TIER"
if [ "$REG_FAIL" -gt 0 ]; then
  echo "已登记项（登记 ≠ 豁免：常规档不计红 · 诊断档判红 · 删掉登记行即恢复判红）:"
  sed 's|^|    |' "$TMPD/fail_reg.txt"
fi
if [ "$GAP" -gt 0 ]; then
  echo "疑似扩展名缺口（范围缺口：诊断档判红 · 头/TU 扩展名不在白名单内）:"
  head -20 "$TMPD/gap.txt" | sed 's|^|    |'
fi
echo "SYNTAXCHECK_RC=$RC"
exit "$RC"
