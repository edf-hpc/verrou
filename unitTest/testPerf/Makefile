SRC=stencil.cpp

BIN=stencil
FLAGS=-Wall -g

BUILDDEP=Makefile
#CPP=clang++
CPP=g++

include ../flag.mk

FMAFLAG=-march=native $(AVX512FLAG) -DSTENCIL_WITH_FMA


all: vec $(BIN)-O3-FLOAT $(BIN)-O3-DOUBLE $(BIN)-O0-FLOAT $(BIN)-O0-DOUBLE $(BIN)-O3-FLOAT-FMA $(BIN)-O3-DOUBLE-FMA $(BIN)-O0-FLOAT-FMA $(BIN)-O0-DOUBLE-FMA $(BIN)-O3-DOUBLE-FMA-OMP $(BIN)-O3-FLOAT-FMA-OMP

$(BIN)-O3-FLOAT: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O3 -DFLOAT $(SRC) -o $@

$(BIN)-O3-DOUBLE: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O3 -DDOUBLE $(SRC) -o $@

$(BIN)-O0-FLOAT: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O0 -DFLOAT $(SRC) -o $@

$(BIN)-O0-DOUBLE: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O0 -DDOUBLE $(SRC) -o $@

$(BIN)-O3-FLOAT-FMA: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O3 -DFLOAT $(FMAFLAG) $(SRC) -o $@

$(BIN)-O3-DOUBLE-FMA: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O3 -DDOUBLE $(FMAFLAG) $(SRC) -o $@

$(BIN)-O0-FLOAT-FMA: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O0 -DFLOAT $(FMAFLAG) $(SRC) -o $@

$(BIN)-O0-DOUBLE-FMA: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O0 -DDOUBLE $(FMAFLAG) $(SRC) -o $@

# OpenMP variants (parallel loop over z ; OMP_NUM_THREADS sets the number of threads)
$(BIN)-O3-DOUBLE-FMA-OMP: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O3 -DDOUBLE $(FMAFLAG) -fopenmp $(SRC) -o $@

$(BIN)-O3-FLOAT-FMA-OMP: $(SRC) $(BUILDDEP)
	$(CPP) $(FLAGS) -O3 -DFLOAT $(FMAFLAG) -fopenmp $(SRC) -o $@


# Packed operations (vecKernel.c): vector and scalar versions of the same loops, without FMA.
# x86_64: AVX (256 bits) and SSE (128 bits) ; other architectures: the native vectors (NEON)
ifeq ($(shell uname -m),x86_64)
VEC_KINDS=AVX SSE SCAL
VEC_FLAGS_AVX=-mavx2 -mno-fma $(AVX512FLAG)
VEC_FLAGS_SSE=-mno-avx
VEC_FLAGS_SCAL=-mavx2 -mno-fma $(AVX512FLAG) -fno-tree-vectorize
else
VEC_KINDS=VEC SCAL
VEC_FLAGS_VEC=-ffp-contract=off
VEC_FLAGS_SCAL=-ffp-contract=off -fno-tree-vectorize
endif
VEC_BINS=$(foreach t,DOUBLE FLOAT,$(foreach v,$(VEC_KINDS),vecKernel-$(t)-$(v)))
.PHONY: vec
vec: $(VEC_BINS)

vecKernel-%: vecKernel.c $(BUILDDEP)
	gcc -Wall -g -O3 -fno-math-errno -D$(word 1,$(subst -, ,$*)) $(VEC_FLAGS_$(word 2,$(subst -, ,$*))) vecKernel.c -o $@ -lm

clean:
	rm -f $(VEC_BINS)
	rm $(BIN)-O3-FLOAT $(BIN)-O3-DOUBLE $(BIN)-O0-FLOAT $(BIN)-O0-DOUBLE $(BIN)-O3-FLOAT-FMA $(BIN)-O3-DOUBLE-FMA $(BIN)-O0-FLOAT-FMA $(BIN)-O0-DOUBLE-FMA $(BIN)-O3-DOUBLE-FMA-OMP $(BIN)-O3-FLOAT-FMA-OMP
