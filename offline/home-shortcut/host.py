#!/usr/bin/env python3
# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Offline SSH helper: explicit actions, verified Mac backup before installing, no automatic reboot."""

import argparse
import atexit
import hashlib
import ipaddress
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from datetime import datetime
from pathlib import Path

HERE = Path(__file__).resolve().parent
BACKUP = "/var/local/data/AA/home-shortcut-backup-v3"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify(directory, manifest):
    lines = manifest.read_text().splitlines()
    if not lines:
        raise RuntimeError("Empty checksum manifest: " + str(manifest))
    for line in lines:
        expected, relative = line.split(maxsplit=1)
        path = Path(relative)
        if path.is_absolute() or ".." in path.parts:
            raise RuntimeError("Invalid checksum path")
        item = directory / path
        if item.is_symlink() or not item.is_file() or digest(item) != expected:
            raise RuntimeError("Checksum mismatch: " + relative)


class Tee:
    def __init__(self, terminal, log):
        self.terminal = terminal
        self.log = log

    def write(self, value):
        self.log.write(value)
        return self.terminal.write(value)

    def flush(self):
        self.log.flush()
        self.terminal.flush()


class Connection:
    def __init__(self, host):
        ipaddress.IPv4Address(host)
        self.temp = tempfile.TemporaryDirectory(prefix="home-shortcut-", dir="/tmp")
        self.options = [
            "-o",
            "ControlPath=" + self.temp.name + "/s",
            "-o",
            "ConnectTimeout=8",
            "-o",
            "ServerAliveInterval=5",
            "-o",
            "ServerAliveCountMax=3",
        ]
        self.dest = "root@" + host
        subprocess.run(["ssh", *self.options, "-o", "StrictHostKeyChecking=ask", "-MNf", self.dest], check=True)
        atexit.register(self.close)

    def run(self, command, check=True):
        return subprocess.run(
            ["ssh", *self.options, self.dest, command],
            check=check,
            text=True,
            errors="replace",
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=45,
        )

    def get(self, source, destination):
        subprocess.run(
            ["scp", "-O", "-r", *self.options, self.dest + ":" + source, str(destination)], check=True, timeout=120
        )

    def stage(self):
        remote = "/tmp/home-shortcut-v3-" + os.urandom(5).hex()
        self.run("umask 077; mkdir " + shlex.quote(remote))
        subprocess.run(
            ["scp", "-O", "-r", *self.options, str(HERE / "kit"), self.dest + ":" + remote + "/"],
            check=True,
            timeout=120,
        )
        checks = ["set -eu"]
        for item in sorted((HERE / "kit").rglob("*")):
            if item.is_file():
                target = shlex.quote(remote + "/kit/" + str(item.relative_to(HERE / "kit")))
                checks.append(
                    "actual=$(openssl dgst -sha256 " + target + '); [ "${actual##* }" = ' + digest(item) + " ]"
                )
        self.run("\n".join(checks))
        return remote + "/kit"

    def close(self):
        if self.temp is not None:
            try:
                subprocess.run(
                    ["ssh", *self.options, "-O", "exit", self.dest],
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                    timeout=10,
                )
            except (OSError, subprocess.SubprocessError):
                pass  # Closing an already lost control connection must not hide the action result.
            finally:
                self.temp.cleanup()
                self.temp = None


def worker(conn, remote, action, session, completion="PLUGIN_AND_NAV_READER_VERIFIED_ROOT_RO_FULL_HU_REBOOT_REQUIRED"):
    body = "sh " + shlex.quote(remote + "/remote.sh") + " " + action
    body += '; rc=$?; printf "%s\\n" "$rc" >' + shlex.quote(remote + "/reports/worker.exit")
    launch = "sh -c " + shlex.quote(body) + " >" + remote + "/reports/worker.log 2>&1 </dev/null &"
    conn.run(
        "mkdir -p "
        + remote
        + "/reports; if command -v nohup >/dev/null 2>&1; then nohup "
        + launch
        + " else busybox nohup "
        + launch
        + " fi"
    )
    print("[RUNNING] Writer started. Do not reboot or start a second writer.", flush=True)
    observe_worker(conn, remote, session, completion)


