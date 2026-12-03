export INSTALLPATH = $(shell bash ../installpath)
export BASH_ENV=$(INSTALLPATH)/env.sh
export SHELL=bash
VALGRIND ?= valgrind

.PHONY: check clean

check: seed forkout
	VALGRIND="$(VALGRIND)" ./check.sh

seed: seed.c
	$(CC) -O0 -g -pthread -o $@ $<

forkout: forkout.c
	$(CC) -O0 -g -o $@ $<

clean:
	rm -rf seed forkout verrou.log gen-*.exclude out
