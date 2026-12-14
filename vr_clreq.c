
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- This file contains code related to client requests handling. ---*/
/*---                                                   vr_clreq.c ---*/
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
#include "vr_clreq.h"

#include "pub_tool_transtab.h"       // VG_(discard_translations_safely)
// * Start-stop instrumentation

//#include "../coregrind/pub_core_threadstate.h"
extern Bool VG_(is_valid_tid) ( ThreadId tid );
//redefinition as workaround to avoid check of coregrind/pub_core_ include 

//#ifdef PROFILING_EXACT
#include "interflop_backends/interflop_verrou/interflop_verrou.h"
//#endif
#include "interflop_backends/backend_checkdenorm/interflop_checkdenorm.h"

void vr_set_instrument_state (const HChar* reason, Vr_Instr state, Bool isHard) {
   if(isHard){
      if (vr.instrument_hard == state) {
         if(vr.verbose){
            VR_(message)(VR_DebugMsg,"%s: instrumentation already %s\n",
                         reason, (state==VR_INSTR_ON) ? "ON" : "OFF");
         }
         return;
      }

      vr.instrument_hard = state;

      VG_(discard_translations_safely)( (Addr)0x1000, ~(SizeT)0xfff, "verrou");
      vr_clean_cache();

      if(vr.instrument_soft_used){
         if(vr.instrument_hard && vr.instrument_soft){
            vr.instrument_soft_used=False;
         }
      }

      if(vr.verbose){
         VR_(message)(VR_DebugMsg, "%s: instrumentation switched %s\n",
                      reason, (state==VR_INSTR_ON) ? "ON" : "OFF");
      }
   }else{//soft
      if(vr.instrument_soft_used==False && vr.instrument_hard==VR_INSTR_ON ){
         VG_(discard_translations_safely)( (Addr)0x1000, ~(SizeT)0xfff, "verrou");
      }

      vr.instrument_soft_used= True;
      if (vr.instrument_soft == state) {
         if(vr.verbose){
            VR_(message)(VR_DebugMsg,"%s: instrumentation (soft) already %s\n",
                         reason, (state==VR_INSTR_ON) ? "ON" : "OFF");
         }
         return;
      }
      vr.instrument_soft = state;
      vr_clean_cache();

      if(vr.verbose){
         VR_(message)(VR_DebugMsg, "%s: instrumentation (soft) switched %s\n",
                      reason, (state==VR_INSTR_ON) ? "ON" : "OFF");
      }
   }
}


// The verrou and checkdenorm backends are both initialized at the start: the
// rounding mode switches from one to the other (ftz, daz and dazftz select
// checkdenorm, the other modes verrou). mcaquad and vprec do not use the
// rounding mode.
void vr_set_rounding_mode(const char* modeStr){
   enum vr_RoundingMode mode= verrou_rounding_mode_enum(modeStr);
   const Bool denormMode= (mode==VR_FTZ || mode==VR_DAZ || mode==VR_DAZFTZ);
   // denormals detected or counted: checkdenorm is kept, without rounding perturbation
   const Bool denormCheck= vr.checkDenorm || vr.dumpDenormIn || vr.dumpDenormOut || vr.counterDenorm;
   const vr_backend_name_t backend= (denormMode || denormCheck) ? vr_checkdenorm : vr_verrou;

   if(mode==VR_ENUM_SIZE){
      VR_(umsg)("Invalid mode %s\n", modeStr);
   }else if(vr.backend!=vr_verrou && vr.backend!=vr_checkdenorm){
      VR_(umsg)("Rounding mode %s ignored: the rounding mode can only be changed with the verrou and checkdenorm backends\n", modeStr);
   }else if(backend==vr_checkdenorm && !denormMode && !(mode==VR_NEAREST || mode==VR_NATIVE)){
      VR_(umsg)("Rounding mode %s not available with the detection of denormals (only nearest, native, ftz, daz and dazftz)\n", modeStr);
   }else if(backend==vr_checkdenorm && vr.checkFloatMax){
      VR_(umsg)("Rounding mode %s not available with --check-max-float\n", modeStr);
   }else if(denormMode && vr.loadInterLibm){
      VR_(umsg)("Rounding mode %s not available with --libm=instrumented\n", modeStr);
   }else if(mode==VR_RANDOM_INSTR && !vr_randomInstrAvailableFor(backend)){
      VR_(umsg)("Rounding mode %s not available in this configuration\n", modeStr);
   }else{
      if(mode!=vr.roundingMode || backend!=vr.backend){
         vr.roundingMode=mode;
         vr.backend=backend;
         vr.ftz= (mode==VR_FTZ || mode==VR_DAZFTZ);
         vr.daz= (mode==VR_DAZ || mode==VR_DAZFTZ);
         checkdenorm_set_ftz_daz(vr.ftz, vr.daz);
         verrou_set_rounding_mode(mode);
         // the operators called by the translations depend on the backend and the rounding mode
         VG_(discard_translations_safely)( (Addr)0x1000, ~(SizeT)0xfff, "verrou");
         if(vr.verbose){
            VR_(umsg)("New rounding mode: %s (backend %s)\n", modeStr, backend==vr_verrou ? "verrou" : "checkdenorm");
         }
      }else{
         if(vr.verbose){
            VR_(umsg)("Keep rounding mode: %s\n", modeStr);
         }
      }
   }
}