def observe_worker(conn, remote, session, completion="PLUGIN_AND_NAV_READER_VERIFIED_ROOT_RO_FULL_HU_REBOOT_REQUIRED"):
    deadline = time.monotonic() + 120
    shown = ""
    while time.monotonic() < deadline:
        try:
            log = conn.run("cat " + remote + "/reports/worker.log 2>/dev/null || :").stdout
            if log != shown:
                print(log[len(shown) :] if log.startswith(shown) else log, end="", flush=True)
                shown = log
            result = conn.run(
                "if [ -f " + remote + "/reports/worker.exit ]; then cat " + remote + "/reports/worker.exit; fi"
            )
        except (OSError, subprocess.SubprocessError) as error:
            raise RuntimeError(
                "SSH lost. Writer may still run. Its log is " + remote + "/reports/worker.log"
            ) from error
        if result.stdout.strip():
            code = int(result.stdout.strip())
            conn.get(remote + "/reports", session)
            final_log = (session / "reports/worker.log").read_text()
            if final_log != shown:
                print(final_log[len(shown) :] if final_log.startswith(shown) else final_log, end="", flush=True)
            print("[FINISHED] Writer exit=" + str(code), flush=True)
            if code:
                raise RuntimeError("Writer failed. Backup retained; see reports. Do not enable the button.")
            if completion not in final_log:
                raise RuntimeError("Writer exited without verified read-only completion. Collect logs before reboot.")
            return
        time.sleep(1)
    raise RuntimeError("Writer has not completed. Read " + remote + "/reports/worker.log before any next action.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "action",
        choices=[
            "local",
            "check",
            "install",
            "diagnose",
            "enable",
            "disable",
            "restore",
            "collect",
            "nav-enable",
            "nav-disable",
            "status",
            "resume",
            "restore-nav",
            "service-install",
            "service-restore",
            "carlife-enable",
            "carlife-disable",
        ],
    )
    parser.add_argument("host", nargs="?", default="169.254.1.0")
    args = parser.parse_args()
    os.umask(0o077)
    verify(HERE, HERE / "SHA256SUMS")
    for tool in ["ssh", "scp"]:
        if not shutil.which(tool):
            raise RuntimeError("Missing local tool: " + tool)
    if args.action == "local":
        print("LOCAL_READY: all files verified; no internet or downloads are needed at the car.")
        return 0
    session = HERE / "reports" / (datetime.now().strftime("%Y%m%d-%H%M%S-%f") + "-" + args.action)
    session.mkdir(parents=True)
    log = (session / "console.log").open("a", buffering=1)
    sys.stdout = Tee(sys.stdout, log)
    print("REPORT_SESSION: " + str(session), flush=True)
    print(
        "Offline kit: " + args.action + ". Enter the root password at the SSH prompt (input is invisible).", flush=True
    )
    conn = Connection(args.host)
    try:
        if args.action == "resume":
            records = sorted(
                p
                for p in (HERE / "reports").glob("*-*/connection.txt")
                if p.parent.name.endswith(("-install", "-restore", "-restore-nav", "-service-install", "-service-restore"))
            )
            if not records:
                raise RuntimeError("No prior install/restore session found; use 07-collect.")
            record = records[-1].read_text()
            values = dict(line.split("=", 1) for line in record.splitlines())
            if values.get("host") != args.host:
                raise RuntimeError("Previous writer used a different HU address")
            remote = values["remote_stage"]
            if not re.fullmatch(r"/tmp/home-shortcut-v3-[0-9a-f]{10}/kit", remote):
                raise RuntimeError("Invalid previous stage path")
            print("[OBSERVE ONLY] Previous writer: " + remote, flush=True)
            observe_worker(conn, remote, session, values.get("completion", "PLUGIN_AND_NAV_READER_VERIFIED_ROOT_RO_FULL_HU_REBOOT_REQUIRED"))
            return 0
        print("[UPLOAD] Copying the kit folder to HU RAM and verifying every file...", flush=True)
        remote = conn.stage()
        completion = ("SERVICE_VERIFIED_ROOT_RO_NO_HU_REBOOT_REQUIRED" if args.action.startswith("service-")
                      else "PLUGIN_AND_NAV_READER_VERIFIED_ROOT_RO_FULL_HU_REBOOT_REQUIRED")
        (session / "connection.txt").write_text(
            "remote_stage=" + remote + "\nbackup=" + BACKUP + "\nhost=" + args.host + "\ncompletion=" + completion + "\n"
        )
        if args.action in ("install", "service-install"):
            prepare_action = "service-prepare" if args.action == "service-install" else "prepare"
            backup = "/var/local/data/AA/combined-service-backup-20261112" if args.action == "service-install" else BACKUP
            result = conn.run("sh " + remote + "/remote.sh " + prepare_action, check=False)
            (session / "prepare.log").write_text(result.stdout)
            print(result.stdout)
            if result.returncode:
                raise RuntimeError("Preparation refused; system plugin was not replaced.")
            conn.get(backup, session)
            saved = session / Path(backup).name
            verify(saved, saved / "SHA256SUMS")
            print("MAC_BACKUP_VERIFIED: " + str(saved), flush=True)
        if args.action in ("service-install", "service-restore"):
            worker(conn, remote, args.action, session, "SERVICE_VERIFIED_ROOT_RO_NO_HU_REBOOT_REQUIRED")
            print("NEXT: service updated; Start AA. If the plugin was also replaced, complete its HU reboot first.")
        elif args.action in ("install", "restore", "restore-nav"):
            worker(conn, remote, args.action, session)
            print(
                "NEXT: fully reboot HU and reconnect. For install: Start AA, then 15-carlife-enable. "
                "For restore/restore-nav: check restored AA/NAV."
            )
        else:
            result = conn.run("sh " + remote + "/remote.sh " + args.action, check=False)
            (session / (args.action + ".log")).write_text(result.stdout)
            print(result.stdout)
            try:
                conn.get(remote + "/reports", session)
            except (OSError, subprocess.SubprocessError):
                print("Could not copy reports; remote path: " + remote + "/reports")
            if result.returncode:
                raise RuntimeError("Step did not pass. Follow the STOP message above; no success is implied.")
        print("REPORTS: " + str(session))
    finally:
        print("REPORTS: " + str(session), flush=True)
        conn.close()
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (RuntimeError, ValueError, OSError, subprocess.SubprocessError) as error:
        print("STOP: " + str(error), flush=True)
        raise SystemExit(1) from error
