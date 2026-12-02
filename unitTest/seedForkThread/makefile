export INSTALLPATH = $(shell bash ../installpath)
export BASH_ENV=$(INSTALLPATH)/env.sh
export SHELL=bash
VALGRIND ?= valgrind

.PHONY: check clean

check: seed
	VALGRIND="$(VALGRIND)" ./check.sh

seed: seed.c
	$(CC) -O0 -g -pthread -o $@ $<

clean:
	rm -f seed verrou.log gen-*.exclude
