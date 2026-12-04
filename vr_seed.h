#pragma once

/* Seeds of the backends' random generators (verrou, mcaquad), per process
   and per thread.

   - Process: vr.firstSeed (--vr-seed, VERROU_SEED, or time and pid),
     changed by the client request VERROU_SET_SEED (vr_seed_set). In a fork
     child without exec (--vr-seed-fork=reset, default), the seed becomes a
     mix of the parent's seed and of the fork number in the parent (1, 2...):
     reproducible, and different from the parent.
   - Thread (--vr-seed-thread=per-thread, default): each thread has its own
     generators, seeded by a mix of the process seed and of the thread's
     creation rank (0 for the main thread: a single-threaded program draws
     the same numbers as with a shared generator). The frontend swaps the
     states when the running thread changes. The deterministic modes (hash
     of the process seed and of the operation) and the prandom probability
     do not depend on the thread. With --vr-seed-thread=shared, all the
     threads share one generator (the drawings depend on the scheduling).

   The frontend events (vr_events.h) and the client requests call these
   functions. */

#include "vr_sys.h"

// after the backends are configured (process seed set)
void vr_seed_init (UInt mainTid);

// new seed of the process; True if the translations must be discarded
// (--rounding-mode=random_instr draws during the instrumentation)
Bool vr_seed_set (ULong seed);

void vr_seed_thread_create (UInt parentTid, UInt childTid);
void vr_seed_thread_run (UInt tid);
void vr_seed_thread_exit (UInt tid);

void vr_seed_fork_pre (void);
// in the child of a fork, in thread tid ; True if the translations must be
// discarded
Bool vr_seed_fork_child (UInt tid);
