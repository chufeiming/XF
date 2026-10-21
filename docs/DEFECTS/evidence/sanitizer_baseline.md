# 消毒器（ASan / UBSan / TSan）构型取证基线

> 记录时间：2026-10-22　执行环境：**WSL Ubuntu-26.04**
> （`cmake 4.2.3` / `g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0` / `ninja` / `python3 3.14.4` / 36 核 / 31 GiB）
> 执行人：组员（消毒器取证）　**钉住的 commit：`4b90171bc6850cec2ea5e5843846fedccea11ee4`（`master`）**
>
> ⚠ **取证期间 HEAD 前移到 `1beb13dc`**（并发组员的**纯文档**提交）。
> 已核验代码/构建/测试路径**零差异** ⇒ 本文档读数对当前 HEAD 同样成立（详见 §1.1）。
> 引用数字时仍须注明**钉住的是 `4b90171b`**。
>
> ⚠ **本文档里的每个数字都是实跑出来的**。凡未实跑到的，一律写「**未实测**」，
> 不写"预期值"充数（`docs/DEFECTS/README.md` 经验 3/4/5 的同一条纪律）。
>
> ⚠ **本文件只取证，不改任何源码与构建脚本**。构型文本以**片段**形式交稿（§3），
> 由项目负责人落地。

---

## 0. 摘要

| 构型 | 构建 | ctest | 通过 | 失败 | 消毒器报告 | 判读 |
|---|---|---|---|---|---|---|
| **无消毒器基线**（Debug，同一棵树） | rc=0 | 67 项 | **67** | **0** | — | 参照系：证明下述红灯**不是**历史遗留 |
| **ASan + UBSan** | rc=0 | 67 项 | **54** | **13** | UBSan 12 处 + LSan 1 处 | 13 个失败 = **1 个真缺陷** + **1 个"有意为之"冲突**（详见 §6） |
| **TSan** | rc=0 | 67 项 | **67** | **0** | 0 处 | ⚠ **零发现强度弱**：测试集里**没有任何并发代码**（§6.3 C-4） |

**牙齿自证（零发现必须先证明消毒器在工作）**：向**产品代码**注入越界 / UB / 数据竞争后，
- ASan+UBSan：失败用例 **13 → 17**，新增 4 个红灯全部指名被注入的文件:行（§5.2）；
- TSan：探针报出 1 处 data race，栈帧落在 `src/Core/Service/Thread.cpp`（§5.3）。

⇒ **"消毒器在工作"这件事本身已被实测坐实**，不是靠声明。

**可复现性**：§2 的一键脚本在**全新的空目录**上从零复跑了一遍，失败用例集合与消毒器报告条数
**逐项一致**（§4.4）。

---

## 1. 取证边界与可复现性

### 1.1 为什么必须钉住 commit

并发组员的工作树在本次取证期间**仍在变动**（取证**中段**的 `git status --porcelain` 采样显示
1 个并发组员改动的 `txt/XF/22_接口分层与命名体系审计计划.md`，**与本次取证无关**；
该改动随后被提交，取证**末态**的仓库状态见 §10）。
⇒ 若直接在工作树里构建，读数会随别人的改动漂移，**不可复现**。

**做法**：`git archive HEAD | tar -x -C <快照树>` 导出 HEAD 的快照，在**那棵树**里配置与构建。

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  mkdir -p /tmp/xf-san-baseline/pin-4b90171b && \
  git archive HEAD | tar -x -C /tmp/xf-san-baseline/pin-4b90171b && \
  echo \"快照文件数 \$(find /tmp/xf-san-baseline/pin-4b90171b -type f | wc -l) / git ls-files \$(git ls-files | wc -l)\""
```

**实测**：快照树文件数 = **430**，`git ls-files` 条目数 = **430** ⇒ 一一对应，无漏无多。

**⚠ 取证期间 HEAD 发生了移动（已核验，不影响本文读数）**：取证开始时 HEAD = `4b90171b`，
取证结束时 HEAD 已变为 **`1beb13dc`**（并发组员提交了 `docs/BACKLOG/queue.json` 与
`txt/XF/22_接口分层与命名体系审计计划.md` 两个**纯文档**改动）。

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && \
  git diff --stat 4b90171b..1beb13dc -- src include tests tools cmake CMakeLists.txt CMakePresets.json; \
  echo '(空=代码/构建/测试零差异)'; \
  git diff --name-only 4b90171b..1beb13dc"
```

**实测**：代码/构建/测试路径的差异 **为空**；全部变更文件只有
`docs/BACKLOG/queue.json` 与 `txt/XF/22_…md` 两个文档。
⇒ **本文所有读数对当前 HEAD `1beb13dc` 同样成立**（消毒器读数只取决于代码，而代码未变）。
⚠ 但**引用本文数字时必须注明钉住的是 `4b90171b`**，否则"快照树文件数 430"等数字对不上。

### 1.2 构建隔离

- 快照树自带 `build/`，**与仓库的 `build/dev`（共享暂存区）完全无关**，全程未触碰 `build/dev`。
- 仓库内只落了两类东西：`build/_sanitizer_baseline/`（取证脚本，**被 `.gitignore` 覆盖**）
  与本文件 `docs/DEFECTS/evidence/sanitizer_baseline.md`。
- ⚠ 本次取证在 WSL 的 `/tmp/xf-san-baseline/` 下建树（ext4，编译 IO 远快于 `/mnt/e`）；
  改落仓库 `build/` 下只需 `PIN_ROOT=<repo>/build/san-baseline`（§2 脚本已参数化）。

### 1.3 旗串自检（防假绿）

`cmake/XFSanitize.cmake` 自带的 `xf_verify_toolchain()` **只在 `XF_SANITIZE` 非空时运行**
（`cmake/XFSanitize.cmake:96-98`）。本次用 `CMAKE_CXX_FLAGS` 路线（§3）时 `XF_SANITIZE=""`
⇒ **项目自带的防假绿自检被绕过**（这是 §6.3 C-3 记录的构型问题）。
⇒ 一键脚本里补了**等效自检**：要求 `compile_commands.json` 里**每一条**编译命令都含消毒器旗串。

**实测**（两个构型均是）：

| 构型 | `compile_commands.json` 条目数 | 含 `-fsanitize=...` 的条目数 |
|---|---|---|
| ASan+UBSan | **121** | **121** |
| TSan | **121** | **121** |

复现命令见 §2 脚本步骤 `[3]`，或直接：
```bash
python3 -c "import json;cc=json.load(open('/tmp/xf-san-baseline/pin-4b90171b/build/asanubsan/compile_commands.json'));print(len(cc),sum(1 for e in cc if '-fsanitize' in e['command']))"
# 实测输出: 121 121
```

---

## 2. 一键复跑脚本（负责人可直接采用）

**文件**：`build/sanitizer_baseline.sh`（落在仓库 `build/` 下，被 `.gitignore` 覆盖 ⇒ 不入库；
若要入库请改放 `tools/` 并由负责人决定命名）。

```bash
#!/usr/bin/env bash
#===============================================================================
# XF — 消毒器基线一键复跑脚本（ASan+UBSan / TSan）
#------------------------------------------------------------------------------
#  文件:   build/sanitizer_baseline.sh
#  职责:   在**钉住的 HEAD 快照树**里构建两种消毒器构型并跑**全量 ctest**，
#          同时做「旗串是否真落到编译命令」的自检（防假绿）
#  用法:   在 WSL 里执行
#            bash build/sanitizer_baseline.sh              # 两个构型都跑
#            bash build/sanitizer_baseline.sh asanubsan    # 只跑 ASan+UBSan
#            bash build/sanitizer_baseline.sh tsan         # 只跑 TSan
#          环境变量:
#            PIN_ROOT   快照树与日志的落地目录（默认 /tmp/xf-san-baseline）
#            REPO       仓库根（默认取本脚本的上级目录）
#
#  ⚠ **本脚本不修改任何源码或构建脚本**：全部旗串经 cmake -D 传入。
#  ⚠ **不动 build/dev**（共享暂存区）：所有构建都在快照树自己的 build/ 里。
#  ⚠ **钉住 commit**：`git archive HEAD | tar -x` 导出快照 ⇒ 读数不受
#     并发组员工作树改动影响；报告里必须注明实际钉住的 SHA。
#==============================================================================
set -uo pipefail

SELF="$(readlink -f "${BASH_SOURCE[0]}")"
REPO="${REPO:-$(dirname "$(dirname "$SELF")")}"
PIN_ROOT="${PIN_ROOT:-/tmp/xf-san-baseline}"
WHICH="${1:-all}"

if [ ! -d "$REPO/.git" ]; then
    echo "!! 不是 git 仓库：$REPO" >&2
    exit 2
fi
SHA="$(git -C "$REPO" rev-parse HEAD)"
SHORT="${SHA:0:8}"
PIN="$PIN_ROOT/pin-$SHORT"
LOGS="$PIN_ROOT/logs"
mkdir -p "$LOGS"

echo "==========================================================="
echo " XF 消毒器基线复跑"
echo "   仓库      : $REPO"
echo "   钉住 SHA  : $SHA"
echo "   快照树    : $PIN"
echo "   日志目录  : $LOGS"
echo "==========================================================="

# ── 1) 导出快照树（钉住 HEAD）──────────────────────────────────────────────
if [ ! -d "$PIN" ]; then
    mkdir -p "$PIN"
    git -C "$REPO" archive HEAD | tar -x -C "$PIN"
    echo "[1] 已导出 HEAD 快照 → $PIN"
else
    echo "[1] 快照树已存在，复用：$PIN"
fi
N_FILE="$(find "$PIN" -type f | wc -l)"
N_TRACK="$(git -C "$REPO" ls-files | wc -l)"
echo "    文件数 $N_FILE / git ls-files $N_TRACK"
if [ "$N_FILE" != "$N_TRACK" ]; then
    echo "    !! 快照树与 HEAD 文件数不符，停止" >&2
    exit 1
fi

# ── 2) 逐构型：configure → 旗串自检 → build → ctest ───────────────────────
run_one() {
    local MODE="$1"; shift
    local SAN="$1"; shift
    local BUILD="$PIN/build/$MODE"
    local LOG="$LOGS/$MODE"
    mkdir -p "$LOG"

    echo ""
    echo "-----------------------------------------------------------"
    echo " 构型：$MODE   旗串：$SAN"
    echo "-----------------------------------------------------------"

    echo "[2] configure ..."
    cmake -S "$PIN" -B "$BUILD" -G Ninja \
        -DCMAKE_BUILD_TYPE=Debug \
        -DXF_BUILD_TESTS=ON -DXF_BUILD_BENCH=ON -DXF_BUILD_SNAPSHOT=ON \
        -DXF_WITH_GTEST=OFF \
        -DXF_SANITIZE= \
        -DCMAKE_CXX_FLAGS="$SAN -fno-omit-frame-pointer -g" \
        -DCMAKE_EXE_LINKER_FLAGS="$SAN" \
        -DCMAKE_SHARED_LINKER_FLAGS="$SAN" \
        > "$LOG/01_configure.txt" 2>&1
    if [ $? -ne 0 ]; then
        echo "    !! configure 失败，见 $LOG/01_configure.txt" >&2
        tail -20 "$LOG/01_configure.txt" >&2
        return 1
    fi

    # ── 旗串自检（防假绿）：旗串必须真的落到**每一个**编译命令里 ──────────
    echo "[3] 旗串自检（compile_commands.json）..."
    python3 - "$BUILD/compile_commands.json" "$SAN" <<'PY' | tee "$LOG/02_flags_verify.txt"
import json, sys
cc = json.load(open(sys.argv[1]))
want = sys.argv[2]
n_total = len(cc)
n_hit = sum(1 for e in cc if want in e["command"])
print("编译单元总数          :", n_total)
print("含 %-22s 的条目数: %d" % (want, n_hit))
if n_total == 0:
    print("判定：不通过（无编译单元）"); sys.exit(1)
if n_hit != n_total:
    print("判定：不通过（有编译单元缺消毒器旗串 ⇒ 插桩不完整）"); sys.exit(1)
print("判定：通过（每个编译单元都带消毒器旗串）")
PY
    if [ $? -ne 0 ]; then
        echo "    !! 旗串自检不通过 ⇒ 消毒器可能未生效，**中止**（不产出读数）" >&2
        return 1
    fi

    echo "[4] build ..."
    /usr/bin/time -v cmake --build "$BUILD" > "$LOG/03_build.txt" 2>&1
    local BRC=$?
    echo "    build rc=$BRC  墙钟=$(grep -m1 'Elapsed (wall clock)' "$LOG/03_build.txt" | sed 's/.*: //')"
    if [ $BRC -ne 0 ]; then
        grep -nE 'error:|FAILED' "$LOG/03_build.txt" | head -20 >&2
        return 1
    fi

    echo "[5] ctest（全量）..."
    case "$MODE" in
      asanubsan)
        export ASAN_OPTIONS="detect_leaks=1:detect_stack_use_after_return=1:strict_string_checks=1:check_initialization_order=1:halt_on_error=1:abort_on_error=1:detect_odr_violation=2"
        export UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=1"
        ;;
      tsan)
        export TSAN_OPTIONS="halt_on_error=0:second_deadlock_stack=1:history_size=7:report_signal_unsafe=0"
        ;;
    esac
    ctest --test-dir "$BUILD" --output-on-failure -j 8 --timeout 1800 > "$LOG/05_ctest.txt" 2>&1
    local CRC=$?
    echo "    ctest rc=$CRC"
    grep -E 'tests passed|Total Test time' "$LOG/05_ctest.txt" | sed 's/^/    /'
    echo "    消毒器报告条数："
    echo "      AddressSanitizer : $(grep -c 'ERROR: AddressSanitizer' "$LOG/05_ctest.txt")"
    echo "      LeakSanitizer    : $(grep -c 'ERROR: LeakSanitizer' "$LOG/05_ctest.txt")"
    echo "      UBSan runtime err: $(grep -c 'runtime error:' "$LOG/05_ctest.txt")"
    echo "      ThreadSanitizer  : $(grep -c 'WARNING: ThreadSanitizer' "$LOG/05_ctest.txt")"
    echo "    失败用例："
    sed -n '/The following tests FAILED/,$p' "$LOG/05_ctest.txt" | sed 's/^/      /'
    echo "    完整日志：$LOG/05_ctest.txt"
    return $CRC
}

RC=0
case "$WHICH" in
  asanubsan) run_one asanubsan "-fsanitize=address,undefined" || RC=1 ;;
  tsan)      run_one tsan      "-fsanitize=thread"            || RC=1 ;;
  all)
    run_one asanubsan "-fsanitize=address,undefined" || RC=1
    run_one tsan      "-fsanitize=thread"            || RC=1
    ;;
  *) echo "用法: $0 [asanubsan|tsan|all]" >&2; exit 2 ;;
esac

echo ""
echo "==========================================================="
echo " 结束。钉住 SHA=$SHA ；日志在 $LOGS"
echo "==========================================================="
exit $RC
```

---

## 3. 可落地的构型文本（交稿，负责人落地）

### 3.1 主推：ASan + UBSan **联合**构型

**CMakePresets.json 片段**（加进 `configurePresets`；并建议加一条同名 `testPresets`）：

```json
{
  "name": "asan-ubsan",
  "inherits": "base",
  "displayName": "asan-ubsan（地址+未定义行为联合消毒；G7 内存安全门禁）",
  "description": "落 build/asan-ubsan/。**仅 Linux 可用**（Windows 原生工具链无 libasan/libubsan，见 XFOptions 的警告）。⚠ XF_SANITIZE 必须显式清空：项目的 XFSanitize 只接受单一取值（address|undefined|thread|fuzz），联合消毒走 CMAKE_*_FLAGS 通道；清空它可避免与项目通道重复施加同一组旗串，同时使 XF_BUILD_SANITIZE 反映真实构型。⚠ 副作用：XF_SANITIZE 为空时 xf_verify_toolchain() 会直接 return ⇒ 本构型**不享受项目自带的防假绿自检**，故必须配合 build/sanitizer_baseline.sh 步骤[3]的旗串自检。",
  "cacheVariables": {
    "CMAKE_BUILD_TYPE": "Debug",
    "XF_SANITIZE": "",
    "CMAKE_CXX_FLAGS": "-fsanitize=address,undefined -fno-omit-frame-pointer -g",
    "CMAKE_EXE_LINKER_FLAGS": "-fsanitize=address,undefined",
    "CMAKE_SHARED_LINKER_FLAGS": "-fsanitize=address,undefined"
  }
}
```

