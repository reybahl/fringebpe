CC = clang
ARCH = $(if $(filter Darwin-arm64,$(shell uname -s)-$(shell uname -m)),-mcpu=native,-march=native)
CFLAGS = -std=c11 -O3 -fPIC -Wall -Wextra -pedantic $(ARCH)
PY = .venv/bin/python
EXT = $(shell $(PY) -c 'import sysconfig;print(sysconfig.get_config_var("EXT_SUFFIX"))')
INC = $(shell $(PY) -c 'import sysconfig;print(sysconfig.get_path("include"))')
PYLINK = $(if $(filter Darwin,$(shell uname)),-bundle -undefined dynamic_lookup,-shared)
TEST_SOURCES = $(wildcard tests/*.c)
NATIVE_SOURCES = $(wildcard *.c *.h release/*.cc release/*.c release/scale/*.c release/scale/*.cc js/*.c tests/*.h) $(TEST_SOURCES)
STRICT = -std=c11 -I. -isystem "$(INC)" -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Werror
ANALYZE = --analyze -Xanalyzer -analyzer-werror -Xanalyzer -analyzer-output=text
TOOLS = .venv/bin

lab.so: bpe.c bpe.h
	$(CC) $(CFLAGS) -shared $< -o $@

%.so: bpe.c bpe.h
	$(CC) $(CFLAGS) -D$* -shared $< -o $@

WALK.so: walk.h

driver: bpe.c driver.c bpe.h
	$(CC) $(CFLAGS) bpe.c driver.c -o $@

python: bpe.c bpe.h release/pyfringe.c
	$(CC) $(CFLAGS) -DASCII_DISPATCH $(EXTRA) $(PYLINK) -I. -I"$(INC)" bpe.c release/pyfringe.c -o fringebpe$(EXT)

tables:
	$(PY) generate.py

test: lab.so
	$(PY) check.py --unicode

native-test: bpe.c bpe.h tests/native.h $(TEST_SOURCES)
	$(CC) $(CFLAGS) -UNDEBUG -DFRINGEBPE_TEST -DASCII_DISPATCH -I. bpe.c $(TEST_SOURCES) -o $@

test-c: native-test
	./native-test

smoke: test-c driver python
	PYTHONPATH=. $(PY) tests/ownership.py
	$(PY) -m unittest discover -s tests

san: bpe.c driver.c bpe.h
	$(CC) -std=c11 -O1 -g -fsanitize=address,undefined bpe.c driver.c -o $@

# Developer targets use the locked toolchain installed by uv sync.
format:
	$(TOOLS)/clang-format -i $(NATIVE_SOURCES)
	$(TOOLS)/ruff check --fix .
	$(TOOLS)/ruff format .

lint:
	$(TOOLS)/clang-format --dry-run --Werror $(NATIVE_SOURCES)
	$(TOOLS)/ruff format --check .
	$(TOOLS)/ruff check .
	$(TOOLS)/ty check
	$(CC) $(STRICT) -fsyntax-only bpe.c driver.c $(TEST_SOURCES) release/pyfringe.c
	$(CC) $(STRICT) -DASCII_DISPATCH -fsyntax-only bpe.c
	$(CC) $(STRICT) -DSCALAR -fsyntax-only bpe.c

analyze:
	clang $(STRICT) $(ANALYZE) bpe.c driver.c release/pyfringe.c
	clang $(STRICT) $(ANALYZE) -DASCII_DISPATCH bpe.c

quality: lint analyze smoke

bench: lab.so
	$(PY) bench.py

ablate: lab.so WALK.so NO_GREEDY.so SCALAR.so NO_TWO.so NO_RUN.so
	$(PY) ablate.py

paired: lab.so SCALAR.so WALK.so
	$(PY) paired.py

.PHONY: python tables test test-c smoke format lint analyze quality bench ablate paired

.PHONY: test-js
test-js:
	bash js/build.sh
	$(PY) js/bench/fixtures.py .scratch/scale/corpus .scratch/js/smoke --smoke
	node js/test.mjs .scratch/js/smoke
