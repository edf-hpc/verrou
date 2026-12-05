/* Vector operators of the verrou backend (interflop_verrou_<op>_<type>_x<N>_<MODE>):
   same results and same draws of the random generator as N calls of the
   scalar operator, bit for bit. Compiled natively with the backend (with
   or without VERROU_SIMD and VERROU_DENORM_HACKS_FLOAT).

   For each operator, many vectors of arguments: regular lanes (the SIMD
   fast path) and lanes of every special kind (zero, subnormal, infinity,
   NaN, overflow, mul and div below 1e-270, exact and cancelled
   operations), alone or mixed with regular lanes. */

#include "interflop_verrou.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>
#include <vector>

#ifndef TEST_ITERATIONS
#define TEST_ITERATIONS 12000 // vectors per operator
#endif

static std::mt19937_64 gen(12345);
static int nbChecks = 0, nbFailures = 0;

static void panic (const char* msg) {
  fprintf(stderr, "panic: %s\n", msg);
  abort();
}

static uint64_t randU (uint64_t n) { return gen() % n; }

template<class T> struct Info;
template<> struct Info<double> { typedef uint64_t U; static const int mant = 52; static const int bias = 1023; static const int emax = 1023; };
template<> struct Info<float>  { typedef uint32_t U; static const int mant = 23; static const int bias = 127; static const int emax = 127; };

// random number with an exponent in [emin, emax]
template<class T>
static T randExp (int emin, int emax) {
  typedef typename Info<T>::U U;
  const U mant = U(gen()) & ((U(1) << Info<T>::mant) - 1);
  const U e = U(emin + int(randU(emax - emin + 1)) + Info<T>::bias);
  U bits = (e << Info<T>::mant) | mant;
  if (gen() & 1) {
    bits |= U(1) << (sizeof(T) * 8 - 1);
  }
  T res;
  memcpy(&res, &bits, sizeof(T));
  return res;
}

template<class T>
static T special () {
  typedef std::numeric_limits<T> L;
  const T values[] = {T(0), -T(0), L::infinity(), -L::infinity(), L::quiet_NaN(), L::denorm_min(),
                      -L::denorm_min(), L::min(), -L::min(), L::max(), -L::max(), T(1), T(-1), T(3),
                      L::min() * T(1.5), T(L::denorm_min() * 77)};
  return values[randU(sizeof(values) / sizeof(values[0]))];
}

// one lane of arguments: kind 0 = regular
template<class T>
static void lane (int kind, T& a, T& b) {
  switch (kind) {
  case 0: a = randExp<T>(-20, 20); b = randExp<T>(-20, 20); break;
  case 1: a = randExp<T>(-Info<T>::emax + 1, Info<T>::emax); b = randExp<T>(-Info<T>::emax + 1, Info<T>::emax); break;
  case 2: a = T(int(randU(2000)) - 1000); b = T(int(randU(2000)) - 1000); break;            // exact
  case 3: a = randExp<T>(-5, 5); b = -a * (T(1) + std::numeric_limits<T>::epsilon() * T(randU(8))); break; // cancellation
  case 4: a = special<T>(); b = randExp<T>(-5, 5); break;
  case 5: a = randExp<T>(-5, 5); b = special<T>(); break;
  case 6: a = special<T>(); b = special<T>(); break;
  case 7: a = randExp<T>(-900 * Info<T>::emax / 1023, -880 * Info<T>::emax / 1023); b = randExp<T>(-5, 5); break; // near 1e-270
  case 8: a = randExp<T>(Info<T>::emax - 30, Info<T>::emax); b = randExp<T>(-2, 30); break;       // near overflow
  case 9: a = randExp<T>(-Info<T>::emax + 20, -Info<T>::emax + 40); b = randExp<T>(-30, 2); break; // near underflow
  default: a = b = 0;
  }
}

static std::vector<uint8_t> state () {
  std::vector<uint8_t> s(verrou_rand_state_size());
  verrou_rand_state_save(s.data());
  return s;
}