**对应 testPresets 片段**：

```json
{
  "name": "asan-ubsan",
  "configurePreset": "asan-ubsan",
  "output": { "outputOnFailure": true },
  "execution": { "noTestsAction": "error", "stopOnFailure": false },
  "environment": {
    "ASAN_OPTIONS": "detect_leaks=1:detect_stack_use_after_return=1:strict_string_checks=1:check_initialization_order=1:halt_on_error=1:abort_on_error=1:detect_odr_violation=2",
    "UBSAN_OPTIONS": "print_stacktrace=1:halt_on_error=1"
  }
}
```

**旗串说明（逐条依据）**：

| 旗串 | 依据 |
|---|---|
| `-fsanitize=address,undefined` | 任务指定；GCC 15 支持逗号联合，一次链接同时挂 libasan + libubsan |
| `-fno-omit-frame-pointer` | 任务指定；使 ASan/UBSan 的栈回溯能指名到**产品函数**（§5.2 的报告正是靠它） |
| `-g` | **附加**：`-O0` 下无符号时消毒器栈帧只有地址；`-g` 是"报告指名文件:行"的前提 |
| `CMAKE_BUILD_TYPE=Debug` | **附加**：项目自定义的 `Dev` 构型**没有任何旗串**（§6.3 C-1），`Debug` 至少保证 `-g` 与不断言 |
| `XF_SANITIZE=""` | **附加**：避免与 `cmake/XFSanitize.cmake` 的单值通道重复施加（重复施加本身无害，但会让 `XF_BUILD_SANITIZE` 构建标识失真） |

### 3.2 TSan 构型

**CMakePresets.json 片段**：

```json
{
  "name": "tsan",
  "inherits": "base",
  "displayName": "tsan（线程消毒；G9 确定性门禁的支撑门禁）",
  "description": "落 build/tsan/。⚠ 本构型走 CMAKE_*_FLAGS 通道而非 XF_SANITIZE 通道，因此 xf_verify_toolchain() 不会运行 ⇒ 必须配合 build/sanitizer_baseline.sh 步骤[3] 的旗串自检。⚠ 另见 docs/DEFECTS/evidence/sanitizer_baseline.md §6.3 C-4：当前测试集对并发代码路径覆盖为 0，本构型的『零发现』不构成并发正确性证据。",
  "cacheVariables": {
    "CMAKE_BUILD_TYPE": "Debug",
    "XF_SANITIZE": "",
    "CMAKE_CXX_FLAGS": "-fsanitize=thread -fno-omit-frame-pointer -g",
    "CMAKE_EXE_LINKER_FLAGS": "-fsanitize=thread",
    "CMAKE_SHARED_LINKER_FLAGS": "-fsanitize=thread"
  }
}
```

**对应 testPresets 片段**：

```json
{
  "name": "tsan",
  "configurePreset": "tsan",
  "output": { "outputOnFailure": true },
  "execution": { "noTestsAction": "error", "stopOnFailure": false },
  "environment": {
    "TSAN_OPTIONS": "halt_on_error=0:second_deadlock_stack=1:history_size=7:report_signal_unsafe=0"
  }
}
```

### 3.3 备选（**需负责人改一行源码**，不推荐现在做）

若希望联合消毒**走项目通道**（从而继承 `xf_verify_toolchain()` 的防假绿自检），
`cmake/XFSanitize.cmake:56` 的一行需改为允许逗号联合取值：

```cmake
# 现状（第 56 行）：
#   set(_flags "-fsanitize=${XF_SANITIZE}" "-fno-omit-frame-pointer" "-g")
# 改为：
#   set(_flags "-fsanitize=${XF_SANITIZE}" "-fno-omit-frame-pointer" "-g")
#   if(XF_SANITIZE MATCHES ",")   # 联合取值（如 address,undefined）
#       list(APPEND _flags "-fno-sanitize-recover=all")
#   endif()
```
⚠ 该改动**同时**要求 `cmake/XFSanitize.cmake:58-78` 的分支把 `XF_SANITIZE STREQUAL "address"` 之类
的精确匹配改为**前缀/集合匹配**，否则 `"address,undefined"` 会落进 `else()` 分支
直接 `FATAL_ERROR`（`cmake/XFSanitize.cmake:88-90`）。
⇒ **本次未落地此改动**（只取证，不改源码），列为待负责人裁定项。

---

## 4. 实测结果

### 4.0 参照系：无消毒器基线（**必要**，否则会把历史红灯误报成消毒器发现）

```bash
cmake -S <快照树> -B <快照树>/build/plain-debug -G Ninja \
      -DCMAKE_BUILD_TYPE=Debug -DXF_BUILD_TESTS=ON -DXF_BUILD_BENCH=ON \
      -DXF_BUILD_SNAPSHOT=ON -DXF_WITH_GTEST=OFF -DXF_SANITIZE=
cmake --build <快照树>/build/plain-debug
ctest --test-dir <快照树>/build/plain-debug --output-on-failure -j 8 --timeout 1800
```

**实测**：`100% tests passed, 0 tests failed out of 67`，
`Total Test time (real) = 66.93 sec`，`ctest rc=0`。

⇒ **本仓库在 HEAD 上是全绿的**。⇒ 下面 §4.1 / §4.2 的红灯**全部是消毒器引入的**，
不存在"这条用例本来就红"的情形。

### 4.1 ASan + UBSan

命令见 §2 脚本（`bash build/sanitizer_baseline.sh asanubsan`），日志
`/tmp/xf-san-baseline/logs/asanubsan/05_ctest.txt`。

| 项 | 实测值 |
|---|---|
| configure | rc=**0** |
| build | rc=**0**，墙钟 **7.09 s**（user 108.29 s / sys 16.79 s），ninja 目标 **180** |
| ctest 条目数 | **67**（`ctest -N` → `Total Tests: 67`） |
| ctest 结果 | **54 passed / 13 failed**（`81% tests passed, 13 tests failed out of 67`），`ctest rc=8` |
| 总耗时 | `Total Test time (real) = 16.39 sec` |
| 消毒器报告 | `ERROR: AddressSanitizer` **1** 处（实为 LSan，措辞见 §6.1）；`ERROR: LeakSanitizer` **1** 处；`runtime error:` **12** 处；`ThreadSanitizer` **0** 处 |

> ⚠ **`ERROR: AddressSanitizer` 计数为 1 的原因**：LSan 的汇总行是
> `SUMMARY: AddressSanitizer: 1048640 byte(s) leaked in 2 allocation(s).` ⇒
> 按 `ERROR: AddressSanitizer` 计数会把它算进去，但**报告体是 `ERROR: LeakSanitizer`**。
> ⇒ **本次 ASan 的"内存越界"类报告为 0 处**（只有泄漏 1 处）。

**失败用例（13 个）**：

```
  1 - unit_core                  (Failed)
  7 - unit_linalg_eigen          (Failed)
  9 - unit_linalg_eigen_block    (Failed)
 13 - unit_linalg_solve          (Failed)
 14 - unit_linalg_seam           (Subprocess aborted)     ← 泄漏（§6.1）
 18 - unit_solver_coupledfault   (Failed)
 19 - unit_solver_coupled        (Failed)
 26 - unit_linalg_dense_trans    (Failed)
 33 - unit_solver_convergence    (Failed)
 34 - unit_solver_faulttext      (Failed)
 38 - unit_solver_spectral       (Failed)
 39 - unit_solver_heat           (Failed)
 40 - unit_solver_fluid          (Failed)
```

