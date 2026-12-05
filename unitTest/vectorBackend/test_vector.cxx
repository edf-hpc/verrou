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
#include <cmath>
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

#ifdef VERROU_VECTOR_RNG
/*--- Vector generator (--enable-verrou-vector-rng): other draws than the
      scalar operators, checked by their reproducibility and statistics ---*/

static void checkTrue (bool ok, const char* what) {
  nbChecks++;
  if (!ok) {
    nbFailures++;
    fprintf(stderr, "FAIL %s\n", what);
  }
}

// |frequency - p| < 5 sigma
static void checkFrequency (long count, long n, double p, const char* what) {
  const double f = double(count) / n;
  const double sigma = std::sqrt(p * (1 - p) / n);
  nbChecks++;
  if (std::fabs(f - p) > 5 * sigma) {
    nbFailures++;
    fprintf(stderr, "FAIL %s: frequency %f, expected %f (sigma %f)\n", what, f, p, sigma);
  }
}

template<class T, int N, class VEC>
static void sequence (VEC vec, T a, T b, int n, std::vector<T>& out) {
  T va[N], vb[N], r[N];
  for (int i = 0; i < N; i++) {
    va[i] = a;
    vb[i] = b;
  }
  for (int k = 0; k < n; k++) {
    vec(va, vb, r);
    out.insert(out.end(), r, r + N);
  }
}

/* x = a op b with a constant inexact error: P(result != nearest) for each
   lane, P(two lanes move), P(a lane moves at two consecutive calls) */
template<class T, int N, class VEC>
static void statistics (const char* name, VEC vec, T a, T b, T nearest, double p) {
  const int n = 40000;
  std::vector<T> res;
  sequence<T, N>(vec, a, b, n, res);
  long moved[N] = {0}, both = 0, consecutive = 0;
  for (int k = 0; k < n; k++) {
    for (int i = 0; i < N; i++) {
      moved[i] += res[k * N + i] != nearest;
    }
    both += (res[k * N] != nearest) && (res[k * N + 1] != nearest);
    if (k > 0) {
      consecutive += (res[k * N] != nearest) && (res[(k - 1) * N] != nearest);
    }
  }
  char what[200];
  for (int i = 0; i < N; i++) {
    snprintf(what, sizeof what, "%s lane %d", name, i);
    checkFrequency(moved[i], n, p, what);
  }
  snprintf(what, sizeof what, "%s lanes 0 and 1", name);
  checkFrequency(both, n, p * p, what);
  snprintf(what, sizeof what, "%s consecutive", name);
  checkFrequency(consecutive, n - 1, p * p, what);
}

