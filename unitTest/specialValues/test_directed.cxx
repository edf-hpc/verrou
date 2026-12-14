/* Directed rounding (upward, downward) of the float mul, div and sqrt, of
   the cast of double to float and of the float and double FMA of the
   verrou backend near the underflow, compared to the exact rounding: the
   error of a float operation is exact in double (products of two floats),
   the one of the double FMA in binary128 (ranges chosen for it).

   Below the underflow, the error computed in float rounds to zero or
   changes sign, and the operation is not perturbed: the backend computes
   it in double (with the error in float: 43% of mul, 5% of div, 16% of
   sqrt wrong in these ranges). The results cover both sides of
   floatExactRemainderLimit (2^-100: error in float above, in double below).

   The cast and the FMA rounded to zero or to a denormal kept the nearest
   result when the error underflowed in the output type.

   test_special.cxx accepts any of the three results (nearest, downward,
   upward): it does not detect an operation which is not perturbed. */

#include "interflop_verrou.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>

#ifdef USE_VERROU_FMA
#define FMA_LABEL ""
#else
#define FMA_LABEL " (no fma)"
#endif

static std::mt19937_64 gen(2026);

static void panic (const char* msg) {
  fprintf(stderr, "panic: %s\n", msg);
  abort();
}

// normal float of exponent e (sign random), or denormal for e < -126
static float randomFloat (int e) {
  float v;
  if (e < -126) {
    v = std::ldexp((float)(1 + gen() % (1u << 23)), -149);
  } else {
    std::uniform_real_distribution<float> m(1.f, 2.f);
    v = std::ldexp(m(gen), e);
  }
  return (gen() & 1) ? v : -v;
}

// normal double of exponent e (sign random), or denormal for e < -1022
static double randomDouble (int e) {
  double v;
  if (e < -1022) {
    v = std::ldexp((double)(1 + gen() % (UINT64_C(1) << 52)), -1074);
  } else {
    std::uniform_real_distribution<double> m(1., 2.);
    v = std::ldexp(m(gen), e);
  }
  return (gen() & 1) ? v : -v;
}

// IEEE binary128: __float128 on x86_64, long double on aarch64
#if defined(__aarch64__)
typedef long double binary128;
#else
typedef __float128 binary128;
#endif

// sign of the exact error of the result x of a*b+c, double: the product
// (106 bits) and x-c (below 2^-990, on the grid of the denormals) are exact
// in binary128
[[maybe_unused]] static double errorFma (double a, double b, double c, double x) {
  const binary128 p = (binary128)a * (binary128)b;
  const binary128 r = (binary128)x - (binary128)c;
  return p > r ? 1. : (p < r ? -1. : 0.);
}

// float: a*b exact in double, a*b+c-x exact in binary128 (below 106 bits)
[[maybe_unused]] static double errorFma (float a, float b, float c, float x) {
  const binary128 e = (binary128)((double)a * (double)b) + (binary128)c - (binary128)x;
  return e > 0 ? 1. : (e < 0 ? -1. : 0.);
}

// directed rounding from the nearest result x and the sign of the exact error e
template<class T>
static T directed (T x, double e, bool up) {
  if (e > 0 && up) {
    return std::nextafter(x, INFINITY);
  }
  if (e < 0 && !up) {
    return std::nextafter(x, -INFINITY);
  }
  return x;
}

template<class T>
struct Counter {
  const char* name;
  long checks, failures;
  explicit Counter (const char* n) : name(n), checks(0), failures(0) {}
  void check (T x, double e, T up, T down, double a, double b) {
    checks += 2;
    const T eu = directed(x, e, true), ed = directed(x, e, false);
    if (up != eu || down != ed) {
      if (failures < 5) {
        fprintf(stderr, "%s(%a, %a): nearest %a, upward %a (expected %a), downward %a (expected %a)\n",
                name, a, b, (double)x, (double)up, (double)eu, (double)down, (double)ed);
      }
      failures += (up != eu) + (down != ed);
    }
  }
};

