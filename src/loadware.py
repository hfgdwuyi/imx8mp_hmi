#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Loadware -- MRI 设备软件包加载器.

软件包 (.lwpkg) 是 gzip 压缩的 tar 归档:

    manifest.json
    payload/...            安装内容
    <package>.sha256       旁路校验文件（仓库内）

能力:
    list       列出仓库中的软件包及其安装/激活状态
    verify     校验包完整性与 manifest 合法性
    install    校验 -> 解包 -> 部署 -> 激活（原子切换 current 链接）
    rollback   回滚到该软件的上一个已安装版本
    status     当前激活版本与仓库状态

设计原则:
    * 安装过程不触碰正在运行的主程序，只管理 loadware/apps 下的版本目录
    * 所有修改受文件锁保护，状态文件原子写入
    * 拒绝路径穿越、绝对路径、符号链接、设备文件
    * 强制 sha256 校验（缺少 .sha256 视为不可信）
"""

import argparse
import contextlib
import fcntl
import hashlib
import json
import os
import re
import shutil
import sys
import tarfile
import tempfile
import time

HOME = os.environ.get("MR_HMI_HOME", "/opt/mr-hmi")
LW_DIR = os.path.join(HOME, "loadware")
REPO_DIR = os.path.join(LW_DIR, "repo")
APPS_DIR = os.path.join(LW_DIR, "apps")
STAGING_DIR = os.path.join(LW_DIR, "staging")
STATE_FILE = os.path.join(LW_DIR, "state.json")
JOURNAL_FILE = os.path.join(LW_DIR, "journal.jsonl")
LOCK_FILE = os.path.join(LW_DIR, ".lock")

KIND_LABELS = {
    "application": "应用",
    "sequence": "序列",
    "reconstruction": "重建",
    "firmware": "固件",
}
KINDS = set(KIND_LABELS)
NAME_RE = re.compile(r"^[a-z0-9][a-z0-9._-]{1,40}$")
VERSION_RE = re.compile(r"^[0-9]+(\.[0-9]+){1,3}([-+][A-Za-z0-9._-]+)?$")
SHA_RE = re.compile(r"^[0-9a-f]{64}$")
MAX_MEMBERS = 2000
MAX_PAYLOAD = 64 * 1024 * 1024


class LoadwareError(Exception):
    """可预期的加载失败（校验、锁定、状态等）。"""


# --------------------------------------------------------------------------
# 基础工具
# --------------------------------------------------------------------------

def now_iso():
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime())


def ensure_dirs():
    for path in (LW_DIR, REPO_DIR, APPS_DIR, STAGING_DIR):
        if not os.path.isdir(path):
            os.makedirs(path, 0o755)


def sha256_file(path, bufsize=65536):
    digest = hashlib.sha256()
    with open(path, "rb") as fh:
        while True:
            chunk = fh.read(bufsize)
            if not chunk:
                break
            digest.update(chunk)
    return digest.hexdigest()


def version_key(ver):
    """把版本号转成可比较的元组，忽略 prerelease 标记。"""
    base = re.split(r"[-+]", ver, maxsplit=1)[0]
    parts = [int(p) for p in base.split(".")]
    while len(parts) < 4:
        parts.append(0)
    return tuple(parts[:4])


def human_size(num):
    for unit in ("B", "KB", "MB", "GB"):
        if num < 1024 or unit == "GB":
            if unit == "B":
                return "%d B" % num
            return "%.1f %s" % (num, unit)
        num /= 1024.0


def safe_member_name(name):
    if not name or name.startswith("/") or "\\" in name:
        return False
    if name.startswith("../") or "/../" in name or name == "..":
        return False
    if "\x00" in name:
        return False
    return True


@contextlib.contextmanager
def locked(timeout=15.0):
    """跨进程互斥，防止 UI 与 CLI 同时安装。"""
    ensure_dirs()
    fh = open(LOCK_FILE, "w")
    deadline = time.time() + timeout
    try:
        while True:
            try:
                fcntl.flock(fh.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except (BlockingIOError, OSError):
                if time.time() >= deadline:
                    raise LoadwareError("Loadware 正在被其他进程使用，请稍后重试")
                time.sleep(0.1)
        yield
    finally:
        try:
            fcntl.flock(fh.fileno(), fcntl.LOCK_UN)
        finally:
            fh.close()


def load_state():
    if not os.path.isfile(STATE_FILE):
        return {"active": {}, "previous": {}, "history": []}
    try:
        with open(STATE_FILE, "r") as fh:
            state = json.load(fh)
    except (ValueError, OSError):
        return {"active": {}, "previous": {}, "history": []}
    state.setdefault("active", {})
    state.setdefault("previous", {})
    state.setdefault("history", [])
    return state


def save_state(state):
    ensure_dirs()
    tmp = STATE_FILE + ".tmp"
    with open(tmp, "w") as fh:
        json.dump(state, fh, ensure_ascii=False, indent=2, sort_keys=True)
        fh.flush()
        os.fsync(fh.fileno())
    os.replace(tmp, STATE_FILE)


def journal(action, name, version, ok, detail=""):
    ensure_dirs()
    entry = {
        "ts": now_iso(),
        "action": action,
        "name": name,
        "version": version,
        "ok": bool(ok),
        "detail": detail,
    }
    try:
        with open(JOURNAL_FILE, "a") as fh:
            fh.write(json.dumps(entry, ensure_ascii=False) + "\n")
    except OSError:
        pass


def journal_tail(lines=20):
    if not os.path.isfile(JOURNAL_FILE):
        return []
    out = []
    try:
        with open(JOURNAL_FILE, "r") as fh:
            for line in fh:
                line = line.strip()
                if line:
                    try:
                        out.append(json.loads(line))
                    except ValueError:
                        pass
    except OSError:
        return []
    return out[-lines:]


# --------------------------------------------------------------------------
# 软件包解析与校验
# --------------------------------------------------------------------------

def _read_sidecar(pkg_path):
    sidecar = pkg_path + ".sha256"
    if not os.path.isfile(sidecar):
        return None, None
    try:
        with open(sidecar, "r") as fh:
            token = fh.read().split()
        if not token:
            return None, sidecar
        return token[0].lower(), sidecar
    except OSError:
        return None, sidecar


def _manifest_from_tar(tar):
    try:
        member = tar.getmember("manifest.json")
    except KeyError:
        raise LoadwareError("缺少 manifest.json")
    if not member.isfile() or member.size > 64 * 1024:
        raise LoadwareError("manifest.json 非法")
    fh = tar.extractfile(member)
    if fh is None:
        raise LoadwareError("manifest.json 无法读取")
    raw = fh.read()
    try:
        manifest = json.loads(raw.decode("utf-8"))
    except (ValueError, UnicodeDecodeError) as exc:
        raise LoadwareError("manifest.json 解析失败: %s" % exc)
    return manifest


def _validate_manifest(manifest):
    if not isinstance(manifest, dict):
        raise LoadwareError("manifest 必须是 JSON 对象")
    if manifest.get("format") != 1:
        raise LoadwareError("不支持的包格式: %r" % manifest.get("format"))
    name = manifest.get("name")
    version = manifest.get("version")
    kind = manifest.get("kind")
    arch = manifest.get("arch", "aarch64")
    if not isinstance(name, str) or not NAME_RE.match(name):
        raise LoadwareError("非法软件名: %r" % name)
    if not isinstance(version, str) or not VERSION_RE.match(version):
        raise LoadwareError("非法版本号: %r" % version)
    if kind not in KINDS:
        raise LoadwareError("未知软件类型: %r" % kind)
    if arch not in ("aarch64", "arm64", "all"):
        raise LoadwareError("架构不匹配: %r（本机 aarch64）" % arch)
    if not isinstance(manifest.get("description", ""), str):
        raise LoadwareError("description 必须是字符串")
    return manifest


def verify_package(pkg_path):
    """完整校验一个 .lwpkg，返回 dict（不抛异常）。"""
    result = {
        "ok": False,
        "path": pkg_path,
        "file": os.path.basename(pkg_path),
        "size": 0,
        "sha256": "",
        "sha256_expected": None,
        "sha256_ok": False,
        "manifest": None,
        "payload_bytes": 0,
        "members": 0,
        "errors": [],
        "warnings": [],
    }
    if not os.path.isfile(pkg_path):
        result["errors"].append("文件不存在")
        return result
    result["size"] = os.path.getsize(pkg_path)

    expected, sidecar = _read_sidecar(pkg_path)
    if sidecar is None:
        result["errors"].append("缺少校验文件 %s" % os.path.basename(pkg_path + ".sha256"))
    else:
        result["sha256_expected"] = expected
        if not expected or not SHA_RE.match(expected):
            result["errors"].append("校验文件格式非法")
    try:
        actual = sha256_file(pkg_path)
        result["sha256"] = actual
        if expected and actual == expected:
            result["sha256_ok"] = True
        elif expected:
            result["errors"].append("SHA256 不匹配")
    except OSError as exc:
        result["errors"].append("读取失败: %s" % exc)
        return result

    try:
        with tarfile.open(pkg_path, "r:gz") as tar:
            manifest = _manifest_from_tar(tar)
            result["manifest"] = manifest
            try:
                _validate_manifest(manifest)
            except LoadwareError as exc:
                result["errors"].append(str(exc))
            members = tar.getmembers()
            if len(members) > MAX_MEMBERS:
                result["errors"].append("成员数量超限")
            total = 0
            has_payload = False
            for member in members:
                result["members"] += 1
                if not safe_member_name(member.name):
                    result["errors"].append("非法路径: %s" % member.name)
                    continue
                if member.name == "manifest.json":
                    continue
                if not member.name.startswith("payload/"):
                    result["warnings"].append("忽略非 payload 成员: %s" % member.name)
                    continue
                if member.issym() or member.islnk() or member.ischr() or member.isblk() or member.isfifo():
                    result["errors"].append("不允许的成员类型: %s" % member.name)
                    continue
                if member.isfile():
                    total += member.size
                    has_payload = True
            result["payload_bytes"] = total
            if total > MAX_PAYLOAD:
                result["errors"].append("解包后体积超限")
            if not has_payload:
                result["warnings"].append("payload 为空")
    except (tarfile.TarError, OSError, EOFError) as exc:
        result["errors"].append("归档损坏: %s" % exc)

    result["ok"] = not result["errors"]
    return result


def discover(verify=True):
    """扫描仓库，返回按名称/版本排序的包列表。"""
    ensure_dirs()
    names = sorted(
        n for n in os.listdir(REPO_DIR)
        if n.endswith(".lwpkg") and os.path.isfile(os.path.join(REPO_DIR, n))
    )
    state = load_state()
    active = state.get("active", {})
    previous = state.get("previous", {})
    packages = []
    for filename in names:
        path = os.path.join(REPO_DIR, filename)
        if verify:
            item = verify_package(path)
            manifest = item.get("manifest") or {}
        else:
            item = {"ok": True, "errors": [], "warnings": [], "manifest": None,
                    "sha256_ok": None, "size": os.path.getsize(path)}
            manifest = {}
            try:
                with tarfile.open(path, "r:gz") as tar:
                    manifest = _manifest_from_tar(tar)
                    item["manifest"] = manifest
            except Exception:
                item["ok"] = False
                item["errors"] = ["无法读取 manifest"]
        name = manifest.get("name") or filename
        version = manifest.get("version") or "?"
        installed = os.path.isdir(os.path.join(APPS_DIR, name, version))
        packages.append({
            "file": filename,
            "path": path,
            "name": name,
            "version": version,
            "kind": manifest.get("kind", "unknown"),
            "kind_label": KIND_LABELS.get(manifest.get("kind"), "未知"),
            "arch": manifest.get("arch", "?"),
            "description": manifest.get("description", ""),
            "release_notes": manifest.get("release_notes", ""),
            "entrypoint": manifest.get("entrypoint", ""),
            "installed_size_kb": manifest.get("installed_size_kb", 0),
            "size": item.get("size", 0),
            "sha256": item.get("sha256", ""),
            "sha256_ok": item.get("sha256_ok", False),
            "valid": item.get("ok", False),
            "errors": item.get("errors", []),
            "warnings": item.get("warnings", []),
            "installed": installed,
            "active": active.get(name) == version,
            "previous": previous.get(name) == version,
            "status": _status_for(active.get(name), version, installed, item.get("ok", False)),
        })
    packages.sort(key=lambda p: (p["name"], version_key(p["version"])))
    return packages


def _status_for(active_version, version, installed, valid):
    if not valid:
        return "校验失败"
    if active_version == version:
        return "已激活"
    if installed:
        return "已安装"
    return "可安装"


# --------------------------------------------------------------------------
# 安装 / 回滚
# --------------------------------------------------------------------------

def _emit(progress, phase, pct, msg):
    if progress is not None:
        try:
            progress(phase, int(pct), msg)
        except Exception:
            pass


def _extract_payload(pkg_path, manifest, dest, progress=None):
    """把 payload/ 下的内容安全解包到 dest，返回文件数。"""
    os.makedirs(dest, exist_ok=True)
    with tarfile.open(pkg_path, "r:gz") as tar:
        members = [m for m in tar.getmembers() if m.name.startswith("payload/")]
        total = sum(m.size for m in members if m.isfile()) or 1
        done = 0
        count = 0
        for member in members:
            if not safe_member_name(member.name):
                raise LoadwareError("拒绝非法路径: %s" % member.name)
            rel = member.name[len("payload/"):]
            if not rel:
                continue
            target = os.path.join(dest, rel)
            if member.isdir():
                os.makedirs(target, 0o755, exist_ok=True)
                continue
            if not member.isfile():
                raise LoadwareError("拒绝非普通文件: %s" % member.name)
            parent = os.path.dirname(target)
            if parent:
                os.makedirs(parent, 0o755, exist_ok=True)
            src = tar.extractfile(member)
            if src is None:
                continue
            mode = 0o755 if (member.mode & 0o111) else 0o644
            with open(target, "wb") as out:
                while True:
                    chunk = src.read(65536)
                    if not chunk:
                        break
                    out.write(chunk)
                    done += len(chunk)
                    if progress is not None:
                        pct = 12 + (done / float(total)) * 60.0
                        _emit(progress, "解包", pct, rel)
            os.chmod(target, mode)
            count += 1
    return count


def _activate(name, version):
    """原子切换 apps/<name>/current -> <version>。"""
    base = os.path.join(APPS_DIR, name)
    os.makedirs(base, 0o755, exist_ok=True)
    link = os.path.join(base, "current")
    tmp = link + ".new"
    try:
        os.unlink(tmp)
    except OSError:
        pass
    os.symlink(version, tmp)
    os.replace(tmp, link)


def install(target, progress=None, allow_downgrade=True):
    """安装并激活一个软件包。target 可以是路径或仓库中的名称。"""
    ensure_dirs()
    pkg_path = resolve(target)
    with locked():
        _emit(progress, "校验", 3, "读取软件包")
        info = verify_package(pkg_path)
        if not info["ok"]:
            detail = "; ".join(info["errors"])
            journal("install", info["file"], "", False, detail)
            raise LoadwareError("软件包校验失败: %s" % detail)
        manifest = info["manifest"]
        name = manifest["name"]
        version = manifest["version"]
        _emit(progress, "校验", 8, "%s %s SHA256 通过" % (name, version))

        need = info["payload_bytes"] * 2 + 1024 * 1024
        free = shutil.disk_usage(APPS_DIR).free
        if free < need:
            raise LoadwareError("磁盘空间不足: 需要 %s，可用 %s" %
                                (human_size(need), human_size(free)))

        staging = tempfile.mkdtemp(prefix="lw-", dir=STAGING_DIR)
        try:
            count = _extract_payload(pkg_path, manifest, staging, progress)
            _emit(progress, "部署", 76, "已解包 %d 个文件" % count)
            target_dir = os.path.join(APPS_DIR, name, version)
            if os.path.isdir(target_dir):
                shutil.rmtree(target_dir)
            os.makedirs(os.path.dirname(target_dir), 0o755, exist_ok=True)
            shutil.move(staging, target_dir)
            os.chmod(target_dir, 0o755)
            _emit(progress, "激活", 90, "切换 current -> %s" % version)

            state = load_state()
            old = state["active"].get(name)
            if old and old != version:
                state["previous"][name] = old
            state["active"][name] = version
            state["history"].append({
                "ts": now_iso(),
                "action": "install",
                "name": name,
                "version": version,
                "previous": old,
            })
            state["history"] = state["history"][-100:]
            save_state(state)
            _activate(name, version)
            journal("install", name, version, True, "payload=%d files=%d" %
                    (info["payload_bytes"], count))
            _emit(progress, "完成", 100, "%s %s 已激活" % (name, version))
            return {
                "name": name,
                "version": version,
                "previous": old,
                "files": count,
                "payload_bytes": info["payload_bytes"],
                "sha256": info["sha256"],
                "path": target_dir,
            }
        finally:
            if os.path.isdir(staging):
                shutil.rmtree(staging, ignore_errors=True)


def _installed_versions(name):
    base = os.path.join(APPS_DIR, name)
    if not os.path.isdir(base):
        return []
    versions = []
    for entry in os.listdir(base):
        if entry == "current" or entry.endswith(".new"):
            continue
        if os.path.isdir(os.path.join(base, entry)) and VERSION_RE.match(entry):
            versions.append(entry)
    versions.sort(key=version_key, reverse=True)
    return versions


def rollback(name, progress=None):
    """回滚到上一个已安装版本（或最高可用旧版本）。"""
    ensure_dirs()
    with locked():
        state = load_state()
        active = state["active"].get(name)
        versions = _installed_versions(name)
        if not versions:
            raise LoadwareError("%s 没有已安装版本" % name)
        previous = state["previous"].get(name)
        candidates = [v for v in versions if v != active]
        if previous in candidates:
            target = previous
        elif candidates:
            target = candidates[0]
        else:
            raise LoadwareError("%s 没有可回滚的其他版本" % name)
        _emit(progress, "回滚", 40, "目标版本 %s" % target)
        _activate(name, target)
        state["previous"][name] = active if active in versions else versions[0]
        state["active"][name] = target
        state["history"].append({
            "ts": now_iso(),
            "action": "rollback",
            "name": name,
            "version": target,
            "previous": active,
        })
        state["history"] = state["history"][-100:]
        save_state(state)
        journal("rollback", name, target, True, "from=%s" % active)
        _emit(progress, "完成", 100, "%s 已回滚到 %s" % (name, target))
        return {"name": name, "version": target, "previous": active}


def resolve(target):
    """把名称解析成仓库里的具体包路径（取最高版本）。"""
    if os.path.isfile(target):
        return os.path.abspath(target)
    filename = os.path.join(REPO_DIR, target)
    if os.path.isfile(filename):
        return filename
    matches = []
    if os.path.isdir(REPO_DIR):
        for entry in os.listdir(REPO_DIR):
            if not entry.endswith(".lwpkg"):
                continue
            path = os.path.join(REPO_DIR, entry)
            try:
                with tarfile.open(path, "r:gz") as tar:
                    manifest = _manifest_from_tar(tar)
            except Exception:
                continue
            if manifest.get("name") == target:
                matches.append((version_key(str(manifest.get("version", "0"))), path))
    if not matches:
        raise LoadwareError("仓库中找不到软件包: %s" % target)
    matches.sort()
    return matches[-1][1]


def status():
    state = load_state()
    pkgs = discover(verify=True)
    active = []
    for name, version in sorted(state.get("active", {}).items()):
        base = os.path.join(APPS_DIR, name, version)
        active.append({
            "name": name,
            "version": version,
            "installed": os.path.isdir(base),
            "previous": state.get("previous", {}).get(name),
            "versions": _installed_versions(name),
        })
    usage = shutil.disk_usage(APPS_DIR)
    return {
        "home": HOME,
        "repo": REPO_DIR,
        "apps": APPS_DIR,
        "active": active,
        "packages": pkgs,
        "disk": {"total": usage.total, "used": usage.used, "free": usage.free},
        "journal_entries": len(journal_tail(1000)),
    }


# --------------------------------------------------------------------------
# 命令行
# --------------------------------------------------------------------------

def _print_table(pkgs):
    print("%-18s %-10s %-8s %-9s %-10s %s" %
          ("名称", "版本", "类型", "大小", "状态", "校验"))
    print("-" * 74)
    for p in pkgs:
        check = "OK" if p["sha256_ok"] else "FAIL"
        print("%-18s %-10s %-8s %-9s %-10s %s" % (
            p["name"][:18], p["version"][:10], p["kind_label"],
            human_size(p["size"]), p["status"], check))
        if p["errors"]:
            for err in p["errors"]:
                print("    ! %s" % err)


def _progress_printer(phase, pct, msg):
    bar = "#" * int(pct / 4)
    sys.stdout.write("\r[%3d%%] %-4s %-40s %s" % (pct, phase, msg[:40], bar))
    sys.stdout.flush()
    if pct >= 100:
        sys.stdout.write("\n")


def main(argv=None):
    parser = argparse.ArgumentParser(prog="loadware", description="MRI 软件包加载器")
    parser.add_argument("--json", action="store_true", help="输出 JSON")
    sub = parser.add_subparsers(dest="command")

    sub.add_parser("list", help="列出仓库软件包")
    sub.add_parser("export", help="TSV 导出（供 C++ 前端使用）")
    sub.add_parser("status", help="显示激活状态")
    p_verify = sub.add_parser("verify", help="校验软件包")
    p_verify.add_argument("target", nargs="?", help="包名或路径")
    p_install = sub.add_parser("install", help="安装并激活软件包")
    p_install.add_argument("target", nargs="?", help="包名或路径")
    p_rollback = sub.add_parser("rollback", help="回滚软件包")
    p_rollback.add_argument("name")
    p_log = sub.add_parser("log", help="查看操作日志")
    p_log.add_argument("-n", type=int, default=20)

    args = parser.parse_args(argv)
    if not args.command:
        parser.print_help()
        return 1

    try:
        if args.command == "export":
            def clean(value):
                return str(value).replace("\t", " ").replace("\n", " ").replace("\r", " ")
            for pkg in discover(verify=True):
                fields = (pkg["name"], pkg["version"], pkg["kind_label"],
                          human_size(pkg["size"]), pkg["status"], pkg["file"],
                          "1" if pkg["active"] else "0",
                          "1" if pkg["installed"] else "0",
                          "1" if pkg["valid"] else "0",
                          pkg.get("description", ""), pkg.get("release_notes", ""))
                print("\t".join(clean(x) for x in fields))
            return 0

        if args.command == "list":
            pkgs = discover(verify=True)
            if args.json:
                print(json.dumps(pkgs, ensure_ascii=False, indent=2))
            else:
                _print_table(pkgs)
            return 0

        if args.command == "status":
            data = status()
            if args.json:
                print(json.dumps(data, ensure_ascii=False, indent=2))
            else:
                print("Loadware 主目录: %s" % data["home"])
                print("仓库: %s" % data["repo"])
                print("磁盘: 已用 %s / 可用 %s" % (human_size(data["disk"]["used"]),
                                             human_size(data["disk"]["free"])))
                print("\n已激活版本:")
                if not data["active"]:
                    print("  (无)")
                for item in data["active"]:
                    print("  %-18s %-10s 已安装版本: %s" %
                          (item["name"], item["version"], ", ".join(item["versions"]) or "-"))
                print("\n仓库软件包:")
                _print_table(data["packages"])
            return 0

        if args.command == "verify":
            targets = [args.target] if args.target else [
                os.path.join(REPO_DIR, n) for n in sorted(os.listdir(REPO_DIR))
                if n.endswith(".lwpkg")
            ]
            if not targets:
                print("仓库为空: %s" % REPO_DIR)
                return 1
            all_ok = True
            for target in targets:
                path = resolve(target)
                info = verify_package(path)
                all_ok = all_ok and info["ok"]
                if args.json:
                    print(json.dumps(info, ensure_ascii=False, indent=2))
                else:
                    print("%s %s: %s" % (
                        "OK  " if info["ok"] else "FAIL",
                        os.path.basename(path),
                        "校验通过" if info["ok"] else "; ".join(info["errors"])))
            return 0 if all_ok else 2

        if args.command == "install":
            if not args.target:
                print("请指定软件包", file=sys.stderr)
                return 1
            result = install(args.target, progress=None if args.json else _progress_printer)
            if args.json:
                print(json.dumps(result, ensure_ascii=False, indent=2))
            else:
                print("已安装并激活: %s %s" % (result["name"], result["version"]))
            return 0

        if args.command == "rollback":
            result = rollback(args.name, progress=None if args.json else _progress_printer)
            if args.json:
                print(json.dumps(result, ensure_ascii=False, indent=2))
            else:
                print("已回滚: %s -> %s" % (result["name"], result["version"]))
            return 0

        if args.command == "log":
            entries = journal_tail(args.n)
            if args.json:
                print(json.dumps(entries, ensure_ascii=False, indent=2))
            else:
                for entry in entries:
                    print("%s  %-8s %-16s %-10s %s" % (
                        entry.get("ts", ""), entry.get("action", ""),
                        entry.get("name", ""), entry.get("version", ""),
                        "OK" if entry.get("ok") else "FAIL " + entry.get("detail", "")))
            return 0
    except LoadwareError as exc:
        if args.json:
            print(json.dumps({"ok": False, "error": str(exc)}, ensure_ascii=False))
        else:
            print("错误: %s" % exc, file=sys.stderr)
        return 1
    return 1


if __name__ == "__main__":
    sys.exit(main())
