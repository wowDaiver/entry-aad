#!/usr/bin/env python3
# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Build isolated ARM daemon/supervisor and fake-bus tests using the existing SDK (not a 146 runtime proof)."""

import hashlib
import json
import re
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "usb-artifacts"
LAB = ROOT.parents[2] / "entrynav2-qemu/lab"
SDK = LAB / "vendor/qemu-lab/system/artifacts/native-wayland-build/sysroot"
CXX = LAB / "qemu-runtime/software/bin/cxx"
TLS = LAB / "vendor/qemu-lab/system/artifacts/hmi-aa-session/dependencies/tls/usr/include"
READELF = "/opt/homebrew/opt/llvm/bin/llvm-readelf"


def main():
    OUT.mkdir(exist_ok=True)
    flags = f"-std=gnu++0x -O2 -Wall -Wextra -march=armv7-a -mfpu=neon -mfloat-abi=hard -I{TLS}"
    command = [
        "make",
        "-j4",
        "daemon",
        "aa-supervisor",
        f"CXX={CXX}",
        f"SYSROOT={SDK}",
        "HDR_ROOT=usb-artifacts/headers/usr",
        f"CXXFLAGS={flags}",
    ]
    with (OUT / "arm-build.log").open("w") as log:
        subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
    payload = OUT / "payload"
    payload.mkdir(exist_ok=True)
    records = []
    for name in ("entry-aad", "aa-supervisor"):
        dest = payload / name
        shutil.copy2(ROOT / name, dest)
        elf = subprocess.check_output([READELF, "-h", "-d", "-V", "-A", str(dest)], text=True)
        (OUT / (name + "-elf.txt")).write_text(elf)
        versions = {}
        for family in ("GLIBC", "GLIBCXX", "CXXABI"):
            found = {m for m in re.findall(rf"\b{family}_([0-9.]+)", elf)}
            versions[family] = max(found, key=lambda v: tuple(map(int, v.split(".")))) if found else None
        if versions["GLIBC"] and tuple(map(int, versions["GLIBC"].split("."))) > (2, 15):
            raise RuntimeError("Newer glibc required")
        if (
            "Machine:                           ARM" not in elf
            or "Flags:                             0x5000400" not in elf
        ):
            raise RuntimeError("Not ARM EABI5 hard-float")
        records.append(
            dict(
                name=name,
                bytes=dest.stat().st_size,
                arm_eabi5_hard_float=True,
                sha256=hashlib.sha256(dest.read_bytes()).hexdigest(),
                versions=versions,
                needed=re.findall(r"Shared library: \[(.*?)\]", elf),
            )
        )
    fake = OUT / "usb-fake-test-arm"
    subprocess.run(
        [
            str(CXX),
            "-O1",
            "-g",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-Icore",
            "tests/test_usb_transport.cpp",
            "core/usb_transport.cpp",
            "-lpthread",
            "-lrt",
            "-o",
            str(fake),
        ],
        cwd=ROOT,
        check=True,
    )
    subprocess.run(
        [
            str(CXX),
            "-O1",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-Icore",
            "tools/check_usb_library.cpp",
            "core/usb_libusb.cpp",
            "-ldl",
            "-o",
            str(OUT / "usb-library-check-arm"),
        ],
        cwd=ROOT,
        check=True,
    )
    subprocess.run(
        [
            str(CXX),
            "-O1",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-Icore",
            "tests/test_wireless_phone.cpp",
            "core/wireless_setup.cpp",
            "-lpthread",
            "-lrt",
            "-o",
            str(OUT / "wireless-phone-arm"),
        ],
        cwd=ROOT,
        check=True,
    )
    for name, source in (
        ("auto-supervisor", "tests/test_auto_supervisor.cpp"),
        ("transport-policy", "tests/test_transport_policy.cpp"),
    ):
        sources = [source, "platform/transport_policy.cpp", "core/usb_transport.cpp"]
        if name == "auto-supervisor":
            sources.append("platform/alps_spp_codec.cpp")
        subprocess.run(
            [
                str(CXX),
                "-O1",
                "-g",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-Wno-unused-function",
                "-Icore",
                "-Iplatform",
                *sources,
                "-lpthread",
                "-lrt",
                "-o",
                str(OUT / (name + "-arm")),
            ],
            cwd=ROOT,
            check=True,
        )
    update = OUT / "update"
    update.mkdir(exist_ok=True)
    subprocess.run(
        [str(CXX), "-O2", "-Wall", "-Wextra", "-Werror", "tools/with_aa_lock.cpp", "-o", str(update / "with-aa-lock")],
        cwd=ROOT,
        check=True,
    )
    for name in ("entry-aad", "aa-supervisor"):
        shutil.copy2(payload / name, update / name)
    shutil.copy2(ROOT / "tools/install_usb_auto.sh", update / "install-auto.sh")
    shutil.copy2(ROOT.parent / "entry-aad-car-kit/src/common.sh", update / "kit-common.sh")
    release = ROOT.parent / "entry-aad-evaluation/release/entry-aad-0.11.0-rc.1/opt/aa"
    for label, directory in (("original", release), ("new", payload)):
        (update / (label + ".sha256")).write_text(
            "".join(
                hashlib.sha256((directory / name).read_bytes()).hexdigest() + "  " + name + "\n"
                for name in ("entry-aad", "aa-supervisor")
            )
        )
    (update / "previous.sha256").write_text(
        "f1b46d81cfcad92bd7ddf2109b6cf6b8f56a8ef45f05979c0d3760b2ae901d09  entry-aad\n"
        "57b0913b28e2d913f1d2a548b080141b137c71b7f647dfcadac5d8d5ea8e3504  aa-supervisor\n"
    )  # refresh only the exact usb.2 pair installed and verified on this car
    (update / "usb-phone").write_text("auto 3-1 04e8 6860\n")
    shutil.copy2(ROOT / "LICENSE.md", payload / "LICENSE.md")
    shutil.copy2(ROOT / "tools/run_usb_candidate.sh", payload / "run-usb")
    (payload / "run-usb").chmod(0o755)
    report = dict(
        source_commit=subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
        version=(ROOT / "VERSION").read_text().strip(),
        build_command=command,
        binaries=records,
        sdk="Existing reconstructed SDK/runtime libraries from 156; no HMI module rebuilt/replaced",
        native_146="NOT YET CHECKED",
        car_usb_projection="NOT TESTED",
    )
    (OUT / "arm-results.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(records, indent=2))


if __name__ == "__main__":
    main()
