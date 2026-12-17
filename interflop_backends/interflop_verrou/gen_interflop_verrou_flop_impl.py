#!/usr/bin/python3

import sys

listOfUnaryOp=["sqrt"]
listOfBinaryOp=["add","sub","mul","div"]
listOfTernaryOp=["madd"]

listOfType=["double","float"]

roundingTab =["UPWARD", "DOWNWARD", "FARTHEST", "ZERO", "AWAY_ZERO", "FLOAT"]
roundingTab+=[rnd + det for rnd in ["RANDOM", "NEARNESS"] for det in ["","_DET","_COMDET","_SCOMDET" ]]
roundingTab+=[rnd + det for rnd in ["PRANDOM"] for det in ["","_DET","_COMDET" ]]
roundingTab+=["SR_MONOTONIC","SR_SMONOTONIC"]

# Vector operators: one call for all the elements of a packed instruction
# (a, b and res are arrays of width elements). The wrappers of the tool
# (generateWrappers.py) call them when hasVectorOperator says they exist, and
# loop over the scalar operator otherwise.
listOfVectorOp=["sqrt","add","sub","mul","div"]
vectorWidths={"double":[2,4], "float":[4,8]}

# Rounding modes with a SIMD implementation (vr_simd_op.hxx, VERROU_SIMD): the other ones loop
# over the scalar operator
simdRoundings={"UPWARD":"RoundingUpward", "DOWNWARD":"RoundingDownward", "ZERO":"RoundingZero",
               "AWAY_ZERO":"RoundingAwayZero", "RANDOM":"RoundingRandom",
               # decision lane by lane (draws or hashes of the scalar operators)
               "RANDOM_SCOMDET":"LaneRounding<vr_simd::DecidePRandom<vr_rand_scomdet>>",
               "PRANDOM":"LaneRounding<vr_simd::DecidePRandom<vr_simd::RandP_prng>>",
               "PRANDOM_DET":"LaneRounding<vr_simd::DecidePRandom<vr_simd::RandP_det>>",
               "PRANDOM_COMDET":"LaneRounding<vr_simd::DecidePRandom<vr_simd::RandP_comdet>>",
               "RANDOM_DET":"LaneRounding<vr_simd::DecideRandom<vr_rand_det>>",
               "RANDOM_COMDET":"LaneRounding<vr_simd::DecideRandom<vr_rand_comdet>>",
               "NEARNESS":"LaneRounding<vr_simd::DecideNearness<vr_rand_prng>>",
               "NEARNESS_DET":"LaneRounding<vr_simd::DecideNearness<vr_rand_det>>",
               "NEARNESS_COMDET":"LaneRounding<vr_simd::DecideNearness<vr_rand_comdet>>",
               "NEARNESS_SCOMDET":"LaneRounding<vr_simd::DecideSNearness<vr_rand_scomdet>>"}
# Modes whose SIMD version is only used for float: in double, the hash of
# each lane dominates and the loop over the scalar operator is as fast or
# faster (measured with unitTest/testPerf/vecBench.sh). The nearness modes
# use it in double too since their lane decisions have no branch on random
# values: double nearness 11 to 31% faster than the loop, nearness_det and
# nearness_comdet from +9% to -20% (vecBench AVX and SSE, December 2026).
# sr_monotonic and sr_smonotonic always loop: a LaneRounding path (hash of the
# neighbour lane by lane) was slower, double +5 to +40%, float mul +10 to
# +20%, other float operations -15 to +30% (vecBench, December 2026); a
# vector hash is needed.
simdFloatOnly=["RANDOM_DET", "RANDOM_COMDET"]

# --enable-verrou-vector-rng (VERROU_VECTOR_RNG): own draws in vector registers
simdVectorRngRoundings={"RANDOM":"RoundingRandomVecRng", "NEARNESS":"RoundingNearnessVecRng", "PRANDOM":"RoundingPRandomVecRng"}

def hasSimdOperator(fpType, rounding):
    return rounding in simdRoundings and (fpType=="float" or rounding not in simdFloatOnly)

simdOps={"add":"AddOp", "sub":"SubOp", "mul":"MulOp", "div":"DivOp", "sqrt":"SqrtOp"}

def hasVectorOperator(op, fpType, width, rounding):
    """Whether IFV_FCTNAME(<op>_<fpType>_x<width>[_<rounding>]) exists (rounding None: the
    rounding mode selected at run time)"""
    return op in listOfVectorOp and width in vectorWidths.get(fpType, []) \
        and (rounding is None or rounding in ["NEAREST"]+roundingTab)

