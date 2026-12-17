
/*--------------------------------------------------------------------*/
/*--- Verrou: a FPU instrumentation tool.                          ---*/
/*--- Implementation of error estimation for all FP operations     ---*/
/*---                                                    vr_op.hxx ---*/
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

#include "vr_isNan.hxx"
#include "vr_sqrt.hxx"
#include "cmath"
#include "vr_fma.hxx"
#include <algorithm>
#include <type_traits>

enum opHash : uint32_t{
  addHash=0,
  subHash=1,
  mulHash=2,
  divHash=3,
  maddHash=4,
  castHash=5,
  sqrtHash=6,
  nbOpHash=7
};

enum typeHash : uint32_t{
  floatHash=0,
  doubleHash=1,
  otherHash=2,
  nbTypeHash=3
};


template<class>
inline uint32_t getTypeHash(){return typeHash::otherHash;}
template<>
inline uint32_t getTypeHash<float>(){return typeHash::floatHash;}
template<>
inline uint32_t getTypeHash<double>(){return typeHash::doubleHash;}



template<class REALTYPE, int NB>
struct vr_packArg;

// Result of an error-free transformation (twoSum, twoProd, split):
// value + error = exact result
template<class REALTYPE>
struct vr_twoTerms{
  REALTYPE value;
  REALTYPE error;
};

template<class REALTYPE>
inline REALTYPE absOf(const REALTYPE& x){
  return x>=0 ? x : -x;
}

// -1, 0 or 1 in REALTYPE: sign of an error which may underflow in REALTYPE
template<class REALTYPE, class ERRORTYPE>
inline REALTYPE signOf(const ERRORTYPE& e){
  return e>0 ? REALTYPE(1) : (e<0 ? REALTYPE(-1) : REALTYPE(0));
}

// Error near the underflow, in double: each factor a, b below 1 in absolute
// value is multiplied by vr_smallFactorShift, and the values of others (the
// result, the addend) with it. Exact: the scaled values do not overflow when
// the product is small. Returns the number of scaled factors.
constexpr double vr_smallFactorShift = 0x1p600;

template<class... OTHERS>
inline int scaleUpSmallFactors(double& a, double& b, OTHERS&... others){
  int nbShift=0;
  if(a < 1. && a > -1.){
    a*=vr_smallFactorShift; ((others*=vr_smallFactorShift), ...); nbShift++;
  }
  if(b < 1. && b > -1.){
    b*=vr_smallFactorShift; ((others*=vr_smallFactorShift), ...); nbShift++;
  }
  return nbShift;
}


/*
 * takes a real number and returns a uint64_t by reinterpreting its bits, NOT casting it
 * used by the getHash function in the vr_packArg classes
 */
template<class REALTYPE>
inline uint64_t realToUint64_reinterpret_cast(const REALTYPE x)
{
    // insures we have a 64 bits representation
    double x_double = static_cast<double>(x);
    // transmute it to a uint64 by reinterpreting its bits
    // WARNING: this is considered undefined behaviour by the standard
    return *reinterpret_cast<uint64_t*>(&x_double);
}


inline uint32_t realToUint32_reinterpret_cast(const float x)
{
    // insures we have a 64 bits representation
    float x_float = static_cast<float>(x);
    // transmute it to a uint64 by reinterpreting its bits
    // WARNING: this is considered undefined behaviour by the standard
    return *reinterpret_cast<uint32_t*>(&x_float);
}

template<class REALTYPE>
struct vr_packArg<REALTYPE,1>{
  static constexpr int nb= 1;
  typedef REALTYPE RealType;

  inline vr_packArg(const RealType& v1):arg1(v1)
  {
  };


  inline void serialyzeDouble(double* res)const{
    res[0]=(double)arg1;
  }

  inline bool isOneArgNanInf()const{
    return isNanInf<RealType>(arg1);
  }

  const RealType& arg1;
};

template<class REALTYPE>
struct vr_packArg<REALTYPE,2>{
  static constexpr int nb= 2;
  typedef REALTYPE RealType;

  vr_packArg(const RealType& v1,const RealType& v2):arg1(v1),arg2(v2)
  {
  };

  inline void serialyzeDouble(double* res)const{
    res[0]=(double)arg1;
    res[1]=(double)arg2;
  }

  inline bool isOneArgNanInf()const{
    return (isNanInf<RealType>(arg1) || isNanInf<RealType>(arg2));
  }

  const RealType& arg1;
  const RealType& arg2;
};


template<class REALTYPE>
struct packargsIntReal{
public:

  static constexpr int nb= 2;
  typedef REALTYPE RealType;

  inline packargsIntReal(const int& v1, const REALTYPE& v2):arg1(v1),arg2(v2)
  {
  };


  inline void serialyzeDouble(double* res)const{
    res[0]=(double)arg1;
    res[1]=(double)arg2;
  }

  inline bool isOneArgNanInf()const{
    return isNanInf<RealType>(arg2);
  }

  const int& arg1;
  const RealType& arg2;
};



template<class REALTYPE>
struct vr_packArg<REALTYPE,3>{
  static constexpr int nb= 3;
  typedef REALTYPE RealType;

  vr_packArg(const RealType& v1,const RealType& v2,const RealType& v3):arg1(v1),arg2(v2),arg3(v3){
  };

