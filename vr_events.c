
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Events of the application (see vr_events.h).                 ---*/
/*---                                                 vr_events.c  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2026 EDF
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
#include "vr_events.h"
#include "vr_seed.h"

// Automatic exclusions (--libm=auto_exclude, ...)
void vr_on_module_load (const HChar* path) {
   if (vr.excludeDetect) {
      vr_addObjectIfMatchPattern(&vr.exclude, path);
   }
}

// IOMatch on a file (--IOMatch-file-pattern): the first opened file whose
// name matches is the matched output, until it is closed
void vr_on_open (Int fd, const HChar* path) {
   if (!vr.useIOMatchCLR || vr.outputIOMatchFilePattern == NULL)
      return;
   if (!VR_(string_match)(vr.outputIOMatchFilePattern, path))
      return;
   if (vr.IOMatchFileDescriptor != -1) {
      VR_(user_error)("--IOmatch-file-pattern=%s matches several opened files: %s\n",
                      vr.outputIOMatchFilePattern, path);
   }
   vr.IOMatchFileDescriptor = fd;
   HChar openMsg[512];
   UInt size = VR_(snprintf)(openMsg, 512, "IOMatch open filename: %s\n", path);
   vr_IOmatch_clr_checkmatch(openMsg, size);
}

void vr_on_write (Int fd, const HChar* buf, SizeT size) {
   if (!vr.useIOMatchCLR || vr.IOMatchFileDescriptor == -1 || fd != vr.IOMatchFileDescriptor)
      return;
   if (size > 0) {
      vr_IOmatch_clr_checkmatch(buf, size);
   }
}

void vr_on_close (Int fd) {
   if (!vr.useIOMatchCLR || vr.outputIOMatchFilePattern == NULL)
      return;
   // -1: no matched output (close(-1) of the application ignored)
   if (vr.IOMatchFileDescriptor != -1 && fd == vr.IOMatchFileDescriptor) {
      vr.IOMatchFileDescriptor = -1;
      HChar closeMsg[] = "IOMatch close\n";
      vr_IOmatch_clr_checkmatch(closeMsg, sizeof(closeMsg) - 1);
   }
}

void vr_on_thread_create (UInt parentTid, UInt childTid) {
   vr_seed_thread_create(parentTid, childTid);
}

void vr_on_thread_run (UInt tid) {
   vr_seed_thread_run(tid);
}

void vr_on_thread_exit (UInt tid) {
   vr_seed_thread_exit(tid);
}

void vr_on_fork_pre (void) {
   vr_output_fork_pre();
   vr_seed_fork_pre();
}

// the output files get the pid of the child (%p) ; the counters (coverage,
// operations, denormals, patterns of IOMatch) restart from 0, so that the
// counts of the parent and of the child add up (the backtraces and the state
// of IOMatch are kept)
Bool vr_on_fork_child (UInt tid) {
   vr_output_fork_child();
   vr_cover_reset_after_fork();
   vr_resetCount();
   if (vr.counterDenorm) {
      checkdenorm_reset_counter();
   }
   if (vr.useIOMatchCLR) {
      vr_IOmatch_clr_reset_after_fork();
   }
   return vr_seed_fork_child(tid);
}
