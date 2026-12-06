# Vector operators of the verrou backend compared to the scalar ones, bit for
# bit (test_vector.cxx), natively with UBSan (make check-asan: with
# AddressSanitizer, longer to compile). Several
# configurations: SIMD (std::experimental::simd) or loop, with or without
# the denormal hacks of float. No installed verrou needed.
#
# check-symbols: the backend compiled as in the tool (-O2 -fno-builtin, no
# exceptions nor RTTI) must not call the libc nor the libm (stdx::fma, for
# instance, calls the fma function of the libm): its only undefined symbol
# is tinymt64_init. The tests themselves pass with such calls.

include ../flag.mk

SRC=../..
BACKEND=$(SRC)/interflop_backends/interflop_verrou
BACKEND_SRC=$(BACKEND)/interflop_verrou.cxx $(SRC)/interflop_backends/backend_mcaquad/common/tinymt64.c
SANITIZE=-fsanitize=undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
# AddressSanitizer: make check-asan (several minutes to compile the backend)
SANITIZE_ASAN=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
COMMON_FLAGS=-march=native $(FMAFLAG) $(AVX512FLAG) -ffp-contract=off -fno-builtin \
	-DUSE_VERROU_FMA -DUSE_VERROU_SQRT -DUSE_VERROU_OPTIM -DUSE_XOSHIRO \
	-DVERROU_NUM_NEARNESS=1 -DVERROU_DET_HASH=vr_xxhash_hash -DINTERFLOP_STATIC_INTERFACE_ENABLED \
	-I$(BACKEND) -I$(SRC)
FLAGS=-O1 -g -Wall -fno-strict-aliasing $(COMMON_FLAGS)
# flags of the tool (Makefile.am: VERROU_FLAG_CXX, with the -fno-stack-protector
# of AM_CFLAGS: gcc of Ubuntu protects the stack by default, __stack_chk_fail)
TOOL_FLAGS=-O2 -fno-exceptions -fno-rtti -fno-stack-protector $(COMMON_FLAGS)
ALLOWED_SYMBOLS=tinymt64_init
SYMBOL_CONFIGS=simd simd_vecrng

CONFIGS=simd simd_nohack simd_fixed simd_vecrng loop

# the sanitizers only for the main configuration (compilation time of the backend)
FLAGS_simd=-std=c++17 -DVERROU_SIMD -DVERROU_DENORM_HACKS_FLOAT $(SANITIZE)
FLAGS_asan=-std=c++17 -DVERROU_SIMD -DVERROU_DENORM_HACKS_FLOAT $(SANITIZE_ASAN) -DTEST_ITERATIONS=1500
FLAGS_simd_nohack=-std=c++17 -DVERROU_SIMD
# fixed_size ABI of the simd types (the 32 bytes vectors of aarch64)
FLAGS_simd_fixed=-std=c++17 -DVERROU_SIMD -DVERROU_DENORM_HACKS_FLOAT -DVR_SIMD_FIXED_SIZE
# vector generator: random, nearness and prandom checked by their statistics
FLAGS_simd_vecrng=-std=c++17 -DVERROU_SIMD -DVERROU_DENORM_HACKS_FLOAT -DVERROU_VECTOR_RNG
FLAGS_loop=-std=c++11 -DVERROU_DENORM_HACKS_FLOAT

TESTS=$(addprefix test_vector_,$(CONFIGS))

.PHONY: check check-asan check-symbols clean

check: $(TESTS) check-symbols
	@for t in $(TESTS) ; do \
		UBSAN_OPTIONS=print_stacktrace=1 ./$$t || exit 1 ; \
	done

check-symbols: $(addprefix backend_,$(addsuffix .o,$(SYMBOL_CONFIGS)))
	@for o in $^ ; do \
		extra=$$(nm -u $$o | awk '{print $$2}' | grep -vx $(addprefix -e ,$(ALLOWED_SYMBOLS))) ; \
		if [ -n "$$extra" ] ; then echo "FAIL $$o calls: $$extra" ; exit 1 ; fi ; \
		echo "check-symbols $$o: ok" ; \
	done

# without UBSan (it adds its own symbols)
backend_%.o: $(BACKEND_SRC) $(wildcard $(BACKEND)/*.h $(BACKEND)/*.hxx)
	g++ $(TOOL_FLAGS) $(filter-out $(SANITIZE),$(FLAGS_$*)) -c -o $@ $(BACKEND)/interflop_verrou.cxx

check-asan: test_vector_asan
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1 ./test_vector_asan

test_vector_%: test_vector.cxx $(BACKEND_SRC) $(wildcard $(BACKEND)/*.h $(BACKEND)/*.hxx)
	g++ $(FLAGS) $(FLAGS_$*) -DTEST_CONFIG='"$*"' -o $@ test_vector.cxx $(BACKEND_SRC)

clean:
	rm -f $(TESTS) test_vector_asan backend_*.o
