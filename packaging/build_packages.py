#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""构建 Loadware 示例软件包 (.lwpkg) 并可选地生成预览目录。"""

import argparse
import hashlib
import io
import json
import os
import shutil
import sys
import tarfile

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(BASE, "packages")

FIXED_MTIME = 1733097600  # 2024-12-02 00:00:00 UTC，保证可复现

PACKAGES = [
    {
        "manifest": {
            "format": 1,
            "name": "mr-console",
            "version": "2.4.1",
            "kind": "application",
            "arch": "aarch64",
            "entrypoint": "bin/mr-console",
            "description": "MR-8000 主控台应用（患者管理 / 检查流程 / 扫描控制）",
            "release_notes": "稳定版本：优化患者登记流程；修复 DICOM 导出偶发超时；降低待机内存占用。",
        },
        "payload": {
            "bin/mr-console": ("#!/bin/sh\necho \"MR-8000 console 2.4.1\"\n", 0o755),
            "conf/console.ini": ("[console]\nversion=2.4.1\nlanguage=zh_CN\nlog_level=info\n", 0o644),
            "share/ui/theme.json": ('{"theme":"dark-teal","density":"compact"}\n', 0o644),
            "share/protocols/head_routine.json": (
                '{"protocol":"head_routine","sequences":["t1w_ax","t2w_ax","flair","dwi"]}\n', 0o644),
        },
    },
    {
        "manifest": {
            "format": 1,
            "name": "mr-console",
            "version": "2.5.0",
            "kind": "application",
            "arch": "aarch64",
            "entrypoint": "bin/mr-console",
            "description": "MR-8000 主控台应用（患者管理 / 检查流程 / 扫描控制）",
            "release_notes": "新增 DWI 序列模板；重建队列并行度提升 30%；支持 Loadware 页面内一键回滚；修复协议切换卡顿。",
        },
        "payload": {
            "bin/mr-console": ("#!/bin/sh\necho \"MR-8000 console 2.5.0\"\n", 0o755),
            "conf/console.ini": ("[console]\nversion=2.5.0\nlanguage=zh_CN\nlog_level=info\nparallel_recon=4\n", 0o644),
            "share/ui/theme.json": ('{"theme":"dark-teal","density":"compact","animation":"smooth"}\n', 0o644),
            "share/protocols/head_routine.json": (
                '{"protocol":"head_routine","sequences":["t1w_ax","t2w_ax","flair","dwi","ep2d_diff"]}\n', 0o644),
            "share/protocols/dwi.json": (
                '{"protocol":"dwi","b_values":[0,500,1000],"directions":30,"tractography":true}\n', 0o644),
        },
    },
    {
        "manifest": {
            "format": 1,
            "name": "mr-seq-epi",
            "version": "1.8.2",
            "kind": "sequence",
            "arch": "aarch64",
            "entrypoint": "sequences/ep2d_diff.json",
            "description": "EPI 弥散序列包（回波平面成像 / 多层同时激发）",
            "release_notes": "缩短最小 TE 至 78 ms；新增多层同时激发选项；修正层间干扰导致的伪影；支持 b=2000。",
        },
        "payload": {
            "sequences/ep2d_diff.json": (
                '{"sequence":"ep2d_diff","tr":4500,"te":92,"flip":90,"slices":24,"b_values":[0,1000]}\n', 0o644),
            "sequences/ep2d_calib.json": (
                '{"sequence":"ep2d_calib","tr":3000,"te":30,"slices":3,"averages":1}\n', 0o644),
            "README.txt": ("EPI sequence package 1.8.2\nRequires gradient firmware >= 3.0.0\n", 0o644),
        },
    },
    {
        "manifest": {
            "format": 1,
            "name": "gradient-fw",
            "version": "3.1.0",
            "kind": "firmware",
            "arch": "aarch64",
            "entrypoint": "firmware/gradient.bin",
            "description": "梯度放大器控制固件（爬升率 / 过温保护 / 线性度校准）",
            "release_notes": "提升爬升率线性度；过温保护阈值调整至 68°C；加载前请确认磁体冷却稳定、氦液位高于 70%。",
        },
        "payload": {
            "firmware/gradient.bin": (
                "GRAD-FW 3.1.0\nbuild=2024-11-28\nslew=200T/m/s\nlinearity=0.02%\n", 0o644),
            "firmware/gradient.sha256": (
                "9f2c1e7d4b6a8c0e5f3d1b7a9c2e4f6081a3c5e7d9b1f3a5c7e9d1b3f5a7c9e1\n", 0o644),
            "README.txt": ("Gradient amplifier firmware 3.1.0\nLoad only when cryostat is stable.\n", 0o644),
        },
    },
    {
        "manifest": {
            "format": 1,
            "name": "mr-recon",
            "version": "1.3.0",
            "kind": "reconstruction",
            "arch": "aarch64",
            "entrypoint": "bin/mr-recon",
            "description": "图像重建引擎（FFT / 并行成像 / 快速自旋回波）",
            "release_notes": "快速自旋回波重建加速 1.7x；新增 GRAPPA 因子 3；显存占用降低 18%。",
        },
        "payload": {
            "bin/mr-recon": ("#!/bin/sh\necho \"MR recon engine 1.3.0\"\n", 0o755),
            "conf/recon.ini": ("[recon]\ngrappa=3\nfft=auto\ncache_mb=512\n", 0o644),
        },
    },
]


