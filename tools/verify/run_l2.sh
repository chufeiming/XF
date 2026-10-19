#!/usr/bin/env bash
# L2 稀疏实现当前的实测状态（不含 CMake，直接 g++）
set -u
cd /mnt/e/MiniMax/XF || exit 2
FLAGS="-std=c++20 -Iinclude -Isrc -Itests/Framework -Wall -Wextra -Werror \
-Wconversion -Wold-style-cast -Wcast-qual -Wdouble-promotion"
g++ $FLAGS build/wip-linalg/Csr.cpp build/wip-linalg/Oper.cpp \
    build/wip-linalg/Ordering.cpp build/wip-linalg/TestSparse.cpp \
    src/Core/Service/Mem.cpp src/Core/Service/Status.cpp \
    src/Core/Service/Diag.cpp src/Core/Service/Handle.cpp -o /tmp/l2run 2>&1 | head -6
if [ ! -x /tmp/l2run ]; then echo "编译失败"; exit 1; fi
echo "=== 运行 ==="
/tmp/l2run 2>&1 | head -26
echo "=== exit=$? ==="
