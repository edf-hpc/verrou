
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
#if defined(__x86_64__)
#include <immintrin.h>
#endif

namespace vr_simd {

namespace stdx = std::experimental;

// Native ABI when the target has registers of N elements (masks in registers);
// fixed_size otherwise (its masks are bitsets: slower), as the 32 bytes
// vectors on aarch64. VR_SIMD_FIXED_SIZE: always fixed_size (tests).
#ifdef VR_SIMD_FIXED_SIZE
template<class T, int N>
using Vec = stdx::fixed_size_simd<T, N>;
#else
template<class T, int N>
using Vec = stdx::simd<T, stdx::simd_abi::deduce_t<T, N>>;
#endif

template<class T, int N>
using Mask = typename Vec<T, N>::mask_type;

// Integer of the same size as the floating-point type
template<class T> struct BitsOf;
template<> struct BitsOf<double> { typedef int64_t Type; };
template<> struct BitsOf<float>  { typedef int32_t Type; };

template<class T, int N>
using Bits = Vec<typename BitsOf<T>::Type, N>;

// Arguments of 32 bytes: loaded as two halves of 16 bytes. Valgrind writes
// them with two stores of 16 bytes (V256 of VEX): one load of 32 bytes
// would wait for the stores (no store forwarding).
template<class T, int N>
inline Vec<T, N> load (const T* p) {
  if constexpr (N * sizeof(T) == 32) {
    // concat gives the ABI of deduce_t: converted to the one of Vec
    return stdx::static_simd_cast<Vec<T, N>>(
      stdx::concat(Vec<T, N / 2>(p, stdx::element_aligned), Vec<T, N / 2>(p + N / 2, stdx::element_aligned)));
  } else {
    return Vec<T, N>(p, stdx::element_aligned);
  }
}

template<class V>
inline void store (const V& v, typename V::value_type* p) {
  v.copy_to(p, stdx::element_aligned);
}

// a*b+c with one rounding. Element by element, the vectorizer of gcc (SLP)
// makes one instruction of it, but not in every context (size of the
// function, register pressure): N scalar FMA and shuffles. The intrinsics
// for the native vectors of x86.
template<class V>
inline V fusedMulAdd (const V& a, const V& b, const V& c) {
  typedef typename V::value_type T;
#if defined(__x86_64__) && defined(__FMA__) && !defined(VR_SIMD_FIXED_SIZE)
  if constexpr (sizeof(V) == 32 && sizeof(T) == sizeof(float)) {
    return __builtin_bit_cast(V, _mm256_fmadd_ps(__builtin_bit_cast(__m256, a), __builtin_bit_cast(__m256, b), __builtin_bit_cast(__m256, c)));
  } else if constexpr (sizeof(V) == 32 && sizeof(T) == sizeof(double)) {
    return __builtin_bit_cast(V, _mm256_fmadd_pd(__builtin_bit_cast(__m256d, a), __builtin_bit_cast(__m256d, b), __builtin_bit_cast(__m256d, c)));
  } else if constexpr (sizeof(V) == 16 && sizeof(T) == sizeof(float)) {
    return __builtin_bit_cast(V, _mm_fmadd_ps(__builtin_bit_cast(__m128, a), __builtin_bit_cast(__m128, b), __builtin_bit_cast(__m128, c)));
  } else if constexpr (sizeof(V) == 16 && sizeof(T) == sizeof(double)) {
    return __builtin_bit_cast(V, _mm_fmadd_pd(__builtin_bit_cast(__m128d, a), __builtin_bit_cast(__m128d, b), __builtin_bit_cast(__m128d, c)));
  }
#endif
  return V([&](auto i) {
      if constexpr (sizeof(T) == sizeof(float)) {
        return __builtin_fmaf(T(a[i]), T(b[i]), T(c[i]));
      } else {
        return __builtin_fma(T(a[i]), T(b[i]), T(c[i]));
      }
    });
}

template<class V>
inline V squareRoot (const V& a) {
  return stdx::sqrt(a);
}

// Conversion of the elements (float <-> double)
template<class U, class V>
inline Vec<U, V::size()> convert (const V& a) {
  typedef typename V::value_type T;
  return Vec<U, V::size()>([&](auto i) { return U(T(a[i])); });
}

// Reinterpretation of the elements as integers, and back
template<class V>
inline Bits<typename V::value_type, V::size()> toBits (const V& a) {
  typedef typename V::value_type T;
  typedef typename BitsOf<T>::Type I;
  return Bits<T, V::size()>([&](auto i) { return __builtin_bit_cast(I, T(a[i])); });
}

template<class T, int N>
inline Vec<T, N> fromBits (const Bits<T, N>& a) {
  typedef typename BitsOf<T>::Type I;
  return Vec<T, N>([&](auto i) { return __builtin_bit_cast(T, I(a[i])); });
}

// Index of the lanes: 0, 1, ... N-1
template<class I, int N>
inline Vec<I, N> laneIndex () {
  return Vec<I, N>([](auto i) { return I(int(i)); });
}

// Integer whose bit i is the lane i of the mask of integers m.
// x86_64 with a native register: movmskpd or movmskps (the lanes of the
// mask are 0 or -1) ; otherwise a reduction of the bits of the lanes.
template<class I, int N>
inline uint32_t maskToBits (const typename Vec<I, N>::mask_type& m) {
#if defined(__x86_64__) && !defined(VR_SIMD_FIXED_SIZE)
#ifdef __AVX2__
  if constexpr (sizeof(I) * N == 32) {
    Vec<I, N> v(0);
    stdx::where(m, v) = I(-1);
    const __m256i r = static_cast<__m256i>(v);
    if constexpr (sizeof(I) == 8) {
      return uint32_t(_mm256_movemask_pd(_mm256_castsi256_pd(r)));
    } else {
      return uint32_t(_mm256_movemask_ps(_mm256_castsi256_ps(r)));
    }
  }
#endif
#ifdef __SSE2__
  if constexpr (sizeof(I) * N == 16) {
    Vec<I, N> v(0);
    stdx::where(m, v) = I(-1);
    const __m128i r = static_cast<__m128i>(v);
    if constexpr (sizeof(I) == 8) {
      return uint32_t(_mm_movemask_pd(_mm_castsi128_pd(r)));
    } else {
      return uint32_t(_mm_movemask_ps(_mm_castsi128_ps(r)));
    }
  }
#endif
#endif
  Vec<I, N> v(0);
  stdx::where(m, v) = Vec<I, N>(I(1)) << laneIndex<I, N>();
  return uint32_t(stdx::reduce(v, std::bit_or<>()));
}

// Mask of integers whose lane i is the bit i of b
template<class I, int N>
inline typename Vec<I, N>::mask_type bitsToMask (uint32_t b) {
  return ((Vec<I, N>(I(b)) >> laneIndex<I, N>()) & I(1)) != I(0);
}

// min(max(a, low), high)
template<class V>
inline V clamp (const V& a, typename V::value_type low, typename V::value_type high) {
  return stdx::min(stdx::max(a, V(low)), V(high));
}

} // namespace vr_simd
