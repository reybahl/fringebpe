"""Tokenize ordinary text with a bundled OpenAI encoding."""

from functools import lru_cache
from importlib.resources import files

from ._core import Encoder

__all__ = ["Encoder", "get_encoding"]


@lru_cache(maxsize=2)
def get_encoding(name: str) -> Encoder:
    """Load and cache one of the two bundled encoders."""
    if name not in ("cl100k_base", "o200k_base"):
        raise ValueError(f"Unsupported encoding {name!r}. Choose cl100k_base or o200k_base.")
    return Encoder(files(__package__).joinpath(f"{name}.tkb").read_bytes())
