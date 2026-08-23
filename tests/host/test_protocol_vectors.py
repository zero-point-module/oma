"""Verify that the shared binary protocol vectors match their manifest."""

from __future__ import annotations

import hashlib
import json
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
MANIFEST_PATH = ROOT / "protocol" / "vectors" / "manifest.json"


class ProtocolVectorManifestTests(unittest.TestCase):
    def test_every_listed_vector_has_the_expected_size_and_sha256(self) -> None:
        manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))

        for category in ("valid", "invalid"):
            for vector in manifest[category]:
                with self.subTest(vector=vector["file"]):
                    vector_path = MANIFEST_PATH.parent / vector["file"]
                    content = vector_path.read_bytes()

                    self.assertEqual(vector["bytes"], len(content))
                    self.assertEqual(
                        vector["sha256"], hashlib.sha256(content).hexdigest()
                    )


if __name__ == "__main__":
    unittest.main()
