
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Operators called by the instrumented code.                   ---*/
/*---                                              vr_operators.h  ---*/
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

#ifndef __VR_OPERATORS_H
#define __VR_OPERATORS_H

/* The operators (vr_gen_wrappers.h, from generateWrappers.py) replace the
   floating-point operations of the client: they are called at each
   execution of an instrumented operation. They are compiled in
   vr_operators.c with everything they inline (backends, nearest, NaN/Inf
   checks): only their address leaves this file, through the tables below,
   to be called by the instrumented code (dirty calls). */

// Backends, and their contexts given to the operators
extern struct interflop_backend_interface_t backend_verrou;
extern void* backend_verrou_context;

extern struct interflop_backend_interface_t backend_verrou_null; // used for soft stop/start
extern void* backend_verrou_null_context;

extern struct interflop_backend_interface_t backend_mcaquad;
extern void* backend_mcaquad_context;

extern struct interflop_backend_interface_t backend_vprec;
extern void* backend_vprec_context;

extern struct interflop_backend_interface_t backend_checkcancellation;
extern void* backend_checkcancellation_context;

extern struct interflop_backend_interface_t backend_checkdenorm;
extern void* backend_checkdenorm_context;

extern struct interflop_backend_interface_t backend_check_float_max;
extern void* backend_check_float_max_context;

// Arguments of the vector operators: written by the instrumented code
// before the call (vr_interp_operator_impl.h)
extern double arg1CopyDouble[4];
extern double arg2CopyDouble[4];
extern float arg1CopyFloat[8];
extern float arg2CopyFloat[8];

typedef struct { const HChar* name; void* function; } Vr_opEntry;

// NaN/Inf detection : the *_naninf variants of the generated operators (selected during the
// instrumentation if --check-nan=yes or --check-inf=yes) check the result.
#ifndef VERROU_IGNORE_NANINF_CHECK
#define VR_NANINF_SELECTED (vr.checknan || vr.checkinf)
#define VR_NANINF_NB 2
#else
#define VR_NANINF_SELECTED False
#define VR_NANINF_NB 1
#endif

// Index of an operator in the tables (VR_OPID_add64F...)
#include "vr_gen_operator_ids.h"

// The tables used by the switch on the Iop : cc for the operators with cancellation check,
// conv for the double operators with --float=yes, Unfused for the FMA with --unfused=yes
typedef struct {
   const Vr_opEntry (*plain)[VR_NANINF_NB];
   const Vr_opEntry (*cc)[VR_NANINF_NB];
   const Vr_opEntry (*ccUnfused)[VR_NANINF_NB];
   const Vr_opEntry (*conv)[VR_NANINF_NB];
   const Vr_opEntry (*convCC)[VR_NANINF_NB];
   const Vr_opEntry (*convCCUnfused)[VR_NANINF_NB];
} Vr_opSelection;

// Tables of the operators for the options and the rounding mode of an
// operation
const Vr_opSelection* vr_selectOperators (enum vr_RoundingMode roundingMode);

#endif /* __VR_OPERATORS_H */
