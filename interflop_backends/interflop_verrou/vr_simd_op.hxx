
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
   lane done by the scalar classes (LaneRounding). The generator chooses which
   modes use them (simdRoundings, gen_interflop_verrou_flop_impl.py).

   The results are the ones of the scalar operators, bit for bit, and random
   draws the same bits in the same order:
   - the sign of the error is computed with the same IEEE operations as the
     scalar operators (same values, lane by lane) ;
   - the fast path only treats regular lanes: normal result of absolute
     value at most maxRegular (half the largest value), and values in the
     range where the scalar operators take their common branch: arguments
     at most maxRegular for add, sub and sqrt ; at least exactErrorLimit
     (vr_op.hxx: error or remainder exact in the type) for the result of
     the double mul, the dividend of div and the argument of the float sqrt
     (no limit for the float mul: its error is computed exactly in double) ;
   - if one lane is not regular, apply returns false and the caller runs the
     scalar operators on all the lanes (same order of the random draws).

   On a regular lane, the neighbour of the result is the next integer of its
   representation (+1 away from zero, -1 toward zero): this is what
   nextAwayFromZero and nextTowardZero do (vr_nextUlp.hxx). The rounding
   mode only decides which lanes take this neighbour:
   - upward: positive error ; downward: negative error ;
   - zero: error of the opposite sign of the result ; away_zero: error of
     the same sign ;
   - random: inexact lane whose random bit is 0 (vr_rand_bool: the scalar
     operator keeps the nearest result when the bit is 1).
   The neighbour is away from zero when the error and the result have the
   same sign.

   The signs are read on the integer representations (the error s is
   positive if asInt(s) > 0, negative if asInt(-s) > 0): the masks stay in
   vector registers, without branch on the lanes. */

#pragma once

#include <array>
#include <limits>
#include <tuple>   // std::apply
#include <utility> // std::index_sequence
#include "vr_simd.hxx"