template<class T, int N>
static void report (const char* name, const T* a, const T* b, const T* rv, const T* rs, bool sameState) {
  nbFailures++;
  if (nbFailures > 20) {
    return;
  }
  fprintf(stderr, "FAIL %s%s\n", name, sameState ? "" : " (state of the generator)");
  for (int i = 0; i < N; i++) {
    fprintf(stderr, "  lane %d: %a %a -> vector %a scalar %a\n", i, double(a[i]), double(b[i]), double(rv[i]), double(rs[i]));
  }
}

// same results (bits) and same state of the generator
template<class T, int N, class VEC, class SCAL>
static void check (const char* name, VEC vec, SCAL scal, const T* a, const T* b) {
  T rv[N], rs[N];
  const std::vector<uint8_t> s0 = state();
  vec(a, b, rv);
  const std::vector<uint8_t> sv = state();
  verrou_rand_state_restore(s0.data());
  for (int i = 0; i < N; i++) {
    scal(a[i], b[i], rs + i);
  }
  const std::vector<uint8_t> ss = state();
  nbChecks++;
  const bool sameState = sv == ss;
  if (memcmp(rv, rs, sizeof(rv)) != 0 || !sameState) {
    report<T, N>(name, a, b, rv, rs, sameState);
  }
}

template<class T, int N, class VEC, class SCAL>
static void run (const char* name, VEC vec, SCAL scal) {
  T a[N], b[N];
  for (int it = 0; it < TEST_ITERATIONS; it++) {
    // mostly regular vectors (fast path), else lanes of random kinds,
    // or one special lane among regular ones
    const int choice = int(randU(10));
    for (int i = 0; i < N; i++) {
      int kind = 0;
      if (choice >= 6) {
        kind = int(randU(10));
      }
      lane<T>(kind, a[i], b[i]);
    }
    if (choice == 5) {
      lane<T>(1 + int(randU(9)), a[randU(N)], b[randU(N)]);
    }
    check<T, N>(name, vec, scal, a, b);
  }
}

#define BIN(OP, T, N, MODE)                                                                  \
  run<T, N>(#OP "_" #T "_x" #N "_" #MODE,                                                    \
            [](const T* a, const T* b, T* r) { interflop_verrou_##OP##_##T##_x##N##_##MODE(a, b, r, nullptr); }, \
            [](T a, T b, T* r) { interflop_verrou_##OP##_##T##_##MODE(a, b, r, nullptr); })
#define UN(OP, T, N, MODE)                                                                   \
  run<T, N>(#OP "_" #T "_x" #N "_" #MODE,                                                    \
            [](const T* a, const T* b, T* r) { interflop_verrou_##OP##_##T##_x##N##_##MODE(a, r, nullptr); }, \
            [](T a, T b, T* r) { interflop_verrou_##OP##_##T##_##MODE(a, r, nullptr); })

#define WIDTHS(M, OP, MODE) M(OP, double, 2, MODE); M(OP, double, 4, MODE); M(OP, float, 4, MODE); M(OP, float, 8, MODE)
#define OPS(MODE) WIDTHS(BIN, add, MODE); WIDTHS(BIN, sub, MODE); WIDTHS(BIN, mul, MODE); WIDTHS(BIN, div, MODE); WIDTHS(UN, sqrt, MODE)

int main () {
  verrou_set_panic_handler(&panic);
  verrou_set_seed(42);
  verrou_updatep_prandom_double(0.3); // probability of prandom
  // SIMD rounding modes
  OPS(UPWARD); OPS(DOWNWARD); OPS(ZERO); OPS(AWAY_ZERO); OPS(RANDOM);
  // decision lane by lane ; FARTHEST: loop over the scalar operator
  OPS(RANDOM_DET); OPS(RANDOM_COMDET); OPS(RANDOM_SCOMDET); OPS(PRANDOM); OPS(PRANDOM_DET); OPS(PRANDOM_COMDET);
  OPS(NEARNESS); OPS(NEARNESS_DET); OPS(NEARNESS_COMDET); OPS(NEARNESS_SCOMDET); OPS(SR_MONOTONIC); OPS(SR_SMONOTONIC);
  OPS(FARTHEST);
  printf("test_vector %s: %d checks, %d failed\n", TEST_CONFIG, nbChecks, nbFailures);
  return nbFailures == 0 ? 0 : 1;
}