def _add_bytes(tar, name, data, mode=0o644):
    if isinstance(data, str):
        data = data.encode("utf-8")
    info = tarfile.TarInfo(name)
    info.size = len(data)
    info.mode = mode
    info.mtime = FIXED_MTIME
    info.uid = 0
    info.gid = 0
    info.uname = "root"
    info.gname = "root"
    tar.addfile(info, io.BytesIO(data))


def build_one(spec, out_dir):
    manifest = dict(spec["manifest"])
    payload = spec["payload"]
    total = sum(len(v[0].encode("utf-8")) for v in payload.values())
    manifest["installed_size_kb"] = max(1, (total + 1023) // 1024)
    manifest["build"] = "2024-12-02"

    filename = "%s-%s.lwpkg" % (manifest["name"], manifest["version"])
    path = os.path.join(out_dir, filename)
    with tarfile.open(path, "w:gz") as tar:
        _add_bytes(tar, "manifest.json",
                   json.dumps(manifest, ensure_ascii=False, indent=2, sort_keys=True) + "\n")
        for rel, (content, mode) in sorted(payload.items()):
            _add_bytes(tar, "payload/" + rel, content, mode)

    digest = hashlib.sha256(open(path, "rb").read()).hexdigest()
    with open(path + ".sha256", "w") as fh:
        fh.write("%s  %s\n" % (digest, filename))
    print("built %-28s %6d bytes  sha256=%s" % (filename, os.path.getsize(path), digest[:16]))
    return path, manifest


def seed_preview(home, built):
    """生成预览用 Loadware 主目录，并激活 mr-console 2.4.1。"""
    repo = os.path.join(home, "loadware", "repo")
    os.makedirs(repo, exist_ok=True)
    for path, _ in built:
        shutil.copy2(path, repo)
        shutil.copy2(path + ".sha256", repo)
    env = dict(os.environ, MR_HMI_HOME=home)
    src = os.path.join(BASE, "src")
    import subprocess
    target = os.path.join(repo, "mr-console-2.4.1.lwpkg")
    subprocess.check_call(
        [sys.executable, os.path.join(src, "loadware.py"), "install", target],
        env=env, stdout=subprocess.DEVNULL)
    print("preview seeded at %s" % home)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default=OUT_DIR)
    parser.add_argument("--seed", help="同时生成预览目录并激活 mr-console 2.4.1")
    args = parser.parse_args()

    os.makedirs(args.out, exist_ok=True)
    built = []
    for spec in PACKAGES:
        built.append(build_one(spec, args.out))
    print("\n%d packages -> %s" % (len(built), args.out))
    if args.seed:
        seed_preview(args.seed, built)


if __name__ == "__main__":
    main()
