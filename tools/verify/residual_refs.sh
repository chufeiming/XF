#!/usr/bin/env bash
# =============================================================================
#  XF — 陈旧路径「残留引用」复算（判据 ④ · 判据 ⑤ · 判据 ⑦）
#------------------------------------------------------------------------------
#  文件:   tools/verify/residual_refs.sh
#  模块:   tools/verify（复算脚本 · **未注册进 ctest** ⇒ 注册由负责人统一做）
#  职责:   把「全仓对**陈旧路径**的引用」**逐条**列出并**分类**：
#            · 活表述 = 断言「实现当前位于陈旧路径」的**现在时**句子 ⇒ **必须订正**
#            · 留痕   = **历史记录**（裁定原文 / 证据快照 / 变更记录注释）⇒ **不得改写**
#          活表述计数 > 0 ⇒ rc=1（判红）。
#------------------------------------------------------------------------------
#  用法:
#      bash tools/verify/residual_refs.sh [--root DIR] [--selftest]
#  退出码: 0 = 绿（活表述 0）· 1 = 判红（活表述 > 0 或 判据⑤ 违规）· 2 = 门禁不可用 · 64 = 用法错
#
#  扫描面（口径）:
#      **受管文件全集**（`git ls-files -z` ⇒ 不含未跟踪文件 ⇒ `build/` 下的残留副本
#      **不参与**扫描 ⇒ 与 `git grep` 口径一致）。
#      ⇒ ⇒ **本脚本自身即复算器**（判据 ⑦：复算命令可在仓内复跑）：
#          bash tools/verify/residual_refs.sh
#          # 等价的原始 grep 口径（人工核对用）：
#          git grep -n -e build/wip-linalg -- . | wc -l
#
#  分类面（口径 · 来自裁定 262 ⑬ 的「什么算残留引用」定义 —— **不是放宽判据**）:
#      ① **历史记录** ⇒ 命中位于「留痕面清单」列出的文件 ⇒ **不改写**
#         （裁定原文 / 证据快照 / 队列历史标题与 notes / 注释里的历史说明）
#      ② **活表述** ⇒ 其余命中 ⇒ **必须订正** ⇒ 本脚本判红
#      ⇒ **显式排除**：留痕面清单里的 `docs/DEFECTS/evidence/README.md`（**索引**
#        ⇒ 它的命中按**活表述**判读）—— 索引讲的是「现在」，快照讲的是「当时」。
#
#  留痕面清单（逐条理由 —— 判定来自裁定 262 ⑬ 的实测分类）:
#      docs/BACKLOG/queue.json              队列的历史标题 / notes / readScope
#                                            （★ readScope 的陈旧路径命中**全部**落在
#                                              `done` 项内（D02-A/B/C/F · OPER-SYM ·
#                                              ND-QUALITY）⇒ **无活派工影响**）
#      docs/DEFECTS/D-01-linalg-sparse-crash.md  缺陷单的历史留痕
#      docs/DEFECTS/D-10-dense-rulings.md   裁定台账（历史变更记录行**不改写**）
#      docs/DEFECTS/evidence/               证据快照（逐条留痕；**索引除外**，见上）
#      tests/CMakeLists.txt                 注释里的历史说明
#      tools/verify/run_l2.sh               修正批自身的变更记录注释
#      txt/XF/                              决策记录里的历史叙述
#
#  判据 ⑤ 守卫（不得**静默删除**仍被引用的脚本）:
#      `tools/verify/run_l2.sh` 仍被全仓多处引用 ⇒ 它**必须存在** ⇒ 缺失 ⇒ 判红。
#
#  ⚠ **已知盲区（如实登记）**: 留痕面**内部**若混入活表述，本脚本**不判读**
#     ⇒ 那是**人工审阅面**（清单逐条给了理由 ⇒ 可逐条复核）。
#  ⚠ **自排除**: 本扫描器**不含**自身（扫描器不得因自身写有模式串而判红）
#     ⇒ 自排除项在输出里**显式列出**。
#  ⚠ **模式面**: 当前只扫 **1 个**陈旧路径模式 ⇒ 新增模式须**同时**扩
#     `PATTERNS` 与留痕面清单（否则漏扫 ⇒ 假绿）。
# =============================================================================
set -u

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd) || exit 2
SELF="$SCRIPT_DIR/$(basename "$0")"
# ★ **ROOT 的解析纪律**（负责人 2026-10-24 修正 · 健壮性 · **实测踩坑两次**）：
#   原式 `ROOT="$SCRIPT_DIR/../.."` 在脚本**被拷到别处**时会把根解析成 `/`
#   （例：拷到 `/tmp/x.sh` ⇒ `/tmp/../..` = `/`）⇒ ⇒ 扫描面变成**整个文件系统**
#   ⇒ ⇒ 实测**卡死**（60 s timeout 被打满）⇒ ⇒ 直接威胁门禁 TIMEOUT（**假红**）。
#   ⇒ ★ **两次踩坑的教训**：① 只加 `git rev-parse --show-toplevel` 回退**不够**
#     —— 脚本被拷到 **git 仓外**时 git 也解析不出来 ⇒ 仍回退到 `/` ⇒ 仍卡死；
#     ⇒ ⇒ 守卫必须**在枚举之前**，且**不得**有「解析不出来就相对推导」的退路。
#   ⇒ ★ **判据零变化**：脚本住在 `<仓>/tools/verify/` 时，
#     `git rev-parse --show-toplevel` 与 `../..` **同解**（仓根）⇒ 扫描面不变。
ROOT=""                # ← 空 ⇒ 待解析（★ `--root` 优先 ⇒ 故解析放在参数解析**之后**）
SELFTEST=0

