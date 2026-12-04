# Native tests of the core of verrou: the sources which only use the
# system services of vr_sys.h are compiled with the libc (VR_SYS_NATIVE)
# and the sanitizers, impossible inside Valgrind. No installed verrou needed.
# vr_sys_native.c and .h (the libc implementation) are used by these tests
# only: they are kept here, out of the tool's sources.

SRC=../..
CORE_SRC=vr_sys_native.c $(SRC)/vr_expand.c $(SRC)/vr_output.c $(SRC)/vr_exclude.c
CORE_HDR=$(SRC)/vr_sys.h vr_sys_native.h $(SRC)/vr_expand.h $(SRC)/vr_output.h $(SRC)/vr_exclude.h
SANITIZE=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
CFLAGS=-std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter -Werror $(SANITIZE) -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2 -DVR_SYS_NATIVE -I. -I$(SRC)

TESTS=test_sys test_exclude test_output

.PHONY: check clean

check: $(TESTS)
	@for t in $(TESTS) ; do \
		ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1 ./$$t || exit 1 ; \
	done

test_%: test_%.c test_common.h $(CORE_SRC) $(CORE_HDR)
	$(CC) $(CFLAGS) -o $@ $< $(CORE_SRC)

clean:
	rm -rf $(TESTS) tmp_coreNative
