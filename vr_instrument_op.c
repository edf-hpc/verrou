
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- IR of an instrumented floating-point operation.              ---*/
/*---                                          vr_instrument_op.c  ---*/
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

/* Instrumentation (once per translation of a block): the IR which calls
   the operator of vr_operators.c in place of a floating-point operation,
   or the IR of the operation with the rounding to nearest. */

#include "vr_main.h"
#include "vr_operators.h"
#include "vr_instrument_op.h"

#if defined(VG_BIGENDIAN)
# define ENDIANNESS Iend_BE
#elif defined(VG_LITTLEENDIAN)
# define ENDIANNESS Iend_LE
#else
# error "Unknown endianness"
#endif

/* Return the Lowest Lane of a given packed temporary register */

static IRExpr* vr_I32toI64 (IRSB* sb, IRExpr* expr) {
  IRTemp tmp = newIRTemp (sb->tyenv, Ity_I64);
  addStmtToIRSB (sb, IRStmt_WrTmp (tmp, IRExpr_Unop (Iop_32Uto64, expr)));
  return IRExpr_RdTmp (tmp);
}

static IRExpr* vr_I64toI32 (IRSB* sb, IRExpr* expr) {
  IRTemp tmp = newIRTemp (sb->tyenv, Ity_I32);
  addStmtToIRSB (sb, IRStmt_WrTmp (tmp, IRExpr_Unop (Iop_64to32, expr)));
  return IRExpr_RdTmp (tmp);
}

static IRExpr* vr_F64toI64 (IRSB* sb, IRExpr* expr) {
  IRTemp tmp = newIRTemp (sb->tyenv, Ity_I64);
  addStmtToIRSB (sb, IRStmt_WrTmp (tmp, IRExpr_Unop (Iop_ReinterpF64asI64, expr)));
  return IRExpr_RdTmp (tmp);
}

static IRExpr* vr_F32toI64 (IRSB* sb, IRExpr* expr) {
  IRTemp tmp = newIRTemp (sb->tyenv, Ity_I32);
  addStmtToIRSB (sb, IRStmt_WrTmp (tmp, IRExpr_Unop (Iop_ReinterpF32asI32, expr)));
  return vr_I32toI64(sb, IRExpr_RdTmp (tmp));
}


/* Get the operation from an expression
   return False if the expression is not an operation
 */
Bool vr_getOp (const IRExpr * expr, /*OUT*/ IROp * op) {
  switch (expr->tag) {
  case Iex_Unop:
    *op = expr->Iex.Unop.op;
    break;
  case Iex_Binop:
    *op = expr->Iex.Binop.op;
    break;
  case Iex_Triop:
    *op = expr->Iex.Triop.details->op;
    break;
  case Iex_Qop:
    *op = expr->Iex.Qop.details->op;
    break;
  default:
    return False;
  }
  return True;
}



/* Replace a given binary operation by a call to a function
 */
Bool vr_replaceBinFpOpScal (IRSB* sb, IRStmt* stmt, IRExpr* expr,
				   const Vr_opEntry* entry,
				   Vr_Op op,
				   Vr_Prec prec,
				   Vr_Vec vec,
				   Bool countOnly) {

// un-instrumented cases :
  if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
     vr_countOp (sb,  op, prec, vec, False);
     addStmtToIRSB (sb, stmt);
    return False;
  }

  // instrumented case :
  if(vr.verbose){
    IROp irop;
    if (vr_getOp (expr, &irop))
      vr_maybe_record_ErrorOp (VR_ERROR_SCALAR, irop);
  }

  vr_countOp (sb,  op, prec, vec, True);

  //conversion before call
  IRExpr * arg1;
  IRExpr * arg2;

  arg1 = expr->Iex.Triop.details->arg2;
  //shift arg is not a bug :  IRRoundingMode(I32) x F64 x F64 -> F64 */
  arg2 = expr->Iex.Triop.details->arg3;

  IRType ity=Ity_I64; //type of call result
  if (prec==VR_PREC_FLT) {
    arg1=vr_F32toI64(sb,arg1);
    arg2=vr_F32toI64(sb,arg2);
    ity=Ity_I32;
  }
  if (prec==VR_PREC_DBL) {
    arg1=vr_F64toI64(sb,arg1);
    arg2=vr_F64toI64(sb,arg2);
  }

  //call
  IRTemp res= newIRTemp (sb->tyenv, ity);
  addStmtToIRSB (sb,
		 IRStmt_Dirty(unsafeIRDirty_1_N (res, 2,
						 entry->name, VG_(fnptr_to_fnentry)(entry->function),
						 mkIRExprVec_2 (arg1, arg2))));