  inline void serialyzeDouble(double* res)const{
    res[0]=(double)arg1;
    res[1]=(double)arg2;
    res[2]=(double)arg3;
  }

  inline bool isOneArgNanInf()const{
    return (isNanInf<RealType>(arg1) || isNanInf<RealType>(arg2) || isNanInf<RealType>(arg3) );
  }

  const RealType& arg1;
  const RealType& arg2;
  const RealType& arg3;
};

#include <algorithm>


template<class PACKARGS>
struct vr_storeFloat;

template<class REALTYPE>
struct vr_storeFloat<vr_packArg<REALTYPE,1> >{
  vr_storeFloat(const vr_packArg<REALTYPE,1>& p): arg1(p.arg1){
  }
  inline vr_packArg<float,1> getPack()const{
    return vr_packArg<float,1>(arg1);
  }

  const float arg1;
};


template<class REALTYPE>
struct vr_storeFloat<vr_packArg<REALTYPE, 2> >{
  vr_storeFloat(const vr_packArg<REALTYPE,2>& p): arg1(p.arg1 ),
						  arg2(p.arg2 ){
  }
  inline vr_packArg<float,2> getPack()const{
    return vr_packArg<float,2>(arg1,arg2);
  }
  const float arg1;
  const float arg2;
};

template<class REALTYPE>
struct vr_storeFloat<vr_packArg<REALTYPE, 3> >{
  vr_storeFloat(const vr_packArg<REALTYPE,3>& p): arg1(p.arg1 ),
						  arg2(p.arg2 ),
						  arg3(p.arg3 ){
  }
  inline vr_packArg<float,3> getPack()const{
    return vr_packArg<float,3>(arg1,arg2,arg3);
  }
  const float arg1;
  const float arg2;
  const float arg3;
};


template<class REALTYPE>
struct vr_storeFloat<packargsIntReal<REALTYPE> >{
  vr_storeFloat(const packargsIntReal<REALTYPE>& p):arg1(p.arg1),
						    arg2(p.arg2){
  }
  inline packargsIntReal<float> getPack()const{
    return packargsIntReal<float>(arg1,arg2);
  }

  const int arg1;
  const float arg2;
};



template<typename REAL> class SubOp;

template<typename REAL>
class AddOp{
public:
  typedef REAL RealType;
  typedef vr_packArg<RealType,2> PackArgs;
  typedef AddOp<float> FloatOp;
  typedef vr_packArg<float,2> FloatPackArgs;

  // zero_result_may_be_inexact (each operation): sameSignOfError may be
  // non-zero with a zero result (rounded to zero), the rounding modes then use
  // the safe versions of nextAfter, nextPrev (vr_nextUlp.hxx) and nextTool
  // (vr_roundingOp.hxx), which move the zero to the denormal on the side of
  // the error. False for add and sub (a zero result is exact) and sqrt (never
  // rounded to zero)
  static constexpr bool zero_result_may_be_inexact=false;

  static const char* OpName(){return "add";}
  static inline uint32_t getHash(){return (uint32_t)opHash::addHash * (uint32_t)typeHash::nbTypeHash + (uint32_t)getTypeHash<RealType>();}

  static inline RealType nearestOp (const PackArgs&  p) {
    const RealType & a(p.arg1);
    const RealType & b(p.arg2);
    return a+b;
  }

  static inline RealType error (const PackArgs& p, const RealType& x) {
    const RealType & a(p.arg1);
    const RealType & b(p.arg2);
    const RealType z=x-a;
    return ((a-(x-z)) + (b-z)); //algo TwoSum
  }

  static inline RealType sameSignOfError (const PackArgs& p,const RealType& c) {
    return AddOp<RealType>::error(p,c);
  }

  static inline bool isInfNotSpecificToNearest(const PackArgs&p){
    return p.isOneArgNanInf();
  }

  static inline void check(const PackArgs& p,const RealType & c){
  }

  static inline vr_twoTerms<RealType> twoSum(const RealType& a,const RealType& b){
    const PackArgs p(a,b);
    const RealType x=AddOp<REAL>::nearestOp(p);
    return {x, AddOp<REAL>::error(p,x)};
  }


  template<class RANDSCOM>
  static inline typename RANDSCOM::TypeOut hashCom(const RANDSCOM& r,const PackArgs& p){
    const auto [lo, hi] = std::minmax(p.arg1,p.arg2);
    const PackArgs pnew(lo, hi);
    const uint32_t hashOp(AddOp<RealType>::getHash());
    return r.hash(pnew, hashOp);
  }