// * Enter/leave deterministic section

static void vr_deterministic_section_name (unsigned int level,
                                           HChar * name,
                                           unsigned int len)
{
  Addr ips[8];
  const HChar* fnname;
  const HChar* filename;
  UInt  linenum;
  Addr  addr;
  DiEpoch de = VG_(current_DiEpoch)();

  Int n_ips=VG_(get_StackTrace)(VG_(get_running_tid)(),
                                ips, 8,
                                NULL, NULL,
                                0);
  if(level< n_ips){
     addr = ips[level];
     VG_(get_fnname)(de, addr, &fnname);

     VG_(get_filename_linenum)(de,
                               addr,
                               &filename,
                               NULL,
                               &linenum);
     VR_(snprintf)(name, len,
                   "%s (%s:%u)", fnname, filename, linenum);
  }else{
     VR_(user_error)("invalid level for vr_deterministic_section_name");

  }
}

static ULong vr_deterministic_section_hash (HChar const*const name)
{
  ULong hash = VR_(getpid)();
  int i = 0;
  while (name[i] != 0) {
    hash += i * name[i];
    ++i;
  }
  return hash;
}

static void vr_start_deterministic_section (unsigned int level) {
  HChar name[256];
  ULong hash;

  vr_deterministic_section_name (level, name, 256);

  hash = vr_deterministic_section_hash (name);
  verrou_seed_save_state ();
  verrou_set_seed (hash);
#ifdef USE_VERROU_QUADMATH
  mcaquad_set_seed (hash);
#endif
  VR_(message)(VR_DebugMsg, "Entering deterministic section %llu: %s\n",
               hash, name);
}

static void vr_stop_deterministic_section (unsigned int level) {
  HChar name[256];
  vr_deterministic_section_name (level, name, 256);

  VR_(message)(VR_DebugMsg, "Leaving deterministic section: %s\n",
               name);
  verrou_seed_restore_state ();
#ifdef USE_VERROU_QUADMATH
  mcaquad_set_random_seed ();
#endif
}

#ifdef PROFILING_EXACT
static void vr_print_profiling_exact(void){
  unsigned int num;
  unsigned int numExact;
  verrou_get_profiling_exact(&num,&numExact);
  VR_(umsg)("%s #total: %u #exact: %u\n","Profiling exact", num, numExact);
  }
#endif

void vr_print_denorm_counter(void){
   if(vr.backend==vr_checkdenorm){
      checkdenorm_print_counter(&VR_(umsg));
   }else{
      if(vr.verbose){
         VR_(umsg)("PRINT_COUNT_DENORM client request needs --count-denorm=yes\n");
      }
   }
}
void vr_reset_denorm_counter(void){
   if(vr.backend==vr_checkdenorm){
      checkdenorm_reset_counter();
   }else{
      if(vr.verbose){
         VR_(umsg)("RESET_COUNT_DENORM client request needs --count-denorm=yes\n");
      }
   }
}


// * Handle client requests

// ** GDB monitor commands

static void printIpDescGdb(UInt n, DiEpoch ep, Addr ip, void* uu_opaque) {
   InlIPCursor *iipc = VG_(new_IIPC)(ep, ip);
   do {
      const HChar *buf = VG_(describe_IP)(ep, ip, iipc);
      VG_(gdb_printf)( "\t%s\n", buf);
   } while (VG_(next_IIPC)(iipc));
   VG_(delete_IIPC)(iipc);
}



