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
#include "vr_operators.h"
#include "vr_instrument.h"
#include "float.h"
#include "pub_tool_seqmatch.h"

#ifdef USE_VERROU_VPREC
#include "interflop_valgrind_stdlib.h"
#endif

//#include "coregrind/pub_core_transtab.h"
#include "pub_tool_transtab.h"
extern Bool  VG_(ok_to_discard_translations);

//#include "coregrind/pub_core_libcfile.h"
#include "pub_tool_libcfile.h"
extern Bool VG_(resolve_filename) ( Int fd, const HChar** buf );

#include "vr_exclude_back.h"
#include "vr_trace_back.h"

Vr_State vr;









VgFile * vr_outCancellationFile;
VgFile * vr_outDenormFile;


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
