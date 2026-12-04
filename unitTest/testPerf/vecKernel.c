/* Cost of the packed floating-point operations under verrou: the same loops
   compiled as packed AVX (4 doubles or 8 floats per instruction), packed
   SSE (2 or 4) or scalar instructions. Without FMA: the FMA instructions
   are split into scalar operations by Valgrind.

   usage: vecKernel [iterations]
   output: one line per operation, the minimum over 5 runs, in ns per
   element; and a checksum of the results. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#ifdef FLOAT
typedef float RealType;
#define SQRT sqrtf
#else
typedef double RealType;
#define SQRT sqrt
#endif

#define N 4096
static RealType a[N] __attribute__((aligned(64)));
static RealType b[N] __attribute__((aligned(64)));
static RealType c[N] __attribute__((aligned(64)));

static double now (void) {
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec + 1e-9 * t.tv_nsec;
}

__attribute__((noinline)) static void kadd (void) { for (int i = 0; i < N; i++) c[i] = a[i] + b[i]; }
__attribute__((noinline)) static void ksub (void) { for (int i = 0; i < N; i++) c[i] = a[i] - b[i]; }
__attribute__((noinline)) static void kmul (void) { for (int i = 0; i < N; i++) c[i] = a[i] * b[i]; }
__attribute__((noinline)) static void kdiv (void) { for (int i = 0; i < N; i++) c[i] = a[i] / b[i]; }
__attribute__((noinline)) static void ksqrt (void) { for (int i = 0; i < N; i++) c[i] = SQRT(a[i]); }

int main (int argc, char** argv) {
   int iterations = argc > 1 ? atoi(argv[1]) : 100;
   for (int i = 0; i < N; i++) {
      a[i] = 1 + i * 1e-3;
      b[i] = 3 - i * 1e-4;
   }
   void (*kernels[])(void) = {kadd, ksub, kmul, kdiv, ksqrt};
   const char* names[] = {"add", "sub", "mul", "div", "sqrt"};
   double checksum = 0;
   for (int k = 0; k < 5; k++) {
      double best = 1e30;
      for (int r = 0; r < 5; r++) {
         double t0 = now();
         for (int it = 0; it < iterations; it++) {
            kernels[k]();
         }
         double t = now() - t0;
         if (t < best) {
            best = t;
         }
      }
      for (int i = 0; i < N; i++) {
         checksum += c[i];
      }
      printf("%-4s %6.2f ns/elem\n", names[k], best * 1e9 / ((double)iterations * N));
   }
   printf("checksum %.17g\n", checksum);
   return 0;
}