  // hashScom: always inlined (one hash per branch of the signs: without it,
  // gcc does not inline it in the scalar operators, one call per operation)
  template<class RANDSCOM>
  static inline __attribute__((always_inline)) typename RANDSCOM::TypeOut hashScom(const RANDSCOM& r,const PackArgs& p){
    if( p.arg1 >0){//same sign
      if( p.arg2 >0){
	// p.arg1 >0  p.arg2 >0
	const uint32_t hashOp(AddOp<RealType>::getHash());
	const auto [lo, hi] = std::minmax(p.arg1,p.arg2);
	const PackArgs pnew(lo, hi);
	return r.hash(pnew, hashOp);
      }else{
	// p.arg1 >0  p.arg2 <0
	const uint32_t hashOp(SubOp<RealType>::getHash());
	const RealType mparg2(-p.arg2);
	const auto [lo, hi] = std::minmax(p.arg1,mparg2);
	const PackArgs pnew(lo, hi);
	return r.hash(pnew, hashOp);
      }
    }else{//p.arg1<0
      if( p.arg2 >0){
	// p.arg1 <0  p.arg2 >0
	const uint32_t hashOp(SubOp<RealType>::getHash());
	const RealType mparg1(-p.arg1);
	const auto [lo, hi] = std::minmax(mparg1,p.arg2);
	const PackArgs pnew(lo, hi);
	return r.hashBar(pnew, hashOp);
      }else{
	// p.arg1 <0  p.arg2 <0
	const uint32_t hashOp(AddOp<RealType>::getHash());
	const RealType mparg1(-p.arg1);
	const RealType mparg2(-p.arg2);
	const auto [lo, hi] = std::minmax(mparg1,mparg2);
	const PackArgs pnew(lo, hi);
	return r.hashBar(pnew,hashOp);
      }
    }
  }
};


template<typename REAL>
class SubOp{
public:
  typedef REAL RealType;
  typedef vr_packArg<RealType,2> PackArgs;
  typedef SubOp<float> FloatOp;
  typedef vr_packArg<float,2> FloatPackArgs;

  static constexpr bool zero_result_may_be_inexact=false;

  static const char* OpName(){return "sub";}
  static inline uint32_t getHash(){return (uint32_t)opHash::subHash * (uint32_t)typeHash::nbTypeHash + (uint32_t)getTypeHash<RealType>();}

  static inline RealType nearestOp (const PackArgs&  p) {
    const RealType & a(p.arg1);
    const RealType & b(p.arg2);
    return a-b;
  }

  static inline RealType error (const PackArgs& p, const RealType& x) {
    const RealType & a(p.arg1);
    const RealType & b(-p.arg2);
    const RealType z=x-a;
    return ((a-(x-z)) + (b-z)); //algo TwoSum
  }

  static inline bool isInfNotSpecificToNearest(const PackArgs&p){
    return p.isOneArgNanInf();
  }

  static inline RealType sameSignOfError (const PackArgs& p,const RealType& c) {
    return SubOp<RealType>::error(p,c);
  }


  static inline void check(const PackArgs& p,const RealType & c){
  }

  template<class RANDSCOM>
  static inline typename RANDSCOM::TypeOut hashCom(const RANDSCOM& r,const PackArgs& p){
    const uint32_t hashOp(SubOp<RealType>::getHash());
    return r.hash(p, hashOp);
  }

  template<class RANDSCOM>
  static inline typename RANDSCOM::TypeOut hashScom(const RANDSCOM& r, const PackArgs& p){
    const RealType p2(-p.arg2);
    return AddOp<RealType>::hashScom(r, PackArgs(p.arg1,p2));
  }

};




// Split of the error-free product without FMA (ErrorForMul, twoProd):
// - factor: 2^27+1 in double, 2^12+1 in float (half of the mantissa) ;
// - above limit, the split or the partial products of ErrorForMul may
//   overflow: the arguments are scaled by down (and 1/down).
template<class REALTYPE>
struct vr_split;

template<>
struct vr_split<double>{
  static constexpr double factor = 134217729;
  static constexpr double limit = 0x1p995;
  static constexpr double down = 0x1p-30;
};

template<>
struct vr_split<float>{
  static constexpr float factor = 4097;
  static constexpr float limit = 0x1p115f;
  static constexpr float down = 0x1p-14f;
};



template<class REALTYPE>
class ErrorForMul{
public:
  typedef REALTYPE RealType;
  static inline RealType apply(const RealType& a, const RealType& b, const RealType& x){
    /*Provient de "Accurate Sum and dot product" OGITA RUMP OISHI */
    if constexpr (vr_useFma) return vr_fma(a,b,-x);
    else return noFma(a,b,x);
  }

  // float: the error is exact in double (product of two floats), rounded once
  // to float as the FMA does. The split of dekker would underflow near the
  // denormals (wrong sign of the error: nearness, sr_monotonic).
  static inline float noFma(const float& a, const float& b, const float& x){
    return (float)((double)a*(double)b-(double)x);
  }

  static inline double noFma(const double& a, const double& b, const double& x){
    constexpr double small(1e-270);
    if(x < small && x > -small){
      // near the underflow (and zero results), the partial products of
      // dekker underflow: the arguments below 1 and x are scaled up
      // exactly (as in sameSignOfErrorForMul<double>), then the error is
      // scaled down (rounded, its sign kept or zero)
      double as=a, bs=b, xs=x;
      const int nbShift=scaleUpSmallFactors(as,bs,xs);
      double e=dekker(as,bs,xs);
      for(int i=0; i<nbShift; i++){
	e/=vr_smallFactorShift;
      }
      return e;
    }
    constexpr double limit(vr_split<double>::limit);
    constexpr double down(vr_split<double>::down);
    if(x > limit || x < -limit){
      // the largest argument and x are scaled down (exactly as they are large)
      const bool aIsLargest= absOf(a) >= absOf(b);
      return dekker(aIsLargest ? a*down : a, aIsLargest ? b : b*down, x*down)/down;
    }
    if(a > limit || a < -limit){
      // |b| < 1 : b can be scaled up exactly
      return dekker(a*down, b/down, x);
    }
    if(b > limit || b < -limit){
      return dekker(a/down, b*down, x);
    }
    return dekker(a,b,x);
  }