int main () {
  verrou_set_panic_handler(&panic);
  Counter<float> cMul("mul float"), cDiv("div float"), cSqrt("sqrt float"), cCast("cast double to float");
  Counter<float> cFmaF("fma float");
  Counter<double> cFmaD("fma double");
  const int n = 200000;
  for (int k = 0; k < n; k++) {
    float x, u, d;
    // mul: products between 2^-170 and 2^-80
    float a = randomFloat(-40 - int(gen() % 45)), b = randomFloat(-40 - int(gen() % 45));
    interflop_verrou_mul_float_NEAREST(a, b, &x, nullptr);
    interflop_verrou_mul_float_UPWARD(a, b, &u, nullptr);
    interflop_verrou_mul_float_DOWNWARD(a, b, &d, nullptr);
    cMul.check(x, (double)a * (double)b - (double)x, u, d, a, b);

    // div: any dividend and divisor (normal or denormal), non-zero quotient below 2^-90
    do {
      a = randomFloat(-149 + int(gen() % 276));
      b = randomFloat(-149 + int(gen() % 276));
    } while (!(std::fabs(a / b) < 1e-27f) || a / b == 0.f);
    interflop_verrou_div_float_NEAREST(a, b, &x, nullptr);
    interflop_verrou_div_float_UPWARD(a, b, &u, nullptr);
    interflop_verrou_div_float_DOWNWARD(a, b, &d, nullptr);
    cDiv.check(x, ((double)a - (double)x * (double)b) * (b > 0 ? 1. : -1.), u, d, a, b);

    // sqrt: arguments between 2^-149 and 2^-80
    a = std::fabs(randomFloat(-80 - int(gen() % 70)));
    interflop_verrou_sqrt_float_NEAREST(a, &x, nullptr);
    interflop_verrou_sqrt_float_UPWARD(a, &u, nullptr);
    interflop_verrou_sqrt_float_DOWNWARD(a, &d, nullptr);
    cSqrt.check(x, (double)a - (double)x * (double)x, u, d, a, 0.f);

    // cast: doubles between 2^-170 and 2^-120 (float denormals and below)
    const double ad = randomDouble(-120 - int(gen() % 51));
    interflop_verrou_cast_double_to_float_NEAREST(ad, &x, nullptr);
    interflop_verrou_cast_double_to_float_UPWARD(ad, &u, nullptr);
    interflop_verrou_cast_double_to_float_DOWNWARD(ad, &d, nullptr);
    cCast.check(x, ad - (double)x, u, d, ad, 0.);

#ifdef USE_VERROU_FMA
    // fma float: products between 2^-200 and 2^-110, c zero, of the same
    // magnitude, or the opposite of the rounded product (cancellation)
    a = randomFloat(-55 - int(gen() % 46));
    b = randomFloat(-55 - int(gen() % 46));
    float c = (gen() % 3 == 0) ? 0.f : (gen() % 2 ? randomFloat(-110 - int(gen() % 40)) : -(a * b));
    interflop_verrou_madd_float_NEAREST(a, b, c, &x, nullptr);
    interflop_verrou_madd_float_UPWARD(a, b, c, &u, nullptr);
    interflop_verrou_madd_float_DOWNWARD(a, b, c, &d, nullptr);
    cFmaF.check(x, errorFma(a, b, c, x), u, d, a, b);

    // fma double: products between 2^-1130 and 2^-990, c zero, below 2^-1000
    // or the opposite of the rounded product
    {
      const double a2 = randomDouble(-495 - int(gen() % 70)), b2 = randomDouble(-495 - int(gen() % 70));
      const double c2 = (gen() % 3 == 0) ? 0. : (gen() % 2 ? randomDouble(-1000 - int(gen() % 74)) : -(a2 * b2));
      double x2, u2, d2;
      interflop_verrou_madd_double_NEAREST(a2, b2, c2, &x2, nullptr);
      interflop_verrou_madd_double_UPWARD(a2, b2, c2, &u2, nullptr);
      interflop_verrou_madd_double_DOWNWARD(a2, b2, c2, &d2, nullptr);
      cFmaD.check(x2, errorFma(a2, b2, c2, x2), u2, d2, a2, b2);
    }
#endif
  }
  long failures = 0;
  auto print = [&failures] (const auto& c) {
    printf("test_directed%s %s: %ld checks, %ld failed\n", FMA_LABEL, c.name, c.checks, c.failures);
    failures += c.failures;
  };
  print(cMul); print(cDiv); print(cSqrt); print(cCast);
#ifdef USE_VERROU_FMA
  print(cFmaF); print(cFmaD);
#endif
  return failures == 0 ? 0 : 1;
}
