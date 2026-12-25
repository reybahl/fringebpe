# FringeBPE

A C11 tokenizer for CPython that bundles the cl100k_base and o200k_base
vocabularies. Once installed, encoding and counting run offline with no
third-party runtime dependencies.

```sh
uv add fringebpe
```

Or with pip: `python -m pip install fringebpe`.

```python
import fringebpe

enc = fringebpe.get_encoding("o200k_base")
ids = enc.encode_ordinary("Hello, world!")
assert ids == [13225, 11, 2375, 0]
assert enc.count_ordinary("Hello, world!") == 4
```

The first call to get_encoding loads and checks the selected model.
Reuse the encoder across requests. Inputs must be valid UTF-8 text.
The ordinary methods treat special-token literals as plain text.

Use encode_masks(text, allow, deny) to handle registered special tokens.
The mask bits from least to most significant represent endoftext, endofprompt,
fim_prefix, fim_middle and fim_suffix. Only the first two apply to o200k_base.
Denied matches raise ValueError. Denial takes precedence.

The package implements encoding and counting only. It does not include
decoding, arbitrary vocabularies, chat templates or provider billing rules.
Source builds require a C11 compiler and CPython development headers.
