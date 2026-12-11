# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
"""The explicitly public skill credential must not relax private-data checks."""

import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("verify_repo", ROOT / "tools/verify_repo.py")
verify_repo = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(verify_repo)


class PublicCredentialDocumentationTest(unittest.TestCase):
    def test_only_the_approved_public_credential_document_is_exempt(self):
        path = verify_repo.PUBLIC_PASSWORD_DOCUMENT
        data = (ROOT / path).read_bytes()
        # Read the documented value without duplicating it in another published file.
        value = next(line for line in data.splitlines() if line.startswith("| Публично".encode()))
        public = value.split(b"`")[1]
        self.assertEqual(list(verify_repo.problems_in(path, data, public)), [])
        self.assertIn("contains the car's password", list(verify_repo.problems_in("docs/other.md", data, public)))
        self.assertIn("this folder stays local", list(verify_repo.problems_in(".secrets/hu-password.txt", public, public)))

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