  static inline RealType dekker(const RealType& a, const RealType& b, const RealType& x){
    const auto [a1, a2] = ErrorForMul<RealType>::split(a);
    const auto [b1, b2] = ErrorForMul<RealType>::split(b);

    return (((a1*b1-x)+a1*b2+a2*b1)+a2*b2);
  }

  static inline vr_twoTerms<RealType> split(RealType a){
    constexpr RealType factor(vr_split<RealType>::factor);
    const RealType c=factor*a;
    const RealType x=(c-(c-a));
    return {x, a-x};
  }
};


// Multiplication, division and square root: above this absolute value of
// the result, the dividend or the argument, the error (remainder) computed
// in REALTYPE with a FMA does not underflow, hence is exact. The error of
// a*b is a multiple of ulp(a)*ulp(b) = 2^(e_a+e_b-2(p-1)) with e_a+e_b >=
// e_c-1, hence of 2^(k-2p+1) for |c| >= 2^k: 2^-147 in float, 2^-1072 in
// double, 4 times the smallest denormal (same bound for the remainders).
// Below, the float operators compute the error in double, where it is
// exact, and keep its sign only (unitTest/specialValues/test_directed.cxx:
// without it, the operations rounded near the underflow are not
// perturbed); the double ones shift the arguments. The SIMD operators
// (vr_simd_op.hxx) use the same limits for their regular lanes.
template<class REALTYPE> extern const REALTYPE exactErrorLimit;
template<> constexpr float exactErrorLimit<float> = 0x1p-100f;
template<> constexpr double exactErrorLimit<double> = 0x1p-967;

template<class REALTYPE>
class sameSignOfErrorForMul;

template<>
class sameSignOfErrorForMul<double>{
public:
  typedef double RealType;
  typedef vr_packArg<RealType,2> PackArgs;

  static inline RealType apply (const PackArgs& p,const RealType& c) {
    // Above exactErrorLimit the error does not underflow. Below it, the
    // product is small so the shifted values can not overflow.
    constexpr RealType limit(exactErrorLimit<RealType>);
    if(c >= limit || c <= -limit){
      return ErrorForMul<RealType>::apply(p.arg1,p.arg2,c);
    }
    RealType arg1=p.arg1;
    RealType arg2=p.arg2;
    RealType cshift=c;
    scaleUpSmallFactors(arg1,arg2,cshift);
    return ErrorForMul<RealType>::apply(arg1,arg2,cshift);
  };
};



template<>
class sameSignOfErrorForMul<float>{
public:
  typedef float RealType;
  typedef vr_packArg<RealType,2> PackArgs;

  static inline RealType apply (const PackArgs& p,const RealType& c) {
    if constexpr (vr_useFma){
      // |c| >= 2^-100: the error is a multiple of 2^(e_a+e_b-46) >= 2^-147,
      // exact in float (vr_simd_op.hxx: same limit)
      if(absOf(c) >= exactErrorLimit<float>){
	return vr_fma(p.arg1,p.arg2,-c);
      }
    }
    // error exact in double (product of two floats); its sign only: the
    // error itself may underflow in float
    const double p1d=(double)p.arg1;
    const double p2d=(double)p.arg2;
    const double cd=(double)c;

    return signOf<float>(ErrorForMul<double>::apply(p1d,p2d,cd));
  };
};


template<typename REAL>
class MulOp{
public:
  typedef REAL RealType;
  typedef vr_packArg<RealType,2> PackArgs;
  typedef MulOp<float> FloatOp;
  typedef vr_packArg<float,2> FloatPackArgs;

  static constexpr bool zero_result_may_be_inexact=true;

  static const char* OpName(){return "mul";}
  static inline uint32_t getHash(){return (uint32_t)opHash::mulHash * (uint32_t)typeHash::nbTypeHash + (uint32_t)getTypeHash<RealType>();}



  static inline RealType nearestOp (const PackArgs& p) {
    const RealType & a(p.arg1);
    const RealType & b(p.arg2);
    return a*b;
  };

  static inline RealType error (const PackArgs& p, const RealType& x) {
    const RealType & a(p.arg1);
    const RealType & b(p.arg2);
    return ErrorForMul<RealType>::apply(a,b,x);
  };

  static inline RealType sameSignOfError(const PackArgs& p,const RealType& c) {
    return sameSignOfErrorForMul<RealType>::apply(p,c);
  }

  static inline bool isInfNotSpecificToNearest(const PackArgs&p){
    return p.isOneArgNanInf();
  }

  static inline void check(const PackArgs& p,const RealType & c){
  };

  static inline vr_twoTerms<RealType> twoProd(const RealType& a,const RealType& b){
    const PackArgs p(a,b);
    const RealType x=MulOp<REAL>::nearestOp(p);
    return {x, MulOp<REAL>::error(p,x)};
  }

  template<class RANDSCOM>
  static inline typename RANDSCOM::TypeOut hashCom(const RANDSCOM& r,const PackArgs& p){
    const auto [lo, hi] = std::minmax(p.arg1,p.arg2);
    const PackArgs pnew(lo, hi);
    const uint32_t hashOp(MulOp<RealType>::getHash());
    return r.hash(pnew, hashOp);
  }


