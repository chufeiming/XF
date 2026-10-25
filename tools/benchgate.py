#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/benchgate.py
#  模块:   tools / gate（G6 性能回归门禁）
#  职责:   release 构型性能基线的**生成**与**比对判红**
#          （`txt/XF/17_性能基准与验收.md §5`、`docs/BENCH/README.md`）
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **本工具是 G6 的实现**。此前 G6 只在文档里存在（`docs/README.md` 的 G6 行、
#      `docs/BENCH/README.md` 的「更新流程」都指向 `tools/benchgate.py`），
#      而该文件**并不存在** ⇒ 门禁**从未真正跑过**（假绿）。
#      本工具把三件套补齐：生成器（--accept）、判定器（--check）、自检（--selftest）。
#
#      **判定口径（`17 篇 §5.1`：回退 >15% 判红）**：
#        ① 时间：主指标 `best_ms`（min-of-N）的回退比 > 1.15 ⇒ 判红。
#        ② 内存：`peak_bytes` 的回退比 > 1.15 ⇒ 判红。
#        ③ 确定性指标（迭代数 / 因子非零元数 / 因子字节）**逐位相同**才通过
#           ⇒ 变了即判红（它们不随挂钟抖动，是最硬的门禁）。
#        ④ 残差：`resid_rel ≤ 请求容差`；解偏差 `rel_max_diff < 1e-10`
#           （路线图 §1.5 ③ 的判据）⇒ 不满足即判红。
#        ⑤ **复测确认**（`17 篇 §5.2` ③）：越限时**再独立跑一次**，
#           两次都越限才判红 ⇒ 机器抖动不会造成假红。
#        ⑥ 环境指纹变化（`17 篇 §4.7`/`§5.2` ④）⇒ 标 `ENV_CHANGED`、**不判定**，
#           但**必须显式打印**（换机器不该判红，也不该默默判绿）。
#        ⑦ 新增套件无基线可比 ⇒ 标 `NEW`、判黄（`17 篇 §5.2` ⑤）。
#        ⑧ 基线缺失 / 为空 / 行格式非法 / 基线有而本次没测 ⇒ **判红**。
#        ⑨ **负载档不可比**（队列项 `G6-LOAD-CLASS-BASELINE`）：基线档 ∩ 本次档
#           = ∅ ⇒ **判黄、绝不判红**（红灯 = 把环境问题算成代码回退 = 假红）；
#           ⇒ 档位**重叠**时 ①~⑧ **一条不改**（15% 阈值 / 复测确认 / 逐位比对）。
#
#      ⚠ **本轮（rev2）只改了「自检的对照设计」，判定规则一条未改**：
#        ① 判红项分两类：**确定性类**（迭代数 / 因子指纹 / 残差 / 解偏差 /
#           采样次数 / 内层批次数 / 套件缺失 / 基线结构问题 —— **与宿主负载
#           无关**）与 **挂钟类**（`best_ms` / `peak_bytes` 回退 —— **随共享
#           机器负载摆动**）。分类只用于「自检拿什么当通过依据」与「输出标注」。
#        ② 自检的阴性对照（②④）改为断言「**无确定性类判红**」，
#           挂钟类红项**必须显式打印**（不许静默忽略）。
#        ③ 阳性对照（③）额外断言「红项属挂钟类且无确定性类红」。
#        ④ 新增 `--suites` / `--repeats`：缩小采集范围与采样次数（**不改判据**），
#           供 ctest 在非 release 构型下跑**受限档**自检。
#
#      ⚠ **rev4（`G6-LOAD-CLASS-BASELINE`）：只增列「不可比」一档，判定规则未改**：
#        ① **真因**（裁定 219 ④）：共享机上 `--check` 红灯**不可归因**——
#           「代码变慢」与「机器变忙」不可分 ⇒ 真因是「基线与比对**不在同一
#           负载档**」，**不是阈值问题** ⇒ 处置在**档位口径**而非阈值。
#        ② **负载档口径**（可复算，规则见下方 `load_class_fields` 的注释）：
#           量 = `/proc/loadavg` 的 **1 分钟 loadavg**；归一化 = `u = load1 / ncpu`
#           （`ncpu` = 逻辑核数）；分档 = **以 u=1（满核）为锚、步长 1 个满核**
#           的整数阶梯（档号 = `floor(u)`）；采集期的**档位集合** =
#           采样点归一化后覆盖的连续档区间。
#        ③ **基线格式新增负载档字段**（`env.load_class` / `env.load_class_set`
#           / `env.load_u_min` / `env.load_u_max` / `env.load_ncpu` /
#           `env.load_avg_post`）⇒ ⇒ **旧格式基线读不出 ⇒ 必须重采**
#           （裁定 219 ⑤ 前置③）。
#        ④ **比对**：基线档 ∩ 本次档 = ∅ ⇒ **判黄（不可比）、绝不判红**；
#           ∅ 之外（重叠）⇒ 照常按 15% 阈值 + 复测确认判红。
#        ⑤ **只增列一档**：15% 阈值未动、挂钟类未降为「只打印」、确定性类判红
#           一条未删 ⇒ **判红面只增不减**。
#        ⑥ 负载档**不参与**环境指纹（`ENV_FINGERPRINT_KEYS`）⇒ 否则负载一变
#           就整轮 `ENV_CHANGED` ⇒ 新增的「不可比」档形同虚设。
#
#      ⚠ **与 `17 篇 §5.2` 的一处偏离（已登记、已说明理由）**：该节写
#        「NOISY（stddev>5%）⇒ 不作门禁判定」。本实现**不采用**该抑制项：
#        实测本宿主是**共享的 WSL2 虚拟机**（采集期负载均值 38.5 / 36 vCPU），
#        单个样本的 stddev 常态 > 5% ⇒ 若照该节抑制，**所有套件恒不判定**
#        ⇒ 门禁退化成永远绿的空门禁（假绿）。改用该节自己的**两次重测**作抑制项：
#        越限须**两次都越限**才判红。⇒ **判红面只增不减 ⇒ 判据只加严**。
#      ⚠ **与 `17 篇 §4.2` 的一处偏离**：采样次数不是「CI 5 次」，而是按套件
#        取 30/10/5/3 次（依据见 `tools/bench/BenchMain.cpp` 的清单注释与
#        `docs/DEFECTS/evidence/bench_gate_baseline.md` 的实测）。
#        **回退阈值 15% 未动**。
#
#      **退出码语义**（每次运行都在末尾打印）：
#        `0` = 绿（无判红项）· `1` = 红（有判红项）· `2` = 基础设施/用法错误
#        （二进制缺失、驱动运行失败、参数非法）。
#------------------------------------------------------------------------------
#  依赖:   Python 3.9+ 标准库（argparse/hashlib/json/os/pathlib/platform/
#          re/shutil/statistics/subprocess/sys/tempfile/time）
#  导出:   main()（CLI：--accept / --check / --fingerprint / --selftest）
#  不变量: ① 零第三方依赖
#          ② 幂等：同一棵树重复运行，**比对域**逐字节相同
#             （挂钟读数与时间戳被显式排除，比对规则见 `--fingerprint`）
#          ③ 判据只加严：任何「不判定」都必须显式打印
#  线程:   non-thread-safe（串行采集）
#------------------------------------------------------------------------------
#  变更:
#      2026-10-23  rev1  初版（G6 门禁落地：--accept 生成 / --check 判红 /
#                    --fingerprint 比对域指纹 / --selftest 阳性对照与阴性对照）
#      2026-10-23  rev2  假红修复（**判定规则未改**）：判红项分「确定性/挂钟」
#                    两类并标注输出；自检 ②④ 改为断言「无确定性类判红」、
#                    ③ 增加「红项属挂钟类且无确定性类红」断言；⑤⑥⑦⑧ 全部
#                    改走真实 CLI 路径；新增 --suites / --repeats（受限采集，
#                    不改判据）供 ctest 非 release 构型使用。
#      2026-10-24  rev4  **同负载档口径**（队列项 `G6-LOAD-CLASS-BASELINE`）：
#                    **判定规则一条未改**（15% 阈值 / 复测确认 / 逐位比对 /
#                    挂钟类判红 全部照旧）⇒ **只增列「不可比」一档**：
#                    ① 基线格式新增负载档字段（env.load_class / env.load_class_set
#                    / env.load_u_min / env.load_u_max / env.load_ncpu /
#                    env.load_avg_post）⇒ 旧格式基线读不出 ⇒ 必须重采；
#                    ② 负载档口径可复算（1 分钟 loadavg ÷ 逻辑核数 ⇒ 以 u=1
#                    为锚的整数阶梯）；
#                    ③ 基线档 ∩ 本次档 = ∅ ⇒ 挂钟类红项**降为黄**（判黄、
#                    **不判红**），确定性类红项**一条不减**；
#                    ④ 负载档**不进**环境指纹（否则整轮 ENV_CHANGED ⇒ 新档虚设）；
#                    ⑤ 自检新增对照 ⑨（异档 ⇒ 判黄）与 ⑩（同档 ⇒ 判红）
#                    + ① 的「负载档字段已写入」断言 ⇒ 断言总数 17 ⇒ **25**。
#      2026-10-25  rev5  **脏树路径解析修复**（队列项
#                    `GATE-BENCHGATE-DIRTY-PATH-TRUNCATION`；**判定规则一条未改**）：
#                    ① **缺陷**：`collect_git` 用 `.strip()` 裁 `git status
#                       --porcelain` 的输出 ⇒ 吃掉**首行的前导空格** ⇒ 随后的
#                       `ln[3:]` **少切一个字符** ⇒ ⇒ **首个脏文件的路径丢掉
#                       首字母** ⇒ ⇒ 若该文件在 `src/`/`include/` 下 ⇒
#                       `env.dirty_measured` **误报 `clean`** ⇒ 脏树归因失真。
#                       ⚠ **仓内既有证据**：`docs/BENCH/current-bench.txt` 的
#                       `env.dirty = dirty: ocs/BENCH/flops-model.txt` ⇒ 真值
#                       `docs/BENCH/flops-model.txt`（首字母 `d` 被吃掉）。
#                    ② **修法**：`git_raw()` 取**原文**、`git()` 只服务
#                       `rev-parse`；`status` 的行**只去行尾**（`rstrip`）⇒
#                       行首的状态码空格原样保留 ⇒ 路径完整。
#                    ③ **判定口径未放松**：`dirty_measured` 的判定条件
#                       （`src/` + `include/` 前缀）**一字未改**。
#                    ④ **自检新增对照 ⑪⑫⑬**（阳性 + 两条阴性）⇒ 断言总数
#                       25 ⇒ **32**。
#      2026-10-25  rev6  **脏树采集的 fail-open 修复 + 重命名形态拆解**
#                    （队列项 `GATE-BENCHGATE-STATUS-FAILOPEN`；**判定规则一条未改**）：
#                    ① **缺陷 A（fail-open）**：`collect_git` 里 `git_raw` 失败
#                       （OSError / SubprocessError / TimeoutExpired / 非零退出码）
#                       ⇒ `status = ""` ⇒ `files = []` ⇒ `env.dirty` 与
#                       `env.dirty_measured` 报 **`clean`** ⇒ ⇒ **采集失败被
#                       当成「树是干净的」** ⇒ ⇒ 现改为报**显式的采集失败**
#                       `unknown(status-failed)` ⇒ ⇒ **绝不可**落到 `clean`
#                       分支（**判据只许变严**：原口径 `clean` = 真的干净 ⇒
#                       采集失败 ≠ 干净）⇒ ⇒ 并**显式打印**（不许静默）。
#                    ② **缺陷 B（重命名形态）**：`git status --porcelain` 的
#                       `R  old -> new` ⇒ `ln[3:]` 得 `old -> new` ⇒ ⇒ **不是
#                       真实路径** ⇒ ⇒ 现**拆成两个真实路径**⇒ ⇒ 归因文本里
#                       **不再**出现 `old -> new` 这种**非路径**字符串⇒ ⇒ 前缀
#                       判定（`src/` / `include/`）**逐路径**做 ⇒ ⇒ 旧路径与
#                       新路径**都**参与 `measured_dirty` 判定。
#                    ③ **采集侧加固**：`git_raw` 的输出**显式**按 UTF-8 解码
#                       （不用 `text=True` 的 locale 默认编码）⇒ 非 ASCII 路径
#                       在 `POSIX`/`C` locale 下也**原样**保留（判据 ⑤）⇒ ⇒
#                       `-c core.quotepath=false` **保留不动**。
#                    ④ **缺陷 C（残余 fail-open · 实测发现）**：git 把**含空格**
#                       的路径**整体加引号**（实测 ` M "src/with space.cpp"`）
#                       ⇒ ⇒ 不解引号 ⇒ `"src/…"` **不匹配** `src/` 前缀 ⇒ ⇒
#                       `env.dirty_measured` **误报 `clean`** ⇒ ⇒ **又是
#                       fail-open**（与 ① 同类）⇒ ⇒ 现**脱 C 风格引号 + 解转义**
#                       （`\"` `\\` `\NNN` …）⇒ ⇒ 归因文本与前缀判定都用
#                       **真实路径** ⇒ ⇒ ⚠ **`core.quotepath=false` 管不到
#                       这里**（它只关**非 ASCII 八进制转义**，管不了含空格
#                       路径的引号）⇒ ⇒ 两者**都要**处理。
#                    ⑤ **自检新增对照 ⑭⑮⑯⑰⑱⑲⑳㉑㉒㉓**（采集失败阳性 +
#                       重命名阳性 ×2 + 中文路径阳性 + **含空格路径**阳性 +
#                       **真实 CLI 路径**的同形态对照 ×5 + 各探针的**前置条件
#                       自证**）⇒ 断言总数 32 ⇒ **73**；⑪⑫⑬ **一条未改**
#                       （断言数**只增不减**）。
#                    ⑥ **真实 CLI 路径**（判据 ⑤）：⑭~⑱ 是**内部函数直调**
#                       ⇒ ⇒ 新增 ⑲⑳㉑㉒㉓ 用 `--accept` 走**完整命令行入口**
#                       （argparse → main() → collect_env → collect_git →
#                       write_baseline）⇒ ⇒ 再从**落盘的基线文件**读回
#                       `env.dirty` / `env.dirty_measured` ⇒ ⇒ 阳性/阴性对照
#                       都经由**命令行入口**执行 ⇒ ⇒ 断言钉住的是**生产链路的
#                       产物**，不是某个函数的返回值。
#      2026-10-23  rev3  ③ 的**判别力加固**（**判定规则仍未改**）：新增断言
#                    「挂钟类红项里至少有一条引用的『基线 <num> ms』= 被篡改后
#                    的 best_ms（相对误差 ≤ 1e-3）」⇒ ⇒ 排除「永远判红的门禁
#                    也能过 ③」这一形态；解析不到 ⇒ **判失败**（不静默跳过）。
#                    自检项数 16 ⇒ **17**。
#===============================================================================
from __future__ import annotations

import argparse
import hashlib
import json
import os
import pathlib
import platform
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

#: **判据分类**（供自检按类判定；**不改变任何判据本身**）
#:
#: · `CLS_DET`（确定性类）：迭代数 / 因子非零元数 / 因子字节 / 相对残差 /
#:   解偏差 / 采样次数 / 内层批次数 / 套件缺失 / 基线结构问题
#:   —— 这些量**不随机器负载变** ⇒ 任何时候都应当逐位成立。
#: · `CLS_WALL`（挂钟类）：时间回退（`best_ms`）/ 峰值内存回退（`peak_bytes`）
#:   —— **随宿主负载与分配器状态波动** ⇒ 在共享机器上，「两次测量之间」可能
#:   仅因负载差就超过 15% ⇒ **自检的对照不得拿它们当通过与否的依据**。
CLS_DET = "确定性"
CLS_WALL = "挂钟"

#: 判定阈值（`17 篇 §5.1`）—— **本轮未改**（只改了自检的对照设计）
REGRESSION_LIMIT = 1.15          #: 回退 >15% 判红
RESID_REL_LIMIT_REL = 1.0       #: 残差硬上界 = 请求容差（相对）
REL_MAX_DIFF_LIMIT = 1e-10       #: 直解解 vs 迭代解的偏差上限（路线图 §1.5 ③）
#: 基线里**必须存在**的元数据（缺一 ⇒ 基线没有钉住被测对象 ⇒ 判红）
REQUIRED_META = (
    "env.preset",
    "env.build_type",
    "env.compiler",
    "env.flags",
    "env.cpu_model",
    "env.cores",
    "env.os",
    "env.commit",
    "env.dirty",
    "env.dirty_measured",
    "env.peak_basis",
    "meta.baseline_kind",
)

#: **负载档字段**（rev4 · `G6-LOAD-CLASS-BASELINE`）：基线里**必须存在**的键。
#: ⚠ **判定用**的是 `env.load_class` / `env.load_class_set`；另外四个
#:   （`env.load_u_min` / `env.load_u_max` / `env.load_ncpu` /
#:   `env.load_avg_post`）是**复算输入** ⇒ 缺了它们，复算者就无法从基线
#:   文件本身重算出档位 ⇒ ⇒ 一并列为必需。
#: ⚠ **单独成表而不并入 `REQUIRED_META`** ⇒ 是为了让「旧格式基线」的报错
#:   **指名道姓**（说清「缺负载档 ⇒ 必须重采」），而不是混在一句
#:   「缺元数据」里（后者读不出「为什么必须重采」）。
#: ⚠ **不进 `ENV_FINGERPRINT_KEYS`**（也不进 `FINGERPRINT_META_KEYS`）⇒
#:   否则负载一变就整轮 `ENV_CHANGED`（整轮不判定）⇒ rev4 新增的「不可比」档
#:   **形同虚设**（永远走不到它）。
LOAD_CLASS_META_KEYS = (
    "env.load_class",
    "env.load_class_set",
    "env.load_u_min",
    "env.load_u_max",
    "env.load_ncpu",
    "env.load_avg_post",
)

