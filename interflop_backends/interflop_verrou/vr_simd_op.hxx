
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- SIMD vector operators of the verrou backend.                 ---*/
/*---                                                vr_simd_op.hxx ---*/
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

/* SIMD version of the rounding modes (vr_roundingOp.hxx) for add, sub, mul,
   div and sqrt (vr_op.hxx): upward, downward, zero, away_zero and random
   entirely in vector registers ; prandom, nearness and the deterministic
   variants (_det, _comdet, _scomdet) with the draw or the hash of each
   lane done by the scalar classes (LaneMode). The generator chooses which
   modes use them (simdRoundings, gen_interflop_verrou_flop_impl.py).

   The results are the ones of the scalar operators, bit for bit, and random
   draws the same bits in the same order:
   - the sign of the error is computed with the same IEEE operations as the
     scalar operators (same values, lane by lane) ;
   - the fast path only treats regular lanes: finite non-zero normal result
     far from the overflow, arguments in the range where the scalar
     operators take their common branch (no shift of mul and div below
     1e-270) ;
   - if one lane is not regular, apply returns false and the caller runs the
     scalar operators on all the lanes (same order of the random draws).

   On a regular lane, the neighbour of the result is the next integer of its
   representation (+1 away from zero, -1 toward zero): this is what
   nextAwayFromZero and nextTowardZero do (vr_nextUlp.hxx). The rounding
   mode only decides which lanes move:
   - upward: positive error ; downward: negative error ;
   - zero: error of the opposite sign of the result ; away_zero: error of
     the same sign ;
   - random: inexact lane whose random bit is 0 (vr_rand_bool: the scalar
     operator keeps the nearest result when the bit is 1).
   The direction of the move is away from zero when the error and the
   result have the same sign.

   The signs are read on the integer representations (the error s is
   positive if bits(s) > 0, negative if bits(-s) > 0): the masks stay in
   vector registers, without branch on the lanes. */

#pragma once

#include "vr_simd.hxx"