#if defined(VGA_amd64)
  //conversion after call
  if(prec==VR_PREC_FLT){
      IRExpr* conv=vr_I64toI32(sb, IRExpr_RdTmp(res ));
      addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
				     IRExpr_Unop (Iop_ReinterpI32asF32, conv )));
  }
  if(prec==VR_PREC_DBL){
      addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
				       IRExpr_Unop (Iop_ReinterpI64asF64, IRExpr_RdTmp(res))));
  }
#elif defined(VGA_arm64)
//arm64
  if(prec==VR_PREC_FLT){
     addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
                                      IRExpr_Unop (Iop_ReinterpI32asF32, IRExpr_RdTmp(res ) )));
  }
  if(prec==VR_PREC_DBL){
     addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
                                      IRExpr_Unop (Iop_ReinterpI64asF64, IRExpr_RdTmp(res))));
  }
#else
#error "not yet implemented"
#endif

  return True;
}


Bool vr_replaceBinFpOpScal_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr,
					 const Vr_opEntry* entry,
					 Vr_Op op,
					 Vr_Prec prec,
					 Vr_Vec vec,
					 Bool countOnly) {
   // un-instrumented cases :
  if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
     vr_countOp (sb,  op, prec, vec, False);
     addStmtToIRSB (sb, stmt);
    return False;
  }

  // instrumented case :
  if(vr.verbose){
    IROp irop;
    if (vr_getOp (expr, &irop))
      vr_maybe_record_ErrorOp (VR_ERROR_SCALAR, irop);
  }

  vr_countOp (sb,  op, prec, vec, True);

  //conversion before call
  IRExpr * arg1;

  arg1 = expr->Iex.Binop.arg2;
  //shift arg is not a bug :  IRRoundingMode(I32) x F64  -> F64 */

  IRType ity=Ity_I64; //type of call result
  if (prec==VR_PREC_FLT) {
    arg1=vr_F32toI64(sb,arg1);
    ity=Ity_I32;
  }
  if (prec==VR_PREC_DBL) {
    arg1=vr_F64toI64(sb,arg1);
  }

  //call
  IRTemp res= newIRTemp (sb->tyenv, ity);
  addStmtToIRSB (sb,
		 IRStmt_Dirty(unsafeIRDirty_1_N (res, 1,
						 entry->name, VG_(fnptr_to_fnentry)(entry->function),
						 mkIRExprVec_1 (arg1))));

  //conversion after call
#if defined(VGA_amd64)
  if(prec==VR_PREC_FLT){
      IRExpr* conv=vr_I64toI32(sb, IRExpr_RdTmp(res ));
      addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
				     IRExpr_Unop (Iop_ReinterpI32asF32, conv )));
  }
  if(prec==VR_PREC_DBL){
      addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
				       IRExpr_Unop (Iop_ReinterpI64asF64, IRExpr_RdTmp(res))));
  }
#elif defined(VGA_arm64)
  if(prec==VR_PREC_FLT){
    addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
				     IRExpr_Unop (Iop_ReinterpI32asF32, IRExpr_RdTmp(res ))));
  }
  if(prec==VR_PREC_DBL){
    addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
				     IRExpr_Unop (Iop_ReinterpI64asF64, IRExpr_RdTmp(res))));
  }
