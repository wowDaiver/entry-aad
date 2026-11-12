# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Build a self-contained offline folder from already saved sources and the verified baseline release."""

import hashlib
import json
import shutil
import subprocess
import tarfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT.parent
BMW = ROOT.parents[2]
UPSTREAM = "424c8fcdcb17cf1b46e8b8b1fd7960db8ef7fa3d"
PLUGIN = "opt/hmi/data/ro/Plugins/EntryAad/libEntryAad.so"
FILES = ["opt/aa/entry-aad", "opt/aa/aa-supervisor"] + [
    "opt/hmi/data/ro/Plugins/EntryAad/" + name
    for name in [
        "libEntryAad.so",
        "EntryAad.manifest",
        "EntryAad.xml",
        "EntryAad_ALL_Images.zip",
        "EntryAad_ALL_Texts.zip",
    ]
]
ID = "entry-aad-combined-20261112-v3-carlife"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)


def replace_once(text, old, new):
    require(text.count(old) == 1, "Upstream integration context changed: " + old[:60])
    return text.replace(old, new, 1)


def archive_files(path, expected):
    require(sha(path) == expected, "Release archive checksum mismatch: " + str(path))
    result = {}
    with tarfile.open(path) as archive:
        for member in archive.getmembers():
            require(not member.name.startswith("/") and ".." not in Path(member.name).parts, "Unsafe archive member")
            if member.isfile():
                relative = member.name.partition("/")[2]
                require(relative not in result, "Duplicate archive file")
                result[relative] = archive.extractfile(member).read()
    require(all(name in result for name in FILES), "Incomplete release archive")
    return result


def build_012(build):
    source = build / "source-0.12"
    source.mkdir()
    names = [Path(n) for n in git("ls-files", "--cached", "--others", "--exclude-standard").decode().splitlines()]
    for name in names:
        dest = source / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / name, dest)
    aliases = build / "link-inputs"
    aliases.mkdir()
    (aliases / "libstdc++.so").symlink_to(WORK / "abi-146/inputs/146-hu/lib/libstdc++.so.6.0.17")
    compiler = BMW / "entrynav2-qemu/lab/qemu-runtime/software/bin/cxx"
    sysroot = BMW / "entrynav2-qemu/lab/vendor/qemu-lab/system/artifacts/native-wayland-build/sysroot"
    normalized = WORK / "entry-aad-review/artifacts/link-inputs"
    command = [
        "make",
        "hmiapp",
        "nav-worker",
        "entry-aad",
        "HDR_ROOT=" + str(WORK / "entry-aad-usb/usb-artifacts/headers/usr"),
        "CXXFLAGS=-std=gnu++0x -O2 -Wall -Wextra -march=armv7-a -mfpu=neon -mfloat-abi=hard -I"
        + str(BMW / "entrynav2-qemu/lab/vendor/qemu-lab/system/artifacts/hmi-aa-session/dependencies/tls/usr/include"),
        "CXX=" + str(compiler),
        "SYSROOT=" + str(sysroot),
        "HMI_LIBDIRS=-L" + str(aliases) + " -L" + str(normalized),
        "LIBDIRS=-L" + str(aliases) + " -L" + str(sysroot / "usr/lib") + " -L" + str(sysroot / "lib"),
    ]
    with (build / "arm-0.12.log").open("w") as log:
        subprocess.run(command, cwd=source, stdout=log, stderr=subprocess.STDOUT, check=True)
    (build / "source-sha256.json").write_text(json.dumps({str(n): sha(source / n) for n in names}, indent=2) + "\n")
    return source / "hmiapp/libEntryAad.so", source / "hmiapp/nav-shortcut", source / "entry-aad"


