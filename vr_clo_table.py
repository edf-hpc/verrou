#!/usr/bin/env python3

# This file is part of Verrou, a FPU instrumentation tool.
# Copyright (C) 2026 EDF
#   B. Lathuilière <bruno.lathuiliere@edf.fr>
# License: GNU General Public License version 3 or later (see vr_clo.c).

"""Declarative table of the options of the verrou tool: the only place where
an option is defined.

Generated from this table (generateClo.py):
- the parsing of the options (vr_process_clo) and of the equivalent
  environment variables (vr_env_clo): vr_gen_clo.h, at build time ;
- the verrou part of the bash completion (bash_completion_valgrind),
  checked by the unit tests ;
- the options and environment variables of the inventory of the interfaces
  (docs/interfaces/gen_inventory.py).

The documentation of the options stays in docs/vr-manual.xml (vr_clo.txt,
the help of --help, is generated from it by docs/update-vr-clo); the
inventory lists the differences between the documented and the parsed
options.

Kinds of options (the parsing macros of pub_tool_options.h):
- Bool(name, target or code): --name=yes|no, the value in bool_val ;
- Int(name, target): --name=<integer> ;
- Str(name, code): --name=<string>, the value in str ;
- Enum(name, target, values): --name=<value>, target = constant of the
  value, then the code of the value ;
- USet(name, values, code): --name=<v1,v2,...>, the set as a bit field in
  setResult.

Common arguments:
- env: environment variable equivalent to the option (VERROU_*) ;
- dynamic: the option can also be changed at run time (VG_*_CLOM with
  cloPD), else only on the command line (VG_*_CLO) ;
- complete: bash completion of the value ("file", "dir"), when it is not
  given by the kind.

The options are tried in the order of the table.
"""


class Option:
    def __init__(self, kind, name, env=None, dynamic=True, complete=None):
        assert name.startswith("--") and "=" not in name, name
        self.kind = kind
        self.name = name
        self.env = env
        self.dynamic = dynamic
        self.complete = complete


class Bool(Option):
    def __init__(self, name, target=None, code=None, **kw):
        Option.__init__(self, "bool", name, **kw)
        assert (target is None) != (code is None), name
        self.code = code if code is not None else "%s = bool_val;" % target


class Int(Option):
    def __init__(self, name, target, **kw):
        Option.__init__(self, "int", name, **kw)
        self.target = target


class Str(Option):
    def __init__(self, name, code, **kw):
        Option.__init__(self, "str", name, **kw)
        self.code = code


class Value:
    """value of an Enum: constant assigned to the target, then code ;
    deprecated: the value to use instead (warning, not completed)"""
    def __init__(self, value, const, code=None, deprecated=None):
        self.value = value
        self.const = const
        self.code = code
        self.deprecated = deprecated
        if deprecated is not None:
            assert code is None
            self.code = ('VR_(umsg)("WARNING: %s is deprecated: use %s instead\\n");'
                         % (value, deprecated))


class Enum(Option):
    def __init__(self, name, target, values, **kw):
        Option.__init__(self, "enum", name, **kw)
        self.target = target
        self.values = [v if isinstance(v, Value) else Value(*v) for v in values]


class USet(Option):
    def __init__(self, name, values, code, **kw):
        Option.__init__(self, "uset", name, **kw)
        self.values = values
        self.code = code


VPREC_NOT_COMPILED = """#ifndef USE_VERROU_VPREC
VR_(user_error)("verrou is not compiled with vprec backend enabled\\n");
#endif"""

VR_INSTR_CODE = """UInt instrTab[]={0,0,0,0,0,0,0,0};
UInt currentFlags=setResult;
for(UInt i=0; i<8;i++){
  instrTab[i]=currentFlags%2;
  currentFlags=currentFlags/2;
}
if(instrTab[0]!=0) vr.instr_op[VR_OP_ADD]=True;
if(instrTab[1]!=0) vr.instr_op[VR_OP_SUB]=True;
if(instrTab[2]!=0) vr.instr_op[VR_OP_MUL]=True;
if(instrTab[3]!=0) vr.instr_op[VR_OP_DIV]=True;
if(instrTab[4]!=0) vr.instr_op[VR_OP_MADD]=True;
if(instrTab[5]!=0) vr.instr_op[VR_OP_MSUB]=True;
if(instrTab[6]!=0) vr.instr_op[VR_OP_CONV]=True;
if(instrTab[7]!=0) vr.instr_op[VR_OP_SQRT]=True;"""


