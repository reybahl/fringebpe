"""Subset of the optional TokenDagger benchmark API."""

class Tokenizer:
    def __init__(
        self,
        *,
        name: str,
        pat_str: str,
        mergeable_ranks: dict[bytes, int],
        special_tokens: dict[str, int],
    ) -> None: ...
    def encode_ordinary(self, text: str) -> list[int]: ...