def main():
    build = ROOT / "artifacts/combined-20261112-build-v3-carlife"
    require(not build.exists(), "Build directory already exists; preserve its evidence or use a new clean worktree")
    build.mkdir(parents=True)
    new = archive_files(
        WORK / "entry-aad-offline-update-0.12.0-rc.2/download/entry-aad-0.12.0-rc.2-armhf.tar",
        "5721f3cfa7dd163be3c10c26db4a3e3fdbea1277a5ee6f9bf00a5bc9cabf0e05",
    )
    new_binary, worker, service = build_012(build)
    require(
        sha(service) == "2ee9ff034217dc1750e6faa6329653dbd9cb0e5e60fdd8a00aed15fc7c6161bb",
        "Combined arrows/background service changed unexpectedly",
    )
    dist = ROOT / "artifacts" / ID
    require(not dist.exists(), "Distribution already exists")
    dist.mkdir()
    kit = build / "kit"
    (kit / "payload").mkdir(parents=True)
    (kit / "allowed").mkdir()
    shutil.copy2(ROOT / "offline/home-shortcut/remote.sh", kit / "remote.sh")
    shutil.copy2(ROOT / "offline/home-shortcut/service-remote.sh", kit / "service-remote.sh")
    shutil.copy2(service, kit / "payload/entry-aad")
    previous_service = WORK / "entry-aad-kombi-fix/artifacts/kombi-fix/entry-aad"
    require(
        sha(previous_service) == "664168fb998bdd7ed34a31a92f5e57467acb17abf5a019ff9ba7da333b5232bf",
        "Previous arrow service changed",
    )
    shutil.copy2(previous_service, kit / "payload/previous-entry-aad")
    (kit / "allowed/upstream-0.12.service-candidate").write_text(sha(service) + "\n")
    shutil.copy2(new_binary, kit / "payload/0.12.so")
    shutil.copy2(worker, kit / "payload/nav-shortcut")
    previous = ROOT / "artifacts/entry-aad-shortcuts-0.12-offline-v3/kit/payload/0.12.so"
    require(
        sha(previous) == "a1b8990c4a9f784b44625000b2f98ebb190c8f8615f930dfa5abfe1a4bcb1b58",
        "Previous NAV plugin mismatch",
    )
    shutil.copy2(previous, kit / "payload/previous-0.12.so")
    previous_worker = previous.parent / "nav-shortcut"
    require(
        sha(previous_worker) == "042f0c7f5e4b931d637d5312ea2b79103a888b36ce1d30b0a37534982b47bd5e",
        "Tested NAV rollback worker changed",
    )
    shutil.copy2(previous_worker, kit / "payload/previous-nav-shortcut")
    (kit / "allowed/helpers").write_text(sha(worker) + "\n" + sha(previous_worker) + "\n")
    (kit / "vmost.sha256").write_text(
        "3f21df3319e5a4f5ad4e79fbc89f77b797f2dd4c724270a50036ddbede2d7d7c  " "usr/local/lib/libvmostclient.so.1.6.0\n"
    )
    (kit / "allowed/upstream-0.12.previous").write_text(sha(previous) + "\n")
    (kit / "payload/original-0.12.so").write_bytes(new[PLUGIN])
    # Exact v4 candidate already installed during the main-menu trial; rollback remains the tested v3.
    (kit / "allowed/upstream-0.12.upgrade").write_text(
        "6156b4d3bd87dd6465193d59fe3d64b531e1f248f8b5adb49a7e6ff2829f1802\n"
        "06acec9a1ba21890e01b48e7f0ddae3e594c87012d8f8b47b1b1d82213558194\n"
    )
    # Exact already-tested single-maneuver service; only accept its hash, never ship or replace it.
    (kit / "allowed/upstream-0.12.service").write_text(
        "664168fb998bdd7ed34a31a92f5e57467acb17abf5a019ff9ba7da333b5232bf\n"
    )
    profiles = {"upstream-0.12": (new, "0.12")}
    for name, (files, version) in profiles.items():
        rows = []
        for relative in FILES:
            value = hashlib.sha256(files[relative]).hexdigest()
            rows.append(value + "  " + relative + "\n")
        (kit / "allowed" / (name + ".sha256")).write_text("".join(rows))
        (kit / "allowed" / (name + ".candidate")).write_text(version + "\n")
    firmware = WORK / "entry-aad-review/artifacts/static-146/original146.sha256"
    (kit / "firmware.sha256").write_text(
        "".join(line.replace("  /", "  ", 1) + "\n" for line in firmware.read_text().splitlines())
        + "990d4fe18c4430c631375e1075bca81478d13f7ca19858059338cc422b9bd31c  opt/hmi/lib/libhmicom.so\n"
    )
    (kit / "KIT_SHA256SUMS").write_text(
        "".join(sha(p) + "  " + str(p.relative_to(kit)) + "\n" for p in sorted(kit.rglob("*")) if p.is_file())
    )
    shutil.copytree(kit, dist / "kit")
    for name in ["host.py", "README-RU.txt"]:
        shutil.copy2(ROOT / "offline/home-shortcut" / name, dist / name)
    shutil.copy2(ROOT / "LICENSE.md", dist / "LICENSE.md")
    actions = [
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
    ]
    for index, action in enumerate(actions):
        wrapper = dist / (f"{index:02d}-" + ("local-check" if action == "local" else action) + ".sh")
        wrapper.write_text(
            '#!/bin/sh\nset -eu\nDIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\nexec python3 "$DIR/host.py" '
            + action
            + ' "$@"\n'
        )
    metadata = {
        "id": ID,
        "upstream_012_source": UPSTREAM,
        "prototype_source": git("rev-parse", "HEAD").decode().strip(),
        "payload": {p.name: sha(p) for p in sorted((kit / "payload").iterdir())},
        "source_sha256": json.loads((build / "source-sha256.json").read_text()),
        "scope": (
            "combined 2026-11-12: arrows, NAV, USB background unchanged; "
            "opt-in native CarLife provider; no BMW resource update"
        ),
        "carlife_status": "offline prototype only; no live HU registration or button verified",
        "protocol_source": "https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/55",
    }
    (dist / "BUILD-INFO.json").write_text(json.dumps(metadata, indent=2) + "\n")
    (dist / "SHA256SUMS").write_text(
        "".join(sha(p) + "  " + str(p.relative_to(dist)) + "\n" for p in sorted(dist.rglob("*")) if p.is_file())
    )
    print(dist)


if __name__ == "__main__":
    main()
