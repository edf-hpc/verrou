
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Utilities for easier manipulation of floating-point values.  ---*/
/*---                                                vr_nextUlp.hxx ---*/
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


#pragma once
//#include <string>
//#include <sstream>
//#include <math.h>
#include <cfloat>
#include <stdint.h>
#include <limits>

#include "interflop_verrou.h"
#include "vr_isNan.hxx" // vr_bits


// a with the integer d added to its representation
template<class REALTYPE>
inline REALTYPE addToBits(REALTYPE a, typename vr_bits<REALTYPE>::Uint d){
  typedef typename vr_bits<REALTYPE>::Uint Uint;
  return __builtin_bit_cast(REALTYPE, Uint(__builtin_bit_cast(Uint, a) + d));
}

// next floating-point value away from zero (toward zero): the bits of a
// positive or negative value are incremented (decremented)
template<class REALTYPE>
inline REALTYPE nextAwayFromZero(REALTYPE a){
  return addToBits(a, 1);
}

template<class REALTYPE>
inline REALTYPE nextTowardZero(REALTYPE a){
  return addToBits(a, typename vr_bits<REALTYPE>::Uint(-1));
}


// next floating-point value upward (nextAfter) or downward (nextPrev).
// SAFE (OP::zero_result_may_be_inexact for the rounding modes): a zero is
// moved to the denormal on that side. Without it, a must not be zero (the
// test of zero is the only cost of the safe version, never taken on the
// usual path).
template<class REALTYPE, bool SAFE=true>
inline REALTYPE nextAfter(REALTYPE a){
  if constexpr (SAFE){
    if(__builtin_expect(a==0, 0)){
      return std::numeric_limits<REALTYPE>::denorm_min();
    }
  }
  if(a>0){
    return nextAwayFromZero(a);
  }
  return nextTowardZero(a);
}

template<class REALTYPE, bool SAFE=true>
inline REALTYPE nextPrev(REALTYPE a){
  if constexpr (SAFE){
    if(__builtin_expect(a==0, 0)){
      return -std::numeric_limits<REALTYPE>::denorm_min();
    }
  }
  if(a<0){
    return nextAwayFromZero(a);
  }
  return nextTowardZero(a);
}

