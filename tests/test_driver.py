"""CLI error paths should reject bad arguments without processing input."""

import subprocess
import tempfile
import unittest
from pathlib import Path


class DriverTests(unittest.TestCase):
    def test_input(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "text"
            driver = ["./driver", "cl100k_base.tkb", str(path), "ids"]
            for b in (
                b"",
                b"\xc0\xaf",
                b"\xe0\x80\x80",
                b"\xed\xa0\x80",
                b"\xf4\x90\x80\x80",
                b"\xf0",
                b"\xc3x",
            ):
                with self.subTest(data=b):
                    path.write_bytes(b)
                    self.assertEqual(
                        subprocess.run([*driver, "1"], capture_output=True, timeout=10).returncode,
                        2,
                    )
            path.write_text("a\x00ſ字🙂", encoding="utf-8")
            for value in ("-1", "0", "1x", "huge"):
                self.assertEqual(
                    subprocess.run([*driver, value], capture_output=True, timeout=10).returncode, 2
                )
            subprocess.run([*driver, "1"], capture_output=True, check=True, timeout=10)
