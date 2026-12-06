#!/usr/bin/env python3
# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Repeatable local checks. Never connects to a car or changes another working copy."""

import hashlib
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "usb-artifacts"
SESSION = [
    "core/usb_transport.cpp",
    "core/aa_transport.cpp",
    "core/aa_session.cpp",
    "core/aa_channels.cpp",
    "core/aa_messages.cpp",
    "core/car_inbox.cpp",
    "core/aa_frame.cpp",
    "core/aa_tls.cpp",
    "core/sdr_builder.cpp",
    "core/crash_handler.cpp",
]


def run_logged(name, command):
    with (OUT / (name + ".log")).open("w") as log:
        result = subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=False)
    if result.returncode:
        raise RuntimeError(f"{name}: exit {result.returncode}; see {OUT / (name + '.log')}")
    print(f"PASS {name}", flush=True)
    return dict(name=name, command=list(map(str, command)), exit=result.returncode)


def main():
    OUT.mkdir(exist_ok=True)
    (OUT / "host").mkdir(exist_ok=True)
    flags = [
        "c++",
        "-std=c++11",
        "-O1",
        "-g",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-pthread",
        "-Iplatform",
        "-Icore",
        "-Icore/include",
    ]
    tls = [
        "-Wno-deprecated-declarations",
        "-I/opt/homebrew/opt/openssl@3/include",
        "-L/opt/homebrew/opt/openssl@3/lib",
        "-lssl",
        "-lcrypto",
    ]
    supervisor_flags = []
    if sys.platform == "darwin":
        # Only a data-layout header is adapted for host tests; native ARM tests use unchanged Linux headers.
        headers = OUT / "host-headers"
        headers.mkdir(exist_ok=True)
        elf = (
            ROOT.parents[2]
            / "entrynav2-qemu/lab/vendor/qemu-lab/system/artifacts/native-wayland-build/sysroot/usr/include/elf.h"
        )
        text = elf.read_text().replace("#include <features.h>", "#include <sys/cdefs.h>")
        (headers / "elf.h").write_text(text)
        supervisor_flags = ["-I" + str(headers), "-DSOCK_CLOEXEC=0"]
    cases = [
        (
            "transport-policy",
            ["tests/test_transport_policy.cpp", "platform/transport_policy.cpp", "core/usb_transport.cpp"],
            [],
        ),
        (
            "supervisor-recovery",
            [
                "tests/test_supervisor.cpp",
                "platform/transport_policy.cpp",
                "core/usb_transport.cpp",
                "platform/alps_spp_codec.cpp",
            ],
            [],
        ),
        (
            "auto-supervisor",
            [
                "tests/test_auto_supervisor.cpp",
                "platform/transport_policy.cpp",
                "core/usb_transport.cpp",
                "platform/alps_spp_codec.cpp",
            ],
            [],
        ),
        ("usb-transport", ["tests/test_usb_transport.cpp", "core/usb_transport.cpp"], []),
        ("aa-frame", ["tests/test_aa_frame.cpp", "core/aa_frame.cpp"], []),
        ("aa-messages", ["tests/test_aa_messages.cpp", "core/aa_messages.cpp"], []),
        ("sdr-golden", ["tests/test_sdr_g20.cpp", "core/sdr_builder.cpp", "platform/evo_sdr_sensors.cpp"], []),
        ("evo-sdr", ["tests/test_evo_sdr.cpp", "core/sdr_builder.cpp", "platform/evo_sdr_sensors.cpp"], []),
        (
            "wireless-phone",
            ["tests/test_wireless_phone.cpp", "core/wireless_setup.cpp"],
            ["tests/fixtures/wireless_phone.golden"],
        ),
        ("session-phone", ["tests/test_session_phone.cpp", *SESSION], ["tests/fixtures/session_phone.golden"]),
        ("session-silence", ["tests/test_session_silence.cpp", *SESSION], []),
        ("session-usb-io", ["tests/test_usb_session_io.cpp", *SESSION], []),
    ]
    results = []
    for name, sources, args in cases:
        binary = OUT / "host" / name
        extra = tls if name.startswith("session-") else []
        if name in ("supervisor-recovery", "auto-supervisor"):
            extra = [*supervisor_flags, "-Wno-unused-function"]
        results.append(run_logged(name + "-build", [*flags, *sources, *extra, "-o", str(binary)]))
        if name == "wireless-phone" and sys.platform == "darwin":
            results.append(dict(name=name, skipped="macOS has no AF_UNIX SOCK_SEQPACKET; run ARM fixture on Linux"))
        else:
            results.append(run_logged(name, [str(binary), *args]))
        if name == "session-phone":
            results.append(run_logged("session-phone-usb", [str(binary), *args, "--usb"]))
    results.append(run_logged("verify-core", ["python3", "tools/verify_core.py"]))
    results.append(run_logged("diff-check", ["git", "diff", "--check"]))
    golden = ROOT / "tests/fixtures/session_phone.golden"
    report = dict(
        environment="macOS host; fake USB/phone, no physical projection",
        results=results,
        session_fixture_sha256=hashlib.sha256(golden.read_bytes()).hexdigest(),
    )
    (OUT / "host-results.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