> ⚠ **耗时不可直接横比**：ASan+UBSan 的 16.39 s **小于**基线的 66.93 s，**不是消毒器更快**，
> 而是 12 个用例在**第一次撞到 UBSan 枚举错误时就退出**（`UBSAN_OPTIONS=halt_on_error=1`）。
> 例证：`unit_linalg_eigen` 基线 **66.92 s** → ASan+UBSan **0.21 s**（早退）。
> ⇒ **消毒器构型的墙钟耗时不能当作性能数据**。

### 4.2 TSan

命令见 §2 脚本（`bash build/sanitizer_baseline.sh tsan`），日志
`/tmp/xf-san-baseline/logs/tsan/05_ctest.txt`。

| 项 | 实测值 |
|---|---|
| configure | rc=**0** |
| build | rc=**0**，墙钟 **4.20 s**（user 78.90 s / sys 13.57 s） |
| ctest 条目数 | **67** |
| ctest 结果 | **67 passed / 0 failed**（`100% tests passed, 0 tests failed out of 67`），`ctest rc=0` |
| 总耗时 | `Total Test time (real) = 265.41 sec`（基线 66.93 s ⇒ **约 3.97×**；最慢的单例 `unit_linalg_eigen` **265.40 s**） |
| 消毒器报告 | `WARNING: ThreadSanitizer` **0** 处 |

> ⚠ **这个"零发现"是弱结论**：见 §6.3 C-4 —— 测试集里**没有任何并发代码**被跑到。
> §5.3 的注入实验证明 TSan 在本构型里**确实在工作**（能抓到 XF 自己 `XfThread_Spawn` 里的竞争）。

### 4.3 运行时可用性（"装不上"这一支的正面答复）

**WSL 上三个运行时全部可用**（不存在"装不上"的情形）：

| 运行时 | 实测路径 | 结论 |
|---|---|---|
| libasan | `/usr/lib/x86_64-linux-gnu/libasan.so.8`（gcc 目录 `/usr/lib/gcc/x86_64-linux-gnu/15/libasan.so`） | 可用 |
| libubsan | `/usr/lib/x86_64-linux-gnu/libubsan.so.1`（`…/15/libubsan.so`） | 可用 |
| libtsan | `/usr/lib/x86_64-linux-gnu/libtsan.so.2`（`…/15/libtsan.so`） | 可用 |

复现：`wsl -d Ubuntu-26.04 -- bash -lc "ldconfig -p | grep -E 'libasan|libubsan|libtsan'"`

⚠ **本机不支持 Windows 原生工具链的消毒器**（MSVC 无等价物、MinGW-w64 不带 libasan/libtsan），
项目已在 `cmake/XFOptions.cmake:58-63` 给出 WARNING 指向 WSL/CI ⇒ **与项目既有口径一致**，非新增问题。

### 4.4 一键脚本的**独立复现核验**（清空重来一遍）

§2 的一键脚本在**全新的空目录**上从零跑了一遍（`PIN_ROOT=/tmp/xf-san-verify`），
用来证明"负责人直接采用这个脚本，能拿到同样的读数"：

```bash
wsl -d Ubuntu-26.04 -- bash -lc "rm -rf /tmp/xf-san-verify && \
  PIN_ROOT=/tmp/xf-san-verify bash /mnt/e/MiniMax/XF/build/sanitizer_baseline.sh all"
```

**实测（第二次独立运行）**：

| 项 | 第一次（§4.1/§4.2） | 第二次（脚本清空重来） | 判定 |
|---|---|---|---|
| 快照树文件数 / `git ls-files` | 430 / 430 | **430 / 430** | 一致 |
| ASan+UBSan 旗串自检 | 121/121 | **121/121**（`判定：通过`） | 一致 |
| ASan+UBSan build rc | 0 | **0** | 一致 |
| ASan+UBSan build 墙钟 | 7.09 s | **5.66 s** | 正常波动 |
| ASan+UBSan ctest | 13 failed / 67 | **13 failed / 67**（**同一批 13 个用例**） | 一致 |
| ASan+UBSan 报告条数 | LSan 1 + UBSan 12 | **LeakSanitizer 1 + UBSan runtime err 12 + ASan 0 + TSan 0** | 一致 |
| ASan+UBSan ctest 总耗时 | 16.39 s | **14.96 s** | 正常波动 |
| TSan 旗串自检 | 121/121 | **121/121**（`判定：通过`） | 一致 |
| TSan build rc / 墙钟 | 0 / 4.20 s | **0 / 3.80 s** | 一致 / 波动 |
| TSan ctest | 67 passed / 0 failed | **67 passed / 0 failed** | 一致 |
| TSan 报告条数 | 0 | **0** | 一致 |
| TSan ctest 总耗时 | 265.41 s | **260.57 s** | 正常波动 |

⇒ **失败用例集合与消毒器报告条数逐项复现**；墙钟耗时在 ±4% 内波动（并行度与机器负载所致）。

---

## 5. 牙齿自证（"零发现"必须先证明消毒器在工作）

### 5.1 方法

在**一次性副本树**里（`/tmp/xf-san-baseline/inject-<sha>-<mode>/`，由
`git archive HEAD | tar -x` 再导一次 ⇒ **原仓库与钉住树均零改动**），
往**产品代码**（`src/**`）注入故意缺陷，用**与正式取证完全相同的旗串**重建并跑测试。
注入脚本：`build/_sanitizer_baseline/_inject.py`；驱动脚本：`build/_sanitizer_baseline/_teeth.sh`。
**注入树已删除**（`rm -rf /tmp/xf-san-baseline/inject-*`）⇒ 无残留。

### 5.2 ASan + UBSan：注入 → 红灯（**13 → 17**）

**注入点 1（ASan，越界读）**：`src/Linalg/Sparse/Csr.cpp` 的 `XfVec_DotRaw`（副本树第 1052 行）：

```cpp
    double acc = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        acc += a[i] * b[i];
    }
    // XF_INJECT_ASAN_OOB（取证用注入；本副本树用完即弃，仓库零改动）
    // 故意越界读：a 的有效长度只有 n，这里读到 n+8
    acc += a[n + 8];
```

**抓到的报告原文（逐字，4 处不同调用点）**：

```
==46866==ERROR: AddressSanitizer: heap-buffer-overflow on address 0x6e73ecbe8ac8 at pc 0x643020ab0d61 bp 0x7ffdef226620 sp 0x7ffdef226610
READ of size 8 at 0x6e73ecbe8ac8 thread T0
    #0 0x643020ab0d60 in XfVec_DotRaw /tmp/xf-san-baseline/inject-4b90171b-asanubsan/src/Linalg/Sparse/Csr.cpp:1052
    #1 0x643020a7b958 in CaseVectorOps /tmp/xf-san-baseline/inject-4b90171b-asanubsan/tests/Unit/Linalg/TestSparse.cpp:542
    #2 0x643020a85e18 in main /tmp/xf-san-baseline/inject-4b90171b-asanubsan/tests/Unit/Linalg/TestSparse.cpp:873
    #3 0x70a3ed82a600 in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:59
    ...
0x6e73ecbe8ac8 is located 64 bytes after 2056-byte region [0x6e73ecbe8280,0x6e73ecbe8a88)
allocated by thread T0 here:
    #0 0x70a3ee92c73f in operator new(unsigned long) ../../../../src/libsanitizer/asan/asan_new_delete.cpp:109
```

另 3 处（同一注入点、不同上游调用者，**证明产品代码的每条调用路径都被插桩**）：