die_usage() {
    echo "用法错误：$1" >&2
    echo "RESIDUAL_REFS_RC=64"
    exit 64
}

while [ $# -gt 0 ]; do
    case "$1" in
        --root)     [ $# -ge 2 ] || die_usage "--root 缺参数"; ROOT="$2"; shift 2 ;;
        --selftest) SELFTEST=1; shift ;;
        -h|--help)  sed -n '2,42p' "$0"; exit 0 ;;
        *)          die_usage "未知参数：$1" ;;
    esac
done

# ── 扫描面解析（★ 守卫在**枚举之前**：解析不出 ⇒ 拒绝执行，不许退化为「扫全盘」）──
if [ -z "$ROOT" ]; then
    ROOT="$(git -C "$SCRIPT_DIR" rev-parse --show-toplevel 2>/dev/null || true)"
fi
if [ -z "$ROOT" ]; then
    echo "门禁不可用：无法确定扫描面（脚本不在 git 仓内且未给 --root）⇒ **拒绝执行**" >&2
    echo "  ⇒ ★ 不得回退到相对推导（那可能扫到**整个文件系统** ⇒ 卡死 ⇒ 门禁假红）" >&2
    echo "RESIDUAL_REFS_RC=2"; exit 2
fi
if [ ! -d "$ROOT" ]; then
    echo "门禁不可用：根目录不存在：$ROOT" >&2
    echo "RESIDUAL_REFS_RC=2"; exit 2
fi
ROOT=$(cd "$ROOT" && pwd) || exit 2
# ★ **文件系统顶层守卫**：根解析成顶层 ⇒ 扫描面必异常大 ⇒ 拒绝执行
case "$ROOT" in
    /|/usr|/etc|/var|/home|/root|/mnt|/media|/opt|/srv)
        echo "门禁不可用：根目录 $ROOT 是**文件系统顶层**⇒ 扫描面异常大 ⇒ 拒绝执行" >&2
        echo "RESIDUAL_REFS_RC=2"; exit 2 ;;
esac

# ── 陈旧路径模式面（新增模式 ⇒ 同步扩留痕面清单）────────────────────────────
PATTERNS="build/wip-linalg"

# ── 留痕面（历史记录 ⇒ 不改写）─────────────────────────────────────────────
HISTORY_FILES="docs/BACKLOG/queue.json
docs/DEFECTS/D-01-linalg-sparse-crash.md
docs/DEFECTS/D-10-dense-rulings.md
docs/DEFECTS/evidence/
tests/CMakeLists.txt
tools/verify/run_l2.sh
txt/XF/"