#else
#error "not yet implemented"
#endif
  return True;
}



static Bool vr_replaceBinFpOpLLO_slow_safe (IRSB* sb, IRStmt* stmt, IRExpr* expr,
					    const Vr_opEntry* entry,
					    Vr_Op op,
					    Vr_Prec prec,
					    Vr_Vec vec,
					    Bool countOnly){
   //instrumentation to count operation
  if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
    vr_countOp (sb,  op, prec, vec, False);
    addStmtToIRSB (sb, stmt);
    return False;
  }
  vr_countOp (sb,  op, prec, vec, True);

  IRExpr * arg1 = expr->Iex.Binop.arg1;
  IRExpr * arg2 = expr->Iex.Binop.arg2;

  if (prec==VR_PREC_FLT) {
    addStmtToIRSB(sb, IRStmt_Store   ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyFloat), arg1));
    addStmtToIRSB(sb, IRStmt_Store   ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg2CopyFloat), arg2));
  }
  if (prec==VR_PREC_DBL) {
    addStmtToIRSB(sb, IRStmt_Store   ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyDouble), arg1));
    addStmtToIRSB(sb, IRStmt_Store   ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg2CopyDouble), arg2));
  }

  //call
  addStmtToIRSB (sb,
                 IRStmt_Dirty(unsafeIRDirty_0_N( 0,
                                                 entry->name, VG_(fnptr_to_fnentry)(entry->function),
						 mkIRExprVec_0())));
  //update after call
  if (prec==VR_PREC_FLT){
    addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
                                     IRExpr_Load(ENDIANNESS, Ity_V128, mkIRExpr_HWord ((HWord) arg1CopyFloat))));
  }
  if (prec==VR_PREC_DBL){
     addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
                                      IRExpr_Load(ENDIANNESS, Ity_V128, mkIRExpr_HWord ((HWord) arg1CopyDouble))));
  }
  return True;
}



static Bool vr_replaceBinFpOpLLO_unary_slow_safe (IRSB* sb, IRStmt* stmt, IRExpr* expr,
						  const Vr_opEntry* entry,
						  Vr_Op op,
						  Vr_Prec prec,
						  Vr_Vec vec,
						  Bool countOnly){
   //instrumentation to count operation
  if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
    vr_countOp (sb,  op, prec, vec, False);
    addStmtToIRSB (sb, stmt);
    return False;
  }
  vr_countOp (sb,  op, prec, vec, True);

  IRExpr * arg1 = expr->Iex.Binop.arg1;

  if (prec==VR_PREC_FLT) {
    addStmtToIRSB(sb, IRStmt_Store   ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyFloat), arg1));
  }
  if (prec==VR_PREC_DBL) {
    addStmtToIRSB(sb, IRStmt_Store   ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyDouble), arg1));
  }

  //call
  addStmtToIRSB (sb,
                 IRStmt_Dirty(unsafeIRDirty_0_N ( 0,
                                                 entry->name, VG_(fnptr_to_fnentry)(entry->function),
                                                 mkIRExprVec_0 ())));
  //update after call
  if (prec==VR_PREC_FLT){
    addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
                                     IRExpr_Load(ENDIANNESS, Ity_V128, mkIRExpr_HWord ((HWord) arg1CopyFloat))));
  }
  if (prec==VR_PREC_DBL){
     addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
                                      IRExpr_Load(ENDIANNESS, Ity_V128, mkIRExpr_HWord ((HWord) arg1CopyDouble))));
  }
  return True;
}

Bool vr_replaceBinFpOpLLO_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr,
						  const Vr_opEntry* entry,
						  Vr_Op op,
						  Vr_Prec prec,
						  Vr_Vec vec,
						  Bool countOnly){
  return vr_replaceBinFpOpLLO_unary_slow_safe (sb, stmt, expr,
					       entry,
					       op, prec, vec,
					       countOnly);
}

