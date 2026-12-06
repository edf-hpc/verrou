/* Scalar operators of the verrou backend on special values: for every
   rounding mode, add, sub, mul, div and sqrt of double and float give the
   nearest result, the one rounded downward or the one rounded upward
   (bits ; zero of any sign when one of them is zero, NaN of any sign when
   the nearest result is NaN). Compiled natively with
   the backend.

   Arguments: zeros, infinities, NaN, denormals, the bounds of the normal
   numbers and ordinary values, by pairs, and random products and quotients
   rounded to zero or to a denormal.

   away_zero and zero: the one of largest or smallest magnitude.

   Regressions caught: mul and div of double rounded to zero stayed zero
   with away_zero without the former denormal hack of double ; x/inf and sqrt(0) (error 0*inf: NaN) moved to
   -denorm_min with nearness and to NaN with random and prandom ; mul and
   div of double rounded to zero moved to NaN with random and prandom
   without the former denormal hack of double. */

#include "interflop_verrou.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>

#ifdef USE_VERROU_FMA
#define FMA_LABEL ""
#else
#define FMA_LABEL " (no fma)"
#endif

static long nbChecks = 0, nbFailures = 0;
static std::mt19937_64 gen(2026);

static void panic (const char* msg) {
  fprintf(stderr, "panic: %s\n", msg);
  abort();
}

template<class T>
static bool sameBits (T a, T b) {
  return memcmp(&a, &b, sizeof(T)) == 0;
}

template<class T>
struct Op {
  const char* name;
  void (*op)(T, T, T*, void*);
  void (*nearest)(T, T, T*, void*);
  void (*upward)(T, T, T*, void*);
  void (*downward)(T, T, T*, void*);
  int direction; // 1: away from zero, -1: toward zero, 0: any of the three results
};

template<class T>
static void check (const Op<T>& o, T a, T b) {
  T r, rn, ru, rd;
  o.op(a, b, &r, nullptr);
  o.nearest(a, b, &rn, nullptr);
  o.upward(a, b, &ru, nullptr);
  o.downward(a, b, &rd, nullptr);
  nbChecks++;
  const bool zero = r == T(0) && (rn == T(0) || ru == T(0) || rd == T(0));
  const bool nan = std::isnan(r) && std::isnan(rn); // sign and payload of NaN not checked
  bool ok = zero || nan || sameBits(r, rn) || sameBits(r, ru) || sameBits(r, rd);
  if (o.direction != 0 && !std::isnan(rn)) {
    // the result of largest (away_zero) or smallest (zero) magnitude
    const bool upLarger = std::fabs(ru) > std::fabs(rd);
    const T expected = (o.direction > 0) == upLarger ? ru : rd;
    ok = sameBits(r, expected) || (r == T(0) && expected == T(0));
  }
  if (!ok) {
    if (++nbFailures <= 30) {
      fprintf(stderr, "FAIL %s: %a %a -> %a (nearest %a downward %a upward %a)\n", o.name,
              double(a), double(b), double(r), double(rn), double(rd), double(ru));
    }
  }
}

// random number of [1, 2) times 2^e, of random sign
template<class T>
static T randomValue (int e) {
  std::uniform_real_distribution<double> u(1., 2.);
  const T x = T(std::ldexp(u(gen), e));
  return (gen() & 1) ? -x : x;
}

template<class T>
static void run (const Op<T>& o) {
  typedef std::numeric_limits<T> L;
  const T base[] = {T(0), L::infinity(), L::quiet_NaN(), L::denorm_min(), T(L::denorm_min() * 77), L::min(),
                    T(L::min() * T(1.5)), L::max(), T(1), T(3), T(0.1), T(1e-30), T(1e30)};
  T values[2 * sizeof(base) / sizeof(base[0])];
  int n = 0;
  for (T x : base) {
    values[n++] = x;
    values[n++] = -x;
  }
  // pairs of special values, several draws per pair
  for (int i = 0; i < n; i++) {
    for (int j = 0; j < n; j++) {
      for (int k = 0; k < 8; k++) {
        check<T>(o, values[i], values[j]);
      }
    }
  }
  // products and quotients rounded to zero or to a denormal
  const int emin = L::min_exponent - L::digits; // exponent of denorm_min
  for (int k = 0; k < 20000; k++) {
    const int e1 = emin / 2 - int(gen() % 40);
    const int e2 = emin - e1 + int(gen() % (2 * L::digits)) - L::digits;
    check<T>(o, randomValue<T>(e1), randomValue<T>(e2));                    // mul
    check<T>(o, randomValue<T>(emin / 2), randomValue<T>(-emin / 2 + int(gen() % 60) - 10)); // div
  }
}

static int direction (const char* mode) {
  if (strcmp(mode, "AWAY_ZERO") == 0) {
    return 1;
  }
  if (strcmp(mode, "ZERO") == 0) {
    return -1;
  }
  return 0;
}

#define OP2(OP, T, MODE)                                                              \
  run<T>(Op<T>{#OP "_" #T "_" #MODE, interflop_verrou_##OP##_##T##_##MODE,               \
               interflop_verrou_##OP##_##T##_NEAREST, interflop_verrou_##OP##_##T##_UPWARD, \
               interflop_verrou_##OP##_##T##_DOWNWARD, direction(#MODE)})
// sqrt: b is not used
#define SQRT_WRAP(T, MODE)                                                            \
  [](T a, T, T* r, void* c) { interflop_verrou_sqrt_##T##_##MODE(a, r, c); }
#define OPSQRT(T, MODE)                                                               \
  run<T>(Op<T>{"sqrt_" #T "_" #MODE, SQRT_WRAP(T, MODE), SQRT_WRAP(T, NEAREST),          \
               SQRT_WRAP(T, UPWARD), SQRT_WRAP(T, DOWNWARD), direction(#MODE)})
#define TYPE(T, MODE) OP2(add, T, MODE); OP2(sub, T, MODE); OP2(mul, T, MODE); OP2(div, T, MODE); OPSQRT(T, MODE)
#define MODE(M) TYPE(double, M); TYPE(float, M)

int main () {
  verrou_set_panic_handler(&panic);
  verrou_set_seed(17);
  verrou_updatep_prandom_double(0.3);
  MODE(UPWARD); MODE(DOWNWARD); MODE(ZERO); MODE(AWAY_ZERO); MODE(FARTHEST);
  MODE(RANDOM); MODE(RANDOM_DET); MODE(RANDOM_COMDET); MODE(RANDOM_SCOMDET);
  MODE(NEARNESS); MODE(NEARNESS_DET); MODE(NEARNESS_COMDET); MODE(NEARNESS_SCOMDET);
  MODE(PRANDOM); MODE(PRANDOM_DET); MODE(PRANDOM_COMDET);
  MODE(SR_MONOTONIC); MODE(SR_SMONOTONIC);
  printf("test_special%s: %ld checks, %ld failed\n", FMA_LABEL, nbChecks, nbFailures);
  return nbFailures == 0 ? 0 : 1;
}
