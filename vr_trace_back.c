
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- This file contains code allowing to exclude some symbols     ---*/
/*--- from the instrumentation.                                    ---*/
/*---                                              vr_trace_back.c ---*/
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

#include "vr_main.h"
#include "vr_trace_back.h"


static UInt vr_freeTraceBack (Vr_Trace_Back* list);
static void vr_trace_dump_and_clear_aux(Vr_Trace_Back* listTab[HASH_TABLE_TRACE_SIZE], Vr_Output* out, UInt indexCov);

static Vr_Trace_Back* vr_addTraceBack(Vr_Trace_Back* list, uint64_t hash, Addr bbAddr, Int nbBack, Addr* ip, uint64_t indexFirst);


static Vr_Trace_Back* vr_addTraceBack (Vr_Trace_Back* list, uint64_t hash, Addr bbAddr, Int nbBack, Addr* ip, uint64_t indexFirst) {
  Vr_Trace_Back * cell = VR_MALLOC(sizeof(Vr_Trace_Back));
  cell->hash = hash;
  cell->bbAddr=bbAddr;
  cell->nbBack = nbBack;
  for(Int i =0; i<nbBack ; i++){
     (cell->ip)[i]=ip[i];
  }
  cell->counter=1;
  cell->next = list;
  cell->indexFirst=indexFirst;
  return cell;
}

static Vr_Trace_Back *
vr_findTraceBack (Vr_Trace_Back* list, uint64_t hash, Addr bbAddr, Int nbBack, Addr* ip) {
  Vr_Trace_Back * trace_cell;

  for (trace_cell = list ; trace_cell != NULL ; trace_cell = trace_cell->next) {
     if(trace_cell->bbAddr!=bbAddr){
        continue;
     }
     if(trace_cell->hash!=hash){
        continue;
     }
     if (trace_cell->nbBack != nbBack){
      continue;
     }
     Bool detectDiff=False;
     for(Int i=0; i<(nbBack- vr.backIgnoreSize); i++){
        if( trace_cell->ip[i]!= ip[i]){
           detectDiff=True;
           break;
        }
     }
     if(detectDiff){
        continue;
     }
     return trace_cell;
  }
  return NULL;
}




void vr_trace_inc(Vr_Trace* vrTrace, Addr bbAddr, Int nbBack, Addr* ip){
   uint64_t hash=hash_back_bb(bbAddr, nbBack, ip);
   uint32_t hashKey= hash & HASH_TABLE_TRACE_MASK;
   Vr_Trace_Back * trace_cell = vr_findTraceBack (vrTrace->trace[hashKey], hash, bbAddr, nbBack, ip);
   if(trace_cell==NULL){
      vrTrace->currentIndexFirst++;
      vrTrace->trace[hashKey] = vr_addTraceBack(vrTrace->trace[hashKey], hash, bbAddr, nbBack, ip, vrTrace->currentIndexFirst);

      for(Int i=0; i< nbBack; i++){
         Vr_Addr_List * cell = vr_findAddr(vrTrace->back_addr_list, ip[i]);
         if(cell==NULL){
            DiEpoch de = VG_(current_DiEpoch)();
            Addr addrBack=ip[i];
            vrTrace->back_addr_list = vr_addAddrList(vrTrace->back_addr_list, addrBack);            
            HChar const * fnname;
            VG_(get_fnname_w_offset)(de, addrBack, &fnname);
            const HChar * filename=NULL;
            const HChar ** filenamePtr=&filename;
            UInt  linenum=0;
            UInt*  linenumPtr=&linenum;
            VG_(get_filename_linenum)(de,
                                      addrBack,
                                      filenamePtr,
                                      NULL,
                                      linenumPtr);

            vr_output_printf(vrTrace->back_addr_out, "%lu\t%s\t%s\t%u\n",addrBack, fnname,filename, linenum);
         }
      }
   }else{
      (trace_cell->counter)++;
   }
}