```
    #0 0x638fb66a5a77 in XfVec_DotRaw .../src/Linalg/Sparse/Csr.cpp:1052
    #1 0x638fb6724478 in Norm2 .../src/Linalg/Iter/Iter.cpp:95
    #2 0x638fb6726d6f in XfIter_Solve .../src/Linalg/Iter/Iter.cpp:444
    #3 0x638fb66853ad in CaseA_Reconcile .../tests/Unit/Linalg/TestIter.cpp:703
⇒ 0x6e1cb4be37a0 is located 64 bytes after 288-byte region [0x6e1cb4be3640,0x6e1cb4be3760)

    #0 0x605391502a63 in XfVec_DotRaw .../src/Linalg/Sparse/Csr.cpp:1052
    #1 0x6053914f2c00 in XfDense_Gemv .../src/Linalg/Dense/DenseTrans.cpp:142
    #2 0x6053914ba7f9 in CaseGemvTrans .../tests/Unit/Linalg/TestDenseTrans.cpp:540
⇒ 0x72b9d3de0060 is located 32 bytes after 48-byte region [0x72b9d3de0010,0x72b9d3de0040)

    #0 0x5d1cf47dc3ed in XfVec_DotRaw .../src/Linalg/Sparse/Csr.cpp:1052
    #1 0x5d1cf48151c9 in AmgFgmres .../src/Linalg/Precond/Precond.cpp:2633
    #2 0x5d1cf4820880 in AmgApply .../src/Linalg/Precond/Precond.cpp:3108
    #3 0x5d1cf482c257 in XfPrecond_Apply .../src/Linalg/Precond/Precond.cpp:3659
    #4 0x5d1cf479ad86 in ApplyPre .../tests/Unit/Linalg/TestPrecondAmg.cpp:394
```

**注入点 2（UBSan，有符号整数溢出）**：`src/Linalg/Dense/DenseBlas.cpp` 的 `XfDense_Scal`（副本树第 123 行）：

```cpp
    // XF_INJECT_UBSAN_OVERFLOW（取证用注入；本副本树用完即弃，仓库零改动）
    // 故意制造运行时有符号整数溢出（UB）：boom 来自运行时，编译器无法折叠
    {
        const int64_t boom = static_cast<int64_t>(n);
        const int64_t boom2 = boom * INT64_MAX + boom;   // <- 溢出点
        if (boom2 == 42) {
            x[0] = alpha;              // 永不成立；只为避免 unused 告警
        }
    }
```

**抓到的报告原文（逐字）**：

```
/tmp/xf-san-baseline/inject-4b90171b-asanubsan/src/Linalg/Dense/DenseBlas.cpp:123:36: runtime error: signed integer overflow: 8 * 9223372036854775807 cannot be represented in type 'long int'
    #0 0x5be3afd0fbab in XfDense_Scal /tmp/xf-san-baseline/inject-4b90171b-asanubsan/src/Linalg/Dense/DenseBlas.cpp:123
    #1 0x5be3afcf718d in CaseScalBasics /tmp/xf-san-baseline/inject-4b90171b-asanubsan/tests/Unit/Linalg/TestDenseBlas.cpp:245
    #2 0x5be3afd0b7b0 in main /tmp/xf-san-baseline/inject-4b90171b-asanubsan/tests/Unit/Linalg/TestDenseBlas.cpp:851
```

**红灯对照（这就是"单独去掉这条规则，会不会红？"的答案）**：

| 用例 | 干净树 | 注入树 | 差 |
|---|---|---|---|
| `unit_linalg_sparse` | Passed | **Subprocess aborted**（ASan） | 变红 |
| `unit_linalg_iter` | Passed | **Subprocess aborted**（ASan） | 变红 |
| `unit_linalg_precond_amg` | Passed | **Subprocess aborted**（ASan） | 变红 |
| `unit_linalg_dense_blas` | Passed | **Failed**（UBSan） | 变红 |
| 失败总数 | **13** | **17** | **+4** |

⇒ 注入的 4 个受害用例**逐一对应**，净增 **4** 个红灯。**ASan 与 UBSan 在本构型里都有牙齿。**

### 5.3 TSan：注入 → data race 报告

**注入点**：`src/Core/Service/Thread.cpp` 的 `XfThread_Spawn` 工作线程（副本树第 50 行 + 第 138–141 行）：

```cpp
// XF_INJECT_TSAN_RACE（取证用注入；本副本树用完即弃，仓库零改动）
// 非原子的共享计数器：被两个工作线程并发读改写 => 数据竞争
volatile int g_injectRaceCounter = 0;
...
        t->th = std::thread([fn, ctx]() {
            // XF_INJECT_TSAN_RACE（取证用注入）：对非原子共享计数器做读改写
            for (int32_t i = 0; i < 20000; ++i) {
                g_injectRaceCounter = g_injectRaceCounter + 1;
            }
            (void)fn(ctx);
        });
```

**探针**：调用**产品的** `XfThread_Spawn` 起两个线程（`tsan_probe.cpp`，链接同一次构建的
`libxf_core.a`）：

```bash
g++ -std=c++20 -g -O1 -fsanitize=thread -fno-omit-frame-pointer \
    -I<注入树>/include <注入树>/tsan_probe.cpp \
    <注入树>/build/tsan/src/libxf_core.a -o <注入树>/tsan_probe
TSAN_OPTIONS="halt_on_error=0:history_size=7" <注入树>/tsan_probe
```

**抓到的报告原文（逐字）**：

```
WARNING: ThreadSanitizer: data race (pid=51127)
  Read of size 4 at 0x555555560034 by thread T2:
    #0 operator() /tmp/xf-san-baseline/inject-4b90171b-tsan/src/Core/Service/Thread.cpp:140 (tsan_probe+0x29dc) (BuildId: ae48d258e49c24d665e46b8a5905fd93b71ce01c)
    #1 __invoke_impl<void, XfThread_Spawn(XfThreadFn, void*, XfThread**)::<lambda()> > /usr/include/c++/15/bits/invoke.h:63
    ...
  Previous write of size 4 at 0x555555560034 by thread T1:
    #0 operator() /tmp/xf-san-baseline/inject-4b90171b-tsan/src/Core/Service/Thread.cpp:140 (tsan_probe+0x29f4)
    ...
  Location is global '(anonymous namespace)::g_injectRaceCounter' of size 4 at 0x555555560034 (tsan_probe+0xc034)

  Thread T2 (tid=51130, running) created by main thread at:
    #2 XfThread_Spawn /tmp/xf-san-baseline/inject-4b90171b-tsan/src/Core/Service/Thread.cpp:143
    #3 main /tmp/xf-san-baseline/inject-4b90171b-tsan/tsan_probe.cpp:17
  ...
SUMMARY: ThreadSanitizer: data race /tmp/xf-san-baseline/inject-4b90171b-tsan/src/Core/Service/Thread.cpp:140 in operator()
==================
probe done
ThreadSanitizer: reported 1 warnings
```

⇒ **TSan 在本构型里确实在工作**：栈帧落在 XF 自己的 `src/Core/Service/Thread.cpp`，
且竞争对象被正确归因到全局变量名。

### 5.4 零发现的前提条件（结论）

| 构型 | "零发现"是否成立 | 依据 |
|---|---|---|
| ASan+UBSan | ❌ **不成立**（有 13 个红灯） | §4.1 |
| TSan | ✅ 成立，但**覆盖为空** | §4.2 零报告 + §5.3 证明消毒器在跑 + §6.3 C-4 证明没有并发代码可查 |

---

## 6. 发现清单（**三类严格分开**）

### 6.1 A 类：被测代码的缺陷（真实缺陷）

#### A-1 `tests/Unit/Linalg/TestLinalgSeam.cpp:826` —— 用例泄漏 XfArena（**1 处**）

| 项 | 值 |
|---|---|
| 触发用例 | **`unit_linalg_seam`**（ctest 项 #14） |
| 消毒器 | **LeakSanitizer**（`ERROR: LeakSanitizer: detected memory leaks`），ctest 记为 `Subprocess aborted` |
| 泄漏量 | **1 048 640 字节 / 2 次分配**（直接 64 B + 间接 1 048 576 B = 1 MiB） |
| 缺陷形态 | `CasePositivePivot()` 第 826 行 `XfArena_Create(1u << 20, &arena)`，**函数结束前没有 `XfArena_Destroy(arena)`** |
| 归属 | **测试代码**的缺陷。产品侧 `XfArena_Create`/`XfArena_Destroy`/`ArenaGrow` 行为正常 |

**消毒器报告原文（逐字）**：

