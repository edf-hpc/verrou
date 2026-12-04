/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                vr_main.c ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2021 EDF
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
#include "float.h"
#include "pub_tool_seqmatch.h"

#ifdef USE_VERROU_VPREC
#include "interflop_valgrind_stdlib.h"
#endif

//#include "coregrind/pub_core_transtab.h"
#include "pub_tool_transtab.h"
extern Bool  VG_(ok_to_discard_translations);

//#include "coregrind/pub_core_debuginfo.h"
#include "pub_tool_debuginfo.h"
extern Bool VG_(get_fnname_raw) ( DiEpoch ep, Addr a, const HChar** buf );

//#include "coregrind/pub_core_libcfile.h"
#include "pub_tool_libcfile.h"
extern Bool VG_(resolve_filename) ( Int fd, const HChar** buf );

#include "vr_exclude_back.h"
#include "vr_trace_back.h"

Int reduced_nb_below_main(Addr*ips, Int nb);

Vr_State vr;

//
#if defined(VG_BIGENDIAN)
# define ENDIANNESS Iend_BE
#elif defined(VG_LITTLEENDIAN)
# define ENDIANNESS Iend_LE
#else
# error "Unknown endianness"
#endif

typedef struct {
  Bool containFloatOp;
  Bool containFloatModOp;
  Bool containFloatCmp;
} Vr_instr_kind;


struct interflop_backend_interface_t backend_verrou;
void* backend_verrou_context;

struct interflop_backend_interface_t backend_verrou_null;//used for soft stop/start
void* backend_verrou_null_context;

struct interflop_backend_interface_t backend_mcaquad;
void* backend_mcaquad_context;

struct interflop_backend_interface_t backend_vprec;
void* backend_vprec_context;

struct interflop_backend_interface_t backend_checkcancellation;
void* backend_checkcancellation_context;

struct interflop_backend_interface_t backend_checkdenorm;
void* backend_checkdenorm_context;

struct interflop_backend_interface_t backend_check_float_max;
void* backend_check_float_max_context;





VgFile * vr_outCancellationFile;
VgFile * vr_outDenormFile;

// * Floating-point operations counter


// ** Operation categories


// *** Operation type


static const HChar* vr_ppOp (Vr_Op op) {
  switch (op) {
  case VR_OP_ADD:
    return "add";
  case VR_OP_SUB:
    return "sub";
  case VR_OP_MUL:
    return "mul";
  case VR_OP_DIV:
    return "div";
  case VR_OP_MADD:
    return "mAdd";
  case VR_OP_MSUB:
    return "mSub";
  case VR_OP_SQRT:
    return "sqrt";
  case VR_OP_CMP:
    return "cmp";
  case VR_OP_CONV:
    return "conv";
  case VR_OP_MAX:
    return "max";
  case VR_OP_MIN:
    return "min";
  case VR_OP:
    break;
  }
  return "unknown";
}


static const HChar* vr_ppPrec (Vr_Prec prec) {
  switch (prec) {
  case VR_PREC_FLT:
    return "flt";
  case VR_PREC_DBL:
    return "dbl";
  case VR_PREC_LDBL:
    return "ldbl";
  case VR_PREC_DBL_TO_FLT:
    return "dbl=>flt";
  case VR_PREC_FLT_TO_DBL:
    return "flt=>dbl";
  case VR_PREC_DBL_TO_INT:
    return "dbl=>int";
  case VR_PREC_FLT_TO_INT:
    return "flt=>int";
  case VR_PREC_DBL_TO_SHT:
    return "dbl=>sht";
  case VR_PREC_FLT_TO_SHT:
    return "flt=>sht";
  case VR_PREC:
    break;
  }
  return "unknown";
}



static const HChar* vr_ppVec (Vr_Vec vec) {
  switch (vec) {
  case VR_VEC_SCAL:
    return "scal";
  case VR_VEC_LLO:
    return "llo ";
  case VR_VEC_FULL2:
    return "vec2 ";
  case VR_VEC_FULL4:
    return "vec4 ";
  case VR_VEC_FULL8:
    return "vec8 ";
  case VR_VEC_UNK:
    return "unk ";

  default:
    return "unknown";
  }
}

static const HChar* vr_ppInstrumentedStatus (Bool isInst) {
   if(isInst){
      return "yes";
   }else{
      return "no";
   }
}
// ** Counter handling


static ULong vr_opCount[VR_OP][VR_PREC][VR_VEC][VR_INSTR];

void vr_resetCount(void){
   Vr_Op op;
   Vr_Prec prec;
   Vr_Vec vec;
   for (op = 0 ; op<VR_OP ; ++op) {
      for (prec = 0 ; prec < VR_PREC ; ++prec) {
         for (vec = 0 ; vec < VR_VEC ; ++vec) {
           vr_opCount[op][prec][vec][VR_INSTR_ON]=0;
           vr_opCount[op][prec][vec][VR_INSTR_OFF]=0;
         }
      }
   }
};

static VG_REGPARM(2) void vr_incOpCount (ULong* counter, SizeT increment) {
   counter[(vr.instrument_hard && vr.instrument_soft&& vr.instrument_soft_back )] += increment;
}

static VG_REGPARM(2) void vr_incUninstrumentedOpCount (ULong* counter, SizeT increment) {
  counter[VR_INSTR_OFF] += increment;
}




static void vr_countOp (IRSB* sb, Vr_Op op, Vr_Prec prec, Vr_Vec vec, Bool instr) {
  if(!vr.count){
    return;
  }

  IRExpr** argv;
  IRDirty* di;
  SizeT increment = 1;
  if (vec == VR_VEC_FULL2) {
    increment =2;
  }
  if(vec == VR_VEC_FULL4) {
    increment =4;
  }
  if(vec == VR_VEC_FULL8) {
    increment =8;
  }

  if(instr){
    argv = mkIRExprVec_2 (mkIRExpr_HWord ((HWord)&vr_opCount[op][prec][vec]),
			  mkIRExpr_HWord (increment));
    di = unsafeIRDirty_0_N( 2,
                          "vr_incOpCount",
			    VG_(fnptr_to_fnentry)( &vr_incOpCount ),
			    argv);

  }else{
    argv = mkIRExprVec_2 (mkIRExpr_HWord ((HWord)&vr_opCount[op][prec][vec]),
			  mkIRExpr_HWord (increment));

    di = unsafeIRDirty_0_N( 2,
			    "vr_incUninstrumentedOpCount",
			    VG_(fnptr_to_fnentry)( &vr_incUninstrumentedOpCount ),
			    argv);

  }

  addStmtToIRSB (sb, IRStmt_Dirty (di));
}



static unsigned int vr_frac (ULong a, ULong b) {
  unsigned int q = (100*a)/(a+b);
  if (100*a - (a+b)*q > (a+b)/2) {q++;}
  return q;
}

UInt vr_count_fp_instrumented(void){
   //Warning : the return type is small (to be consistent with return client request type)
   //should be used only  as heuristic  to detect dynamicaly fp operations
   if(!vr.count) {
      VR_(user_error)( "--count-op=no not allowed with vr_count_fp_instrumented function \n");
   }
   Vr_Op op;
   Vr_Prec prec;
   Vr_Vec vec;
   ULong total=0;
   for (op = 0 ; op<VR_OP ; ++op) {
      for (prec = 0 ; prec < VR_PREC ; ++prec) {
         for (vec = 0 ; vec < VR_VEC ; ++vec) {
            total  += vr_opCount[op][prec][vec][VR_INSTR_ON];
         }
      }
   }
   return (UInt)total;
}


