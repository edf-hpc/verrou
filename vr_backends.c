
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Initialization and end of the backends.                      ---*/
/*---                                               vr_backends.c  ---*/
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

/* The backends (verrou, mcaquad, vprec, checkcancellation,
   check_float_max, checkdenorm) are initialized and configured once, from
   the options (vr_post_clo_init). Their state is in vr_operators.c, with
   the operators which use it. */

#include "vr_main.h"
#include "vr_operators.h"
#include "vr_backends.h"

#ifdef USE_VERROU_VPREC
#include "interflop_valgrind_stdlib.h"
#endif

// Debug print of the operations (backends verrou and check_float_max)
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


void vr_backends_init (void) {
   //Verrou Backend Initilisation
   backend_verrou=interflop_verrou_init(&backend_verrou_context);
   backend_verrou_null=interflop_verrou_init(&backend_verrou_null_context);
   verrou_set_panic_handler(&VG_(tool_panic));

#ifdef PROFILING_EXACT
   verrou_init_profiling_exact();
#endif

   verrou_set_debug_print_op(&print_op);//Use only verrou backend is configured to use it

   VR_UMSG_CONF("Backend %s : %s\n", interflop_verrou_get_backend_name() , interflop_verrou_get_backend_version() );
   // configure options which change the speed or, for the vector random
   // generator, the results obtained with a given seed
   VR_UMSG_CONF("Backend verrou vector operators : %s\n", verrou_vector_operators_config());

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

   // Denormals: flush to zero (ftz) and denormals are zero (daz)
   vr_setDenormFlags(vr.roundingMode);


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
}

Bool vr_isDenormMode (enum vr_RoundingMode mode) {
   return mode==VR_FTZ || mode==VR_DAZ || mode==VR_DAZFTZ;
}

Bool vr_denormCheckRequested (void) {
   return vr.checkDenorm || vr.dumpDenormIn || vr.dumpDenormOut || vr.counterDenorm;
}

Bool vr_isCheckdenormMode (enum vr_RoundingMode mode) {
   return vr_isDenormMode(mode) || mode==VR_NEAREST || mode==VR_NATIVE;
}

void vr_setDenormFlags (enum vr_RoundingMode mode) {
   vr.ftz= (mode==VR_FTZ || mode==VR_DAZFTZ);
   vr.daz= (mode==VR_DAZ || mode==VR_DAZFTZ);
}

void vr_backends_print_selected (void) {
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
}

void vr_backends_finalize (void) {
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
}