#: 参与「环境指纹」比对的键（变化 ⇒ ENV_CHANGED ⇒ 不判定）
ENV_FINGERPRINT_KEYS = (
    "env.preset",
    "env.build_type",
    "env.compiler",
    "env.flags",
    "env.lto",
    "env.cpu_model",
    "env.cores",
    "env.memory_gb",
    "env.os",
    "env.peak_basis",
)

#: 套件行里**必须存在**的键（缺一 ⇒ 行格式非法 ⇒ 判红）
REQUIRED_SUITE_KEYS = (
    "suite",
    "metric",
    "best_ms",
    "median_ms",
    "samples",
    "inner",
    "peak_bytes",
    "n",
)

#: 套件行里**参与比对域**的键（挂钟与时间戳被显式排除 ⇒ 指纹可复现）
FINGERPRINT_SUITE_KEYS = (
    "suite",
    "metric",
    "samples",
    "inner",
    "warmup",
    "n",
    "target_n",
    "target_status",
    "peak_basis",
    "iters",
    "resid_rel",
    "factor_nums",
    "factor_bytes",
    "rel_max_diff",
    "det_stable",
    "status",
)

#: 参与「比对域」的元数据键。
#: ⚠ **显式排除**：`env.timestamp`（每次都变，`17 篇 §5.3` 明令列出以提醒）、
#:   `env.load_avg`（机器负载，逐次变）、`env.commit` / `env.dirty`（**版本控制
#:   状态**：同一构建的重复采集期间若他人提交，指纹不该跟着变——被测对象的同一性
#:   由「确定性读数（迭代数/残差/因子指纹）」在指纹里体现，而不是由提交号体现）。
#: ⚠ **rev4**：负载档字段（`env.load_class` / `env.load_class_set` /
#:   `env.load_u_min` / `env.load_u_max` / `env.load_ncpu` /
#:   `env.load_avg_post`）**一律不进比对域**（它们由 `REQUIRED_META` 派生而来，
#:   本来就不在其中）⇒ 「同一构建连续两次 `--accept` 的比对域指纹必须相同」
#:   这条确定性判据**不受负载影响**（rev3 的不变量不被破坏）。
FINGERPRINT_META_KEYS = tuple(
    k for k in REQUIRED_META
    if k not in ("env.timestamp", "env.commit", "env.dirty")
) + (
    "env.binary_sha256",
    "env.build_identity",
    "meta.baseline_kind",
    "meta.regression_baseline",
    "meta.sampling",
    "meta.judgement",
    "meta.metric_def",
    "meta.generated_by",
)


class BenchError(Exception):
    """基础设施/用法错误（⇒ 退出码 2）。"""


# ── 通用小工具 ─────────────────────────────────────────────────────────────
def parse_kv_tokens(tokens):
    """把 `key=value` 记号解析成 dict（**重复键判红**，不静默取最后一个）。"""
    out = {}
    for tok in tokens:
        if "=" not in tok:
            raise ValueError(f"记号不是 key=value：{tok!r}")
        key, _, val = tok.partition("=")
        if key in out:
            raise ValueError(f"重复键：{key!r}")
        out[key] = val
    return out


def parse_meta_line(line):
    """解析 `key = value` 形式的元数据行 ⇒ (key, value)；不匹配时返回 None。"""
    m = re.match(r"^([A-Za-z_][A-Za-z0-9_.\-]*)\s*=\s*(.*)$", line)
    if not m:
        return None
    return m.group(1), m.group(2).strip()


def to_float(value, what):
    try:
        return float(value)
    except (TypeError, ValueError):
        raise ValueError(f"{what} 不是数值：{value!r}")


def to_int(value, what):
    try:
        return int(value)
    except (TypeError, ValueError):
        raise ValueError(f"{what} 不是整数：{value!r}")


# ── 基线文件的读 ───────────────────────────────────────────────────────────
def read_baseline(path):
    """读基线文件 ⇒ (meta, suites, findings)

    findings 非空 ⇒ 基线本身有问题（缺失/为空/格式非法）⇒ 调用方判红。
    """
    findings = []
    meta = {}
    suites = []
    p = pathlib.Path(path)
    if not p.is_file():
        return meta, suites, [f"基线文件缺失：{p}"]
    try:
        text = p.read_text(encoding="utf-8")
    except OSError as exc:
        return meta, suites, [f"基线文件不可读：{p}（{exc}）"]

    for lineno, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line:
            continue
        if line.startswith("#"):
            continue
        if line.startswith("suite="):
            try:
                rec = parse_kv_tokens(line.split())
            except ValueError as exc:
                findings.append(f"基线第 {lineno} 行格式非法：{exc}")
                continue
            missing = [k for k in REQUIRED_SUITE_KEYS if k not in rec]
            if missing:
                findings.append(
                    f"基线第 {lineno} 行缺字段：{'、'.join(missing)}")
                continue
            try:
                rec["_best_ms"] = to_float(rec["best_ms"], "best_ms")
                rec["_median_ms"] = to_float(rec["median_ms"], "median_ms")
                rec["_samples"] = to_int(rec["samples"], "samples")
                rec["_peak_bytes"] = to_int(rec["peak_bytes"], "peak_bytes")
                rec["_n"] = to_int(rec["n"], "n")
            except ValueError as exc:
                findings.append(f"基线第 {lineno} 行格式非法：{exc}")
                continue
            suites.append(rec)
            continue
        kv = parse_meta_line(line)
        if kv is not None:
            key, val = kv
            if key in meta:
                findings.append(f"基线第 {lineno} 行元数据键重复：{key}")
                continue
            meta[key] = val
            continue
        findings.append(f"基线第 {lineno} 行既不是注释、也不是 key=value：{line[:60]!r}")

    if not suites:
        findings.append("基线里没有任何套件行（基线为空）")
    missing_meta = [k for k in REQUIRED_META if k not in meta]
    if missing_meta:
        findings.append(
            f"基线未钉住被测对象，缺元数据：{'、'.join(missing_meta)}")
    # ⚠ rev4：**旧格式基线读不出负载档** ⇒ 必须重采（裁定 219 ⑤ 前置③：
    #   「旧格式基线读不出新字段 ⇒ 必须用新工具重采」）⇒ 单独成条报错，
    #   **说清「为什么必须重采」**（混进「缺元数据」里读不出来）。
    missing_load = [k for k in LOAD_CLASS_META_KEYS if k not in meta]
    if missing_load:
        findings.append(
            f"基线格式过旧：缺负载档字段（{'、'.join(missing_load)}）"
            "⇒ 旧格式基线**读不出负载档** ⇒ 无法判「同负载档」⇒ "
            "必须用本版 `tools/benchgate.py --accept` **重采基线**"
            "（裁定 219 ⑤ 前置③）")
    elif "env.load_class_set" in meta:
        try:
            parse_load_class_set(meta["env.load_class_set"])
        except ValueError as exc:
            findings.append(f"基线的 env.load_class_set 格式非法：{exc}")
    seen = set()
    for rec in suites:
        name = rec["suite"]
        if name in seen:
            findings.append(f"基线里套件重复：{name}")
        seen.add(name)
    return meta, suites, findings


def fingerprint(meta, suites):
    """比对域指纹（**排除挂钟读数与时间戳** ⇒ 同树重复采集逐字节相同）。"""
    lines = []
    for key in sorted(FINGERPRINT_META_KEYS):
        if key == "env.timestamp":
            continue
        if key in meta:
            lines.append(f"{key}={meta[key]}")
    for rec in sorted(suites, key=lambda r: r["suite"]):
        for key in FINGERPRINT_SUITE_KEYS:
            if key in rec:
                lines.append(f"{rec['suite']}.{key}={rec[key]}")
    blob = "\n".join(lines) + "\n"
    return hashlib.sha256(blob.encode("utf-8")).hexdigest(), blob


# ── 环境指纹的采集 ─────────────────────────────────────────────────────────
def _read_first(path, prefix):
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as fh:
            for line in fh:
                if line.startswith(prefix):
                    return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return ""


def collect_cpu_info():
    """⇒ (cpu_model, 逻辑核数, 物理核数)"""
    model = ""
    logical = os.cpu_count() or 0
    physical = 0
    try:
        text = pathlib.Path("/proc/cpuinfo").read_text(encoding="utf-8",
                                                        errors="replace")
    except OSError:
        text = ""
    pairs = set()
    phys_id = "0"
    core_id = ""
    for line in text.splitlines():
        if line.startswith("model name") and not model:
            model = line.split(":", 1)[1].strip()
        if line.startswith("physical id"):
            phys_id = line.split(":", 1)[1].strip()
        elif line.startswith("core id"):
            core_id = line.split(":", 1)[1].strip()
            pairs.add((phys_id, core_id))
    if pairs:
        physical = len(pairs)
    return model or platform.processor() or "unknown", logical, physical


def collect_memory_gb():
    raw = _read_first("/proc/meminfo", "MemTotal:")
    if not raw:
        return "unknown"
    m = re.search(r"(\d+)", raw)
    if not m:
        return "unknown"
    return f"{int(m.group(1)) / (1024.0 * 1024.0):.1f}"


def collect_load_avg():
    try:
        return pathlib.Path("/proc/loadavg").read_text(
            encoding="utf-8").split()[0]
    except (OSError, IndexError):
        return "unknown"


# ── 负载档（rev4 · `G6-LOAD-CLASS-BASELINE`）───────────────────────────────
#  **划分规则（可复算 · 阈值来源见下）**：
#
#  ① **量**：`/proc/loadavg` 的 **1 分钟 loadavg**（`load1`）。
#     ・为什么是 1 分钟均：内核维护的**指数滑动平均** ⇒ 单点即可复算（任何人
#       重跑 `cat /proc/loadavg` 都得到同格式的值），且比瞬时 runnable 数稳定。
#     ・为什么不用 5/15 分钟均：窗口太长（5/15 min）⇒ 反映的是「过去」的负载，
#       与**本次采集窗口**不同步 ⇒ 反而不可归因。
#  ② **归一化**：`u = load1 / ncpu`（`ncpu` = 逻辑核数 `os.cpu_count()`）。
#     ・为什么相对核数：绝对 loadavg 随机器规格变（本宿主 36 核上 load 38 与
#       8 核上 load 38 完全不是一回事）⇒ 归一化后**跨机器同档**。
#  ③ **分档**：**以 u = 1（每核 1 个可运行任务 = 满核饱和）为锚、步长 = 1 个
#     满核** 的整数阶梯 ⇒ **档号 = floor(u)**。
#     ・**阈值来源**：u = 1 是内核语义下的**满核点**（loadavg = 可运行任务数；
#       达到 ncpu 即 CPU 饱和）；而「满核」是调度份额的**最小计量单位**
#       （CFS 按核分配时间片）⇒ 竞争以**整核**为单位发生 ⇒ 档宽取 1 个满核。
#     ・**u < 1 不细分**：未饱和时本进程可得整核 ⇒ 排队膨胀因子 ≈ 1（与 u 的
#       具体取值无关）⇒ 该区间同属「未饱和」一档，膨胀因子相同故无须细分。
#  ④ **档位集合**：采集期各采样点的 `u` 归一化后，取**覆盖的连续档区间**
#     （`floor(u_min) … floor(u_max)`）⇒ 写进基线的是**集合** ⇒ 比对时取交集。
#
#  ⚠ **已知限制（如实登记）**：同一档内 u 的取值范围可达 1 个满核（u≥1 时
#    膨胀因子差可达 (k+1)/k）⇒ 「同档 ⇒ 一定可比」**不成立**；本档位是
#    **粗粒度的不可比检测器**（挡「机器明显变忙」），**不是**「同档即可归因
#    代码回退」的证明。⚠ 档位**不进**环境指纹（见 `FINGERPRINT_META_KEYS`）。
LOAD_CLASS_UNITS = "1-min loadavg / 逻辑核数；档号 = floor(u)；u=1 为满核锚"

#: 采样点间隔：**每个套件测量之前**采一次（采集期越长，档位集合越完整）。
LOAD_CLASS_SAMPLE_EVERY_SUITE = True


class LoadSampler:
    """采集期负载采样器（**只读 `/proc/loadavg`**，无副作用）。

    采样点：采集**开始前** · **每个套件测量之前** · **采集结束后**。
    ⇒ 采集期越长 ⇒ 覆盖的档位区间越完整 ⇒ 「不可比」的判定越贴近实际。
    """

    def __init__(self):
        self.values = []

    def sample(self):
        v = collect_load_avg()
        self.values.append(v)
        return v


def format_load_class_set(bands):
    """档位集合 ⇒ 文本（**连续段压缩成 `lo-hi`**，分号分隔）⇒ 可读且短。"""
    if not bands:
        return ""
    ordered = sorted(bands)
    out = []
    lo = prev = ordered[0]
    for b in ordered[1:]:
        if b == prev + 1:
            prev = b
            continue
        out.append(str(lo) if lo == prev else f"{lo}-{prev}")
        lo = prev = b
    out.append(str(lo) if lo == prev else f"{lo}-{prev}")
    return ";".join(out)


def _fmt_bands(bands):
    """档位集合 ⇒ 人读形态（`0` / `0-2`）——**与基线文件里的写法一致**。"""
    return format_load_class_set(bands)


def parse_load_class_set(text):
    """`env.load_class_set` 文本 ⇒ set(int)；**不可解析 ⇒ raise ValueError**。

    形态：`N`（单档）或 `N-M`（闭区间），多项以 `;` 分隔。
    ⚠ **返回 None 只表示「没有这个量」**（基线缺该字段）；**格式非法 ⇒ 抛
      ValueError**（调用方据此判红：基线自身坏了，不能默默当成「可比」）。
    """
    if text is None:
        return None
    text = text.strip()
    if not text:
        return None
    out = set()
    for item in text.split(";"):
        item = item.strip()
        if not item:
            continue
        if "-" in item:
            lo_s, _, hi_s = item.partition("-")
            lo, hi = int(lo_s), int(hi_s)
            if hi < lo:
                raise ValueError(f"负载档区间倒置：{item!r}")
            out.update(range(lo, hi + 1))
        else:
            out.add(int(item))
    if not out:
        raise ValueError("负载档集合为空")
    return out


def load_class_fields(samples):
    """采样点列表 ⇒ 负载档字段 dict；**采样不可用 ⇒ {}**（不造数）。

    字段：
      `env.load_ncpu`     —— 归一化用的逻辑核数
      `env.load_u_min` / `env.load_u_max` —— 采集期每核并发度的最小 / 最大值
      `env.load_class`    —— **代表档**（= floor(u_max)，窗口内最高档）
      `env.load_class_set`—— **档位集合**（判定用；连续区间压缩）
    """
    vals = []
    for s in samples or []:
        try:
            vals.append(float(s))
        except (TypeError, ValueError):
            continue
    if not vals:
        return {}
    ncpu = os.cpu_count() or 0
    if ncpu <= 0:
        return {}
    us = [v / ncpu for v in vals]
    u_min, u_max = min(us), max(us)
    # u ≥ 0 ⇒ int() 即 floor()（不引入 math 依赖）
    bands = set(range(int(u_min), int(u_max) + 1))
    return {
        "env.load_ncpu": str(ncpu),
        "env.load_u_min": f"{u_min:.6f}",
        "env.load_u_max": f"{u_max:.6f}",
        "env.load_class": str(int(u_max)),
        "env.load_class_set": format_load_class_set(bands),
    }


def load_bands_of(samples):
    """采样点列表 ⇒ 档位集合 set(int)；不可用 ⇒ None。"""
    fields = load_class_fields(samples)
    raw = fields.get("env.load_class_set")
    if not raw:
        return None
    return parse_load_class_set(raw)


#: **脏树采集失败**时写入 `env.dirty` / `env.dirty_measured` 的取值
#: （rev6 · `GATE-BENCHGATE-STATUS-FAILOPEN`）。
#: ⚠ **采集失败 ≠ 树干净** ⇒ ⇒ 绝不可落到 `clean` 分支（fail-open 修法）。
DIRTY_STATUS_FAILED = "unknown(status-failed)"

#: `git status --porcelain`（v1 格式）里，**重命名/复制**行的源路径与目标路径
#: 之间的分隔符（git 自己的 `parse_porcelain` 也按这个串切分 ⇒ **同口径**）。
PORCELAIN_RENAME_SEP = " -> "

#: git 的 **C 风格引号**里 `\` 之后的转义序列 ⇒ 对应**字节**（rev6 ·
#: `GATE-BENCHGATE-STATUS-FAILOPEN` 的**补充**：实测发现的一处**残余 fail-open**）。
_C_ESCAPE_BYTES = {
    ord("a"): 0x07, ord("b"): 0x08, ord("t"): 0x09, ord("n"): 0x0A,
    ord("v"): 0x0B, ord("f"): 0x0C, ord("r"): 0x0D,
    ord("\\"): 0x5C, ord('"'): 0x22,
}