protoTypeUnary="""
IFV_INLINE void IFV_FCTNAME(/OP/_/TYPE/) (/TYPE/ a, /TYPE/* res,void* context) {
  typedef OpWithDynSelectedRoundingMode</OPCLASS/ </TYPE/> > Op;
  Op::apply(Op::PackArgs(a),res,context);
}
"""
protoTypeBinary="""
IFV_INLINE void IFV_FCTNAME(/OP/_/TYPE/) (/TYPE/ a, /TYPE/ b, /TYPE/* res,void* context) {
  typedef OpWithDynSelectedRoundingMode</OPCLASS/ </TYPE/> > Op;
  Op::apply(Op::PackArgs(a,b),res,context);
}
"""
protoTypeTernary="""
IFV_INLINE void IFV_FCTNAME(/OP/_/TYPE/) (/TYPE/ a, /TYPE/ b, /TYPE/ c, /TYPE/* res,void* context) {
  typedef OpWithDynSelectedRoundingMode</OPCLASS/ </TYPE/> > Op;
  Op::apply(Op::PackArgs(a,b,c),res,context);
}
"""
protoTypeCast="""
IFV_INLINE void IFV_FCTNAME(/OP/_double_to_float) (double a, float* res, void* context){
  typedef OpWithDynSelectedRoundingMode</OPCLASS/</TYPE/> > Op;
  Op::apply(Op::PackArgs(a),res,context);
}
"""

protoTypeUnaryStatic="""
IFV_INLINE void IFV_FCTNAME(/OP/_/TYPE/_/ROUNDING_NAME/) (/TYPE/ a, /TYPE/* res,void* context) {
  typedef /ROUNDING_CLASS/</OPCLASS/ </TYPE/> /RANDCLASS/> Op;
  *res=Op::apply(Op::PackArgs(a));
}
"""
protoTypeBinaryStatic="""
IFV_INLINE void IFV_FCTNAME(/OP/_/TYPE/_/ROUNDING_NAME/) (/TYPE/ a, /TYPE/ b, /TYPE/* res,void* context) {
  typedef /ROUNDING_CLASS/</OPCLASS/ </TYPE/> /RANDCLASS/> Op;
  *res=Op::apply(Op::PackArgs(a,b));
}
"""
protoTypeTernaryStatic="""
IFV_INLINE void IFV_FCTNAME(/OP/_/TYPE/_/ROUNDING_NAME/) (/TYPE/ a, /TYPE/ b, /TYPE/ c, /TYPE/* res,void* context) {
  typedef /ROUNDING_CLASS/</OPCLASS/ </TYPE/> /RANDCLASS/> Op;
  *res=Op::apply(Op::PackArgs(a,b,c));
}
"""
protoTypeCastStatic="""
IFV_INLINE void IFV_FCTNAME(/OP/_double_to_float_/ROUNDING_NAME/) (double a, float* res, void* context){
  typedef /ROUNDING_CLASS/</OPCLASS/</TYPE/> /RANDCLASS/> Op;
  *res=Op::apply(Op::PackArgs(a));
}
"""

protoVectorUnary="""
IFV_INLINE __attribute__((flatten)) void IFV_FCTNAME(/OP/_/TYPE/_x/WIDTH//ROUNDING/) (const /TYPE/* a, /TYPE/* res, void* context) {
/SIMD/  for (int i = 0; i < /WIDTH/; i++) {
    IFV_FCTNAME(/OP/_/TYPE//ROUNDING/) (a[i], res + i, context);
  }
}
"""
protoVectorBinary="""
IFV_INLINE __attribute__((flatten)) void IFV_FCTNAME(/OP/_/TYPE/_x/WIDTH//ROUNDING/) (const /TYPE/* a, const /TYPE/* b, /TYPE/* res, void* context) {
/SIMD/  for (int i = 0; i < /WIDTH/; i++) {
    IFV_FCTNAME(/OP/_/TYPE//ROUNDING/) (a[i], b[i], res + i, context);
  }
}
"""

def vectorDeclarations():
    res=""
    for op in listOfVectorOp:
        if op=="sqrt":
            res+="#ifdef USE_VERROU_SQRT\n"
        for fpType in listOfType:
            for width in vectorWidths[fpType]:
                args="const %s* a, "%(fpType) + ("" if op=="sqrt" else "const %s* b, "%(fpType))
                res+="  void IFV_FCTNAME(%s_%s_x%d) (%s%s* res, void* context);\n"%(op, fpType, width, args, fpType)
        if op=="sqrt":
            res+="#endif\n"
    return res