OPTIONS = [
    # Backend
    Enum("--backend", "vr.backend", env="VERROU_BACKEND", values=[
        ("verrou", "vr_verrou"),
        ("mcaquad", "vr_mcaquad"),
        ("vprec", "vr_vprec", VPREC_NOT_COMPILED),
        ("checkdenorm", "vr_checkdenorm")]),

    # Perturbation of the floating-point operations
    Enum("--rounding-mode", "vr.roundingMode", env="VERROU_ROUNDING_MODE", values=[
        ("random", "VR_RANDOM"),
        ("random_det", "VR_RANDOM_DET"),
        ("random_comdet", "VR_RANDOM_COMDET"),
        ("random_scomdet", "VR_RANDOM_SCOMDET"),
        ("random_instr", "VR_RANDOM_INSTR"),
        ("sr_monotonic", "VR_SR_MONOTONIC"),
        ("sr_smonotonic", "VR_SR_SMONOTONIC"),
        ("nearness", "VR_NEARNESS"),
        Value("average", "VR_NEARNESS", deprecated="nearness"),
        ("nearness_det", "VR_NEARNESS_DET"),
        Value("average_det", "VR_NEARNESS_DET", deprecated="nearness_det"),
        ("nearness_comdet", "VR_NEARNESS_COMDET"),
        Value("average_comdet", "VR_NEARNESS_COMDET", deprecated="nearness_comdet"),
        ("nearness_scomdet", "VR_NEARNESS_SCOMDET"),
        Value("average_scomdet", "VR_NEARNESS_SCOMDET", deprecated="nearness_scomdet"),
        ("prandom", "VR_PRANDOM"),
        ("prandom_det", "VR_PRANDOM_DET"),
        ("prandom_comdet", "VR_PRANDOM_COMDET"),
        ("nearest", "VR_NEAREST"),
        ("upward", "VR_UPWARD"),
        ("downward", "VR_DOWNWARD"),
        ("toward_zero", "VR_ZERO"),
        ("away_zero", "VR_AWAY_ZERO"),
        ("farthest", "VR_FARTHEST"),
        ("float", "VR_FLOAT"),
        ("native", "VR_NATIVE"),
        ("ftz", "VR_FTZ"),
        ("daz", "VR_DAZ"),
        ("dazftz", "VR_DAZFTZ")]),
    Enum("--libm-noinst-rounding-mode", "vr.roundingModeNoInst",
         env="VERROU_LIBM_NOINST_ROUNDING_MODE", values=[
             ("nearest", "VR_NEAREST"),
             ("native", "VR_NATIVE")]),
    Enum("--prandom-update", "vr.prandomUpdate", env="VERROU_PRANDOM_UPDATE", values=[
        ("func", "VR_PRANDOM_UPDATE_FUNC"),
        ("none", "VR_PRANDOM_UPDATE_NONE")]),
    Str("--prandom-pvalue", env="VERROU_PRANDOM_PVALUE", code="""\
vr.prandomFixedInitialValue=VR_(strtod)(str, NULL);
if(vr.prandomFixedInitialValue<0 ||  vr.prandomFixedInitialValue>1){
  VR_(user_error)("pvalue has to be between 0 and 1\\n");
}"""),
    Bool("--float", "vr.float_conv", env="VERROU_FLOAT"),
    Bool("--unfused", "vr.unfused", env="VERROU_UNFUSED"),

    # Backend mcaquad
    Int("--mca-precision-double", "vr.mca_precision_double", env="VERROU_MCA_PRECISION_DOUBLE"),
    Int("--mca-precision-float", "vr.mca_precision_float", env="VERROU_MCA_PRECISION_FLOAT"),
    Enum("--mca-mode", "vr.mca_mode", env="VERROU_MCA_MODE", values=[
        ("rr", "MCAMODE_RR"),
        ("pb", "MCAMODE_PB"),
        ("mca", "MCAMODE_MCA"),
        ("ieee", "MCAMODE_IEEE")]),

    # Backend checkdenorm
    Bool("--check-denorm", "vr.checkDenorm", dynamic=False),

    # Instrumented operations
    USet("--vr-instr", ["add", "sub", "mul", "div", "mAdd", "mSub", "conv", "sqrt"],
         VR_INSTR_CODE, env="VERROU_INSTR"),

    # Backend checkcancellation
    Bool("--check-cancellation", "vr.checkCancellation", dynamic=False),
    Int("--cc-threshold-double", "vr.cc_threshold_double", dynamic=False),
    Int("--cc-threshold-float", "vr.cc_threshold_float", dynamic=False),

    # NaN, Inf and max float
    Bool("--check-nan", "vr.checknan", dynamic=False),
    Bool("--check-inf", "vr.checkinf", dynamic=False),
    Bool("--check-max-float", "vr.checkFloatMax", dynamic=False),

    # Instrumented vectorizations and precisions
    Bool("--vr-instr-scalar", "vr.instr_vec[VR_VEC_SCAL]", dynamic=False),
    Bool("--vr-instr-llo", "vr.instr_vec[VR_VEC_LLO]", dynamic=False),
    Bool("--vr-instr-vec2", "vr.instr_vec[VR_VEC_FULL2]", dynamic=False),
    Bool("--vr-instr-vec4", "vr.instr_vec[VR_VEC_FULL4]", dynamic=False),
    Bool("--vr-instr-vec8", "vr.instr_vec[VR_VEC_FULL8]", dynamic=False),
    Bool("--vr-instr-unk", "vr.instr_vec[VR_VEC_UNK]", dynamic=False),
    Bool("--vr-instr-flt", "vr.instr_prec[VR_PREC_FLT]", dynamic=False),
    Bool("--vr-instr-dbl", "vr.instr_prec[VR_PREC_DBL]", dynamic=False),

    # General options
    Bool("--vr-verbose", "vr.verbose"),
    Bool("--count-op", "vr.count", env="VERROU_COUNT_OP"),

    # Instrumentation at start
    Bool("--instr-atstart", env="VERROU_INSTR_ATSTART",
         code="vr.instrument_hard = bool_val ? VR_INSTR_ON : VR_INSTR_OFF;"),
    Bool("--instr-atstart-soft", env="VERROU_INSTR_ATSTART_SOFT", code="""\
vr.instrument_soft = bool_val ? VR_INSTR_ON : VR_INSTR_OFF;
vr.instrument_soft_used= True;"""),

    # Exclusion of symbols
    Str("--gen-exclude", env="VERROU_GEN_EXCLUDE", complete="file", code="""\
vr.excludeFile = vr_expand_file_name("--gen-exclude", str);
vr.genExcludeBool = True;"""),
    Str("--exclude", env="VERROU_EXCLUDE", complete="file",
        code="""\
HChar* file = vr_expand_file_name("--exclude", str);
vr_loadExcludeSet(&vr.exclude, file);
VR_(free)(file);"""),
    Enum("--libm", "vr.excludeDetect", values=[
        ("auto_exclude", "True", "vr.loadInterLibm = False;"),
        ("manual_exclude", "False", "vr.loadInterLibm = False;"),
        ("instrumented", "True", "vr.loadInterLibm = True;")]),
    Enum("--python", "vr.excludePython", values=[
        ("auto_exclude", "True"),
        ("manual_exclude", "False")]),

    # Traces
    Str("--trace", env="VERROU_TRACE", complete="file", code="""\
HChar* file = vr_expand_file_name("--trace", str);
vr_loadIncludeExcludeTraceSet(&vr.includeTrace, file);
VR_(free)(file);
vr.genTrace = True;"""),
    Str("--trace-exclude", env="VERROU_TRACE_EXCLUDE", complete="file",
        code="""\
HChar* file = vr_expand_file_name("--trace-exclude", str);
vr_loadIncludeExcludeTraceSet(&vr.excludeTrace, file);
VR_(free)(file);"""),
    Enum("--trace-type", "vr.traceType", env="VERROU_TRACE_TYPE", values=[
        ("back_cover", "VR_BACK_COVER"),
        ("bb_cover", "VR_BB_COVER")]),

    # Backtraces
    Str("--gen-backtrace", env="VERROU_GEN_BACKTRACE", complete="dir", code="""\
vr.genBackTraceRep = vr_expand_file_name("--gen-backtrace", str);
vr.genBackTraceBool = True;"""),
    Str("--exclude-backtrace", env="VERROU_EXCLUDE_BACKTRACE", complete="file", code="""\
vr.backExcludeFile = vr_expand_file_name("--exclude-backtrace", str);
if(vr.backExcludeFile==NULL){
   VR_(umsg)("problem backExcludeFile\\n");
}
vr.useBackTraceBool = True;"""),
    Str("--output-trace-rep", env="VERROU_OUTPUT_TRACE_REP", complete="dir",
        code='vr.outputTraceRep = vr_expand_file_name("--output-trace-rep", str);'),

    # Instrumentation of the given source lines only
    Str("--gen-source", env="VERROU_GEN_SOURCE", complete="file", code="""\
vr.includeSourceFile = vr_expand_file_name("--gen-source", str);
vr.genIncludeSource = True;"""),
    Str("--source", env="VERROU_SOURCE", complete="file", code="""\
HChar* file = vr_expand_file_name("--source", str);
vr.includeSource = vr_loadIncludeSourceList(vr.includeSource, file);
VR_(free)(file);
vr.sourceActivated = True;"""),
    Str("--warn-unknown-source", env="VERROU_WARN_UNKNOWN_SOURCE", complete="file", code="""\
HChar* file = vr_expand_file_name("--warn-unknown-source", str);
vr.excludeSourceRead = vr_loadIncludeSourceList(vr.excludeSourceRead, file);
VR_(free)(file);
vr.sourceExcludeActivated = True;"""),

    # Dumps of the cancellations and denormalized numbers
    Str("--cc-gen-file", complete="file", code="""\
vr.cancellationDumpFile = vr_expand_file_name("--cc-gen-file", str);
vr.dumpCancellation = True;"""),
    Str("--cdi-gen-file", complete="file", code="""\
vr.denormInputDumpFile = vr_expand_file_name("--cdi-gen-file", str);
vr.dumpDenormIn = True;"""),
    Str("--cdo-gen-file", complete="file", code="""\
vr.denormOutputDumpFile = vr_expand_file_name("--cdo-gen-file", str);
vr.dumpDenormOut = True;"""),
    Bool("--count-denorm", "vr.counterDenorm", env="VERROU_COUNT_DENORM"),

    # Seed of the pseudo-random number generator
    Str("--vr-seed", env="VERROU_SEED", code="""\
vr.firstSeed=VR_(strtoull10)(str, NULL);
if(vr.firstSeed==(ULong)(-1)){
  VR_(user_error)("--vr-seed=-1 no taken into account\\n");
}"""),

    # IOMatch
    Str("--IOmatch-clr", env="VERROU_IOMATCH_CLR", complete="file", code="""\
vr.IOMatchScript = vr_expand_file_name("--IOmatch-clr", str);
vr.useIOMatchCLR=True;"""),
    Str("--output-IOmatch-rep", env="VERROU_OUTPUT_IOMATCH_REP", complete="dir",
        code='vr.outputIOMatchRep = vr_expand_file_name("--output-IOmatch-rep", str);'),
    Str("--IOmatch-file-pattern", env="VERROU_IOMATCH_FILE_PATTERN", code="""\
vr.IOMatchFileDescriptor=-1;
vr.outputIOMatchFilePattern = VR_(strdup)("vr.process_clo.IOMatch-file-pattern", str);"""),

    # Backend vprec
    Int("--vprec-precision-binary64", "vr.vprec_conf.precision_binary64",
        env="VERROU_VPREC_PRECISION_BINARY64"),
    Int("--vprec-precision-binary32", "vr.vprec_conf.precision_binary32",
        env="VERROU_VPREC_PRECISION_BINARY32"),
    Int("--vprec-range-binary64", "vr.vprec_conf.range_binary64",
        env="VERROU_VPREC_RANGE_BINARY64"),
    Int("--vprec-range-binary32", "vr.vprec_conf.range_binary32",
        env="VERROU_VPREC_RANGE_BINARY32"),
    Enum("--vprec-mode", "vr.vprec_conf.mode", env="VERROU_VPREC_MODE", values=[
        ("ob", "vprecmode_ob"),
        ("ib", "vprecmode_ib"),
        ("full", "vprecmode_full"),
        ("ieee", "vprecmode_ieee")]),
    Enum("--vprec-preset", "vr.vprec_conf.preset", env="VERROU_VPREC_PRESET", values=[
        ("binary16", "vprec_preset_binary16"),
        ("fp16", "vprec_preset_binary16"),
        ("binary32", "vprec_preset_binary32"),
        ("fp32", "vprec_preset_binary32"),
        ("bfloat16", "vprec_preset_bfloat16"),
        ("bf16", "vprec_preset_bfloat16"),
        ("tensorfloat", "vprec_preset_tensorfloat"),
        ("tf32", "vprec_preset_tensorfloat"),
        ("fp24", "vprec_preset_fp24"),
        ("PXR24", "vprec_preset_PXR24"),
        ("pxr24", "vprec_preset_PXR24")]),
    Bool("--vprec-daz", "vr.vprec_conf.daz", env="VERROU_VPREC_DAZ", dynamic=False),
    Bool("--vprec-ftz", "vr.vprec_conf.ftz", env="VERROU_VPREC_FTZ", dynamic=False),
]

