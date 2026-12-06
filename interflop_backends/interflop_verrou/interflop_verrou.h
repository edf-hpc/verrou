
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Interface for floatin-point operations overloading.          ---*/
/*---                                           interflop_verrou.h ---*/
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


#ifndef __INTERFLOP_VERROU_H
#define __INTERFLOP_VERROU_H

//#define DEBUG_PRINT_OP

#ifdef __cplusplus
extern "C" {
#endif
#define IFV_FCTNAME(FCT) interflop_verrou_##FCT

#include "../../interflop/interflop.h"


enum vr_RoundingMode {
    VR_NEAREST=0,
    VR_UPWARD,
    VR_DOWNWARD,
    VR_ZERO,
    VR_AWAY_ZERO,
    VR_RANDOM, // Must be immediately after standard rounding modes
    VR_RANDOM_DET,
    VR_RANDOM_COMDET,
    VR_RANDOM_SCOMDET,
    VR_SR_MONOTONIC,
    VR_SR_SMONOTONIC,
    VR_NEARNESS,
    VR_NEARNESS_DET,
    VR_NEARNESS_COMDET,
    VR_NEARNESS_SCOMDET,
    VR_PRANDOM,
    VR_PRANDOM_DET,
    VR_PRANDOM_COMDET,
    VR_FARTHEST,
    VR_FLOAT,
    VR_NATIVE,
    VR_FTZ,
    VR_DAZ,
    VR_DAZFTZ,
    VR_RANDOM_INSTR, // Handled by the frontend, which selects upward or downward during the instrumentation
    VR_ENUM_SIZE
  };

  // verrou.h included before: its rounding mode requests return this enum
  // (the macro is expanded where the request is used)
#ifdef VERROU_ROUNDING_MODE_TYPE
#undef VERROU_ROUNDING_MODE_TYPE
#define VERROU_ROUNDING_MODE_TYPE enum vr_RoundingMode
#endif



  // Hash used to draw the direction of the rounding mode random_instr
  static inline unsigned long long verrou_random_instr_mix (unsigned long long hash, unsigned long long value) {
    unsigned long long res= hash + value + 0x9E3779B97F4A7C15ULL;
    res= (res ^ (res >> 30)) * 0xBF58476D1CE4E5B9ULL;
    res= (res ^ (res >> 27)) * 0x94D049BB133111EBULL;
    return res ^ (res >> 31);
  }

  void IFV_FCTNAME(configure)(enum vr_RoundingMode mode,void* context);
  void IFV_FCTNAME(finalize)(void* context);

  const char* IFV_FCTNAME(get_backend_name)(void);
  const char* IFV_FCTNAME(get_backend_version)(void);


  const char* verrou_rounding_mode_name (enum vr_RoundingMode mode);
  enum vr_RoundingMode verrou_rounding_mode_enum(char const*const roundingStr);

  void verrou_set_seed (unsigned int seed);
  void verrou_set_rounding_mode(enum vr_RoundingMode mode);

  unsigned int verrou_get_seed (void);
  // Implementation of the vector operators (configure --enable-verrou-simd,
  // --enable-verrou-vector-rng): "loop over the scalar operators", "simd" or
  // "simd, vector random generator" (other results with a given seed)
  const char* verrou_vector_operators_config (void);
  void verrou_seed_save_state (void);
  void verrou_seed_restore_state (void);

  // Random generators of the threads (one state per thread, swapped by the
  // frontend): the seed of the deterministic modes, the table of their hash
  // function and the probability of prandom stay those of the process
  unsigned int verrou_rand_state_size (void);
  void verrou_rand_state_save (void* state);
  void verrou_rand_state_restore (const void* state);
  void verrou_set_thread_seed (unsigned long long seed);

  void verrou_updatep_prandom (void);
  void verrou_updatep_prandom_double (double);
  double verrou_prandom_pvalue (void);

  void verrou_init_profiling_exact(void);
  void verrou_get_profiling_exact(unsigned int* num, unsigned int* numExact);

  extern void (*vr_panicHandler)(const char*);
  void verrou_set_panic_handler(void (*)(const char*));
  extern void (*vr_nanHandler)(void);
  void verrou_set_nan_handler(void (*nanHandler)(void));

  extern void (*vr_infHandler)(void);
  void verrou_set_inf_handler(void (*infHandler)(void));


  extern void (*vr_debug_print_op)(int,const char*, const double* args, const double* res);
  void verrou_set_debug_print_op(void (*)(int nbArg, const char* name, const double* args, const double* res));

  struct interflop_backend_interface_t IFV_FCTNAME(init)(void ** context);

  void IFV_FCTNAME(add_double) (double a, double b, double* res, void* context);    
  void IFV_FCTNAME(add_float)  (float a,  float b,  float*  res, void* context);
  void IFV_FCTNAME(sub_double) (double a, double b, double* res, void* context);
  void IFV_FCTNAME(sub_float)  (float a,  float b,  float*  res, void* context);
  void IFV_FCTNAME(mul_double) (double a, double b, double* res, void* context);
  void IFV_FCTNAME(mul_float)  (float a,  float b,  float*  res, void* context);
  void IFV_FCTNAME(div_double) (double a, double b, double* res, void* context);
  void IFV_FCTNAME(div_float)  (float a,  float b,  float*  res, void* context);

  void IFV_FCTNAME(sqrt_double) (double a, double* res, void* context);
  void IFV_FCTNAME(sqrt_float)  (float a,  float*  res, void* context);

  void IFV_FCTNAME(cast_double_to_float) (double a, float* b, void* context);

  void IFV_FCTNAME(madd_double)(double a, double b, double c, double* res, void* context);
  void IFV_FCTNAME(madd_float) (float a,  float b,  float c,  float*  res, void* context);

#include "interflop_verrou_rounding.h"


#ifdef __cplusplus
}
#endif

#endif /* ndef __INTERFLOP_VERROU_H */
