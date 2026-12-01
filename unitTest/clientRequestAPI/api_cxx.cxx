/* Client request API (verrou.h): the header is used without any definition
 * from the program, and the values returned by the requests are printed.
 * Natively, every request returns its default value (0). */
#include <stdio.h>
#include "verrou.h"

int main(void)
{
    printf("VERROU_API_VERSION %d\n", VERROU_API_VERSION);
    printf("api_version %u\n", VERROU_GET_API_VERSION);
    printf("rounding %d\n", VERROU_GET_ROUNDING);
    printf("is_instrumented_double %d\n", (int)VERROU_IS_INSTRUMENTED_DOUBLE);
    printf("seed %llu\n", (unsigned long long)VERROU_GET_SEED);
    /* request unknown to the running verrou (request of a newer verrou.h):
     * 0 under verrou, the default value (7) natively */
    printf("unknown_request %u\n", (unsigned)VALGRIND_DO_CLIENT_REQUEST_EXPR(7, VG_USERREQ_TOOL_BASE('V', 'R') + 0xfff, 0, 0, 0, 0, 0));
    /* the name of the rounding mode is accepted in lower or upper case, an
     * invalid name keeps the current rounding mode */
    VERROU_SET_ROUNDING_MODE("downward");
    printf("set_lower %d\n", VERROU_GET_ROUNDING);
    VERROU_SET_ROUNDING_MODE("TOWARD_ZERO");
    printf("set_upper %d\n", VERROU_GET_ROUNDING);
    /* dazftz (--rounding-mode= name which differs from the display name) is
     * refused at runtime (checkdenorm backend selected at the start), the
     * deprecated average_det is not a valid name: the mode is kept */
    VERROU_SET_ROUNDING_MODE("dazftz");
    printf("set_dazftz %d\n", VERROU_GET_ROUNDING);
    VERROU_SET_ROUNDING_MODE("average_det");
    printf("set_average_det %d\n", VERROU_GET_ROUNDING);
    VERROU_SET_ROUNDING_MODE("nearness_det");
    printf("set_nearness_det %d\n", VERROU_GET_ROUNDING);
    VERROU_SET_ROUNDING_MODE("invalid_mode");
    printf("set_invalid %d\n", VERROU_GET_ROUNDING);
    return 0;
}
