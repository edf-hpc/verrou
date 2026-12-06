# Scalar operators of the verrou backend on special values (test_special.cxx):
# each result is the nearest one, the one rounded downward or the one
# rounded upward. Compiled natively with the backend, without and with the
# denormal hacks (configure --with-verrou-denorm-hack): the float and double
# hacks alone are not built (compilation time), both being active in 'all'.
# No installed verrou needed.

include ../flag.mk

SRC=../..
BACKEND=$(SRC)/interflop_backends/interflop_verrou
BACKEND_SRC=$(BACKEND)/interflop_verrou.cxx $(SRC)/interflop_backends/backend_mcaquad/common/tinymt64.c
FLAGS=-O2 -g -Wall -fno-strict-aliasing -march=native $(FMAFLAG) $(AVX512FLAG) -ffp-contract=off -std=c++11 \
	-DUSE_VERROU_FMA -DUSE_VERROU_SQRT -DUSE_VERROU_OPTIM -DUSE_XOSHIRO \
	-DVERROU_NUM_NEARNESS=1 -DVERROU_DET_HASH=vr_xxhash_hash -DINTERFLOP_STATIC_INTERFACE_ENABLED \
	-I$(BACKEND) -I$(SRC)

CONFIGS=none all
FLAGS_none=
FLAGS_all=-DVERROU_DENORM_HACKS_FLOAT -DVERROU_DENORM_HACKS_DOUBLE

# directed rounding of float near the underflow (test_directed.cxx): with the
# denormal hack of float (without it, the operations are not all perturbed)
TESTS=$(addprefix test_special_,$(CONFIGS)) test_directed

.PHONY: check clean

check: $(TESTS)
	@for t in $(TESTS) ; do \
		./$$t || exit 1 ; \
	done

test_special_%: test_special.cxx $(BACKEND_SRC) $(wildcard $(BACKEND)/*.h $(BACKEND)/*.hxx)
	g++ $(FLAGS) $(FLAGS_$*) -DTEST_CONFIG='"$*"' -o $@ test_special.cxx $(BACKEND_SRC)

test_directed: test_directed.cxx $(BACKEND_SRC) $(wildcard $(BACKEND)/*.h $(BACKEND)/*.hxx)
	g++ $(FLAGS) -DVERROU_DENORM_HACKS_FLOAT -o $@ test_directed.cxx $(BACKEND_SRC)

clean:
	rm -f $(TESTS)
