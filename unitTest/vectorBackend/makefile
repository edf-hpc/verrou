# Vector operators of the verrou backend compared to the scalar ones, bit for
# bit (test_vector.cxx), natively with UBSan (make check-asan: with
# AddressSanitizer, longer to compile). Several
# configurations: SIMD (std::experimental::simd, native or fixed_size ABI,
# with the vector random generator) or loop. No installed verrou needed.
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
# _GLOBAL_OFFSET_TABLE_: provided by the linker (PIE by default, gcc 10)
ALLOWED_SYMBOLS=tinymt64_init _GLOBAL_OFFSET_TABLE_
ALL_CONFIGS=simd simd_fixed simd_vecrng loop

# without std::experimental::simd (gcc < 11: Debian 11), as configure: only
# the loop over the scalar operators
HAVE_SIMD:=$(shell printf '\043include <experimental/simd>\n' | g++ -std=c++17 -x c++ -fsyntax-only - 2>/dev/null && echo yes)
ifeq ($(HAVE_SIMD),yes)
SYMBOL_CONFIGS=simd simd_vecrng
CONFIGS=$(ALL_CONFIGS)
else
$(info std::experimental::simd not available: loop configuration only)
SYMBOL_CONFIGS=loop
CONFIGS=loop
endif

# the sanitizers only for the main configuration (compilation time of the backend)
FLAGS_simd=-std=c++17 -DVERROU_SIMD $(SANITIZE)
FLAGS_asan=-std=c++17 -DVERROU_SIMD $(SANITIZE_ASAN) -DTEST_ITERATIONS=1500
# fixed_size ABI of the simd types (the 32 bytes vectors of aarch64)
FLAGS_simd_fixed=-std=c++17 -DVERROU_SIMD -DVR_SIMD_FIXED_SIZE
# vector generator: random, nearness and prandom checked by their statistics
FLAGS_simd_vecrng=-std=c++17 -DVERROU_SIMD -DVERROU_VECTOR_RNG
FLAGS_loop=-std=c++11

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
	rm -f $(addprefix test_vector_,$(ALL_CONFIGS)) test_vector_asan backend_*.o