UInt vr_count_fp_not_instrumented(void){
   //Warning : the return type is small (to be consistent with return client request type)
   //should be used only  as heuristic  to detect dynamicaly fp operations
   if(!vr.count) {
      VR_(user_error)( "--count-op=no not allowed with vr_count_fp_not_instrumented function \n");
   }
   Vr_Op op;
   Vr_Prec prec;
   Vr_Vec vec;
   ULong total=0;
   for (op = 0 ; op<VR_OP ; ++op) {
      for (prec = 0 ; prec < VR_PREC ; ++prec) {
         for (vec = 0 ; vec < VR_VEC ; ++vec) {
            total  += vr_opCount[op][prec][vec][VR_INSTR_OFF];
         }
      }
   }
   return (UInt)total;
}



void vr_ppOpCount (void) {
  if(!vr.count)return ;
  Vr_Op op;
  Vr_Prec prec;
  Vr_Vec vec;

  VG_(umsg)(" ---------------------------------------------------------------------\n");
  VG_(umsg)(" Operation                            Instruction count\n");
  VG_(umsg)("  `- Precision\n");
  VG_(umsg)("      `- Vectorization          Total             Instrumented\n");
  VG_(umsg)(" ---------------------------------------------------------------------\n");
  for (op = 0 ; op<VR_OP ; ++op) {
    ULong countOp[VR_INSTR];
    countOp[VR_INSTR_ON]  = 0;
    countOp[VR_INSTR_OFF] = 0;

    for (prec = 0 ; prec < VR_PREC ; ++prec) {
      for (vec = 0 ; vec < VR_VEC ; ++vec) {
        countOp[VR_INSTR_ON]  += vr_opCount[op][prec][vec][VR_INSTR_ON];
        countOp[VR_INSTR_OFF] += vr_opCount[op][prec][vec][VR_INSTR_OFF];
      }
    }

    if (countOp[VR_INSTR_ON] + countOp[VR_INSTR_OFF] > 0) {
      VG_(umsg)(" %-6s       %15llu          %15llu          (%3u%%)\n",
                vr_ppOp(op),
                countOp[VR_INSTR_ON] + countOp[VR_INSTR_OFF],
                countOp[VR_INSTR_ON],
                vr_frac (countOp[VR_INSTR_ON], countOp[VR_INSTR_OFF]));

      for (prec = 0 ; prec<VR_PREC ; ++prec) {
        ULong countPrec[VR_INSTR];
        countPrec[VR_INSTR_ON]  = 0;
        countPrec[VR_INSTR_OFF] = 0;

        for (vec = 0 ; vec<VR_VEC ; ++vec) {
          countPrec[VR_INSTR_ON]  += vr_opCount[op][prec][vec][VR_INSTR_ON];
          countPrec[VR_INSTR_OFF] += vr_opCount[op][prec][vec][VR_INSTR_OFF];
        }

        if (countPrec[VR_INSTR_ON] + countPrec[VR_INSTR_OFF] > 0) {
          VG_(umsg)("  `- %-8s     %15llu          %15llu      (%3u%%)\n",
                    vr_ppPrec(prec),
                    countPrec[VR_INSTR_ON] + countPrec[VR_INSTR_OFF],
                    countPrec[VR_INSTR_ON],
                    vr_frac (countPrec[VR_INSTR_ON], countPrec[VR_INSTR_OFF]));

          for (vec = 0 ; vec<VR_VEC ; ++vec) {
	    if(vec==VR_VEC_UNK){
	      continue;
	    }
            ULong * count = vr_opCount[op][prec][vec];
            if (count[VR_INSTR_ON] + count[VR_INSTR_OFF] > 0) {
              VG_(umsg)("      `- %-6s       %15llu          %15llu  (%3u%%)\n",
                        vr_ppVec(vec),
                        vr_opCount[op][prec][vec][VR_INSTR_ON] + vr_opCount[op][prec][vec][VR_INSTR_OFF],
                        vr_opCount[op][prec][vec][VR_INSTR_ON],
                        vr_frac (vr_opCount[op][prec][vec][VR_INSTR_ON], vr_opCount[op][prec][vec][VR_INSTR_OFF]));
            }
          }
        }
      }
      VG_(umsg)(" ---------------------------------------------------------------------\n");
    }
  }
}

static VG_REGPARM(0) void vr_updatep_prandom (void) {
  verrou_updatep_prandom();
}

void vr_generate_exclude_source(const char* functionName, int line, const char* fileName, const char* object ){
   if(vr.genExcludeBool){
    vr_excludeIRSB_generate (&vr.gen_exclude, &functionName, &object);
   }
   if(vr.genIncludeSource){
     vr_includeSource_generate (&vr.gen_includeSource, functionName, fileName, line);
   }
}

Bool vr_clrIsInstrumented(const char* functionName, int line, const char* fileName, const char* object){
  if(vr.verbose){
    VG_(umsg)("function Name: %s\tline: %d\tfileName: %s\tobject: %s\n",functionName, line, fileName, object);
  }
  Bool excludeIrsb=vr_excludeIRSB (&vr.exclude, &functionName, &object, NULL);
   if(excludeIrsb){
      return False;
   }

   if(vr.sourceActivated){
     Bool sourceInclude= vr_includeSource(&vr.includeSource, functionName, fileName, line);
     return sourceInclude;
   }else{
     return True;
   }
}

unsigned int* cacheTab[10];
unsigned int  cacheSizeTab[10];
unsigned int nbRegistredCache=0;
void vr_register_cache(unsigned int* cache, unsigned int size){
   if(nbRegistredCache==10){
      VG_(tool_panic)("too much cache");
   }
   cacheTab[nbRegistredCache]=cache;
   cacheSizeTab[nbRegistredCache]=size;
   nbRegistredCache++;
}

void vr_clean_cache(void){
   for(unsigned int i=0; i< nbRegistredCache;i++){
      VG_(memset)(cacheTab[i],0,cacheSizeTab[i]) ;
   }
}

unsigned int* cacheSeed=NULL;
void vr_register_cache_seed(unsigned int* cache){
  cacheSeed=cache;
}

void vr_clean_cache_seed(void){
  if(cacheSeed!=NULL){
    *cacheSeed=0;
  }
}


#include "vr_traceBB_impl.h"


// * Floating point operations overload


// ** Overloaded operators

typedef struct { const HChar* name; void* function; } Vr_opEntry;


// NaN/Inf detection : the *_naninf variants of the generated operators (selected during the
// instrumentation if --check-nan=yes or --check-inf=yes) check the result with these functions.
// Each entry of the operator tables gives the plain operator and its _naninf variant.
#ifndef VERROU_IGNORE_NANINF_CHECK
#define VR_NANINF_SELECTED (vr.checknan || vr.checkinf)
#define VR_NANINF_NB 2
#define VR_OP_ENTRY(FUNC) {{#FUNC, (void*)FUNC}, {#FUNC "_naninf", (void*)FUNC##_naninf}}
#else
#define VR_NANINF_SELECTED False
#define VR_NANINF_NB 1
#define VR_OP_ENTRY(FUNC) {{#FUNC, (void*)FUNC}}
#endif