Bool vr_replaceBinFpOpLLO(IRSB* sb, IRStmt* stmt, IRExpr* expr,
				 const Vr_opEntry* entry,
				 Vr_Op op,
				 Vr_Prec prec,
				 Vr_Vec vec,
				 Bool countOnly){
   return vr_replaceBinFpOpLLO_slow_safe(sb,stmt,expr,entry,op,prec,vec,countOnly);
}




Bool vr_replaceBinFullSSE (IRSB* sb, IRStmt* stmt, IRExpr* expr,
				  const Vr_opEntry* entry,
				  Vr_Op op,
				  Vr_Prec prec,
				  Vr_Vec vec,
				  Bool countOnly) {

   if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
    vr_countOp (sb,  op, prec, vec, False);
    addStmtToIRSB (sb, stmt);
    return False;
  }
  vr_countOp (sb,  op, prec, vec, True);

  if(!(
	 (vec==VR_VEC_FULL2 && prec==VR_PREC_DBL)
     ||
         (vec==VR_VEC_FULL4 && prec==VR_PREC_FLT)
       )){
    VG_(tool_panic) ( "vr_replaceBinFullSSE requires SSE instructions...  \n");
  }

  //conversion before call
  IRExpr * arg1 = expr->Iex.Triop.details->arg2;
  IRExpr * arg2 = expr->Iex.Triop.details->arg3;

  IRTemp res= newIRTemp (sb->tyenv, Ity_V128);

  if(prec==VR_PREC_DBL){
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyDouble), arg1));
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg2CopyDouble), arg2));
  }
  if(prec==VR_PREC_FLT){
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyFloat), arg1));
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg2CopyFloat), arg2));
  }
  //call
  addStmtToIRSB (sb,
                 IRStmt_Dirty(unsafeIRDirty_1_N (res, 1,
                                                 entry->name, VG_(fnptr_to_fnentry)(entry->function),
                                                 mkIRExprVec_1 (IRExpr_VECRET()))));
  //conversion after call
  addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp, IRExpr_RdTmp(res)));
  return True;
}

Bool vr_replaceBinFullSSE_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr,
					const Vr_opEntry* entry,
					Vr_Op op,
					Vr_Prec prec,
					Vr_Vec vec,
					Bool countOnly) {
  if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
    vr_countOp (sb,  op, prec, vec, False);
    addStmtToIRSB (sb, stmt);
    return False;
  }
  vr_countOp (sb,  op, prec, vec, True);

  if(!(
	 (vec==VR_VEC_FULL2 && prec==VR_PREC_DBL)
     ||
         (vec==VR_VEC_FULL4 && prec==VR_PREC_FLT)
       )){
    VG_(tool_panic) ( "vr_replaceBinFullSSE requires SSE instructions...  \n");
  }

  //conversion before call
  IRExpr * arg1 = expr->Iex.Binop.arg2;

  IRTemp res= newIRTemp (sb->tyenv, Ity_V128);

  if(prec==VR_PREC_DBL){
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyDouble), arg1));
  }
  if(prec==VR_PREC_FLT){
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyFloat), arg1));
  }

  //call
  addStmtToIRSB (sb,
                 IRStmt_Dirty(unsafeIRDirty_1_N (res, 1,
                                                 entry->name, VG_(fnptr_to_fnentry)(entry->function),
                                                 mkIRExprVec_1 (IRExpr_VECRET()))));
  //conversion after call
  addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp, IRExpr_RdTmp(res)));
  return True;
}