static void vr_handle_monitor_instrumentation_print (void) {
  VG_(gdb_printf)("instrumentation status:\n");
  VG_(gdb_printf)("\tsoft: %s\n", (vr.instrument_soft==VR_INSTR_ON) ? "ON" : "OFF");
  VG_(gdb_printf)("\thard: %s\n", (vr.instrument_hard==VR_INSTR_ON) ? "ON" : "OFF");
}

static Bool vr_handle_monitor_verbose (HChar ** ssaveptr) {
  HChar * arg = VR_(strtok_r)(0, " ", ssaveptr);

  if (!arg) { /* no argument */
     return False;
  }

  switch (VG_(keyword_id) ("on off", arg, kwd_report_duplicated_matches)) {
  case -2: /* multiple matches */
    return True;
  case -1: /* not found */
    return False;
  case 0:/* on */
     vr.verbose=True;
     return True;
  case 1: /* off */
     vr.verbose=False;
     return True;
  }
  return False;
}

static Bool vr_handle_monitor_instrumentation (HChar ** ssaveptr) {
  HChar * arg = VR_(strtok_r)(0, " ", ssaveptr);

  if (!arg) { /* no argument */
    vr_handle_monitor_instrumentation_print();
    return True;
  }

  Vr_Instr instrStatus= VR_INSTR;
  switch (VG_(keyword_id) ("on start off stop", arg, kwd_report_duplicated_matches)) {
  case -2: /* multiple matches */
    return True;
  case -1: /* not found */
    return False;
  case 0:/* on */
  case 1:
     instrStatus=VR_INSTR_ON;
     break;
  case 2: /* off */
  case 3:
     instrStatus=VR_INSTR_OFF;
     break;
  }

  if(instrStatus!= VR_INSTR){
     HChar * subarg = VR_(strtok_r)(0, " ", ssaveptr);
     Bool isHard=True;
     if(subarg!=NULL){
        switch (VG_(keyword_id) ("hard soft", subarg, kwd_report_duplicated_matches)) {
        case -2: /* multiple matches */
           return True;
        case -1: /* not found */
           return False;
        case 0:
           isHard=True;
           break;
        case 1:
           isHard=False;
           break;
        }
     }
     vr_set_instrument_state("Monitor", instrStatus, isHard);
     vr_handle_monitor_instrumentation_print();
     return True;
  }
  return False;
}

static Bool vr_handle_monitor_status (HChar ** ssaveptr) {
   HChar* arg = VR_(strtok_r) (0, " ", ssaveptr);
   if (arg && (VR_(strcmp)(arg, "back") == 0)) {
      unsigned int tid;
      for(tid = 1; tid < VG_N_THREADS; tid++){
         if( ! VG_(is_valid_tid) (tid )){
            continue;
         }
         VG_(gdb_printf)("Thread tid: %u\n",tid);
         static const UInt max_ips=40;
         Addr ips[max_ips];
         UInt n_ips
            = VG_(get_StackTrace)(tid, ips, max_ips,
                                  NULL/*array to dump SP values in*/,
                                  NULL/*array to dump FP values in*/,
                                  0/*first_ip_delta*/);
         VG_(apply_StackTrace)( printIpDescGdb, NULL, VG_(current_DiEpoch)(), ips, n_ips );
         VG_(gdb_printf)("\n");
      }
      return True;
   }
   if (arg && (VR_(strcmp)(arg, "instrumentation") == 0)) {
      vr_handle_monitor_instrumentation_print ();
      return True;
   }

   VG_(gdb_printf)("status invalid key %s\n", arg);
   return False;
}

static Bool vr_handle_monitor_rounding (HChar ** ssaveptr) {
   HChar* arg = VR_(strtok_r) (0, " ", ssaveptr);
   if (arg == NULL) {
      VG_(gdb_printf)("rounding needs a rounding mode\n");
      return False;
   }
   vr_set_rounding_mode((char const*const)arg);
   return True;
}

static Bool vr_handle_monitor_help (void) {
  VG_(gdb_printf)("\n");
  VG_(gdb_printf)("verrou monitor commands:\n");
  VG_(gdb_printf)("  help                     : print this help\n");
  VG_(gdb_printf)("  display_counter          : print instruction counters\n");
  VG_(gdb_printf)("  reset_counter            : reset instruction counters\n");
  VG_(gdb_printf)("  rounding ROUNDING_MODE   : switch to ROUNDING_MODE\n");
  VG_(gdb_printf)("  instrumentation [on|start|off|stop] [hard|soft] : set instrumentation state\n");
  VG_(gdb_printf)("  status back              : print backtrace foreach tread\n");
  VG_(gdb_printf)("  status instrumentation   : print instrumentation status\n");
  VG_(gdb_printf)("  verbose on|off           : set verbose status\n");

  VG_(gdb_printf)("\n");
  return True;
}

