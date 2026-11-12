# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Run the real remote installer in quarantined copies, mocking only mounts, loader, process observation and delay.

The same fixture can be exported into an ARM initramfs and run using the original HU BusyBox.
No production paths or checks are relaxed in the distributed script.
"""

import hashlib
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLUGIN = "opt/hmi/data/ro/Plugins/EntryAad/libEntryAad.so"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def manifest(base, files):
    return "".join(sha(base / name) + "  " + name + "\n" for name in files)


def fixture(root, prefix=None):
    """prefix is the path inside a guest when exporting, otherwise the quarantined host path."""
    prefix = prefix or str(root)
    for name in [
        "tmp/kit/payload",
        "tmp/kit/allowed",
        "var/local/data/AA",
        "opt/aa",
        "opt/hmi/data/ro/Plugins/EntryAad",
        "proc/sys/kernel/random",
        "mock-bin",
        "lib",
    ]:
        (root / name).mkdir(parents=True, exist_ok=True)
    original = root / PLUGIN
    original.write_bytes(b"original-plugin")
    (root / "opt/aa/entry-aad").write_bytes(b"tested-0.12-service")
    (root / "opt/aa/aa-supervisor").write_bytes(b"tested-0.12-supervisor")
    kit = root / "tmp/kit"
    (kit / "payload/0.12.so").write_bytes(b"prototype-plugin")
    (kit / "payload/original-0.12.so").write_bytes(original.read_bytes())
    (kit / "payload/nav-shortcut").write_bytes(b"prototype-nav-reader")
    (kit / "payload/previous-nav-shortcut").write_bytes(b"tested-nav-reader")
    (kit / "allowed/upstream-0.12.sha256").write_text(
        manifest(root, [PLUGIN, "opt/aa/entry-aad", "opt/aa/aa-supervisor"])
    )
    (kit / "allowed/upstream-0.12.candidate").write_text("0.12\n")
    (root / "lib/firmware").write_bytes(b"known-firmware")
    (kit / "firmware.sha256").write_text(manifest(root, ["lib/firmware"]))
    (root / "proc/sys/kernel/random/boot_id").write_text("fixture-boot\n")
    (root / "proc/mounts").write_text(
        "/dev/fixture / ext4 ro,noatime 0 0\n" + "tmpfs " + prefix + "/tmp tmpfs rw 0 0\n"
    )
    source = (ROOT / "offline/home-shortcut/remote.sh").read_text()
    for path in ["/opt/", "/var/local/", "/proc/", "/lib/ld-linux-armhf.so.3"]:
        source = source.replace(path, prefix + path)
    source = source.replace("LOCK=/tmp/", "LOCK=" + prefix + "/tmp/")
    source = source.replace("/tmp/entry-", prefix + "/tmp/entry-")
    # Linux would trace the shell interpreter instead of running this deliberately fake loader script.
    source = source.replace("LD_TRACE_LOADED_OBJECTS=1 LD_WARN=yes LD_BIND_NOW=yes", "SHORTCUT_MOCK_LOADER=1")
    source = source.replace('"/$relative"', '"' + prefix + '/$relative"')
    source = source.replace('"$KIT/firmware.sha256" /', '"$KIT/firmware.sha256" "' + prefix + '"')
    source = source.replace('"$KIT/vmost.sha256" /', '"$KIT/vmost.sha256" "' + prefix + '"')
    # KIT is physically beneath the fixture's RAM path. No production checks are skipped.
    (kit / "remote.sh").write_text(source)
    (root / "var/local/data/AA/updates").mkdir()
    candidate = kit / "payload/entry-aad"
    candidate.write_bytes(b"combined-service")
    (kit / "allowed/upstream-0.12.service-candidate").write_text(sha(candidate) + "\n")
    service_script = (ROOT / "offline/home-shortcut/service-remote.sh").read_text()
    service_script = service_script.replace(
        "OLD=664168fb998bdd7ed34a31a92f5e57467acb17abf5a019ff9ba7da333b5232bf",
        "OLD=" + sha(root / "opt/aa/entry-aad"),
    )
    for path in ["/opt/", "/var/local/", "/proc/", "/lib/ld-linux-armhf.so.3"]:
        service_script = service_script.replace(path, prefix + path)
    service_script = service_script.replace("/tmp/entry-", prefix + "/tmp/entry-")
    service_script = service_script.replace(
        "LD_TRACE_LOADED_OBJECTS=1 LD_WARN=yes LD_BIND_NOW=yes", "SHORTCUT_MOCK_LOADER=1"
    )
    (kit / "service-remote.sh").write_text(service_script)

    mock = """#!/bin/sh
