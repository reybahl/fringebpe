"""Exercise object lifetimes and both success and error paths in the CPython extension."""

import ctypes
import gc
import os
import sys
import tracemalloc
from pathlib import Path

from fringebpe import Encoder


def exercise(model: bytes) -> None:
    text = "résumé\0字𐐀 don't 1234 " * 8
    denied = text + "<|endoftext|>"
    model_refs = sys.getrefcount(model)
    text_refs = sys.getrefcount(text)
    for _ in range(4):
        encoder = Encoder(model)
        assert sys.getrefcount(model) == model_refs + 1
        for _ in range(500):
            assert len(encoder.encode_ordinary(text)) == encoder.count_ordinary(text)
            assert encoder.encode_ordinary("") == []
            try:
                encoder.encode_masks(denied, 0, 1)
            except ValueError:
                pass
            else:
                raise AssertionError("expected a denied special")
        del encoder
        assert sys.getrefcount(model) == model_refs
        assert sys.getrefcount(text) == text_refs


def main() -> None:
    models = [Path(f"{name}_base.tkb").read_bytes() for name in ("cl100k", "o200k")]
    tracemalloc.start()
    for model in models:
        exercise(model)
    gc.collect()
    before = tracemalloc.get_traced_memory()[0]
    for model in models:
        exercise(model)
    gc.collect()
    growth = tracemalloc.get_traced_memory()[0] - before
    tracemalloc.stop()
    print(f"CPython refcounts passed, retained growth after warmup {growth} bytes")
    assert growth < 8192, growth


if __name__ == "__main__":
    main()
    if os.getenv("CHECK_LSAN"):
        # CPython leaves allocations at shutdown. Check after dropping the models
        # and collecting cycles while the interpreter still owns its live state.
        collect_leaks = ctypes.CDLL(None).__lsan_do_leak_check
        collect_leaks.argtypes = []
        collect_leaks.restype = None
        gc.collect()
        collect_leaks()
        print("Live CPython LeakSanitizer check passed")