# ── 显式排除（即便落在留痕面目录内，也按**活表述**判读）──────────────────────
LIVE_EXCLUDES="docs/DEFECTS/evidence/README.md"

# ── 判据 ⑤ 守卫：仍被引用的脚本不得被删除 ──────────────────────────────────
GUARD_SCRIPT="tools/verify/run_l2.sh"

is_live_excluded() {
    p="$1"
    for x in $LIVE_EXCLUDES; do
        [ "$p" = "$x" ] && return 0
    done
    return 1
}

is_history() {
    p="$1"
    if is_live_excluded "$p"; then return 1; fi
    for k in $HISTORY_FILES; do
        case "$p" in
            "$k" | "$k"*) return 0 ;;
        esac
    done
    return 1
}

TMPD=$(mktemp -d) || { echo "门禁不可用：mktemp 失败" >&2; echo "RESIDUAL_REFS_RC=2"; exit 2; }
trap 'rm -rf "$TMPD"' EXIT

# ── 受管文件清单（git 仓 ⇒ `git ls-files -z`；否则 ⇒ `find`（自测夹具用））──
# ⚠ `-z` + `core.quotePath=false` ⇒ 路径**含非 ASCII** 时不被 git 转义加引号
#   （否则 `txt/XF/21_架构决策记录.md` 这类文件会被**静默跳过** ⇒ 漏扫 ⇒ 假绿）
: > "$TMPD/files.nul"
IS_GIT=0
if git -C "$ROOT" rev-parse --is-inside-work-tree >/dev/null 2>&1; then
    IS_GIT=1
    git -c core.quotePath=false -C "$ROOT" ls-files -z > "$TMPD/files.nul"
    SCOPE="受管文件全集（git ls-files -z · 不含未跟踪文件）"
else
    find "$ROOT" -type f -print0 | sed -z "s|^$ROOT/||" > "$TMPD/files.nul"
    SCOPE="普通文件全集（非 git 根 · 自测夹具）"
fi
NFILES=0
while IFS= read -r -d '' f; do
    [ -n "$f" ] && NFILES=$((NFILES+1))
done < "$TMPD/files.nul"
if [ "$NFILES" -eq 0 ]; then
    echo "门禁不可用：扫到 0 个文件（$ROOT）⇒ **扫了 0 个不是通过**" >&2
    echo "RESIDUAL_REFS_RC=2"; exit 2
fi
# ★ **扫描面异常大的上界守卫**（负责人 2026-10-24 修正 · 健壮性）：
#   根解析错位时扫描面可能变成**整个文件系统** ⇒ ⇒ 实测**卡死**（分钟级不返回）
#   ⇒ ⇒ 直接威胁门禁 TIMEOUT（超时 = **假红**，不是判红）。
#   ⇒ ★ **只拒绝执行**（rc=2「门禁不可用」），**不放宽也不收紧任何判据**。
if [ "$NFILES" -gt 20000 ]; then
    echo "门禁不可用：扫到 $NFILES 个文件（> 20000 上限）⇒ **扫描面异常大**（ROOT 解析错位？）⇒ 拒绝执行" >&2
    echo "RESIDUAL_REFS_RC=2"; exit 2
fi

