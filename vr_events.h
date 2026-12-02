#pragma once

/* Events of the application, independent of the instrumentation engine.

   The frontend observes the application (system calls, loaded modules)
   and calls these functions; the core decides what to do with them
   (automatic exclusions, IOMatch). With the Valgrind tool, the events come
   from the system call wrapper (vr_post_syscall in vr_main.c), only for
   successful calls (except close):
   - vr_on_module_load: file opened by open or openat (Valgrind has no
     module event; the patterns of the automatic exclusions only match
     shared objects), with its resolved name when available ;
   - vr_on_open: file opened by open, openat or creat, with the name given
     by the application ;
   - vr_on_write: bytes actually written by write, and by each buffer of
     writev (in order, empty buffers skipped) ;
   - vr_on_close: descriptor closed (even if close fails: Linux releases
     the descriptor anyway).

   The IOMatch events may stop or start the instrumentation: the frontend
   must allow it while they run (Valgrind: discard of translations during
   a system call). */

#include "vr_sys.h"

void vr_on_module_load (const HChar* path);
void vr_on_open (Int fd, const HChar* path);
void vr_on_write (Int fd, const HChar* buf, SizeT size);
void vr_on_close (Int fd);

/* Threads and processes (seed of the random generators, vr_seed.h):
   - vr_on_thread_create: thread childTid created by parentTid (Valgrind:
     before the creation) ;
   - vr_on_thread_run: thread tid runs the code of the application (Valgrind:
     start of each time slice) ;
   - vr_on_thread_exit: thread tid ends ;
   - vr_on_fork_pre: before a fork, in the parent ;
   - vr_on_fork_child: in the child of a fork, in the thread tid which called
     it. Returns True if the frontend must discard its translations (they
     depend on the seed: --rounding-mode=random_instr). */
void vr_on_thread_create (UInt parentTid, UInt childTid);
void vr_on_thread_run (UInt tid);
void vr_on_thread_exit (UInt tid);
void vr_on_fork_pre (void);
Bool vr_on_fork_child (UInt tid);
