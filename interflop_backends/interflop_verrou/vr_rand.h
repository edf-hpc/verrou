/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Interface for random number generation.                      ---*/
/*---                                                    vr_rand.h ---*/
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

#ifndef __VR_RAND_H
#define __VR_RAND_H

//#include "pub_tool_basics.h"
#include <cstdint>

//#define USE_XOSHIRO

#include "../backend_mcaquad/common/tinymt64.h"
#if defined(USE_XOSHIRO) || defined(VERROU_VECTOR_RNG) // splitmix64 seeds the vector generator
#include "prng/xoshiro.cxx"
#endif


typedef struct Vr_Rand_ Vr_Rand;
struct Vr_Rand_ {
  uint64_t current_;
  uint32_t count_;
  tinymt64_t gen_;
#ifdef USE_XOSHIRO
  xoshiro128_state_t rng128_;
  xoroshiro128_state_t rng128r_;
  xoshiro256_state_t rng256_;
#endif
uint64_t seed_;
  double p;
#ifdef VERROU_VECTOR_RNG
  // vector generator (--enable-verrou-vector-rng): 4 streams of xoshiro256++,
  // vec_[k][lane] is the word k of the state of the stream lane. Not aligned
  // on 32 bytes: the saved states are allocated by VG_(malloc) (16 bytes)
  uint64_t vec_[4][4];
#endif
};

//extern Vr_Rand vr_rand;

Vr_Rand vr_rand;
Vr_Rand vr_rand_save;

#include "vr_rand_implem.h"



#endif
