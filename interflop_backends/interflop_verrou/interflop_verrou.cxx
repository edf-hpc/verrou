
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Interface for floating-point operations overloading.         ---*/
/*---                                         interflop_verrou.cxx ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2014-2021 EDF
     F. Févotte     <francois.fevotte@edf.fr>
     B. Lathuilière <bruno.lathuiliere@edf.fr>

   This program is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public License as
   published by the Free Software Foundation; either version 3 of the
   License, or (at your option) any later version.

   This program is distributed in the hope that it will be useful, but
   WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU Lesser General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA
   02111-1307, USA.

   The GNU Lesser General Public License is contained in the file COPYING.
*/


#include "interflop_verrou.h"
#include "vr_nextUlp.hxx"
#include "vr_isNan.hxx"
#include "vr_fma.hxx"
#include <stddef.h>
//extern "C" {
#include "vr_rand.h"
//}




#include "vr_roundingOp.hxx"
#include "vr_op.hxx"


// * Global variables & parameters
int CHECK_C  = 0;
vr_RoundingMode DEFAULTROUNDINGMODE;
vr_RoundingMode ROUNDINGMODE;
unsigned int vr_seed;

#ifdef PROFILING_EXACT
unsigned int vr_NumOp;
unsigned int vr_NumExactOp;
#endif

void (*vr_panicHandler)(const char*)=NULL;
void (*vr_nanHandler)()=NULL;
void (*vr_infHandler)()=NULL;


void verrou_init_profiling_exact(void){
#ifdef PROFILING_EXACT
  vr_NumOp=0;
  vr_NumExactOp=0;
#endif
}

void verrou_get_profiling_exact(unsigned int* num, unsigned int* numExact){
#ifdef PROFILING_EXACT
  *num=vr_NumOp;
  *numExact=vr_NumExactOp;
#endif
}




void verrou_set_panic_handler(void (*panicHandler)(const char*)){
  vr_panicHandler=panicHandler;
}

void verrou_set_nan_handler(void (*nanHandler)()){
  vr_nanHandler=nanHandler;
}

void verrou_set_inf_handler(void (*infHandler)()){
  vr_infHandler=infHandler;
}

void (*vr_debug_print_op)(int,const char*, const double*, const double*)=NULL;
void verrou_set_debug_print_op(void (*printOpHandler)(int nbArg,const char*name, const double* args,const double* res)){
  vr_debug_print_op=printOpHandler;
};


// * Operation implementation
const char*  verrou_rounding_mode_name (enum vr_RoundingMode mode) {
  switch (mode) {
  case VR_NEAREST:
    return "NEAREST";
  case VR_UPWARD:
    return "UPWARD";
  case VR_DOWNWARD:
    return "DOWNWARD";
  case VR_ZERO:
    return "TOWARD_ZERO";
  case VR_AWAY_ZERO:
    return "AWAY_ZERO";
  case VR_RANDOM:
    return "RANDOM";
  case VR_RANDOM_DET:
    return "RANDOM_DET";
  case VR_RANDOM_COMDET:
    return "RANDOM_COMDET";
  case VR_RANDOM_SCOMDET:
    return "RANDOM_SCOMDET";
  case VR_SR_MONOTONIC:
    return "SR_MONOTONIC";
  case VR_SR_SMONOTONIC:
    return "SR_SMONOTONIC";
  case VR_NEARNESS:
    return "NEARNESS";
  case VR_NEARNESS_DET:
    return "NEARNESS_DET";
  case VR_NEARNESS_COMDET:
    return "NEARNESS_COMDET";
  case VR_NEARNESS_SCOMDET:
    return "NEARNESS_SCOMDET";
  case VR_PRANDOM:
    return "PRANDOM";
  case VR_PRANDOM_DET:
    return "PRANDOM_DET";
  case VR_PRANDOM_COMDET:
    return "PRANDOM_COMDET";
  case VR_FARTHEST:
    return "FARTHEST";
  case VR_FLOAT:
    return "FLOAT";
  case VR_NATIVE:
    return "NATIVE";
  case VR_FTZ:
    return "FTZ";
  case VR_DAZ:
    return "DAZ";
  case VR_DAZFTZ:
    return "DAZ/FTZ";
  case VR_RANDOM_INSTR:
    return "RANDOM_INSTR";
  case VR_ENUM_SIZE:
    break;
  }

  return "undefined";
}