```
==23804==ERROR: LeakSanitizer: detected memory leaks

Direct leak of 64 byte(s) in 1 object(s) allocated from:
    #0 0x78df8572ae8f in posix_memalign ../../../../src/libsanitizer/asan/asan_malloc_linux.cpp:139
    #1 0x60135b0d3d12 in DefaultAlloc .../src/Core/Service/Mem.cpp:94
    #2 0x60135b0d3e6f in HostAlloc .../src/Core/Service/Mem.cpp:121
    #3 0x60135b0d4769 in XfMem_Alloc .../src/Core/Service/Mem.cpp:219
    #4 0x60135b0d4fcf in XfArena_Create .../src/Core/Service/Mem.cpp:276
    #5 0x60135b050916 in CasePositivePivot .../tests/Unit/Linalg/TestLinalgSeam.cpp:826
    #6 0x60135b05982b in main .../tests/Unit/Linalg/TestLinalgSeam.cpp:1088

Indirect leak of 1048576 byte(s) in 1 object(s) allocated from:
    #0 0x78df8572ae8f in posix_memalign ../../../../src/libsanitizer/asan/asan_malloc_linux.cpp:139
    #1 0x60135b0d3d12 in DefaultAlloc .../src/Core/Service/Mem.cpp:94
    #2 0x60135b0d3e6f in HostAlloc .../src/Core/Service/Mem.cpp:121
    #3 0x60135b0d565b in ArenaGrow .../src/Core/Service/Mem.cpp:305
    #4 0x60135b0d5ee7 in XfArena_Alloc .../src/Core/Service/Mem.cpp:362
    #5 0x60135b0d603f in XfArena_Calloc .../src/Core/Service/Mem.cpp:375
    #6 0x60135b08de8b in XfMat_CreatePattern .../src/Linalg/Sparse/Csr.cpp:1387
    #7 0x60135b046d05 in BuildMat .../tests/Unit/Linalg/TestLinalgSeam.cpp:418
    #8 0x60135b050aa8 in CasePositivePivot .../tests/Unit/Linalg/TestLinalgSeam.cpp:832
    #9 0x60135b05982b in main .../tests/Unit/Linalg/TestLinalgSeam.cpp:1088

SUMMARY: AddressSanitizer: 1048640 byte(s) leaked in 2 allocation(s).
```

**交叉核对（为什么判为"单点遗漏"而非"设计意图"）**：同文件另外 4 个建 Arena 的用例
**都有配对的 Destroy** ⇒ 只有 `CasePositivePivot` 漏了：

| 用例 | 建 Arena | 销毁 Arena | LSan 实测 |
|---|---|---|---|
| `CaseOperatorAgainstDenseOracle` | :583 | :687 ✅ | 无泄漏 |
| `CaseSpectrumAndGeneralizedEigen` | :699 | :819 ✅ | 无泄漏 |
| **`CasePositivePivot`** | **:826** | **无** ❌ | **泄漏 1 048 640 B** |
| `CaseFailurePaths` | :883 | :1029 ✅ | 无泄漏 |
| `CaseDeterminismAndSnapshot` | :1036 | :1076 ✅ | 无泄漏 |

**静态计数只是线索、LSan 是权威**：静态扫全 `tests/` 得
`TestLinalgSeam.cpp` Create 6 / Destroy 5（差 1）、`TestPrecondAmg.cpp` 差 3、
`TestArena.cpp` 差 1；**但 LSan 只报 `unit_linalg_seam` 一处**
⇒ `TestPrecondAmg.cpp` 与 `TestArena.cpp` 的差额是"跨函数配平"，**并非泄漏**。
（复现：`python3 build/_sanitizer_baseline/_arena_balance.py <快照树>`）

**修复建议（待负责人裁定，本次未改）**：在 `CasePositivePivot()` 末尾（`XfMat_Destroy(mat);` 之后）
补一行 `XfArena_Destroy(arena);`。

> ⚠ **严重度定级**：这是**测试**代码的缺陷，不是产品缺陷 ⇒ 产品不受影响，
> 但它会让 **ASan 构型永远红**，从而使该门禁不可用 ⇒ 建议优先修。

### 6.2 B 类：消毒器与本项目**有意为之**的代码不兼容（假阳性，不是缺陷）

#### B-1 `tests/Framework/Assert.h:63` —— `BadEnum<E>()` 的越界枚举读（**12 处，1 个根因**）

**这是本项目测试框架有意为之的技术**，文件头 `tests/Framework/Assert.h:49-55` 已写明动机：

> ⚠ **为什么不能直接 `static_cast<E>(99)`**：取值超出枚举取值范围时，C++ 规定该转换的结果
> **未指定**，GCC 的 `-Wconversion` 会直接报错。在 `-Werror` 下这让"测试越界防护"这件事本身
> 无法被编译——也就是说，**编译纪律会悄悄地把负路径测试挡在门外**。`memcpy` 对任意可平凡复制
> 类型都是良定义的，且零告警。

**为什么 UBSan 会报**：`memcpy` 本身良定义，但第 63 行 `return e;` 对**取值超出枚举范围**的
对象做**读** ⇒ C++ 标准下属 UB ⇒ UBSan 的 `-fsanitize=enum`（`-fsanitize=undefined` 的子项）
报警。**UBSan 在技术上没有错**，但它与"负路径测试故意造越界枚举"这一**有意为之**的技术冲突。

**12 处报告（逐字节选 + 触发点）**：

| # | 报告原文（`tests/Framework/Assert.h:63:12: runtime error: ...`） | 触发调用点 |
|---|---|---|
| 1 | `load of value 99, which is not a valid value for type 'XfDiagLevel'` | `tests/Unit/TestCore.cpp:289` |
| 2 | `load of value 99, which is not a valid value for type 'XfEigenKind'` | `tests/Unit/Linalg/TestEigen.cpp:526` |
| 3 | `load of value 99, which is not a valid value for type 'XfEigenKind'` | `tests/Unit/Linalg/TestEigenBlock.cpp:569` |
| 4 | `load of value 97, which is not a valid value for type 'XfSolverKind'` | `tests/Unit/Linalg/TestSolve.cpp:950` |
| 5 | `load of value 99, which is not a valid value for type 'XfCouplingKind'` | `tests/Unit/Solver/TestCoupledFault.cpp:820` |
| 6 | `load of value 99, which is not a valid value for type 'XfCouplingKind'` | `tests/Unit/Solver/TestCoupled.cpp:363` |
| 7 | `load of value 2, which is not a valid value for type 'XfDenseTrans'` | `tests/Unit/Linalg/TestDenseTrans.cpp:1424` |
| 8 | `load of value 99, which is not a valid value for type 'XfConvergeFaultCode'` | `tests/Unit/Solver/TestConvergence.cpp:667` |
| 9 | `load of value 99, which is not a valid value for type 'XfConvergeFaultCode'` | `tests/Unit/Solver/TestFaultText.cpp:285` |
| 10 | `load of value 99, which is not a valid value for type 'XfHeatScheme'` | `tests/Unit/Solver/TestHeat.cpp:618` |
| 11 | `load of value 99, which is not a valid value for type 'XfSpectralKind'` | `tests/Unit/Solver/TestSpectral.cpp:572` |
| 12 | `load of value 99, which is not a valid value for type 'XfTurbulenceKind'` | `tests/Unit/Solver/TestFluid.cpp:263` |

**上表 12 行的复现命令**（逐条打印「类型+取值」与「触发调用点」）：

```bash
wsl -d Ubuntu-26.04 -- bash -lc "\
  L=/tmp/xf-san-baseline/logs/asanubsan/05_ctest.txt; \
  grep -nE 'runtime error: load of value' \$L | sed 's|/tmp/xf-san-baseline/pin-4b90171b/||'; \
  echo '--- 各报告的 #1 帧（调用点）---'; \
  grep -A1 -E 'runtime error: load of value' \$L | grep '#1 ' | sed 's|/tmp/xf-san-baseline/pin-4b90171b/||' | sort -u"
# 实测：12 条报告行 + 12 个调用点，与上表逐行一致
```

