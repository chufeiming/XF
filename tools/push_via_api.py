#!/usr/bin/env python3
#===============================================================================
#  XF — 工业级 CAE 求解内核与引擎套件
#------------------------------------------------------------------------------
#  文件:   tools/push_via_api.py
#  模块:   tools / push（受限网络下的 GitHub 推送）
#  职责:   在 github.com 不可达、但 api.github.com 可达时，用 Git Database API
#          把本地提交**逐个重建**到远端，完整保留提交历史、作者与时间戳
#  版权:   Copyright (c) 2026 XF Project, Apache-2.0
#------------------------------------------------------------------------------
#  说明:
#      **为什么需要这个工具**：本机到 github.com 的 HTTPS 出口被过滤
#      （TCP 443 可连，TLS 会话被重置；网页与 git 均不可达），
#      而 api.github.com **可达**且令牌有效。`git push` 因此无路可走，
#      但 GitHub 的 Git Database API（blobs / trees / commits / refs）提供了
#      等价能力，且 `repo` 权限即可完成。
#
#      **为什么逐提交重建而不是推一个合并提交**：一次性推 master 会把
#      若干次提交的语义压平，评审时无法回溯"哪次改了什么"。本工具按本地
#      提交顺序逐个用 API 重建，保留 message、author、committer 与时间，
#      远端得到的是与本地**同构**的提交序列。
#
#      **安全**：
#        ① 令牌只从环境变量 XF_GH_TOKEN 读取，**绝不**写入任何仓库文件；
#        ② 令牌不出现在日志与错误信息里（异常信息做脱敏）；
#        ③ 只用标准库（零第三方运行时依赖，与内核同一纪律）。
#
#      **幂等**：远端 master 已等于本地 HEAD 时直接退出，不做任何写入。
#      **保守**：默认 **不** force 更新 ref；远端有分叉时报错退出。
#
#  用法:
#      export XF_GH_TOKEN=ghp_xxx
#      python3 tools/push_via_api.py --repo chufeiming/XF
#      python3 tools/push_via_api.py --repo chufeiming/XF --dry-run
#===============================================================================
from __future__ import annotations

import argparse
import base64
import datetime
import json
import os
import pathlib
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
API = "https://api.github.com"


# ── Git 本地调用（bytes 通道，兼容中文路径与二进制文件）────────────────────
def git(*args: str, binary: bool = False):
    """跑一次 git；binary=True 时返回原始 bytes（否则按 UTF-8 解码）。

    ⚠ `core.quotePath=false` 是**必需**的：git 默认把含非 ASCII 的路径输出成
    八进制转义（`"txt/XF/21_\346\236\266..."`），那样的路径既不能喂回
    `git show <commit>:<path>`，也不能用作 API 的 tree entry ⇒ 中文文件名的
    提交会直接失败。
    """
    res = subprocess.run(
        ["git", "-C", str(ROOT), "-c", "core.quotePath=false", *args],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False,
    )
    if res.returncode != 0:
        raise RuntimeError(
            f"git {' '.join(args)} 失败：{res.stderr.decode('utf-8', 'replace').strip()}"
        )
    return res.stdout if binary else res.stdout.decode("utf-8", "replace")


def git_ok(*args: str) -> bool:
    """git 是否成功（用于探测远端 sha 是否在本地历史中）。"""
    return subprocess.run(
        ["git", "-C", str(ROOT), *args],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False,
    ).returncode == 0


# ── GitHub API ─────────────────────────────────────────────────────────────
def api_call(token: str, method: str, path: str, payload: dict | None = None):
    """一次 GitHub API 调用；返回解析后的 JSON。令牌永不出现在错误里。"""
    url = f"{API}{path}"
    data = None
    headers = {
        "Authorization": f"Bearer {token}",
        "Accept": "application/vnd.github+json",
        "User-Agent": "xf-push-via-api",
        "X-GitHub-Api-Version": "2022-11-28",
    }
    if payload is not None:
        data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        headers["Content-Type"] = "application/json"
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=60) as resp:
            raw = resp.read()
    except urllib.error.HTTPError as exc:
        detail = exc.read().decode("utf-8", "replace")[:400]
        raise RuntimeError(f"API {method} {path} → HTTP {exc.code}：{detail}") from None
    except urllib.error.URLError as exc:
        raise RuntimeError(f"API {method} {path} 网络失败：{exc.reason}") from None
    if not raw:
        return {}
    return json.loads(raw.decode("utf-8"))


