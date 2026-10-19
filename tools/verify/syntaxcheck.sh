#!/usr/bin/env bash
# 逐文件语法验证
set -u
cd /mnt/e/MiniMax/XF || exit 2
FLAGS="-std=c++20 -Iinclude -Isrc -Itests/Framework -Wall -Wextra -Werror -Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion"
ok=0; bad=0
for f in "$@"; do
  if g++ $FLAGS -fsyntax-only "$f" 2>/tmp/hdrchk.err; then
    echo "  [OK]   $f"; ok=$((ok+1))
  else
    echo "  [FAIL] $f"; head -4 /tmp/hdrchk.err | sed 's/^/         /'; bad=$((bad+1))
  fi
done
echo "语法验证: OK=$ok FAIL=$bad"