**完整报告原文（第 1 处，逐字）**：
```
/tmp/xf-san-baseline/pin-4b90171b/tests/Framework/Assert.h:63:12: runtime error: load of value 99, which is not a valid value for type 'XfDiagLevel'
    #0 0x58cfe6686c7c in XfDiagLevel XfTest::BadEnum<XfDiagLevel>(int) /tmp/xf-san-baseline/pin-4b90171b/tests/Framework/Assert.h:63
    #1 0x58cfe6684b50 in CaseDiag /tmp/xf-san-baseline/pin-4b90171b/tests/Unit/TestCore.cpp:289
    #2 0x58cfe66867b0 in main /tmp/xf-san-baseline/pin-4b90171b/tests/Unit/TestCore.cpp:347
    #3 0x7809b382a600 in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:59
    #4 0x7809b382a717 in __libc_start_main_impl ../sysdeps/n86_64-linux-gnu/libc-start.c:360
    #5 0x58cfe66804e4 in _start (.../build/asanubsan/tests/xf_tests_core+0x194e4) (BuildId: 761f88f3b2dc1a2601841ed292078b5ad2637fb6)
```

**处置建议（待负责人裁定，二选一）**：
- **B-1a**（推荐，精确）：给 `BadEnum` 加 `__attribute__((no_sanitize("enum")))`，
  **只豁免这一处**，其余 `-fsanitize=undefined` 检查全部保留。
- **B-1b**（粗放）：在测试目标上关掉 `-fsanitize=enum` ⇒ 代价是**放弃"枚举越界"这一类 UB 的检查**，
  与项目"编译纪律不得挡掉负路径测试"的立场存在取舍，需负责人裁决。

> ⚠ **注意取舍**：`BadEnum` 只在 `tests/` 里使用（`grep` 实测：12 处调用点全部在 `tests/Unit/**`），
> ⇒ **豁免它不影响产品代码的插桩完整性**。

### 6.3 C 类：构型本身的问题（不是被测代码的错，是构建/预设的错）

#### C-1 `dev` 预设的描述与实现不符（`-O1` 并不存在）

| 项 | 实测 |
|---|---|
| 位置 | `CMakePresets.json:22`（`"displayName": "dev（默认日常构型；-O1 + 断言全开）"`） |
| 实测 | `build/dev/compile_commands.json` 共 **121** 条，其中含 `-O*` 的 **0** 条、含 `-g` 的 **0** 条；**无 `-DNDEBUG`** ⇒ 断言确实全开 |
| 根因 | `CMAKE_CXX_FLAGS_DEV` 为空，且项目未为自定义构型 `Dev` 定义任何优化旗串（`cmake/XFFlags.cmake` 只对 `Release` 与 `Debug` 特判） |
| 复现 | `python3 build/_sanitizer_baseline/_check_dev_flags.py build/dev/compile_commands.json` |

⚠ **与消毒器取证的关联**：`Dev` 构型**既无 `-O` 也无 `-g`** ⇒ 若用它跑消毒器，
消毒器栈回溯会退化到只有地址 ⇒ **报告指名不到文件:行**。这正是本次选 `Debug` 的原因（§3.1）。

#### C-2 `XF_LTO` 是**死选项** ⇒ `release` 预设宣称的 "LTO" 从未生效

| 项 | 实测 |
|---|---|
| 声明 | `cmake/XFOptions.cmake:26`：`option(XF_LTO "链接时优化（仅 Release 有意义）" ON)` |
| 设置 | `CMakePresets.json:47`：`"XF_LTO": "ON"`（release 预设） |
| **消费者** | **无**。全仓（排除 `build/`）grep `INTERPROCEDURAL` 只命中 `cmake/XFFlags.cmake:67` 的一行**注释**；**没有任何地方设置 `CMAKE_INTERPROCEDURAL_OPTIMIZATION`** |
| 佐证 | `build/release/compile_commands.json` 共 **61** 条，含 `-O3` 的 **61** 条、含 `-flto` 的 **0** 条 |
| 佐证的可信度 | ⚠ `build/release/` 目录时间戳为 **2026-10-12**（陈旧），故**主证据是静态的**（无人设置 IPO 属性），`-flto` 计数仅为旁证 |
| 复现 | `grep -rn --exclude-dir=build --exclude-dir=.git 'INTERPROCEDURAL\|XF_LTO' .` |

⇒ `release` 预设描述里的 "**-O3 + LTO**" 中，**-O3 属实、LTO 不属实**。
⚠ 本项**超出消毒器取证的直接范围**，但属"构型本身的问题"，按任务要求如实登记。

#### C-3 项目**没有** "ASan+UBSan 联合" 通道；联合构型会**绕过项目自带的防假绿自检**

| 项 | 事实 |
|---|---|
| 事实 1 | `cmake/XFSanitize.cmake:87-90`：`XF_SANITIZE` 只接受 `address\|undefined\|thread\|fuzz` 四个**单值**；给 `"address,undefined"` 会落进 `else()` ⇒ 直接 `FATAL_ERROR` |
| 事实 2 | `cmake/XFSanitize.cmake:95-98`：`xf_verify_toolchain()` 在 `XF_SANITIZE` 为空时**直接 return** ⇒ 走 `CMAKE_CXX_FLAGS` 路线（§3.1）时**项目自带的防假绿自检被静默绕过** |
| 事实 3 | `cmake/XFSanitize.cmake:111` 的自检判据是 `(^| )-fsanitize=${XF_SANITIZE}( |$)` —— 即使把 `XF_SANITIZE` 设成联合值，这一条正则也会**匹配失败** ⇒ 必须同步改自检判据 |
| 缓解 | 本次的一键脚本（§2 步骤 `[3]`）用**更强的等价自检**兜底：要求 `compile_commands.json` **每一条**编译命令都含目标旗串（实测 121/121） |

⚠ 这正是 XK 历史上那类"**旗串在 ≠ 旗串对 / 配置了 ≠ 生效**"的假绿形态（`cmake/XFSanitize.cmake:9-27`
自己写明了这段教训）。**建议负责人落地 §3.3 的方案**，让联合消毒走项目通道并继承自检。

#### C-4 **TSan 的"零发现"覆盖为空**：测试集里没有任何并发代码

| 并发 API | `tests/` 中命中 | 产品侧位置 |
|---|---|---|
| `XfThread_Spawn` | **0** | `src/Core/Service/Thread.cpp:120` |
| `XfThread_Join` | **0** | `src/Core/Service/Thread.cpp:147` |
| `XfPool_Create` | **0** | `src/Core/Service/Thread.cpp` |
| `XfPool_ForEach` | **0** | `src/Core/Service/Thread.cpp` |
| `XfPool_Destroy` | **0** | `src/Core/Service/Thread.cpp` |
| `XfParallel_Defaults` | **0** | `src/Core/Service/Thread.cpp` |
| `std::thread` / `std::async` / `#pragma omp` | **0** / **0** / **0** | 仅 `src/Core/Service/Thread.cpp:110,134` |

**复现**：`python3 build/_sanitizer_baseline/_check_config_issues.py <快照树>`

⇒ **判读**：TSan 构型的 `67/67 全绿` **不构成"并发正确"的证据**，只构成
"**测试集里没有并发代码可查**"的证据。
⚠ 而 `CMakePresets.json:71` 的 tsan 预设描述称"TSan 是并发正确性的**必过门禁**"——
在当前测试集下，该"必过门禁"**无实质内容** ⇒ 建议登记为待办（补并发路径的测试用例），
否则它会给读者"并发已验证"的错觉。

---

## 7. 仍存疑 / 未能独立验证