def esc(path: str) -> str:
    """路径段 URL 转义（中文路径必须转义，否则 API 404）。"""
    return urllib.parse.quote(path, safe="/")


# ── 本地提交 → API 对象 ───────────────────────────────────────────────────
def parse_commit(sha: str) -> dict:
    """取一个提交的元数据（message / author / committer / parents）。

    ⚠ message 必须**逐字节**取自 commit 对象：SHA 是 (tree, parent, author,
    committer, message) 的哈希，任何一个字节不同 ⇒ SHA 就不同。走
    `git show --format=%B` 会在末尾多补一个换行，导致重建出的 SHA 与本地
    不一致（远端变成"另一条历史"）。故此处直读 commit 对象。
    """
    raw = git("cat-file", "commit", sha, binary=True)
    head, _, body = raw.partition(b"\n\n")
    fields: dict[str, str] = {}
    parents: list[str] = []
    for line in head.decode("utf-8", "replace").splitlines():
        if line.startswith(" "):
            continue          # 续行（gpgsig 等）——不参与字段解析
        key, _, value = line.partition(" ")
        if key == "parent":
            parents.append(value)
        else:
            fields[key] = value
    return {
        "sha": sha,
        "parents": parents,
        "author": parse_ident(fields.get("author", "")),
        "committer": parse_ident(fields.get("committer", "")),
        "message": body.decode("utf-8", "replace"),
    }


def parse_ident(ident: str) -> dict:
    """拆 `Name <email> 1700000000 +0800` 形式的时间戳身份。"""
    name, _, rest = ident.partition(" <")
    email, _, when = rest.partition("> ")
    stamp, _, tz = when.partition(" ")
    if stamp and tz:
        sign = 1 if tz[0] == "+" else -1
        hours = int(tz[1:3])
        minutes = int(tz[3:5]) if len(tz) >= 5 else 0
        tzinfo = datetime.timezone(sign * datetime.timedelta(
            hours=hours, minutes=minutes))
        dt = datetime.datetime.fromtimestamp(
            int(stamp), datetime.timezone.utc).astimezone(tzinfo)
        iso = dt.isoformat()
    else:
        iso = stamp
    return {"name": name, "email": email, "date": iso}


def commit_tree(sha: str) -> str:
    """取提交对应的 tree sha。"""
    return git("show", "-s", "--format=%T", sha).strip()


def changed_entries(commit: str, parent: str) -> list[dict]:
    """列出该提交相对父提交的全部树条目变更（增/改/删/改名）。"""
    raw = git("diff-tree", "--no-commit-id", "--name-status", "-r", "-M",
              parent, commit)
    entries: list[dict] = []
    for line in raw.splitlines():
        if not line.strip():
            continue
        parts = line.split("\t")
        status = parts[0]
        if status.startswith("R"):
            old_path, new_path = parts[1], parts[2]
            entries.append({"path": old_path, "mode": "100644", "type": "blob",
                            "sha": None})          # 改名 ⇒ 删旧路径
            entries.append({"path": new_path, "mode": file_mode(commit, new_path),
                            "type": "blob", "sha": upload_blob(commit, new_path)})
        elif status.startswith("D"):
            entries.append({"path": parts[1], "mode": "100644", "type": "blob",
                            "sha": None})          # 删除
        else:
            path = parts[-1]
            mode = file_mode(commit, path)
            entries.append({"path": path, "mode": mode, "type": "blob",
                            "sha": upload_blob(commit, path)})
    return entries


def file_mode(commit: str, path: str) -> str:
    """取文件模式（100644 / 100755 / 120000）。"""
    out = git("ls-tree", commit, "--", path).strip()
    if not out:
        return "100644"
    return out.split()[0]


