#!/usr/bin/env bash
# 逐头语法验证：每个公共头都必须能独立通过 -Wall -Wextra -Werror -fsyntax-only
# （接口先行的最低要求：公共头自包含且零告警）
set -u
cd /mnt/e/MiniMax/XF || exit 2
ok=0; bad=0; failed=""
while IFS= read -r h; do
  if g++ -std=c++20 -Iinclude -fsyntax-only -Wall -Wextra -Werror -x c++ "$h" 2>/tmp/hdr.err; then
    ok=$((ok+1))
  else
    bad=$((bad+1)); failed="$failed $h"
    head -3 /tmp/hdr.err | sed "s|^|    [$h] |"
  fi
done < <(find include/XF -name '*.h' | sort)
echo "公共头语法验证: OK=$ok  FAIL=$bad"
[ -n "$failed" ] && echo "失败:$failed"
exit 0