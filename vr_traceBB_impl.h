#include "vr_main.h"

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



struct traceBB_T {
  UInt index;
  UInt counter;
  Addr addr;
  struct traceBB_T*  next;
};

typedef struct traceBB_T traceBB_t;

// child of a fork: info starts with the blocks of the parent (they are not
// translated again), cov starts empty (counters reset)
Vr_Output * vr_out_bb_info = NULL;
Vr_Output * vr_out_bb_cov= NULL;

traceBB_t* traceList=NULL ;

/* Counter of the executions of a block */
static void vr_count_dyn_IRSB(HWord index, HWord counterPtr){
  *((UInt*)counterPtr) +=1;
}

static void vr_traceIRSB (IRSB* out, UInt  index, UInt* counterPtr){

  IRExpr** argv = mkIRExprVec_2 (mkIRExpr_HWord ((HWord)index),
				 mkIRExpr_HWord ((HWord)counterPtr));
  IRDirty* di = unsafeIRDirty_0_N(2,
			   "vr_count_dyn_IRSB",
			   VG_(fnptr_to_fnentry)( &vr_count_dyn_IRSB ),
			   argv);

  addStmtToIRSB (out, IRStmt_Dirty (di));
}

traceBB_t* getNewTraceBB(Addr addr);
traceBB_t* getNewTraceBB(Addr addr){
  traceBB_t * res = VR_(malloc)("vr.getNewTraceBB", sizeof(traceBB_t));
  res->next=traceList;
  res->counter=0;
  if(res->next !=NULL){
    res->index=((res->next)->index) + 1;
  }else{
    res->index=0;
  }
  res->addr=addr;
  //res->irsb=irsb_in;

  traceList=res;
  return res;
}

void freeTraceBBList(void);
void freeTraceBBList(void){
    while (traceList != NULL) {
      traceBB_t* next= traceList->next;
      VR_(free)(traceList);
      traceList=next;
    }
}

void vr_traceBB_initialize(char* path);
void vr_traceBB_initialize(char* path){
  const HChar * strInfo="./trace_bb_info.log-%p";
  const HChar * strCov="./trace_bb_cov.log-%p";

  HChar absfileInfo[512];
  HChar absfileCov[512];

  if (path!=NULL) {
    if(VR_(strlen)(path) >400){
      VR_(user_error)("too long output path\n");
    }

    vr_make_dir("--output-trace-rep", path);
    VR_(sprintf)(absfileInfo, "%s/%s", path, strInfo);
    VR_(sprintf)(absfileCov,  "%s/%s", path, strCov);
  } else {
    VR_(sprintf)(absfileInfo, "./%s", strInfo);
    VR_(sprintf)(absfileCov,  "./%s", strCov);
  }

  vr_out_bb_info = vr_output_open("--trace", absfileInfo, True, VR_OUTPUT_FORK_COPY);
  vr_out_bb_cov = vr_output_open("--trace", absfileCov, True, VR_OUTPUT_FORK_EMPTY);
};

void vr_traceBB_finalize(void);
void vr_traceBB_finalize(void){
   freeTraceBBList();

  if(vr_out_bb_info!=NULL){
    vr_output_close(vr_out_bb_info);
    vr_out_bb_info=NULL;
  }
  if(vr_out_bb_cov !=NULL){
    vr_output_close(vr_out_bb_cov);
    vr_out_bb_cov=NULL;
  }

}

void vr_traceBB_resetCov(void);
void vr_traceBB_resetCov(void){
  traceBB_t* current=traceList;
  while (current != NULL) {
    current->counter=0;
    current = current->next;
  }
}


void vr_traceBB_dumpCov(UInt numPartialCov);
void vr_traceBB_dumpCov(UInt numPartialCov){
  Vr_Output* fd = vr_out_bb_cov;
  vr_output_printf(fd, "cover-%u\n", numPartialCov);
  traceBB_t* current=traceList;
  while (current != NULL) {
    if(current->counter!=0){
       vr_output_printf(fd,"%lu|%u:%u\n",(current->addr),(current->index),(current->counter));
    }
    current = current->next;
  }
}



static UInt numPartialCov=0;

UInt vr_dumpCov(void){

  if(vr.traceType==VR_BB_COVER){
     if(vr_out_bb_cov==NULL){
        numPartialCov+=1;
        return numPartialCov-1;
     }
     vr_traceBB_dumpCov(numPartialCov);
     vr_traceBB_resetCov();
  }
  if(vr.traceType==VR_BACK_COVER){
     vr_trace_dump_and_clear(&(vr.traceBack), numPartialCov);
  }
  numPartialCov+=1;
  return numPartialCov-1;
}

// The cover files of the child start with cover-0 (pyTools/coverTools.py)
void vr_cover_reset_after_fork(void){
  vr_traceBB_resetCov();
  vr_trace_reset(&(vr.traceBack));
  numPartialCov=0;
}



void vr_traceBB_trace_imark(traceBB_t* tr,const HChar * fnname,const HChar * filename,UInt lineNum,
			    Bool doLineContainFloat, Bool doLineContainFloatCmp);
void vr_traceBB_trace_imark(traceBB_t* tr,const HChar * fnname,const HChar * filename,UInt lineNum,
			    Bool doLineContainFloat, Bool doLineContainFloatCmp){
  vr_output_printf(vr_out_bb_info, "%lu|%u : %s : %s : %u : %s : %s\n",
	       (tr->addr),(tr->index), fnname, filename, lineNum,
	       doLineContainFloat?"1":"0",
	       doLineContainFloatCmp?"1":"0");
}
