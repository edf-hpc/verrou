/* Reference corpus: denormal numbers (checkdenorm backend:
 * --check-denorm, --count-denorm, --cdi-gen-file, --cdo-gen-file, and the
 * daz/ftz rounding modes). Operations produce or read denormals, in scalar
 * and packed forms; the denormal counters are printed and reset by client
 * requests between two phases. Results are printed exactly (%a).
 * Build: -O1 -g -ffp-contract=off, with -mavx2 -mfma on x86_64.
 * Packed case: AVX on x86_64, NEON on aarch64. */
#include <float.h>
#if defined(__x86_64__)
#include <immintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#else
#error "unsupported architecture"
#endif
#include <stdio.h>
typedef int vr_RoundingMode;
typedef unsigned char Bool;
#include "verrou.h"

static volatile double dmin = DBL_MIN, three = 3.0, half = 0.5, den = DBL_MIN / 4.0;
static volatile float fmin_ = FLT_MIN;

__attribute__((noinline)) static double out_div(void) { return dmin / three; }
__attribute__((noinline)) static double out_mul(void) { return dmin * half; }
__attribute__((noinline)) static double out_sub(void) { return dmin * 1.5 - dmin; }
__attribute__((noinline)) static double in_add(void) { return den + den; }
__attribute__((noinline)) static double in_mul_normal(void) { return den * 1e300; }
__attribute__((noinline)) static float fout_div(void) { return fmin_ / 3.0f; }
#if defined(__x86_64__)
#define VEC_OUT "avx_out "
__attribute__((noinline)) static double vec_out(void)
{
    double r[4];
    _mm256_storeu_pd(r, _mm256_mul_pd(_mm256_set1_pd(dmin), _mm256_set_pd(0.5, 0.25, 2.0, 0.125)));
    return r[0] + r[1] + r[2] + r[3];
}
#elif defined(__aarch64__)
#define VEC_OUT "neon_out"
__attribute__((noinline)) static double vec_out(void)
{
    static const double f[4] = {0.125, 2.0, 0.25, 0.5};
    float64x2_t d = vdupq_n_f64(dmin);
    float64x2_t lo = vmulq_f64(d, vld1q_f64(f)), hi = vmulq_f64(d, vld1q_f64(f + 2));
    return vgetq_lane_f64(lo, 0) + vgetq_lane_f64(lo, 1) + vgetq_lane_f64(hi, 0) + vgetq_lane_f64(hi, 1);
}
#endif

static double phase(void)
{
    double s = 0;
    for (int k = 0; k < 100; k++)
        s += out_div() + out_mul() + out_sub() + in_add() + in_mul_normal() + fout_div() + vec_out();
    return s;
}

int main(void)
{
    printf("out_div        %a\n", out_div());
    printf("out_mul        %a\n", out_mul());
    printf("out_sub        %a\n", out_sub());
    printf("in_add         %a\n", in_add());
    printf("in_mul_normal  %a\n", in_mul_normal());
    printf("fout_div       %a\n", (double)fout_div());
    printf(VEC_OUT "       %a\n", vec_out());
    fflush(stdout);
    VERROU_PRINT_DENORM_COUNTER;
    VERROU_RESET_DENORM_COUNTER;
    printf("phase          %a\n", phase());
    return 0;
}
