/* Seed of the random generators after a fork and in threads.
     seed fork     : sum computed in the parent and in the child of a fork
     seed threads  : sum computed by the main thread, then by 4 threads (same
                     work, scheduling changed at random by sched_yield) */
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define NB_THREADS 4

static double compute (unsigned int yieldSeed) {
  double s = 0., x = 0.1;
  for (int i = 0; i < 200000; i++) {
    s += x * 1.0000001;
    x = x / 1.0000003 + 1e-9;
    if (yieldSeed != 0 && (i % 1000) == 0 && (rand_r(&yieldSeed) % 3) == 0)
      sched_yield();
  }
  return s;
}

static double results[NB_THREADS];

static void* thread_main (void* arg) {
  long k = (long)arg;
  unsigned int yieldSeed = (unsigned int)(getpid() ^ (k * 7919) ^ (unsigned int)(size_t)&k);
  results[k] = compute(yieldSeed | 1);
  return NULL;
}

int main (int argc, char** argv) {
  if (argc > 1 && strcmp(argv[1], "fork") == 0) {
    fflush(stdout);
    pid_t pid = fork();
    double s = compute(0);
    if (pid == 0) {
      printf("child %.17g\n", s);
      return 0;
    }
    waitpid(pid, NULL, 0);
    printf("parent %.17g\n", s);
    return 0;
  }
  printf("main %.17g\n", compute(0));
  pthread_t t[NB_THREADS];
  for (long k = 0; k < NB_THREADS; k++)
    pthread_create(&t[k], NULL, thread_main, (void*)k);
  for (long k = 0; k < NB_THREADS; k++)
    pthread_join(t[k], NULL);
  for (int k = 0; k < NB_THREADS; k++)
    printf("thread%d %.17g\n", k, results[k]);
  return 0;
}