namespace vr_simd {

// Largest absolute value of a regular value: the sum or the difference of
// two regular values does not overflow (TwoSum, remainders) and the
// neighbours of a regular result are finite
template<class REALTYPE>
constexpr REALTYPE maxRegular = std::numeric_limits<REALTYPE>::max() / 2;

// |v| in [low, high]
template<class REALVEC>
inline typename REALVEC::mask_type inRange (const REALVEC& v, typename REALVEC::value_type low, typename REALVEC::value_type high) {
  return (v >= low && v <= high) || (v <= -low && v >= -high);
}

// |v| >= low (false for NaN)
template<class REALVEC>
inline typename REALVEC::mask_type atLeast (const REALVEC& v, typename REALVEC::value_type low) {
  return v >= low || v <= -low;
}

// |v| <= maxRegular (false for NaN)
template<class REALVEC>
inline typename REALVEC::mask_type bounded (const REALVEC& v) {
  typedef typename REALVEC::value_type RealType;
  return v <= maxRegular<RealType> && v >= -maxRegular<RealType>;
}

// Normal result, |x| <= maxRegular: the neighbours are the next integers
// of the representation, finite
template<class REALVEC>
inline typename REALVEC::mask_type regularResult (const REALVEC& x) {
  typedef typename REALVEC::value_type RealType;
  return inRange(x, std::numeric_limits<RealType>::min(), maxRegular<RealType>);
}

// Float with the sign of e (finite), zero if e is zero, not flushed to zero:
// e scaled up then clamped to [-1, 1]
template<class DOUBLEVEC>
inline Vec<float, DOUBLEVEC::size()> signToFloat (const DOUBLEVEC& e) {
  return convert<float>(clamp(e * 0x1p1000, -1., 1.));
}


/*--- Operations: nearest result, regular lanes, (sign of the) error ---*/
// The functions of an operation take its nbArgs arguments (a, b...), then
// the nearest result x for regular, signError and error.
// Scalar: the scalar operator ; nbArgs: its number of arguments ; pack:
// arguments of a lane for the scalar classes (vr_packArg keeps references:
// the arrays must outlive it) ; error: the error (nearness) ; signError: a
// value with the sign of the error, defined only when it is cheaper than
// the error (the error itself otherwise, BaseOp).

// Common part of the operations. DERIVED: the operation (CRTP)
template<class DERIVED, class REALTYPE, int N, class SCALAR>
struct BaseOp {
  typedef Vec<REALTYPE, N> RealVec;
  typedef SCALAR Scalar;
  typedef typename Scalar::PackArgs PackArgs;
  static constexpr int nbArgs = PackArgs::nb;
  typedef std::array<RealVec, nbArgs> Args; // the arguments of the N lanes
  // arguments of one lane, from the arrays of the arguments of the N lanes
  static PackArgs pack (const REALTYPE (&argsv)[nbArgs][N], int lane) {
    return packLane(argsv, lane, std::make_index_sequence<nbArgs>());
  }
  // by default, the value with the sign of the error is the error itself
  template<class... ARGS>
  static RealVec signError (const ARGS&... argsAndX) { return DERIVED::error(argsAndX...); }
private:
  template<size_t... I>
  static PackArgs packLane (const REALTYPE (&argsv)[nbArgs][N], int lane, std::index_sequence<I...>) {
    return PackArgs(argsv[I][lane]...);
  }
};

// a - x*b, exact for the regular lanes of the division
template<class REALVEC>
inline REALVEC divRemainder (const REALVEC& a, const REALVEC& b, const REALVEC& x) {
  return vecFma(REALVEC(-x), b, a);
}

// a - x*x, exact for the regular lanes of the square root
template<class REALVEC>
inline REALVEC sqrtRemainder (const REALVEC& a, const REALVEC& x) {
  return vecFma(REALVEC(-x), x, a);
}

template<class REALTYPE, int N>
struct AddOp : BaseOp<AddOp<REALTYPE, N>, REALTYPE, N, ::AddOp<REALTYPE>> {
  typedef Vec<REALTYPE, N> RealVec;
  static RealVec nearestOp (const RealVec& a, const RealVec& b) { return a + b; }
  static Mask<REALTYPE, N> regular (const RealVec& a, const RealVec& b, const RealVec& x) {
    return bounded(a) && bounded(b) && regularResult(x);
  }
  static RealVec error (const RealVec& a, const RealVec& b, const RealVec& x) {
    const RealVec z = x - a; // ::AddOp::error (TwoSum)
    return (a - (x - z)) + (b - z);
  }
};

template<class REALTYPE, int N>
struct SubOp : BaseOp<SubOp<REALTYPE, N>, REALTYPE, N, ::SubOp<REALTYPE>> {
  typedef Vec<REALTYPE, N> RealVec;
  static RealVec nearestOp (const RealVec& a, const RealVec& b) { return a - b; }
  static Mask<REALTYPE, N> regular (const RealVec& a, const RealVec& b, const RealVec& x) {
    return bounded(a) && bounded(b) && regularResult(x);
  }
  static RealVec error (const RealVec& a, const RealVec& b, const RealVec& x) {
    const RealVec mb = -b; // ::SubOp::error
    const RealVec z = x - a;
    return (a - (x - z)) + (mb - z);
  }
};

template<class REALTYPE, int N> struct MulOp;

template<int N>
struct MulOp<double, N> : BaseOp<MulOp<double, N>, double, N, ::MulOp<double>> {
  typedef Vec<double, N> RealVec;
  static RealVec nearestOp (const RealVec& a, const RealVec& b) { return a * b; }
  static Mask<double, N> regular (const RealVec& a, const RealVec& b, const RealVec& x) {
    return inRange(x, exactErrorLimit<double>, maxRegular<double>);
  }
  static RealVec error (const RealVec& a, const RealVec& b, const RealVec& x) {
    return vecFma(a, b, RealVec(-x)); // ErrorForMul (FMA)
  }
};

template<int N>
struct MulOp<float, N> : BaseOp<MulOp<float, N>, float, N, ::MulOp<float>> {
  typedef Vec<float, N> RealVec;
  typedef Vec<double, N> DoubleVec;
  static RealVec nearestOp (const RealVec& a, const RealVec& b) { return a * b; }
  static Mask<float, N> regular (const RealVec& a, const RealVec& b, const RealVec& x) {
    return regularResult(x);
  }
  static RealVec signError (const RealVec& a, const RealVec& b, const RealVec& x) {
    // SignErrorForMul<float>: exact error in double, hence no limit
    // on the arguments ; faster in AVX than the error in float, which would
    // need exactErrorLimit<float> (vecBench.sh)
    return signToFloat(vecFma(convert<double>(a), convert<double>(b), DoubleVec(-convert<double>(x))));
  }
  // ::MulOp<float>::error: ErrorForMul<float>, in float
  static RealVec error (const RealVec& a, const RealVec& b, const RealVec& x) { return vecFma(a, b, RealVec(-x)); }
};

template<class REALTYPE, int N> struct DivOp;

template<int N>
struct DivOp<double, N> : BaseOp<DivOp<double, N>, double, N, ::DivOp<double>> {
  typedef Vec<double, N> RealVec;
  static RealVec nearestOp (const RealVec& a, const RealVec& b) { return a / b; }
  static Mask<double, N> regular (const RealVec& a, const RealVec& b, const RealVec& x) {
    // remainder exact in double (exactErrorLimit<double>, vr_op.hxx);
    // smaller dividends: scalar operators (remainder of shifted values)
    return regularResult(x) && atLeast(a, exactErrorLimit<double>);
  }
  static RealVec signError (const RealVec& a, const RealVec& b, const RealVec& x) {
    // SignErrorForDiv<double>: remainder of the division, with the sign of b
    const RealVec r = divRemainder(a, b, x);
    RealVec res = r;
    stdx::where(b <= 0, res) = -r;
    return res;
  }
  static RealVec error (const RealVec& a, const RealVec& b, const RealVec& x) { return divRemainder(a, b, x) / b; }
};

template<int N>
struct DivOp<float, N> : BaseOp<DivOp<float, N>, float, N, ::DivOp<float>> {
  typedef Vec<float, N> RealVec;
  static RealVec nearestOp (const RealVec& a, const RealVec& b) { return a / b; }
  static Mask<float, N> regular (const RealVec& a, const RealVec& b, const RealVec& x) {
    // remainder exact in float (exactErrorLimit<float>, vr_op.hxx);
    // smaller dividends: scalar operators (remainder in double). No upper
    // bound: with a regular quotient, the remainder computed with a FMA
    // neither overflows nor is rounded
    return regularResult(x) && atLeast(a, exactErrorLimit<float>);
  }
  static RealVec signError (const RealVec& a, const RealVec& b, const RealVec& x) {
    // SignErrorForDiv<float>: b or -b with the sign of the remainder,
    // 0 if it is zero (only the sign is used: sign of the remainder times
    // the sign of b, b being finite and non-zero)
    const RealVec r = clamp(divRemainder(a, b, x) * 0x1p100f, -1.f, 1.f);
    return r * clamp(b * 0x1p100f, -1.f, 1.f);
  }
  static RealVec error (const RealVec& a, const RealVec& b, const RealVec& x) { return divRemainder(a, b, x) / b; }
};

template<class REALTYPE, int N> struct SqrtOp;

template<int N>
struct SqrtOp<double, N> : BaseOp<SqrtOp<double, N>, double, N, ::SqrtOp<double>> {
  typedef Vec<double, N> RealVec;
  static RealVec nearestOp (const RealVec& a) { return vecSqrt(a); }
  static Mask<double, N> regular (const RealVec& a, const RealVec& x) {
    return a >= std::numeric_limits<double>::min() && a <= maxRegular<double>;
  }
  static RealVec signError (const RealVec& a, const RealVec& x) {
    return sqrtRemainder(a, x); // SignErrorForSqrt<double>
  }
  static RealVec error (const RealVec& a, const RealVec& x) { return sqrtRemainder(a, x) / (2. * x); }
};

template<int N>
struct SqrtOp<float, N> : BaseOp<SqrtOp<float, N>, float, N, ::SqrtOp<float>> {
  typedef Vec<float, N> RealVec;
  static RealVec nearestOp (const RealVec& a) { return vecSqrt(a); }
  static Mask<float, N> regular (const RealVec& a, const RealVec& x) {
    // remainder exact in float (exactErrorLimit<float>, vr_op.hxx);
    // smaller arguments: scalar operators (remainder in double)
    return a >= exactErrorLimit<float> && a <= maxRegular<float>;
  }
  static RealVec signError (const RealVec& a, const RealVec& x) {
    return sqrtRemainder(a, x); // SignErrorForSqrt<float>
  }
  // ::SqrtOp<float>::error: the remainder in float, divided by 2*x in double
  static RealVec error (const RealVec& a, const RealVec& x) {
    return convert<float>(convert<double>(sqrtRemainder(a, x)) / (2. * convert<double>(x)));
  }
};

/*--- Rounding modes: lanes which take their neighbour ---*/
// MODE::takesNeighbour(lanes) returns the mask of the lanes which take the
// neighbour of x on the side of the error.
// MODE::needsError: lanes.e is the error, a value with its sign otherwise.
// MODE::draws: the mode draws random bits for the inexact lanes; apply
// calls takesNeighbour only if one lane is inexact (no draw for exact
// operations).

// What a mode reads, for the N lanes of the vector operation VECOP
template<class VECOP>
struct Lanes {
  typedef VECOP VecOp;
  typedef typename VecOp::RealVec RealVec;
  typedef typename RealVec::value_type RealType;
  static constexpr int N = RealVec::size();
  typedef typename vr_bits<RealType>::Int Int;
  typedef Mask<Int, N> IntMask; // mask of the integer representations
  // arguments of the operation: read by LaneRounding only, to rebuild the
  // arguments of a lane for the scalar draw (hash of the _det modes)
  const typename VecOp::Args& args;
  const RealVec& x;  // nearest result
  const RealVec& e;  // error, or a value with its sign
  const IntVec<RealType, N> xInt; // integer representation of x
  // Masks of the lanes (read on the integer representations, see above):
  IntMask positiveError;  // error > 0 (asInt(e) > 0)
  IntMask negativeError;  // error < 0 (asInt(-e) > 0); both false: exact lane
  IntMask positiveResult; // x > 0 ; false: x < 0 (x is not zero on a regular lane)
  Lanes (const typename VecOp::Args& vargs, const RealVec& vx, const RealVec& ve)
    : args(vargs), x(vx), e(ve), xInt(asInt(vx)),
      positiveError(asInt(ve) > Int(0)),
      negativeError(asInt(RealVec(-ve)) > Int(0)),
      positiveResult(xInt > Int(0)) {}
  IntMask inexact () const { return positiveError || negativeError; }
};

// Step to the neighbour of x on the side of the error: +1 on the
// representation (away from zero) when the error has the sign of the
// result, -1 (toward zero) otherwise
template<class REALTYPE, int N>
inline IntVec<REALTYPE, N> neighbourStep (const Mask<typename vr_bits<REALTYPE>::Int, N>& positiveError,
                                          const Mask<typename vr_bits<REALTYPE>::Int, N>& positiveResult) {
  typedef typename vr_bits<REALTYPE>::Int Int;
  IntVec<REALTYPE, N> step(Int(-1));
  stdx::where(positiveResult == positiveError, step) = Int(1);
  return step;
}

// Difference between the neighbour of x on the side of the error and x:
// exact, with the sign of the error
template<class LANES>
inline typename LANES::RealVec neighbourGap (const LANES& l) {
  typedef typename LANES::RealType RealType;
  constexpr int N = LANES::N;
  return asReal<RealType, N>(l.xInt + neighbourStep<RealType, N>(l.positiveError, l.positiveResult)) - l.x;
}

struct RoundingUpward {
  static constexpr bool needsError = false;
  static constexpr bool draws = false;
  template<class LANES>
  static typename LANES::IntMask takesNeighbour (const LANES& l) { return l.positiveError; }
};

struct RoundingDownward {
  static constexpr bool needsError = false;
  static constexpr bool draws = false;
  template<class LANES>
  static typename LANES::IntMask takesNeighbour (const LANES& l) { return l.negativeError; }
};

struct RoundingZero {
  static constexpr bool needsError = false;
  static constexpr bool draws = false;
  template<class LANES>
  static typename LANES::IntMask takesNeighbour (const LANES& l) {
    return (l.positiveError && !l.positiveResult) || (l.negativeError && l.positiveResult);
  }
};

struct RoundingAwayZero {
  static constexpr bool needsError = false;
  static constexpr bool draws = false;
  template<class LANES>
  static typename LANES::IntMask takesNeighbour (const LANES& l) {
    return (l.positiveError && l.positiveResult) || (l.negativeError && !l.positiveResult);
  }
};

/* Modes with a draw: RAND is the class of the draw of the scalar rounding
   mode (vr_rand_implem.h, vr_rand_p), the same as the generator gives it:
   vr_simd::RoundingNearness<vr_rand_det<DivOp<double>>> draws as
   ::RoundingNearness<DivOp<double>, vr_rand_det<DivOp<double>>>.
   By default, the decision is taken lane by lane (LaneRounding, below). */
template<class DECIDE> struct LaneRounding;
template<class RAND> struct DecideRandom;
template<class RAND> struct DecidePRandom;
template<class RAND> struct DecideNearness;
template<class RAND> struct DecideSNearness;

template<class RAND>
struct RoundingRandom : LaneRounding<DecideRandom<RAND>> {};
template<class RAND>
using RoundingPRandom = LaneRounding<DecidePRandom<RAND>>;
template<class RAND>
using RoundingNearness = LaneRounding<DecideNearness<RAND>>;
template<class RAND>
using RoundingSNearness = LaneRounding<DecideSNearness<RAND>>;

// random with the generator: one bit of vr_rand_bool per inexact lane, in
// the order of the lanes, drawn in one call (vr_rand_mask); the lane keeps
// the nearest result when its bit is 1
template<class OP>
struct RoundingRandom<vr_rand_prng<OP>> {
  static constexpr bool needsError = false;
  static constexpr bool draws = true;
  template<class LANES>
  static typename LANES::IntMask takesNeighbour (const LANES& l) {
    typedef typename LANES::Int Int;
    constexpr int N = LANES::N;
    const typename LANES::IntMask inexact = l.inexact();
    const uint32_t keep = vr_rand_mask(&vr_rand, maskToLaneBits<Int, N>(inexact));
    return inexact && !laneBitsToMask<Int, N>(keep);
  }
};

/* Modes whose decision is taken lane by lane, in the order of the lanes,
   for the inexact lanes only (as the scalar operators draw):
   DECIDE::takesNeighbour returns whether the lane takes its neighbour,
   with the same random draw and the same expression as the scalar
   rounding (vr_roundingOp.hxx). The arguments, the error and u
   (neighbourGap) come from the vector computation.
   Neither the decisions nor the loop branch on the sign of the error or
   on the decision: both are random, and the mispredictions of such
   branches cost up to 40% of the nearness mode (perf stat, Haswell). */
template<class DECIDE>
struct LaneRounding {
  static constexpr bool needsError = DECIDE::needsError;
  static constexpr bool draws = true;
  template<class LANES>
  static typename LANES::IntMask takesNeighbour (const LANES& l) {
    typedef typename LANES::VecOp VecOp;
    typedef typename LANES::RealType RealType;
    typedef typename LANES::Int Int;
    constexpr int N = LANES::N;
    RealType argsv[VecOp::nbArgs][N];
    RealType uv[N], ev[N];
    for (int k = 0; k < VecOp::nbArgs; ++k) {
      store(l.args[k], argsv[k]);
    }
    store(neighbourGap(l), uv);
    store(l.e, ev);
    uint32_t res = 0;
    for (uint32_t inexact = maskToLaneBits<Int, N>(l.inexact()); inexact != 0; inexact &= inexact - 1) {
      const int lane = __builtin_ctz(inexact);
      // without branch on the decision (random)
      res |= uint32_t(DECIDE::takesNeighbour(VecOp::pack(argsv, lane), uv[lane], ev[lane])) << lane;
    }
    return laneBitsToMask<Int, N>(res);
  }
};

// ::RoundingRandom with a deterministic draw (vr_rand_det, vr_rand_comdet):
// the nearest result is kept when the bit is 1
template<class RAND>
struct DecideRandom {
  static constexpr bool needsError = false;
  template<class PACKARGS, class REALTYPE>
  static bool takesNeighbour (const PACKARGS& p, REALTYPE u, REALTYPE error) {
    return !RAND::randBool(&vr_rand, p);
  }
};

// ::RoundingPRandom: nextAfter (positive error) if the bit is 0, nextPrev
// (negative error) if the bit is 1
template<class RAND>
struct DecidePRandom {
  static constexpr bool needsError = false;
  template<class PACKARGS, class REALTYPE>
  static bool takesNeighbour (const PACKARGS& p, REALTYPE u, REALTYPE error) {
    const bool bit = RAND::randBool(&vr_rand, p);
    return error > 0 ? !bit : bit;
  }
};

// ::RoundingNearness: probability of the neighbour proportional to the error
template<class RAND>
struct DecideNearness {
  static constexpr bool needsError = true;
  template<class PACKARGS, class REALTYPE>
  static bool takesNeighbour (const PACKARGS& p, REALTYPE u, REALTYPE error) {
    // ratio*u and error have the same sign: !(ratio*u > error) for a
    // positive error, !(ratio*u < error) for a negative one
    const auto r = RAND::randRatio(&vr_rand, p) * u;
    return !(__builtin_fabs(r) > __builtin_fabs(error));
  }
};

// ::RoundingSNearness (scomdet: sign-symmetric draw)
template<class RAND>
struct DecideSNearness {
  static constexpr bool needsError = true;
  template<class PACKARGS, class REALTYPE>
  static bool takesNeighbour (const PACKARGS& p, REALTYPE u, REALTYPE error) {
    // both products, in their precisions (double for the positive error),
    // then a selection: same sign comparison as DecideNearness
    const auto ratio = RAND::randRatio(&vr_rand, p);
    const double positive = (1. - ratio) * u;
    const auto negative = ratio * u;
    const double r = error > 0 ? positive : negative;
    return !(__builtin_fabs(r) > __builtin_fabs(error));
  }
};

#ifdef VERROU_VECTOR_RNG
/*--- Vector generator (--enable-verrou-vector-rng) ---*/
// Modes random, nearness and prandom with their own draws: 4 streams of
// xoshiro256++ in a vector register (vr_rand.vec_), one step per vector
// operation. Reproducible with the same seed (and the same thread and fork
// seeds), but the draws differ from the scalar operators': the results are
// not those of the version without this option.

typedef Vec<uint64_t, 4> RngWords;

inline RngWords rotl (const RngWords& x, int k) {
  return (x << k) | (x >> (64 - k));
}

// One step of the 4 streams: 4 words of 64 random bits (vec_ is not aligned
// on 32 bytes: unaligned loads and stores)
inline RngWords vectorRandom () {
  RngWords s0(vr_rand.vec_[0], stdx::element_aligned);
  RngWords s1(vr_rand.vec_[1], stdx::element_aligned);
  RngWords s2(vr_rand.vec_[2], stdx::element_aligned);
  RngWords s3(vr_rand.vec_[3], stdx::element_aligned);
  const RngWords result = rotl(s0 + s3, 23) + s0;
  const RngWords t = s1 << 17;
  s2 ^= s0;
  s3 ^= s1;
  s1 ^= s2;
  s0 ^= s3;
  s2 ^= t;
  s3 = rotl(s3, 45);
  s0.copy_to(vr_rand.vec_[0], stdx::element_aligned);
  s1.copy_to(vr_rand.vec_[1], stdx::element_aligned);
  s2.copy_to(vr_rand.vec_[2], stdx::element_aligned);
  s3.copy_to(vr_rand.vec_[3], stdx::element_aligned);
  return result;
}

// N random integers (the first N*sizeof(INT) bytes of one step)
template<class INT, int N>
inline Vec<INT, N> randomLanes () {
  static_assert(N * sizeof(INT) <= 32, "one step of the vector generator: 32 bytes");
  uint64_t words[4] __attribute__((aligned(32)));
  vectorRandom().copy_to(words, stdx::vector_aligned);
  INT lanes[N];
  __builtin_memcpy(lanes, words, sizeof(lanes));
  return load<INT, N>(lanes);
}

// N random ratios in [0, 1): random mantissa of [1, 2), minus 1
template<class REALTYPE, int N>
inline Vec<REALTYPE, N> randomRatios () {
  typedef typename vr_bits<REALTYPE>::Int Int;
  const IntVec<REALTYPE, N> r = randomLanes<Int, N>();
  if constexpr (sizeof(REALTYPE) == 8) {
    const IntVec<REALTYPE, N> mantissa = (r >> 12) & Int(0x000fffffffffffffLL);
    return asReal<REALTYPE, N>(mantissa | asInt(Vec<double, N>(1.))) - 1.;
  } else {
    const IntVec<REALTYPE, N> mantissa = (r >> 9) & Int(0x007fffff);
    return asReal<REALTYPE, N>(mantissa | asInt(Vec<float, N>(1.f))) - 1.f;
  }
}

// Mask of the integer representations from a mask m of the vector of
// floating-point values REALVEC (the ABI of their masks differ)
template<class REALVEC>
inline Mask<typename vr_bits<typename REALVEC::value_type>::Int, REALVEC::size()> intMask (const typename REALVEC::mask_type& m) {
  typedef typename REALVEC::value_type RealType;
  REALVEC v(RealType(0));
  stdx::where(m, v) = RealType(1);
  return asInt(v) != typename vr_bits<RealType>::Int(0);
}

// random: the inexact lanes whose random bit (sign of the integer) is 0
// take their neighbour
struct RoundingRandomVecRng {
  static constexpr bool needsError = false;
  static constexpr bool draws = true;
  template<class LANES>
  static typename LANES::IntMask takesNeighbour (const LANES& l) {
    typedef typename LANES::Int Int;
    return l.inexact() && (randomLanes<Int, LANES::N>() >= Int(0));
  }
};

// nearness: the lane takes the neighbour nb with the probability
// |error| / |nb - x| (::RoundingNearness)
struct RoundingNearnessVecRng {
  static constexpr bool needsError = true;
  static constexpr bool draws = true;
  template<class LANES>
  static typename LANES::IntMask takesNeighbour (const LANES& l) {
    typedef typename LANES::RealVec RealVec;
    typedef typename LANES::RealType RealType;
    constexpr int N = LANES::N;
    const RealVec u = neighbourGap(l);
    const RealVec ratio = randomRatios<RealType, N>();
    // keep x if ratio * |u| > |error|
    const auto keep = (l.e > RealType(0) && ratio * u > l.e) || (l.e < RealType(0) && ratio * u < l.e);
    return l.inexact() && !intMask<RealVec>(keep);
  }
};

// Threshold t of type REALTYPE with (ratio < t) == (ratio < p) for every
// ratio of type REALTYPE, as vr_rand_p compares a ratio to the double p: p
// itself for double, the smallest float >= p for float (p in [0, 1], no
// float lies in [p, t)): exact, without converting the ratios to double.
template<class REALTYPE>
inline REALTYPE ratioThreshold (double p) {
  if constexpr (sizeof(REALTYPE) == sizeof(double)) {
    return p;
  } else {
    const float t = float(p);
    if (double(t) < p) {
      return vr_bitCast<float>(vr_bitCast<uint32_t>(t) + 1u); // t >= 0
    }
    return t;
  }
}

// prandom: bit = ratio < p ; positive error: neighbour if the bit is 0,
// negative error: neighbour if the bit is 1 (::RoundingPRandom)
struct RoundingPRandomVecRng {
  static constexpr bool needsError = false;
  static constexpr bool draws = true;
  template<class LANES>
  static typename LANES::IntMask takesNeighbour (const LANES& l) {
    typedef typename LANES::RealVec RealVec;
    typedef typename LANES::RealType RealType;
    const auto bit = intMask<RealVec>(randomRatios<RealType, LANES::N>() < ratioThreshold<RealType>(vr_rand.p));
    return (l.positiveError && !bit) || (l.negativeError && bit);
  }
};
#endif // VERROU_VECTOR_RNG

/* res = VECOP(args) rounded with MODE, for N lanes: one pointer per
   argument of the operation, apply<...>({a, b}, res) ; apply<...>({a}, res)
   for sqrt. Returns false without writing res if a lane is not regular. */
template<template<class, int> class VECOP, class MODE, class REALTYPE, int N, size_t NB>
inline bool apply (const REALTYPE* const (&pargs)[NB], REALTYPE* pres) {
  typedef VECOP<REALTYPE, N> VecOp;
  typedef typename VecOp::RealVec RealVec;
  typedef typename vr_bits<REALTYPE>::Int Int;
  static_assert(NB == VecOp::nbArgs, "one pointer per argument of the operation");
  typename VecOp::Args args;
  for (size_t k = 0; k < NB; ++k) {
    args[k] = load<REALTYPE, N>(pargs[k]);
  }
  // the functions of VecOp, called with the arguments (then x)
  const RealVec x = std::apply([](const auto&... arg) { return VecOp::nearestOp(arg...); }, args);
  const auto regular = std::apply([&x](const auto&... arg) { return VecOp::regular(arg..., x); }, args);
  if (__builtin_expect(!stdx::all_of(regular), 0)) { // rare: scalar fallback
    return false;
  }
  const RealVec e = std::apply([&x](const auto&... arg) {
      if constexpr (MODE::needsError) {
        return VecOp::error(arg..., x);
      } else {
        return VecOp::signError(arg..., x);
      }
    }, args);
  const Lanes<VecOp> lanes(args, x, e);
#ifdef PROFILING_EXACT
  vr_NumOp += N;
  vr_NumExactOp += N - stdx::popcount(lanes.inexact());
#endif
  if constexpr (MODE::draws) {
    if (stdx::none_of(lanes.inexact())) {
      store(x, pres); // exact operation (frequent: Sterbenz): no draw
      return true;
    }
  }
  IntVec<REALTYPE, N> step(Int(0));
  stdx::where(MODE::takesNeighbour(lanes), step) = neighbourStep<REALTYPE, N>(lanes.positiveError, lanes.positiveResult);
  store(asReal<REALTYPE, N>(lanes.xInt + step), pres);
  return true;
}

} // namespace vr_simd