void vr_trace_init0(Vr_Trace* vrTrace){
   vrTrace->trace=NULL;
   vrTrace->back_addr_list=NULL;
   vrTrace->currentIndexFirst=0;

   vrTrace->cover_out=NULL;
   vrTrace->back_addr_out=NULL;
   vrTrace->bb_addr_out=NULL;
}

void vr_trace_init_rep(Vr_Trace* vrTrace, const HChar* rep){
   vr_trace_init0(vrTrace);
   vrTrace->trace=VR_CALLOC(HASH_TABLE_TRACE_SIZE, sizeof(Vr_Trace_Back*));

   const HChar * strBackAddr="backAddrInfo-%p";
   const HChar * strBBAddr="bbAddrInfo-%p";
   const HChar * strCover="backCoverInfo-%p";
   HChar absfileBackAddr[512];
   HChar absfileBBAddr[512];
   HChar absfileCover[512];

   if (rep!=NULL) {
      if(VR_(strlen)(rep) >400){
         VR_(user_error)("too long output path\n");
      }

      vr_make_dir("--output-trace-rep", rep);
      VR_(sprintf)(absfileBackAddr, "%s/%s", rep, strBackAddr);
      VR_(sprintf)(absfileBBAddr,  "%s/%s", rep, strBBAddr);
      VR_(sprintf)(absfileCover,  "%s/%s", rep, strCover);
   } else {
      VR_(sprintf)(absfileBackAddr, "./%s", strBackAddr);
      VR_(sprintf)(absfileBBAddr,  "./%s", strBBAddr);
      VR_(sprintf)(absfileCover,  "./%s",  strCover);
   }
   vrTrace->cover_out = vr_output_open("--output-trace-rep", absfileCover,
                                       True, VR_OUTPUT_FORK_EMPTY);
   vrTrace->back_addr_out = vr_output_open("--output-trace-rep", absfileBackAddr,
                                           True, VR_OUTPUT_FORK_COPY);
   vrTrace->bb_addr_out = vr_output_open("--output-trace-rep", absfileBBAddr,
                                         True, VR_OUTPUT_FORK_COPY);
}

static UInt vr_freeTraceBack (Vr_Trace_Back* list) {
   UInt count=0;
   while (list != NULL) {
     count++;
     Vr_Trace_Back *next = list->next;
     VR_(free)(list);
     list = next;
  }
  return count;
}


void vr_trace_finalize(Vr_Trace* vrTrace){
   if(vrTrace->trace==NULL){
      return;
   }
   VR_(umsg)("vrTrace->trace hashmap repartition\n");

   UInt sumMax=0;
   UInt countTab[12];
   for( UInt countIndex=0 ; countIndex<12; countIndex++){
      countTab[countIndex]=0;
   }

   for(int i=0; i< HASH_TABLE_TRACE_SIZE; i++){
      UInt count=vr_freeTraceBack(vrTrace->trace[i]);
      if(count>10){
         countTab[11]++;
         sumMax+=count;
      }else{
         countTab[count]++;
      }
   }
   for( UInt countIndex=0 ; countIndex<11; countIndex++){
      if( countTab[countIndex]>0){
         VR_(printf)("\t#%u -> %u\n", countIndex, countTab[countIndex]);
      }
   }
   if(countTab[11]>0){
      VR_(printf)("\t>%u (avg %u)-> %u\n", (UInt)10, (UInt) ((double)sumMax / (double)countTab[11]) ,countTab[11]);
   }
   VR_(free)(vrTrace->trace);
   vrTrace->trace=NULL;
   vr_freeAddrList(vrTrace->back_addr_list);

   vr_output_close(vrTrace->cover_out);
   vr_output_close(vrTrace->back_addr_out);
   vr_output_close(vrTrace->bb_addr_out);
   vrTrace->cover_out=NULL;
   vrTrace->back_addr_out=NULL;
   vrTrace->bb_addr_out=NULL;
}