Bool vr_replaceBinFullAVX (IRSB* sb, IRStmt* stmt, IRExpr* expr,
				  const Vr_opEntry* entry,
				  Vr_Op op,
				  Vr_Prec prec,
				  Vr_Vec vec,
				  Bool countOnly) {
  if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
    vr_countOp (sb,  op, prec, vec, False);
    addStmtToIRSB (sb, stmt);
    return False;
  }
  vr_countOp (sb,  op, prec, vec, True);


  if(!(
	 (vec==VR_VEC_FULL4 && prec==VR_PREC_DBL)
     ||
         (vec==VR_VEC_FULL8 && prec==VR_PREC_FLT)
       )){
    VG_(tool_panic) ( "vr_replaceBinFullAVX requires AVX instructions...  \n");
  }

  //conversion before call
  IRExpr * arg1 = expr->Iex.Triop.details->arg2;
  IRExpr * arg2 = expr->Iex.Triop.details->arg3;

  IRTemp res= newIRTemp (sb->tyenv, Ity_V256);
  if( prec==VR_PREC_DBL){
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyDouble), arg1));
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg2CopyDouble), arg2));
  }else if(prec==VR_PREC_FLT){
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyFloat), arg1));
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg2CopyFloat), arg2));
  }
  //call
  addStmtToIRSB (sb,
                 IRStmt_Dirty(unsafeIRDirty_1_N (res, 1,
                                                 entry->name, VG_(fnptr_to_fnentry)(entry->function),
                                                 mkIRExprVec_1 (IRExpr_VECRET()))));
  //conversion after call
  addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp, IRExpr_RdTmp(res)));
  return True;
}


Bool vr_replaceBinFullAVX_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr,
					const Vr_opEntry* entry,
					Vr_Op op,
					Vr_Prec prec,
					Vr_Vec vec,
					Bool countOnly) {
  if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
    vr_countOp (sb,  op, prec, vec, False);
    addStmtToIRSB (sb, stmt);
    return False;
  }
  vr_countOp (sb,  op, prec, vec, True);


  if(!(
	 (vec==VR_VEC_FULL4 && prec==VR_PREC_DBL)
     ||
         (vec==VR_VEC_FULL8 && prec==VR_PREC_FLT)
       )){
    VG_(tool_panic) ( "vr_replaceBinFullAVX_unary requires AVX instructions...  \n");
  }

  //conversion before call
  IRExpr * arg1 = expr->Iex.Binop.arg1;

  IRTemp res= newIRTemp (sb->tyenv, Ity_V256);
  if( prec==VR_PREC_DBL){
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyDouble), arg1));
  }else if(prec==VR_PREC_FLT){
     addStmtToIRSB(sb, IRStmt_Store ( ENDIANNESS, mkIRExpr_HWord ((HWord) arg1CopyFloat), arg1));
  }

  addStmtToIRSB (sb,
		 IRStmt_Dirty(unsafeIRDirty_1_N (res, 1,
						 entry->name, VG_(fnptr_to_fnentry)(entry->function),
						 mkIRExprVec_1 (IRExpr_VECRET()))));

  //conversion after call
  addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp, IRExpr_RdTmp(res)));
  return True;
}



Bool vr_replaceFMA (IRSB* sb, IRStmt* stmt, IRExpr* expr,
			   const Vr_opEntry* entry,
			   Vr_Op   op,
			   Vr_Prec prec,
                           Vr_Vec vec,
			   Bool countOnly) {
  if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
    vr_countOp (sb,  op, prec, vec, False);
    addStmtToIRSB (sb, stmt);
    return False;
  }

  vr_countOp (sb,  op, prec, vec, True);

#ifdef USE_VERROU_FMA
  //  IRExpr * arg1 = expr->Iex.Qop.details->arg1; Rounding mode
  IRExpr * arg2 = expr->Iex.Qop.details->arg2;
  IRExpr * arg3 = expr->Iex.Qop.details->arg3;
  IRExpr * arg4 = expr->Iex.Qop.details->arg4;
  IRTemp res = newIRTemp (sb->tyenv, Ity_I64);
  if(prec== VR_PREC_DBL){
    arg2=vr_F64toI64(sb,arg2);
    arg3=vr_F64toI64(sb,arg3);
    arg4=vr_F64toI64(sb,arg4);

  }
  if(prec==VR_PREC_FLT){
    arg2=vr_F32toI64(sb,arg2);
    arg3=vr_F32toI64(sb,arg3);
    arg4=vr_F32toI64(sb,arg4);
  }

  IRDirty* id= unsafeIRDirty_1_N (res, 3,
				  entry->name, VG_(fnptr_to_fnentry)(entry->function),
				  mkIRExprVec_3 (arg2, arg3,arg4));

  addStmtToIRSB (sb,IRStmt_Dirty(id));



  if(prec==VR_PREC_FLT){
    IRExpr* conv=vr_I64toI32(sb, IRExpr_RdTmp(res ));
    addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
				     IRExpr_Unop (Iop_ReinterpI32asF32, conv )));
  }
  if(prec==VR_PREC_DBL){
    addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
				     IRExpr_Unop (Iop_ReinterpI64asF64, IRExpr_RdTmp(res))));
  }
  return True;
