
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Utilities for easier manipulation of floating-point values.  ---*/
/*---                                                vr_isNan.hxx ---*/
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

#include <cfloat>
#include <stdint.h>


#include "interflop_verrou.h"


// The bits of x reinterpreted as a TO (same size): __builtin_bit_cast (gcc 11,
// clang 9) when the compiler provides it, a union otherwise (type punning
// defined by gcc and clang; no memcpy: the tool is linked without libc).
// VR_NO_BUILTIN_BIT_CAST forces the union (tests).
#if !defined(VR_NO_BUILTIN_BIT_CAST) && defined(__has_builtin)
#if __has_builtin(__builtin_bit_cast)
#define VR_HAVE_BUILTIN_BIT_CAST
#endif
#endif

template<class TO, class FROM>
inline TO vr_bitCast(const FROM& x){
  static_assert(sizeof(TO)==sizeof(FROM), "vr_bitCast: different sizes");
#ifdef VR_HAVE_BUILTIN_BIT_CAST
  return __builtin_bit_cast(TO, x);
#else
  union { FROM from; TO to; } u;
  u.from=x;
  return u.to;
#endif
}


// Unsigned and signed integers of the size of a float or a double, and the
// masks of the exponent and of the mantissa. Not defined for the other
// types: isNan, isNanInf, nextAwayFromZero and nextTowardZero do not compile
// for them.
template<class REALTYPE>
struct vr_bits;

template<>
struct vr_bits<float>{
  typedef uint32_t Uint;
  typedef int32_t Int;
  static constexpr Uint exponentMask = 0x7f800000;
  static constexpr Uint mantissaMask = 0x007fffff;
};

template<>
struct vr_bits<double>{
  typedef uint64_t Uint;
  typedef int64_t Int;
  static constexpr Uint exponentMask = 0x7ff0000000000000;
  static constexpr Uint mantissaMask = 0x000fffffffffffff;
};


template<class REALTYPE>
inline bool isNan (const REALTYPE & x) {
  typedef vr_bits<REALTYPE> Bits;
  const typename Bits::Uint* X = reinterpret_cast<const typename Bits::Uint*>(&x);
  if ((*X & Bits::exponentMask) == Bits::exponentMask) {
    if ((*X & Bits::mantissaMask) != 0) {
      return true;
    }
  }
  return false;
}

template<class REALTYPE>
inline bool isNanInf (const REALTYPE & x) {
  typedef vr_bits<REALTYPE> Bits;
  const typename Bits::Uint* X = reinterpret_cast<const typename Bits::Uint*>(&x);
  return (*X & Bits::exponentMask) == Bits::exponentMask;
}