set -eu
ROOT=PREFIX
name=${0##*/}
case "$name" in
mount)
    if [ -e "$ROOT/fail-ro" ] && [ "$2" != remount,rw ]; then
        rm "$ROOT/fail-ro"; exit 1
    fi
    if [ "$2" = remount,rw ]; then
        sed 's/ext4 ro,/ext4 rw,/' "$ROOT/proc/mounts" >"$ROOT/proc/mounts.new"
    else
        sed 's/ext4 rw,/ext4 ro,/' "$ROOT/proc/mounts" >"$ROOT/proc/mounts.new"
    fi
    /bin/mv "$ROOT/proc/mounts.new" "$ROOT/proc/mounts"
    ;;
df) printf 'Filesystem 1K-blocks Used Available Use%% Mounted\\nfixture 10000 1000 9000 10%% /\\n';;
id) echo 0;;
pidof) exit 1;;
sleep|sync) :;;
mv)
    if [ -e "$ROOT/fail-publish" ] && [ "$2" = "$ROOT/opt/hmi/data/ro/Plugins/EntryAad/.home-shortcut-v3-new.so" ]; then
        rm "$ROOT/fail-publish"; exit 1
    fi
    exec /bin/mv "$@"
    ;;
*) exit 99;;
esac
""".replace("PREFIX", "'" + prefix + "'")
    for name in ["mount", "df", "id", "pidof", "sleep", "sync", "mv"]:
        path = root / "mock-bin" / name
        path.write_text(mock)
        path.chmod(0o755)
    loader = root / "lib/ld-linux-armhf.so.3"
    loader.write_text("#!/bin/sh\nprintf 'libAppFramework.A.so\\nlibCoreFramework.A.so\\nlibc.so.6\\n'\n")
    loader.chmod(0o755)
    files = [str(p.relative_to(kit)) for p in sorted(kit.rglob("*")) if p.is_file()]
    (kit / "KIT_SHA256SUMS").write_text(manifest(kit, files))
    return kit


class InstallerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="shortcut-fixture-", dir="/tmp")
        self.root = Path(self.temp.name).resolve()
        self.kit = fixture(self.root)

    def tearDown(self):
        self.temp.cleanup()

    def run_step(self, action):
        result = subprocess.run(
            ["/bin/sh", str(self.kit / "remote.sh"), action],
            env={**os.environ, "PATH": str(self.root / "mock-bin") + ":" + os.environ["PATH"]},
            text=True,
            capture_output=True,
            timeout=20,
        )
        self.output = result.stdout + result.stderr
        return result.returncode

    def original(self):
        self.assertEqual((self.root / PLUGIN).read_bytes(), b"original-plugin")
        self.assertFalse((self.root / Path(PLUGIN).parent / "nav-shortcut").exists())
        self.assertIn("ext4 ro,", (self.root / "proc/mounts").read_text())

    def test_install_restore_and_loaded_inode_pin(self):
        old_inode = (self.root / PLUGIN).stat().st_ino
        self.assertEqual(self.run_step("check"), 0, self.output)
        self.assertEqual(self.run_step("prepare"), 0, self.output)
        self.assertEqual(self.run_step("install"), 0, self.output)
        self.assertIn("PLUGIN_AND_NAV_READER_VERIFIED_ROOT_RO", self.output)
        pins = list((self.root / Path(PLUGIN).parent).glob(".home-shortcut-v3-*.so"))
        self.assertTrue(any(p.stat().st_ino == old_inode for p in pins))
        self.assertEqual((self.root / PLUGIN).read_bytes(), b"prototype-plugin")
        self.assertEqual((self.root / "opt/aa/entry-aad").read_bytes(), b"tested-0.12-service")
        self.assertEqual(self.run_step("restore"), 0, self.output)
        self.original()

    def test_failed_publication_rolls_back_both_files(self):
        self.assertEqual(self.run_step("prepare"), 0, self.output)
        (self.root / "fail-publish").touch()
        self.assertNotEqual(self.run_step("install"), 0, self.output)
        self.assertIn("AUTOMATIC_ROLLBACK_VERIFIED", self.output)
        self.original()

    def test_failed_remount_rolls_back_both_files(self):
        self.assertEqual(self.run_step("prepare"), 0, self.output)
        (self.root / "fail-ro").touch()
        self.assertNotEqual(self.run_step("install"), 0, self.output)
        self.assertIn("AUTOMATIC_ROLLBACK_VERIFIED", self.output)
        self.original()

    def test_unknown_version_refused_without_root_change(self):
        (self.root / "opt/aa/entry-aad").write_bytes(b"unknown-version")
        self.assertNotEqual(self.run_step("prepare"), 0)
        self.assertIn("UNKNOWN_INSTALLED_VERSION", self.output)
        self.original()

    def test_upgrade_previous_and_restore_verified_nav(self):
        previous = self.kit / "payload/previous-0.12.so"
        previous.write_bytes(b"verified-nav-v3")
        (self.kit / "allowed/upstream-0.12.previous").write_text(sha(previous) + "\n")
        service = self.root / "opt/aa/entry-aad"
        service.write_bytes(b"verified-kombi-service")
        (self.kit / "allowed/upstream-0.12.service").write_text(sha(service) + "\n")
        files = [
            str(p.relative_to(self.kit))
            for p in sorted(self.kit.rglob("*"))
            if p.is_file() and p.name != "KIT_SHA256SUMS"
        ]
        (self.kit / "KIT_SHA256SUMS").write_text(manifest(self.kit, files))
        (self.root / PLUGIN).write_bytes(previous.read_bytes())
        self.assertEqual(self.run_step("prepare"), 0, self.output)
        self.assertEqual(self.run_step("install"), 0, self.output)
        self.assertEqual(self.run_step("restore-nav"), 0, self.output)
        self.assertEqual((self.root / PLUGIN).read_bytes(), b"verified-nav-v3")
        self.assertTrue((self.root / Path(PLUGIN).parent / "nav-shortcut").is_file())
        self.assertEqual((self.root / Path(PLUGIN).parent / "nav-shortcut").read_bytes(), b"tested-nav-reader")
        self.assertTrue((self.root / "var/local/data/AA/nav-shortcut").is_file())
        self.assertEqual(service.read_bytes(), b"verified-kombi-service")
        self.assertIn("ext4 ro,", (self.root / "proc/mounts").read_text())

    def test_upgrade_installed_v4(self):
        # The real HU's BusyBox grep -x rejects even equal SHA lines; reproduce it without weakening checks.
        grep = self.root / "mock-bin/grep"
        grep.write_text('#!/bin/sh\nfor arg; do case "$arg" in -x|-qx) exit 1;; esac; done\nexec /usr/bin/grep "$@"\n')
        grep.chmod(0o755)
        plugin = self.root / PLUGIN
        plugin.write_bytes(b"installed-owned-v4")
        (self.root / "var/local/data/AA/nav-shortcut").touch()
        (self.kit / "allowed/upstream-0.12.upgrade").write_text("0" * 64 + "\n" + sha(plugin) + "\n")
        helper = self.root / Path(PLUGIN).parent / "nav-shortcut"
        helper.write_bytes(b"tested-nav-reader")
        (self.kit / "allowed/helpers").write_text(sha(helper) + "\n")
        files = [
            str(p.relative_to(self.kit))
            for p in sorted(self.kit.rglob("*"))
            if p.is_file() and p.name != "KIT_SHA256SUMS"
        ]
        (self.kit / "KIT_SHA256SUMS").write_text(manifest(self.kit, files))
        self.assertEqual(self.run_step("prepare"), 0, self.output)
        self.assertEqual(self.run_step("install"), 0, self.output)
        self.assertEqual(plugin.read_bytes(), b"prototype-plugin")
        self.assertEqual(helper.read_bytes(), b"prototype-nav-reader")
        self.assertTrue((self.root / "var/local/data/AA/nav-shortcut").is_file())

    def test_combined_service_install_and_restore(self):
        old = (self.root / "opt/aa/entry-aad").read_bytes()
        self.assertEqual(self.run_step("service-prepare"), 0, self.output)
        self.assertEqual(self.run_step("service-install"), 0, self.output)
        self.assertEqual((self.root / "opt/aa/entry-aad").read_bytes(), b"combined-service")
        self.assertTrue((self.root / "var/local/data/AA/kombi-single-maneuver").is_file())
        self.assertIn("ext4 ro,", (self.root / "proc/mounts").read_text())
        self.assertEqual(self.run_step("service-install"), 0, self.output)
        self.assertIn("SERVICE_VERIFIED_ROOT_RO_NO_HU_REBOOT_REQUIRED", self.output)
        self.assertEqual(self.run_step("service-restore"), 0, self.output)
        self.assertEqual((self.root / "opt/aa/entry-aad").read_bytes(), old)
        self.assertIn("ext4 ro,", (self.root / "proc/mounts").read_text())

    def test_bad_payload_refused(self):
        (self.kit / "payload/0.12.so").write_bytes(b"bad-payload")
        self.assertNotEqual(self.run_step("prepare"), 0)
        self.assertIn("Kit checksum mismatch", self.output)
        self.original()

    def test_bad_backup_refused(self):
        self.assertEqual(self.run_step("prepare"), 0, self.output)
        (self.root / "var/local/data/AA/home-shortcut-backup-v3/original.so").write_bytes(b"bad-backup")
        self.assertNotEqual(self.run_step("install"), 0)
        self.assertIn("Backup is damaged", self.output)
        self.original()

    def test_disable_collect_work_with_root_rw(self):
        data = self.root / "var/local/data/AA"
        for flag in ["home-shortcut", "home-shortcut-probe", "nav-shortcut", "carlife-shortcut"]:
            (data / flag).touch()
        mounts = self.root / "proc/mounts"
        mounts.write_text(mounts.read_text().replace("ext4 ro,", "ext4 rw,"))
        self.assertEqual(self.run_step("disable"), 0, self.output)
        self.assertFalse((data / "nav-shortcut").exists())
        self.assertFalse((data / "home-shortcut").exists())
        self.assertFalse((data / "carlife-shortcut").exists())
        self.assertEqual(self.run_step("collect"), 0, self.output)
        self.assertIn("ROOT=READ_WRITE", self.output)

    def test_disable_carlife_keeps_nav(self):
        data = self.root / "var/local/data/AA"
        (data / "nav-shortcut").touch()
        (data / "carlife-shortcut").touch()
        self.assertEqual(self.run_step("carlife-disable"), 0, self.output)
        self.assertFalse((data / "carlife-shortcut").exists())
        self.assertTrue((data / "nav-shortcut").exists())
        self.original()

    def test_carlife_activation_refuses_unknown_vmost(self):
        plugin = self.root / PLUGIN
        plugin.write_bytes((self.kit / "payload/0.12.so").read_bytes())
        helper = plugin.parent / "nav-shortcut"
        helper.write_bytes((self.kit / "payload/nav-shortcut").read_bytes())
        helper.chmod(0o755)
        (self.root / "proc/42").mkdir()
        (self.root / "proc/42/maps").write_text(f"0000-1000 r-xp 0000 00:00 {plugin.stat().st_ino} {plugin}\n")
        (self.root / "tmp/entry-aad-state").write_text(f"connected {os.getpid()} 0\n")
        (self.root / "mock-bin/pidof").write_text('#!/bin/sh\n[ "$1" = HmiMain3D ] || exit 1\necho 42\n')
        stat = self.root / "mock-bin/stat"
        stat.write_text(f"#!/bin/sh\necho {plugin.stat().st_ino}\n")
        stat.chmod(0o755)
        (self.kit / "vmost.sha256").write_text("0" * 64 + "  lib/firmware\n")
        files = [
            str(p.relative_to(self.kit))
            for p in sorted(self.kit.rglob("*"))
            if p.name != "KIT_SHA256SUMS" and p.is_file()
        ]
        (self.kit / "KIT_SHA256SUMS").write_text(manifest(self.kit, files))
        self.assertNotEqual(self.run_step("carlife-enable"), 0)
        self.assertIn("UNKNOWN_VMOST_ABI", self.output)
        self.assertFalse((self.root / "var/local/data/AA/carlife-shortcut").exists())
        self.assertIn("ext4 ro,", (self.root / "proc/mounts").read_text())


if __name__ == "__main__":
    unittest.main()