def genVectorImpl(handler, roundingmode):
    suffix="" if roundingmode=="dyn" else "_"+roundingmode
    for op in listOfVectorOp:
        for fpType in listOfType:
            for width in vectorWidths[fpType]:
                res=(protoVectorUnary if op=="sqrt" else protoVectorBinary)
                simd=""
                call="  if (vr_simd::apply<vr_simd::%s, vr_simd::%%s, %s, %d>({%s}, res)) {\n    return;\n  }\n"%(simdOps[op], fpType, width, "a" if op=="sqrt" else "a, b")
                if roundingmode in simdVectorRngRoundings:
                    simd ="#if defined(VERROU_SIMD) && defined(USE_VERROU_FMA)\n#ifdef VERROU_VECTOR_RNG\n"
                    simd+=call%(simdVectorRngRoundings[roundingmode])
                    if hasSimdOperator(fpType, roundingmode):
                        simd+="#else\n"+call%(simdRoundings[roundingmode])
                    simd+="#endif\n#endif\n"
                elif hasSimdOperator(fpType, roundingmode):
                    simd ="#if defined(VERROU_SIMD) && defined(USE_VERROU_FMA)\n"+call%(simdRoundings[roundingmode])+"#endif\n"
                res=res.replace("/SIMD/", simd)
                res=res.replace("/OP/",op).replace("/TYPE/",fpType).replace("/WIDTH/",str(width)).replace("/ROUNDING/",suffix)
                if op=="sqrt":
                    res="#ifdef USE_VERROU_SQRT\n" + res + "#endif"
                handler.write(res+"\n")

header_interflop="""
  void IFV_FCTNAME(add_double) (double a, double b, double* res, void* context);
  void IFV_FCTNAME(add_float)  (float a,  float b,  float*  res, void* context);
  void IFV_FCTNAME(sub_double) (double a, double b, double* res, void* context);
  void IFV_FCTNAME(sub_float)  (float a,  float b,  float*  res, void* context);
  void IFV_FCTNAME(mul_double) (double a, double b, double* res, void* context);
  void IFV_FCTNAME(mul_float)  (float a,  float b,  float*  res, void* context);
  void IFV_FCTNAME(div_double) (double a, double b, double* res, void* context);
  void IFV_FCTNAME(div_float)  (float a,  float b,  float*  res, void* context);

#ifdef USE_VERROU_SQRT
  void IFV_FCTNAME(sqrt_double) (double a, double* res, void* context);
  void IFV_FCTNAME(sqrt_float)  (float a,  float*  res, void* context);
#endif

  void IFV_FCTNAME(cast_double_to_float) (double a, float* b, void* context);

  void IFV_FCTNAME(madd_double)(double a, double b, double c, double* res, void* context);
  void IFV_FCTNAME(madd_float) (float a,  float b,  float c,  float*  res, void* context);
"""+vectorDeclarations()


def getOpClass(op):
    if op=="add":
        return "AddOp"
    if op=="sub":
        return "SubOp"
    if op=="mul":
        return "MulOp"
    if op=="div":
        return "DivOp"
    if op=="sqrt":
        return "SqrtOp"
    if op=="madd":
        return "MAddOp"
    if op=="cast":
        return "CastOp"
    return None
def getRoundingClass(rounding):
    if rounding=="NEAREST":
        return "RoundingNearest"
    if rounding=="FLOAT":
        return "RoundingFloat"
    if rounding=="UPWARD":
        return "RoundingUpward"
    if rounding=="DOWNWARD":
        return "RoundingDownward"
    if rounding=="ZERO":
        return "RoundingZero"
    if rounding=="AWAY_ZERO":
        return "RoundingAwayZero"
    if rounding=="FARTHEST":
        return "RoundingFarthest"
    if rounding in ["RANDOM"+det for det in ["","_DET","_COMDET"] ]:
        return "RoundingRandom"
    if rounding in ["RANDOM"+det for det in ["_SCOMDET"] ]:
        return "RoundingPRandom"
    if rounding in ["NEARNESS"+det for det in ["_SCOMDET"] ]:
        return "RoundingSNearness"
    if rounding in ["NEARNESS"+det for det in ["","_DET","_COMDET"] ]:
        return "RoundingNearness"
    if rounding in ["PRANDOM"+det for det in ["","_DET","_COMDET"] ]:
        return "RoundingPRandom"
    if rounding in ["SR_MONOTONIC"]:
        return "RoundingSRMonotonic"
    if rounding in ["SR_SMONOTONIC"]:
        return "RoundingSRSMonotonic"
    return None