# Order in which vr_env_clo reads the environment variables (the order of the
# former hand-written list: some variables load files)
ENV_ORDER = [
    "VERROU_ROUNDING_MODE", "VERROU_FLOAT", "VERROU_UNFUSED",
    "VERROU_LIBM_NOINST_ROUNDING_MODE", "VERROU_PRANDOM_UPDATE", "VERROU_PRANDOM_PVALUE",
    "VERROU_INSTR_ATSTART", "VERROU_INSTR_ATSTART_SOFT", "VERROU_EXCLUDE", "VERROU_GEN_EXCLUDE",
    "VERROU_EXCLUDE_BACKTRACE", "VERROU_GEN_BACKTRACE",
    "VERROU_SOURCE", "VERROU_WARN_UNKNOWN_SOURCE", "VERROU_GEN_SOURCE", "VERROU_MCA_MODE",
    "VERROU_BACKEND", "VERROU_MCA_PRECISION_DOUBLE", "VERROU_MCA_PRECISION_FLOAT",
    "VERROU_INSTR",
    "VERROU_TRACE", "VERROU_TRACE_EXCLUDE",
    "VERROU_TRACE_TYPE",
    "VERROU_OUTPUT_TRACE_REP", "VERROU_SEED",
    "VERROU_IOMATCH_CLR", "VERROU_OUTPUT_IOMATCH_REP", "VERROU_IOMATCH_FILE_PATTERN",
    "VERROU_COUNT_OP", "VERROU_COUNT_DENORM",
    "VERROU_VPREC_PRECISION_BINARY64", "VERROU_VPREC_RANGE_BINARY64",
    "VERROU_VPREC_PRECISION_BINARY32", "VERROU_VPREC_RANGE_BINARY32",
    "VERROU_VPREC_MODE", "VERROU_VPREC_PRESET",
    "VERROU_VPREC_DAZ", "VERROU_VPREC_FTZ",
]


def env_options():
    """[(environment variable, option)] in the reading order of vr_env_clo"""
    by_env = {o.env: o for o in OPTIONS if o.env is not None}
    assert sorted(by_env) == sorted(ENV_ORDER), set(by_env) ^ set(ENV_ORDER)
    return [(e, by_env[e]) for e in ENV_ORDER]


def check():
    names = [o.name for o in OPTIONS]
    assert len(names) == len(set(names)), "option defined twice"
    envs = [o.env for o in OPTIONS if o.env is not None]
    assert len(envs) == len(set(envs)), "environment variable defined twice"
    env_options()
    for o in OPTIONS:
        if isinstance(o, Enum):
            vals = [v.value for v in o.values]
            assert len(vals) == len(set(vals)), o.name


check()
