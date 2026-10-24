#!/usr/bin/env bash
# =============================================================================
#  XF — `tools/verify/` 两个门禁的**阳性对照 + 阴性对照 + 档位对照**自检
#------------------------------------------------------------------------------
#  文件:   tools/verify/selftest/selftest_verify.sh
#  模块:   tools/verify（门禁量具自检 · **待负责人接入 ctest**）
#  职责:   证明 `hdrcheck.sh` / `syntaxcheck.sh` **真的有牙齿**：
#            ① 阴性对照：干净输入 ⇒ rc=0
#            ② 阳性对照：能触发违规的最小输入 ⇒ rc≠0 ⇒ **恢复后必须回到 0**
#            ③ 档位对照：已登记项 ⇒ 常规档仍 rc=0、诊断档 rc=1
#            ④ 不可用对照：扫到 0 个 ⇒ rc=2（**扫了 0 个不是通过**）
#            ⑤ 用法错对照：非法参数 ⇒ rc=64
#  纪律:   全部走**真实 CLI 路径**（子进程调用脚本，不 source 内部逻辑）⇒
#          量具的判别力可被独立复现。
#  依赖:   POSIX 基础工具 + g++（与被测脚本同款）
#  退出码: 0 = 全部对照通过 · 1 = 有对照未达预期
# =============================================================================
set -u

SELFDIR=$(cd "$(dirname "$0")" && pwd) || exit 2
VERIFY_DIR=$(cd "$SELFDIR/.." && pwd) || exit 2
HDRCHECK="$VERIFY_DIR/hdrcheck.sh"
SYNTAXCHECK="$VERIFY_DIR/syntaxcheck.sh"

PASSED=0
FAILED=0

# ── 对照执行器：跑真实 CLI，核对退出码 ─────────────────────────────────────
# check <标签> <期望 rc> <命令…>
check() {
  label="$1"; want="$2"; shift 2
  out=$("$@" 2>&1)
  got=$?
  if [ "$got" -eq "$want" ]; then
    PASSED=$((PASSED+1))
    echo "[selftest] PASS  $label：期望 rc=$want / 实得 rc=$got"
  else
    FAILED=$((FAILED+1))
    echo "[selftest] FAIL  $label：期望 rc=$want / 实得 rc=$got"
    printf '%s\n' "$out" | head -8 | sed 's/^/            | /'
  fi
}

TMPD=$(mktemp -d) || { echo "自检不可用：mktemp 失败"; echo "SELFTEST_RC=2"; exit 2; }
trap 'rm -rf "$TMPD"' EXIT

ROOT="$TMPD/root"
mkdir -p "$ROOT/include/XF" "$ROOT/src" "$ROOT/empty/include/XF" "$ROOT/empty/src"

# ⚠ **夹具必须用包含守卫、不能用 `#pragma once`**：被测脚本把每个头当作**主文件**
#   编译（`-x c++`）⇒ GCC 对主文件里的 `#pragma once` 报
#   `-Werror=pragma-once-outside-header` ⇒ 夹具若用 `#pragma once` 会被误判为违规。
cat > "$ROOT/include/XF/Good.h" <<'EOF'
#ifndef XF_GOOD_H
#define XF_GOOD_H
int xf_good_header_symbol = 1;
#endif
EOF
cat > "$ROOT/src/Good.cpp" <<'EOF'
int xf_good_tu_symbol = 1;
EOF
# 违规夹具**先放在树外**（阴性对照阶段树里必须只有干净文件）
cat > "$TMPD/Bad.h" <<'EOF'
#ifndef XF_BAD_H
#define XF_BAD_H
int xf_bad_header_symbol = undefined_symbol_xyz;
#endif
EOF
cat > "$TMPD/Bad.cpp" <<'EOF'
int xf_bad_tu_symbol = undefined_symbol_xyz;
EOF

REG="$TMPD/known.txt"
: > "$REG"

HDR_CLEAN=(bash "$HDRCHECK" --root "$ROOT" --include-dir include/XF --known "$REG")
SRC_CLEAN=(bash "$SYNTAXCHECK" --root "$ROOT" --scan src --known "$REG")

echo "[selftest] ① 阴性对照（干净输入 ⇒ 必须 rc=0）"
check "hdrcheck 干净头" 0 "${HDR_CLEAN[@]}"
check "syntaxcheck 干净 TU" 0 "${SRC_CLEAN[@]}"

echo "[selftest] ② 阳性对照（违规输入 ⇒ 必须 rc≠0）"
cp "$TMPD/Bad.h" "$ROOT/include/XF/Bad.h"
check "hdrcheck 含违规头 ⇒ 判红" 1 "${HDR_CLEAN[@]}"
rm -f "$ROOT/include/XF/Bad.h"
cp "$TMPD/Bad.cpp" "$ROOT/src/Bad.cpp"
check "syntaxcheck 含违规 TU ⇒ 判红" 1 "${SRC_CLEAN[@]}"
rm -f "$ROOT/src/Bad.cpp"

echo "[selftest] ③ 恢复后必须回到 0（判定不残留）"
check "hdrcheck 恢复后" 0 "${HDR_CLEAN[@]}"
check "syntaxcheck 恢复后" 0 "${SRC_CLEAN[@]}"

echo "[selftest] ④ 档位对照（已登记项 ⇒ 常规档不判红 · 诊断档判红）"
printf 'header include/XF/Bad.h 自检用登记项（验证档位分叉）\n' > "$REG"
printf 'source src/Bad.cpp 自检用登记项（验证档位分叉）\n' >> "$REG"
cp "$TMPD/Bad.h" "$ROOT/include/XF/Bad.h"
check "hdrcheck 登记项 · 常规档仍绿" 0 "${HDR_CLEAN[@]}"
check "hdrcheck 登记项 · 诊断档判红" 1 \
  bash "$HDRCHECK" --strict --root "$ROOT" --include-dir include/XF --known "$REG"
rm -f "$ROOT/include/XF/Bad.h"
cp "$TMPD/Bad.cpp" "$ROOT/src/Bad.cpp"
check "syntaxcheck 登记项 · 常规档仍绿" 0 "${SRC_CLEAN[@]}"
check "syntaxcheck 登记项 · 诊断档判红" 1 \
  bash "$SYNTAXCHECK" --strict --root "$ROOT" --scan src --known "$REG"
rm -f "$ROOT/src/Bad.cpp"
: > "$REG"

echo "[selftest] ⑤ 不可用对照（扫到 0 个 ⇒ 必须 rc=2，**不得**当通过）"
check "hdrcheck 空扫描根" 2 \
  bash "$HDRCHECK" --root "$ROOT/empty" --include-dir include/XF --known "$REG"
check "syntaxcheck 空扫描根" 2 \
  bash "$SYNTAXCHECK" --root "$ROOT/empty" --scan src --known "$REG"

echo "[selftest] ⑥ 用法错对照（非法参数 ⇒ 必须 rc=64）"
check "hdrcheck 非法参数" 64 bash "$HDRCHECK" --no-such-flag
check "syntaxcheck 非法参数" 64 bash "$SYNTAXCHECK" --no-such-flag

echo ""
echo "[selftest] 合计 $((PASSED+FAILED)) 项，失败 $FAILED 项"
if [ "$FAILED" -eq 0 ]; then
  echo "SELFTEST_RC=0"
  exit 0
fi
echo "SELFTEST_RC=1"
exit 1
