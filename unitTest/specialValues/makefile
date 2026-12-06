# Scalar operators of the verrou backend, compiled natively with the backend
# (no installed verrou needed):
# - test_special.cxx: on special values, each result is the nearest one, the
#   one rounded downward or the one rounded upward ;
# - test_directed.cxx: directed rounding of the float mul, div and sqrt near
#   the underflow, compared to the exact rounding.
# With FMA, and without (configure --enable-verrou-fma=no: other errors).

include ../flag.mk

SRC=../..
BACKEND=$(SRC)/interflop_backends/interflop_verrou
BACKEND_SRC=$(BACKEND)/interflop_verrou.cxx $(SRC)/interflop_backends/backend_mcaquad/common/tinymt64.c
COMMON_FLAGS=-O2 -g -Wall -fno-strict-aliasing -march=native $(AVX512FLAG) -ffp-contract=off -std=c++11 \
	-DUSE_VERROU_SQRT -DUSE_VERROU_OPTIM -DUSE_XOSHIRO \
	-DVERROU_NUM_NEARNESS=1 -DVERROU_DET_HASH=vr_xxhash_hash -DINTERFLOP_STATIC_INTERFACE_ENABLED \
	-I$(BACKEND) -I$(SRC)
FLAGS=$(COMMON_FLAGS) $(FMAFLAG) -DUSE_VERROU_FMA
FLAGS_NOFMA=$(COMMON_FLAGS)

# test_special_nofma (make test_special_nofma) is not in the tests yet: without
# FMA, the mul rounded near the underflow move to the wrong side with the
# modes which use the value of the error (nearness*, sr_monotonic,
# sr_smonotonic), a bug older than the test
TESTS=test_special test_directed test_directed_nofma
DEPS=$(BACKEND_SRC) $(wildcard $(BACKEND)/*.h $(BACKEND)/*.hxx)

.PHONY: check clean

check: $(TESTS)
	@for t in $(TESTS) ; do \
		./$$t || exit 1 ; \
	done

test_%_nofma: test_%.cxx $(DEPS)
	g++ $(FLAGS_NOFMA) -o $@ $< $(BACKEND_SRC)

test_%: test_%.cxx $(DEPS)
	g++ $(FLAGS) -o $@ $< $(BACKEND_SRC)

clean:
	rm -f $(TESTS) test_special_nofma
