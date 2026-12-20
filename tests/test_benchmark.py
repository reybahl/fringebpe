"""Check the benchmark's native lifetime contract independently of quicktok."""

import unittest
from unittest.mock import patch

from bench import qt


class QuicktokOwnership(unittest.TestCase):
    def test_success_and_exception(self):
        for abort in (False, True):
            with self.subTest(abort=abort), patch("bench.C.CDLL") as load:
                lib = load.return_value
                lib.qt_load_dir.return_value = 42
                lib.qt_encode.return_value = 0
                try:
                    with qt("cl100k_base") as (encode, count):
                        self.assertEqual(encode(b""), 0)
                        if abort:
                            raise InterruptedError
                except InterruptedError:
                    self.assertTrue(abort)
                lib.qt_ids_free.assert_called_once()
                lib.qt_tokenizer_free.assert_called_once_with(42)
                with self.assertRaises(RuntimeError):
                    count(b"")