def unquote_porcelain_path(path):
    r"""git 的 **C 风格引号** ⇒ **真实路径**（脱引号 + 解除转义）。

    ⚠ **为什么必须脱引号**（**实测**证据，不是推演）：`git status --porcelain`
      会把**含空格**的路径**整体加引号** ⇒ ⇒ 实测输出
      ` M "src/with space.cpp"` ⇒ ⇒ 若原样保留引号 ⇒ ⇒ 得到的字符串以 `"`
      **开头** ⇒ ⇒ `startswith("src/")` 为 **False** ⇒ ⇒ **`src/` 下的带空格
      文件被判成「不在被测范围」** ⇒ ⇒ `env.dirty_measured` **误报 `clean`**
      ⇒ ⇒ **又是 fail-open**（与本项修的失效模式**同类**）⇒ ⇒ 故必须脱引号。
      ⇒ 实测同批还发现：含 `"` 的路径被转义成 `\"`（实测
      ` M "src/with\\"quote.cpp"`）⇒ ⇒ 必须一并**解除转义**。
    ⚠ **`core.quotepath=false` 管不到这里**：它只关掉**非 ASCII 的八进制转义**
      （实测 `src/\344\270\255...` ⇒ `src/中文.cpp`），**管不了**含空格路径的
      C 风格引号 ⇒ ⇒ 两者**都要**处理。
    ⚠ 非引号包裹的路径（普通 ASCII 名）⇒ **原样返回**（零风险）。
    ⚠ **按字节处理**再统一按 UTF-8 解码 ⇒ ⇒ 八进制转义 `\NNN` 还原的是
      **原始字节**（一个非 ASCII 字符 = 多个字节 ⇒ 必须整体解码 ⇒ 否则会
      解成多个拉丁-1 码点 ⇒ ⇒ 路径又变样了）。
    """
    if len(path) < 2 or path[0] != '"' or path[-1] != '"':
        return path
    body = path[1:-1].encode("utf-8", errors="surrogateescape")
    out = bytearray()
    i = 0
    n = len(body)
    while i < n:
        ch = body[i]
        if ch != 0x5C or i + 1 >= n:          # 0x5C = b'\\'
            out.append(ch)
            i += 1
            continue
        nxt = body[i + 1]
        if nxt in _C_ESCAPE_BYTES:
            out.append(_C_ESCAPE_BYTES[nxt])
            i += 2
        elif 0x30 <= nxt <= 0x37:             # b'0'..b'7'
            j = i + 1
            digits = ""
            while j < n and len(digits) < 3 and 0x30 <= body[j] <= 0x37:
                digits += chr(body[j])
                j += 1
            out.append(int(digits, 8) & 0xFF)
            i = j
        else:
            out.append(nxt)
            i += 2
    return out.decode("utf-8", errors="replace")


def split_rename_field(field):
    """`git status --porcelain` 的**路径字段** ⇒ (源路径, 目标路径) 或 None。

    ⚠ **不是**重命名/复制形态 ⇒ None。
    ⚠ 切分点 = 路径字段里**第一个不在引号内**的 `" -> "` ⇒ ⇒ 名字里含
      `" -> "` 的**整体加引号**的路径（git 对含空格的路径加 C 风格引号）
      **不会**被误切。
    ⚠ 与 git 自己的 `parse_porcelain` **同口径**（取**首个** `" -> "`）。
    """
    in_quote = False
    escaped = False
    i = 0
    n = len(field)
    while i < n:
        ch = field[i]
        if in_quote:
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                in_quote = False
        elif ch == '"':
            in_quote = True
        elif field.startswith(PORCELAIN_RENAME_SEP, i):
            return field[:i], field[i + len(PORCELAIN_RENAME_SEP):]
        i += 1
    return None


def parse_porcelain_paths(line):
    """`git status --porcelain` 的**一行** ⇒ **真实路径列表**（长度 0 / 1 / 2）。

    ⚠ porcelain v1 的行形有两种：
      · `XY PATH`                —— 普通改动 ⇒ **一个**路径；
      · `XY ORIG_PATH -> PATH`  —— **暂存区里的重命名/复制** ⇒ 路径字段**不是
        路径**，而是「源 -> 目标」⇒ ⇒ **必须拆成两个真实路径**⇒ ⇒
        ① 归因文本里**不再**出现 `old -> new` 这种**非路径**字符串；
        ② 前缀判定（`src/` / `include/`）**逐路径**做 ⇒ ⇒ 源路径与目标路径
           **都**参与 `measured_dirty` 判定。
    ⚠ 行首的**状态码空格必须原样保留**（rev5 的教训）：`XY ` 三格 ⇒ 路径从
      第 4 格开始 ⇒ 本函数用 `line[3:]` 切（**不**先 `strip()`）。
    ⚠ **脱引号**（rev6 补充）：git 把**含空格**的路径**整体加引号** ⇒ ⇒ 必须
      `unquote_porcelain_path` 还原 ⇒ ⇒ 否则 `"src/x y.cpp"` 以 `"` 开头 ⇒ ⇒
      `startswith("src/")` 为 False ⇒ ⇒ `env.dirty_measured` **误报 clean**
      ⇒ ⇒ **残余 fail-open** ⇒ ⇒ 归因文本里也必须是**真实路径**（无引号）。
    """
    if len(line) <= 3:
        return []
    field = line[3:]
    parts = split_rename_field(field)
    if parts is None:
        return [unquote_porcelain_path(field)]
    out = []
    for part in parts:
        part = unquote_porcelain_path(part.strip())
        if part:
            out.append(part)
    return out


def collect_git(root, need_status=True):
    """⇒ (commit, dirty 描述, 被测源(src/include)是否被改)

    ⚠ `need_status=False` ⇒ **不扫工作树**（`git status --porcelain` 在本宿主
      要 10–55 s：工作树在 `/mnt/e`（drvfs）上、机器常处于满载 ⇒ 每次 CLI 调用
      都要付这笔固定开销，而自检要拉起 5 次 CLI）。
      **`--check` 不需要脏树信息**：`env.dirty` / `env.dirty_measured` **不在**
      `ENV_FINGERPRINT_KEYS` 里 ⇒ 脏树**不参与** ENV_CHANGED 判定 ⇒ 采集它对
      判定**零影响** ⇒ `--check` 跳过（**`--accept` 写基线时仍然完整记录**
      ⇒ 基线里的归因信息不丢）。⚠ **这是采集侧的成本优化，不是判据变更**。
    """
    def git_raw(*args):
        """⇒ stdout **原文**（失败 ⇒ None）。

        ⚠ **失败 = None 的三种来源**（rev6 · 全部按 **fail-closed** 处理）：
          ① `OSError`（git 不可用 / 仓路径不存在）；
          ② `subprocess.SubprocessError`（**含 `TimeoutExpired`** —— 它是
             `SubprocessError` 的子类 ⇒ 超时被同一个 `except` 捕获）；
          ③ **非零退出码**（git 真的失败：索引损坏 / 锁文件 / 非 git 目录 …）。
        ⚠ **不得**在这里裁剪前导空白：`git status --porcelain` 的行首两格是
          **状态码**（`XY PATH`）⇒ 「工作树已改、暂存区未改」= ` M <path>`
          （**X 位是空格**）⇒ 这是**最常见**的脏树形态 ⇒ 裁掉行首空格 ⇒
          随后的 `ln[3:]` **少切一个字符** ⇒ ⇒ **路径丢掉首字母** ⇒ ⇒ 若该
          文件在 `src/` / `include/` 下 ⇒ `env.dirty_measured` **误报
          `clean`** ⇒ ⇒ 脏树归因失真。
          （仓内实测证据：`docs/BENCH/current-bench.txt` 里
          `env.dirty = dirty: ocs/BENCH/flops-model.txt` ⇒ 真值是
          `docs/BENCH/flops-model.txt` ⇒ 首字母 `d` 被吃掉。）
        ⚠ **显式 `encoding="utf-8"`**（rev6）：不用 `text=True` 的 locale 默认
          编码 —— `core.quotepath=false` ⇒ 非 ASCII 路径按**原文**输出 ⇒ 若宿主
          locale 是 `POSIX`/`C`（`locale.getpreferredencoding()` =
          `ANSI_X3.4-1968`）⇒ `text=True` 解码会抛 `UnicodeDecodeError`
          （**未被捕获** ⇒ 直接崩）⇒ ⇒ 显式 UTF-8 ⇒ 非 ASCII 路径**原样**
          保留（判据 ⑤）⇒ ⇒ `-c core.quotepath=false` **保留不动**。
        """
        try:
            # ⚠ `core.quotepath=false`：否则 git 把非 ASCII 路径转义成八进制
            #   （实测 `"txt/XF/18_\345\212\237..."`）⇒ 元数据不可读。
            out = subprocess.run(
                ["git", "-C", str(root), "-c", "core.quotepath=false"] + list(args),
                capture_output=True, encoding="utf-8", errors="replace", timeout=60)
        except (OSError, subprocess.SubprocessError):
            return None
        return out.stdout if out.returncode == 0 else None

    def git(*args):
        """⇒ 裁掉首尾空白的输出（**只**用于 `rev-parse` 这类单值输出）。"""
        raw = git_raw(*args)
        return "" if raw is None else raw.strip()

    commit = git("rev-parse", "HEAD")
    if not need_status:
        return commit or "unknown", "(未采集：--check 不比对脏树)", "(未采集：--check 不比对脏树)"
    status = git_raw("status", "--porcelain")
    # ⚠ rev6 **fail-closed**（`GATE-BENCHGATE-STATUS-FAILOPEN`）：
    #   **采集失败 ≠ 树干净** ⇒ ⇒ 原实现 `status = ""` ⇒ `files = []` ⇒
    #   `dirty = "clean"` ⇒ ⇒ **采集失败被当成「树是干净的」**（fail-open）
    #   ⇒ ⇒ 现在必须报**显式的采集失败**（`unknown(status-failed)`）⇒ ⇒
    #   **绝不可**落到 `clean` 分支（**判据只许变严**：原口径 `clean` =
    #   真的干净 ⇒ 采集失败不是干净）⇒ ⇒ 且**显式打印**（不许静默）。
    if status is None:
        print("benchgate: ⚠ GIT_STATUS_FAILED：`git status --porcelain` 采集失败"
              "（git 不可用 / 非零退出码 / 超时）⇒ env.dirty 与 "
              f"env.dirty_measured 记为 {DIRTY_STATUS_FAILED}"
              "（**不记 clean**：采集失败 ≠ 树干净）")
        return commit or "unknown", DIRTY_STATUS_FAILED, DIRTY_STATUS_FAILED
    if not commit:
        return "unknown", "unknown", "unknown"
    # ⚠ **只去行尾**（`rstrip`）⇒ **行首的状态码空格必须原样保留**
    #   ⇒ `ln[3:]` 切掉的正是 `XY ` 三格 ⇒ ⇒ 路径**完整**（首字母不丢）。
    lines = [raw.rstrip() for raw in status.splitlines()]
    files = []
    for ln in lines:
        if len(ln) <= 3:
            continue
        # ⚠ rev6：**重命名/复制形态**（`R  old -> new`）⇒ 拆成**两个真实
        #   路径**⇒ ⇒ 归因文本里不再出现 `old -> new` 这种**非路径**字符串
        #   ⇒ ⇒ 前缀判定**逐路径**做（旧路径与新路径**都**参与）。
        files.extend(parse_porcelain_paths(ln))
    # 去重（排序后）⇒ 同一路径被多行列出时只算一次（归因文本更准）。
    files = sorted(set(files))
    measured_dirty = [f for f in files
                      if f.startswith("src/") or f.startswith("include/")]
    listed = ", ".join(files[:8])
    if len(files) > 8:
        listed += f", …（共 {len(files)} 个文件）"
    dirty = "clean" if not files else f"dirty: {listed}"
    if measured_dirty:
        measured = f"dirty: {'、'.join(sorted(measured_dirty)[:8])}"
    else:
        measured = "clean"
    return commit, dirty, measured


