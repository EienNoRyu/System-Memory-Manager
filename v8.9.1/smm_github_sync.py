#!/usr/bin/env python3
"""Unified single-script GitHub CI/CD controller for System Memory Manager."""
import argparse
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import urllib.request
import zipfile

UA = "Mozilla/5.0 (compatible; Google-Agent; +https://developers.google.com/crawling/docs/crawlers-fetchers/google-agent)"

def load_cfg(path: pathlib.Path):
    if not path.exists():
        sys.exit(f"Token config not found: {path}")
    return json.loads(path.read_text(encoding="utf-8"))

def gh_api(url: str, token: str, method: str = "GET", payload=None):
    hdr = {"Authorization": f"Bearer {token}", "Accept": "application/vnd.github+json", "User-Agent": UA}
    data = None
    if payload is not None:
        hdr["Content-Type"] = "application/json"
        data = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(url, data=data, headers=hdr, method=method)
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.loads(r.read().decode("utf-8"))

def cmd_status(cfg):
    repo = cfg["repo"]
    tok  = cfg["token"]
    runs = gh_api(f"https://api.github.com/repos/{repo}/actions/runs?per_page=5", tok)
    print(f"=== {repo} Latest Workflow Runs ===")
    for run in runs.get("workflow_runs", []):
        print(f"  #{run['run_number']} | {run['status']} / {run['conclusion']} | {run['head_branch']} | {run['html_url']}")
    try:
        rel = gh_api(f"https://api.github.com/repos/{repo}/releases/latest", tok)
        print(f"Latest Release: {rel['tag_name']} -> {rel['html_url']}")
    except Exception:
        print("Latest Release: (none yet)")

def cmd_pull_release(cfg, dest: pathlib.Path):
    repo = cfg["repo"]
    tok  = cfg["token"]
    rel = gh_api(f"https://api.github.com/repos/{repo}/releases/latest", tok)
    asset = next((a for a in rel.get("assets", []) if a["name"].endswith("_Win64.zip")), None)
    if not asset:
        sys.exit("No Win64 release zip found.")
    dest.mkdir(parents=True, exist_ok=True)
    zpath = dest / asset["name"]
    req = urllib.request.Request(asset["browser_download_url"], headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=120) as r, zpath.open("wb") as f:
        f.write(r.read())
    sha = hashlib.sha256(zpath.read_bytes()).hexdigest()
    print(f"Downloaded {zpath.name} ({zpath.stat().st_size:,} bytes, SHA256={sha})")
    with zipfile.ZipFile(zpath) as zf:
        for info in zf.infolist():
            # Preserve local user config & logs on hot-update
            if pathlib.Path(info.filename).name.lower() in {"config.ini", "system_memory_manager.log"}:
                continue
            zf.extract(info, dest)
    print(f"Extracted safely to {dest} (preserving config.ini & logs).")

def cmd_publish(cfg, tag: str, message: str):
    repo = cfg["repo"]
    tok  = cfg["token"]
    branch = "Master" if cfg.get("branch", "Master").lower() == "master" else cfg.get("branch", "Master")
    subprocess.run(["git", "add", "-A"], check=True)
    subprocess.run(["git", "commit", "-m", message], check=False)
    remote = f"https://x-access-token:{tok}@github.com/{repo}.git"
    subprocess.run(["git", "push", remote, f"HEAD:{branch}"], check=True)
    if tag:
        subprocess.run(["git", "tag", "-f", tag], check=True)
        subprocess.run(["git", "push", "-f", remote, f"refs/tags/{tag}"], check=True)
    print(f"Published branch={branch} tag={tag} to {repo}.")

def main():
    ap = argparse.ArgumentParser(description="System Memory Manager GitHub CI/CD Controller")
    ap.add_argument("--config", default="/working_dir/.shared_gdrive_vault/github_token - System-Memory-Manager.json")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("status")
    p_pub = sub.add_parser("publish")
    p_pub.add_argument("--tag", default="")
    p_pub.add_argument("--message", default="Release update")
    p_pull = sub.add_parser("pull-release")
    p_pull.add_argument("--dest", default="./SystemMemoryManager_Latest")
    args = ap.parse_args()
    cfg = load_cfg(pathlib.Path(args.config))
    if args.cmd == "status":
        cmd_status(cfg)
    elif args.cmd == "publish":
        cmd_publish(cfg, args.tag, args.message)
    elif args.cmd == "pull-release":
        cmd_pull_release(cfg, pathlib.Path(args.dest))

if __name__ == "__main__":
    main()