#else //USE_VERROU_FMA
  //should not happed
  VG_(tool_panic) ( "Verrou needs to be compiled with FMA support \n");
#endif //USE_VERROU_FMA
}




Bool vr_replaceCast (IRSB* sb, IRStmt* stmt, IRExpr* expr,
			    const Vr_opEntry* entry,
			    Vr_Op   op,
			    Vr_Prec prec,
                            Vr_Vec vec,
			    Bool countOnly) {
  if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
    vr_countOp (sb, op, prec, vec, False);
    addStmtToIRSB (sb, stmt);
    return False;
  }
  vr_countOp (sb, op, prec, vec, True);

  IRExpr * arg2 = expr->Iex.Binop.arg2;

  IRTemp res = newIRTemp (sb->tyenv, Ity_I64);

  arg2=vr_F64toI64(sb,arg2);

  IRDirty* id= unsafeIRDirty_1_N (res, 1,
				  entry->name, VG_(fnptr_to_fnentry)(entry->function),
				  mkIRExprVec_1 (arg2));

  addStmtToIRSB (sb,IRStmt_Dirty(id));


  IRExpr* conv=vr_I64toI32(sb, IRExpr_RdTmp(res ));
  addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp,
				   IRExpr_Unop (Iop_ReinterpI32asF32, conv )));
  return True;
}


//The two next functions come from derivgrind : https://github.com/SciCompKL/derivgrind/blob/derivgrind/derivgrind/dg_expressionhandling.c

// Used to check if a VEX operation has floating-point args and return type,
// to warn about unwrapped expressions.
// We're not checking for SIMD types here, as this is only a heuristic and we
// try to minimize false positives.
static Bool isFloatingPoint(IRType type);

static Bool isFloatingPoint(IRType type){
  return type==Ity_F16 || type==Ity_F32 || type==Ity_F64 || type==Ity_F128 || type==Ity_D32 || type==Ity_D64 || type==Ity_D128;
}

// Return true if the "signature" of the VEX operations suggests that it might
// handle floating-point data.
Bool operation_with_float_args(IRExpr* expr){
  IRType t_dst=Ity_INVALID, t_arg1=Ity_INVALID, t_arg2=Ity_INVALID, t_arg3=Ity_INVALID, t_arg4=Ity_INVALID;
  if(expr->tag==Iex_Unop){
    typeOfPrimop(expr->Iex.Unop.op, &t_dst, &t_arg1, &t_arg2, &t_arg3, &t_arg4);
    if(isFloatingPoint(t_dst) && isFloatingPoint(t_arg1)){
      return True;
    }
  } else if(expr->tag==Iex_Binop){
    typeOfPrimop(expr->Iex.Binop.op, &t_dst, &t_arg1, &t_arg2, &t_arg3, &t_arg4);
    if(isFloatingPoint(t_dst) && (isFloatingPoint(t_arg1)||isFloatingPoint(t_arg2))){
      return True;
    }
  } else if(expr->tag==Iex_Triop){
    typeOfPrimop(expr->Iex.Triop.details->op, &t_dst, &t_arg1, &t_arg2, &t_arg3, &t_arg4);
    if(isFloatingPoint(t_dst) && (isFloatingPoint(t_arg1)||isFloatingPoint(t_arg2)||isFloatingPoint(t_arg3))){
      return True;
    }
  } else if(expr->tag==Iex_Qop){
    typeOfPrimop(expr->Iex.Qop.details->op, &t_dst, &t_arg1, &t_arg2, &t_arg3, &t_arg4);
    if(isFloatingPoint(t_dst) && (isFloatingPoint(t_arg1)||isFloatingPoint(t_arg2)||isFloatingPoint(t_arg3)||isFloatingPoint(t_arg4))){
      return True;
    }
  }
  return False;
}