| # | 事项 | 原因 |
|---|---|---|
| 1 | `tools/deadopts.py`（G10 死选项门禁）是否已把 `XF_LTO` 登记在案 | 本次只做消毒器取证，未核验该脚本的登记表内容 ⇒ **未能独立验证** |
| 2 | `build/release/` 的 `-flto` 计数 | 该目录时间戳 **2026-10-12**（陈旧、且属共享暂存区不可重配）⇒ 佐证性弱；**主证据为静态的**（无人设置 `CMAKE_INTERPROCEDURAL_OPTIMIZATION`），若要坐实需重建 release 构型 |
| 3 | clang（≥17）的 ASan/UBSan/TSan 行为对比 | 本机默认编译器是 gcc 15.2.0；`clang++` 存在但本次**未跑对照**。项目 `fuzz` 预设需要 clang ⇒ 联合消毒在 clang 下的表现**未实测** |
| 4 | `TSAN_OPTIONS=report_signal_unsafe=0` 的影响面 | 该选项会**关闭**"由信号处理不当引起的竞争"报告；本次**未做**开/关对照 ⇒ 可能的漏报面**未量化** |
| 5 | `ASAN_OPTIONS=detect_odr_violation=2` 的实际收益 | 本次 0 次触发；跨 TU 静态库场景下 ODR 检查的覆盖有限 ⇒ 收益**未实测** |
| 6 | 泄漏画像的"生产代表性" | LSan 只在**测试进程退出时**做可达性分析；项目在 `24 篇` 里指出泄漏在**长时求解**里致命 ⇒ 长跑泄漏画像**未实测** |
| 7 | `xf_gate_sandbox` 门禁沙箱在消毒器下的行为 | 本次只观测到 `gate_*` 25 个用例**全绿**，未逐条核验其内部语义是否被消毒器改变 |
| 8 | Windows 原生工具链（MSVC / MinGW-w64）的消毒器可用性 | 本机无 MSVC；MinGW 是否带 libasan/libtsan 本次**未核验**。项目 `cmake/XFOptions.cmake:58-63` 已对 Windows 给出"改用 WSL/CI"的 WARNING ⇒ 与既有口径一致 |
| 9 | 13 个 ASan+UBSan 红灯里，除 B-1 外的 12 个是否**只有**枚举问题 | 实测 12 处 `runtime error:` **全部**指向 `tests/Framework/Assert.h:63`，无一例外 ⇒ 该判断成立；但"是否有第二个根因被枚举错误掩盖"需在豁免 B-1 后**复跑一次**才能确定 ⇒ **待负责人裁定 B-1 处置后复跑** |

---

## 8. 附录 A：全量 67 条 ctest 条目（两个消毒器构型一致）

**复现命令**：`ctest --test-dir <快照树>/build/asanubsan -N`（实测 `Total Tests: 67`）。

```
Test  #1: unit_core                    Test  #35: unit_solver_layerctx
Test  #2: unit_field_view              Test  #36: unit_solver_analysis
Test  #3: unit_linalg_sparse           Test  #37: unit_solver_transient
Test  #4: unit_linalg_precond          Test  #38: unit_solver_spectral
Test  #5: unit_linalg_precond_amg      Test  #39: unit_solver_heat
Test  #6: unit_linalg_iter             Test  #40: unit_solver_fluid
Test  #7: unit_linalg_eigen            Test  #41: unit_math
Test  #8: unit_linalg_eigen_shift      Test  #42: unit_math_pred
Test  #9: unit_linalg_eigen_block      Test  #43: gate_counterexamples
Test  #10: unit_linalg_ordopts         Test  #44: gate_dispatch
Test  #11: unit_linalg_oper            Test  #45: gate_lint
Test  #12: unit_linalg_ordering        Test  #46: gate_depscan
Test  #13: unit_linalg_solve           Test  #47: gate_abi
Test  #14: unit_linalg_seam            Test  #48: gate_plancheck
Test  #15: unit_linalg_eigengeneral    Test  #49: gate_stubcheck
Test  #16: unit_linalg_precond_raw     Test  #50: gate_deadopts
Test  #17: unit_solver_fatiguecurve    Test  #51: gate_ghostapi
Test  #18: unit_solver_coupledfault    Test  #52: gate_prose_matrix
Test  #19: unit_solver_coupled         Test  #53: gate_enccheck
Test  #20: unit_post_resultmodel       Test  #54: gate_determinism
Test  #21: unit_solver_fatigue         Test  #55: gate_abi_ptr
Test  #22: unit_linalg_dense_blas      Test  #56: gate_abi_ptr_selftest
Test  #23: unit_linalg_dense_factor    Test  #57: gate_matrix_geom
Test  #24: unit_linalg_dense_qr        Test  #58: gate_matrix_geom_selftest
Test  #25: unit_linalg_dense_whitebox  Test  #59: gate_typedef_prose
Test  #26: unit_linalg_dense_trans     Test  #60: gate_typedef_prose_selftest
Test  #27: unit_linalg_estfill         Test  #61: gate_family_name
Test  #28: numeric_analytic            Test  #62: gate_family_name_selftest
Test  #29: numeric_convergence         Test  #63: gate_handle_outdepth
Test  #30: numeric_solveragreement     Test  #64: gate_handle_outdepth_selftest
Test  #31: unit_arena                   Test  #65: gate_dispatch_selftest
Test  #32: unit_solver_fault           Test  #66: gate_ruling_ref
Test  #33: unit_solver_convergence     Test  #67: gate_ruling_ref_selftest
Test  #34: unit_solver_faulttext
```

## 9. 附录 B：取证脚本清单（均在 `build/_sanitizer_baseline/`，被 `.gitignore` 覆盖）

| 文件 | 用途 |
|---|---|
| `_setup_pin.sh` | 导出 HEAD 快照树 |
| `_probe_runtime.sh` | 消毒器运行时可用性探针（+ 独立正/负对照） |
| `_build_san.sh` | 单构型 configure + 旗串自检 + build + ctest |
| `_build_baseline.sh` | 无消毒器基线 |
| `_inject.py` | **注入器**（越界 / UB / 数据竞争），只改副本树 |
| `_teeth.sh` | 牙齿自证驱动（注入 → 重建 → 期望变红） |
| `_analyze_ctest.sh` | ctest 日志的消毒器关键字统计 |
| `_extract_reports.sh` | 逐字摘取消毒器报告原文 |
| `_arena_balance.py` | Arena 建/销静态配平（线索） |
| `_check_dev_flags.py` | `dev` 构型实际旗串核验（C-1） |
| `_check_config_issues.py` | `XF_LTO` 死选项 + 并发覆盖核验（C-2 / C-4） |
| `_summary.sh` / `_timing.sh` | 耗时与条目数汇总 |
| `_verify_quotes.py` | **逐字引用核验**：把本文标"逐字"的 26 条引用 + 12 条枚举 + 12 个调用点逐条回查原始日志 |
| `_verify_report.py` | **本文完整性自检**：章节齐备、三类分类齐备、牙齿自证三要素在位、关键数字在位、代码围栏成对 |
| `_final_repo_check.sh` | **仓库零改动核验**（逐路径改动条数 + gitignore 覆盖检查） |

> 三个核验脚本的实测结论：
> `_verify_quotes.py` ⇒ `核验项：26 条引用 + 12 条枚举 + 12 个调用点` / `判定：全部通过`；
> `_verify_report.py` ⇒ `判定：通过（结构完整、三类齐备、牙齿自证三要素在位、关键数字齐备）`；
> `_final_repo_check.sh` ⇒ 受保护路径改动条数**全为 0**（详见 §10）。

## 10. 附录 C：仓库零改动核验

```bash
wsl -d Ubuntu-26.04 -- bash -lc "cd /mnt/e/MiniMax/XF && git rev-parse HEAD && git status --porcelain"
```

**实测输出（取证末态）**：

```
1beb13dc0912679f7c23c4cc903a888ab0477bb8
?? docs/DEFECTS/evidence/sanitizer_baseline.md
```

**逐路径核验**（`build/_sanitizer_baseline/_final_repo_check.sh`）：

| 路径 | 改动条数 |
|---|---|
| `CMakePresets.json` | **0** |
| `CMakeLists.txt` | **0** |
| `src` | **0** |
| `include` | **0** |
| `tests` | **0** |
| `tools` | **0** |
| `cmake` | **0** |
| `docs/DEFECTS/evidence/sanitizer_baseline.md` | **1**（新增，本次唯一入库物） |

⚠ **取证期间 HEAD 从 `4b90171b` 前移到 `1beb13dc`**：那是**并发组员**的提交
（`docs/BACKLOG/queue.json` + `txt/XF/22_…md`，**纯文档**），
已核验代码/构建/测试路径零差异（§1.1）⇒ **与本次取证无关，也不影响本文读数**。

⇒ **本次取证对仓库的唯一写入是本文件**；
其余取证脚本与临时物全部落在 `build/_sanitizer_baseline/` 与 `build/sanitizer_baseline.sh`
（**被 `.gitignore` 覆盖**，`git check-ignore -v` 实测命中 `.gitignore:4:build/`）。
⇒ **源码与构建脚本零改动**，符合"只取证"的任务边界。