template<class T, int N>
static void vectorRng (const char* type) {
  typedef void (*Vec2)(const T*, const T*, T*, void*);
  const bool dbl = sizeof(T) == 8;
  // modes with the draws of the vector generator
  Vec2 add_random, add_nearness, add_prandom;
  if constexpr (sizeof(T) == 8) {
    if constexpr (N == 2) { add_random = interflop_verrou_add_double_x2_RANDOM; add_nearness = interflop_verrou_add_double_x2_NEARNESS; add_prandom = interflop_verrou_add_double_x2_PRANDOM; }
    else { add_random = interflop_verrou_add_double_x4_RANDOM; add_nearness = interflop_verrou_add_double_x4_NEARNESS; add_prandom = interflop_verrou_add_double_x4_PRANDOM; }
  } else {
    if constexpr (N == 4) { add_random = interflop_verrou_add_float_x4_RANDOM; add_nearness = interflop_verrou_add_float_x4_NEARNESS; add_prandom = interflop_verrou_add_float_x4_PRANDOM; }
    else { add_random = interflop_verrou_add_float_x8_RANDOM; add_nearness = interflop_verrou_add_float_x8_NEARNESS; add_prandom = interflop_verrou_add_float_x8_PRANDOM; }
  }
  auto random = [&](const T* a, const T* b, T* r) { add_random(a, b, r, nullptr); };
  auto nearness = [&](const T* a, const T* b, T* r) { add_nearness(a, b, r, nullptr); };
  auto prandom = [&](const T* a, const T* b, T* r) { add_prandom(a, b, r, nullptr); };
  char name[100];

  // reproducibility: same seed, saved and restored state, other thread seed
  const T a = 1, tiny = T(dbl ? 0x1p-60 : 0x1p-30);
  std::vector<T> s1, s2, s3, s4;
  verrou_set_seed(7);
  sequence<T, N>(random, a, tiny, 500, s1);
  verrou_set_seed(7);
  sequence<T, N>(random, a, tiny, 500, s2);
  snprintf(name, sizeof name, "%s x%d: same seed, same draws", type, N);
  checkTrue(s1 == s2, name);
  std::vector<uint8_t> st = state();
  s1.clear(); s2.clear();
  sequence<T, N>(random, a, tiny, 500, s1);
  verrou_rand_state_restore(st.data());
  sequence<T, N>(random, a, tiny, 500, s2);
  snprintf(name, sizeof name, "%s x%d: state saved and restored", type, N);
  checkTrue(s1 == s2, name);
  verrou_set_thread_seed(1);
  sequence<T, N>(random, a, tiny, 500, s3);
  verrou_set_thread_seed(2);
  sequence<T, N>(random, a, tiny, 500, s4);
  snprintf(name, sizeof name, "%s x%d: other thread seed, other draws", type, N);
  checkTrue(s3 != s4, name);

  // statistics: 1 + quarter of ulp (nearness: 1/4), 1 - quarter of the ulp below 1
  const T up = std::nextafter(T(1), T(2)) - T(1), down = T(1) - std::nextafter(T(1), T(0));
  snprintf(name, sizeof name, "random %s x%d", type, N);
  statistics<T, N>(name, random, T(1), up / 4, T(1), 0.5);
  snprintf(name, sizeof name, "nearness %s x%d positive error", type, N);
  statistics<T, N>(name, nearness, T(1), up / 4, T(1), 0.25);
  snprintf(name, sizeof name, "nearness %s x%d negative error", type, N);
  statistics<T, N>(name, nearness, T(1), -down / 4, T(1), 0.25);
  verrou_updatep_prandom_double(0.3);
  snprintf(name, sizeof name, "prandom %s x%d positive error", type, N);
  statistics<T, N>(name, prandom, T(1), up / 4, T(1), 0.7);
  snprintf(name, sizeof name, "prandom %s x%d negative error", type, N);
  statistics<T, N>(name, prandom, T(1), -down / 4, T(1), 0.3);
}

/* All the operators with the vector generator: each lane is the nearest
   result, the one rounded downward or the one rounded upward (bits), and
   random (prandom) moves an inexact lane with the probability 1/2 (1-p
   for a positive error, p for a negative one). Lanes of every kind. */
struct Bracket {
  long inexact = 0, moved = 0;        // random
  long inexactPos = 0, movedPos = 0;  // prandom, positive error
  long inexactNeg = 0, movedNeg = 0;  // prandom, negative error
};

template<class T, int N, class VEC, class NEAREST, class UPWARD, class DOWNWARD>
static void bracket (const char* name, int mode, VEC vec, NEAREST nearest, UPWARD upward, DOWNWARD downward, Bracket& st) {
  T a[N], b[N], r[N];
  for (int it = 0; it < TEST_ITERATIONS; it++) {
    const int choice = int(randU(10));
    for (int i = 0; i < N; i++) {
      lane<T>(choice >= 6 ? int(randU(10)) : 0, a[i], b[i]);
    }
    vec(a, b, r);
    for (int i = 0; i < N; i++) {
      T rn, ru, rd;
      nearest(a[i], b[i], &rn);
      upward(a[i], b[i], &ru);
      downward(a[i], b[i], &rd);
      // Nearest result zero: not checked. These lanes are not regular, they
      // run the scalar operators, which give results out of [downward,
      // upward] (sqrt(0) and x/inf with nearness: -denorm_min ; x/inf and
      // mul rounded to zero in double with random and prandom: NaN without
      // the denormal hack of double).
      if (rn == T(0)) {
        continue;
      }
      nbChecks++;
      const bool zero = r[i] == T(0) && (rn == T(0) || ru == T(0) || rd == T(0)); // -0 or +0
      if (!zero && memcmp(r + i, &rn, sizeof(T)) != 0 && memcmp(r + i, &ru, sizeof(T)) != 0 && memcmp(r + i, &rd, sizeof(T)) != 0) {
        if (++nbFailures <= 20) {
          fprintf(stderr, "FAIL %s lane %d: %a %a -> %a (nearest %a downward %a upward %a)\n", name, i,
                  double(a[i]), double(b[i]), double(r[i]), double(rn), double(rd), double(ru));
        }
      }
      // inexact regular lane: downward and upward are the two neighbours
      if (!std::isfinite(ru) || !std::isfinite(rd) || ru == rd || std::fabs(rn) < std::numeric_limits<T>::min()) {
        continue;
      }
      const bool moved = memcmp(r + i, &rn, sizeof(T)) != 0;
      if (mode == 0) {
        st.inexact++;
        st.moved += moved;
      } else if (mode == 2) {
        if (rn == rd) {  // exact result above the nearest: positive error
          st.inexactPos++;
          st.movedPos += moved;
        } else {
          st.inexactNeg++;
          st.movedNeg += moved;
        }
      }
    }
  }
}