// The nearest and native rounding modes of the verrou backend keep the operation in the IR, without
// any call to a wrapper. The NaN/Inf detection is also done in the IR.
Bool vr_nearestInIR (void) {
#if defined(VGA_amd64) && !defined(DEBUG_PRINT_OP)
   return vr.backend==vr_verrou && (vr.roundingMode==VR_NEAREST || vr.roundingMode==VR_NATIVE)
      && !vr.float_conv && !vr.checkCancellation && !vr.dumpCancellation && !vr.checkFloatMax;
#else
   return False;
#endif
}

#ifndef VERROU_IGNORE_NANINF_CHECK
static IRExpr* vr_assignIR (IRSB* sb, IRType ty, IRExpr* expr) {
   IRTemp tmp= newIRTemp (sb->tyenv, ty);
   addStmtToIRSB (sb, IRStmt_WrTmp (tmp, expr));
   return IRExpr_RdTmp (tmp);
}

static VG_REGPARM(1) void vr_nanInfHit_double (ULong bits) {
   vr_handle_NaNInf_F64 (bits);
}

static VG_REGPARM(1) void vr_nanInfHit_float (ULong bits) {
   vr_handle_NaNInf_F32 ((UInt)bits);
}

static void vr_nanInfCheckIR_double (IRSB* sb, IRExpr* bits) {
   IRExpr* mask= IRExpr_Const (IRConst_U64 (0x7ff0000000000000ULL));
   IRExpr* exponent= vr_assignIR (sb, Ity_I64, IRExpr_Binop (Iop_And64, bits, mask));
   IRDirty* di= unsafeIRDirty_0_N (1, "vr_nanInfHit_double", VG_(fnptr_to_fnentry)(&vr_nanInfHit_double),
                                   mkIRExprVec_1 (bits));
   di->guard= vr_assignIR (sb, Ity_I1, IRExpr_Binop (Iop_CmpEQ64, exponent, mask));
   addStmtToIRSB (sb, IRStmt_Dirty (di));
}

static void vr_nanInfCheckIR_float (IRSB* sb, IRExpr* bits) {
   IRExpr* mask= IRExpr_Const (IRConst_U32 (0x7f800000));
   IRExpr* exponent= vr_assignIR (sb, Ity_I32, IRExpr_Binop (Iop_And32, bits, mask));
   IRDirty* di= unsafeIRDirty_0_N (1, "vr_nanInfHit_float", VG_(fnptr_to_fnentry)(&vr_nanInfHit_float),
                                   mkIRExprVec_1 (vr_assignIR (sb, Ity_I64, IRExpr_Unop (Iop_32Uto64, bits))));
   di->guard= vr_assignIR (sb, Ity_I1, IRExpr_Binop (Iop_CmpEQ32, exponent, mask));
   addStmtToIRSB (sb, IRStmt_Dirty (di));
}

// Check the nbLanes lowest lanes contained in a 64 bits word
static void vr_nanInfCheckIR_word (IRSB* sb, IRExpr* word, Vr_Prec prec, Int nbLanes) {
   if (prec==VR_PREC_DBL) {
      vr_nanInfCheckIR_double (sb, word);
   } else {
      vr_nanInfCheckIR_float (sb, vr_assignIR (sb, Ity_I32, IRExpr_Unop (Iop_64to32, word)));
      if (nbLanes==2) {
         vr_nanInfCheckIR_float (sb, vr_assignIR (sb, Ity_I32, IRExpr_Unop (Iop_64HIto32, word)));
      }
   }
}

