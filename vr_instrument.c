
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Instrumentation of the blocks of the client.                 ---*/
/*---                                             vr_instrument.c  ---*/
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

/* Instrumentation (once per translation of a block): selection of the
   blocks and lines instrumented (exclusions, sources, backtraces),
   coverage and generated lists, and the switch on the Iop which replaces
   each floating-point operation (vr_instrument_op.c). */

#include "vr_main.h"
#include "vr_operators.h"
#include "vr_instrument_op.h"
#include "vr_instrument.h"

//#include "coregrind/pub_core_debuginfo.h"
#include "pub_tool_debuginfo.h"
extern Bool VG_(get_fnname_raw) ( DiEpoch ep, Addr a, const HChar** buf );

typedef struct {
  Bool containFloatOp;
  Bool containFloatModOp;
  Bool containFloatCmp;
} Vr_instr_kind;

static VG_REGPARM(0) void vr_updatep_prandom (void) {
  verrou_updatep_prandom();
}

static Bool vr_IsInstrumentedOp (IROp op);

// --rounding-mode=random_instr : the direction of a floating point operation is drawn during the
// instrumentation, from the seed and the position of the operation in the client code. It depends
// neither on the operands nor on the instrumentation status of the other instructions.
static ULong vr_randomInstrKey=0;
static UInt vr_randomInstrRank=0;

Bool vr_randomInstrAvailableFor (vr_backend_name_t backend) {
#if defined(USE_VERROU_OPTIM) && !defined(DEBUG_PRINT_OP)
   return backend==vr_verrou && !vr.checkCancellation && !vr.dumpCancellation && !vr.checkFloatMax;
#else
   return False; // the operators do not depend on the rounding mode
#endif
}

Bool vr_randomInstrAvailable (void) {
   return vr_randomInstrAvailableFor(vr.backend);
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
