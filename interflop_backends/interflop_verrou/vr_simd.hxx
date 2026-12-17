
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Portable SIMD types for the vector operators.                ---*/
/*---                                                   vr_simd.hxx ---*/
/*--------------------------------------------------------------------*/

/*
   This file is part of Verrou, a FPU instrumentation tool.

   Copyright (C) 2026 EDF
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

/* The vector operators are written with std::experimental::simd (C++17,
   libstdc++ from gcc 11; std::simd in C++26). This file is the only place
   which depends on the implementation: moving to std::simd changes only
   this file.

   The tool is compiled without libc nor libm (-fno-builtin): stdx::fma
   would call the fma function of the libm for each element. The helpers
   below use the builtins of gcc and clang element by element, which the
   compiler turns into one vector instruction. */

#pragma once

#include <experimental/simd>
#include <cstdint>
#include <functional>
#include <type_traits>
#include "vr_isNan.hxx" // vr_bits, vr_bitCast
#if defined(__x86_64__)
#include <immintrin.h>
#elif defined(__aarch64__)
#include <arm_neon.h>
#endif

/* Names: REALTYPE is a floating-point type (float or double), ELEMTYPE the
   type of the elements of any vector, N the number of lanes ; VEC is a
   vector, INT the signed integer of the size of REALTYPE (vr_bits). */