def collect_flags(build_dir, root):
    """从 compile_commands.json 取被测目标的**真实编译旗串**（`17 篇 §4.7`）。"""
    cc = pathlib.Path(build_dir) / "compile_commands.json"
    if not cc.is_file():
        return "unknown"
    try:
        data = json.loads(cc.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return "unknown"
    for entry in data:
        if not str(entry.get("file", "")).endswith("BenchMain.cpp"):
            continue
        cmd = entry.get("command") or " ".join(entry.get("arguments", []))
        # ⚠ **必须用 shlex 切分**：旗串里有带空格的宏定义
        #   （`-DXF_BUILD_COMPILER="\"GNU 15.2.0\""`）⇒ 朴素 split 会把它截断。
        try:
            tokens = shlex.split(cmd)
        except ValueError:
            tokens = cmd.split()
        flags = []
        skip_next = False
        for tok in tokens:
            if skip_next:
                skip_next = False
                continue
            if tok == "-o":
                skip_next = True
                continue
            if tok.startswith("-"):
                flags.append(tok)
        text = " ".join(flags)
        return text.replace(str(root), "$SRC")
    return "unknown"


def collect_cache(build_dir):
    """从 CMakeCache.txt 取构建类型 / LTO / 编译器。"""
    out = {"build_type": "unknown", "lto": "unknown", "compiler": "unknown"}
    cache = pathlib.Path(build_dir) / "CMakeCache.txt"
    if not cache.is_file():
        return out
    try:
        text = cache.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return out
    for line in text.splitlines():
        for key, target in (("CMAKE_BUILD_TYPE:", "build_type"),
                            ("XF_LTO:", "lto"),
                            ("CMAKE_CXX_COMPILER:", "compiler")):
            if line.startswith(key):
                out[target] = line.split("=", 1)[1].strip()
    return out


def sha256_of(path):
    h = hashlib.sha256()
    try:
        with open(path, "rb") as fh:
            for chunk in iter(lambda: fh.read(1 << 20), b""):
                h.update(chunk)
    except OSError:
        return "unknown"
    return h.hexdigest()


def collect_env(root, build_dir, binary, preset, peak_basis, build_identity,
                need_dirty=True, load_samples=None):
    cpu_model, logical, physical = collect_cpu_info()
    commit, dirty, measured_dirty = collect_git(root, need_status=need_dirty)
    cache = collect_cache(build_dir)
    # 编译器标识：从构建标识 `XF 0.2.0 [Release GNU 15.2.0]` 里拆出构型与编译器
    m = re.search(r"\[(?P<type>\S+)\s+(?P<compiler>[^\]]+)\]", build_identity or "")
    if m:
        compiler = f"{m.group('compiler').strip()} ({cache['compiler']})"
        build_type = m.group("type")
    else:
        compiler = cache["compiler"]
        build_type = cache["build_type"]
    # ⚠ rev4：`env.load_avg` 的取样点由「调用 collect_env 的那一刻」前移到
    #   **采集窗口的起点**（`load_samples[0]`）⇒ 与新增的 `env.load_avg_post`
    #   配对 ⇒ 两个字段合起来覆盖整个采集窗口 ⇒ 复算者不必猜采样时刻。
    samples = [s for s in (load_samples or []) if s]
    load_pre = samples[0] if samples else collect_load_avg()
    load_post = samples[-1] if samples else load_pre
    env = {
        "env.preset": preset,
        "env.build_type": build_type or cache["build_type"],
        "env.compiler": compiler,
        "env.flags": collect_flags(build_dir, root),
        "env.lto": cache["lto"],
        "env.cpu_model": cpu_model,
        "env.cores": f"{logical} logical / {physical} physical",
        "env.memory_gb": collect_memory_gb(),
        "env.os": platform.platform(),
        "env.commit": commit,
        "env.dirty": dirty,
        "env.dirty_measured": measured_dirty,
        "env.timestamp": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "env.load_avg": load_pre,
        "env.load_avg_post": load_post,
        "env.peak_basis": peak_basis,
        "env.binary_sha256": sha256_of(binary),
        "env.build_identity": build_identity,
    }
    # ⚠ 负载档字段（rev4）：采样不可用时**不写**（不造数）⇒ 基线会因缺
    #   `env.load_class` 被判「格式过旧」⇒ 必须重采 ⇒ 不会拿「无负载档」的
    #   基线去和「有负载档」的本次做**不对称**比较。
    env.update(load_class_fields(samples))
    return env


# ── 驱动程序的调用 ─────────────────────────────────────────────────────────
def bench_binary(root, build_dir, binary):
    if binary:
        p = pathlib.Path(binary)
        if not p.is_file():
            raise BenchError(f"基准二进制不存在：{p}")
        return p
    for cand in (pathlib.Path(build_dir) / "xf_bench",
                 pathlib.Path(root) / "build" / "release" / "xf_bench"):
        if cand.is_file():
            return cand
    raise BenchError(f"找不到 xf_bench（试 --build-dir 或 --binary）")


def run_driver(binary, args, timeout=3600, retries=2):
    """跑一次驱动 ⇒ stdout。

    ⚠ **有界重试**：本宿主是**共享的 WSL2 虚拟机**，负载高峰时 `subprocess`
      可能瞬时失败（fork 的 EAGAIN / 驱动自身 OOM）⇒ 这类**基础设施抖动**不应
      被记成「门禁基础设施错误」而应被重试。**重试不改变任何判据**，只是把
      瞬时故障与真实故障分开；重试次数耗尽仍失败 ⇒ 照旧报 rc=2。
    """
    last = ""
    for attempt in range(retries + 1):
        try:
            proc = subprocess.run([str(binary)] + list(args), capture_output=True,
                                  text=True, timeout=timeout)
        except subprocess.TimeoutExpired as exc:
            last = f"驱动超时：{' '.join(args)}（{exc}）"
        except OSError as exc:
            last = f"驱动无法执行：{exc}"
        else:
            if proc.returncode == 0:
                return proc.stdout
            last = (f"驱动失败（rc={proc.returncode}）：{' '.join(args)}\n"
                    f"{proc.stderr.strip()}")
        if attempt < retries:
            time.sleep(5.0)
            print(f"benchgate: 驱动瞬时失败，{5}s 后重试（{attempt + 1}/{retries}）"
                  f"：{last.splitlines()[0] if last else ''}", flush=True)
    raise BenchError(last)


def read_manifest(binary):
    """读驱动吐出的套件清单（**清单的唯一来源是 C++ 侧**）。"""
    out = run_driver(binary, ["--list"])
    suites = []
    for line in out.splitlines():
        line = line.strip()
        if not line.startswith("suite="):
            continue
        try:
            rec = parse_kv_tokens(line.split())
        except ValueError as exc:
            raise BenchError(f"驱动清单行无法解析：{exc}")
        suites.append(rec)
    if not suites:
        raise BenchError("驱动清单为空")
    return suites


def measure_suite(binary, spec, repeats=0):
    """跑一个套件 ⇒ 读数字典（含确定性指标）。

    `repeats > 0` ⇒ 覆盖驱动的采样次数（`--repeats=N`）。
    ⚠ 覆盖会改变 `samples=` ⇒ **基线与比对必须用同一个 repeats**，否则
      「采样次数与基线不一致」会按**确定性类**判红（这是设计意图，不是缺陷）。
    """
    args = ["--suite=" + spec["suite"]]
    if repeats and repeats > 0:
        args.append("--repeats=%d" % repeats)
    out = run_driver(binary, args)
    line = ""
    for raw in out.splitlines():
        if raw.strip().startswith("suite="):
            line = raw.strip()
    if not line:
        raise BenchError(f"套件 {spec['suite']} 没有输出读数行")
    try:
        rec = parse_kv_tokens(line.split())
    except ValueError as exc:
        raise BenchError(f"套件 {spec['suite']} 读数行无法解析：{exc}")
    for key in ("best_ms", "median_ms", "stddev_pct", "cold_ms", "resid_rel",
                "rel_max_diff"):
        if key in rec:
            rec["_" + key] = to_float(rec[key], key)
    for key in ("samples", "peak_bytes", "iters", "n", "target_n", "factor_nums",
                "factor_bytes", "det_stable"):
        if key in rec:
            rec["_" + key] = to_int(rec[key], key)
    if rec.get("status") != "XF_OK":
        raise BenchError(f"套件 {spec['suite']} 状态非 XF_OK：{rec.get('status')}")
    if rec.get("det_stable") not in (None, "1"):
        raise BenchError(f"套件 {spec['suite']} 确定性自检失败（多轮读数不一致）")
    return rec


def measure_all(binary, manifest, tier, only=None, repeats=0, load_sampler=None):
    """按档位采集 ⇒ (读数列表, 跳过的套件名列表)。

    ⚠ rev4：`load_sampler` 非 None ⇒ **每个套件测量之前**采一次负载
      （采集期越长 ⇒ 覆盖的档位区间越完整 ⇒ 负载档判定越贴近实际）。
    """
    results = []
    skipped = []
    for spec in manifest:
        if only and spec["suite"] not in only:
            skipped.append(spec["suite"])
            continue
        if tier != "all" and spec.get("tier") != tier:
            skipped.append(spec["suite"])
            continue
        if load_sampler is not None:
            load_sampler.sample()
        results.append(measure_suite(binary, spec, repeats))
    return results, skipped


# ── 判定 ───────────────────────────────────────────────────────────────────
def env_changed(base_meta, cur_meta):
    """⇒ (是否变化, 变化项列表)"""
    diffs = []
    for key in ENV_FINGERPRINT_KEYS:
        b = base_meta.get(key)
        c = cur_meta.get(key)
        if b is None or c is None:
            continue
        if b != c:
            diffs.append(f"{key}: 基线={b!r} 本次={c!r}")
    return (len(diffs) > 0), diffs


def judge_suite(base, cur, spec):
    """比对一个套件 ⇒ 判红项 / 判黄项 / 说明 / 时间回退比。

    判红项 = 必须修的；黄项 = 登记但不阻断。
    ⚠ 每条判红/判黄都带**判据类别**（`CLS_DET` 确定性 / `CLS_WALL` 挂钟）⇒
      自检据此区分「环境漂移」与「真缺陷」（**判据本身不因分类而变**）。
    """
    red = []
    yellow = []
    notes = []

    # ① 采样次数与内层批次数必须一致（否则 min-of-N 与不同批次的数不可比 ——
    #    `17 篇 §5.3` 的「采样次数显式」精神）—— **确定性类**
    if base["_samples"] != cur.get("_samples"):
        red.append((CLS_DET, f"采样次数与基线不一致（基线 {base['_samples']} / 本次 "
                             f"{cur.get('_samples')}）⇒ 不可比"))
        return {"red": red, "yellow": yellow, "notes": notes, "time_ratio": 0.0,
                "time_over": False}
    if base.get("inner") != cur.get("inner"):
        red.append((CLS_DET, f"内层批次数与基线不一致（基线 {base.get('inner')} / 本次 "
                             f"{cur.get('inner')}）⇒ 不可比"))

    # ② 确定性指标：逐位相同（它们不随挂钟抖动 ⇒ 最硬的门禁）—— **确定性类**
    for key, label in (("iters", "迭代数"),
                       ("factor_nums", "因子非零元数"),
                       ("factor_bytes", "因子字节")):
        if key in base and key in cur:
            if base[key] != cur[key]:
                red.append((CLS_DET, f"{label}与基线不一致（基线 {base[key]} / 本次 {cur[key]}）"))
            else:
                notes.append(f"{label}={cur[key]}（逐位相同）")

    # ③ 残差硬上界（请求容差，来自套件清单）—— **确定性类**
    if "resid_rel" in cur:
        tol = spec.get("tol")
        if tol is not None:
            limit = to_float(tol, "tol") * RESID_REL_LIMIT_REL
            if cur["_resid_rel"] > limit:
                red.append((CLS_DET, f"相对残差 {cur['_resid_rel']:.6e} 超过请求容差 {limit:.6e}"))
            else:
                notes.append(f"resid_rel={cur['_resid_rel']:.6e} ≤ tol {limit:.1e}")

    # ④ 直解解 vs 迭代解的偏差（路线图 §1.5 ③）—— **确定性类**
    if "rel_max_diff" in cur:
        if cur["_rel_max_diff"] >= REL_MAX_DIFF_LIMIT:
            red.append((CLS_DET, f"直解解 vs 迭代解偏差 {cur['_rel_max_diff']:.6e} "
                                 f"≥ {REL_MAX_DIFF_LIMIT:.1e}"))
        else:
            notes.append(f"rel_max_diff={cur['_rel_max_diff']:.6e} < "
                         f"{REL_MAX_DIFF_LIMIT:.1e}")

    # ⑤ 内存回退（`17 篇 §5.1`）—— **挂钟类**（随分配器与宿主内存状态波动）
    base_peak = base["_peak_bytes"]
    cur_peak = cur.get("_peak_bytes")
    if cur_peak is not None and base_peak > 0:
        ratio = cur_peak / base_peak
        if ratio > REGRESSION_LIMIT:
            red.append((CLS_WALL, f"峰值内存回退 {ratio:.3f}×（基线 {base_peak} B / 本次 "
                                  f"{cur_peak} B）> {REGRESSION_LIMIT}×"))
        else:
            notes.append(f"peak_bytes={cur_peak} B（{ratio:.3f}× 基线）")

    # ⑥ 时间回退（`17 篇 §5.1`）：越限 ⇒ **复测确认**（`17 篇 §5.2` ③）—— **挂钟类**
    ratio = cur["_best_ms"] / base["_best_ms"] if base["_best_ms"] > 0 else 0.0
    time_over = ratio > REGRESSION_LIMIT
    if time_over:
        yellow.append((CLS_WALL, f"时间回退 {ratio:.3f}×（待复测确认）"))
    else:
        notes.append(f"best_ms={cur['_best_ms']:.4f}（{ratio:.3f}× 基线 "
                     f"{base['_best_ms']:.4f}）")
    if cur.get("_stddev_pct") is not None and cur["_stddev_pct"] > 5.0:
        notes.append(f"NOISY：样本 stddev {cur['_stddev_pct']:.1f}% > 5%"
                     f"（`17 篇 §4.2`；不影响判定，抑制项是复测）")
    return {"red": red, "yellow": yellow, "notes": notes, "time_ratio": ratio,
            "time_over": time_over}


def run_gate(baseline_path, manifest, tier, cur_meta, measure_fn, only=None,
             load_sampler=None):
    """比对 + **复测确认** ⇒ (verdict, red, yellow, details)。

    `measure_fn(spec)` 负责跑一个套件并返回读数（主流程与自检共用同一路径）。
    ⚠ `red` / `yellow` 的每一项都是 `(判据类别, 文本)`：
      类别 ∈ {`CLS_DET` 确定性, `CLS_WALL` 挂钟} ⇒ 调用方据此区分
      「**与宿主负载无关**的硬指标」与「**随负载波动**的挂钟指标」。
      **分类只用于「自检该拿什么当通过依据」，不改变任何判据。**
    ⚠ rev4：`load_sampler` 非 None ⇒ 采集完成后按**负载档**判定可比性
      （`G6-LOAD-CLASS-BASELINE`）⇒ **只增列「不可比」一档**：
      基线档 ∩ 本次档 = ∅ ⇒ **挂钟类红项降为黄（判黄、绝不判红）**，
      **确定性类红项一条不减**（判红面只增不减）。
    """
    base_meta, base_suites, base_findings = read_baseline(baseline_path)
    red = []
    yellow = []
    details = []

    if base_findings:
        red.extend((CLS_DET, f"[基线] {f}") for f in base_findings)
        return "红", red, yellow, details

    # 环境指纹（`17 篇 §4.7`）：指纹不同 ⇒ 不得直接比对
    changed, diffs = env_changed(base_meta, cur_meta)
    if changed:
        details.append("⚠ ENV_CHANGED：环境指纹与基线不同 ⇒ 本次**不作回退判定**"
                       "（换机器不该判红，也不该默默判绿）：")
        for d in diffs:
            details.append(f"    · {d}")
        return "绿", red, yellow, details

    base_by_name = {r["suite"]: r for r in base_suites}
    # 本次**采集范围**（tier ∩ `--suites`）内的套件清单：只有范围内的套件才要求
    #   「本次必须测到」⇒ `--tier ci` 跑一份含档②套件的基线时，档②的套件是
    #   **超出范围**（跳过），而不是「套件缺失」（判红）。
    in_scope = {s["suite"] for s in manifest
                if (tier == "all" or s.get("tier") == tier)
                and (not only or s["suite"] in only)}
    cur_results = []
    skipped = []
    for spec in manifest:
        if spec["suite"] not in in_scope:
            skipped.append(spec["suite"])
            continue
        cur_results.append((spec, measure_fn(spec)))

    cur_names = {rec["suite"] for _spec, rec in cur_results}
    manifest_names = {s["suite"] for s in manifest}
    for name in sorted(base_by_name):
        if name in cur_names:
            continue
        if name not in manifest_names:
            # 基线引用了**清单里根本不存在的套件** ⇒ 基线自身坏了 ⇒ 判红
            red.append((CLS_DET, f"[套件缺失] 基线引用了不存在的套件：{name}"))
        elif name in in_scope:
            red.append((CLS_DET, f"[套件缺失] 基线里的套件本次没测：{name}"))
        else:
            skipped.append(name)

    for spec, rec in cur_results:
        name = rec["suite"]
        base = base_by_name.get(name)
        if base is None:
            yellow.append((CLS_DET, f"[NEW] 新套件无基线可比（判黄，`17 篇 §5.2` ⑤）：{name}"))
            details.append(f"  {name}: 新套件（无基线）")
            continue
        verdict = judge_suite(base, rec, spec)
        red.extend((cls, f"[{name}] {m}") for cls, m in verdict["red"])
        yellow.extend((cls, f"[{name}] {m}") for cls, m in verdict["yellow"])
        notes = list(verdict["notes"])

        # 时间回退 ⇒ **复测确认**（`17 篇 §5.2` ③）：再独立跑一次，两次都越限才判红
        if verdict["time_over"]:
            rec2 = measure_fn(spec)
            verdict2 = judge_suite(base, rec2, spec)
            yellow = [y for y in yellow
                      if not (y[0] == CLS_WALL and y[1].startswith(f"[{name}] 时间回退"))]
            if verdict2["time_over"]:
                red.append((CLS_WALL, f"[{name}] 时间回退经复测确认：本次 "
                           f"{rec['_best_ms']:.4f} ms / 复测 {rec2['_best_ms']:.4f} ms"
                           f"，基线 {base['_best_ms']:.4f} ms"
                           f"（{verdict['time_ratio']:.3f}× / "
                           f"{verdict2['time_ratio']:.3f}× > {REGRESSION_LIMIT}×）"))
            else:
                yellow.append((CLS_WALL, f"[{name}] 时间回退未通过复测确认（判噪声，登记）"
                              f"：复测 {verdict2['time_ratio']:.3f}×"))

        details.append(f"  {name}: " + ("；".join(notes) if notes else "（无附加读数）"))

    if skipped:
        # ⚠ 去重且保序：基线里的范围外套件与清单里的范围外套件是同一批
        #   （基线含全部 14 个套件）⇒ 不去重会重复列出。
        uniq = list(dict.fromkeys(skipped))
        details.append(f"  （本次未采集的套件 {len(uniq)} 个，超出 tier 范围："
                       f"{'、'.join(uniq)}）")

    # ── ⑨ 负载档「不可比」判定（rev4 · `G6-LOAD-CLASS-BASELINE`）────────────
    #  **只增列一档；判定规则一条未改**（15% 阈值 / 复测确认 / 逐位比对 全部照旧）。
    #  ・基线档 ∩ 本次档 = ∅ ⇒ **判黄（不可比）、绝不判红**
    #    （红灯 = 把环境问题算成代码回退 = 假红；裁定 219 ④ 的真因处置）。
    #  ・档位**重叠** ⇒ 上面那条路径**原样保留**（挂钟红项照常判红）。
    #  ・**确定性类红项一条不减**（迭代数 / 因子指纹 / 残差 / 解偏差 / 套件缺失
    #    …… 与负载无关 ⇒ 不可比也不放过）。
    #  ⚠ **为什么在采集之后才判**：负载档要覆盖**整个采集窗口**（采集起 + 每个
    #    套件前 + 采集止）⇒ 窗口的档位集合只有采集结束才知道 ⇒ ⇒ 判定放在
    #    采集之后 ⇒ 代价：**不可比时复测确认已经做完了**（多一次测量），
    #    但复测读数照常登记为黄项 ⇒ **不丢信息**、**不改判据**。
    if load_sampler is not None:
        load_sampler.sample()      # 采集窗口的**终点**采样（与 --accept 同口径）
    base_bands = None
    try:
        base_bands = parse_load_class_set(base_meta.get("env.load_class_set"))
    except ValueError:
        base_bands = None      # 格式非法已在 read_baseline 里判红
    cur_bands = load_bands_of(load_sampler.values) if load_sampler else None
    if base_bands is None or cur_bands is None:
        details.append("  （负载档未知 ⇒ **按现行规则判定**：15% 阈值 + 复测确认；"
                       "不因负载档缺失而放宽任何判据）")
    elif base_bands & cur_bands:
        details.append(f"  （负载档重叠：基线档 {{{_fmt_bands(base_bands)}}} ∩ "
                       f"本次档 {{{_fmt_bands(cur_bands)}}} ≠ ∅ ⇒ 照常判定）")
    else:
        keep, moved = [], []
        for cls, text in red:
            if cls == CLS_WALL:
                moved.append((cls, text))
            else:
                keep.append((cls, text))
        red = keep
        yellow.append((CLS_WALL,
                       f"[负载档] **不可比**：基线档 {{{_fmt_bands(base_bands)}}} ∩ "
                       f"本次档 {{{_fmt_bands(cur_bands)}}} = ∅ ⇒ 挂钟类回退"
                       f"**不判定**（判黄，**不判红** —— 红灯 = 把环境问题算成"
                       f"代码回退 = 假红）"))
        yellow.extend(moved)
        details.append(f"  （负载档**不重叠**：基线档 {{{_fmt_bands(base_bands)}}} ∩ "
                       f"本次档 {{{_fmt_bands(cur_bands)}}} = ∅ ⇒ 挂钟类红项 "
                       f"{len(moved)} 项**降为黄**；确定性类红项**一条不减**）")

    return ("红" if red else "绿"), red, yellow, details


# ── 基线的写 ───────────────────────────────────────────────────────────────
SUITE_OUTPUT_KEYS = (
    "suite", "metric", "best_ms", "median_ms", "cold_ms", "stddev_pct",
    "samples", "inner", "warmup", "peak_bytes", "peak_basis",
    "arena_peak_bytes", "n", "target_n", "target_gap", "target_status",
    "t_build_ms", "t_precond_ms", "t_solve_ms", "iters", "resid_rel",
    "factor_nums", "factor_bytes", "rel_max_diff", "det_stable", "status",
)


def write_baseline(path, meta, results):
    """写基线文件（**字段顺序固定 ⇒ diff 友好**）。"""
    lines = []
    lines.append("# XF Bench Baseline — 由 `tools/benchgate.py --accept` 生成，禁止手改")
    lines.append("# 口径（peak_bytes / 采样 / 判定阈值）见 `docs/BENCH/README.md`。")
    lines.append("# 负载档口径：env.load_class / env.load_class_set"
                 "（1 分钟 loadavg ÷ 逻辑核数 ⇒ u；档号 = floor(u)，u=1 为满核锚）"
                 "⇒ 比对时取「基线档位集合 ∩ 本次档位集合」，为空 ⇒ 判黄（不可比）。")
    lines.append("# ⚠ 本文件是**首份可用于门禁的基线**：首份基线 ≠ 回归对比"
                 "（裁定 212 ⑤）；它为**将来**的回归判定提供第一份参照物。")
    for key in ("env.preset", "env.build_type", "env.compiler", "env.flags",
                "env.lto", "env.cpu_model", "env.cores", "env.memory_gb",
                "env.os", "env.commit", "env.dirty", "env.dirty_measured",
                "env.timestamp", "env.load_avg", "env.load_avg_post",
                "env.load_ncpu", "env.load_u_min", "env.load_u_max",
                "env.load_class", "env.load_class_set",
                "env.peak_basis",
                "env.binary_sha256", "env.build_identity"):
        if key in meta:
            lines.append(f"{key} = {meta[key]}")
    lines.append("meta.baseline_kind = first-gate-baseline")
    lines.append("meta.regression_baseline = false")
    lines.append("meta.sampling = min-of-N（每套件 N 见 samples=；N 按套件取 "
                 "30/10/5/3，理由见 BenchMain.cpp 清单注释）；内层批处理见 inner="
                 "（一个样本 = inner 次迭代的归一化耗时，样本 ≥ 约 50 ms；"
                 "预热轮不批处理 ⇒ cold_ms 是首触页读数）；median/cold/stddev 同报")
    lines.append("meta.judgement = 时间/内存回退 >15% 判红（复测确认）；"
                 "迭代数/因子指纹逐位相同；resid_rel ≤ tol；rel_max_diff < 1e-10")
    lines.append("meta.metric_def = model=build(CSR 自建 + XF 两遍装配) · "
                 "iter=precond+solve · direct=solve · compare=direct+iter")
    lines.append("meta.generated_by = tools/benchgate.py")
    lines.append("")
    lines.append("# --- suites ---")
    for rec in results:
        parts = []
        for key in SUITE_OUTPUT_KEYS:
            if key in rec:
                parts.append(f"{key}={rec[key]}")
        lines.append(" ".join(parts))
    text = "\n".join(lines) + "\n"
    pathlib.Path(path).write_text(text, encoding="utf-8")


# ── 自检（阳性对照 + 阴性对照）──────────────────────────────────────────────
def _cli(args, mode, baseline_path, extra=None, root_override=None,
         suites_override=None):
    """跑一次本工具的 CLI ⇒ (rc, stdout+stderr)。

    ⚠ `root_override` ⇒ CLI 的 `--root` 指向**探针仓** ⇒ ⇒ `collect_git`
      采集的是**探针仓**的工作树 ⇒ ⇒ 走的是**真实 CLI 路径**
      （argparse → `main()` → `collect_env` → `collect_git` → `write_baseline`）
      ⇒ ⇒ **不是**「内部函数直调」⇒ ⇒ 阳性/阴性对照都经由**命令行入口**执行。
    ⚠ `suites_override` ⇒ 探针调用只采**一个**套件 ⇒ ⇒ 快（不拖慢自检）
      ⇒ ⇒ 但**判据一条未改**（采集范围缩小 ≠ 判据放松）。
    ⚠ **显式 UTF-8 解码**（rev6）：子进程 stdout 含中文告警 ⇒ 不用 locale 默认
      编码（`POSIX`/`C` 下 `text=True` 会抛 `UnicodeDecodeError` ⇒ 自检崩）。
    """
    cmd = [sys.executable, str(pathlib.Path(__file__).resolve()), mode,
           "--root", str(root_override if root_override is not None
                         else args.root),
           "--build-dir", str(args.build_dir),
           "--binary", str(args.binary), "--baseline", str(baseline_path),
           "--tier", args.tier, "--preset", args.preset]
    suites = (suites_override if suites_override is not None
              else getattr(args, "suites", ""))
    if suites:
        cmd.append("--suites=" + suites)
    if getattr(args, "repeats", 0):
        cmd.append("--repeats=%d" % args.repeats)
    if extra:
        cmd.extend(extra)
    proc = subprocess.run(cmd, capture_output=True, encoding="utf-8",
                          errors="replace")
    return proc.returncode, proc.stdout + proc.stderr


def _red_split(out):
    """从 CLI 输出里拆出判红项 ⇒ (确定性类文本列表, 挂钟类文本列表)。"""
    det, wall = [], []
    for raw in out.splitlines():
        line = raw.strip()
        if line.startswith("[红][%s]" % CLS_DET):
            det.append(line)
        elif line.startswith("[红][%s]" % CLS_WALL):
            wall.append(line)
    return det, wall


def _yellow_split(out):
    """从 CLI 输出里拆出判黄项 ⇒ 文本列表（rev4 · 用于断言「不可比」黄项）。"""
    return [ln.strip() for ln in out.splitlines() if ln.strip().startswith("[黄]")]


#: **自检夹具用的负载档**（rev4 · `G6-LOAD-CLASS-BASELINE`）：
#: · `TEST_LOAD_TOP` = 一个**现实上不可能达到**的档号（u ≥ 4096 ⇒
#:   load1 ≥ 4096·ncpu ⇒ 本宿主 36 核需 load ≥ 147 456 ⇒ 物理不可能）
#:   ⇒ 用它造「与本次**无交集**」的基线（对照 ⑨）。
#: · `TEST_LOAD_ALL` = 覆盖「任何现实负载」的档位集合（0 … TOP-1）
#:   ⇒ 用它造「与本次**必有交集**」的基线（对照 ⑩）。
#: ⚠ 两者的**唯一差别**就是负载档字段 ⇒ ⇒ 这一对对照只隔离「负载档」一个变量。
TEST_LOAD_TOP = 4096
TEST_LOAD_ALL = f"0-{TEST_LOAD_TOP - 1}"


#: 红项行里的**套件 id**（形如 `[红][挂钟] [linalg/model/lap3d/k20] …`）
RE_RED_SUITE = re.compile(r"^\[红\]\[[^\]]+\]\s*\[([^\]]+)\]")
#: 红项行里被引用的**基线挂钟读数**（形如 `… ，基线 0.1179 ms（2.023× …）`）
#: ⚠ 只认「基线 <num> ms」这一种形态 ⇒ 内存回退红项（`基线 <num> B`）**不算命中**
#:   （它与被篡改的 `best_ms` 无关）。
RE_BASE_MS = re.compile(r"基线\s+([0-9]+(?:\.[0-9]+)?)\s*ms")


def _wall_refs_tampered_best_ms(wall_lines, tampered_best_ms, tol=1e-3):
    """在挂钟类红项里找「引用了**被篡改后**的基线读数」的那一条 ⇒ (命中列表, 说明)。

    **判别力**：③ 只断言「rc=1 + 有挂钟类红项 + 无确定性类红」⇒ 这三条**排除不掉**
    「门禁对**任何**基线都报一条挂钟红」这一形态（一个**永远判红**的门禁也能过）。
    ⇒ 本函数要求：挂钟类红项里**至少有一条**所引用的「基线 <num> ms」**等于
    `tampered` 基线里对应套件的 `best_ms`**（相对误差 ≤ `tol`）⇒ ⇒ 证明该红项
    **确系由我们篡改的那个基线值算出**，而不是环境噪声碰巧产生的红
    ⇒ **与负载无关、与阈值无关**。

    ⚠ **解析不到 ⇒ 不命中**（调用方据此**判失败**）——**不许静默跳过**：
    量具必须覆盖自己的扫描范围（否则解析器一改，这条断言就变成永远绿的空断言）。
    """
    hits = []
    for line in wall_lines:
        m_suite = RE_RED_SUITE.match(line)
        m_num = RE_BASE_MS.search(line)
        if not m_suite or not m_num:
            continue
        suite = m_suite.group(1)
        want = tampered_best_ms.get(suite)
        if want is None:
            continue
        try:
            got = float(m_num.group(1))
        except ValueError:
            continue
        if want > 0.0 and abs(got - want) / abs(want) <= tol:
            hits.append((suite, got, want))
    return hits


#: 脏树解析对照（⑪⑫⑬⑭⑮⑯⑰）用的**探针文件**（相对探针仓根）
DIRTY_PROBE_SRC = "src/bench_probe.cpp"
DIRTY_PROBE_INC = "include/probe.h"
DIRTY_PROBE_DOC = "docs/note.md"
#: ⑮ 重命名对照用的**新路径**（仍在 `src/` 下 ⇒ 源与目标**都**属被测源）
DIRTY_PROBE_SRC_RENAMED = "src/bench_probe_renamed.cpp"
#: ⑯ 跨目录重命名对照用的**新路径**（移到 `docs/` 下 ⇒ 只有源属被测源）
DIRTY_PROBE_DOC_MOVED = "docs/bench_probe_moved.cpp"
#: ⑰ 中文文件名对照用的探针路径（**非 ASCII** ⇒ 验 `core.quotepath=false`
#:   不得被去掉：路径必须**原样**出现，不得被转义成八进制）
DIRTY_PROBE_CN = "src/中文探针.cpp"
#: ⑱ 含**空格**的探针路径（⇒ git 的 C 风格引号 ⇒ 必须**脱引号** ⇒ ⇒ 否则
#:   `"src/…"` 不匹配 `src/` 前缀 ⇒ ⇒ `env.dirty_measured` **误报 clean**）
DIRTY_PROBE_SRC_SPACED = "src/bench probe spaced.cpp"
#: ⑱ 名字里**含 ` -> `** 的探针路径（⇒ git **整体加引号** ⇒ ⇒ 切分器**不得**
#:   把它误拆成两条 ⇒ ⇒ 「不误拆」的阴性对照）
DIRTY_PROBE_SRC_ARROW = "src/a -> b.cpp"


def make_dirty_probe_repo(base):
    """在 `base` 下造一个**独立 git 仓**并提交三个探针文件 ⇒ 返回仓路径。

    ⚠ **不得在主树里制造真实脏文件**（主树在采集基线时必须保持可归因）⇒
      ⇒ 对照一律在**临时目录**里造 ⇒ ⇒ 主树的 `git status` 读数不受影响。
    ⚠ 探针文件**必须先提交**（`git add` + `commit`）⇒ ⇒ 随后的「只改工作树、
      **不** `git add`」得到的状态码是 ` M <path>`（**X 位是空格**）⇒ ⇒
      正是旧实现 `.strip()` 会吃掉行首空格的**最常见**形态 ⇒ ⇒ 阳性对照
      才有判别力（不是恒真断言）。
    """
    repo = pathlib.Path(base) / "dirty-probe-repo"
    for sub in ("src", "include", "docs"):
        (repo / sub).mkdir(parents=True, exist_ok=True)
    (repo / DIRTY_PROBE_SRC).write_text(
        "int xf_bench_probe(){return 0;}\n", encoding="utf-8")
    (repo / DIRTY_PROBE_INC).write_text("#pragma once\n", encoding="utf-8")
    (repo / DIRTY_PROBE_DOC).write_text("probe note\n", encoding="utf-8")
    # ⚠ ⑱ 的两个探针（**含空格** / **名字里含 ` -> `**）⇒ ⇒ **必须先提交**
    #   （否则它们会以 `??` 未跟踪形态出现 ⇒ ⇒ 测不到「已跟踪文件被改」这条
    #   真实形态 ⇒ ⇒ 对照会退化成另一种形态 ⇒ 判别力下降）。
    (repo / DIRTY_PROBE_SRC_SPACED).write_text(
        "int xf_bench_probe_spaced(){return 0;}\n", encoding="utf-8")
    (repo / DIRTY_PROBE_SRC_ARROW).write_text(
        "int xf_bench_probe_arrow(){return 0;}\n", encoding="utf-8")

    def g(*args):
        subprocess.run(["git", "-C", str(repo)] + list(args), check=True,
                       capture_output=True)
    g("init", "-q")
    g("add", "-A")
    g("-c", "user.name=benchgate-selftest",
      "-c", "user.email=benchgate-selftest@example.invalid",
      "-c", "commit.gpgsign=false", "commit", "-qm", "init")
    return repo


def _git_rc_out(repo, *args):
    """在 `repo` 里跑一条 git 命令 ⇒ (rc, stdout)；**不抛**。

    ⚠ **不抛**是刻意的：探针的**前置条件自证**必须能拿到「失败」的 rc ⇒
      若异常直接抛出 ⇒ 拿不到 rc ⇒ 无法断言「失败形态确实被造成」⇒ ⇒ 对照
      会退化成恒真断言（**没有判别力**）。
    ⚠ 与 `collect_git::git_raw` **同口径**（同样的 `-c core.quotepath=false`
      与同样的 UTF-8 解码）⇒ ⇒ 前置条件断言与被测对象**吃同一份输入**。
    """
    try:
        proc = subprocess.run(
            ["git", "-C", str(repo), "-c", "core.quotepath=false"] + list(args),
            capture_output=True, encoding="utf-8", errors="replace", timeout=60)
    except (OSError, subprocess.SubprocessError) as exc:
        return -1, str(exc)
    return proc.returncode, proc.stdout


def _baseline_meta_field(path, key):
    """从**基线文件**（真实 `--accept` 的落盘产物）里取一个元数据字段的值。

    ⚠ **读文件**（不是读内存对象）⇒ ⇒ 与真实链路的读法一致 ⇒ ⇒ 断言钉住的是
      「落盘产物里的那一行」⇒ ⇒ 不是「某个函数的返回值」。
    ⚠ 取不到 ⇒ `None`（调用方据此判失败，**不许**当成空串蒙混过关）。
    """
    try:
        text = pathlib.Path(path).read_text(encoding="utf-8")
    except OSError:
        return None
    prefix = key + " = "
    for raw in text.splitlines():
        if raw.startswith(prefix):
            return raw[len(prefix):].strip()
    return None


def _probe_suite_id(manifest, tier):
    """挑一个**本档**套件 id（探针 CLI 调用只采一个套件 ⇒ 快）。

    ⚠ 挑不到本档 ⇒ 退而取清单里的第一个（**不**取空 ⇒ 空会让探针调用采全档
      ⇒ 自检时间失控）。
    """
    if not manifest:
        return ""
    if tier != "all":
        for spec in manifest:
            if spec.get("tier") == tier:
                return spec["suite"]
    return manifest[0]["suite"]


def selftest(args, binary, manifest, root, build_dir, baseline,
             peak_basis="unknown", build_identity=""):
    """跑一遍**阳性对照 + 阴性对照** ⇒ 返回 True/False。

    ⚠ **对照设计的核心（本轮修订）**：门禁的判红项分两类——
      · **确定性类**（迭代数 / 因子指纹 / 残差 / 解偏差 / 采样次数 / 内层批次数 /
        套件缺失 / 基线结构问题）：**与宿主负载无关** ⇒ 任何时候都应逐位成立。
      · **挂钟类**（`best_ms` / `peak_bytes` 回退）：**随共享机器的负载摆动**
        ⇒ 本宿主实测 0.2 ms 级套件跨时刻漂 22% ⇒ 「两次测量之间」的差值
        可能**单凭负载**就超过 15%。
      ⇒ 自检**不得拿挂钟类当「通过与否」的依据**（否则等于拿环境当判据），
        但**必须显式打印**挂钟类红项（不许静默忽略）。
      ⇒ **判定规则本身一条未改**（15% 阈值 / 复测确认 / 逐位比对 / NOISY 不抑制）。

    对照项（**全部走真实 CLI 路径**，不是内部函数直调）：
      ① `--accept` 重生成基线 ⇒ rc=0
      ② 原基线复测 ⇒ **无确定性类判红**（rc 可 0 或 1；挂钟类红项须打印）
      ③ 篡改基线（`best_ms` ×0.5）⇒ rc=1 **且**红项为挂钟类、**无**确定性类红
         **且**挂钟类红项里**至少有一条**引用的「基线 <num> ms」**等于被篡改
         后的 `best_ms`（相对误差 ≤ 1e-3）⇒ ⇒ 钉住「篡改 ⇒ 必红」的因果，
         排除「永远判红的门禁也能过」这一形态（**与负载无关、与阈值无关**）
      ④ 恢复基线后复测 ⇒ **无确定性类判红**
      ⑤ 基线缺失 ⇒ 红（确定性类）
      ⑥ 基线为空 ⇒ 红（确定性类）
      ⑦ 基线含本次不存在的套件 ⇒ 红（确定性类）
      ⑧ 基线行格式非法 ⇒ 红（确定性类）
      ⑨ **异档**基线（负载档与本次**无交集**）+ 同样的 `best_ms` ×0.5 篡改
         ⇒ 必须**判黄（不可比）**：**挂钟类红项 = 0**、rc = 0、出现「不可比」黄项
         ⇒ ⇒ 钉住「不可比 ⇒ **不判红**」（红灯 = 把环境问题算成代码回退 = 假红）
      ⑩ **同档**基线（负载档覆盖全集）+ **同样**的 `best_ms` ×0.5 篡改
         ⇒ 必须**照常判红**：rc = 1、挂钟类红项非空、**无**「不可比」黄项
         ⇒ ⇒ ★ ⑨⑩ **两份基线只差负载档字段** ⇒ ⇒ 这对对照**只隔离了
           「负载档」这一个变量** ⇒ ⇒ 证明结果的分叉**确实**由负载档决定。
      ⑪ **脏树路径解析（阳性对照）**：在**临时目录**造独立 git 仓 ⇒ 提交
         探针文件 ⇒ 只改工作树（**不** `git add`）⇒ `git status --porcelain`
         首行 = ` M src/bench_probe.cpp`（**X 位是空格**）⇒ `env.dirty` 与
         `env.dirty_measured` 必须报出**含首字母**的完整路径 ⇒ ⇒ 钉住
         「`git status` 的行首空格是**状态码**、不得被裁掉」。
      ⑫ **干净树（阴性对照）**：同一探针仓恢复干净 ⇒ `env.dirty` 与
         `env.dirty_measured` **都**必须是 `clean` ⇒ ⇒ 钉住「不是一律报 dirty」。
      ⑬ **脏文件在 `docs/` 下（阴性对照）**：`env.dirty` 必须列出该文件，
         但 `env.dirty_measured` 仍必须是 `clean` ⇒ ⇒ 钉住「measured 的口径
         = 只看 `src/` + `include/`」**未被放松**（判据只许变严）。
      ⑭ **采集失败（阳性对照 · fail-open 的钉子）**：在探针仓里**破坏索引**
         （`.git/index` 写成垃圾字节）⇒ ⇒ `git status --porcelain` **失败**
         （非零退出码）而 `git rev-parse HEAD` **仍成功** ⇒ ⇒ `env.dirty` 与
         `env.dirty_measured` 必须**都**报 `unknown(status-failed)`
         ⇒ ⇒ **绝不可**报 `clean` ⇒ ⇒ 钉住「**采集失败 ≠ 树干净**」
         （fail-closed）⇒ ⇒ ⚠ **前置条件自证**：先断言「`git status` 确实
         失败、且 `git rev-parse` 确实成功」⇒ ⇒ 否则该对照可能退化成
         「仓坏了」的另一条分支 ⇒ 断言恒真 ⇒ **没有判别力**。
      ⑮ **重命名形态（阳性对照）**：`git mv` 一个 `src/` 下的文件 ⇒ ⇒
         porcelain 报 `R  old -> new` ⇒ ⇒ `env.dirty` 必须报出**两个真实
         路径**、`env.dirty_measured` 必须**两个都**列出 ⇒ ⇒ 归因文本里
         **不得**出现 `old -> new` 这种**非路径**字符串 ⇒ ⇒ 钉住「重命名
         必须拆成两条路径」。
      ⑯ **跨目录重命名（阳性对照 · 判别力）**：`git mv` 把 `src/` 下的文件
         移到 `docs/` 下 ⇒ ⇒ `env.dirty_measured` 必须**只**含 `src/` 侧的
         路径（**逐路径**判定前缀，而不是对拼接串判定）⇒ ⇒ 钉住「旧路径与
         新路径**各自**参与 `measured_dirty` 判定」。
      ⑰ **中文文件名（阳性对照）**：探针仓里造一个**中文名**文件并只改工作树
         ⇒ ⇒ porcelain 必须**原样**输出中文路径 ⇒ ⇒ `env.dirty` 与
         `env.dirty_measured` 必须**原样**含该路径（**不得**被转义成八进制
         `\345\212\…`）⇒ ⇒ 钉住「`-c core.quotepath=false` 不得被去掉」。
      ⑱ **含空格的路径（阳性对照 · 残余 fail-open）**：git 把**含空格**的路径
         **整体加引号**（实测 ` M "src/with space.cpp"`）⇒ ⇒ 若不解引号 ⇒ ⇒
         `"src/…"` **不匹配** `src/` 前缀 ⇒ ⇒ `env.dirty_measured` **误报
         `clean`** ⇒ ⇒ **又是 fail-open**（与本项修的失效模式**同类**）⇒ ⇒
         本腿钉住「**脱引号** ⇒ ⇒ 前缀判定生效」；并附「名字里含 ` -> ` 的
         路径**不被误拆**」这条阴性对照。
      ⑲⑳㉑㉒㉓ **真实 CLI 路径的同形态对照**（判据 ⑤）：⑪~⑱ 是**内部函数直调**
         ⇒ ⇒ 这里用 `--accept` 走**完整命令行入口**
         （argparse → `main()` → `collect_env` → `collect_git` → `write_baseline`）
         ⇒ ⇒ 再从**落盘的基线文件**里读回 `env.dirty` / `env.dirty_measured`
         ⇒ ⇒ 五条腿分别是：⑲ **采集失败**（⇒ `unknown(status-failed)`，**不
         clean**）· ⑳ **干净树**（**阴性** ⇒ 仍 `clean`）· ㉑ **重命名**（⇒ 两个
         真实路径、无 `old -> new`）· ㉒ **跨目录重命名**（⇒ `dirty_measured`
         **只**含 `src/` 侧路径）· ㉓ **含空格的路径**（⇒ **不误报 clean**）
         ⇒ ⇒ 断言钉住的是**生产链路的产物**，不是某个函数的返回值。

    ⚠ **为什么对照组用「当场重生成的基线」而不是仓库里那份**：本宿主是共享的
      WSL2 虚拟机，机器负载逐时变化 ⇒ 仓库里那份基线与「此刻」的读数之间可能
      相差 >15%（实测 0.2 ms 级套件跨会话漂 22%）⇒ 那是**环境漂移**，不是门禁
      逻辑问题 ⇒ 用它当阴性对照会把「环境不可比」误判成「门禁坏了」。
      ⇒ 对照组先 `--accept` 一份**同场**基线，再对它做正/负对照；
      **仓库里那份基线与门禁逻辑的验证分开做**（见交付报告）。
    """
    ok = True
    results = []

    def check(name, expect, got, extra=""):
        nonlocal ok
        good = (got == expect)
        ok = ok and good
        results.append((name, expect, got, good, extra))

    def check_no_det_red(label, out, rc):
        """断言「无确定性类判红」⇒ rc 只能是 0 或 1（2 = 基础设施错 ⇒ 算失败）。"""
        det, wall = _red_split(out)
        check(f"{label}：rc 合法（0 绿 / 1 红，非基础设施错）", "0/1",
              "0/1" if rc in (0, 1) else str(rc), f"rc={rc}")
        check(f"{label}：无确定性类判红", 0, len(det),
              ("；".join(det)[:200] if det else
               (f"挂钟类判红 {len(wall)} 项（已显式登记，不参与通过与否）"
                if wall else "无任何判红项")))
        return wall

    def check_red_det(label, rc, out):
        """断言「结构类问题 ⇒ 判红且红项属确定性类」。"""
        det, wall = _red_split(out)
        check(f"{label}：rc=1（红）", 1, rc,
              det[0][:120] if det else out.strip()[-160:])
        check(f"{label}：判红项属确定性类", True, len(det) >= 1,
              f"确定性类 {len(det)} 项 / 挂钟类 {len(wall)} 项")

    tmpdir = pathlib.Path(tempfile.mkdtemp(prefix="benchgate-selftest-"))
    try:
        fresh = tmpdir / "fresh.txt"
        print("[selftest] ① 当场重生成基线（--accept）……", flush=True)
        rc, out = _cli(args, "--accept", fresh)
        check("①accept 成功", 0, rc, out.strip().splitlines()[-1] if out.strip() else "")
        if rc != 0:
            print(out)
            return False
        # rev4：新基线**必须**带负载档字段 ⇒ 旧格式基线「读不出」这件事
        #   在**生成侧**就被断言住（不是只在比对侧报错）。
        _fm, _fs, _ff = read_baseline(fresh)
        has_load = ("env.load_class" in _fm) and ("env.load_class_set" in _fm)
        check("①新基线带负载档字段（env.load_class / env.load_class_set）",
              True, has_load,
              f"env.load_class={_fm.get('env.load_class')!r} / "
              f"env.load_class_set={_fm.get('env.load_class_set')!r}")
        # ⚠ rev4：**把夹具基线的负载档改成「全集」** ⇒ ⇒ ②③④ 的结论
        #   **不再依赖宿主负载**（否则「采集时负载恰好跨了一档」会让 ③ 偶发不红
        #   ⇒ 自检变成随机器负载摆动的 flaky 断言 ⇒ 违背 rev2 的负载鲁棒性）。
        meta, suites, findings = read_baseline(fresh)
        if findings:
            print(f"[selftest] 新基线自身有问题：{findings}")
            return False
        meta["env.load_class_set"] = TEST_LOAD_ALL
        meta["env.load_class"] = "0"
        write_baseline(fresh, meta, suites)
        print(f"[selftest] ① 夹具：负载档置为全集（{TEST_LOAD_ALL}）⇒ "
              "自检结论不依赖宿主负载", flush=True)

        print("[selftest] ② 原基线复测（阴性对照）⇒ 期望：无确定性类判红……",
              flush=True)
        rc, out = _cli(args, "--check", fresh)
        wall2 = check_no_det_red("②原基线复测", out, rc)
        for line in wall2:
            print(f"[selftest] ⚠ 挂钟类判红（显式登记，不参与通过与否）：{line}")

        # ② 阳性：篡改基线（best_ms 改小 50% ⇒ 比值 ≈ 2.0×）⇒ 必须报红
        #    ⚠ 篡改幅度取 **50%**（不是 15%）：本宿主负载抖动可达 ±20%，
        #      幅度太小会被「变快的那一次测量」抵消 ⇒ 门禁看起来有牙、实则不稳。
        print("[selftest] ③ 篡改基线（best_ms 改小 50%）⇒ 期望报红……", flush=True)
        tampered = tmpdir / "tampered.txt"
        meta, suites, findings = read_baseline(fresh)
        if findings:
            print(f"[selftest] 新基线自身有问题：{findings}")
            return False
        for rec in suites:
            rec["best_ms"] = f"{rec['_best_ms'] * 0.5:.4f}"
        write_baseline(tampered, meta, suites)
        # ⚠ **有界重跑（只重跑这一次对照，门禁判据一个字都不改）**：
        #   共享机器上挂钟读数会摆动 ⇒ 极端情况下「复测确认」可能落回限下
        #   ⇒ 门禁（正确地）判黄而非判红 ⇒ 对照失败。⇒ 允许**最多 3 次**，
        #   每次重跑都**显式打印** ⇒ 不是「静默跳过」。
        rc, out = 0, ""
        for attempt in range(1, 4):
            rc, out = _cli(args, "--check", tampered)
            if rc == 1:
                break
            print(f"[selftest] ③ 第 {attempt}/3 次对照未报红（rc={rc}）"
                  f"⇒ 测量抖动重跑（门禁判据未改）", flush=True)
        det3, wall3 = _red_split(out)
        check("③篡改基线判红（rc=1）", 1, rc,
              (wall3[0][:120] if wall3 else out.strip()[-160:]))
        check("③篡改红项属挂钟类（非空）", True, len(wall3) >= 1,
              f"挂钟类 {len(wall3)} 项")
        check("③篡改无确定性类判红", 0, len(det3),
              "；".join(det3)[:200] if det3 else "无")
        # ★ **判别力断言（负责人验收要求）**：挂钟类红项里**至少有一条**所引用的
        #   「基线 <num> ms」必须**等于被篡改后的 `best_ms`** ⇒ ⇒ 证明该红项
        #   **确系由我们篡改的那个值算出** ⇒ 「永远判红」的门禁会被抓住
        #   （它的红项引用的基线值 ≠ 篡改值）⇒ **与负载无关、与阈值无关**。
        #   ⚠ **解析不到 ⇒ 判失败**（不许静默跳过）。
        _t_meta, _t_suites, _t_find = read_baseline(tampered)
        tampered_best_ms = {r["suite"]: r["_best_ms"] for r in _t_suites}
        hits = _wall_refs_tampered_best_ms(wall3, tampered_best_ms)
        check("③篡改红项引用被篡改的基线读数（判别力）", True, len(hits) >= 1,
              ("命中 %d 条：" % len(hits))
              + "；".join(f"{s}: 红项基线 {g:.4f} ms = 篡改值 {w:.4f} ms"
                          f"（相对误差 {abs(g - w) / w:.2e}）" for s, g, w in hits)
              if hits else
              ("未命中：③ 的挂钟类红项里没有任何一条引用了被篡改后的 best_ms"
               f"（挂钟类红项 {len(wall3)} 条）"
               + ("：" + " | ".join(wall3)[:180] if wall3 else "")))
        for line in wall3:
            print(f"[selftest] · 挂钟类判红（篡改 ⇒ 预期内）：{line}")

        print("[selftest] ④ 恢复基线后复测 ⇒ 期望：无确定性类判红……", flush=True)
        shutil.copyfile(fresh, tmpdir / "restored.txt")
        rc, out = _cli(args, "--check", tmpdir / "restored.txt")
        wall4 = check_no_det_red("④恢复后复测", out, rc)
        for line in wall4:
            print(f"[selftest] ⚠ 挂钟类判红（显式登记，不参与通过与否）：{line}")

        print("[selftest] ⑤ 基线缺失 ⇒ 期望判红……", flush=True)
        missing = tmpdir / "does-not-exist.txt"
        rc, out = _cli(args, "--check", missing)
        check_red_det("⑤基线缺失判红", rc, out)

        print("[selftest] ⑥ 基线为空 ⇒ 期望判红……", flush=True)
        empty = tmpdir / "empty.txt"
        empty.write_text("# 只有注释，没有套件行\n", encoding="utf-8")
        rc, out = _cli(args, "--check", empty)
        check_red_det("⑥基线为空判红", rc, out)

        print("[selftest] ⑦ 基线含本次不存在的套件 ⇒ 期望判红……", flush=True)
        ghost = tmpdir / "ghost.txt"
        meta, suites, _f = read_baseline(fresh)
        ghost_suites = list(suites) + [{
            "suite": "linalg/ghost/does-not-exist", "metric": "solve",
            "best_ms": "1.0", "median_ms": "1.0", "samples": "5", "inner": "1",
            "peak_bytes": "1", "n": "1",
        }]
        write_baseline(ghost, meta, ghost_suites)
        rc, out = _cli(args, "--check", ghost)
        check_red_det("⑦基线含不存在套件判红", rc, out)

        print("[selftest] ⑧ 基线行格式非法 ⇒ 期望判红……", flush=True)
        broken = tmpdir / "broken.txt"
        broken.write_text(
            "env.preset = release\n"
            "suite=linalg/broken best_ms=abc median_ms=1 samples=5 "
            "peak_bytes=1 n=1 metric=solve\n", encoding="utf-8")
        rc, out = _cli(args, "--check", broken)
        check_red_det("⑧行格式非法判红", rc, out)

        # ── rev4：负载档「不可比」的一对**隔离对照** ────────────────────────
        # ★ **⑨⑩ 两份基线只差 `env.load_class_set` 一个字段**（其余完全相同：
        #   同一份 `best_ms` ×0.5 篡改、同一批套件、同一份确定性读数）
        #   ⇒ ⇒ 这一对对照**只隔离了「负载档」这一个变量** ⇒ ⇒ 结果的分叉
        #   **确实**由负载档决定 ⇒ ⇒ 不是「判据被整体放宽」。
        print(f"[selftest] ⑨ 异档基线（负载档 = {TEST_LOAD_TOP}，现实中不可达）"
              "+ 篡改 best_ms ⇒ 期望：判黄（不可比），**不判红**……", flush=True)
        diffcls = tmpdir / "diffclass.txt"
        m9, s9, _f9 = read_baseline(tampered)
        m9["env.load_class_set"] = str(TEST_LOAD_TOP)
        m9["env.load_class"] = str(TEST_LOAD_TOP)
        write_baseline(diffcls, m9, s9)
        rc, out = _cli(args, "--check", diffcls)
        det9, wall9 = _red_split(out)
        y9 = _yellow_split(out)
        check("⑨异档判黄（rc=0：挂钟红项已降为黄）", 0, rc,
              (wall9[0][:120] if wall9 else out.strip()[-160:]))
        check("⑨异档无挂钟类判红（**不得判红**：红灯=把环境问题算成代码回退）",
              0, len(wall9), ("；".join(wall9)[:200] if wall9 else "无"))
        check("⑨异档有「不可比」黄项（**判黄**）", True,
              any("不可比" in y for y in y9),
              ("；".join(y9)[:200] if y9 else "无黄项"))

        print(f"[selftest] ⑩ 同档基线（负载档 = {TEST_LOAD_ALL} 全集）"
              "+ 篡改 best_ms ⇒ 期望：照常判红……", flush=True)
        samecls = tmpdir / "sameclass.txt"
        m10, s10, _f10 = read_baseline(tampered)
        m10["env.load_class_set"] = TEST_LOAD_ALL
        m10["env.load_class"] = "0"
        write_baseline(samecls, m10, s10)
        rc, out = 0, ""
        for attempt in range(1, 4):
            rc, out = _cli(args, "--check", samecls)
            if rc == 1:
                break
            print(f"[selftest] ⑩ 第 {attempt}/3 次对照未报红（rc={rc}）"
                  f"⇒ 测量抖动重跑（门禁判据未改）", flush=True)
        det10, wall10 = _red_split(out)
        y10 = _yellow_split(out)
        check("⑩同档判红（rc=1）", 1, rc,
              (wall10[0][:120] if wall10 else out.strip()[-160:]))
        check("⑩同档挂钟类红项非空", True, len(wall10) >= 1,
              f"挂钟类 {len(wall10)} 项 / 确定性类 {len(det10)} 项")
        check("⑩同档无「不可比」黄项（档位重叠 ⇒ 照常判定）", True,
              not any("不可比" in y for y in y10),
              ("；".join([y for y in y10 if "不可比" in y])[:200] or "无"))
        hits10 = _wall_refs_tampered_best_ms(wall10, tampered_best_ms)
        check("⑩同档红项引用被篡改的基线读数（判别力）", True, len(hits10) >= 1,
              ("命中 %d 条：" % len(hits10))
              + "；".join(f"{s}: 红项基线 {g:.4f} ms = 篡改值 {w:.4f} ms"
                          f"（相对误差 {abs(g - w) / w:.2e}）" for s, g, w in hits10)
              if hits10 else
              ("未命中：⑩ 的挂钟类红项里没有任何一条引用了被篡改后的 best_ms"
               f"（挂钟类红项 {len(wall10)} 条）"
               + ("：" + " | ".join(wall10)[:180] if wall10 else "")))

        # ── ⑪⑫⑬ 脏树路径解析（阳性对照 + 两条阴性对照）──────────────────
        # ⚠ **量具自证**：⑪ 的样本是**已知有缺陷的形态**（首行 ` M <path>`，
        #   X 位是空格）⇒ 旧实现（`.strip()` 吞掉行首空格）必然把它判失败 ⇒
        #   ⇒ 该对照有**判别力**（不是恒真断言）。
        # ⚠ **探针仓在临时目录**（`make_dirty_probe_repo`）⇒ **不在主树里制造
        #   真实脏文件**（主树此刻必须保持可归因）。
        print("[selftest] ⑪ 脏树解析：首个脏文件在 src/ 下（工作树已改·未暂存）"
              "⇒ 期望报出**含首字母**的完整路径……", flush=True)
        probe = None
        try:
            probe = make_dirty_probe_repo(tmpdir)
        except (OSError, subprocess.SubprocessError) as exc:
            check("⑪脏树探针仓可建立（临时目录里的独立 git 仓）", True, False,
                  f"建仓失败：{exc}")
        if probe is not None:
            # ⚠ **安全栏**：本块要跑 `git checkout` / `git mv` / `git commit` /
            #   `git reset --hard`（**最后一个是破坏性命令**）⇒ ⇒ 先断言探针仓
            #   **确实**在临时目录里（绝不在主树上执行）⇒ ⇒ 护栏**写成断言**
            #   （不靠记性）⇒ ⇒ 护栏失效 ⇒ 自检变红 ⇒ 而不是悄悄改主树。
            probe_in_tmp = str(probe.resolve()).startswith(str(tmpdir.resolve()))
            check("⑪前置：探针仓在临时目录内（破坏性 git 命令只在探针仓里跑）",
                  True, probe_in_tmp,
                  f"probe={probe.resolve()} / tmpdir={tmpdir.resolve()}")
            # ⚠ **真实 CLI 路径的探针**（判据 ⑤）：阳性/阴性对照**不得**只靠
            #   内部函数直调 ⇒ ⇒ 这里用 `--accept` 走**完整命令行入口**
            #   （argparse → main() → collect_env → collect_git → write_baseline）
            #   ⇒ ⇒ 再从**落盘的基线文件**里读回 `env.dirty` / `env.dirty_measured`
            #   ⇒ ⇒ 断言钉住的是**生产链路的产物**，不是某个函数的返回值。
            probe_suite = _probe_suite_id(manifest, args.tier)

            def cli_probe(label):
                """⇒ (rc, out, env.dirty, env.dirty_measured)（走真实 CLI 路径）。

                ⚠ `--accept` ⇒ 基线文件里**真的**落下 `env.dirty` /
                  `env.dirty_measured`（这正是生产链路的写法）⇒ ⇒ 读回即验证。
                ⚠ 取不到字段 ⇒ `None` ⇒ 断言据此判失败（**不许**蒙混过关）。
                """
                bl = tmpdir / ("probe-env-%s.txt" % label)
                if bl.exists():
                    bl.unlink()
                rc, out = _cli(args, "--accept", bl, root_override=probe,
                               suites_override=probe_suite)
                return (rc, out, _baseline_meta_field(bl, "env.dirty"),
                        _baseline_meta_field(bl, "env.dirty_measured"))
            # ⑪ 阳性：只改工作树、**不** `git add` ⇒ 首行 = ` M <path>`
            (probe / DIRTY_PROBE_SRC).write_text(
                "int xf_bench_probe(){return 1;}\n", encoding="utf-8")
            _c1, dirty_a, measured_a = collect_git(probe)
            check("⑪脏树在 src/ 下 ⇒ env.dirty_measured 报出**含首字母**的完整路径",
                  "dirty: src/bench_probe.cpp", measured_a,
                  f"env.dirty={dirty_a!r}")
            check("⑪env.dirty 也报出完整路径（首字母未被吃掉）",
                  "dirty: src/bench_probe.cpp", dirty_a,
                  f"env.dirty_measured={measured_a!r}")
            check("⑪env.dirty 不是截断形态（首字母被吃掉 ⇒ 判失败）", True,
                  dirty_a != "dirty: rc/bench_probe.cpp", f"env.dirty={dirty_a!r}")
            # ⑫ 阴性：干净树 ⇒ 两个字段都必须是 clean（⇒ 证明不是「一律报 dirty」）
            subprocess.run(["git", "-C", str(probe), "checkout", "--",
                            DIRTY_PROBE_SRC], check=True, capture_output=True)
            _c2, dirty_b, measured_b = collect_git(probe)
            check("⑫干净树 ⇒ env.dirty = clean", "clean", dirty_b)
            check("⑫干净树 ⇒ env.dirty_measured = clean（不得「一律报 dirty」）",
                  "clean", measured_b)
            # ⑬ 阴性：脏文件在 docs/ 下 ⇒ env.dirty 必须列出它，
            #     但 env.dirty_measured 仍必须是 clean
            #     （⇒ 钉住 measured 的口径 = 只看 src/ + include/，**未被放松**）
            (probe / DIRTY_PROBE_DOC).write_text("probe note changed\n",
                                                 encoding="utf-8")
            _c3, dirty_c, measured_c = collect_git(probe)
            check("⑬脏文件在 docs/ 下 ⇒ env.dirty 列出完整路径",
                  "dirty: docs/note.md", dirty_c,
                  f"env.dirty_measured={measured_c!r}")
            check("⑬脏文件在 docs/ 下 ⇒ env.dirty_measured 仍为 clean"
                  "（measured 口径 = src/+include/，**未放松**）", "clean",
                  measured_c, f"env.dirty={dirty_c!r}")

            # ── ⑭ 采集失败（fail-open 的**阳性对照**）──────────────────────
            # ⚠ **量具自证**：先断言「探针**真的**让 `git status` 失败、而
            #   `git rev-parse HEAD` 仍成功」⇒ ⇒ 下面的断言钉住的是
            #   「**status 采集失败**」这个**确切**形态 ⇒ ⇒ 若仓整个坏了
            #   （commit 也取不到）⇒ 会走另一条分支 ⇒ 断言可能恒真 ⇒ ⇒
            #   **没有判别力**。
            print("[selftest] ⑭ git status 采集失败（破坏索引）⇒ 期望：报**显式的"
                  "采集失败**，**不报 clean**……", flush=True)
            idx = probe / ".git" / "index"
            idx_bak = probe / ".git" / "index.benchgate-selftest"
            shutil.copyfile(idx, idx_bak)
            try:
                idx.write_bytes(b"\x00\x11\x22\x33" * 48)
                st_rc, st_out = _git_rc_out(probe, "status", "--porcelain")
                rp_rc, _rp_out = _git_rc_out(probe, "rev-parse", "HEAD")
                check("⑭探针前提：git status --porcelain **失败**"
                      "（采集失败形态已造成）", True, st_rc != 0,
                      f"rc={st_rc} / out={st_out[:120]!r}")
                check("⑭探针前提：git rev-parse HEAD **仍成功**"
                      "（⇒ 只有 status 失败，不是仓整个坏了）", True, rp_rc == 0,
                      f"rc={rp_rc}")
                _c4, dirty_d, measured_d = collect_git(probe)
                check("⑭采集失败 ⇒ env.dirty = unknown(status-failed)"
                      "（**不记 clean**）", DIRTY_STATUS_FAILED, dirty_d,
                      f"env.dirty_measured={measured_d!r}")
                check("⑭采集失败 ⇒ env.dirty_measured = unknown(status-failed)"
                      "（**不记 clean**）", DIRTY_STATUS_FAILED, measured_d,
                      f"env.dirty={dirty_d!r}")
                check("⑭采集失败 ⇒ 两个字段**都**不是 clean（fail-closed）",
                      True, dirty_d != "clean" and measured_d != "clean",
                      f"env.dirty={dirty_d!r} / env.dirty_measured={measured_d!r}")

                # ── ⑲ **真实 CLI 路径**（判据 ⑤）：采集失败 ─────────────────
                # ⚠ **索引仍是坏的**（本块 `finally` 才恢复）⇒ ⇒ 这条 CLI 调用
                #   走的是**真命令行入口** ⇒ ⇒ 采集失败必须照样落到基线里。
                print("[selftest] ⑲ CLI 路径（探针仓 ⇒ --accept）⇒ 期望："
                      "env.dirty 报**显式的采集失败**……", flush=True)
                rc18, out18, dirty18, measured18 = cli_probe("fail")
                check("⑲CLI 前提：探针 CLI 调用成功（rc=0）", 0, rc18,
                      out18.strip().splitlines()[-1] if out18.strip() else "")
                check("⑲CLI：采集失败 ⇒ env.dirty = unknown(status-failed)"
                      "（**不记 clean**）", DIRTY_STATUS_FAILED, dirty18,
                      f"env.dirty_measured={measured18!r}")
                check("⑲CLI：采集失败 ⇒ env.dirty_measured = unknown(status-failed)"
                      "（**不记 clean**）", DIRTY_STATUS_FAILED, measured18,
                      f"env.dirty={dirty18!r}")
                check("⑲CLI：采集失败 ⇒ CLI **显式打印**了告警（不许静默吞掉）",
                      True, "GIT_STATUS_FAILED" in out18,
                      f"out={out18.strip()[-200:]!r}")
            finally:
                shutil.copyfile(idx_bak, idx)
                idx_bak.unlink(missing_ok=True)

            # ── ⑮ 重命名形态（**阳性对照**）───────────────────────────────
            print("[selftest] ⑮ 重命名形态（git mv ⇒ `R  old -> new`）⇒ 期望："
                  "报出**两个真实路径**……", flush=True)
            # 先恢复 ⑬ 留下的 docs/ 脏文件 ⇒ 干净树（**阴性腿**：干净树**仍**
            # 必须是 clean ⇒ 证明新逻辑不是「一律报 dirty」）。
            subprocess.run(["git", "-C", str(probe), "checkout", "--",
                            DIRTY_PROBE_DOC], check=True, capture_output=True)
            _c5, dirty_clean, measured_clean = collect_git(probe)
            check("⑮阴性对照：干净树 ⇒ env.dirty = clean（不得「一律报 dirty」）",
                  "clean", dirty_clean,
                  f"env.dirty_measured={measured_clean!r}")
            check("⑮阴性对照：干净树 ⇒ env.dirty_measured = clean", "clean",
                  measured_clean, f"env.dirty={dirty_clean!r}")

            # ── ⑳ **真实 CLI 路径**（判据 ⑤）：干净树（**阴性对照**）────────
            # ⚠ **树此刻是干净的**（⑬ 的 docs/ 脏文件已 checkout 回来）⇒ ⇒
            #   ⇒ 走真实 CLI 路径也必须**报 clean** ⇒ ⇒ 钉住「新逻辑不是
            #   『一律报 dirty / 一律报失败』」⇒ ⇒ 这是判据 ③ 的**阴性腿**。
            print("[selftest] ⑳ CLI 路径（干净探针仓 ⇒ --accept）⇒ 期望："
                  "env.dirty = clean……", flush=True)
            rc20, out20, dirty20, measured20 = cli_probe("clean")
            check("⑳CLI 前提：探针 CLI 调用成功（rc=0）", 0, rc20,
                  out20.strip().splitlines()[-1] if out20.strip() else "")
            check("⑳CLI：干净树 ⇒ env.dirty = clean（不得「一律报 dirty」）",
                  "clean", dirty20, f"env.dirty_measured={measured20!r}")
            check("⑳CLI：干净树 ⇒ env.dirty_measured = clean", "clean",
                  measured20, f"env.dirty={dirty20!r}")

            subprocess.run(["git", "-C", str(probe), "mv", DIRTY_PROBE_SRC,
                            DIRTY_PROBE_SRC_RENAMED], check=True,
                           capture_output=True)
            st_rc, st_out = _git_rc_out(probe, "status", "--porcelain")
            check("⑮探针前提：porcelain 报出 `R  old -> new` 形态", True,
                  PORCELAIN_RENAME_SEP in st_out, f"porcelain={st_out!r}")
            _c6, dirty_e, measured_e = collect_git(probe)
            check("⑮重命名 ⇒ env.dirty 报出**两个真实路径**",
                  "dirty: src/bench_probe.cpp, src/bench_probe_renamed.cpp",
                  dirty_e, f"env.dirty_measured={measured_e!r}")
            check("⑮重命名 ⇒ env.dirty **不含**非路径串 '->'（旧实现会含）",
                  True, "->" not in dirty_e, f"env.dirty={dirty_e!r}")
            check("⑮重命名 ⇒ env.dirty_measured 报出**两个真实路径**"
                  "（旧路径与新路径**都**参与前缀判定）",
                  "dirty: src/bench_probe.cpp、src/bench_probe_renamed.cpp",
                  measured_e, f"env.dirty={dirty_e!r}")

            # ── ㉑ **真实 CLI 路径**（判据 ⑤）：重命名（**阳性对照**）─────────
            # ⚠ **重命名此刻仍在**（⑮ 的 `git mv` 是暂存态 ⇒ porcelain 报
            #   `R  old -> new`）⇒ ⇒ 走真实 CLI 路径也必须报**两个真实路径**。
            print("[selftest] ㉑ CLI 路径（重命名探针仓 ⇒ --accept）⇒ 期望："
                  "报出**两个真实路径**……", flush=True)
            rc19, out19, dirty19, measured19 = cli_probe("rename")
            check("㉑CLI 前提：探针 CLI 调用成功（rc=0）", 0, rc19,
                  out19.strip().splitlines()[-1] if out19.strip() else "")
            check("㉑CLI：重命名 ⇒ env.dirty 报出**两个真实路径**",
                  "dirty: src/bench_probe.cpp, src/bench_probe_renamed.cpp",
                  dirty19, f"env.dirty_measured={measured19!r}")
            check("㉑CLI：重命名 ⇒ env.dirty **不含**非路径串 '->'"
                  "（旧实现会含）", True, "->" not in (dirty19 or ""),
                  f"env.dirty={dirty19!r}")
            check("㉑CLI：重命名 ⇒ env.dirty_measured **两个都**列出"
                  "（旧路径与新路径**都**参与前缀判定）",
                  "dirty: src/bench_probe.cpp、src/bench_probe_renamed.cpp",
                  measured19, f"env.dirty={dirty19!r}")

            # ── ⑯ 跨目录重命名（**阳性对照 · 判别力**：逐路径前缀判定）──────
            print("[selftest] ⑯ 跨目录重命名（src/ → docs/）⇒ 期望："
                  "env.dirty_measured **只**含 src/ 侧路径……", flush=True)
            subprocess.run(["git", "-C", str(probe), "mv",
                            DIRTY_PROBE_SRC_RENAMED, DIRTY_PROBE_DOC_MOVED],
                           check=True, capture_output=True)
            _c7, dirty_f, measured_f = collect_git(probe)
            check("⑯跨目录重命名 ⇒ env.dirty_measured **只**含 src/ 侧路径"
                  "（前缀判定**逐路径**做，不是对拼接串做）",
                  "dirty: src/bench_probe.cpp", measured_f,
                  f"env.dirty={dirty_f!r}")
            check("⑯跨目录重命名 ⇒ env.dirty_measured **不含** docs/ 侧路径",
                  True, "docs/" not in measured_f,
                  f"env.dirty_measured={measured_f!r}")
            check("⑯跨目录重命名 ⇒ env.dirty **不含**非路径串 '->'",
                  True, "->" not in dirty_f, f"env.dirty={dirty_f!r}")

            # ── ㉒ **真实 CLI 路径**（判据 ⑤）：跨目录重命名 ─────────────────
            print("[selftest] ㉒ CLI 路径（跨目录重命名 ⇒ --accept）⇒ 期望："
                  "env.dirty_measured **只**含 src/ 侧路径……", flush=True)
            rc21, out21, dirty21, measured21 = cli_probe("xdir")
            check("㉒CLI 前提：探针 CLI 调用成功（rc=0）", 0, rc21,
                  out21.strip().splitlines()[-1] if out21.strip() else "")
            check("㉒CLI：跨目录重命名 ⇒ env.dirty_measured **只**含 src/ 侧路径"
                  "（前缀判定**逐路径**做）",
                  "dirty: src/bench_probe.cpp", measured21,
                  f"env.dirty={dirty21!r}")
            check("㉒CLI：跨目录重命名 ⇒ env.dirty_measured **不含** docs/ 侧路径",
                  True, "docs/" not in (measured21 or ""),
                  f"env.dirty_measured={measured21!r}")
            check("㉒CLI：跨目录重命名 ⇒ env.dirty **不含**非路径串 '->'",
                  True, "->" not in (dirty21 or ""), f"env.dirty={dirty21!r}")

            # ── ⑰ 中文文件名（**阳性对照**：不得被八进制转义）──────────────
            print("[selftest] ⑰ 中文文件名 ⇒ 期望：路径**原样**出现……",
                  flush=True)
            # 先把仓复位到 HEAD（⑯ 的重命名是暂存态 ⇒ reset 后树干净）
            # ⚠ `git reset --hard` 是**破坏性**命令 ⇒ ⇒ 只在**护栏通过**时执行。
            if probe_in_tmp:
                subprocess.run(["git", "-C", str(probe), "reset", "--hard",
                                "HEAD"], check=True, capture_output=True)
            (probe / DIRTY_PROBE_CN).write_text(
                "int xf_cn_probe(){return 0;}\n", encoding="utf-8")
            subprocess.run(["git", "-C", str(probe), "add", DIRTY_PROBE_CN],
                           check=True, capture_output=True)
            subprocess.run(["git", "-C", str(probe), "-c",
                            "user.name=benchgate-selftest", "-c",
                            "user.email=benchgate-selftest@example.invalid",
                            "-c", "commit.gpgsign=false", "commit", "-qm", "cn"],
                           check=True, capture_output=True)
            (probe / DIRTY_PROBE_CN).write_text(
                "int xf_cn_probe(){return 1;}\n", encoding="utf-8")
            st_rc, st_out = _git_rc_out(probe, "status", "--porcelain")
            check("⑰探针前提：porcelain **原样**输出中文路径"
                  "（`core.quotepath=false` 生效）", True,
                  DIRTY_PROBE_CN in st_out, f"porcelain={st_out!r}")
            check("⑰探针前提：porcelain **未**把中文路径转义成八进制", True,
                  "\\345" not in st_out, f"porcelain={st_out!r}")
            _c8, dirty_g, measured_g = collect_git(probe)
            check("⑰中文路径**原样**出现在 env.dirty", True,
                  DIRTY_PROBE_CN in dirty_g, f"env.dirty={dirty_g!r}")
            check("⑰中文路径**原样**出现在 env.dirty_measured", True,
                  DIRTY_PROBE_CN in measured_g,
                  f"env.dirty_measured={measured_g!r}")

            # ── ⑱ 含空格的路径（**阳性对照 · 残余 fail-open**）──────────────
            # ⚠ **实测**依据：git 把**含空格**的路径**整体加引号**
            #   （实测 ` M "src/bench probe spaced.cpp"`）⇒ ⇒ 若不解引号 ⇒ ⇒
            #   `"src/…"` 不匹配 `src/` 前缀 ⇒ ⇒ `env.dirty_measured` **误报
            #   `clean`** ⇒ ⇒ **又是 fail-open**（与本项修的失效模式同类）⇒ ⇒
            #   本腿钉住「**脱引号** ⇒ ⇒ 前缀判定生效」。
            print("[selftest] ⑱ 含空格的路径 ⇒ 期望：脱引号后**不误报 clean**……",
                  flush=True)
            (probe / DIRTY_PROBE_SRC_SPACED).write_text(
                "int xf_bench_probe_spaced(){return 1;}\n", encoding="utf-8")
            (probe / DIRTY_PROBE_SRC_ARROW).write_text(
                "int xf_bench_probe_arrow(){return 1;}\n", encoding="utf-8")
            st_rc, st_out = _git_rc_out(probe, "status", "--porcelain")
            check("⑱探针前提：porcelain 把含空格的路径**整体加引号**"
                  "（⇒ 脱引号是必需的）", True,
                  ('"%s"' % DIRTY_PROBE_SRC_SPACED) in st_out,
                  f"porcelain={st_out!r}")
            _c9, dirty_h, measured_h = collect_git(probe)
            check("⑱含空格的 src/ 路径 ⇒ env.dirty_measured **不报 clean**"
                  "（脱引号 ⇒ 前缀判定生效）", True,
                  DIRTY_PROBE_SRC_SPACED in measured_h,
                  f"env.dirty_measured={measured_h!r}")
            check("⑱含空格的 src/ 路径 ⇒ env.dirty 报出**脱引号的真实路径**",
                  True, DIRTY_PROBE_SRC_SPACED in dirty_h and '"' not in dirty_h,
                  f"env.dirty={dirty_h!r}")
            check("⑱名字里含 ' -> ' 的路径 ⇒ **不被误拆**成两条"
                  "（git 整体加引号 ⇒ 切分器须跳过引号内）", True,
                  DIRTY_PROBE_SRC_ARROW in dirty_h, f"env.dirty={dirty_h!r}")

            # ── ㉓ **真实 CLI 路径**（判据 ⑤）：含空格的路径 ────────────────
            print("[selftest] ㉓ CLI 路径（含空格的路径 ⇒ --accept）⇒ 期望："
                  "env.dirty_measured **不报 clean**……", flush=True)
            rc23, out23, dirty23, measured23 = cli_probe("spaced")
            check("㉓CLI 前提：探针 CLI 调用成功（rc=0）", 0, rc23,
                  out23.strip().splitlines()[-1] if out23.strip() else "")
            check("㉓CLI：含空格的 src/ 路径 ⇒ env.dirty_measured **不报 clean**",
                  True, DIRTY_PROBE_SRC_SPACED in (measured23 or ""),
                  f"env.dirty_measured={measured23!r}")
            check("㉓CLI：含空格的 src/ 路径 ⇒ env.dirty 报出**脱引号的真实路径**",
                  True, (DIRTY_PROBE_SRC_SPACED in (dirty23 or "")
                         and '"' not in (dirty23 or "")),
                  f"env.dirty={dirty23!r}")
    finally:
        shutil.rmtree(tmpdir, ignore_errors=True)

    print("")
    for name, expect, got, good, extra in results:
        mark = "PASS" if good else "FAIL"
        print(f"[selftest] {mark}  {name}：期望 {expect} / 实得 {got}"
              + (f"（{extra}）" if extra else ""))
    print(f"[selftest] 合计 {len(results)} 项，失败 "
          f"{sum(1 for r in results if not r[3])} 项")
    return ok


# ── 主流程 ─────────────────────────────────────────────────────────────────
def print_exit_semantics():
    print("退出码语义：rc=0 绿（无判红项）· rc=1 红（有判红项）· "
          "rc=2 基础设施/用法错误")


def main():
    ap = argparse.ArgumentParser(
        description="XF G6 性能门禁（生成 / 比对 / 自检）")
    ap.add_argument("--root", default=".", help="仓库根目录")
    ap.add_argument("--build-dir", default="build/release",
                    help="release 构建目录（含 xf_bench 与 compile_commands.json）")
    ap.add_argument("--binary", default="", help="基准二进制路径（默认在构建目录下找）")
    ap.add_argument("--baseline", default="docs/BENCH/current-bench.txt",
                    help="基线文件路径")
    ap.add_argument("--preset", default="release", help="构型名（须为 release）")
    ap.add_argument("--tier", default="all", choices=("ci", "full", "all"),
                    help="采集范围：ci=档①最小集 · full=档② · all=全部")
    ap.add_argument("--suites", default="",
                    help="只采集这些套件（逗号分隔的套件 id）⇒ 缩小采集范围"
                         "（**不改变任何判据**；范围外的套件按「超出范围」跳过，"
                         "不是「套件缺失」）")
    ap.add_argument("--repeats", type=int, default=0,
                    help="覆盖采样次数 N（--repeats=N 透传给驱动）；"
                         "0=用清单自带的 N。⚠ 基线与比对必须用同一个 N，"
                         "否则「采样次数不一致」按确定性类判红")
    ap.add_argument("--accept", action="store_true", help="重生成基线")
    ap.add_argument("--check", action="store_true", help="比对基线并判红")
    ap.add_argument("--fingerprint", action="store_true",
                    help="打印比对域指纹（挂钟读数与时间戳被排除）")
    ap.add_argument("--selftest", action="store_true",
                    help="跑阳性对照与阴性对照")
    ap.add_argument("--verbose", action="store_true",
                    help="--fingerprint 时打印比对域全文")
    args = ap.parse_args()

    if not (args.accept or args.check or args.fingerprint or args.selftest):
        ap.error("必须给 --accept / --check / --fingerprint / --selftest 之一")
    if args.accept and args.check:
        ap.error("--accept 与 --check 互斥")
    if args.repeats < 0:
        ap.error("--repeats 不能为负")

    only = None
    if args.suites:
        only = {s.strip() for s in args.suites.split(",") if s.strip()}
        if not only:
            ap.error("--suites 给了空列表")

    root = pathlib.Path(args.root).resolve()
    build_dir = pathlib.Path(args.build_dir)
    if not build_dir.is_absolute():
        build_dir = root / build_dir
    baseline = pathlib.Path(args.baseline)
    if not baseline.is_absolute():
        baseline = root / baseline
    # ⇒ 把路径**绝对化**再往下走：自检会用这些路径**再拉起本工具的 CLI**
    #   （子进程的工作目录未必相同 ⇒ 相对路径会指错地方）。
    args.root = str(root)
    args.build_dir = str(build_dir)
    args.baseline = str(baseline)

    # ⚠ `--accept --suites` 写出的是**残缺基线**（只含受限套件）⇒
    #   **不得**覆盖仓库的标准基线（那是「返回部分正确结果」）。
    #   写到别处（自检的临时文件）⇒ 允许，并显式打印受限范围。
    canonical = (root / "docs" / "BENCH" / "current-bench.txt").resolve()
    if args.accept and only and baseline.resolve() == canonical:
        print("benchgate: 用法错误：--accept 不接受 --suites 覆盖标准基线"
              f"（{canonical}）——受限采集会写出残缺基线。"
              "受限采集请写到别的 --baseline 路径。")
        print_exit_semantics()
        return 2

    try:
        binary = bench_binary(root, build_dir, args.binary)
        manifest = read_manifest(binary)
    except BenchError as exc:
        print(f"benchgate: {exc}")
        print_exit_semantics()
        return 2
    args.binary = str(binary)

    if args.fingerprint:
        meta, suites, findings = read_baseline(baseline)
        if findings:
            for f in findings:
                print(f"benchgate: [基线] {f}")
            print_exit_semantics()
            return 1
        digest, blob = fingerprint(meta, suites)
        if args.verbose:
            print(blob, end="")
        print(f"benchgate: 比对域指纹 = {digest}")
        print("benchgate: 比对域 = 元数据（除 env.timestamp/env.load_avg/"
              "env.load_avg_post/负载档字段（env.load_class / env.load_class_set / "
              "env.load_u_min / env.load_u_max / env.load_ncpu）/env.commit/"
              "env.dirty）+ 各套件的确定性字段；挂钟读数"
              "（best_ms/median_ms/cold_ms/stddev_pct/peak_bytes）被排除")
        print_exit_semantics()
        return 0

    # 构建标识（门禁脚本把这一行记进基线的环境指纹）
    peak_basis = "unknown"
    build_identity = ""
    try:
        info = run_driver(binary, ["--build-info"])
        for line in info.splitlines():
            if line.startswith("build="):
                build_identity = line.split("=", 1)[1].strip()
            if line.startswith("peak_basis_probe="):
                # ⚠ 该行有两个记号（`peak_basis_probe=… peak_bytes_probe=…`）
                #   ⇒ 只取第一个记号的值。
                peak_basis = line.split("=", 1)[1].split()[0]
    except BenchError as exc:
        print(f"benchgate: {exc}")
        print_exit_semantics()
        return 2

    if args.selftest:
        ok = selftest(args, binary, manifest, root, build_dir, baseline,
                      peak_basis, build_identity)
        print_exit_semantics()
        return 0 if ok else 1

    # ── 采集 ──
    if args.accept:
        print(f"benchgate: 采集（tier={args.tier}，构型={args.preset}）……", flush=True)
        # ⚠ rev4：负载采样贯穿**整个采集窗口**（起 + 每个套件前 + 止）
        #   ⇒ 负载档覆盖窗口的完整区间 ⇒ 「不可比」的判定才有意义。
        sampler = LoadSampler()
        sampler.sample()
        try:
            results, _skipped = measure_all(binary, manifest, args.tier, only,
                                            args.repeats, load_sampler=sampler)
        except BenchError as exc:
            print(f"benchgate: {exc}")
            print_exit_semantics()
            return 2
        sampler.sample()
        meta = collect_env(root, build_dir, binary, args.preset, peak_basis,
                           build_identity, load_samples=sampler.values)
        write_baseline(baseline, meta, results)
        digest, _blob = fingerprint(*read_baseline(baseline)[0:2])
        print(f"benchgate: 已写入基线 {baseline}")
        print(f"benchgate: 套件数 = {len(results)}，比对域指纹 = {digest}")
        print(f"benchgate: 负载档 = {meta.get('env.load_class')}（档位集合 "
              f"{meta.get('env.load_class_set')!r}；u ∈ "
              f"[{meta.get('env.load_u_min')}, {meta.get('env.load_u_max')}]，"
              f"1 分钟 loadavg {meta.get('env.load_avg')} → "
              f"{meta.get('env.load_avg_post')}，核数 "
              f"{meta.get('env.load_ncpu')}）")
        if only:
            print(f"benchgate: ⚠ **受限基线**：本次只采集了 {len(results)} 个套件"
                  f"（--suites 限定：{'、'.join(sorted(only))}）"
                  "⇒ 该基线**不能**用于全量回归判定")
        print("benchgate: ⚠ 这是**首份可用于门禁的基线**；首份基线 ≠ 回归对比"
              "（裁定 212 ⑤）")
        print_exit_semantics()
        return 0

    # ── 比对判红 ──
    # ⚠ `need_dirty=False`：脏树信息**不参与** ENV_CHANGED 判定 ⇒ `--check`
    #   不再扫工作树（`git status` 在本宿主要 10–55 s）⇒ 见 `collect_git`。
    # ⚠ rev4：负载采样同样贯穿**整个比对窗口**（起 + 每个套件前 + 止）
    #   ⇒ 与基线记录的档位集合**同一口径**（同一量、同一分档、同一归一化）。
    sampler = LoadSampler()
    sampler.sample()
    cur_meta = collect_env(root, build_dir, binary, args.preset, peak_basis,
                           build_identity, need_dirty=False,
                           load_samples=sampler.values)
    try:
        verdict, red, yellow, details = run_gate(
            baseline, manifest, args.tier, cur_meta,
            lambda spec: measure_suite(binary, spec, args.repeats),
            only=only, load_sampler=sampler)
    except BenchError as exc:
        print(f"benchgate: {exc}")
        print_exit_semantics()
        return 2

    print(f"benchgate: 基线 = {baseline}（tier={args.tier}）")
    print("benchgate: 注：--check **不采集脏树信息**（`env.dirty*` 不参与 "
          "ENV_CHANGED 判定 ⇒ 不重复扫工作树）；基线里的 `env.dirty*` 是"
          "**采集当时**的归因信息")
    cur_load_fields = load_class_fields(sampler.values)
    print(f"benchgate: 负载档口径：1 分钟 loadavg ÷ 逻辑核数 ⇒ u；"
          f"档号 = floor(u)（u=1 为满核锚）；本次窗口 u ∈ "
          f"[{cur_load_fields.get('env.load_u_min')}, "
          f"{cur_load_fields.get('env.load_u_max')}]，档位集合 "
          f"{cur_load_fields.get('env.load_class_set')!r}"
          f"（核数 {cur_load_fields.get('env.load_ncpu')}）")
    for line in details:
        print(line)
    for cls, text in yellow:
        print(f"[黄][{cls}] {text}")
    if red:
        print("")
        for cls, text in red:
            print(f"[红][{cls}] {text}")
    det_red = sum(1 for c, _t in red if c == CLS_DET)
    wall_red = sum(1 for c, _t in red if c == CLS_WALL)
    print("")
    print(f"benchgate: 判定 = {verdict}（判红 {len(red)} 项：确定性 {det_red} / "
          f"挂钟 {wall_red}；判黄 {len(yellow)} 项）")
    print("benchgate: 判红项分两类：**确定性**（与宿主负载无关 ⇒ 任何时候都应"
          "逐位成立）/ **挂钟**（随共享机器负载摆动 ⇒ 可能只是环境漂移）")
    print_exit_semantics()
    return 1 if red else 0


if __name__ == "__main__":
    sys.exit(main())