static inline void vr_nanInfCheck_double (double x) {
  union { double d; ULong bits; } u = { .d = x };
  if (UNLIKELY ((u.bits & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL)) {
    vr_handle_NaNInf_F64 (u.bits);
  }
}

static inline void vr_nanInfCheck_float (float x) {
  union { float f; UInt bits; } u = { .f = x };
  if (UNLIKELY ((u.bits & 0x7f800000) == 0x7f800000)) {
    vr_handle_NaNInf_F32 (u.bits);
  }
}

#include "vr_interp_operator_impl.h"
#include "vr_nearest_inline.h"
#include "vr_gen_wrappers.h"


// *** Helpers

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
static Bool vr_getOp (const IRExpr * expr, /*OUT*/ IROp * op) {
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


static Bool vr_isInstrumented_hard(Vr_Op op,
			      Vr_Prec prec,
			      Vr_Vec vec){
  return vr.instr_op[op] && vr.instr_vec[vec]&&vr.instr_prec[prec] && vr.instrument_hard;
}

/* Replace a given binary operation by a call to a function
 */
static Bool vr_replaceBinFpOpScal (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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


static Bool vr_replaceBinFpOpScal_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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

static Bool vr_replaceBinFpOpLLO_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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

static Bool vr_replaceBinFpOpLLO(IRSB* sb, IRStmt* stmt, IRExpr* expr,
				 const Vr_opEntry* entry,
				 Vr_Op op,
				 Vr_Prec prec,
				 Vr_Vec vec,
				 Bool countOnly){
   return vr_replaceBinFpOpLLO_slow_safe(sb,stmt,expr,entry,op,prec,vec,countOnly);
}




static Bool vr_replaceBinFullSSE (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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

static Bool vr_replaceBinFullSSE_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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



static Bool vr_replaceBinFullAVX (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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


static Bool vr_replaceBinFullAVX_unary (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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



static Bool vr_replaceFMA (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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




static Bool vr_replaceCast (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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
static Bool operation_with_float_args(IRExpr* expr);

static Bool isFloatingPoint(IRType type){
  return type==Ity_F16 || type==Ity_F32 || type==Ity_F64 || type==Ity_F128 || type==Ity_D32 || type==Ity_D64 || type==Ity_D128;
}

// Return true if the "signature" of the VEX operations suggests that it might
// handle floating-point data.
static Bool operation_with_float_args(IRExpr* expr){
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
static Bool vr_nearestInIR (void) {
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

static Bool vr_nearestOpIR (IRSB* sb, IRStmt* stmt, IRExpr* expr,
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


// The operators are selected once by vr_selectOperators (the tests on the options, generated by
// generateSelection.py) : the unique switch on the Iop (vr_gen_iop_switch.h) reads the
// tables generated by generateWrappers.py
#include "vr_gen_operator_tables.h"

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

#define VR_SELECT_OPERATORS(PLAIN, CC, CCUNFUSED, CONV, CONVCC, CONVCCUNFUSED) { \
      static const Vr_opSelection selection={                           \
         vr_table_##PLAIN, vr_table_##CC, vr_table_##CCUNFUSED,         \
         vr_table_##CONV, vr_table_##CONVCC, vr_table_##CONVCCUNFUSED}; \
      return &selection;                                                \
   }

static const Vr_opSelection* vr_selectOperators (enum vr_RoundingMode roundingMode) {
   Bool checkCancellation= (vr.checkCancellation || vr.dumpCancellation);
   if(vr.backend==vr_verrou && !checkCancellation && ! vr.checkFloatMax){
#include "vr_gen_select_verrou.h"
   }
#include "vr_gen_select_backends.h"
   return NULL;
}

static Bool vr_IsInstrumentedOp (IROp op);

// --rounding-mode=random_instr : the direction of a floating point operation is drawn during the
// instrumentation, from the seed and the position of the operation in the client code. It depends
// neither on the operands nor on the instrumentation status of the other instructions.
static ULong vr_randomInstrKey=0;
static UInt vr_randomInstrRank=0;

Bool vr_randomInstrAvailable (void) {
#if defined(USE_VERROU_OPTIM) && !defined(DEBUG_PRINT_OP)
   return vr.backend==vr_verrou && !vr.checkCancellation && !vr.dumpCancellation && !vr.checkFloatMax;
#else
   return False; // the operators do not depend on the rounding mode
#endif
}

// The object and the offset do not depend on the addresses where the objects are loaded
static void vr_randomInstrNewInstruction (DiEpoch de, Addr addr) {
   ULong key=vr.firstSeed;
   Addr offset=addr;
   DebugInfo* di=VG_(find_DebugInfo)(de, addr);
   if(di!=NULL){
      offset-=VG_(DebugInfo_get_text_avma)(di);
      const HChar* objname=VG_(DebugInfo_get_filename)(di);
      const HChar* basename=VG_(strrchr)(objname, '/');
      for(const HChar* c= (basename!=NULL) ? basename+1 : objname ; *c!=0 ; c++){
         key=verrou_random_instr_mix (key, (UChar)*c);
      }
   }
   vr_randomInstrKey=verrou_random_instr_mix (key, offset);
   vr_randomInstrRank=0;
}

// The rank separates the operations of a guest instruction. It only counts the floating point
// operations : VEX may remove the others according to the previous instructions of the IRSB.
static enum vr_RoundingMode vr_roundingModeOfOp (IROp op) {
   if(vr.roundingMode!=VR_RANDOM_INSTR){
      return vr.roundingMode;
   }
   if(!vr_IsInstrumentedOp (op)){
      return VR_UPWARD; // the operator is only counted or copied
   }
   const ULong hash=verrou_random_instr_mix (vr_randomInstrKey, vr_randomInstrRank);
   vr_randomInstrRank++;
   return (hash >> 63) ? VR_UPWARD : VR_DOWNWARD;
}

static Vr_instr_kind vr_instrumentOp (IRSB* sb, IRStmt* stmt, IRExpr * expr, IROp op, vr_backend_name_t bc, Bool countOnly) {
  const Vr_opSelection* selection=vr_selectOperators(vr_roundingModeOfOp (op));
  const Int naninf=VR_NANINF_SELECTED ? 1 : 0;
  const Bool nearestIR=vr_nearestInIR();
  if(selection!=NULL){
#include "vr_gen_iop_switch.h"
  }
  addStmtToIRSB (sb, stmt);
  Vr_instr_kind res;
  res.containFloatOp=False;
  res.containFloatCmp=False;
  res.containFloatModOp=False;
  return res;
}


#include "vr_gen_iop_is_instrumented.h"





static Vr_instr_kind vr_instrumentExpr (IRSB* sb, IRStmt* stmt, IRExpr* expr, Bool countOnly) {
  IROp op;
  //  ppIRStmt(stmt);VG_(printf)("\n");
  if (vr_getOp (expr, &op)) {
    return vr_instrumentOp (sb, stmt, expr, op, vr.backend, countOnly);
  } else {
    addStmtToIRSB (sb, stmt);
    Vr_instr_kind res;
    res.containFloatOp=False;
    res.containFloatModOp=False;
    res.containFloatCmp=False;
    return res;
  }
}

// * Valgrind tool interface
#define UNAMED_FUNCTION_VERROU "unamed_function_verrou"
#define UNAMED_OBJECT_VERROU "unamed_object_verrou"
#define UNAMED_FILENAME_VERROU "unamed_filename_verrou"




static HChar const * fnnoname=UNAMED_FUNCTION_VERROU;
static HChar const * objnoname=UNAMED_OBJECT_VERROU;
static HChar const * filenamenoname=UNAMED_FILENAME_VERROU;

static inline
void vr_treat_line_from_imark(traceBB_t* traceBB,
                              Addr bbAddr,
                              Bool excludeIrsb, Bool includeSource, Bool genIRSBTrace,
                              Bool doLineContainFloat, Bool doLineContainFloatMod, Bool doLineContainFloatCmp,
                              HChar const *  fnname,   const HChar * filename, const UInt linenum){
  if( !excludeIrsb && doLineContainFloatMod){
    if(vr.genIncludeSource){
      vr_includeSource_generate (&vr.gen_includeSource, fnname, filename, linenum);
    }

    if(!includeSource&&  vr.sourceActivated && vr.sourceExcludeActivated&&!vr_includeSource(&vr.excludeSourceRead, fnname, filename, linenum)){
      VG_(umsg)("Warning new source line with fp operation discovered :\n");
      VG_(umsg)("\t%s : %s : %u\n", fnname, filename, linenum);
      vr.excludeSourceRead = vr_addIncludeSource (vr.excludeSourceRead,fnname,filename,linenum);//to print only once
    }
  }
  if(genIRSBTrace && vr.traceType==VR_BB_COVER){
     vr_traceBB_trace_imark(traceBB,
                            fnname, filename,linenum,
                            doLineContainFloat, doLineContainFloatCmp);
  }

  if(genIRSBTrace && vr.traceType==VR_BACK_COVER){
     vr_trace_set_debugdata_for_bbAddr(&(vr.traceBack), bbAddr,
                                       filename,linenum,
                                       doLineContainFloat, doLineContainFloatCmp);
  }
}



static
void vr_addPrandomUpdate(IRSB* sbOut, IRStmt* st, DiEpoch* dePtr){
   if(vr.prandomUpdate==VR_PRANDOM_UPDATE_FUNC){
      if(vr.roundingMode==VR_PRANDOM || vr.roundingMode==VR_PRANDOM_DET || vr.roundingMode==VR_PRANDOM_COMDET){
         const HChar *localFnname;
         if (VG_(get_fnname_if_entry)(*dePtr, st->Ist.IMark.addr, &localFnname)) {
	    IRDirty*   di;
	    di = unsafeIRDirty_0_N(0,
				   "vr_updatep_prandom", VG_(fnptr_to_fnentry)( &vr_updatep_prandom ),
				   mkIRExprVec_0() );
	    addStmtToIRSB( sbOut, IRStmt_Dirty(di) );
	    if(vr.verbose){
               VG_(umsg)("prandom update instrumentation: %s\n", localFnname );
	    }
         }
      }
   }
};


static Addr firstAddrBellowMain=0;

Int reduced_nb_below_main(Addr*ips, Int nb){
   if(firstAddrBellowMain==0){
      DiEpoch ep= VG_(current_DiEpoch)();
      for(Int i=0; i<nb;i++){
         if(VG_(get_fnname_kind_from_IP) ( ep, ips[i] ) == Vg_FnNameBelowMain){
            firstAddrBellowMain=ips[i];
            return i+1;
         }
      }
      return nb;
   }else{
      for(Int i=0; i<nb;i++){
         if( ips[i] == firstAddrBellowMain ){
            return i+1;
         }
      }
      return nb;
   }
}

//static
VG_REGPARM(0) void vr_backtrace_dyn_BB (void) {
   Addr ips[BACKTRACE_SIZE];
   Int nb=VG_(get_StackTrace)(VG_(get_running_tid)(),ips, BACKTRACE_SIZE,
                                 NULL, NULL,0);
   Int nbReduced=reduced_nb_below_main(ips, nb);

   if(vr.useBackTraceBool){
      vr.instrument_soft_back = vr_isInstrumentedBack(&vr.backTraceTool, nbReduced, ips);
   }

   if(vr.genBackTraceBool && (vr.instrument_soft_back)){
      vr_addBackGen(&vr.backTraceTool, nbReduced, ips);
   }
}

static
void vr_add_backtrace_prefix(IRSB* sbOut, DiEpoch* dePtr){
   if(vr.genBackTraceBool || vr.useBackTraceBool){
      IRDirty*   di;
      di = unsafeIRDirty_0_N(0,
                             "vr_backtrace_dyn_BB", VG_(fnptr_to_fnentry)( &vr_backtrace_dyn_BB ),
                             mkIRExprVec_0() );
      addStmtToIRSB( sbOut, IRStmt_Dirty(di) );
   }
};


static
Bool vr_IsInstrumented (IRSB* sbIn, HChar const ** fnnamePtr)
{

  /*Data for Imark localisation*/
  const HChar * filename=NULL;
  const HChar ** filenamePtr=&filenamenoname;
  UInt  linenum=0;
  UInt*  linenumPtr=&linenum;
  Bool includeSource = True;

  /*Loop over instructions*/
  UInt i;
  for (i=0 ; i<sbIn->stmts_used ; ++i) {
    IRStmt* st = sbIn->stmts[i];

    switch (st->tag) {
    case Ist_IMark: {

      filenamePtr=&filename;
      Bool success=VG_(get_filename_linenum)(VG_(current_DiEpoch)(),
					     st->Ist.IMark.addr,
					     filenamePtr,
					     NULL,
					     linenumPtr);
      if(! success || (**filenamePtr)==0){
	filenamePtr=&filenamenoname;
	*linenumPtr=0;
      }

      if(!vr.genIncludeSource){
	includeSource =(!vr.sourceActivated) || (vr.sourceActivated&&  vr_includeSource (&vr.includeSource, *fnnamePtr, *filenamePtr, *linenumPtr));
      }
    }
       break;
    case Ist_WrTmp:
      {
	if (includeSource){
           IROp op;
           if (vr_getOp (st->Ist.WrTmp.data, &op)) {
              if (vr_IsInstrumentedOp (op)){
                 return True;
              }
           }
	}
      }
      break;
    default:
       break;
    }
  }
  return False;
}


static
IRSB* vr_instrument ( VgCallbackClosure* closure,
                      IRSB* sbIn,
                      const VexGuestLayout* layout,
                      const VexGuestExtents* vge,
                      const VexArchInfo* archinfo_host,
                      IRType gWordTy, IRType hWordTy )
{
  /*Recuperation of the name of symbol and object of the IRSB*/
  /*No externalized in a function because the call to get_fnname forbid other call 
    in the function vr_instrument : to use fnname after the end of call you have to use
    strdup
  */

  HChar const * fnname=""; //empty : not traced by vr_includeTraceIRSB
  HChar const * objname="";
  HChar const ** fnnamePtr=&fnname;
  HChar const ** objnamePtr=&objname;

  Addr ips[1];
  VG_(get_StackTrace)(VG_(get_running_tid)(),ips, 1,
		      NULL, NULL,0);
  Addr addr = ips[0];
  DiEpoch de = VG_(current_DiEpoch)();

  Bool errorFnname=VG_(get_fnname_raw)(de, addr, fnnamePtr);
  if(!errorFnname || **fnnamePtr==0){
    fnnamePtr=&fnnoname;
  }

  if (VG_(strlen)(*fnnamePtr) == VR_FNNAME_BUFSIZE-1) {
    VG_(umsg)("WARNING: Function name too long: %s\n", *fnnamePtr);
  }

  Bool errorObjName=VG_(get_objname)(de, addr, objnamePtr);
  if (!errorObjName || **objnamePtr == 0) {
    objnamePtr=&objnoname;
  }
  /*End of recuperation*/

  Bool countIrsb=True;
  Bool excludeIrsb=vr_excludeIRSB (&vr.exclude, fnnamePtr, objnamePtr,&countIrsb);
  //if (excludeIrsb && !genIRSBTrace){
  //    return sbIn;
  //  }

  /*Instrumentation begin*/
  UInt i;
  IRSB* sbOut = deepCopyIRSBExceptStmts(sbIn);

  Vr_instr_kind instrStatus;

  Bool doIRSBFContainFloatMod=False;


  /*Data for trace/coverage generation*/
  traceBB_t* traceBB=NULL;
  Bool genIRSBTrace=vr.genTrace &&  vr_includeTraceIRSB(&fnname,&objname);
  if(genIRSBTrace){
     if( vr.traceType==VR_BB_COVER){
        traceBB=getNewTraceBB(addr);
        vr_traceIRSB(sbOut,traceBB->index, &(traceBB->counter));//, instrCount);
     }
     if( vr.traceType==VR_BACK_COVER){
        vr_traceBackIRSB(sbOut, addr);
     }
  }

  /*Data for Imark localisation*/
  const HChar * filename=NULL;
  const HChar ** filenamePtr=&filenamenoname;
  UInt  linenum=0;
  UInt*  linenumPtr=&linenum;
  Bool includeSource = True;
  Bool doLineContainFloat=False;
  Bool doLineContainFloatMod=False;
  Bool doLineContainFloatCmp=False;


  Bool backTraceInstr=False;

  if(vr.genBackTraceBool || vr.useBackTraceBool){
     backTraceInstr= (!excludeIrsb) && vr_IsInstrumented(sbIn, fnnamePtr);
  }
  vr.instrument_soft_back_used=False;
  if(backTraceInstr){
     vr_add_backtrace_prefix (sbOut, &de);
     vr.instrument_soft_back_used=True;
  }

  /*Loop over instructions*/
  for (i=0 ; i<sbIn->stmts_used ; ++i) {
    IRStmt* st = sbIn->stmts[i];

    switch (st->tag) {
    case Ist_IMark: {
      if(i!=0){
         vr_treat_line_from_imark(traceBB, addr,
                                  excludeIrsb,includeSource,genIRSBTrace,
                                  doLineContainFloat, doLineContainFloatMod,doLineContainFloatCmp,
                                  *fnnamePtr,*filenamePtr,*linenumPtr);
      }
      doLineContainFloat=False;
      doLineContainFloatMod=False;
      doLineContainFloatCmp=False;

      filenamePtr=&filename;
      Bool success=VG_(get_filename_linenum)(VG_(current_DiEpoch)(),
					     st->Ist.IMark.addr,
					     filenamePtr,
					     NULL,
					     linenumPtr);
      if(! success || (**filenamePtr)==0){
	filenamePtr=&filenamenoname;
	*linenumPtr=0;
      }

      if(!vr.genIncludeSource){
	includeSource =(!vr.sourceActivated) || (vr.sourceActivated&&  vr_includeSource (&vr.includeSource, *fnnamePtr, *filenamePtr, *linenumPtr));
      }

      vr_addPrandomUpdate(sbOut, st, &de);
      if(vr.roundingMode==VR_RANDOM_INSTR){
         vr_randomInstrNewInstruction (de, st->Ist.IMark.addr);
      }

      addStmtToIRSB (sbOut, sbIn->stmts[i]); //required to be able to use breakpoint with gdb
    }
      break;
    case Ist_WrTmp:
      {
	if(countIrsb==False){
	  addStmtToIRSB (sbOut, sbIn->stmts[i]);
	  break;
	}

	Bool countOnly=False;
	if (excludeIrsb || !includeSource){
	  countOnly=True;
	}
	instrStatus=vr_instrumentExpr (sbOut, st, st->Ist.WrTmp.data,countOnly);
        Bool doInstrContainFloat=instrStatus.containFloatOp;
	Bool doInstrContainFloatMod=instrStatus.containFloatModOp;
	Bool doInstrContainFloatCmp=instrStatus.containFloatCmp;
	doLineContainFloat=doLineContainFloat   || doInstrContainFloat;
        doLineContainFloatMod=doLineContainFloatMod   || doInstrContainFloatMod;
	doLineContainFloatCmp=doLineContainFloatCmp   || doInstrContainFloatCmp;
	doIRSBFContainFloatMod=doIRSBFContainFloatMod || doInstrContainFloatMod;
      }
      break;
    default:
      addStmtToIRSB (sbOut, sbIn->stmts[i]);
    }
  }
  if( (vr.genBackTraceBool || vr.useBackTraceBool) && doIRSBFContainFloatMod!= backTraceInstr){
     VG_(umsg)( "doIRSBFContainFloatMod: %s\n", vr_ppInstrumentedStatus(doIRSBFContainFloatMod) );
     VG_(umsg)( "backTraceInstr: %s\n", vr_ppInstrumentedStatus(backTraceInstr) );
     VG_(tool_panic)("doIRSBFContainFloatMod!= backTraceInstr");
  }

  vr_treat_line_from_imark(traceBB, addr,
                           excludeIrsb,includeSource,genIRSBTrace,
                           doLineContainFloat, doLineContainFloatMod, doLineContainFloatCmp,
			   *fnnamePtr,*filenamePtr,*linenumPtr);

  if(vr.genExcludeBool && !excludeIrsb &&doIRSBFContainFloatMod){
    vr_excludeIRSB_generate (&vr.gen_exclude, fnnamePtr, objnamePtr);
  }
  return sbOut;
}

static void vr_fini(Int exitcode)
{
  vr_output_fini();

#ifdef PROFILING_EXACT
  unsigned int num;
  unsigned int numExact;
  verrou_get_profiling_exact(&num,&numExact);
  VG_(umsg)("%s #total: %u #exact: %u\n","Profiling exact - last -", num, numExact);
#endif

  if(vr.useIOMatchCLR){
      vr_IOmatch_clr_finalize();
   }

  if(vr.counterDenorm){
     checkdenorm_print_counter(VG_(umsg));
  }

  vr_ppOpCount ();
  interflop_verrou_finalize(backend_verrou_context);
  interflop_verrou_finalize(backend_verrou_null_context);
#ifdef USE_VERROU_QUADMATH
  interflop_mcaquad_finalize(backend_mcaquad_context);
#endif

#ifdef USE_VERROU_VPREC
  interflop_vprec_finalize(backend_vprec_context);
#endif

  interflop_checkcancellation_finalize(backend_checkcancellation_context);
  interflop_check_float_max_finalize(backend_check_float_max_context);


  if (vr.genExcludeBool) {
    vr_dumpExcludeSet(&vr.gen_exclude, vr.excludeFile);
  }

  if (vr.genIncludeSource) {
    vr_dumpIncludeSourceList (vr.gen_includeSource, vr.includeSourceFile);
  }

  if(vr.genTrace){
    vr_dumpCov();
    if(vr.traceType==VR_BB_COVER){
       vr_traceBB_finalize();
    }
    if(vr.traceType==VR_BACK_COVER){
       vr_trace_finalize( &(vr.traceBack));
    }
    if(vr.outputTraceRep!=NULL){
       VG_(free)(vr.outputTraceRep);
    }
  }
  if (vr.dumpCancellation){
     vr_dumpIncludeSourceList(vr.cancellationSource, vr.cancellationDumpFile );
  }

  if (vr.dumpDenormIn){
     vr_dumpIncludeSourceList(vr.denormInputSource, vr.denormInputDumpFile );
  }
  if (vr.dumpDenormOut){
     vr_dumpIncludeSourceList(vr.denormOutputSource, vr.denormOutputDumpFile );
  }

  if (vr.genBackTraceBool || vr.useBackTraceBool){
     if(vr.genBackTraceBool){
        vr_dumpBack(&vr.backTraceTool);
     }
     vr_back_finalize(&vr.backTraceTool);
     if(vr.genBackTraceRep!=NULL){
        VG_(free)(vr.genBackTraceRep);
     }
  }

  vr_freeExcludeSet (&vr.exclude);
  vr_freeExcludeSet (&vr.gen_exclude);

  vr_freeIncludeSourceList (vr.includeSource);
  vr_freeIncludeSourceList( vr.excludeSourceRead);
  vr_freeIncludeExcludeTraceSet (&vr.includeTrace);
  vr_freeIncludeExcludeTraceSet (&vr.excludeTrace);
  VG_(free)(vr.excludeFile);
}


static void print_op(int nbArg, const char* name, const double* args,const double* res){
  if(nbArg==1){
    VG_(umsg)("%s : %f => %f\n", name,args[0],*res);
  }
  if(nbArg==2){
    VG_(umsg)("%s : %f, %f => %f\n", name,args[0], args[1],*res);
  }
  if(nbArg==3){
    VG_(umsg)("%s : %f, %f, %f => %f\n", name, args[0], args[1], args[2], *res);
  }
}


#define VR_UMSG_CONF(...) if (VG_(clo_verbosity) >0) { VG_(umsg)(__VA_ARGS__);};

static void vr_post_clo_init(void)
{
   // Values coming from the environment take precedence over CLOs. They are
   // processed as the command line (cloP): Valgrind is already in the mode of
   // the dynamic options (cloD), and no option of verrou is dynamic (the
   // configuration is used at the initialization)
   VG_(set_Clo_Mode)(cloP);
   vr_env_clo();
   VG_(set_Clo_Mode)(cloD);

   if(vr.useIOMatchCLR){
      vr_IOmatch_clr_init(vr.IOMatchScript);
   }
   vr_resetCount();

   if(vr.sourceExcludeActivated){
     if(!vr_includeSourceMutuallyExclusive(vr.includeSource, vr.excludeSourceRead)){
       VR_(user_error)("--source and --warn-unknown-source are incompatible");
     }
   }
   //Random Seed initialisation
   if(vr.firstSeed==(ULong )(-1)){
      struct vki_timeval now;
      VG_(gettimeofday)(&now, NULL);
      ULong pid = VG_(getpid)();
      vr.firstSeed = now.tv_usec + pid;
   }
   VR_UMSG_CONF("First seed : %llu\n", vr.firstSeed);

   //deactivate interlibm LD_PRELOAD
   if(! vr.loadInterLibm){
     //adaptation from ms_mainc.c in massif tool
     HChar* s1;
     HChar* s2;
     HChar* LD_PRELOAD_val;

     LD_PRELOAD_val = VG_(getenv)( VG_(LD_PRELOAD_var_name) );
     tl_assert(LD_PRELOAD_val);

     // Make sure the vgpreload_core-$PLATFORM entry is there, for sanity.
     s1 = VG_(strstr)(LD_PRELOAD_val, "vgpreload_core");
     tl_assert(s1);

     // Now find the vgpreload_verrou-$PLATFORM entry.
     s1 = VG_(strstr)(LD_PRELOAD_val, "vgpreload_verrou");
     tl_assert(s1);
     s2 = s1;

     // Position s1 on the previous ':', which must be there because
     // of the preceding vgpreload_core-$PLATFORM entry.
     for (; *s1 != ':'; s1--)
       ;

     // Position s2 on the next ':' or \0
     for (; *s2 != ':' && *s2 != '\0'; s2++)
       ;

     // Move all characters from s2 to s1
     while ((*s1++ = *s2++))
       ;
   }//end deactivate LD_PRELOAD


   if(vr.prandomUpdate==VR_PRANDOM_UPDATE_FUNC){
     if( (vr.roundingMode==VR_PRANDOM_DET ||  vr.roundingMode==VR_PRANDOM_COMDET)){
       VR_(user_error)("prandom dynamic update and PRANDOM_[COM]DET are incompatible");
     }
   }

   if(vr.roundingMode==VR_RANDOM_INSTR && !vr_randomInstrAvailable()){
     VR_(user_error)("random_instr requires the verrou backend without check of cancellation or max float, and USE_VERROU_OPTIM");
   }

   //Verrou Backend Initilisation
   backend_verrou=interflop_verrou_init(&backend_verrou_context);
   backend_verrou_null=interflop_verrou_init(&backend_verrou_null_context);
   verrou_set_panic_handler(&VG_(tool_panic));

#ifdef PROFILING_EXACT
   verrou_init_profiling_exact();
#endif

   verrou_set_debug_print_op(&print_op);//Use only verrou backend is configured to use it

   VR_UMSG_CONF("Backend %s : %s\n", interflop_verrou_get_backend_name() , interflop_verrou_get_backend_version() );

   interflop_verrou_configure(vr.roundingMode,backend_verrou_context);
   verrou_set_seed (vr.firstSeed);

   if(vr.prandomFixedInitialValue!=-1.){
     verrou_updatep_prandom_double(vr.prandomFixedInitialValue);
   }


   /*configuration of MCA backend*/
#ifdef USE_VERROU_QUADMATH
   backend_mcaquad=interflop_mcaquad_init(&backend_mcaquad_context);
   mcaquad_set_panic_handler(&VG_(tool_panic));

   VR_UMSG_CONF("Backend %s : %s\n", interflop_mcaquad_get_backend_name(), interflop_mcaquad_get_backend_version() );


   mcaquad_conf_t mca_quad_conf;
   mca_quad_conf.precision_float=vr.mca_precision_float;
   mca_quad_conf.precision_double=vr.mca_precision_double;
   mca_quad_conf.mode=vr.mca_mode;
   interflop_mcaquad_configure(mca_quad_conf, backend_mcaquad_context);
   mcaquad_set_seed(vr.firstSeed);
#endif

   // seed by thread: the main thread of the application is the thread 1 of Valgrind
   vr_seed_init(1);

#ifdef USE_VERROU_VPREC
   //init interflop
   interflop_set_handler("malloc", _interflop_valgrind_malloc);
   interflop_set_handler("fopen", _interflop_valgrind_fopen);
   interflop_set_handler("strcmp", _interflop_valgrind_strcmp);
   interflop_set_handler("strcasecmp", _interflop_valgrind_strcasecmp);
   interflop_set_handler("strtol", _interflop_valgrind_strtol);
   interflop_set_handler("getenv", _interflop_valgrind_getenv);
   interflop_set_handler("fprintf", _interflop_valgrind_fprintf);
   interflop_set_handler("strcpy", _interflop_valgrind_strcpy);
   interflop_set_handler("strncpy", _interflop_valgrind_strncpy);
   interflop_set_handler("fclose", _interflop_valgrind_fclose);
   interflop_set_handler("gettid", _interflop_valgrind_gettid);
   interflop_set_handler("strerror", _interflop_valgrind_strerror);
   interflop_set_handler("sprintf", _interflop_valgrind_sprintf);
   interflop_set_handler("vwarnx", _interflop_valgrind_vwarnx);
   interflop_set_handler("vfprintf", _interflop_valgrind_vfprintf);
   interflop_set_handler("exit", _interflop_valgrind_exit);
   interflop_set_handler("strtok_r", _interflop_valgrind_strtok_r);
   interflop_set_handler("fgets", _interflop_valgrind_fgets);
   interflop_set_handler("free", _interflop_valgrind_free);
   interflop_set_handler("calloc", _interflop_valgrind_calloc);
   VgFile *_stderr = _interflop_stderr();

   //init vprec
   interflop_vprec_pre_init(VG_(tool_panic), _stderr, &backend_vprec_context);
   if(vr.backend==vr_vprec){
      if( VG_(clo_verbosity) >0){
         VG_(umsg)("Backend %s : %s\n", interflop_vprec_get_backend_name(),
                   interflop_vprec_get_backend_version());
      }
      interflop_vprec_pre_init(&VG_(tool_panic), _stderr, &backend_vprec_context);
      interflop_vprec_configure((void*)&vr.vprec_conf, backend_vprec_context);
      backend_vprec=interflop_vprec_init(backend_vprec_context);
      if( VG_(clo_verbosity) >0){
         interflop_vprec_print_header(backend_vprec_context);
      }
   }
#endif //USE_VERROU_VPREC

   /*Init outfile cancellation*/
   checkcancellation_conf_t checkcancellation_conf;
   checkcancellation_conf.threshold_float= vr.cc_threshold_float;
   checkcancellation_conf.threshold_double= vr.cc_threshold_double;
   backend_checkcancellation=interflop_checkcancellation_init(&backend_checkcancellation_context);
   interflop_checkcancellation_configure(checkcancellation_conf,backend_checkcancellation_context);


   checkcancellation_set_cancellation_handler(&vr_handle_CC); //valgrind error

   VR_UMSG_CONF("Backend %s : %s\n", interflop_checkcancellation_get_backend_name(), interflop_checkcancellation_get_backend_version() );



   backend_check_float_max=interflop_check_float_max_init(&backend_check_float_max_context);
   ifmax_set_max_handler(&vr_handle_FLT_MAX);
   ifmax_set_debug_print_op(&print_op);//Use only verrou backend is configured to use it

   VR_UMSG_CONF("Backend %s : %s\n", interflop_check_float_max_get_backend_name(), interflop_check_float_max_get_backend_version() );



   /*Init outfile cancellation*/
   if(vr.roundingMode==VR_FTZ || vr.roundingMode==VR_DAZFTZ){
      vr.ftz=True;
   }
   if(vr.roundingMode==VR_DAZ || vr.roundingMode==VR_DAZFTZ){
      vr.daz=True;
   }


   checkdenorm_conf_t checkdenorm_conf;
   checkdenorm_conf.flushtozero= vr.ftz;
   checkdenorm_conf.denormarezero=vr.daz;
   checkdenorm_conf.counter=vr.counterDenorm;
   backend_checkdenorm=interflop_checkdenorm_init(&backend_checkdenorm_context);
   interflop_checkdenorm_configure(checkdenorm_conf,backend_checkdenorm_context);
   checkdenorm_set_denorm_output_handler(&vr_handle_CD_output);
   checkdenorm_set_denorm_input_handler(&vr_handle_CD_input);
   checkdenorm_set_panic_handler(&VG_(tool_panic));
   VR_UMSG_CONF("Backend %s : %s\n", interflop_checkdenorm_get_backend_name(), interflop_checkdenorm_get_backend_version()  );

   if( vr.checkDenorm || vr.dumpDenormIn || vr.dumpDenormOut|| vr.ftz || vr.daz || vr.counterDenorm){
     if( vr.backend==vr_mcaquad ||
         (vr.backend==vr_verrou && !(vr.roundingMode==VR_NEAREST || vr.roundingMode==VR_FTZ ||vr.roundingMode==VR_DAZ||vr.roundingMode==VR_DAZFTZ|| vr.roundingMode==VR_NATIVE))){
        VR_(user_error)("backend checkDenorm incompatible with other backend");
     }
     vr.backend=vr_checkdenorm;
  }
  if(vr.checkFloatMax && vr.backend!=vr_verrou){
    VR_(user_error)("backend check_float_max is only compatible with verrou backend");
  }

  if(vr.checkFloatMax && vr.float_conv){
    VR_(user_error)("--float and --checkFloatMax are incompatible");
  }


  if( vr.loadInterLibm && (vr.backend!=vr_verrou)){
     if ((vr.backend==vr_checkdenorm) && (vr.roundingMode==VR_NEAREST || vr.roundingMode==VR_NATIVE ) ){
        VR_UMSG_CONF("Backend checkdenorm with NEAREST and NATIVE rounding mode is experimental");
     }else{
        VR_(user_error)("--libm=instrumented is only compatible with verrou backend");
     }
  }

  if(vr.excludePython){
     vr_addPythonSymbols(&vr.exclude);
  }

  if(!vr.genTrace && vr.excludeTrace.all!=NULL){
     VG_(umsg)("Warning: --trace-exclude is ignored without --trace\n");
  }

  if(vr.genTrace){
     if(vr.traceType==VR_BB_COVER){
        vr_traceBB_initialize(vr.outputTraceRep);
     }
     if(vr.traceType==VR_BACK_COVER){
        vr_trace_init_rep( &(vr.traceBack), vr.outputTraceRep);
     }
  }

  if(vr.genBackTraceBool || vr.useBackTraceBool){
     vr_back_init(&vr.backTraceTool, vr.genBackTraceBool, vr.genBackTraceRep);
     if( vr.useBackTraceBool){
        vr_loadBack(&vr.backTraceTool, vr.backExcludeFile);
     }
  }

   /*If no operation selected the default is all*/
   Bool someThingInstr=False;
   int opIt;
   for(opIt=0; opIt< VR_OP ;opIt++){
     if(vr.instr_op[opIt]) someThingInstr=True;
   }
   if(!someThingInstr){
     for(opIt=0; opIt<  VR_OP_CMP ;opIt++){ // Instruction after VR_OP_CMP (included) are not instrumented
       vr.instr_op[opIt]=True;
     }
#ifndef USE_VERROU_FMA
     vr.instr_op[VR_OP_MADD]=False;
     vr.instr_op[VR_OP_MSUB]=False;
#endif
#ifndef USE_VERROU_SQRT
     vr.instr_op[VR_OP_SQRT]=False;
#endif
     vr.instr_op[VR_OP_CONV]=True;
   }
   VR_UMSG_CONF("Instrumented operations :\n");
   for (opIt=0; opIt< VR_OP ;opIt++){
      VR_UMSG_CONF("\t%s : %s\n", vr_ppOp(opIt), vr_ppInstrumentedStatus(vr.instr_op[opIt]));
   }
   VR_UMSG_CONF("Instrumented vectorized operations :\n");
   int vecIt;
   for (vecIt=0; vecIt< VR_VEC ;vecIt++){
      VR_UMSG_CONF("\t%s : %s\n", vr_ppVec(vecIt), vr_ppInstrumentedStatus(vr.instr_vec[vecIt]));
   }

   VR_UMSG_CONF("Instrumented type :\n");
   int precIt;
   int nbPrec=2;
   if(vr.loadInterLibm){
     nbPrec=3;
   }
   for (precIt=0; precIt< nbPrec ;precIt++){
      VR_UMSG_CONF("\t%s : %s\n", vr_ppPrec(precIt),vr_ppInstrumentedStatus(vr.instr_prec[precIt]));
   }
   if(vr.float_conv){
      VR_UMSG_CONF("Frontend: double -> float\n");
   }
   if(vr.unfused){
      VR_UMSG_CONF("Frontend: unfused\n");
   }

   if(vr.backend==vr_verrou){
      VR_UMSG_CONF("Backend verrou simulating %s rounding mode\n", verrou_rounding_mode_name (vr.roundingMode));
      if(vr.roundingMode==VR_PRANDOM || vr.roundingMode==VR_PRANDOM_DET || vr.roundingMode==VR_PRANDOM_COMDET){
	VR_UMSG_CONF("\t PRANDOM: pvalue=%f\n", verrou_prandom_pvalue());
      }
   }
   if(vr.backend==vr_mcaquad){
#ifdef USE_VERROU_QUADMATH
     VR_UMSG_CONF("Backend mcaquad simulating mode %s with precision %u for double and %u for float\n", mcaquad_mode_name(vr.mca_mode), vr.mca_precision_double, vr.mca_precision_float );
#else
     VR_(user_error)("Verrou compiled without quad support");
#endif
   }
   if(vr.sourceExcludeActivated && !(vr.sourceActivated)){
     VR_(user_error)("warn-unknown-source need --source(or VERROU_SOURCE) defined ");
   }
}

static
void vr_pre_syscall(ThreadId tid, UInt syscallno,
                    UWord* args, UInt nArgs){
}

#if defined(VGA_amd64)
#define VR_OPEN_AT_SYSCALLNO 257
#define VR_WRITE_SYSCALLNO 1
#define VR_WRITEV_SYSCALLNO 20
#define VR_OPEN_SYSCALLNO 2
#define VR_CLOSE_SYSCALLNO 3
#define VR_CREAT_SYSCALLNO 85

#elif defined(VGA_arm64)
#define VR_ARM64_UNDEF 255

#define VR_OPEN_AT_SYSCALLNO 56
#define VR_WRITE_SYSCALLNO 64
#define VR_WRITEV_SYSCALLNO 66
#define VR_OPEN_SYSCALLNO 255
#define VR_CLOSE_SYSCALLNO 57
#define VR_CREAT_SYSCALLNO 255
#else
#error "Unknown arch : syscallno need to be defined"
#endif

// The IOMatch events may stop or start the instrumentation, which discards
// translations: allowed during a system call only through this flag
#define VR_IOMATCH_EVENT(call) do {                 \
      VG_(ok_to_discard_translations)=True;         \
      call;                                         \
      VG_(ok_to_discard_translations)=False;        \
   } while (0)

// System calls -> events of the core (vr_events.h)
static
void vr_post_syscall(ThreadId tid, UInt syscallno,
                     UWord* args, UInt nArgs, SysRes res){
   Bool ok= !sr_isError(res);
   Bool isOpen= (syscallno==VR_OPEN_AT_SYSCALLNO) || (syscallno==VR_OPEN_SYSCALLNO);
   Bool isCreat= (syscallno==VR_CREAT_SYSCALLNO);
   // open, openat, creat: name given by the application
   const HChar* path= NULL;
   if(isOpen || isCreat){
      path= (syscallno==VR_OPEN_AT_SYSCALLNO) ? (const HChar*)args[1] : (const HChar*)args[0];
   }

   if(ok && isOpen && vr.excludeDetect){
      Int fd= (Int)sr_Res(res);
      if(fd>0){
         const HChar* resolved;
         vr_on_module_load(VG_(resolve_filename)(fd,&resolved) ? resolved : path);
      }
   }

   if(!vr.useIOMatchCLR){
      return;
   }
   if(ok && (isOpen || isCreat)){
      VR_IOMATCH_EVENT(vr_on_open((Int)sr_Res(res), path));
   }
   if(ok && (syscallno==VR_WRITE_SYSCALLNO)){
      //bytes actually written (partial write), not the requested size
      VR_IOMATCH_EVENT(vr_on_write((Int)args[0], (const HChar*)args[1], sr_Res(res)));
   }
   if(ok && (syscallno==VR_WRITEV_SYSCALLNO)){ // used by the stdio of musl
      //the bytes written by writev: the kernel takes the buffers in order
      const struct vki_iovec* iov= (const struct vki_iovec*)args[1];
      Int iovcnt= (Int)args[2];
      SizeT written= sr_Res(res);
      for(Int i=0; i<iovcnt && written>0; i++){
         SizeT size= iov[i].iov_len < written ? iov[i].iov_len : written;
         if(size>0){//empty buffers of the iovec skipped
            VR_IOMATCH_EVENT(vr_on_write((Int)args[0], (const HChar*)iov[i].iov_base, size));
            written-=size;
         }
      }
   }
   if(syscallno==VR_CLOSE_SYSCALLNO){
      VR_IOMATCH_EVENT(vr_on_close((Int)args[0]));
   }
}

// Threads and fork -> events of the core (vr_events.h)
static void vr_thread_create (ThreadId parent, ThreadId child) {
   // Valgrind also announces the main thread (no parent): it is the thread
   // given to vr_seed_init, not a created thread
   if (parent == VG_INVALID_THREADID) {
      return;
   }
   vr_on_thread_create(parent, child);
}

static void vr_start_client_code (ThreadId tid, ULong blocks_dispatched) {
   vr_on_thread_run(tid);
}

static void vr_thread_exit (ThreadId tid) {
   vr_on_thread_exit(tid);
}

static void vr_fork_pre (ThreadId tid) {
   vr_on_fork_pre();
}

static void vr_fork_child (ThreadId tid) {
   if(vr_on_fork_child(tid)){ // the instrumentation depends on the seed (random_instr)
      VG_(ok_to_discard_translations)=True;
      VG_(discard_translations_safely)( (Addr)0x1000, ~(SizeT)0xfff, "verrou");
      VG_(ok_to_discard_translations)=False;
   }
}

static void vr_pre_clo_init(void)
{
   VG_(details_name)            ("Verrou");
   VG_(details_version)         (NULL);
   VG_(details_description)     ("Check floating-point rounding errors");
   VG_(details_copyright_author)(
      "Copyright (C) 2014-2019, EDF (F. Fevotte & B. Lathuiliere). 2019-2026, EDF (B. Lathuiliere). 2020-2021, TriScale innov (F. Fevotte)\n ");
   VG_(details_bug_reports_to)  ("https://github.com/edf-hpc/verrou/issues");

   VG_(details_avg_translation_sizeB) ( 275 );


   VG_(clo_vex_control).iropt_register_updates_default
     = VG_(clo_px_file_backed)
     = VexRegUpdSpAtMemAccess; // overridable by the user.

   //VG_(clo_vex_control).iropt_unroll_thresh = 0;   // cannot be overriden.

   VG_(basic_tool_funcs)        (vr_post_clo_init,
                                 vr_instrument,
                                 vr_fini);


   VG_(needs_command_line_options)(vr_process_clo,
                                   vr_print_usage,
                                   vr_print_debug_usage);

   VG_(needs_client_requests)(vr_handle_client_request);


   VG_(needs_tool_errors)(vr_eq_Error,
                          vr_before_pp_Error,
                          vr_pp_Error,
                          False,                          //show_ThreadIDs_for_errors
                          vr_update_extra,
                          vr_recognised_suppression,
                          vr_read_extra_suppression_info,
                          vr_error_matches_suppression,
                          vr_get_error_name,
                          vr_print_extra_suppression_info,
                          vr_print_extra_suppression_use,
                          vr_update_extra_suppression_use);

   VG_(needs_syscall_wrapper)(vr_pre_syscall,
                              vr_post_syscall);

   VG_(track_pre_thread_ll_create)(vr_thread_create);
   VG_(track_start_client_code)(vr_start_client_code);
   VG_(track_pre_thread_ll_exit)(vr_thread_exit);
   VG_(atfork)(vr_fork_pre, NULL, vr_fork_child);

   vr_clo_defaults();
}

VG_DETERMINE_INTERFACE_VERSION(vr_pre_clo_init)

/*--------------------------------------------------------------------*/
/*--- end                                                          ---*/
/*--------------------------------------------------------------------*/
