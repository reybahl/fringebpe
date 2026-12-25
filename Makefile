CC = cc
ARCH = $(if $(filter Darwin-arm64,$(shell uname -s)-$(shell uname -m)),-mcpu=native,-march=native)
CFLAGS = -std=c11 -O3 -fPIC -Wall -Wextra -pedantic $(ARCH)
PY = .venv/bin/python
EXT = $(shell $(PY) -c 'import sysconfig;print(sysconfig.get_config_var("EXT_SUFFIX"))')
INC = $(shell $(PY) -c 'import sysconfig;print(sysconfig.get_path("include"))')
PYLINK = $(if $(filter Darwin,$(shell uname)),-bundle -undefined dynamic_lookup,-shared)
TEST_SOURCES = $(wildcard tests/*.c)
NATIVE_SOURCES = $(wildcard *.c *.h python/*.c benchmarks/scale/*.c benchmarks/scale/*.cc js/*.c tests/*.h) $(TEST_SOURCES)
STRICT = -std=c11 -I. -isystem "$(INC)" -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes -Werror
ANALYZE = --analyze -Xanalyzer -analyzer-werror -Xanalyzer -analyzer-output=text
TOOLS = .venv/bin
JS_SOURCES = $(wildcard benchmarks/*.mjs js/*.mjs js/bench/*.mjs js/browser/*.mjs)
OXFMT = npx --yes --package=oxfmt@0.84.0 oxfmt
OXLINT = npx --yes --package=oxlint@1.99.0 oxlint

lab.so: bpe.c bpe.h
	$(CC) $(CFLAGS) -shared $< -o $@

driver: bpe.c driver.c bpe.h
	$(CC) $(CFLAGS) -DASCII_DISPATCH bpe.c driver.c -o $@

python: bpe.c bpe.h python/pyfringe.c
	$(CC) $(CFLAGS) -DASCII_DISPATCH $(EXTRA) $(PYLINK) -I. -I"$(INC)" bpe.c python/pyfringe.c -o fringebpe$(EXT)

tables:
	$(PY) generate.py

test: test-c driver python lab.so
	TEST_CPYTHON=1 $(PY) check.py --quick
	PYTHONPATH=. $(PY) tests/ownership.py
	$(PY) -m unittest discover -s tests

test-full: test
	TEST_CPYTHON=1 $(PY) check.py --unicode

native-test: bpe.c bpe.h tests/native.h $(TEST_SOURCES)
	$(CC) $(CFLAGS) -UNDEBUG -DFRINGEBPE_TEST -DASCII_DISPATCH -I. bpe.c $(TEST_SOURCES) -o $@

test-c: native-test
	./native-test

smoke: test

sanitize:
	bash release/sanitize.sh

# Developer targets use locked C/Python tools and pinned Oxc tools.
format: format-js
	$(TOOLS)/clang-format -i $(NATIVE_SOURCES)
	$(TOOLS)/ruff check --fix .
	$(TOOLS)/ruff format .

format-js:
	$(OXFMT) --write $(JS_SOURCES) .oxfmtrc.json

lint-js:
	$(OXFMT) --check $(JS_SOURCES) .oxfmtrc.json
	$(OXLINT) --deny-warnings $(JS_SOURCES)

lint: lint-js
	$(TOOLS)/clang-format --dry-run --Werror $(NATIVE_SOURCES)
	$(TOOLS)/ruff format --check .
	$(TOOLS)/ruff check .
	$(TOOLS)/ty check
	$(CC) $(STRICT) -fsyntax-only bpe.c driver.c $(TEST_SOURCES) python/pyfringe.c
	$(CC) $(STRICT) -DASCII_DISPATCH -fsyntax-only bpe.c
	$(CC) $(STRICT) -DSCALAR -fsyntax-only bpe.c

analyze:
	clang $(STRICT) $(ANALYZE) bpe.c driver.c python/pyfringe.c
	clang $(STRICT) $(ANALYZE) -DASCII_DISPATCH bpe.c

quality: lint analyze smoke

bench: driver
	./driver o200k_base.tkb README.md ids 100
	./driver cl100k_base.tkb README.md ids 100

bench-scale:
	bash benchmarks/run.sh scale

bench-js:
	bash benchmarks/run.sh node

bench-browser:
	bash benchmarks/run.sh browser

bench-all:
	bash benchmarks/run.sh all

charts:
	node benchmarks/charts.mjs

test-benchmarks:
	node benchmarks/check.mjs

.PHONY: python tables test test-full test-c smoke sanitize format format-js lint lint-js analyze quality bench bench-scale bench-js bench-browser bench-all charts test-benchmarks

.PHONY: test-js
test-js:
	bash js/build.sh
	$(PY) js/bench/fixtures.py .scratch/scale/corpus .scratch/js/smoke --smoke
	node js/test.mjs .scratch/js/smoke
