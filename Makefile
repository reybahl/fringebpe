CC = clang
ARCH = -mcpu=native
CFLAGS = -std=c11 -O3 -fPIC -Wall -Wextra -pedantic $(ARCH)
PY = .venv/bin/python
lab.so: bpe.c
	$(CC) $(CFLAGS) -shared $< -o $@
tables:
	$(PY) generate.py
test: lab.so
	$(PY) check.py --unicode
bench: lab.so
	$(PY) bench.py
%.so: bpe.c
	$(CC) $(CFLAGS) -D$* -shared $< -o $@
.PHONY: tables test bench
driver: bpe.c driver.c bpe.h
	$(CC) $(CFLAGS) bpe.c driver.c -o $@
san: bpe.c driver.c bpe.h
	$(CC) -std=c11 -O1 -g -fsanitize=address,undefined bpe.c driver.c -o $@
WALK.so: walk.h
lab.so: bpe.h
ablate: lab.so WALK.so NO_GREEDY.so SCALAR.so NO_TWO.so NO_RUN.so
	$(PY) ablate.py
paired: lab.so SCALAR.so WALK.so
	$(PY) paired.py
.PHONY: ablate paired

EXT = $(shell $(PY) -c 'import sysconfig;print(sysconfig.get_config_var("EXT_SUFFIX"))')
INC = $(shell $(PY) -c 'import sysconfig;print(sysconfig.get_path("include"))')
PYLINK = $(if $(filter Darwin,$(shell uname)),-bundle -undefined dynamic_lookup,-shared)
python: fringebpe$(EXT)
fringebpe$(EXT): bpe.c bpe.h release/pyfringe.c
	$(CC) $(CFLAGS) -DASCII_DISPATCH $(EXTRA) $(PYLINK) -I. -I$(INC) bpe.c release/pyfringe.c -o $@
.PHONY: python