// comparison ignoring the case of roundingStr (ASCII, no libc in the Valgrind
// tool) with a name in capitals
static bool verrou_rounding_name_equal(char const*const roundingStr, const char* name){
  for(int j=0;  ; j++){
    char c=roundingStr[j];
    if(c>='a' && c<='z'){
      c=(char)(c-'a'+'A');
    }
    if(c != name[j]){
      return false;
    }
    if(c==0){
      return true;
    }
  }
}

// roundingStr : display name (UPWARD) or --rounding-mode= name (upward), the
// case ignored. The --rounding-mode= names which differ from the display names
// are listed below (not the deprecated average* names).
enum vr_RoundingMode verrou_rounding_mode_enum(char const*const roundingStr){
  for(int i=0 ; i< (int)VR_ENUM_SIZE; i++){
    if(verrou_rounding_name_equal(roundingStr, verrou_rounding_mode_name((enum vr_RoundingMode)i))){
      return (enum vr_RoundingMode)i;
    }
  }
  static const struct { const char* name; enum vr_RoundingMode mode; } aliases[]={
    {"DAZFTZ", VR_DAZFTZ},
  };
  for(unsigned i=0 ; i< sizeof(aliases)/sizeof(aliases[0]); i++){
    if(verrou_rounding_name_equal(roundingStr, aliases[i].name)){
      return aliases[i].mode;
    }
  }
  return (enum vr_RoundingMode)VR_ENUM_SIZE;
};


// * C interface
void IFV_FCTNAME(configure)(vr_RoundingMode mode,void* context) {
  ROUNDINGMODE=mode;
}

void IFV_FCTNAME(finalize)(void* context){
}

const char* IFV_FCTNAME(get_backend_name)() {
  return "verrou";
}

const char* IFV_FCTNAME(get_backend_version)() {
  return "1.x-dev";
}

void verrou_set_seed (unsigned int seed) {
  vr_rand_setSeed (&vr_rand, seed);
}

unsigned int verrou_get_seed (void) {
  return vr_rand_getSeed (&vr_rand);
}

// same conditions as the inclusion of vr_simd_op.hxx
const char* verrou_vector_operators_config (void) {
#if defined(VERROU_SIMD) && defined(USE_VERROU_FMA)
#ifdef VERROU_VECTOR_RNG
  return "simd, vector random generator";
#else
  return "simd";
#endif
#else
  return "loop over the scalar operators";
#endif
}

void verrou_set_rounding_mode ( vr_RoundingMode mode) {
  ROUNDINGMODE=mode;
}


void verrou_seed_save_state (void) {
  vr_rand_copy_state(&vr_rand, &vr_rand_save);
}

void verrou_seed_restore_state (void) {
  vr_rand_copy_state(&vr_rand_save, &vr_rand);
}

unsigned int verrou_rand_state_size (void) {
  return sizeof(Vr_Rand);
}

void verrou_rand_state_save (void* state) {
  vr_rand_copy_state(&vr_rand, (Vr_Rand*)state);
}

// seed_ (deterministic modes) and p (prandom) stay those of the process
void verrou_rand_state_restore (const void* state) {
  const uint64_t seed = vr_rand.seed_;
  const double p = vr_rand.p;
  vr_rand_copy_state((const Vr_Rand*)state, &vr_rand);
  vr_rand.seed_ = seed;
  vr_rand.p = p;
}