  template<class RANDSCOM>
  static inline __attribute__((always_inline)) typename RANDSCOM::TypeOut hashScom(const RANDSCOM& r, const PackArgs& p){
    const uint32_t hashOp(MulOp<RealType>::getHash());
    if( p.arg1 >0 ){
      if( p.arg2 >0 ){
	const auto [lo, hi] = std::minmax(p.arg1,p.arg2);
	const PackArgs pnew(lo, hi);
	return r.hash(pnew,hashOp);
      }else{
	const RealType mparg2(-p.arg2);
	const auto [lo, hi] = std::minmax(p.arg1,mparg2);
	const PackArgs pnew(lo, hi);
	return r.hashBar(pnew,hashOp);
      }
    }else{//p.arg1 <0
      if( p.arg2 >0){
	const RealType mparg1(-p.arg1);
	const auto [lo, hi] = std::minmax(mparg1,p.arg2);
	const PackArgs pnew(lo, hi);
	return r.hashBar(pnew,hashOp);
      }else{
	const RealType mparg1(-p.arg1);
	const RealType mparg2(-p.arg2);
	const auto [lo, hi] = std::minmax(mparg1,mparg2);
	const PackArgs pnew(lo, hi);
	return r.hash(pnew,hashOp);
      }
    }
  }

};



template<class REALTYPE>
class sameSignOfErrorForDiv{
public:
  typedef REALTYPE RealType;
  typedef vr_packArg<RealType,2> PackArgs;

  static inline RealType apply (const PackArgs& p,const RealType& c) {
    // Below exactErrorLimit the remainder may underflow : x and c are shifted
    constexpr RealType limit(exactErrorLimit<RealType>);
    constexpr RealType shift(0x1p500);
    const RealType & x(p.arg1);
    const RealType r= (x >= limit || x <= -limit) ? remainder(x,p.arg2,c) : remainder(x*shift,p.arg2,c*shift);
    return p.arg2>0 ? r : -r; // r*y could underflow
  };

  static inline RealType remainder (const RealType& x,const RealType& y,const RealType& c) {
    if constexpr (vr_useFma){
      return vr_fma(-c,y,x);
    }else{
      constexpr RealType limit(vr_split<RealType>::limit);
      if(x > limit || x < -limit){
	// c*y may overflow : x and the largest factor are scaled down (exactly as they are large)
	constexpr RealType down(vr_split<RealType>::down);
	if(absOf(c) >= absOf(y)){
	  return remainderDekker(x*down,y,c*down);
	}
	return remainderDekker(x*down,y*down,c);
      }
      return remainderDekker(x,y,c);
    }
  };

  static inline RealType remainderDekker (const RealType& x,const RealType& y,const RealType& c) {
    const auto [u, uu] = MulOp<RealType>::twoProd(c,y);
    return x-u-uu;
  };
};



template<>
class sameSignOfErrorForDiv<float>{
public:
  typedef float RealType;
  typedef vr_packArg<RealType,2> PackArgs;

  static inline RealType apply (const PackArgs& p,const RealType& c) {
    if constexpr (vr_useFma){
      // |x| >= 2^-100: c*y is a multiple of 2^(e_x-47) >= 2^-149, the remainder
      // computed in float is exact (vr_simd_op.hxx: same limit). Test and float
      // FMA: 3 to 4% faster than apply_double alone (vecBench, scalar div)
      if(absOf(p.arg1) >= exactErrorLimit<float>){
	return apply_float(p,c);
      }
    }
    return apply_double(p,c); // the remainder may underflow in float
  }

  // only above exactErrorLimit<float> (exact remainder), with FMA (template:
  // not instantiated without FMA, where vr_fma is not defined)
  template<bool FMA=vr_useFma>
  static inline RealType apply_float (const PackArgs& p,const RealType& c) {
    const RealType x(p.arg1);
    const RealType y(p.arg2);
    return signOfError(vr_fma(-c,y,x), y);
  };

  static inline RealType apply_double (const PackArgs& p,const RealType& c) {
    const double x((double)p.arg1);
    const double y((double) p.arg2);
    double r;
    if constexpr (vr_useFma) r=vr_fma(-(double)c,y,x);
    else r=x-(double)c*y; // c*y is exact in double
    return signOfError(r, p.arg2);
  };

  // sign of the error from the remainder r of x/y: y (finite, non-zero) or
  // -y with the sign of r, 0 if it is zero (r*y could underflow)
  template<class REMAINDERTYPE>
  static inline RealType signOfError (const REMAINDERTYPE& r, const RealType& y) {
    if(r>0){return y;}
    if(r<0){return -y;}
    return 0.;
  };
};



template<typename REAL>
class DivOp{
public:
  typedef REAL RealType;
  typedef vr_packArg<RealType,2> PackArgs;
  typedef DivOp<float> FloatOp;
  typedef vr_packArg<float,2> FloatPackArgs;

  static constexpr bool zero_result_may_be_inexact=true;

  static const char* OpName(){return "div";}
  static inline uint32_t getHash(){return (uint32_t)opHash::divHash * (uint32_t)typeHash::nbTypeHash + (uint32_t)getTypeHash<RealType>();}


  static RealType inline nearestOp (const PackArgs& p) {
    const RealType & a(p.arg1);
    const RealType & b(p.arg2);
    return a/b;
  };

