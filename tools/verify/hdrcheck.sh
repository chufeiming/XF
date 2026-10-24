#!/usr/bin/env bash
# =============================================================================
#  XF — 公共头「自包含 + 零告警」门禁（hdrcheck）
#------------------------------------------------------------------------------
#  文件:   tools/verify/hdrcheck.sh
#  模块:   tools/verify（门禁 · **待负责人接入 ctest**）
#  职责:   每个公共头都必须**独立**通过语法检查（自包含 + 零告警）
#          —— 接口先行的最低要求：公共头可被单独 include
#------------------------------------------------------------------------------
#  用法:
#      bash tools/verify/hdrcheck.sh [--strict] [--root DIR]
#                                    [--include-dir REL] [--known FILE] [--cxx CC]
#  退出码: 0 = 绿 · 1 = 判红（真违规）· 2 = 门禁不可用 · 64 = 用法错
#  档位（对齐 `AGENTS.md §2.1`「--strict 是诊断档」）：
#      常规档（默认）    = 真违规判红 ⇒ rc=1；**已登记项仍 rc=0**
#      诊断档(--strict)  = 已登记项 + 扩展告警集 + 疑似扩展名缺口 一并判红
#  扫描范围（口径）:
#      <root>/<include-dir> 下**递归**全部普通文件，扩展名白名单 = **.h**
#      · 口径复算（仓内公共头扩展名普查）:
#          find include/XF -type f | sed 's|.*/||' | sed 's|^.*\.|.|' | sort | uniq -c
#        ⇒ 实测 **69 个 .h / 69 个文件** ⇒ 白名单**完备**（无其它扩展名）
#      · 白名单**外**的**疑似头扩展名**（.hpp/.hh/.hxx/.ipp/.tcc/.inl）必须报出
#        （否则将来新增扩展名会被静默漏扫 ⇒ 假绿）；**文档/脚本不算缺口**
#        （否则文档一多就假红 ⇒ 判据失真）
#      · 编译时每个头都当作**主文件**（`-x c++`）⇒ GCC 对 `#pragma once` 报
#        `-Werror=pragma-once-outside-header` ⇒ 本门禁要求**包含守卫**
#        （与 G9 `plancheck` 的 include 守卫口径一致）
#  已登记项: <脚本目录>/known_exceptions.txt（默认 **0 条** ⇒ 两档判定等价）
#  依赖:   POSIX 基础工具（find/sed/awk/sort/wc/grep/mktemp）+ g++（可用 --cxx 覆盖）
#  不变量: ① 退出码**只由实际统计结果**决定（不再有恒绿的 `exit 0`）
#          ② 扫到 **0** 个头 ⇒ rc=2（**扫了 0 个不是通过**）
#          ③ 常规档**不因**已登记项判红（登记 ≠ 豁免，只是可见）
# =============================================================================
set -u

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd) || exit 2
REPO=$(cd "$SCRIPT_DIR/../.." && pwd) || exit 2

STRICT=0
ROOT="$REPO"
INCLUDE_DIR="include/XF"
KNOWN_FILE=""
CXX="${CXX:-g++}"

die_usage() {
  echo "用法错误：$1" >&2
  echo "HDRCHECK_RC=64"
  exit 64
}

while [ $# -gt 0 ]; do
  case "$1" in
    --strict)      STRICT=1; shift ;;
    --root)        [ $# -ge 2 ] || die_usage "--root 缺参数"; ROOT="$2"; shift 2 ;;
    --include-dir) [ $# -ge 2 ] || die_usage "--include-dir 缺参数"; INCLUDE_DIR="$2"; shift 2 ;;
    --known)       [ $# -ge 2 ] || die_usage "--known 缺参数"; KNOWN_FILE="$2"; shift 2 ;;
    --cxx)         [ $# -ge 2 ] || die_usage "--cxx 缺参数"; CXX="$2"; shift 2 ;;
    -h|--help)     sed -n '2,32p' "$0"; exit 0 ;;
    *)             die_usage "未知参数：$1" ;;
  esac
done

# ── 前置：仓库根 / 登记面 / 编译器 / 扫描根（任一缺失 ⇒ 门禁不可用 rc=2）─────
if [ ! -d "$ROOT" ]; then
  echo "门禁不可用：仓库根不存在：$ROOT" >&2
  echo "HDRCHECK_RC=2"; exit 2
fi
ROOT=$(cd "$ROOT" && pwd) || exit 2

