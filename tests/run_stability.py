# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Compile/run focused socket regressions locally; never accesses a phone or car."""

import argparse
import hashlib
import json
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SESSION = [
    "core/aa_session.cpp",
    "core/aa_channels.cpp",
    "core/aa_messages.cpp",
    "core/aa_frame.cpp",
    "core/aa_tls.cpp",
    "core/car_inbox.cpp",
    "core/sdr_builder.cpp",
    "core/crash_handler.cpp",
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="c++")
    parser.add_argument("--ssl-prefix", type=Path)
    args = parser.parse_args()
    out = ROOT / "artifacts/stability"
    out.mkdir(parents=True, exist_ok=True)
    flags = [
        "-std=c++11",
        "-O1",
        "-g",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-pthread",
        "-Icore",
        "-Icore/include",
        "-Iplatform",
    ]
    ssl = ["-Wno-deprecated-declarations"]
    if args.ssl_prefix:
        ssl.extend(["-I" + str(args.ssl_prefix / "include"), "-L" + str(args.ssl_prefix / "lib")])
    cases = {
        "session-transport": (SESSION, [], True),
        "session-silence": (SESSION, [], True),
        "session-phone": (SESSION, ["tests/fixtures/session_phone.golden"], True),
        "wireless-recovery": (["platform/wireless_loop.cpp", "core/wireless_setup.cpp"], [], False),
        "aa-frame": (["core/aa_frame.cpp"], [], False),
    }
    report = {"scope": "host socket tests, no vehicle access", "tests": {}}
    for name, (sources, arguments, needs_ssl) in cases.items():
        binary = out / ("test-" + name)
        command = [args.cxx, *flags, "tests/test_" + name.replace("-", "_") + ".cpp", *sources]
        if needs_ssl:
            command.extend([*ssl, "-lssl", "-lcrypto"])
        command.extend(["-o", str(binary)])
        subprocess.run(command, cwd=ROOT, check=True)
        started = time.monotonic()
        with (out / (name + ".log")).open("w") as log:
            result = subprocess.run([str(binary), *arguments], cwd=ROOT, stdout=log, stderr=log, timeout=75)
        entry = {
            "build_command": command,
            "exit": result.returncode,
            "seconds": round(time.monotonic() - started, 2),
            "binary_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
        }
        report["tests"][name] = entry
        (out / "host-results.json").write_text(json.dumps(report, indent=2) + "\n")
        if result.returncode:
            raise SystemExit(f"FAIL {name}: see {out / (name + '.log')}")
        print("PASS " + name, flush=True)


if __name__ == "__main__":
    main()