  static inline RealType error (const PackArgs& p, const RealType& c) {
    const RealType & x(p.arg1);
    const RealType & y(p.arg2);
    if constexpr (vr_useFma){
      const RealType r=vr_fma(-c,y,x);
      return r/y;
    }else{
      const auto [u, uu] = MulOp<RealType>::twoProd(c,y);
      return ( x-u-uu)/y ;
    }
  };

  static inline RealType sameSignOfError (const PackArgs& p,const RealType& c) {
    return sameSignOfErrorForDiv<RealType>::apply(p,c);
  };

  static inline void check(const PackArgs& p,const RealType & c){
  };

  static inline bool isInfNotSpecificToNearest(const PackArgs&p){
    return (isNanInf<RealType>(p.arg1))||(p.arg2==RealType(0.));
  }

  template<class RANDSCOM>
  static inline typename RANDSCOM::TypeOut hashCom(const RANDSCOM& r,const PackArgs& p){
    const uint32_t hashOp(DivOp<RealType>::getHash());
    return r.hash(p, hashOp);
  }


  template<class RANDSCOM>
  static inline __attribute__((always_inline)) typename RANDSCOM::TypeOut hashScom(const RANDSCOM& r, const PackArgs& p){
    const uint32_t hashOp(DivOp::getHash());
    if( p.arg1 >0){
      if( p.arg2 >0){
	//p.arg1 >0  p.arg2 >0
	return r.hash(PackArgs(p.arg1, p.arg2), hashOp);
      }else{
	//p.arg1 >0  p.arg2 <0
	const RealType mparg2(- p.arg2);
	return r.hashBar(PackArgs(p.arg1, mparg2), hashOp);
      }
    }else{//p.arg1<0
      if( p.arg2 >0){
	const RealType mparg1(- p.arg1);
	return r.hashBar(PackArgs(mparg1, p.arg2), hashOp);
      }else{
	//p.arg1<0  p.arg2<0
	const RealType mparg1(- p.arg1);
	const RealType mparg2(- p.arg2);
	return r.hash(PackArgs(mparg1, mparg2), hashOp);
      }
    }
  }
};




template<typename REAL>
class MAddOp{
public:
  typedef REAL RealType;
  typedef vr_packArg<RealType,3> PackArgs;
  typedef MAddOp<float> FloatOp;
  typedef vr_packArg<float,3> FloatPackArgs;

  static constexpr bool zero_result_may_be_inexact=true;

  static const char* OpName(){return "madd";}
  static inline uint32_t getHash(){return (uint32_t)opHash::maddHash * (uint32_t)typeHash::nbTypeHash + (uint32_t)getTypeHash<RealType>();}

  static RealType inline nearestOp (const PackArgs& p) {
    if constexpr (vr_useFma){
      const RealType & a(p.arg1);
      const RealType & b(p.arg2);
      const RealType & c(p.arg3);
      return vr_fma(a,b,c);
    }else{
      return 0./0.;
    }
  };

  static inline RealType error (const PackArgs& p, const RealType& z) {
    if constexpr (std::is_same_v<RealType,float>){
      return (float)errorFloatInDouble(p,z);
    }else{
      return errorFma(p.arg1,p.arg2,p.arg3,z);
    }
  };

  //ErrFmaApp : Exact and Aproximated Error of the FMA By Boldo and Muller
  static inline RealType errorFma (const RealType& a, const RealType& x, const RealType& b, const RealType& z) {
    const auto [ph, pl] = MulOp<RealType>::twoProd(a,x);
    const auto [uh, ul] = AddOp<RealType>::twoSum(b,ph);

    const RealType t(uh-z);
    return (t+(pl+ul)) ;
  };

  // float: a*b exact in double, a*b+c exact as uh+ul, uh-z exact (Sterbenz):
  // the error rounded once, without underflow (products of floats >= 2^-298)
  static inline double errorFloatInDouble (const PackArgs& p, const float& z) {
    const double ph=(double)p.arg1*(double)p.arg2;
    const auto [uh, ul] = AddOp<double>::twoSum((double)p.arg3,ph);
    return (uh-(double)z)+ul;
  };

  // The error of the FMA may underflow (result rounded to zero or near the
  // underflow): only its sign is kept, computed without underflow
  static inline RealType sameSignOfError (const PackArgs& p,const RealType& z) {
    if constexpr (std::is_same_v<RealType,float>){
      return signOf<float>(errorFloatInDouble(p,z));
    }else{
      return sameSignOfErrorDouble(p,z);
    }
  };

  // double: pl of twoProd is exact while |a*b| >= 2^-860 (ulp(a)*ulp(b) >= 2^-1074)
  static inline double sameSignOfErrorDouble (const PackArgs& p,const double& z) {
    constexpr double limit(0x1p-860);
    const double a(p.arg1), b(p.arg2), c(p.arg3);
    const double ph(a*b);
    if(ph >= limit || ph <= -limit){
      return errorFma(a,b,c,z);
    }
    if(absOf(c) >= absOf(ph)*0x1p60){
      // |a*b| < ulp(c)/2: z==c, the error is the product
      if(a==0. || b==0.) return 0.;
      return ((a>0)==(b>0)) ? 1. : -1.;
    }
    // |c| and |z| below 2^-799: the arguments below 1, c and z are scaled up
    // exactly (no overflow), the scaled product has an exact pl
    double as(a), bs(b), cs(c), zs(z);
    scaleUpSmallFactors(as,bs,cs,zs);
    return errorFma(as,bs,cs,zs);
  };

