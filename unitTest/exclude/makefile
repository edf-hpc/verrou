export INSTALLPATH = $(shell bash ../installpath)
export BASH_ENV=$(INSTALLPATH)/env.sh
export SHELL=bash
VALGRIND ?= valgrind

.PHONY: check clean

check: excl
	VALGRIND="$(VALGRIND)" ./check.sh

excl: excl.c
	$(CC) -O0 -g -o $@ $<

clean:
	rm -f excl rules.exclude gen.exclude verrou.log
