import sys

from setuptools import Extension, setup  # ty: ignore[import-not-found]

setup(
    ext_modules=[
        Extension(
            "fringebpe._core",
            sources=["bpe.c", "pyfringe.c"],
            define_macros=[("ASCII_DISPATCH", "1"), ("FRINGEBPE_PACKAGE", "1")],
            extra_compile_args=["/O2", "/std:c11"]
            if sys.platform == "win32"
            else ["-O3", "-std=c11"],
        )
    ]
)