  static inline void check(const PackArgs& p, const RealType& d){
  };

  static inline bool isInfNotSpecificToNearest(const PackArgs&p){
    return p.isOneArgNanInf();
  }

  template<class RANDSCOM>
  static inline typename RANDSCOM::TypeOut hashCom(const RANDSCOM& r,const PackArgs& p){
    const auto [lo, hi] = std::minmax(p.arg1,p.arg2);
    const vr_packArg<RealType,3> pnew(lo, hi, p.arg3);
    const uint32_t hashOp(MAddOp::getHash());
    return r.hash(pnew,hashOp);
  }

  template<class RANDSCOM>
  static inline __attribute__((always_inline)) typename RANDSCOM::TypeOut hashScom(const RANDSCOM& r,const PackArgs& p){
    if(p.arg3==0.){
      const vr_packArg<RealType,2> pnew(p.arg1, p.arg2);
      return MulOp<RealType>::hashScom(r,pnew);
    }
    /*  if(p.arg1==1.){
      const vr_packArg<RealType,2> pnew(p.arg2, p.arg3);
      return AddOp<RealType>::hashScom(r,pnew);
    }
    if(p.arg2==1.){
      const vr_packArg<RealType,2> pnew(p.arg1, p.arg3);
      return AddOp<RealType>::hashScom(r,pnew);
    }
    if(p.arg1==-1.){
      const RealType p2(-p.arg2);
      const vr_packArg<RealType,2> pnew(p2, p.arg3);
      return AddOp<RealType>::hashScom(r,pnew);
    }
    if(p.arg2==-1.){
      const RealType p1(-p.arg1);
      const vr_packArg<RealType,2> pnew(p1, p.arg3);
      return AddOp<RealType>::hashScom(r,pnew);
      }*/

    const uint32_t hashOp(MAddOp::getHash());
    if(p.arg1 >0){
      if(p.arg2 >0){
	const auto [lo, hi] = std::minmax(p.arg1,p.arg2);
	if(p.arg3 >0){
	  const vr_packArg<RealType,3> pnew(lo,hi,p.arg3);
	  //evenNumPositive: False
	  return r.hash( pnew,hashOp);
	}else{//p.arg3<0
	  //evenNumPositive: True
	  const vr_packArg<RealType,3> pnew(lo,hi,p.arg3);
	  return r.hashBar(pnew,hashOp);
	}
      }else{//p.arg2<0
	const RealType mparg2(-p.arg2);
	const auto [lo, hi] = std::minmax(p.arg1,mparg2);
	if(p.arg3 >0){
	  //evenNumPositive: True
	  const RealType mparg3(-p.arg3);
	  const vr_packArg<RealType,3> pnew(lo,hi,mparg3);
	  return r.hash(pnew,hashOp);
	}else{//p.arg3<0
	  //evenNumPositive: False
	  const RealType mparg3(-p.arg3);
	  const vr_packArg<RealType,3> pnew(lo,hi,mparg3);
	  return r.hashBar(pnew, hashOp);
	}
      }
    }else{//p.arg1<0
      const RealType mparg1(-p.arg1);
      if(p.arg2 >0){
	const auto [lo, hi] = std::minmax(mparg1,p.arg2);
	if(p.arg3 >0){
	  //evenNumPositive: True
	  const RealType mparg3(-p.arg3);
	  const vr_packArg<RealType,3> pnew(lo,hi,mparg3);
	  return r.hash(pnew,hashOp);
	}else{//p.arg3<0
	  //evenNumPositive: False
	  const RealType mparg3(-p.arg3);
	  const vr_packArg<RealType,3> pnew(lo,hi,mparg3);
	  return r.hashBar(pnew, hashOp);
	}
      }else{//p.arg1<0 p.arg2<0
	const RealType mparg2(-p.arg2);
	const auto [lo, hi] = std::minmax(mparg1,mparg2);
	if(p.arg3 >0){
	  //evenNumPositive: False
	  const vr_packArg<RealType,3> pnew(lo,hi,p.arg3);
	  return r.hash( pnew,hashOp);
	}else{//p.arg3<0
	  //evenNumPositive: True
	  const vr_packArg<RealType,3> pnew(lo,hi,p.arg3);
	  return r.hashBar(pnew,hashOp);
	}
      }
    }
  }
};



template<typename REALINPUT, typename REALOUTPUT>
class CastOp{
public:
  typedef REALINPUT RealTypeIn;
  typedef REALOUTPUT RealTypeOut;
  typedef RealTypeOut RealType;
  typedef vr_packArg<RealTypeIn,1> PackArgs;
  typedef CastOp<float,float> FloatOp;
  static constexpr bool zero_result_may_be_inexact=true;

  static const char* OpName(){return "cast";}
  static inline uint32_t getHash(){return (uint32_t)opHash::castHash * (uint32_t)typeHash::nbTypeHash + (uint32_t)getTypeHash<RealType>();}

  static inline RealTypeOut nearestOp (const PackArgs& p) {
    const RealTypeIn & in(p.arg1);
    return (RealTypeOut)in;
  };

  static inline RealTypeOut error (const PackArgs& p, const RealTypeOut& z) {
    const RealTypeIn & a(p.arg1);
    const RealTypeIn errorHo= a- (RealTypeIn)z;
    return (RealTypeOut) errorHo;
  };

  // sign of the error, exact in RealTypeIn: in RealTypeOut it may underflow
  // (result rounded to zero or near the underflow)
  static inline RealTypeOut sameSignOfError (const PackArgs& p,const RealTypeOut& c) {
    return signOf<RealTypeOut>(p.arg1 - (RealTypeIn)c);
  };

  static inline bool isInfNotSpecificToNearest(const PackArgs&p){
    return p.isOneArgNanInf();
  }

  static inline void check(const PackArgs& p, const RealTypeOut& d){
  };

  template<class RANDSCOM>
  static inline typename RANDSCOM::TypeOut hashCom(const RANDSCOM& r,const PackArgs& p){
    const uint32_t hashOp(CastOp::getHash());
    return r.hash(p, hashOp);
  }


  template<class RANDSCOM>
  static inline __attribute__((always_inline)) typename RANDSCOM::TypeOut hashScom(const RANDSCOM& r,const PackArgs& p){
    const uint32_t hashOp(CastOp::getHash());
    if( p.arg1 >0){
      return r.hash(p, hashOp);
    }else{
      const RealTypeIn mparg1(-p.arg1);  // RealType: type of the output
      return r.hashBar(PackArgs(mparg1), hashOp);
    }
  }

};


#ifdef    USE_VERROU_SQRT

template<class REALTYPE>
class sameSignOfErrorForSqrt{
public:
  typedef REALTYPE RealType;
  typedef vr_packArg<RealType,1> PackArgs;

  static inline RealType apply (const PackArgs& p,const RealType& c) {
    const RealType a(p.arg1) ;
    const RealType x(c);
    if constexpr (vr_useFma){
      return vr_fma(-x,x,a) ;
    }else{
      const auto [u, uu] = MulOp<RealType>::twoProd(x,x);
      return ((a-u)-uu);
    }
  };
};



template<>
class sameSignOfErrorForSqrt<float>{
public:
  typedef float RealType;
  typedef vr_packArg<RealType,1> PackArgs;

  static inline RealType apply (const PackArgs& p,const RealType& c) {
    if constexpr (vr_useFma){
      // a >= 2^-100: x*x is a multiple of 2^(e_a-47) >= 2^-149, the remainder
      // computed in float is exact (vr_simd_op.hxx: same limit)
      if(p.arg1 >= exactErrorLimit<float>){
	return apply_float(p,c);
      }
    }
    return apply_double(p,c); // the remainder may underflow in float
  }

  static inline RealType apply_double (const PackArgs& p,const RealType& c) {
    const double a(p.arg1) ;
    const double x(c);
    double res;
    if constexpr (vr_useFma){
      res=vr_fma(-x,x,a) ;
    }else{
      const auto [u, uu] = MulOp<double>::twoProd(x,x);
      res=(a-u)-uu;
    }
    if(res==0.) return 0.;
    if(res<0) return -1.;
    return 1.; //to avoid flush to zero during double to float cast
  };

  // only above exactErrorLimit<float> (exact remainder), with FMA (template:
  // not instantiated without FMA, where vr_fma is not defined)
  template<bool FMA=vr_useFma>
  static inline RealType apply_float (const PackArgs& p,const RealType& c) {
    const float a(p.arg1) ;
    const float x(c);
    return vr_fma(-x,x, a) ;
  };
};




template<typename REAL>
class SqrtOp{
public:
  typedef REAL RealType;
  typedef vr_packArg<RealType,1> PackArgs;
  typedef SqrtOp<float> FloatOp;
  typedef vr_packArg<float,1> FloatPackArgs;

  static constexpr bool zero_result_may_be_inexact=false;

  static const char* OpName(){return "sqrt";}
  static inline uint32_t getHash(){return (uint32_t)opHash::sqrtHash * (uint32_t)typeHash::nbTypeHash + (uint32_t)getTypeHash<RealType>();}

  static inline RealType nearestOp (const PackArgs& p) {
    return vr_sqrt<RealType>(p.arg1);
  };

  static inline RealType error (const PackArgs& p, const RealType& z) {
    const RealType & a(p.arg1);
    if constexpr (vr_useFma){
      return vr_fma(-z,z,a) / (2.*z);
    }else{
      const auto [u, uu] = MulOp<RealType>::twoProd(z,z);
      return ((a-u)-uu)  / (2.*z);
    }
  };

  static inline RealType sameSignOfError (const PackArgs& p,const RealType& z) {
    return sameSignOfErrorForSqrt<RealType>::apply(p,z);
  };

  static inline bool isInfNotSpecificToNearest(const PackArgs&p){
    return p.isOneArgNanInf();
  }

  static inline void check(const PackArgs& p, const RealType& d){
  };

  template<class RANDSCOM>
  static inline typename RANDSCOM::TypeOut hashCom(const RANDSCOM& r,const PackArgs& p){
    const uint32_t hashOp(SqrtOp::getHash());
    return r.hash(p, hashOp);
  }


  template<class RANDSCOM>
  static inline typename RANDSCOM::TypeOut hashScom(const RANDSCOM& r,const PackArgs& p){
    const uint32_t hashOp(SqrtOp::getHash());
    return r.hash(p, hashOp);
  }

};

#endif //USE_VERROU_SQRT
