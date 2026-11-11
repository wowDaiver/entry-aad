# Copyright (c) 2026 Jiraiya43
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Offline host checks: a verified Mac backup is required; an exit code alone does not establish success."""

import contextlib
import hashlib
import importlib.util
import io
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("shortcut_host", ROOT / "offline/home-shortcut/host.py")
HOST = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(HOST)
PASS = "PLUGIN_AND_NAV_READER_VERIFIED_ROOT_RO_FULL_HU_REBOOT_REQUIRED\n"


class HostTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="shortcut-host-test-", dir="/tmp")
        self.root = Path(self.temp.name)

    def tearDown(self):
        self.temp.cleanup()

    def test_empty_manifest_refused(self):
        path = self.root / "SHA256SUMS"
        path.write_text("")
        with self.assertRaisesRegex(RuntimeError, "Empty checksum"):
            HOST.verify(self.root, path)

    def test_escape_and_damaged_file_refused(self):
        path = self.root / "SHA256SUMS"
        path.write_text("0" * 64 + "  ../outside\n")
        with self.assertRaisesRegex(RuntimeError, "Invalid checksum path"):
            HOST.verify(self.root, path)
        path.write_text("0" * 64 + "  payload\n")
        (self.root / "payload").write_bytes(b"damaged")
        with self.assertRaisesRegex(RuntimeError, "Checksum mismatch"):
            HOST.verify(self.root, path)

    def test_failed_prepare_or_mac_copy_prevents_writer(self):
        for failure in ["prepare", "mac-copy"]:
            with self.subTest(failure=failure):

                class Connection:
                    def __init__(self, host):
                        self.host = host

                    def stage(self):
                        return "/tmp/home-shortcut-v3-0123456789/kit"

                    def run(self, command, check=False, failure=failure):
                        return subprocess.CompletedProcess([], 1 if failure == "prepare" else 0, "fixture prepare\n")

                    def get(self, source, destination):
                        raise OSError("Mac backup download failed")

                    def close(self):
                        pass

                with (
                    patch.object(HOST, "HERE", self.root),
                    patch.object(HOST, "verify"),
                    patch.object(HOST, "Connection", Connection),
                    patch.object(HOST, "worker") as writer,
                    patch("sys.argv", ["host.py", "install"]),
                    contextlib.redirect_stdout(io.StringIO()),
                ):
                    with self.assertRaises((RuntimeError, OSError)):
                        HOST.main()
                    writer.assert_not_called()
                    HOST.sys.stdout.log.close()

    def test_writer_final_message_is_printed_and_verified(self):
        class Connection:
            def run(self, command):
                value = "early output\n" if command.startswith("cat ") else "0\n"
                return subprocess.CompletedProcess([], 0, value)

            def get(self, source, destination):
                (destination / "reports").mkdir(exist_ok=True)
                (destination / "reports/worker.log").write_text("early output\n" + PASS)

        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            HOST.observe_worker(Connection(), "/tmp/fixture/kit", self.root)
        self.assertIn(PASS.strip(), output.getvalue())
        self.assertIn("[FINISHED] Writer exit=0", output.getvalue())

    def test_zero_exit_without_readonly_completion_refused(self):
        class Connection:
            def run(self, command):
                return subprocess.CompletedProcess([], 0, "" if command.startswith("cat ") else "0\n")

            def get(self, source, destination):
                (destination / "reports").mkdir(exist_ok=True)
                (destination / "reports/worker.log").write_text("partial output\n")

        with contextlib.redirect_stdout(io.StringIO()), self.assertRaisesRegex(RuntimeError, "without verified"):
            HOST.observe_worker(Connection(), "/tmp/fixture/kit", self.root)

    def test_checksum_roundtrip(self):
        value = b"offline payload"
        (self.root / "payload").write_bytes(value)
        path = self.root / "SHA256SUMS"
        path.write_text(hashlib.sha256(value).hexdigest() + "  payload\n")
        HOST.verify(self.root, path)

    def test_folder_upload_and_corrupted_transfer(self):
        real_run = subprocess.run

        def attempt(corrupt):
            with tempfile.TemporaryDirectory(dir=self.root) as name:
                folder = Path(name)
                (folder / "kit/payload").mkdir(parents=True)
                (folder / "kit/payload/test file").write_text("verified payload")
                uploaded = folder / "uploaded"
                conn = HOST.Connection.__new__(HOST.Connection)
                conn.options = []
                conn.dest = "root@169.254.1.0"
                commands = []

                def run(command, check=True):
                    commands.append(command)
                    command = command.replace("/tmp/home-shortcut-v3-0000000000", str(uploaded))
                    return real_run(["/bin/sh", "-c", command], check=check, capture_output=True, text=True)

                def scp(args, **kwargs):
                    self.assertEqual(args[:3], ["scp", "-O", "-r"])
                    self.assertEqual(args[-2], str(folder / "kit"))
                    shutil.copytree(folder / "kit", uploaded / "kit")
                    if corrupt:
                        (uploaded / "kit/payload/test file").write_text("damaged in transit")
                    return subprocess.CompletedProcess(args, 0)

                conn.run = run
                with (
                    patch.object(HOST, "HERE", folder),
                    patch.object(HOST.os, "urandom", return_value=b"\x00" * 5),
                    patch.object(HOST.subprocess, "run", side_effect=scp),
                ):
                    if corrupt:
                        with self.assertRaises(subprocess.CalledProcessError):
                            conn.stage()
                    else:
                        self.assertEqual(conn.stage(), "/tmp/home-shortcut-v3-0000000000/kit")
                self.assertFalse(any("tar " in command for command in commands))

        for corrupt in [False, True]:
            with self.subTest(corrupt=corrupt):
                attempt(corrupt)


if __name__ == "__main__":
    unittest.main()
