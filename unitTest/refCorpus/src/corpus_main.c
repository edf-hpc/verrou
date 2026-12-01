/* Reference corpus: entry point of the multi-call binary (bin/<arch>/corpus).
 *   corpus PROGRAM [ARGS...]
 * runs the program PROGRAM (ops, algos, clreq, naninf, denorm) with ARGS.
 * Each program is compiled with its own options and main renamed main_PROGRAM
 * (see the Makefile): a single statically linked binary keeps the libc once. */
#include <stdio.h>
#include <string.h>

int main_ops(int argc, char **argv);
int main_algos(int argc, char **argv);
int main_clreq(int argc, char **argv);
int main_naninf(int argc, char **argv);
int main_denorm(int argc, char **argv);

static const struct {
    const char *name;
    int (*main)(int, char **);
} programs[] = {
    {"ops", main_ops}, {"algos", main_algos}, {"clreq", main_clreq},
    {"naninf", main_naninf}, {"denorm", main_denorm},
};

int main(int argc, char **argv)
{
    if (argc > 1)
        for (unsigned i = 0; i < sizeof programs / sizeof programs[0]; i++)
            if (strcmp(argv[1], programs[i].name) == 0)
                return programs[i].main(argc - 1, argv + 1);
    fprintf(stderr, "usage: corpus ops|algos|clreq|naninf|denorm [ARGS...]\n");
    return 2;
}
