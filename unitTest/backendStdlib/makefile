# No backend calls a service of interflop_stdlib (malloc, getenv, printf...),
# the libc or the core of Valgrind during an arithmetic operation: static
# analysis of the objects of the build tree (phase R, task R11). No installed
# verrou needed, objdump needed.

SRC=../..
OBJECTS=$(wildcard $(SRC)/interflop_backends/*/verrou_*-*.o $(SRC)/interflop_backends/*/common/verrou_*-*.o \
                   $(SRC)/interflop/*/verrou_*-*.o $(SRC)/interflop/verrou_*-*.o)

.PHONY: check clean

check:
	python3 ./check_backend_stdlib.py $(OBJECTS)

clean:
