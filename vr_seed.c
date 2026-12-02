
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Seed by process and by thread (see vr_seed.h).               ---*/
/*---                                                   vr_seed.c  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2026 EDF
     F. Févotte     <francois.fevotte@edf.fr>
     B. Lathuilière <bruno.lathuiliere@edf.fr>

   This program is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation; either version 3 of the
   License, or (at your option) any later version.

   This program is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA
   02111-1307, USA.

   The GNU General Public License is contained in the file COPYING.
*/

#include "vr_main.h"
#include "vr_seed.h"

/*--- Mix of seeds (splitmix64) ----------------------------------------*/

static ULong vr_splitmix64 (ULong x) {
   x += 0x9e3779b97f4a7c15ULL;
   x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
   x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
   return x ^ (x >> 31);
}

#define VR_SEED_KIND_THREAD 1
#define VR_SEED_KIND_FORK   2

static ULong vr_seed_mix (ULong seed, ULong kind, ULong n) {
   return vr_splitmix64(seed ^ vr_splitmix64((kind << 56) ^ n));
}

/*--- States of the generators of the threads --------------------------*/

typedef struct {
   Bool  used;
   UInt  rank;      // rank of creation (0: main thread of the process)
   void* verrou;    // state of the verrou backend while the thread does not run
#ifdef USE_VERROU_QUADMATH
   void* mcaquad;
#endif
} Vr_ThreadSeed;

static Vr_ThreadSeed* vr_threads = NULL;
static UInt vr_threadsSize = 0;
static UInt vr_currentTid = 0;     // thread whose state is in the backends
static UInt vr_nextRank = 1;
static ULong vr_forkCount = 0;     // forks done by this process
static void* vr_tmpVerrou = NULL;  // state of the running thread, saved
#ifdef USE_VERROU_QUADMATH
static void* vr_tmpMcaquad = NULL;
#endif

static Vr_ThreadSeed* vr_seed_slot (UInt tid) {
   if (tid >= vr_threadsSize) {
      UInt newSize = vr_threadsSize == 0 ? 16 : 2 * vr_threadsSize;
      while (newSize <= tid)
         newSize *= 2;
      Vr_ThreadSeed* t = VR_(malloc)("vr.seed.threads", newSize * sizeof(Vr_ThreadSeed));
      VR_(memset)(t, 0, newSize * sizeof(Vr_ThreadSeed));
      if (vr_threads != NULL) {
         VR_(memcpy)(t, vr_threads, vr_threadsSize * sizeof(Vr_ThreadSeed));
         VR_(free)(vr_threads);
      }
      vr_threads = t;
      vr_threadsSize = newSize;
   }
   Vr_ThreadSeed* s = &vr_threads[tid];
   if (s->verrou == NULL) {
      s->verrou = VR_(malloc)("vr.seed.verrou", verrou_rand_state_size());
#ifdef USE_VERROU_QUADMATH
      s->mcaquad = VR_(malloc)("vr.seed.mcaquad", mcaquad_rand_state_size());
#endif
   }
   return s;
}

// generators of the thread of rank rank, set in the backends
static void vr_seed_set_thread_generators (UInt rank) {
   if (rank == 0)
      return; // those of the seed of the process
   ULong seed = vr_seed_mix(vr.firstSeed, VR_SEED_KIND_THREAD, rank);
   verrou_set_thread_seed(seed);
#ifdef USE_VERROU_QUADMATH
   mcaquad_set_thread_seed(seed);
#endif
}

// state of the thread of slot s (not running), built from the state of the
// backends (rank 0: kept as is, so the backends must have the generators of
// the seed of the process when a rank 0 is built: vr_seed_set)
static void vr_seed_init_thread_state (Vr_ThreadSeed* s) {
   verrou_rand_state_save(vr_tmpVerrou);
#ifdef USE_VERROU_QUADMATH
   mcaquad_rand_state_save(vr_tmpMcaquad);
#endif
   vr_seed_set_thread_generators(s->rank);
   verrou_rand_state_save(s->verrou);
   verrou_rand_state_restore(vr_tmpVerrou);
#ifdef USE_VERROU_QUADMATH
   mcaquad_rand_state_save(s->mcaquad);
   mcaquad_rand_state_restore(vr_tmpMcaquad);
#endif
}

void vr_seed_init (UInt mainTid) {
   vr_tmpVerrou = VR_(malloc)("vr.seed.tmp", verrou_rand_state_size());
#ifdef USE_VERROU_QUADMATH
   vr_tmpMcaquad = VR_(malloc)("vr.seed.tmp", mcaquad_rand_state_size());
#endif
   vr_currentTid = mainTid;
   if (vr.seedPerThread) {
      Vr_ThreadSeed* s = vr_seed_slot(mainTid);
      s->used = True;
      s->rank = 0;
   }
}

Bool vr_seed_set (ULong seed) {
   vr.firstSeed = seed;
   verrou_set_seed(vr.firstSeed);
   vr_clean_cache_seed();
#ifdef USE_VERROU_QUADMATH
   mcaquad_set_seed(vr.firstSeed);
#endif
   if (vr.prandomFixedInitialValue != -1.) {
      verrou_updatep_prandom_double(vr.prandomFixedInitialValue);
   }
   if (vr.seedPerThread) {
      // the backends have the generators of the seed of the process: those
      // of the running thread, then the ones of the other threads
      UInt currentRank = 0;
      if (vr_currentTid < vr_threadsSize && vr_threads[vr_currentTid].used)
         currentRank = vr_threads[vr_currentTid].rank;
      for (UInt tid = 0; tid < vr_threadsSize; tid++) {
         if (vr_threads[tid].used && tid != vr_currentTid)
            vr_seed_init_thread_state(&vr_threads[tid]);
      }
      vr_seed_set_thread_generators(currentRank);
   }
   return vr.roundingMode == VR_RANDOM_INSTR;
}

void vr_seed_thread_create (UInt parentTid, UInt childTid) {
   (void)parentTid;
   if (!vr.seedPerThread)
      return;
   Vr_ThreadSeed* s = vr_seed_slot(childTid);
   s->used = True;
   s->rank = vr_nextRank++;
   vr_seed_init_thread_state(s);
   if (vr.verbose) {
      VR_(umsg)("Thread %u: rank %u, seed of its generators %llu\n", childTid, s->rank,
                vr_seed_mix(vr.firstSeed, VR_SEED_KIND_THREAD, s->rank));
   }
}

void vr_seed_thread_run (UInt tid) {
   if (!vr.seedPerThread || tid == vr_currentTid)
      return;
   if (vr_currentTid < vr_threadsSize && vr_threads[vr_currentTid].used) {
      Vr_ThreadSeed* cur = &vr_threads[vr_currentTid];
      verrou_rand_state_save(cur->verrou);
#ifdef USE_VERROU_QUADMATH
      mcaquad_rand_state_save(cur->mcaquad);
#endif
   }
   Vr_ThreadSeed* s = vr_seed_slot(tid);
   if (!s->used) {
      // thread not seen at its creation: next rank
      s->used = True;
      s->rank = vr_nextRank++;
      vr_seed_init_thread_state(s);
   }
   verrou_rand_state_restore(s->verrou);
#ifdef USE_VERROU_QUADMATH
   mcaquad_rand_state_restore(s->mcaquad);
#endif
   vr_currentTid = tid;
}

void vr_seed_thread_exit (UInt tid) {
   if (tid < vr_threadsSize)
      vr_threads[tid].used = False; // states kept for a next thread
}

void vr_seed_fork_pre (void) {
   vr_forkCount++;
}

Bool vr_seed_fork_child (UInt tid) {
   // the child has only the thread which called fork: rank 0 of the child
   for (UInt t = 0; t < vr_threadsSize; t++)
      vr_threads[t].used = False;
   vr_nextRank = 1;
   vr_currentTid = tid;
   if (vr.seedPerThread) {
      Vr_ThreadSeed* s = vr_seed_slot(tid);
      s->used = True;
      s->rank = 0;
   }
   ULong forkIndex = vr_forkCount;
   vr_forkCount = 0;
   if (!vr.seedForkReset) {
      return False;
   }
   ULong seed = vr_seed_mix(vr.firstSeed, VR_SEED_KIND_FORK, forkIndex);
   if (VR_(verbosity) > 0) {
      VR_(umsg)("Seed of the child process (fork %llu of the parent): %llu\n", forkIndex, seed);
   }
   return vr_seed_set(seed);
}