namespace vr_simd {

template<class T> struct Limits;
template<> struct Limits<double> {
  static constexpr double high = 0x1p1000;    // far from the overflow
  static constexpr double minNormal = 0x1p-1022;
  static constexpr double mulDivLimit = 1e-270; // sameSignOfErrorFor{Mul,Div}<double>
};
template<> struct Limits<float> {
  static constexpr float high = 0x1p120f;
  static constexpr float minNormal = 0x1p-126f;
};

// |v| in [low, high]
template<class V>
inline typename V::mask_type inRange (const V& v, typename V::value_type low, typename V::value_type high) {
  return (v >= low && v <= high) || (v <= -low && v >= -high);
}

// |v| <= high (false for NaN)
template<class V>
inline typename V::mask_type bounded (const V& v) {
  typedef typename V::value_type T;
  return v <= Limits<T>::high && v >= -Limits<T>::high;
}

// Normal result far from the overflow: the neighbours are the next integers
template<class V>
inline typename V::mask_type regularResult (const V& x) {
  typedef typename V::value_type T;
  return inRange(x, Limits<T>::minNormal, Limits<T>::high);
}

// Float with the sign of e (finite), zero if e is zero, not flushed to zero:
// e scaled up then clamped to [-1, 1]
template<class D>
inline Vec<float, D::size()> signToFloat (const D& e) {
  return convert<float>(clamp(e * 0x1p1000, -1., 1.));
}

// Error of a float operation computed in double: its sign
// (VERROU_DENORM_HACKS_FLOAT) or its value rounded to float
template<class D>
inline Vec<float, D::size()> floatError (const D& e) {
#ifdef VERROU_DENORM_HACKS_FLOAT
  return signToFloat(e);
#else
  return convert<float>(e);
#endif
}

/*--- Operations: nearest result, regular lanes, (sign of the) error ---*/

// pack: arguments of a lane for the scalar classes (vr_packArg keeps
// references: a and b must outlive it)
template<class T, int N>
struct OpAdd {
  typedef Vec<T, N> V;
  typedef AddOp<T> Scalar;
  static typename Scalar::PackArgs pack (const T& a, const T& b) { return typename Scalar::PackArgs(a, b); }
  static V nearest (const V& a, const V& b) { return a + b; }
  static Mask<T, N> regular (const V& a, const V& b, const V& x) {
    return bounded(a) && bounded(b) && regularResult(x);
  }
  static V signError (const V& a, const V& b, const V& x) {
    const V z = x - a; // AddOp::error (TwoSum)
    return (a - (x - z)) + (b - z);
  }
  static V error (const V& a, const V& b, const V& x) { return signError(a, b, x); }
};

template<class T, int N>
struct OpSub {
  typedef Vec<T, N> V;
  typedef SubOp<T> Scalar;
  static typename Scalar::PackArgs pack (const T& a, const T& b) { return typename Scalar::PackArgs(a, b); }
  static V nearest (const V& a, const V& b) { return a - b; }
  static Mask<T, N> regular (const V& a, const V& b, const V& x) {
    return bounded(a) && bounded(b) && regularResult(x);
  }
  static V signError (const V& a, const V& b, const V& x) {
    const V mb = -b; // SubOp::error
    const V z = x - a;
    return (a - (x - z)) + (mb - z);
  }
  static V error (const V& a, const V& b, const V& x) { return signError(a, b, x); }
};

template<class T, int N> struct OpMul;

template<int N>
struct OpMul<double, N> {
  typedef Vec<double, N> V;
  typedef MulOp<double> Scalar;
  static typename Scalar::PackArgs pack (const double& a, const double& b) { return typename Scalar::PackArgs(a, b); }
  static V nearest (const V& a, const V& b) { return a * b; }
  static Mask<double, N> regular (const V& a, const V& b, const V& x) {
    return inRange(x, Limits<double>::mulDivLimit, Limits<double>::high);
  }
  static V signError (const V& a, const V& b, const V& x) {
    return fusedMulAdd(a, b, V(-x)); // ErrorForMul (FMA)
  }
  static V error (const V& a, const V& b, const V& x) { return fusedMulAdd(a, b, V(-x)); }
};

template<int N>
struct OpMul<float, N> {
  typedef Vec<float, N> V;
  typedef Vec<double, N> D;
  typedef MulOp<float> Scalar;
  static typename Scalar::PackArgs pack (const float& a, const float& b) { return typename Scalar::PackArgs(a, b); }
  static V nearest (const V& a, const V& b) { return a * b; }
  static Mask<float, N> regular (const V& a, const V& b, const V& x) {
    return regularResult(x);
  }
  static V signError (const V& a, const V& b, const V& x) {
    // sameSignOfErrorForMul<float>: exact error in double
    return floatError(fusedMulAdd(convert<double>(a), convert<double>(b), D(-convert<double>(x))));
  }
  // MulOp<float>::error: ErrorForMul<float>, in float
  static V error (const V& a, const V& b, const V& x) { return fusedMulAdd(a, b, V(-x)); }
};

template<class T, int N> struct OpDiv;

template<int N>
struct OpDiv<double, N> {
  typedef Vec<double, N> V;
  typedef DivOp<double> Scalar;
  static typename Scalar::PackArgs pack (const double& a, const double& b) { return typename Scalar::PackArgs(a, b); }
  static V nearest (const V& a, const V& b) { return a / b; }
  static Mask<double, N> regular (const V& a, const V& b, const V& x) {
    return regularResult(x) && (a >= Limits<double>::mulDivLimit || a <= -Limits<double>::mulDivLimit);
  }
  static V signError (const V& a, const V& b, const V& x) {
    // sameSignOfErrorForDiv<double>: remainder of the division, with the sign of b
    const V r = -fusedMulAdd(x, b, V(-a));
    V res = r;
    stdx::where(b <= 0, res) = -r;
    return res;
  }
  static V error (const V& a, const V& b, const V& x) { return -fusedMulAdd(x, b, V(-a)) / b; }
};

template<int N>
struct OpDiv<float, N> {
  typedef Vec<float, N> V;
  typedef Vec<double, N> D;
  typedef DivOp<float> Scalar;
  static typename Scalar::PackArgs pack (const float& a, const float& b) { return typename Scalar::PackArgs(a, b); }
  static V nearest (const V& a, const V& b) { return a / b; }
  static Mask<float, N> regular (const V& a, const V& b, const V& x) {
    return regularResult(x);
  }
  static V signError (const V& a, const V& b, const V& x) {
    // sameSignOfErrorForDiv<float>: b or -b with the sign of the remainder,
    // 0 if it is zero (only the sign is used: sign of the remainder times
    // the sign of b, b being finite and non-zero)
#ifdef VERROU_DENORM_HACKS_FLOAT
    const V r = signToFloat(-fusedMulAdd(convert<double>(x), convert<double>(b), D(-convert<double>(a))));
#else
    const V r = clamp(-fusedMulAdd(x, b, V(-a)) * 0x1p100f, -1.f, 1.f);
#endif
    return r * clamp(b * 0x1p100f, -1.f, 1.f);
  }
  static V error (const V& a, const V& b, const V& x) { return -fusedMulAdd(x, b, V(-a)) / b; }
};

template<class T, int N> struct OpSqrt;

template<int N>
struct OpSqrt<double, N> {
  typedef Vec<double, N> V;
  typedef SqrtOp<double> Scalar;
  static typename Scalar::PackArgs pack (const double& a, const double& b) { return typename Scalar::PackArgs(a); }
  static V nearest (const V& a, const V& b) { return squareRoot(a); }
  static Mask<double, N> regular (const V& a, const V& b, const V& x) {
    return a >= Limits<double>::minNormal && a <= Limits<double>::high;
  }
  static V signError (const V& a, const V& b, const V& x) {
    return fusedMulAdd(V(-x), x, a); // sameSignOfErrorForSqrt<double>
  }
  static V error (const V& a, const V& b, const V& x) { return fusedMulAdd(V(-x), x, a) / (2. * x); }
};

template<int N>
struct OpSqrt<float, N> {
  typedef Vec<float, N> V;
  typedef Vec<double, N> D;
  typedef SqrtOp<float> Scalar;
  static typename Scalar::PackArgs pack (const float& a, const float& b) { return typename Scalar::PackArgs(a); }
  static V nearest (const V& a, const V& b) { return squareRoot(a); }
  static Mask<float, N> regular (const V& a, const V& b, const V& x) {
    return a >= Limits<float>::minNormal && a <= Limits<float>::high;
  }
  static V signError (const V& a, const V& b, const V& x) {
#ifdef VERROU_DENORM_HACKS_FLOAT
    const D xd = convert<double>(x);
    return signToFloat(fusedMulAdd(D(-xd), xd, convert<double>(a)));
#else
    return fusedMulAdd(V(-x), x, a);
#endif
  }
  // SqrtOp<float>::error: the remainder in float, divided by 2*x in double
  static V error (const V& a, const V& b, const V& x) {
    return convert<float>(convert<double>(fusedMulAdd(V(-x), x, a)) / (2. * convert<double>(x)));
  }
};

/*--- Rounding modes: lanes which move to their neighbour ---*/
// move: mask of the lanes which move, from the masks of integers pos, neg
// (positive, negative error) and resPos (positive result), and from the
// arguments a, b, the nearest result x and e: the error (needsError) or
// a value with the sign of the error. OPV: the vector operation.

struct ModeUpward {
  static constexpr bool needsError = false;
  template<class OPV, class M, class V>
  static M move (const M& pos, const M& neg, const M& resPos, const V& a, const V& b, const V& x, const V& e) { return pos; }
};

struct ModeDownward {
  static constexpr bool needsError = false;
  template<class OPV, class M, class V>
  static M move (const M& pos, const M& neg, const M& resPos, const V& a, const V& b, const V& x, const V& e) { return neg; }
};

struct ModeZero {
  static constexpr bool needsError = false;
  template<class OPV, class M, class V>
  static M move (const M& pos, const M& neg, const M& resPos, const V& a, const V& b, const V& x, const V& e) {
    return (pos && !resPos) || (neg && resPos);
  }
};

struct ModeAwayZero {
  static constexpr bool needsError = false;
  template<class OPV, class M, class V>
  static M move (const M& pos, const M& neg, const M& resPos, const V& a, const V& b, const V& x, const V& e) {
    return (pos && resPos) || (neg && !resPos);
  }
};

// The bits of value, from the lowest one, at the positions of the set bits of mask
inline uint32_t depositBits (uint32_t value, uint32_t mask) {
#ifdef __BMI2__
  return __builtin_ia32_pdep_si(value, mask);
#else
  uint32_t res = 0;
  for (uint32_t m = mask; m != 0; m &= m - 1, value >>= 1) {
    if (value & 1) {
      res |= m & -m;
    }
  }
  return res;
#endif
}

struct ModeRandom {
  static constexpr bool needsError = false;
  template<class OPV, class M, class V>
  static M move (const M& pos, const M& neg, const M& resPos, const V& a, const V& b, const V& x, const V& e) {
    typedef typename M::simd_type B;
    typedef typename B::value_type I;
    constexpr int N = B::size();
    // one bit per inexact lane, in the order of the lanes, as vr_rand_bool
    // draws them: the bits count_, count_+1... of current_ (at most
    // vr_loop() bits per word), 1 to keep the nearest result
    const M inexactMask = pos || neg;
    if (stdx::none_of(inexactMask)) {
      return inexactMask; // exact operations (frequent: Sterbenz)
    }
    uint32_t inexact = maskToBits<I, N>(inexactMask);
    const uint32_t nb = __builtin_popcount(inexact);
    uint32_t keep;
    if (vr_rand.count_ + nb <= vr_loop()) {
      const uint32_t bits = uint32_t(vr_rand.current_ >> vr_rand.count_) & ((1u << nb) - 1);
      vr_rand.count_ += nb;
      keep = depositBits(bits, inexact);
    } else {
      // next word of the generator during the instruction
      keep = 0;
      while (inexact != 0) {
        const uint32_t lane = inexact & -inexact;
        if (vr_rand_bool(&vr_rand)) {
          keep |= lane;
        }
        inexact &= inexact - 1;
      }
    }
    return inexactMask && !bitsToMask<I, N>(keep);
  }
};

/* Modes whose decision is taken lane by lane, in the order of the lanes,
   for the inexact lanes only (as the scalar operators draw): DECIDE::move
   returns whether the lane moves, with the same random draw and the same
   expression as the scalar rounding (vr_roundingOp.hxx). The arguments,
   the nearest result and the error come from the vector computation. */
template<class DECIDE>
struct LaneMode {
  static constexpr bool needsError = DECIDE::needsError;
  template<class OPV, class M, class V>
  static M move (const M& pos, const M& neg, const M& resPos, const V& a, const V& b, const V& x, const V& e) {
    typedef typename M::simd_type B;
    typedef typename B::value_type I;
    typedef typename V::value_type T;
    constexpr int N = B::size();
    const M inexactMask = pos || neg;
    if (stdx::none_of(inexactMask)) {
      return inexactMask;
    }
    T av[N], bv[N], xv[N], ev[N];
    store(a, av);
    store(b, bv);
    store(x, xv);
    store(e, ev);
    uint32_t res = 0;
    for (uint32_t inexact = maskToBits<I, N>(inexactMask); inexact != 0; inexact &= inexact - 1) {
      const int lane = __builtin_ctz(inexact);
      if (DECIDE::template move<typename OPV::Scalar>(OPV::pack(av[lane], bv[lane]), xv[lane], ev[lane])) {
        res |= 1u << lane;
      }
    }
    return bitsToMask<I, N>(res);
  }
};

// RoundingRandom with a deterministic draw (vr_rand_det, vr_rand_comdet):
// the nearest result is kept when the bit is 1
template<template<class> class RAND>
struct DecideRandom {
  static constexpr bool needsError = false;
  template<class OP, class P, class T>
  static bool move (const P& p, T x, T e) {
    return !RAND<OP>::randBool(&vr_rand, p);
  }
};

// RoundingPRandom: nextAfter (positive error) if the bit is 0, nextPrev
// (negative error) if the bit is 1
template<template<class> class RAND>
struct DecidePRandom {
  static constexpr bool needsError = false;
  template<class OP, class P, class T>
  static bool move (const P& p, T x, T e) {
    const bool bit = RAND<OP>::randBool(&vr_rand, p);
    return e > 0 ? !bit : bit;
  }
};

template<class OP> using RandP_prng = vr_rand_p<OP, vr_rand_prng>;
template<class OP> using RandP_det = vr_rand_p<OP, vr_rand_det>;
template<class OP> using RandP_comdet = vr_rand_p<OP, vr_rand_comdet>;

// RoundingNearness: probability of the move proportional to the error
template<template<class> class RAND>
struct DecideNearness {
  static constexpr bool needsError = true;
  template<class OP, class P, class T>
  static bool move (const P& p, T x, T error) {
    if (error > 0) {
      const T nextRes(nextAfter<T>(x));
      const T u(nextRes - x);
      return !((RAND<OP>::randRatio(&vr_rand, p) * u) > error);
    }
    const T prevRes(nextPrev<T>(x));
    const T mu(prevRes - x);
    return !((RAND<OP>::randRatio(&vr_rand, p) * mu) < error);
  }
};

// RoundingSNearness (scomdet: sign-symmetric draw)
template<template<class> class RAND>
struct DecideSNearness {
  static constexpr bool needsError = true;
  template<class OP, class P, class T>
  static bool move (const P& p, T x, T error) {
    if (error > 0) {
      const T nextRes(nextAfter<T>(x));
      const T u(nextRes - x);
      return !(((1. - RAND<OP>::randRatio(&vr_rand, p)) * u) > error);
    }
    const T prevRes(nextPrev<T>(x));
    const T mu(prevRes - x);
    return !((RAND<OP>::randRatio(&vr_rand, p) * mu) < error);
  }
};

/* res = OP(a, b) rounded with MODE, for N lanes (b is not read by sqrt).
   Returns false without writing res if a lane is not regular. */
template<template<class, int> class OP, class MODE, class T, int N>
inline bool apply (const T* pa, const T* pb, T* pres) {
  typedef Vec<T, N> V;
  typedef Bits<T, N> B;
  typedef typename B::value_type I;
  typedef typename B::mask_type BM;
  const V a = load<T, N>(pa);
  const V b = load<T, N>(pb);
  const V x = OP<T, N>::nearest(a, b);
  if (!stdx::all_of(OP<T, N>::regular(a, b, x))) {
    return false;
  }
  // error (nearness) or a value with its sign
  V s;
  if constexpr (MODE::needsError) {
    s = OP<T, N>::error(a, b, x);
  } else {
    s = OP<T, N>::signError(a, b, x);
  }
  const B xBits = toBits(x);
  const BM pos = toBits(s) > I(0);
  const BM neg = toBits(V(-s)) > I(0);
  const BM resPos = xBits > I(0);
#ifdef PROFILING_EXACT
  vr_NumOp += N;
  vr_NumExactOp += N - stdx::popcount(pos || neg);
#endif
  const BM move = MODE::template move<OP<T, N>>(pos, neg, resPos, a, b, x, s);
  // +1 on the representation away from zero, -1 toward zero
  const BM away = resPos == pos;
  B step(I(0));
  stdx::where(move && away, step) = I(1);
  stdx::where(move && !away, step) = I(-1);
  store(fromBits<T, N>(xBits + step), pres);
  return true;
}

} // namespace vr_simd
