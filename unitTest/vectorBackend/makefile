# Vector operators of the verrou backend compared to the scalar ones, bit for
# bit (test_vector.cxx), natively with the sanitizers. Several
# configurations: SIMD (std::experimental::simd) or loop, with or without
# the denormal hacks of float. No installed verrou needed.

include ../flag.mk

SRC=../..
BACKEND=$(SRC)/interflop_backends/interflop_verrou
BACKEND_SRC=$(BACKEND)/interflop_verrou.cxx $(SRC)/interflop_backends/backend_mcaquad/common/tinymt64.c
SANITIZE=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
FLAGS=-O1 -g -Wall -fno-strict-aliasing -march=native $(FMAFLAG) $(AVX512FLAG) -ffp-contract=off \
	-DUSE_VERROU_FMA -DUSE_VERROU_SQRT -DUSE_VERROU_OPTIM -DUSE_XOSHIRO \
	-DVERROU_NUM_NEARNESS=1 -DVERROU_DET_HASH=vr_xxhash_hash -DINTERFLOP_STATIC_INTERFACE_ENABLED \
	-I$(BACKEND) -I$(SRC)

CONFIGS=simd simd_nohack simd_fixed loop

# the sanitizers only for the main configuration (compilation time of the backend)
FLAGS_simd=-std=c++17 -DVERROU_SIMD -DVERROU_DENORM_HACKS_FLOAT $(SANITIZE)
FLAGS_simd_nohack=-std=c++17 -DVERROU_SIMD
# fixed_size ABI of the simd types (the 32 bytes vectors of aarch64)
FLAGS_simd_fixed=-std=c++17 -DVERROU_SIMD -DVERROU_DENORM_HACKS_FLOAT -DVR_SIMD_FIXED_SIZE
FLAGS_loop=-std=c++11 -DVERROU_DENORM_HACKS_FLOAT

TESTS=$(addprefix test_vector_,$(CONFIGS))

.PHONY: check clean

check: $(TESTS)
	@for t in $(TESTS) ; do \
		UBSAN_OPTIONS=print_stacktrace=1 ./$$t || exit 1 ; \
	done

test_vector_%: test_vector.cxx $(BACKEND_SRC) $(wildcard $(BACKEND)/*.h $(BACKEND)/*.hxx)
	g++ $(FLAGS) $(FLAGS_$*) -DTEST_CONFIG='"$*"' -o $@ test_vector.cxx $(BACKEND_SRC)

clean:
	rm -f $(TESTS)
