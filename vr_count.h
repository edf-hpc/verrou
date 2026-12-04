
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Counters of the floating-point operations.                   ---*/
/*---                                                  vr_count.h  ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2026 EDF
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

#ifndef __VR_COUNT_H
#define __VR_COUNT_H

// Counters of the floating-point operations (--count-op), by operation,
// precision, vectorization and instrumentation status

// Instrumentation: counts the operation at each execution (no-op if
// --count-op=no)
void vr_countOp (IRSB* sb, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool instr);

// Names of the categories (options --vr-instr..., counters)
const HChar* vr_ppOp (Vr_Op op);
const HChar* vr_ppPrec (Vr_Prec prec);
const HChar* vr_ppVec (Vr_Vec vec);
// "yes" or "no"
const HChar* vr_ppInstrumentedStatus (Bool isInst);

UInt vr_count_fp_instrumented (void);
UInt vr_count_fp_not_instrumented (void);
void vr_ppOpCount (void);
void vr_resetCount(void);

#endif /* __VR_COUNT_H */
