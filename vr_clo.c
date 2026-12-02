
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- This file contains code related command-line options.        ---*/
/*---                                                     vr_clo.c ---*/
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

#include "vr_clo.h"


void vr_env_clo_one_option (const HChar* env, const HChar *clo) {
  HChar* val = VR_(getenv)(env);
  if (val) {
    HChar tmp[256];
    VR_(snprintf)(tmp, 255, "%s=%s", clo, val);
    if (!vr_process_clo(tmp)) {
      VR_(umsg)("WARNING: unknown command-line option `%s'\n", tmp);
    }
  }
}


// Parsing of the options and of the environment variables: generated from
// the table of the options (vr_clo_table.py) by generateClo.py
#include "vr_gen_clo.h"

void vr_env_clo(void){
   vr_env_clo_table();
}

void vr_clo_defaults (void) {
  vr.backend = vr_verrou;
  vr.roundingMode = VR_NEAREST;
  vr.roundingModeNoInst = VR_NATIVE;
  vr.prandomUpdate= VR_PRANDOM_UPDATE_NONE;
  vr.prandomFixedInitialValue=-1.;
  vr.count = True;

  vr.float_conv=False;
  vr.unfused=False;
  vr.instrument_hard = VR_INSTR_ON;
  vr.instrument_soft = VR_INSTR_ON;
  vr.instrument_soft_back = VR_INSTR_ON;

  vr.instrument_soft_used = False;
  vr.instrument_soft_back_used =False;

  vr.verbose = False;

  vr.genExcludeBool = False;
  vr_initExcludeSet(&vr.exclude);
  vr_initExcludeSet(&vr.gen_exclude);

  vr.excludeDetect = True;
  vr.loadInterLibm = False;
  vr.excludePython = True;

  vr.genIncludeSource = False;
  vr.includeSource = NULL;
  vr.sourceActivated= False;
  vr.excludeSourceRead = NULL;
  vr.sourceExcludeActivated = False;

  vr.genBackTraceBool=False;
  vr.useBackTraceBool=False;
  vr.genBackTraceRep=NULL;
  vr.backExcludeFile=NULL;
  vr.backIgnoreSize=0;

  vr.genTrace=False;
  vr_initExcludeSet(&vr.includeTrace);
  vr_initExcludeSet(&vr.excludeTrace);
  vr_trace_init0(&(vr.traceBack));
  vr.traceType=VR_BB_COVER;

  vr.outputTraceRep = NULL;
  vr.outputIOMatchRep = NULL;
  vr.outputIOMatchFilePattern= NULL;
  vr.IOMatchFileDescriptor=1;//stdout

  int opIt;
  for(opIt=0 ; opIt<VR_OP ; opIt++){
    vr.instr_op[opIt]=False;
  }
  int vecIt;
  for(vecIt=0 ; vecIt<VR_VEC ; vecIt++){
    vr.instr_vec[vecIt]=True;
  }
  vr.instr_vec[VR_VEC_SCAL]=False;
#if defined(VGA_arm64)
  vr.instr_vec[VR_VEC_SCAL]=True;
#endif
  vr.instr_prec[VR_PREC_FLT]=True;
  vr.instr_prec[VR_PREC_DBL]=True;
  vr.instr_prec[VR_PREC_LDBL]=False;
  vr.instr_prec[VR_PREC_DBL_TO_FLT]=True;

  vr.firstSeed=(ULong)(-1);
  vr.seedForkReset=True;
  vr.seedPerThread=True;
  vr.mca_precision_double=53;
  vr.mca_precision_float=24;
  vr.mca_mode=MCAMODE_MCA;

  vr.checknan=True;
  vr.checkinf=True;

  vr.checkCancellation=False;
  vr.cc_threshold_float=18;
  vr.cc_threshold_double=40;

  vr.dumpCancellation=False;
  vr.cancellationSource=NULL;

  vr.useIOMatchCLR=False;
  vr.IOMatchCLRFileInput=-1;

  vr.checkDenorm=False;
  vr.ftz=False;
  vr.daz=False;
  vr.dumpDenormOut=False;
  vr.dumpDenormIn=False;
  vr.counterDenorm=False;

  vr.cancellationSource=NULL;
  vr.checkFloatMax=False;

#ifdef USE_VERROU_VPREC
  vr.vprec_conf.preset = (UInt)(-1);
  vr.vprec_conf.precision_binary32 = VPREC_PRECISION_BINARY32_DEFAULT;
  vr.vprec_conf.range_binary32 = VPREC_RANGE_BINARY32_DEFAULT;
  vr.vprec_conf.precision_binary64 = VPREC_PRECISION_BINARY64_DEFAULT;
  vr.vprec_conf.range_binary64 = VPREC_RANGE_BINARY64_DEFAULT;
  vr.vprec_conf.mode = VPREC_MODE_DEFAULT;
  vr.vprec_conf.err_mode =  vprec_err_mode_rel;
  vr.vprec_conf.max_abs_err_exponent = -DOUBLE_EXP_MIN;
  vr.vprec_conf.daz = False;
  vr.vprec_conf.ftz = False;
#endif
}


Bool vr_process_clo (const HChar *arg) {
  return vr_process_clo_table(arg);
}

void vr_print_usage (void) {
  VR_(printf)
    (
#include "vr_clo.txt"
);
}

void vr_print_debug_usage (void) {
  vr_print_usage();
}