def upload_blob(commit: str, path: str) -> str:
    """上传一个文件内容为 blob，返回其 sha。"""
    data = git("show", f"{commit}:{path}", binary=True)
    payload = {
        "content": base64.b64encode(data).decode("ascii"),
        "encoding": "base64",
    }
    res = api_call(TOKEN, "POST", f"/repos/{REPO}/git/blobs", payload)
    return res["sha"]


# ── 主流程 ────────────────────────────────────────────────────────────────
TOKEN = ""
REPO = ""


def main() -> int:
    global TOKEN, REPO
    ap = argparse.ArgumentParser(description="用 Git Database API 推送本地提交")
    ap.add_argument("--repo", default=os.environ.get("XF_GH_REPO", "chufeiming/XF"))
    ap.add_argument("--branch", default="master")
    ap.add_argument("--dry-run", action="store_true", help="只报计划，不写远端")
    args = ap.parse_args()
    REPO = args.repo

    TOKEN = os.environ.get("XF_GH_TOKEN", "")
    if not TOKEN:
        print("push_via_api: 环境变量 XF_GH_TOKEN 未设置（令牌只在环境里，不落盘）",
              file=sys.stderr)
        return 2

    try:
        ref = api_call(TOKEN, "GET", f"/repos/{REPO}/git/ref/heads/{args.branch}")
    except RuntimeError as exc:
        print(f"push_via_api: 读远端 ref 失败：{exc}", file=sys.stderr)
        return 1
    remote_sha = ref["object"]["sha"]
    local_head = git("rev-parse", "HEAD").strip()

    if remote_sha == local_head:
        print(f"push_via_api: 远端已是最新（{local_head[:12]}），无操作")
        return 0

    if not git_ok("cat-file", "-e", f"{remote_sha}^{{commit}}"):
        print(f"push_via_api: 远端 {remote_sha[:12]} 不在本地历史中，"
              "无法安全快进 —— 请先 fetch 或手工处理分叉", file=sys.stderr)
        return 1

    todo = git("log", "--reverse", "--format=%H", f"{remote_sha}..{local_head}")
    commits = [c for c in todo.splitlines() if c.strip()]
    print(f"push_via_api: 远端 {remote_sha[:12]} → 本地 {local_head[:12]}，"
          f"待重建 {len(commits)} 个提交")
    if args.dry_run:
        for c in commits:
            meta = parse_commit(c)
            print(f"  · {c[:12]}  {meta['message'].splitlines()[0][:60]}")
        return 0

    parent_sha = remote_sha
    parent_tree = commit_tree(remote_sha)
    for c in commits:
        meta = parse_commit(c)
        local_parent = meta["parents"][0] if meta["parents"] else remote_sha
        entries = changed_entries(c, local_parent)
        tree_payload = {"base_tree": parent_tree, "tree": entries}
        tree = api_call(TOKEN, "POST", f"/repos/{REPO}/git/trees", tree_payload)
        commit_payload = {
            "message": meta["message"],
            "tree": tree["sha"],
            "parents": [parent_sha],
            "author": meta["author"],
            "committer": meta["committer"],
        }
        created = api_call(TOKEN, "POST", f"/repos/{REPO}/git/commits",
                           commit_payload)
        parent_sha = created["sha"]
        parent_tree = tree["sha"]
        same = created["sha"] == meta["sha"]
        mark = "✓SHA 一致" if same else "✗SHA 不一致"
        print(f"  {mark}  本地 {meta['sha'][:12]} → 远端 {created['sha'][:12]}  "
              f"{meta['message'].splitlines()[0][:52]}")
        if not same:
            print(f"push_via_api: 提交 {meta['sha'][:12]} 的重建 SHA 与本地不一致"
                  " —— 远端与本地会变成两条历史，**已中止更新 ref**。"
                  " 请把本条上报以定位差异（message 尾换行 / 作者时间 / 树模式）。",
                  file=sys.stderr)
            return 1

    api_call(TOKEN, "PATCH", f"/repos/{REPO}/git/refs/heads/{args.branch}",
             {"sha": parent_sha, "force": False})
    print(f"push_via_api: 已更新 {args.branch} → {parent_sha[:12]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