#define BRACKET_BIN(OP, T, N, MODE, IMODE)                                                   \
  bracket<T, N>(#OP "_" #T "_x" #N "_" #MODE, IMODE,                                         \
                [](const T* a, const T* b, T* r) { interflop_verrou_##OP##_##T##_x##N##_##MODE(a, b, r, nullptr); }, \
                [](T a, T b, T* r) { interflop_verrou_##OP##_##T##_NEAREST(a, b, r, nullptr); }, \
                [](T a, T b, T* r) { interflop_verrou_##OP##_##T##_UPWARD(a, b, r, nullptr); }, \
                [](T a, T b, T* r) { interflop_verrou_##OP##_##T##_DOWNWARD(a, b, r, nullptr); }, st)
#define BRACKET_UN(OP, T, N, MODE, IMODE)                                                    \
  bracket<T, N>(#OP "_" #T "_x" #N "_" #MODE, IMODE,                                         \
                [](const T* a, const T* b, T* r) { interflop_verrou_##OP##_##T##_x##N##_##MODE(a, r, nullptr); }, \
                [](T a, T b, T* r) { interflop_verrou_##OP##_##T##_NEAREST(a, r, nullptr); }, \
                [](T a, T b, T* r) { interflop_verrou_##OP##_##T##_UPWARD(a, r, nullptr); }, \
                [](T a, T b, T* r) { interflop_verrou_##OP##_##T##_DOWNWARD(a, r, nullptr); }, st)
#define BRACKET_WIDTHS(M, OP, MODE, IMODE) \
  M(OP, double, 2, MODE, IMODE); M(OP, double, 4, MODE, IMODE); M(OP, float, 4, MODE, IMODE); M(OP, float, 8, MODE, IMODE)
#define BRACKET_OPS(MODE, IMODE)                                                             \
  BRACKET_WIDTHS(BRACKET_BIN, add, MODE, IMODE); BRACKET_WIDTHS(BRACKET_BIN, sub, MODE, IMODE); \
  BRACKET_WIDTHS(BRACKET_BIN, mul, MODE, IMODE); BRACKET_WIDTHS(BRACKET_BIN, div, MODE, IMODE); \
  BRACKET_WIDTHS(BRACKET_UN, sqrt, MODE, IMODE)

static void vectorRngBracket () {
  Bracket st;
  verrou_updatep_prandom_double(0.3);
  BRACKET_OPS(RANDOM, 0);
  BRACKET_OPS(NEARNESS, 1);
  BRACKET_OPS(PRANDOM, 2);
  checkFrequency(st.moved, st.inexact, 0.5, "random: moves of the inexact lanes");
  checkFrequency(st.movedPos, st.inexactPos, 0.7, "prandom: moves of the inexact lanes (positive error)");
  checkFrequency(st.movedNeg, st.inexactNeg, 0.3, "prandom: moves of the inexact lanes (negative error)");
}
#endif

int main () {
  verrou_set_panic_handler(&panic);
  verrou_set_seed(42);
  verrou_updatep_prandom_double(0.3); // probability of prandom
  // SIMD rounding modes
  OPS(UPWARD); OPS(DOWNWARD); OPS(ZERO); OPS(AWAY_ZERO);
  // decision lane by lane ; FARTHEST: loop over the scalar operator
  OPS(RANDOM_DET); OPS(RANDOM_COMDET); OPS(RANDOM_SCOMDET); OPS(PRANDOM_DET); OPS(PRANDOM_COMDET);
  OPS(NEARNESS_DET); OPS(NEARNESS_COMDET); OPS(NEARNESS_SCOMDET); OPS(SR_MONOTONIC); OPS(SR_SMONOTONIC);
#ifndef VERROU_VECTOR_RNG
  OPS(RANDOM); OPS(PRANDOM); OPS(NEARNESS);
#else
  vectorRng<double, 2>("double"); vectorRng<double, 4>("double");
  vectorRng<float, 4>("float"); vectorRng<float, 8>("float");
  vectorRngBracket();
#endif
  OPS(FARTHEST);
  printf("test_vector %s: %d checks, %d failed\n", TEST_CONFIG, nbChecks, nbFailures);
  return nbFailures == 0 ? 0 : 1;
}