namespace vr_simd {

namespace stdx = std::experimental;

// Native ABI when the target has registers of N elements (masks in registers);
// fixed_size otherwise (its masks are bitsets: slower), as the 32 bytes
// vectors on aarch64. VR_SIMD_FIXED_SIZE: always fixed_size (tests).
#ifdef VR_SIMD_FIXED_SIZE
template<class ELEMTYPE, int N>
using Vec = stdx::fixed_size_simd<ELEMTYPE, N>;
#else
template<class ELEMTYPE, int N>
using Vec = stdx::simd<ELEMTYPE, stdx::simd_abi::deduce_t<ELEMTYPE, N>>;
#endif

template<class ELEMTYPE, int N>
using Mask = typename Vec<ELEMTYPE, N>::mask_type;

// Signed integers of the same size as the floating-point type: the
// representations of the floating-point values (asInt, asReal)
template<class REALTYPE, int N>
using IntVec = Vec<typename vr_bits<REALTYPE>::Int, N>;

// Arguments of 32 bytes: loaded as two halves of 16 bytes. Valgrind writes
// them with two stores of 16 bytes (V256 of VEX): one load of 32 bytes
// would wait for the stores (no store forwarding).
template<class ELEMTYPE, int N>
inline Vec<ELEMTYPE, N> load (const ELEMTYPE* p) {
  if constexpr (N * sizeof(ELEMTYPE) == 32) {
    // concat gives the ABI of deduce_t: converted to the one of Vec
    return stdx::static_simd_cast<Vec<ELEMTYPE, N>>(
      stdx::concat(Vec<ELEMTYPE, N / 2>(p, stdx::element_aligned), Vec<ELEMTYPE, N / 2>(p + N / 2, stdx::element_aligned)));
  } else {
    return Vec<ELEMTYPE, N>(p, stdx::element_aligned);
  }
}

template<class VEC>
inline void store (const VEC& v, typename VEC::value_type* p) {
  v.copy_to(p, stdx::element_aligned);
}

// a*b+c with one rounding. Element by element, the vectorizer of gcc (SLP)
// makes one instruction of it, but not in every context (size of the
// function, register pressure): N scalar FMA and shuffles. NativeFma: the
// instruction for the native vectors of the target, called on the intrinsic
// types, to and from which the simd types of the native ABI convert
// explicitly (recommended by the Parallelism TS, provided by libstdc++);
// fixed_size: no conversion, element by element.
template<class REALTYPE, size_t BYTES>
struct NativeFma { typedef void Intrin; }; // none: element by element

#define VR_SIMD_NATIVE_FMA(REALTYPE, INTRIN, CALL)                       \
  template<>                                                             \
  struct NativeFma<REALTYPE, sizeof(INTRIN)> {                           \
    typedef INTRIN Intrin;                                               \
    static Intrin apply (Intrin a, Intrin b, Intrin c) { return CALL; }  \
  };
#if defined(__x86_64__) && defined(__FMA__)
// The vectors of gcc, not __m128...: their attribute may_alias would be
// ignored in the template arguments (-Wignored-attributes)
typedef float  Float4  __attribute__((vector_size(16)));
typedef double Double2 __attribute__((vector_size(16)));
typedef float  Float8  __attribute__((vector_size(32)));
typedef double Double4 __attribute__((vector_size(32)));
VR_SIMD_NATIVE_FMA(float,  Float4,  _mm_fmadd_ps(a, b, c))
VR_SIMD_NATIVE_FMA(double, Double2, _mm_fmadd_pd(a, b, c))
VR_SIMD_NATIVE_FMA(float,  Float8,  _mm256_fmadd_ps(a, b, c))
VR_SIMD_NATIVE_FMA(double, Double4, _mm256_fmadd_pd(a, b, c))
#elif defined(__aarch64__)
VR_SIMD_NATIVE_FMA(float,  float32x4_t, vfmaq_f32(c, a, b)) // addend first
VR_SIMD_NATIVE_FMA(double, float64x2_t, vfmaq_f64(c, a, b))
#endif
#undef VR_SIMD_NATIVE_FMA

inline float scalarFma (float a, float b, float c) { return __builtin_fmaf(a, b, c); }
inline double scalarFma (double a, double b, double c) { return __builtin_fma(a, b, c); }

template<class VEC>
inline VEC fusedMulAdd (const VEC& a, const VEC& b, const VEC& c) {
  typedef typename VEC::value_type RealType;
  typedef NativeFma<RealType, sizeof(VEC)> Native;
  typedef typename Native::Intrin Intrin;
  if constexpr (std::is_constructible_v<VEC, Intrin> && std::is_constructible_v<Intrin, VEC>) {
    return VEC(Native::apply(static_cast<Intrin>(a), static_cast<Intrin>(b), static_cast<Intrin>(c)));
  } else {
    return VEC([&](auto i) { return scalarFma(RealType(a[i]), RealType(b[i]), RealType(c[i])); });
  }
}

template<class VEC>
inline VEC squareRoot (const VEC& a) {
  return stdx::sqrt(a);
}

// Conversion of the elements (float <-> double)
template<class TO, class FROM>
inline Vec<TO, FROM::size()> convert (const FROM& a) {
  typedef typename FROM::value_type FromType;
  return Vec<TO, FROM::size()>([&](auto i) { return TO(FromType(a[i])); });
}

// Reinterpretation of the floating-point elements as integers, and back
template<class VEC>
inline IntVec<typename VEC::value_type, VEC::size()> asInt (const VEC& a) {
  typedef typename VEC::value_type RealType;
  typedef typename vr_bits<RealType>::Int Int;
  return IntVec<RealType, VEC::size()>([&](auto i) { return vr_bitCast<Int>(RealType(a[i])); });
}

template<class REALTYPE, int N>
inline Vec<REALTYPE, N> asReal (const IntVec<REALTYPE, N>& a) {
  typedef typename vr_bits<REALTYPE>::Int Int;
  return Vec<REALTYPE, N>([&](auto i) { return vr_bitCast<REALTYPE>(Int(a[i])); });
}

// Index of the lanes: 0, 1, ... N-1
template<class INT, int N>
inline Vec<INT, N> laneIndex () {
  return Vec<INT, N>([](auto i) { return INT(int(i)); });
}

// Lane bits of the mask of integers m: integer whose bit i is the lane i.
// x86_64 with a native register: movmskpd or movmskps (the lanes of the
// mask are 0 or -1) ; otherwise a reduction of the bits of the lanes.
template<class INT, int N>
inline uint32_t maskToLaneBits (const Mask<INT, N>& m) {
#if defined(__x86_64__) && !defined(VR_SIMD_FIXED_SIZE)
#ifdef __AVX2__
  if constexpr (sizeof(INT) * N == 32) {
    Vec<INT, N> v(0);
    stdx::where(m, v) = INT(-1);
    const __m256i r = static_cast<__m256i>(v);
    if constexpr (sizeof(INT) == 8) {
      return uint32_t(_mm256_movemask_pd(_mm256_castsi256_pd(r)));
    } else {
      return uint32_t(_mm256_movemask_ps(_mm256_castsi256_ps(r)));
    }
  }
#endif
#ifdef __SSE2__
  if constexpr (sizeof(INT) * N == 16) {
    Vec<INT, N> v(0);
    stdx::where(m, v) = INT(-1);
    const __m128i r = static_cast<__m128i>(v);
    if constexpr (sizeof(INT) == 8) {
      return uint32_t(_mm_movemask_pd(_mm_castsi128_pd(r)));
    } else {
      return uint32_t(_mm_movemask_ps(_mm_castsi128_ps(r)));
    }
  }
#endif
#endif
  Vec<INT, N> v(0);
  stdx::where(m, v) = Vec<INT, N>(INT(1)) << laneIndex<INT, N>();
  return uint32_t(stdx::reduce(v, std::bit_or<>()));
}

// Mask of integers whose lane i is the bit i of laneBits
template<class INT, int N>
inline Mask<INT, N> laneBitsToMask (uint32_t laneBits) {
  return ((Vec<INT, N>(INT(laneBits)) >> laneIndex<INT, N>()) & INT(1)) != INT(0);
}

// min(max(a, low), high)
template<class VEC>
inline VEC clamp (const VEC& a, typename VEC::value_type low, typename VEC::value_type high) {
  return stdx::min(stdx::max(a, VEC(low)), VEC(high));
}

} // namespace vr_simd
