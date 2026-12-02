#pragma once

/* Seed of the random generators of the backends (verrou, mcaquad), by
   process and by thread.

   - Process: vr.firstSeed (--vr-seed, VERROU_SEED, or time and pid), changed
     by the client request VERROU_SET_SEED (vr_seed_set). In the child of a
     fork without exec (--vr-seed-fork=reset, default), the seed becomes a
     mix of the seed of the parent and of the number of the fork in the
     parent (1, 2...): reproducible, and different from the parent.
   - Thread (--vr-seed-thread=per-thread, default): each thread has its own
     generators, seeded by a mix of the seed of the process and of the rank
     of creation of the thread (0 for the main thread: a single-threaded
     program draws the same numbers as with a shared generator). The
     frontend swaps the states when the running thread changes. The
     deterministic modes (hash of the seed of the process and of the
     operation) and the probability of prandom do not depend on the thread.
     With --vr-seed-thread=shared, one generator for all the threads (the
     drawings depend on the scheduling).

   The functions are called by the events of the frontend (vr_events.h) and
   by the client requests. */

#include "vr_sys.h"

// after the configuration of the backends (seed of the process set)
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
