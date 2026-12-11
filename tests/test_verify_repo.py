# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""Regression tests for repository content checks."""

import sys
import tempfile
import unittest
from contextlib import ExitStack
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import verify_repo  # noqa: E402


class ReadBlobsTest(unittest.TestCase):
    def setUp(self):
        contexts = ExitStack()
        self.addCleanup(contexts.close)
        directory = contexts.enter_context(tempfile.TemporaryDirectory())
        contexts.enter_context(patch.object(verify_repo, "ROOT", Path(directory)))
        verify_repo.git("init", "--quiet")

    def write_blob(self, data):
        return verify_repo.git("hash-object", "-w", "--stdin", data=data).decode("ascii").strip()

    def test_reads_binary_and_empty_blobs_in_order(self):
        binary = b"\x7fELF\n\0\xff"
        binary_oid = self.write_blob(binary)
        empty_oid = self.write_blob(b"")
        blobs = list(verify_repo.read_blobs([("binary", binary_oid), ("empty", empty_oid), ("alias", binary_oid)]))
        expected = [("binary", binary_oid, binary), ("empty", empty_oid, b""), ("alias", binary_oid, binary)]
        self.assertEqual(blobs, expected)

    def test_rejects_missing_blob(self):
        with self.assertRaisesRegex(ValueError, "missing: expected a Git blob"):
            list(verify_repo.read_blobs([("missing", "0" * 40)]))


class PublicCredentialDocumentationTest(unittest.TestCase):
    @unittest.skipUnless(
        (Path(__file__).resolve().parents[1] / verify_repo.PUBLIC_PASSWORD_DOCUMENT).is_file(),
        "The repository skill is only present in a Git checkout",
    )
    def test_only_the_approved_public_credential_document_is_exempt(self):
        path = verify_repo.PUBLIC_PASSWORD_DOCUMENT
        data = (Path(__file__).resolve().parents[1] / path).read_bytes()
        # Read the documented value without duplicating it in another published file.
        value = next(line for line in data.splitlines() if line.startswith("| Публично".encode()))
        public = value.split(b"`")[1]
        self.assertEqual(list(verify_repo.problems_in(path, data, public)), [])
        self.assertIn("contains the car's password", list(verify_repo.problems_in("docs/other.md", data, public)))
        self.assertIn(
            "this folder stays local", list(verify_repo.problems_in(".secrets/hu-password.txt", public, public))
        )

    def test_private_password_and_signing_key_remain_blocked_in_skill(self):
        path = verify_repo.PUBLIC_PASSWORD_DOCUMENT
        private = b"synthetic-private-credential"
        self.assertIn("contains the car's password", list(verify_repo.problems_in(path, private, private)))
        signing_key_line = b"synthetic-signing-key-material"
        self.assertIn(
            "contains part of the update signing key",
            list(verify_repo.problems_in(path, signing_key_line, None, (signing_key_line,))),
        )


if __name__ == "__main__":
    unittest.main()