def getRandClass(rounding):
    if rounding in ["NEAREST","UPWARD","DOWNWARD","ZERO", "AWAY_ZERO", "FARTHEST"]:
        return None
    if rounding in ["RANDOM","NEARNESS"]:
        return "vr_rand_prng</OPCLASS/ </TYPE/> >"
    if rounding in ["RANDOM_DET","NEARNESS_DET","SR_MONOTONIC","SR_SMONOTONIC" ]:
        return "vr_rand_det</OPCLASS/ </TYPE/> >"
    if rounding in ["RANDOM_COMDET","NEARNESS_COMDET"]:
        return "vr_rand_comdet</OPCLASS/ </TYPE/> >"
    if rounding in ["RANDOM_SCOMDET","NEARNESS_SCOMDET"]:
        return "vr_rand_scomdet</OPCLASS/ </TYPE/> >"
    if rounding == "PRANDOM":
        return "vr_rand_p</OPCLASS/ </TYPE/>,vr_rand_prng>"
    if rounding == "PRANDOM_DET":
        return "vr_rand_p</OPCLASS/ </TYPE/>,vr_rand_det>"
    if rounding == "PRANDOM_COMDET":
        return "vr_rand_p</OPCLASS/ </TYPE/>,vr_rand_comdet>"
    return None


def specializePatternDyn(template, op, typeFp):
    res=template.replace("/OP/",op)
    res=res.replace("/TYPE/",typeFp)
    res=res.replace("/OPCLASS/", getOpClass(op))
    if op=="sqrt":
        res="#ifdef USE_VERROU_SQRT\n" + res + "#endif"
    return res

def specializePatternStatic(template, op, typeFp, roundingName,roundingClass, randClass):
    if roundingClass==None:
        return "#error \"in code generation\""
    res=template
    if randClass==None:
        res=res.replace("/RANDCLASS/","")
    else:
        res=res.replace("/RANDCLASS/",","+randClass+" ")

    res=res.replace("/ROUNDING_CLASS/", roundingClass)
    res=res.replace("/OP/",op)
    res=res.replace("/TYPE/",typeFp)
    if op!="":
        res=res.replace("/OPCLASS/", getOpClass(op))

    res=res.replace("/ROUNDING_NAME/", roundingName)
    if op=="sqrt":
        res="#ifdef USE_VERROU_SQRT\n" + res + "#endif"

    return res


def genFlopImpl(handler, roundingmode="dyn"):
    for op in listOfUnaryOp:
        for fpType in listOfType:
            if roundingmode=="dyn":
                handler.write(specializePatternDyn(protoTypeUnary, op, fpType)+"\n")
            else:
                handler.write(specializePatternStatic(protoTypeUnaryStatic, op, fpType, roundingmode, getRoundingClass(roundingmode), getRandClass(roundingmode))+"\n")


    for op in listOfBinaryOp:
        for fpType in listOfType:
            if roundingmode=="dyn":
                handler.write(specializePatternDyn(protoTypeBinary, op, fpType)+"\n")
            else:
                handler.write(specializePatternStatic(protoTypeBinaryStatic, op, fpType, roundingmode, getRoundingClass(roundingmode), getRandClass(roundingmode))+"\n")

    for op in listOfTernaryOp:
        for fpType in listOfType:
            if roundingmode=="dyn":
                handler.write(specializePatternDyn(protoTypeTernary, op, fpType)+"\n")
            else:
                handler.write(specializePatternStatic(protoTypeTernaryStatic, op, fpType, roundingmode, getRoundingClass(roundingmode),getRandClass(roundingmode))+"\n")

    if roundingmode=="dyn":
        handler.write(specializePatternDyn(protoTypeCast, "cast", "double,float") +"\n")
    else:
        handler.write(specializePatternStatic(protoTypeCastStatic, "cast", "double,float", roundingmode, getRoundingClass(roundingmode), getRandClass(roundingmode))+"\n")
    genVectorImpl(handler, roundingmode)


if __name__=="__main__":
    handler=open("interflop_verrou_flop_impl.hxx","w")
    handler.write("// generated by : "+str(sys.argv)+"\n")
    handler.write("#define IFV_INLINE\n")
    genFlopImpl(handler, roundingmode="dyn")
    genFlopImpl(handler, roundingmode="NEAREST")
    handler.write("#ifdef USE_VERROU_OPTIM\n")
    for rounding in roundingTab:
        genFlopImpl(handler, roundingmode=rounding)
    handler.write("#endif //USE_VERROU_OPTIM\n")
    handler.close()


    handler=open("interflop_verrou_rounding.h","w")
    handler.write("// generated by : "+str(sys.argv)+"\n")

    handler.write("#undef IFV_FCTNAME\n")
    for rounding in ["NEAREST"]+roundingTab:
        if rounding!="NEAREST":
            handler.write("#ifdef USE_VERROU_OPTIM\n")
        handler.write("#define IFV_FCTNAME(FCT) interflop_verrou_##FCT##_"+rounding+"\n")
        handler.write(header_interflop)
        if rounding!="NEAREST":
            handler.write("#endif //USE_VERROU_OPTIM\n")

        handler.write("#undef IFV_FCTNAME\n")

    handler.write("#define IFV_FCTNAME(FCT) interflop_verrou_##FCT\n")
    # vector operators with the rounding mode selected at run time
    handler.write(vectorDeclarations())