static void vr_trace_dump_and_clear_aux (Vr_Trace_Back* listTab[HASH_TABLE_TRACE_SIZE], Vr_Output* out, UInt indexCov) {
  Vr_Output* fd = out;
  const HChar* fname = vr_output_name(out);
  if (VR_(verbosity) >0){
     VR_(umsg)("Dumping backtrace exclusions list to `%s' [%u] ... ", fname, indexCov);
  }

  Vr_Trace_Back * cell;
  vr_output_printf(fd, "cover-%u\n", indexCov);
  for ( Int indexHash=0; indexHash< HASH_TABLE_TRACE_SIZE;indexHash++){
     for (cell = listTab[indexHash] ; cell != NULL ; cell = cell->next) {
        if(cell->counter!=0){
           vr_output_printf(fd,"[%lu] %d:%lu",cell->bbAddr,  cell->nbBack, cell->ip[0]);
           for( Int i=1; i<cell->nbBack; i++){
              vr_output_printf(fd,",%lu",cell->ip[i]);
           }
           vr_output_printf(fd,"\t%lu\t%lu\n", cell->counter, cell->indexFirst);
           cell->counter=0;
        }
        cell->indexFirst=0;
     }
  }
  if(VR_(verbosity) >0){
     VR_(umsg)("OK.\n");
  }
}

void vr_trace_dump_and_clear(Vr_Trace* vrTrace, UInt indexCov ){
   if(vrTrace->trace==NULL){
      return;
   }
   vr_trace_dump_and_clear_aux(vrTrace->trace, vrTrace->cover_out, indexCov);
   vrTrace->currentIndexFirst=0;
}

// Same as vr_trace_dump_and_clear without the dump (child of a fork)
void vr_trace_reset(Vr_Trace* vrTrace){
   if(vrTrace->trace==NULL){
      return;
   }
   for (Int indexHash=0; indexHash< HASH_TABLE_TRACE_SIZE; indexHash++){
      for (Vr_Trace_Back* cell = vrTrace->trace[indexHash] ; cell != NULL ; cell = cell->next) {
         cell->counter=0;
         cell->indexFirst=0;
      }
   }
   vrTrace->currentIndexFirst=0;
}

static inline HChar containFloatToC(Bool containFloat){
   if(containFloat){
      return 'F';
   }else{
      return 'I';
   }
}
static inline HChar containCmpToC(Bool containCmp){
   if(containCmp){
      return '?';
   }else{
      return '!';
   }
}


void vr_trace_set_debugdata_for_bbAddr(Vr_Trace* vrTrace, Addr bbAddr,
                                       const char* filename, int linenum,
                                       Bool containFloat, Bool containCmp){
   Vr_Output* fd = vrTrace->bb_addr_out;

   vr_output_printf(fd,"[%lu] %s\t%d\t%c\t%c\n", bbAddr, filename, linenum,
                containFloatToC(containFloat),
                containCmpToC(containCmp));
}


extern Int reduced_nb_below_main(Addr*ips, Int nb); //defined in vr_main.c

VG_REGPARM(0) void vr_trace_dyn_IRSB(HWord addrBB);
VG_REGPARM(0) void vr_trace_dyn_IRSB(HWord addrBB){
   Addr bbAddr=(Addr)addrBB;
   Addr ips[BACKTRACE_SIZE];
   Int nb=VG_(get_StackTrace)(VG_(get_running_tid)(),ips, BACKTRACE_SIZE,
                                 NULL, NULL,0);
   Int nbReduced=reduced_nb_below_main(ips, nb);

   vr_trace_inc(&(vr.traceBack), bbAddr, nbReduced, ips);
}


void vr_traceBackIRSB (IRSB* out,  Addr  addrBB){
   IRExpr** argv = mkIRExprVec_1 (mkIRExpr_HWord ((HWord)addrBB));
   IRDirty* di;
   di = unsafeIRDirty_0_N(1,
                          "vr_trace_dyn_IRSB",
                          VG_(fnptr_to_fnentry)( &vr_trace_dyn_IRSB ),
                          argv);

   addStmtToIRSB (out, IRStmt_Dirty (di));
}

