/* Directed rounding (upward, downward) of the float mul, div and sqrt of the
   verrou backend near the underflow, compared to the exact rounding: the
   error of a float operation is exact in double (products of two floats).

   Below the underflow, the error computed in float rounds to zero or
   changes sign, and the operation is not perturbed: the backend computes
   it in double (with the error in float: 43% of mul, 5% of div, 16% of
   sqrt wrong in these ranges). The results cover both sides of
   floatExactRemainderLimit (2^-100: error in float above, in double below).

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

// directed rounding from the nearest result x and the sign of the exact error e
static float directed (float x, double e, bool up) {
  if (e > 0 && up) {
    return std::nextafter(x, INFINITY);
  }
  if (e < 0 && !up) {
    return std::nextafter(x, -INFINITY);
  }
  return x;
}

struct Counter {
  const char* name;
  long checks, failures;
  explicit Counter (const char* n) : name(n), checks(0), failures(0) {}
  void check (float x, double e, float up, float down, float a, float b) {
    checks += 2;
    const float eu = directed(x, e, true), ed = directed(x, e, false);
    if (up != eu || down != ed) {
      if (failures < 5) {
        fprintf(stderr, "%s(%a, %a): nearest %a, upward %a (expected %a), downward %a (expected %a)\n",
                name, a, b, x, up, eu, down, ed);
      }
      failures += (up != eu) + (down != ed);
    }
  }
};

int main () {
  verrou_set_panic_handler(&panic);
  Counter cMul("mul"), cDiv("div"), cSqrt("sqrt");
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
  }
  long failures = 0;
  for (const Counter* c : {&cMul, &cDiv, &cSqrt}) {
    printf("test_directed%s %s float: %ld checks, %ld failed\n", FMA_LABEL, c->name, c->checks, c->failures);
    failures += c->failures;
  }
  return failures == 0 ? 0 : 1;
}