// only the generators: seed_ (deterministic modes) and p (prandom) kept
void verrou_set_thread_seed (unsigned long long seed) {
  vr_rand.count_ = 0;
  tinymt64_init(&(vr_rand.gen_), seed);
#ifdef USE_XOSHIRO
  init_xoshiro128_state(vr_rand.rng128_, seed);
  init_xoroshiro128_state(vr_rand.rng128r_, seed);
  init_xoshiro256_state(vr_rand.rng256_, seed);
#endif
  vr_rand.current_ = vr_rand_next (&vr_rand);
#ifdef VERROU_VECTOR_RNG
  vr_rand_setSeed_vector(&vr_rand, seed);
#endif
}

void verrou_updatep_prandom (void) {
  const double p=tinymt64_generate_double(&(vr_rand.gen_) );
  vr_rand.p=p;
}

void verrou_updatep_prandom_double (double p) {
  vr_rand.p=p;
}

double verrou_prandom_pvalue (void) {
  return vr_rand.p;
}


#if defined(VERROU_SIMD) && defined(USE_VERROU_FMA)
#include "vr_simd_op.hxx"
#endif
#include "interflop_verrou_flop_impl.hxx"


struct interflop_backend_interface_t IFV_FCTNAME(init)(void ** context){
  struct interflop_backend_interface_t config=interflop_backend_empty_interface;

  config.interflop_add_float = & IFV_FCTNAME(add_float);
  config.interflop_sub_float = & IFV_FCTNAME(sub_float);
  config.interflop_mul_float = & IFV_FCTNAME(mul_float);
  config.interflop_div_float = & IFV_FCTNAME(div_float);

  config.interflop_add_double = & IFV_FCTNAME(add_double);
  config.interflop_sub_double = & IFV_FCTNAME(sub_double);
  config.interflop_mul_double = & IFV_FCTNAME(mul_double);
  config.interflop_div_double = & IFV_FCTNAME(div_double);

#ifdef USE_VERROU_SQRT
  config.interflop_sqrt_float = & IFV_FCTNAME(sqrt_float);
  config.interflop_sqrt_double = & IFV_FCTNAME(sqrt_double);
#endif

  config.interflop_cast_double_to_float=& IFV_FCTNAME(cast_double_to_float);

  config.interflop_madd_float  = & IFV_FCTNAME(madd_float);
  config.interflop_madd_double = & IFV_FCTNAME(madd_double);

  config.interflop_finalize = & IFV_FCTNAME(finalize);

  return config;
}


//#ifdef INTERFLOP_DYN_INTERFACE_ENABLED
#ifndef INTERFLOP_STATIC_INTERFACE_ENABLED

#include <argp.h>
#include <string.h>
#include <strings.h>
#include <iostream>
#include <sys/time.h>
#include <unistd.h>

typedef struct verrou_conf{
  vr_RoundingMode mode;
  unsigned int seed;
} verrou_conf_t;

typedef enum {
  KEY_ROUNDING_MODE,
  KEY_SEED
} key_args;

static const char key_rounding_mode_str[] = "rounding-mode";
static const char key_seed_str[] = "seed";


static struct argp_option options[] = {
  {key_rounding_mode_str, KEY_ROUNDING_MODE, "ROUNDING MODE", 0,
   "select rounding mode among {nearest, upward, downward, toward_zero, random, random_det, random_comdet, random_scomdet, sr_monotonic, sr_smonotonic, nearness, nearness_det, nearness_comdet, nearness_scomdet, prandom, prandom_det, prandom_comdet, farthest,float,native,ftz}", 0},
  {key_seed_str, KEY_SEED, "SEED", 0, "fix the random generator seed", 0},
  {0}};


