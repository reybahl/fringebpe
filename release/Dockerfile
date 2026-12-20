FROM python:3.12-slim-bookworm@sha256:632b142d1919e68b62ff253ce73cec78dc0ea7ae7809f096f50e36311ac3d0b2
RUN apt-get update && apt-get install -y --no-install-recommends build-essential libpcre2-dev binutils util-linux && rm -rf /var/lib/apt/lists/*
RUN pip install --no-cache-dir tiktoken==0.14.0 rs-bpe==0.1.0 pybind11==2.13.6 wheel setuptools
WORKDIR /lab
COPY references/TokenDagger/ /tmp/td/
RUN pip install --no-build-isolation /tmp/td
COPY references/quicktok/ references/quicktok/
RUN make -C references/quicktok -j3 lib CXX=g++ CXXFLAGS_ARCH="-march=native"
COPY references/*.tiktoken references/
ENV TIKTOKEN_CACHE_DIR=/lab/cache PYTHONUNBUFFERED=1 PYTHONDONTWRITEBYTECODE=1
RUN python -c 'from pathlib import Path;import shutil,hashlib,tiktoken;d=Path("cache");d.mkdir();[(shutil.copy(f,d/hashlib.sha1(("https://openaipublic.blob.core.windows.net/encodings/"+f.name).encode()).hexdigest()), tiktoken.get_encoding(f.stem)) for f in Path("references").glob("*.tiktoken")]'
COPY *.tkb models.sha256 ./
RUN sha256sum -c models.sha256
COPY references/agent.jsonl references/
COPY references/tiktoken/ references/tiktoken/
COPY *.py *.c *.h Makefile ./
COPY release/ release/
COPY tests/ tests/
