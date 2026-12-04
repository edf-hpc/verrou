
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Coverage of the basic blocks.                                ---*/
/*---                                                vr_traceBB.h  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2021 EDF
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

#ifndef __VR_TRACEBB_H
#define __VR_TRACEBB_H

#include "pub_tool_basics.h"
#include "pub_tool_tooliface.h"

struct traceBB_T {
  UInt index;
  UInt counter;
  Addr addr;
  struct traceBB_T*  next;
};

typedef struct traceBB_T traceBB_t;

// Files trace_bb_info.log-%p and trace_bb_cov.log-%p in the directory path
void vr_traceBB_initialize(char* path);
void vr_traceBB_finalize(void);

// Instrumentation of a block: new trace, and its counter incremented at
// each execution
traceBB_t* getNewTraceBB(Addr addr);
void vr_traceIRSB (IRSB* out, UInt  index, UInt* counterPtr);
void vr_traceBB_trace_imark(traceBB_t* tr, const HChar* fnname, const HChar* filename, UInt lineNum,
                            Bool doLineContainFloat, Bool doLineContainFloatCmp);

// Dump of the coverage (blocks or backtraces), returns its number
UInt vr_dumpCov(void);
// Child of a fork: counters of the coverage and numbers of the dumps from 0
void vr_cover_reset_after_fork(void);

#endif /* __VR_TRACEBB_H */
