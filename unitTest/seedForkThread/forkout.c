/* Output files of verrou with fork (traces, backtraces, IOMatch).
     forkout      : before_fork, fork, then child_only in the child and
                    parent_only in the parent (after the end of the child)
     forkout exec : before_fork, fork, exec of /bin/true in the child */
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static double __attribute__((noinline)) loop (double x, int n, double f) {
  double s = 0.;
  for (int i = 0; i < n; i++) {
    s += x * f;
    x = x / f + 1e-9;
  }
  return s;
}

static double __attribute__((noinline)) before_fork (void) { return loop(0.1, 1000, 1.0000001); }
static double __attribute__((noinline)) child_only (void)  { return loop(0.2, 2000, 1.0000002); }
static double __attribute__((noinline)) parent_only (void) { return loop(0.3, 3000, 1.0000003); }

int main (int argc, char** argv) {
  printf("before %.3f\n", before_fork());
  fflush(stdout);
  pid_t pid = fork();
  if (pid == 0) {
    if (argc > 1 && strcmp(argv[1], "exec") == 0) {
      execl("/bin/true", "true", (char*)NULL);
      return 1;
    }
    printf("child %.3f\n", child_only());
    return 0;
  }
  waitpid(pid, NULL, 0);
  printf("parent %.3f\n", parent_only());
  return 0;
}
