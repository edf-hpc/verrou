
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- IR of an instrumented floating-point operation.              ---*/
/*---                                          vr_instrument_op.h  ---*/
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

#ifndef __VR_INSTRUMENT_OP_H
#define __VR_INSTRUMENT_OP_H

#include "vr_operators.h"

/* Called by the switch on the Iop (vr_gen_iop_switch.h): replace the
   operation of stmt (expr) by a call to the operator of entry (or count
   it only if countOnly), and count it. They return whether the operation
   is instrumented. The suffix gives the shape of the operation: scalar,
   lowest lane only (LLO), full vector (SSE, AVX), fused multiply-add,
   cast; _unary for the operations with one argument. */
Bool vr_replaceBinFpOpScal (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);
Bool vr_replaceBinFpOpScal_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);
Bool vr_replaceBinFpOpLLO (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);
Bool vr_replaceBinFpOpLLO_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);
Bool vr_replaceBinFullSSE (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);
Bool vr_replaceBinFullSSE_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);
Bool vr_replaceBinFullAVX (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);
Bool vr_replaceBinFullAVX_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);
Bool vr_replaceFMA (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);
Bool vr_replaceCast (IRSB* sb, IRStmt* stmt, IRExpr* expr, const Vr_opEntry* entry, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);

// Rounding to nearest in the IR itself, without a call (--rounding-mode=nearest
// on amd64): whether it is used, and the IR of the operation
Bool vr_nearestInIR (void);
Bool vr_nearestOpIR (IRSB* sb, IRStmt* stmt, IRExpr* expr, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool countOnly);

// Whether the operation is instrumented by the options --vr-instr* (and
// not stopped by a client request)
static inline Bool vr_isInstrumented_hard(Vr_Op op, Vr_Prec prec, Vr_Vec vec) {
  return vr.instr_op[op] && vr.instr_vec[vec]&&vr.instr_prec[prec] && vr.instrument_hard;
}

// Whether expr is an operation with a floating-point argument
Bool operation_with_float_args(IRExpr* expr);

// Floating-point operation of expr, if any
Bool vr_getOp (const IRExpr * expr, /*OUT*/ IROp * op);

#endif /* __VR_INSTRUMENT_OP_H */