static Bool vr_handle_monitor_command (HChar * req) {
    HChar * wcmd;
    HChar s[VR_(strlen)(req) + 1];
    HChar *ssaveptr;

    VR_(strcpy)(s, req);

    wcmd = VR_(strtok_r)(s, " ", &ssaveptr);
    switch (VG_(keyword_id) ("help instrumentation display_counter reset_counter status rounding verbose",
                             wcmd, kwd_report_duplicated_matches)) {
    case -2: /* multiple matches */
      return True;
    case -1: /* not found */
      return False;
    case 0: /* help */
      return vr_handle_monitor_help ();
    case 1: /* instrumentation */
      return vr_handle_monitor_instrumentation (&ssaveptr);
    case 2: /* display_counter */
      vr_ppOpCount();
      return True;
    case 3: /* reset_counter */
      vr_resetCount();
      return True;
    case 4: /* status */
       return vr_handle_monitor_status (&ssaveptr);
    case 5:
       return vr_handle_monitor_rounding (&ssaveptr);
    case 6:
       return vr_handle_monitor_verbose (&ssaveptr);
    }
    return False;
}

static Bool vr_isInstrumentedClr(Vr_Prec prec){
   Bool res=(vr.instrument_hard && vr.instrument_soft) && vr.instr_prec[prec];
   if((vr.genBackTraceBool || vr.useBackTraceBool) && res){
      vr_backtrace_dyn_BB();
   }
   return res && vr.instrument_soft_back;
}
// ** Client requests entry point