if [ -z "$KNOWN_FILE" ]; then KNOWN_FILE="$SCRIPT_DIR/known_exceptions.txt"; fi
case "$KNOWN_FILE" in /*) ;; *) KNOWN_FILE="$(pwd)/$KNOWN_FILE" ;; esac
if [ ! -f "$KNOWN_FILE" ]; then
  echo "门禁不可用：已登记项清单不存在：$KNOWN_FILE" >&2
  echo "HDRCHECK_RC=2"; exit 2
fi

if ! command -v "$CXX" >/dev/null 2>&1; then
  echo "门禁不可用：编译器不存在：$CXX" >&2
  echo "HDRCHECK_RC=2"; exit 2
fi

SCAN_DIR="$ROOT/$INCLUDE_DIR"
if [ ! -d "$SCAN_DIR" ]; then
  echo "门禁不可用：扫描根不存在：$SCAN_DIR" >&2
  echo "HDRCHECK_RC=2"; exit 2
fi

# ── 档位旗串（常规档 = 原口径；诊断档 = 仓内构建旗串档 + 登记项 + 范围缺口）──
REG_FLAGS="-std=c++20 -fsyntax-only -Wall -Wextra -Werror"
EXT_FLAGS="-std=c++20 -fsyntax-only -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
-Wdouble-promotion -Wcast-qual -Wcast-align -Wold-style-cast -Woverloaded-virtual \
-Wredundant-decls -Wnon-virtual-dtor -Wnull-dereference -Wformat=2 -Wundef -Werror"
if [ "$STRICT" -eq 1 ]; then
  FLAGS="$EXT_FLAGS"; TIER="诊断档（--strict：已登记项 / 扩展告警集 / 范围缺口 一并判红）"
else
  FLAGS="$REG_FLAGS"; TIER="常规档（已登记项照常打印 + 计数，但不判红）"
fi

TMPD=$(mktemp -d) || { echo "门禁不可用：mktemp 失败" >&2; echo "HDRCHECK_RC=2"; exit 2; }
trap 'rm -rf "$TMPD"' EXIT

# ── 登记面解析（格式非法的登记行 ⇒ 门禁不可用，杜绝「悄悄藏起失败」）──────
MALFORMED=$(awk '$1=="header" && NF<3 {print}' "$KNOWN_FILE")
if [ -n "$MALFORMED" ]; then
  echo "门禁不可用：登记项格式非法（须 <域> <路径> <理由> 三段）：" >&2
  printf '%s\n' "$MALFORMED" >&2
  echo "HDRCHECK_RC=2"; exit 2
fi
awk '$1=="header" && NF>=3 {print $2}' "$KNOWN_FILE" | sort -u > "$TMPD/reg.txt"

# ── 扫描清单（白名单 = .h；疑似头扩展名单列 ⇒ 范围缺口可见）──────────────
find "$SCAN_DIR" -type f -name '*.h' | sort > "$TMPD/list.txt"
TOTAL=$(wc -l < "$TMPD/list.txt" | tr -d ' ')
if [ "$TOTAL" -eq 0 ]; then
  echo "门禁不可用：扫描到 0 个公共头（$SCAN_DIR）⇒ **扫了 0 个不是通过**" >&2
  echo "HDRCHECK_RC=2"; exit 2
fi
find "$SCAN_DIR" -type f \( -iname '*.hpp' -o -iname '*.hh' -o -iname '*.hxx' \
  -o -iname '*.ipp' -o -iname '*.tcc' -o -iname '*.inl' \) | sort > "$TMPD/gap.txt"
GAP=$(wc -l < "$TMPD/gap.txt" | tr -d ' ')

# ── 逐头编译（每个头单独作为主文件 ⇒ 验证**自包含**）──────────────────────
OK=0; FAIL=0; REG_FAIL=0; HARD_FAIL=0
: > "$TMPD/fail_reg.txt"
: > "$TMPD/fail_hard.txt"
while IFS= read -r h; do
  [ -n "$h" ] || continue
  rel="${h#"$ROOT"/}"
  # shellcheck disable=SC2086
  if $CXX $FLAGS -I"$ROOT/include" -x c++ "$h" > "$TMPD/err.txt" 2>&1; then
    OK=$((OK+1))
  else
    FAIL=$((FAIL+1))
    if grep -qxF -- "$rel" "$TMPD/reg.txt"; then
      REG_FAIL=$((REG_FAIL+1))
      echo "[FAIL][已登记] $rel"
      echo "$rel" >> "$TMPD/fail_reg.txt"
    else
      HARD_FAIL=$((HARD_FAIL+1))
      echo "[FAIL][违规]   $rel"
      echo "$rel" >> "$TMPD/fail_hard.txt"
    fi
    head -3 "$TMPD/err.txt" | sed "s|^|    [$rel] |"
  fi
done < "$TMPD/list.txt"

# ── 判定：退出码**只由实际统计结果**决定 ────────────────────────────────────
RC=0
[ "$HARD_FAIL" -gt 0 ] && RC=1
if [ "$STRICT" -eq 1 ]; then
  [ "$REG_FAIL" -gt 0 ] && RC=1
  [ "$GAP" -gt 0 ] && RC=1
fi

echo "公共头语法验证: 扫描=$TOTAL 通过=$OK 违规=$FAIL（真违规=$HARD_FAIL 已登记=$REG_FAIL）疑似扩展名缺口=$GAP"
echo "档位: $TIER"
if [ "$REG_FAIL" -gt 0 ]; then
  echo "已登记项（登记 ≠ 豁免：常规档不计红 · 诊断档判红 · 删掉登记行即恢复判红）:"
  sed 's|^|    |' "$TMPD/fail_reg.txt"
fi
if [ "$GAP" -gt 0 ]; then
  echo "疑似扩展名缺口（范围缺口：诊断档判红 · 头/TU 扩展名不在白名单内）:"
  head -20 "$TMPD/gap.txt" | sed 's|^|    |'
fi
echo "HDRCHECK_RC=$RC"
exit "$RC"