# ── 扫描（逐模式 ⇒ 命中记录 `文件:行:模式:内容`）────────────────────────────
# ★ **快路径（负责人 2026-10-24 优化 · 只改算法、不改判据）**：git 仓内改用**单次**
#   `git grep` 取代「逐文件 `grep` + `awk`」循环。
#   ⇒ ★ **实测动因（WSL ⇒ /mnt/e NTFS 路径）**：逐文件循环 **34.5–55.3 s**
#     （530 个受管文件 × 2 次进程 spawn ≈ 1060 次）vs 单次 `git grep` **2.4 s**
#     ⇒ **提速 ~14–23×** ⇒ ★ 直接关系门禁 TIMEOUT 余量
#     （前车：depscan 474.99 s vs TIMEOUT 300 ⇒ 必然超时 ⇒ 假失败）。
#   ⇒ ★ **判据零变化**：模式集 · 分类面 · 自排除 · 计数口径 · 输出行序 **全部不动**
#     ⇒ ★ **证据 = 输出逐字相同 + rc 相同 + 自测 4/4**（负责人实测 · 见 D-10 裁定 263 ④）
#   ⇒ ★ 路径口径：`git -C "$ROOT" grep -- .` 输出**相对 `$ROOT`** 的路径
#     ⇒ 与旧循环的相对路径口径**同形**（含 `$ROOT` 为子目录时的行为）。
: > "$TMPD/all.txt"
# 自排除用的相对路径（`$SELF` 在 `$ROOT` 之下时才有相对形态）
SELF_REL=""
case "$SELF" in
    "$ROOT"/*) SELF_REL="${SELF#"$ROOT"/}" ;;
esac
for pat in $PATTERNS; do
    if [ "$IS_GIT" = "1" ]; then
        # ★ `core.quotePath=false` ⇒ 非 ASCII 路径**不被 git 转义加引号**
        #   （否则 `txt/XF/21_架构决策记录.md` 这类文件会被**静默跳过** ⇒ 漏扫 ⇒ 假绿）
        # ★ `-I` ⇒ 二进制文件不参与匹配（与旧逐文件 `grep -I` **同口径**）
        git -c core.quotePath=false -C "$ROOT" grep -I -n -F -e "$pat" -- . 2>/dev/null \
            | awk -v P="$pat" -v SELF="$SELF_REL" '
                { i = index($0, ":"); if (i == 0) next
                  p = substr($0, 1, i-1); if (p == SELF) next        # 自排除
                  r = substr($0, i+1); j = index(r, ":"); if (j == 0) next
                  n = substr(r, 1, j-1); t = substr(r, j+1)
                  printf "%s:%s:%s:%s\n", p, n, P, t }' \
            >> "$TMPD/all.txt"
    else
        while IFS= read -r -d '' f; do
            [ -n "$f" ] || continue
            [ -f "$ROOT/$f" ] || continue
            [ "$ROOT/$f" = "$SELF" ] && continue          # 自排除
            grep -I -n -F -e "$pat" -- "$ROOT/$f" 2>/dev/null \
                | awk -v F="$f" -v P="$pat" \
                    '{ i = index($0, ":"); printf "%s:%s:%s:%s\n", F, substr($0,1,i-1), P, substr($0,i+1) }' \
                >> "$TMPD/all.txt"
        done < "$TMPD/files.nul"
    fi
done

# ── 分类（逐条 ⇒ 文件:行 · 分类 · 摘要）────────────────────────────────────
: > "$TMPD/live.txt"
: > "$TMPD/hist.txt"
LINES=0; OCC=0; LIVE=0; HIST=0
while IFS= read -r rec; do
    [ -n "$rec" ] || continue
    f="${rec%%:*}"; rest="${rec#*:}"
    n="${rest%%:*}"; rest="${rest#*:}"
    pat="${rest%%:*}"; txt="${rest#*:}"
    occ=$(printf '%s' "$txt" | grep -o -F -e "$pat" 2>/dev/null | wc -l | tr -d ' ')
    [ -z "$occ" ] && occ=1
    LINES=$((LINES+1)); OCC=$((OCC+occ))
    summary=$(printf '%s' "$txt" | cut -c1-150)
    if is_history "$f"; then
        HIST=$((HIST+1))
        printf '%s:%s  [留痕]    %s\n' "$f" "$n" "$summary" >> "$TMPD/hist.txt"
    else
        LIVE=$((LIVE+1))
        printf '%s:%s  [活表述]  %s\n' "$f" "$n" "$summary" >> "$TMPD/live.txt"
    fi
done < "$TMPD/all.txt"

# ── 判据 ⑤ 守卫 ────────────────────────────────────────────────────────────
GUARD_BAD=0
if [ -d "$ROOT/tools/verify" ] && [ ! -f "$ROOT/$GUARD_SCRIPT" ]; then
    echo "[判据⑤] $GUARD_SCRIPT 缺失 ⇒ 仍被全仓引用的脚本被删除 ⇒ 判红"
    GUARD_BAD=1
fi

# ── 判定 ────────────────────────────────────────────────────────────────────
RC=0
[ "$LIVE" -gt 0 ] && RC=1
[ "$GUARD_BAD" -gt 0 ] && RC=1

echo "=== 陈旧路径残留引用复算（判据 ④）· 根=$ROOT ==="
echo "模式=$PATTERNS · 扫描面=$SCOPE · 文件数=$NFILES"
echo "命中行数=$LINES · 命中处数=$OCC · 分类：活表述=$LIVE 留痕=$HIST"
echo
echo "--- 活表述（**必须订正** ⇒ 计数须为 0）---"
if [ "$LIVE" -gt 0 ]; then
    cat "$TMPD/live.txt"
else
    echo "（无）"
fi
echo
echo "--- 留痕（**历史记录** ⇒ 不改写）---"
if [ "$HIST" -gt 0 ]; then
    cat "$TMPD/hist.txt"
else
    echo "（无）"
fi
echo
echo "自排除（本扫描器自身，不参与判定）：$SELF"
echo "判据⑤ 守卫（$GUARD_SCRIPT 必须存在）：$([ "$GUARD_BAD" -eq 0 ] && echo OK || echo VIOLATED)"
echo "复算命令：bash tools/verify/residual_refs.sh"
echo "RESIDUAL_REFS_RC=$RC"

if [ "$SELFTEST" -eq 1 ]; then
    # ── 自测（判别力对照：阳性 / 阴性 / 不可用 / 判据⑤）────────────────────
    TD=$(mktemp -d) || exit 2
    FAIL=0
    run_case() {
        # $1 = 期望 rc · $2 = 用例名 · $3 = 夹具根
        out=$(bash "$SELF" --root "$3" 2>&1); rc=$?
        if [ "$rc" -eq "$1" ]; then
            echo "[SELFTEST][PASS] $2（期望 rc=$1 · 实得 rc=$rc）"
        else
            echo "[SELFTEST][FAIL] $2（期望 rc=$1 · 实得 rc=$rc）"
            printf '%s\n' "$out" | head -20
            FAIL=1
        fi
    }
    # 阳性：活表述（放在**留痕面目录内**、但被显式排除的索引文件里）⇒ rc=1
    mkdir -p "$TD/f1/docs/DEFECTS/evidence"
    printf 'L2 稀疏的实现在 build/wip-linalg/ 下迭代。\n' \
        > "$TD/f1/docs/DEFECTS/evidence/README.md"
    run_case 1 "阳性对照（活表述 ⇒ 期望 rc=1）" "$TD/f1"
    # 阴性：同一条句子只落在留痕面文件里 ⇒ rc=0
    mkdir -p "$TD/f2/docs/DEFECTS"
    printf '裁定原文：旧编译行指向 build/wip-linalg/。\n' \
        > "$TD/f2/docs/DEFECTS/D-10-dense-rulings.md"
    run_case 0 "阴性对照（留痕 ⇒ 期望 rc=0）" "$TD/f2"
    # 不可用：扫到 0 个文件 ⇒ rc=2
    mkdir -p "$TD/f3"
    run_case 2 "不可用对照（扫到 0 个文件 ⇒ 期望 rc=2）" "$TD/f3"
    # 判据⑤：`tools/verify/` 在、`run_l2.sh` 不在 ⇒ rc=1
    mkdir -p "$TD/f4/tools/verify"
    printf 'x\n' > "$TD/f4/tools/verify/other.sh"
    run_case 1 "判据⑤ 对照（被引用脚本被删 ⇒ 期望 rc=1）" "$TD/f4"
    rm -rf "$TD"
    echo "SELFTEST_RC=$([ "$FAIL" -eq 0 ] && echo 0 || echo 1)"
    exit "$FAIL"
fi

exit "$RC"
