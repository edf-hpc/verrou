/* Exclusion rules (--exclude): three functions with the same computation,
 * excluded or instrumented according to the rules tested by check.sh. */
#include <stdio.h>

static volatile double tenth = 0.1;

#define COMPUTE(name)                       \
    __attribute__((noinline)) double name(void) \
    {                                       \
        double s = 0.;                      \
        for (int i = 0; i < 10; i++)        \
            s += tenth;                     \
        return s;                           \
    }
COMPUTE(compute_a)
COMPUTE(compute_b)
COMPUTE(other_c)

int main(void)
{
    printf("%a %a %a\n", compute_a(), compute_b(), other_c());
    return 0;
}