static void vr_nanInfCheckIR (IRSB* sb, IRTemp tmp, Vr_Prec prec, Vr_Vec vec) {
   static const IROp v256Words[4]= {Iop_V256to64_0, Iop_V256to64_1, Iop_V256to64_2, Iop_V256to64_3};
   IRExpr* res= IRExpr_RdTmp (tmp);
   Int i;
   switch (typeOfIRTemp (sb->tyenv, tmp)) {
   case Ity_F64:
      vr_nanInfCheckIR_double (sb, vr_assignIR (sb, Ity_I64, IRExpr_Unop (Iop_ReinterpF64asI64, res)));
      break;
   case Ity_F32:
      vr_nanInfCheckIR_float (sb, vr_assignIR (sb, Ity_I32, IRExpr_Unop (Iop_ReinterpF32asI32, res)));
      break;
   case Ity_V128:
      vr_nanInfCheckIR_word (sb, vr_assignIR (sb, Ity_I64, IRExpr_Unop (Iop_V128to64, res)),
                             prec, vec==VR_VEC_LLO ? 1 : 2);
      if (vec!=VR_VEC_LLO) {
         vr_nanInfCheckIR_word (sb, vr_assignIR (sb, Ity_I64, IRExpr_Unop (Iop_V128HIto64, res)), prec, 2);
      }
      break;
   case Ity_V256:
      for (i=0; i<4; i++) {
         vr_nanInfCheckIR_word (sb, vr_assignIR (sb, Ity_I64, IRExpr_Unop (v256Words[i], res)), prec, 2);
      }
      break;
   default:
      VG_(tool_panic) ("vr_nanInfCheckIR: unexpected type");
   }
}
#endif

// The wrappers compute in nearest whatever the rounding mode of the client
static IRExpr* vr_exprWithNearestRounding (IRSB* sb, IRExpr* expr) {
   IRExpr* nearest= IRExpr_Const (IRConst_U32 (Irrm_NEAREST));
   switch (expr->tag) {
   case Iex_Qop:
      return IRExpr_Qop (expr->Iex.Qop.details->op, nearest, expr->Iex.Qop.details->arg2,
                         expr->Iex.Qop.details->arg3, expr->Iex.Qop.details->arg4);
   case Iex_Triop:
      return IRExpr_Triop (expr->Iex.Triop.details->op, nearest, expr->Iex.Triop.details->arg2,
                           expr->Iex.Triop.details->arg3);
   case Iex_Binop:
      if (typeOfIRExpr (sb->tyenv, expr->Iex.Binop.arg1)==Ity_I32) {
         return IRExpr_Binop (expr->Iex.Binop.op, nearest, expr->Iex.Binop.arg2);
      }
      return expr;
   default:
      return expr;
   }
}

Bool vr_nearestOpIR (IRSB* sb, IRStmt* stmt, IRExpr* expr,
                            Vr_Op op,
                            Vr_Prec prec,
                            Vr_Vec vec,
                            Bool countOnly) {
   if(!(vr_isInstrumented_hard(op,prec,vec))||countOnly) {
      vr_countOp (sb, op, prec, vec, False);
      addStmtToIRSB (sb, stmt);
      return False;
   }
   if(vr.verbose && vec==VR_VEC_SCAL){
      IROp irop;
      if (vr_getOp (expr, &irop))
         vr_maybe_record_ErrorOp (VR_ERROR_SCALAR, irop);
   }
   vr_countOp (sb, op, prec, vec, True);

   addStmtToIRSB (sb, IRStmt_WrTmp (stmt->Ist.WrTmp.tmp, vr_exprWithNearestRounding (sb, expr)));
#ifndef VERROU_IGNORE_NANINF_CHECK
   if (VR_NANINF_SELECTED) {
      vr_nanInfCheckIR (sb, stmt->Ist.WrTmp.tmp, prec==VR_PREC_DBL_TO_FLT ? VR_PREC_FLT : prec, vec);
   }
#endif
   return True;
}