Bool vr_handle_client_request (ThreadId tid, UWord *args, UWord *ret) {
  if (!VG_IS_TOOL_USERREQ('V','R', args[0])
      && VG_USERREQ__GDB_MONITOR_COMMAND != args[0])
    return False;

  // 0 for the requests without value and for the unknown ones (requests of a
  // newer verrou.h): VERROU_GET_API_VERSION relies on it
  *ret = 0;
  switch (args[0]) {
  case VR_USERREQ__START_INSTRUMENTATION:
     vr_set_instrument_state ("Client Request", True, True);
    *ret = 0; /* meaningless */
    break;
  case VR_USERREQ__STOP_INSTRUMENTATION:
     vr_set_instrument_state ("Client Request", False, True);
    *ret = 0; /* meaningless */
    break;
  case VR_USERREQ__START_SOFT_INSTRUMENTATION:
     vr_set_instrument_state ("Client Request", True, False);
     *ret = 0; /* meaningless */
     break;
  case VR_USERREQ__STOP_SOFT_INSTRUMENTATION:
     vr_set_instrument_state ("Client Request", False, False);
     *ret = 0; /* meaningless */
     break;
  case VR_USERREQ__START_DETERMINISTIC:
    vr_start_deterministic_section (args[1]);
    *ret = 0; /* meaningless */
    break;
  case VR_USERREQ__STOP_DETERMINISTIC:
    vr_stop_deterministic_section (args[1]);
    *ret = 0; /* meaningless */
    break;
  case VR_USERREQ__DISPLAY_COUNTERS:
    vr_ppOpCount();
    *ret = 0; /* meaningless */
    break;
  case VR_USERREQ__DUMP_COVER:
    *ret=vr_dumpCov();
    break;
  case VR_USERREQ__PRINT_PROFILING_EXACT:
#ifdef PROFILING_EXACT
    vr_print_profiling_exact();
    verrou_init_profiling_exact();
#else
    VR_(umsg)("Warning : verrou need to be compiled with --enable-verrou-profiling-exact to use the client request VERROU_PRINT_PROFILING_EXACT;\n");
#endif
      *ret=0;
      break;
  case VR_USERREQ__COUNT_FP_INSTRUMENTED:
     *ret=(UWord)vr_count_fp_instrumented();
     break;
  case VR_USERREQ__COUNT_FP_NOT_INSTRUMENTED:
     *ret=(UWord)vr_count_fp_not_instrumented();
     break;
  case VG_USERREQ__GDB_MONITOR_COMMAND:
    if (vr_handle_monitor_command((HChar*)args[1])) {
      *ret = 1;
      return True;
    } else {
      *ret = 0;
      return False;
    }
    break;
  case VR_USERREQ__SET_SEED:
    VR_(umsg)("New seed : %llu\n", (ULong)args[1]);
    // seed of the process, and of all the threads by their rank
    if(vr_seed_set(args[1])){ // random_instr: the seed is used during the instrumentation
       VG_(discard_translations_safely)( (Addr)0x1000, ~(SizeT)0xfff, "verrou");
    }
    *ret = 0; /* meaningless */
    break;

  case VR_USERREQ__PRANDOM_UPDATE:
    verrou_updatep_prandom();
    if(vr.verbose){
      if(   (vr.roundingMode==VR_PRANDOM)||(vr.roundingMode==VR_PRANDOM_DET) ||(vr.roundingMode==VR_PRANDOM_COMDET)){
	VR_(umsg)("\tPRANDOM_UPDATE: pvalue=%f\n", verrou_prandom_pvalue());
      }
    }
    break;
  case VR_USERREQ__PRANDOM_UPDATE_VALUE:
    {
      double value=VR_(strtod)((char*)args[1],NULL);
      verrou_updatep_prandom_double(value);
    }
    if(vr.verbose){
      if(   (vr.roundingMode==VR_PRANDOM)||(vr.roundingMode==VR_PRANDOM_DET) ||(vr.roundingMode==VR_PRANDOM_COMDET)){
	VR_(umsg)("\tPRANDOM_UPDATE_VALUE: pvalue=%f\n", verrou_prandom_pvalue());
      }
    }
    break;
  case VR_USERREQ__GET_ROUNDING:
     *ret=(UWord)vr.roundingMode;
     break;
  case VR_USERREQ__GET_LIBM_ROUNDING:
     *ret=(UWord)vr.roundingMode;
     break;
  case VR_USERREQ__GET_LIBM_ROUNDING_NO_INST:
     *ret=(UWord)vr.roundingModeNoInst;
     break;

  case VR_USERREQ__NAN_DETECTED:
     vr_handle_NaN();
     break;

  case VR_USERREQ__INF_DETECTED:
     vr_handle_Inf();
     break;
  case VR_USERREQ__IS_INSTRUMENTED_FLOAT:
     *ret=(UWord)(vr_isInstrumentedClr(VR_PREC_FLT));
    break;
  case VR_USERREQ__IS_INSTRUMENTED_DOUBLE:
    *ret=(UWord)(vr_isInstrumentedClr(VR_PREC_DBL));
    break;
  case VR_USERREQ__IS_INSTRUMENTED_LDOUBLE:
    *ret=(UWord)(vr_isInstrumentedClr(VR_PREC_LDBL));
    break;
  case VR_USERREQ__COUNT_OP:
    *ret=(UWord)( (Bool)(vr.count) );
    break;
  case VR_USERREQ__GENERATE_EXCLUDE_SOURCE:
    vr_generate_exclude_source((const char*)args[1], *(int*)args[2], (const char*)args[3], (const char*)args[4] );
     break;
  case VR_USERREQ__IS_INSTRUMENTED_EXCLUDE_SOURCE:
    *ret=(UWord)( (Bool)(vr_clrIsInstrumented((const char*)args[1], *(int*)args[2], (const char*)args[3],(const char*)args[4] )));
     break;
  case VR_USERREQ__REGISTER_CACHE:
     vr_register_cache((unsigned int*) args[1], (unsigned int)args[2]);
     break;
  case VR_USERREQ__GET_SEED:
    *ret = verrou_get_seed();
    break;
  case VR_USERREQ__REGISTER_CACHE_SEED:
     vr_register_cache_seed((unsigned int*) args[1]);
     break;
  case VR_USERREQ__FLOAT_CONV:
    *ret=(UWord)( vr.float_conv );
    break;
  case VR_USERREQ__PRINT_COUNT_DENORM:
     vr_print_denorm_counter();
     break;
  case VR_USERREQ__RESET_COUNT_DENORM:
     vr_reset_denorm_counter();
     break;
  case VR_USERREQ__SET_ROUNDING_MODE:
     vr_set_rounding_mode((char const*const)args[1]);
     break;
  case VR_USERREQ__GET_API_VERSION:
     *ret = VERROU_API_VERSION;
     break;
  }
  return True;
}