static error_t parse_opt(int key, char *arg, struct argp_state *state) {
  verrou_conf_t *conf = (verrou_conf_t *)state->input;

  switch (key) {
  case KEY_ROUNDING_MODE:
    if (strcasecmp("nearest", arg) == 0) {
      conf->mode=VR_NEAREST;
    } else if (strcasecmp("upward", arg) == 0) {
      conf->mode=VR_UPWARD;
    } else if (strcasecmp("downward", arg) == 0) {
      conf->mode=VR_DOWNWARD;
    } else if (strcasecmp("toward_zero", arg) == 0) {
      conf->mode=VR_ZERO;
    } else if (strcasecmp("away_zero", arg) == 0) {
      conf->mode=VR_AWAY_ZERO;
    } else if (strcasecmp("random", arg) == 0) {
      conf->mode=VR_RANDOM;
    } else if (strcasecmp("random_det", arg) == 0) {
      conf->mode=VR_RANDOM_DET;
    } else if (strcasecmp("random_comdet", arg) == 0) {
      conf->mode=VR_RANDOM_COMDET;
    } else if (strcasecmp("random_scomdet", arg) == 0) {
      conf->mode=VR_RANDOM_SCOMDET;
    } else if (strcasecmp("sr_monotonic", arg) == 0) {
      conf->mode=VR_SR_MONOTONIC;
    } else if (strcasecmp("sr_smonotonic", arg) == 0) {
      conf->mode=VR_SR_SMONOTONIC;
    } else if (strcasecmp("nearness", arg) == 0) {
      conf->mode=VR_NEARNESS;
    } else if (strcasecmp("nearness_det", arg) == 0) {
      conf->mode=VR_NEARNESS_DET;
    } else if (strcasecmp("nearness_comdet", arg) == 0) {
      conf->mode=VR_NEARNESS_COMDET;
    } else if (strcasecmp("nearness_scomdet", arg) == 0) {
      conf->mode=VR_NEARNESS_SCOMDET;
    } else if (strcasecmp("prandom", arg) == 0) {
      conf->mode=VR_PRANDOM;
    } else if (strcasecmp("prandom_det", arg) == 0) {
      conf->mode=VR_PRANDOM_DET;
    } else if (strcasecmp("prandom_comdet", arg) == 0) {
      conf->mode=VR_PRANDOM_COMDET;
    } else if (strcasecmp("farthest", arg) == 0) {
      conf->mode=VR_FARTHEST;
    } else if (strcasecmp("float", arg) == 0) {
      conf->mode=VR_FLOAT;
    } else if (strcasecmp("native", arg) == 0) {
      conf->mode=VR_NATIVE;
    } else if (strcasecmp("ftz", arg) == 0) {
      conf->mode=VR_FTZ;
    } else {
      std::cerr << key_rounding_mode_str <<" invalid value provided, must be one of: "
		<<" nearest, upward, downward, toward_zero, random, random_det, random_comdet,nearness, nearness_det, nearness_comdet,farthest,float,native,ftz."
		<<std::endl;
      exit(42);
    }
    break;

  case KEY_SEED:
    /* seed */
    errno = 0;
    char *endptr;
    conf->seed = strtoull(arg, &endptr, 10);
    if (errno != 0) {
      std::cerr << key_seed_str <<" invalid value provided, must be an integer"
		<< std::endl;
      exit(42);
    }
    break;

  default:
    return ARGP_ERR_UNKNOWN;
  }
  return 0;

}

static struct argp argp = {options, parse_opt, "", "", NULL, NULL, NULL};


verrou_conf_t IFV_FCTNAME(parse)(int argc, char** argv, void* context){

  verrou_conf_t conf;
  conf.mode=VR_NEAREST ; //default value
  conf.seed=(unsigned int) -1;

  argp_parse(&argp, argc, argv, 0, 0, &conf);
  std::cerr << "VERROU ROUNDING MODE : " << verrou_rounding_mode_name(conf.mode)<<std::endl;
  return conf;
}


struct interflop_backend_interface_t interflop_init(int argc, char **argv,
                                                    void **context){
  struct interflop_backend_interface_t config=IFV_FCTNAME(init)(context);


  verrou_conf_t conf=IFV_FCTNAME(parse)(argc, argv, *context);
  IFV_FCTNAME(configure)(conf.mode, *context);

  if(conf.seed==(unsigned int) -1){
    struct timeval t1;
    gettimeofday(&t1, NULL);
    conf.seed =  t1.tv_usec + getpid();
  }
  verrou_set_seed (conf.seed);

  return config;
}
#endif
